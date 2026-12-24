"""ctypes wrapper for hyq/cal.h (r015): calibration parsing, pre-fused noisy-gate tables, two-file disk cache.

    with CalBundle.from_file("hardware_configs/ibmq-ourense-2019-09-29", cp_policy=HYQ_CP_CLIP_AER) as b:
        sim = NoisySim(b.hardware, Compiler(b.hardware), noise_order=HYQ_NOISE_DIRECT_PTM)
        b.save_cache("/tmp/ourense_cache")

Ownership (Trap #38): `bundle.hardware` is a borrowing view. While any view is alive (Compiler / NoisySim pin the view
they were built from as `_hw`), closing the bundle only marks it closed; the C destroy runs when the last view goes.
Tables come back as plain tuples (PTMs: floats, row-major; superops: complex, row-major over vec(rho) indices).
"""
from __future__ import annotations

import ctypes
from ctypes import POINTER, Structure, byref, c_char_p, c_double, c_int, c_int32, c_size_t, c_void_p
from pathlib import Path
from typing import Sequence, Tuple

from . import _abi
from .backends import Handle
from .report import HyqError

lib = _abi.lib
HYQ_CAL_MAX_FOLDS = 4
_ERR_CAP = 2048


class HyqCalOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("noise_order", c_int32), ("two_q_noise_model", c_int32),
                ("cp_policy", c_int32), ("overrot_axis", c_int32), ("overrot_angle_rad", c_double),
                ("nfolds", c_int32), ("folds", c_int32 * HYQ_CAL_MAX_FOLDS)]


_PH, _PD, _PO = POINTER(_abi.HyqHardware), POINTER(c_double), POINTER(HyqCalOptions)


def _proto(name, restype, argtypes):
    f = getattr(lib, name)
    f.restype, f.argtypes = restype, argtypes


_proto("hyq_cal_options_init", None, [_PO])
_proto("hyq_cal_parse_file", c_void_p, [c_char_p, _PO, c_char_p, c_size_t])
_proto("hyq_cal_from_hardware", c_void_p, [_PH, _PO, c_char_p, c_size_t])
_proto("hyq_cal_save_cache", c_int, [c_void_p, c_char_p, c_char_p, c_size_t])
_proto("hyq_cal_load_cache", c_void_p, [c_char_p, c_char_p, c_size_t])
_proto("hyq_cal_destroy", None, [c_void_p])
_proto("hyq_cal_hardware", _PH, [c_void_p])
for _n in ("hyq_cal_nfolds", "hyq_cal_cp_clipped_count"):
    _proto(_n, c_int32, [c_void_p])
_proto("hyq_cal_fold_at", c_int32, [c_void_p, c_int32])
_proto("hyq_cal_find_pair", c_int32, [c_void_p, c_int32, c_int32])
for _n in ("hyq_cal_noise1_ptm", "hyq_cal_noise1_superop"):
    _proto(_n, _PD, [c_void_p, c_int32])
for _n in ("hyq_cal_noise2_ptm", "hyq_cal_noise2_superop"):
    _proto(_n, _PD, [c_void_p, c_int32, c_int32])
for _n in ("hyq_cal_gate1_ptm", "hyq_cal_gate1_superop"):
    _proto(_n, _PD, [c_void_p, c_int32, c_int32, c_int32])
for _n in ("hyq_cal_gate2_ptm", "hyq_cal_gate2_superop"):
    _proto(_n, _PD, [c_void_p, c_int32, c_int32, c_int32, c_int32])

_RC = (("HYQ_E_CALIBRATION", _abi.HYQ_E_CALIBRATION), ("HYQ_E_MEMORY", _abi.HYQ_E_MEMORY))


def _fail(what: str, err) -> HyqError:
    msg = err.value.decode("utf-8", "replace")
    rc = next((code for tag, code in _RC if msg.startswith(tag)), _abi.HYQ_E_ARG)
    return HyqError(rc, "%s: %s" % (what, msg))


def _options(folds: Sequence[int], kwargs: dict) -> HyqCalOptions:
    for k in ("nfolds", "folds"):
        if k in kwargs:
            raise TypeError("CalBundle: %r is derived from the folds argument; pass folds=(1, 3, 5) instead" % k)
    o = _abi.fill_options(HyqCalOptions(), lib.hyq_cal_options_init, kwargs, "CalBundle")
    folds = tuple(folds)
    if not 1 <= len(folds) <= HYQ_CAL_MAX_FOLDS:
        raise ValueError("folds: 1..%d odd integers, got %r" % (HYQ_CAL_MAX_FOLDS, folds))
    o.nfolds = len(folds)
    for i in range(HYQ_CAL_MAX_FOLDS):
        o.folds[i] = _abi.check_int("folds[%d]" % i, folds[i], 1, 2147483647) if i < len(folds) else 0
    return o


def _path(p) -> bytes:
    return str(p).encode("utf-8")


class CalHardware:
    """Borrowing view of the bundle-owned `hyq_hardware` (gst_ptm1/2 filled): pass it where a Hardware is accepted."""

    def __init__(self, bundle: "CalBundle"):
        bundle._retain()
        self._bundle, self._live = bundle, True
        raw = lib.hyq_cal_hardware(bundle._raw)
        h = raw.contents
        self.name = h.device_name.decode("utf-8", "replace")
        self.nqubits, self.npairs, self.native_mask = h.nqubits, h.npairs, h.native_mask
        self._ptr = raw

    @property
    def ptr(self):
        if not self._live or self._bundle.closed:
            raise ValueError("CalBundle is closed")
        return self._ptr

    def table(self, key: str) -> Tuple[float, ...]:
        """One array of the effective hardware (e.g. "T2" after CLIP_AER), as a tuple."""
        n = {"freq_ghz": self.nqubits, "T1": self.nqubits, "T2": self.nqubits, "T2star": self.nqubits,
             "eps1": self.nqubits, "t1": self.nqubits, "ro_u": self.nqubits, "ro_d": self.nqubits, "pairs": 2 * self.npairs,
             "eps2": self.npairs, "t2": self.npairs, "gst_ptm1": 16 * self.nqubits, "gst_ptm2": 256 * self.npairs}[key]
        arr = getattr(self.ptr.contents, key)
        return tuple(arr[i] for i in range(n)) if arr else ()

    def release(self) -> None:
        if self._live:
            self._live = False
            self._bundle._release()

    def __del__(self):
        try:
            self.release()
        except Exception:  # interpreter shutdown
            pass

    def __repr__(self) -> str:
        return "CalHardware(%r, nqubits=%d, npairs=%d, native_mask=0x%x)" % (self.name, self.nqubits, self.npairs,
                                                                            self.native_mask)


class CalBundle(Handle):
    """Owns one `hyq_cal_bundle *`. Build with from_file / from_hardware / load_cache."""

    def __init__(self, raw, what: str):
        self._init_handle(raw, what)

    @classmethod
    def from_file(cls, path, folds: Sequence[int] = (1, 3, 5), **options) -> "CalBundle":
        p = Path(path)
        if p.is_dir():
            p = p / "hardware.json"
        o, err = _options(folds, options), ctypes.create_string_buffer(_ERR_CAP)
        raw = lib.hyq_cal_parse_file(_path(p), byref(o), err, _ERR_CAP)
        if not raw:
            raise _fail("hyq_cal_parse_file(%s)" % p, err)
        return cls(raw, "CalBundle")

    @classmethod
    def from_hardware(cls, hw, folds: Sequence[int] = (1, 3, 5), **options) -> "CalBundle":
        o, err = _options(folds, options), ctypes.create_string_buffer(_ERR_CAP)
        raw = lib.hyq_cal_from_hardware(hw.ptr, byref(o), err, _ERR_CAP)
        if not raw:
            raise _fail("hyq_cal_from_hardware", err)
        return cls(raw, "CalBundle")

    @classmethod
    def load_cache(cls, dir_path) -> "CalBundle":
        err = ctypes.create_string_buffer(_ERR_CAP)
        raw = lib.hyq_cal_load_cache(_path(dir_path), err, _ERR_CAP)
        if not raw:
            raise _fail("hyq_cal_load_cache(%s)" % dir_path, err)
        return cls(raw, "CalBundle")

    def save_cache(self, dir_path) -> None:
        self._check_usable()
        Path(dir_path).mkdir(parents=True, exist_ok=True)
        err = ctypes.create_string_buffer(_ERR_CAP)
        rc = lib.hyq_cal_save_cache(self._raw, _path(dir_path), err, _ERR_CAP)
        if rc < 0:
            raise HyqError(rc, "hyq_cal_save_cache(%s): %s" % (dir_path, err.value.decode("utf-8", "replace")))

    def _free(self, raw) -> None:
        lib.hyq_cal_destroy(raw)

    # ---- properties
    @property
    def hardware(self) -> CalHardware:
        self._check_usable()
        return CalHardware(self)

    @property
    def nfolds(self) -> int:
        self._check_usable()
        return lib.hyq_cal_nfolds(self._raw)

    @property
    def folds(self) -> Tuple[int, ...]:
        self._check_usable()
        return tuple(lib.hyq_cal_fold_at(self._raw, i) for i in range(lib.hyq_cal_nfolds(self._raw)))

    @property
    def cp_clipped_count(self) -> int:
        self._check_usable()
        return lib.hyq_cal_cp_clipped_count(self._raw)

    def find_pair(self, q0: int, q1: int) -> int:
        """Directed edge index of (q0, q1), or -1."""
        self._check_usable()
        return lib.hyq_cal_find_pair(self._raw, _abi.check_int("q0", q0, -2 ** 31, 2 ** 31 - 1),
                                     _abi.check_int("q1", q1, -2 ** 31, 2 ** 31 - 1))

    # ---- tables
    def _get(self, fn, n: int, cplx: bool, *args):
        self._check_usable()
        for i, a in enumerate(args):
            _abi.check_int("argument %d" % i, a, -2 ** 31, 2 ** 31 - 1)
        p = fn(self._raw, *args)
        if not p:
            raise ValueError("%s%r: not in this bundle (index out of range, gate not native, or fold not built)"
                             % (fn.__name__, args))
        if cplx:
            return tuple(complex(p[2 * i], p[2 * i + 1]) for i in range(n))
        return tuple(p[i] for i in range(n))

    def noise1_ptm(self, q: int):
        return self._get(lib.hyq_cal_noise1_ptm, 16, False, q)

    def noise1_superop(self, q: int):
        return self._get(lib.hyq_cal_noise1_superop, 16, True, q)

    def noise2_ptm(self, pair_idx: int, twirled: int = 0):
        return self._get(lib.hyq_cal_noise2_ptm, 256, False, pair_idx, twirled)

    def noise2_superop(self, pair_idx: int, twirled: int = 0):
        return self._get(lib.hyq_cal_noise2_superop, 256, True, pair_idx, twirled)

    def gate1_ptm(self, gate: int, q: int, fold: int = 1):
        return self._get(lib.hyq_cal_gate1_ptm, 16, False, gate, q, fold)

    def gate1_superop(self, gate: int, q: int, fold: int = 1):
        return self._get(lib.hyq_cal_gate1_superop, 16, True, gate, q, fold)

    def gate2_ptm(self, gate: int, pair_idx: int, twirled: int = 0, fold: int = 1):
        return self._get(lib.hyq_cal_gate2_ptm, 256, False, gate, pair_idx, twirled, fold)

    def gate2_superop(self, gate: int, pair_idx: int, twirled: int = 0, fold: int = 1):
        return self._get(lib.hyq_cal_gate2_superop, 256, True, gate, pair_idx, twirled, fold)

    def __repr__(self) -> str:
        if self.closed:
            return "CalBundle(<closed>)"
        h = lib.hyq_cal_hardware(self._raw).contents
        return "CalBundle(%r, nqubits=%d, npairs=%d, folds=%r, cp_clipped=%d)" % (
            h.device_name.decode("utf-8", "replace"), h.nqubits, h.npairs, self.folds, self.cp_clipped_count)
