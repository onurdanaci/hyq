"""Local-Clifford classical shadows (r022a, include/hyq/shadows.h): stdlib ctypes wrappers.

    import hyq
    data = hyq.shadow_collect(prep_circuit, hyq.NoiselessSim(), n_snapshots=2000, reps=4, seed=7)
    data.estimate_pauli("XXZ", mom_k=10)               # ShadowEstimate(mean, var_mean, ci, hits, flags)
    data.estimate_observable(H, mom_k=10, ro_u=..., ro_d=...)   # local readout inverse
    data.purity([0, 1]); data.renyi2([0]); data.overlap(other, [0, 1, 2])
    data.krdm([2, 0], project_cptp=True); data.reconstruct_dense([0, 1, 2])

Bases are rows of HYQ_SHADOW_X / Y / Z (1 / 2 / 3), entry q of a row = qubit q. Matrices come back as lists of rows of
Python complex numbers; subsystem entry k <-> bit k of the row / column index. Bitstring keys: bit q = qubit q.
"""
from __future__ import annotations

import ctypes
import math
from ctypes import POINTER, Structure, byref, c_char_p, c_double, c_int, c_int32, c_size_t, c_uint8, c_uint32, c_uint64, c_void_p
from dataclasses import dataclass
from typing import Dict, List, Optional, Sequence, Tuple, Union

from . import _abi
from .algorithms import Algorithm, Observable, pauli_label
from .backends import Backend, Handle, _circuit_ptr, _PCIRC
from .report import HyqError

lib = _abi.lib
U64 = (1 << 64) - 1

HYQ_SHADOW_X, HYQ_SHADOW_Y, HYQ_SHADOW_Z = 1, 2, 3
HYQ_SHADOW_MAX_QUBITS = 62
HYQ_SHADOW_BASES_AUTO, HYQ_SHADOW_BASES_SHARED, HYQ_SHADOW_BASES_INDEPENDENT = 0, 1, 2
_POLICY = {"auto": 0, "shared": 1, "independent": 2}


def _flag(name: str, v) -> int:
    """Strict bool flag (Trap #47): "false" / 1.0 / None are refused instead of coerced truthy."""
    if not isinstance(v, bool):
        raise TypeError("%s must be a bool, got %r" % (name, type(v).__name__))
    return 1 if v else 0


class HyqShadowCollectOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("n_snapshots", c_size_t), ("reps", c_uint64), ("fold", c_int32),
                ("reserved", c_int32), ("seed", c_uint64), ("max_items_per_request", c_size_t)]


class HyqShadowEstOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("mom_k", c_int32), ("reserved", c_int32), ("alpha", c_double),
                ("ro_u", POINTER(c_double)), ("ro_d", POINTER(c_double))]


class HyqShadowEstimate(Structure):
    _fields_ = [("mean", c_double), ("var_mean", c_double), ("ci_low", c_double), ("ci_high", c_double),
                ("hits", c_uint64), ("flags", c_uint32), ("reserved", c_uint32)]


class HyqShadowInfo(Structure):
    _fields_ = [("struct_size", c_size_t), ("nqubits", c_int32), ("flags", c_uint32), ("n_snapshots", c_size_t),
                ("reps", c_uint64), ("nnz", c_size_t)]


class HyqShadowRenyi2(Structure):
    _fields_ = [("s2_bits", c_double), ("purity_raw", c_double), ("purity_used", c_double), ("was_clamped", c_int32),
                ("reserved", c_int32), ("purity", HyqShadowEstimate)]


_P = POINTER
_PD, _PU8, _PU64, _PSZ = _P(c_double), _P(c_uint8), _P(c_uint64), _P(c_size_t)
_PDATA = c_void_p  # opaque hyq_shadow_data *
_SIGS = {
    "hyq_shadow_sample_bases": (c_int, [c_int32, c_size_t, c_uint64, _PU8]),
    "hyq_shadow_from_bitstrings": (c_int, [c_int32, c_size_t, c_uint64, _PU8, _PU64, c_uint32, _P(_PDATA)]),
    "hyq_shadow_from_counts": (c_int, [c_int32, c_size_t, c_uint64, _PU8, _PSZ, _PU64, _PU64, c_uint32, _P(_PDATA)]),
    "hyq_shadow_data_destroy": (None, [_PDATA]),
    "hyq_shadow_data_info": (c_int, [_PDATA, _P(HyqShadowInfo)]),
    "hyq_shadow_data_bases": (_PU8, [_PDATA]),
    "hyq_shadow_data_row": (c_int, [_PDATA, c_size_t, _PSZ, _P(_PU64), _P(_PU64)]),
    "hyq_shadow_status_text": (c_char_p, [c_int]),
    "hyq_shadow_collect_options_init": (None, [_P(HyqShadowCollectOptions)]),
    "hyq_shadow_collector_new": (_P(_abi.HyqAlg), [_PCIRC, _PD, _PU8, _P(HyqShadowCollectOptions)]),
    "hyq_shadow_collector_take": (_PDATA, [_P(_abi.HyqAlg)]),
    "hyq_shadow_est_options_init": (None, [_P(HyqShadowEstOptions)]),
    "hyq_shadow_estimate_pauli": (c_int, [_PDATA, c_uint64, c_uint64, _P(HyqShadowEstOptions), _P(HyqShadowEstimate)]),
    "hyq_shadow_estimate_observable": (c_int, [_PDATA, _P(_abi.HyqObservable), _P(HyqShadowEstOptions),
                                               _P(HyqShadowEstimate)]),
    "hyq_shadow_1rdm": (c_int, [_PDATA, _P(HyqShadowEstOptions), _PD, _PD]),
    "hyq_shadow_krdm": (c_int, [_PDATA, _P(c_int32), c_int32, c_int32, _P(HyqShadowEstOptions), _PD]),
    "hyq_shadow_snapshot_factors": (c_int, [_PDATA, c_size_t, c_uint64, _PD]),
    "hyq_shadow_purity": (c_int, [_PDATA, c_uint64, c_int32, _P(HyqShadowEstimate)]),
    "hyq_shadow_renyi2": (c_int, [_PDATA, c_uint64, c_int32, c_int32, _P(HyqShadowRenyi2)]),
    "hyq_shadow_overlap": (c_int, [_PDATA, _PDATA, c_uint64, c_int32, c_int32, _P(HyqShadowEstimate)]),
    "hyq_shadow_reconstruct_dense": (c_int, [_PDATA, _P(c_int32), c_int32, c_int32, _PD]),
}
#: False if the loaded libhyq predates r022a
HAVE_SHADOW_SYMBOLS = all(hasattr(lib, s) for s in _SIGS)
if HAVE_SHADOW_SYMBOLS:
    for _name, (_res, _args) in _SIGS.items():
        _f = getattr(lib, _name)
        _f.restype, _f.argtypes = _res, _args


def _layout_check() -> None:
    """Import-time ABI layout checks: C struct_size (init / info) == ctypes sizeof, fixed LP64 output sizes."""
    if not HAVE_SHADOW_SYMBOLS:
        return
    o = HyqShadowCollectOptions()
    lib.hyq_shadow_collect_options_init(byref(o))
    e = HyqShadowEstOptions()
    lib.hyq_shadow_est_options_init(byref(e))
    for what, got, want in (("hyq_shadow_collect_options", o.struct_size, ctypes.sizeof(HyqShadowCollectOptions)),
                            ("hyq_shadow_est_options", e.struct_size, ctypes.sizeof(HyqShadowEstOptions))):
        if got != want:
            raise ImportError("hyq.shadows: %s C sizeof %d != ctypes %d" % (what, got, want))
    if ctypes.sizeof(HyqShadowEstimate) != 48 or ctypes.sizeof(HyqShadowRenyi2) != 80 or \
            ctypes.sizeof(HyqShadowInfo) != 40 or HyqShadowRenyi2.purity.offset != 32:
        raise ImportError("hyq.shadows: output struct layout mismatch")


_layout_check()


def _require() -> None:
    if not HAVE_SHADOW_SYMBOLS:
        raise HyqError(_abi.HYQ_E_UNSUPPORTED, "this libhyq predates r022a (no hyq_shadow_* symbols)")


def _fail(rc: int, what: str):
    raise HyqError(rc, "%s: %s" % (what, lib.hyq_shadow_status_text(rc).decode()))


@dataclass(frozen=True)
class ShadowEstimate:
    mean: float
    var_mean: float
    ci_low: float
    ci_high: float
    hits: int
    flags: int

    @property
    def std_error(self) -> float:
        return math.sqrt(self.var_mean) if self.var_mean >= 0.0 else float("nan")

    @classmethod
    def _of(cls, e: HyqShadowEstimate) -> "ShadowEstimate":
        return cls(float(e.mean), float(e.var_mean), float(e.ci_low), float(e.ci_high), int(e.hits), int(e.flags))


@dataclass(frozen=True)
class Renyi2Result:
    s2_bits: float
    purity_raw: float
    purity_used: float
    was_clamped: bool
    purity: ShadowEstimate


def _nq(n) -> int:
    return _abi.check_int("nqubits", n, 1, HYQ_SHADOW_MAX_QUBITS)


def _bases_array(nqubits: int, bases) -> Tuple[ctypes.Array, int]:
    """rows of n basis values in {1, 2, 3} -> (uint8 array, S)."""
    rows = [list(r) for r in bases]
    if not rows:
        raise ValueError("bases needs at least one row")
    flat = []
    for s, r in enumerate(rows):
        if len(r) != nqubits:
            raise ValueError("bases row %d has %d entries, expected nqubits = %d" % (s, len(r), nqubits))
        for v in r:
            if isinstance(v, bool) or not isinstance(v, int) or v not in (1, 2, 3):
                raise ValueError("basis values must be HYQ_SHADOW_X / Y / Z (1 / 2 / 3), got %r in row %d" % (v, s))
            flat.append(v)
    return (c_uint8 * len(flat))(*flat), len(rows)


def sample_bases(nqubits: int, n_snapshots: int, seed: int = 1) -> List[List[int]]:
    """hyq_shadow_sample_bases: keyed, exactly uniform X / Y / Z rows."""
    _require()
    n = _nq(nqubits)
    S = _abi.check_int("n_snapshots", n_snapshots, 1, (1 << 40))
    buf = (c_uint8 * (S * n))()
    rc = lib.hyq_shadow_sample_bases(n, S, _abi.check_int("seed", seed, 0, U64), buf)
    if rc < 0:
        _fail(rc, "hyq_shadow_sample_bases")
    return [list(buf[s * n:(s + 1) * n]) for s in range(S)]


def _qubits(nq: int, qubits: Sequence[int], lo: int, hi: int, what: str) -> List[int]:
    qs = list(qubits)
    if not lo <= len(qs) <= hi:
        raise ValueError("%s needs %d..%d qubits, got %d" % (what, lo, hi, len(qs)))
    for q in qs:
        _abi.check_int("qubit", q, 0, nq - 1)
    if len(set(qs)) != len(qs):
        raise ValueError("%s qubits must be distinct: %r" % (what, qs))
    return qs


def _matrix(buf, d: int) -> List[List[complex]]:
    return [[complex(buf[2 * (i * d + j)], buf[2 * (i * d + j) + 1]) for j in range(d)] for i in range(d)]


def _pauli_xz(nq: int, pauli) -> Tuple[int, int]:
    if isinstance(pauli, str):
        if len(pauli) > nq:
            raise ValueError("Pauli label %r longer than nqubits = %d" % (pauli, nq))
        return pauli_label(pauli)
    x, z = pauli
    lim = (1 << nq) - 1
    return _abi.check_int("x", x, 0, lim), _abi.check_int("z", z, 0, lim)


class ShadowData(Handle):
    """Owns one hyq_shadow_data *. Build with from_bitstrings / from_counts, or get one from shadow_collect /
    ShadowCollector.take()."""

    def __init__(self, raw: int, what: str = "hyq_shadow_data"):
        if not raw:
            raise HyqError(_abi.HYQ_E_ARG, "%s: NULL shadow data" % what)
        self._init_handle(c_void_p(raw), what)
        inf = HyqShadowInfo()
        lib.hyq_shadow_data_info(self._raw, byref(inf))
        self.nqubits, self.n_snapshots, self.reps = int(inf.nqubits), int(inf.n_snapshots), int(inf.reps)
        self.nnz, self.flags = int(inf.nnz), int(inf.flags)

    def _free(self, raw) -> None:
        lib.hyq_shadow_data_destroy(raw)

    @property
    def ptr(self):
        self._check_usable()
        return self._raw

    @classmethod
    def from_bitstrings(cls, nqubits: int, bases, shots, flags: int = 0) -> "ShadowData":
        """shots: one row of `reps` bitstrings per basis setting (bit q = qubit q)."""
        _require()
        n = _nq(nqubits)
        b, S = _bases_array(n, bases)
        rows = [list(r) for r in shots]
        if len(rows) != S:
            raise ValueError("shots has %d rows, bases has %d" % (len(rows), S))
        reps = len(rows[0]) if rows else 0
        if reps < 1 or any(len(r) != reps for r in rows):
            raise ValueError("every shots row needs the same reps >= 1 bitstrings")
        flat = [_abi.check_int("bitstring", v, 0, (1 << n) - 1) for r in rows for v in r]
        arr = (c_uint64 * len(flat))(*flat)
        out = c_void_p()
        rc = lib.hyq_shadow_from_bitstrings(n, S, reps, b, arr, _abi.check_int("flags", flags, 0, (1 << 32) - 1), byref(out))
        if rc < 0:
            _fail(rc, "hyq_shadow_from_bitstrings")
        return cls(out.value, "hyq_shadow_from_bitstrings")

    @classmethod
    def from_counts(cls, nqubits: int, bases, rows: Sequence[Dict[int, int]], flags: int = 0) -> "ShadowData":
        """rows: one {bitstring: count} histogram per basis setting, every row summing to the same reps."""
        _require()
        n = _nq(nqubits)
        b, S = _bases_array(n, bases)
        hs = [dict(r) for r in rows]
        if len(hs) != S:
            raise ValueError("rows has %d histograms, bases has %d" % (len(hs), S))
        keys, counts, rp = [], [], [0]
        for s, h in enumerate(hs):
            if not h:
                raise ValueError("histogram %d is empty" % s)
            for k in sorted(h):
                keys.append(_abi.check_int("bitstring", k, 0, (1 << n) - 1))
                counts.append(_abi.check_int("count", h[k], 1, U64))
            rp.append(len(keys))
        reps = sum(counts[rp[0]:rp[1]])
        for s in range(S):
            if sum(counts[rp[s]:rp[s + 1]]) != reps:
                raise ValueError("histogram %d sums to %d, histogram 0 to %d (reps must be uniform)" %
                                 (s, sum(counts[rp[s]:rp[s + 1]]), reps))
        if reps > U64:
            raise ValueError("reps overflows uint64")
        out = c_void_p()
        rc = lib.hyq_shadow_from_counts(n, S, reps, b, (c_size_t * len(rp))(*rp), (c_uint64 * len(keys))(*keys),
                                        (c_uint64 * len(counts))(*counts),
                                        _abi.check_int("flags", flags, 0, (1 << 32) - 1), byref(out))
        if rc < 0:
            _fail(rc, "hyq_shadow_from_counts")
        return cls(out.value, "hyq_shadow_from_counts")

    # ---------------------------------------------------------------- inspection
    @property
    def bases(self) -> List[List[int]]:
        p = lib.hyq_shadow_data_bases(self.ptr)
        n = self.nqubits
        return [[int(p[s * n + q]) for q in range(n)] for s in range(self.n_snapshots)]

    def row(self, snap_idx: int) -> Dict[int, int]:
        s = _abi.check_int("snap_idx", snap_idx, 0, self.n_snapshots - 1)
        nk, kp, cp = c_size_t(), _PU64(), _PU64()
        rc = lib.hyq_shadow_data_row(self.ptr, s, byref(nk), byref(kp), byref(cp))
        if rc < 0:
            _fail(rc, "hyq_shadow_data_row")
        return {int(kp[j]): int(cp[j]) for j in range(nk.value)}

    # ---------------------------------------------------------------- path (a)
    def _est_opts(self, mom_k: int, alpha: float, ro_u, ro_d, pins: list) -> HyqShadowEstOptions:
        o = HyqShadowEstOptions()
        lib.hyq_shadow_est_options_init(byref(o))
        o.mom_k = _abi.check_int("mom_k", mom_k, 1, min(self.n_snapshots, 2 ** 31 - 1))
        a = _abi.check_float("alpha", alpha)
        if not 0.0 < a < 1.0:
            raise ValueError("alpha must be in (0, 1)")
        o.alpha = a
        if (ro_u is None) != (ro_d is None):
            raise ValueError("ro_u and ro_d must be given together")
        if ro_u is not None:
            u, d = [_abi.check_float("ro_u", v) for v in ro_u], [_abi.check_float("ro_d", v) for v in ro_d]
            if len(u) != self.nqubits or len(d) != self.nqubits:
                raise ValueError("ro_u / ro_d need nqubits = %d entries" % self.nqubits)
            for q in range(self.nqubits):
                if not (0.0 <= u[q] <= 1.0 and 0.0 <= d[q] <= 1.0 and u[q] + d[q] < 1.0):
                    raise ValueError("readout rates on qubit %d must be in [0, 1] with ro_u + ro_d < 1" % q)
            au, ad = (c_double * len(u))(*u), (c_double * len(d))(*d)
            pins += [au, ad]
            o.ro_u, o.ro_d = ctypes.cast(au, _PD), ctypes.cast(ad, _PD)
        return o

    def estimate_pauli(self, pauli, *, mom_k: int = 1, alpha: float = 0.05, ro_u=None, ro_d=None) -> ShadowEstimate:
        """pauli: Qiskit-order label ('XIZ': X on qubit 2) or an (x, z) bitmask pair."""
        x, z = _pauli_xz(self.nqubits, pauli)
        pins: list = []
        o = self._est_opts(mom_k, alpha, ro_u, ro_d, pins)
        e = HyqShadowEstimate()
        rc = lib.hyq_shadow_estimate_pauli(self.ptr, x, z, byref(o), byref(e))
        if rc < 0:
            _fail(rc, "hyq_shadow_estimate_pauli")
        return ShadowEstimate._of(e)

    def estimate_observable(self, obs: Observable, *, mom_k: int = 1, alpha: float = 0.05, ro_u=None,
                            ro_d=None) -> ShadowEstimate:
        """Median-of-means over the per-snapshot sum of all terms (identity terms add their constant)."""
        if not isinstance(obs, Observable):
            raise TypeError("obs must be a hyq Observable, got %r" % type(obs).__name__)
        lim = (1 << self.nqubits) - 1
        for x, z, _ in obs.terms:
            if (x | z) & ~lim:
                raise ValueError("observable acts on a qubit >= nqubits = %d" % self.nqubits)
        pins: list = []
        o = self._est_opts(mom_k, alpha, ro_u, ro_d, pins)
        e = HyqShadowEstimate()
        rc = lib.hyq_shadow_estimate_observable(self.ptr, obs.ptr, byref(o), byref(e))
        if rc < 0:
            _fail(rc, "hyq_shadow_estimate_observable")
        return ShadowEstimate._of(e)

    def one_rdm(self, *, mom_k: int = 1, ro_u=None, ro_d=None) -> Tuple[List[Tuple[float, float, float]], List[List[List[complex]]]]:
        """(Bloch vectors [(x, y, z)] per qubit, 2x2 density matrices per qubit)."""
        pins: list = []
        o = self._est_opts(mom_k, 0.05, ro_u, ro_d, pins)
        n = self.nqubits
        b, r = (c_double * (3 * n))(), (c_double * (8 * n))()
        rc = lib.hyq_shadow_1rdm(self.ptr, byref(o), b, r)
        if rc < 0:
            _fail(rc, "hyq_shadow_1rdm")
        bloch = [(b[3 * q], b[3 * q + 1], b[3 * q + 2]) for q in range(n)]
        mats = [[[complex(r[8 * q + 2 * (2 * i + j)], r[8 * q + 2 * (2 * i + j) + 1]) for j in range(2)] for i in range(2)]
                for q in range(n)]
        return bloch, mats

    def krdm(self, qubits: Sequence[int], *, project_cptp: bool = False, mom_k: int = 1, ro_u=None,
             ro_d=None) -> List[List[complex]]:
        qs = _qubits(self.nqubits, qubits, 1, 4, "krdm")
        pins: list = []
        o = self._est_opts(mom_k, 0.05, ro_u, ro_d, pins)
        d = 1 << len(qs)
        buf = (c_double * (2 * d * d))()
        rc = lib.hyq_shadow_krdm(self.ptr, (c_int32 * len(qs))(*qs), len(qs), _flag("project_cptp", project_cptp), byref(o), buf)
        if rc < 0:
            _fail(rc, "hyq_shadow_krdm")
        return _matrix(buf, d)

    # ---------------------------------------------------------------- path (b)
    def snapshot_factors(self, snap_idx: int, rep_idx: int = 0) -> List[List[List[complex]]]:
        """Per qubit the 2x2 factor (I + 3 s P) / 2 of shot rep_idx (ascending-key order) of setting snap_idx."""
        s = _abi.check_int("snap_idx", snap_idx, 0, self.n_snapshots - 1)
        r = _abi.check_int("rep_idx", rep_idx, 0, self.reps - 1)
        n = self.nqubits
        buf = (c_double * (8 * n))()
        rc = lib.hyq_shadow_snapshot_factors(self.ptr, s, r, buf)
        if rc < 0:
            _fail(rc, "hyq_shadow_snapshot_factors")
        return [[[complex(buf[8 * q + 2 * (2 * i + j)], buf[8 * q + 2 * (2 * i + j) + 1]) for j in range(2)] for i in range(2)]
                for q in range(n)]

    def _mask(self, qubits: Sequence[int]) -> int:
        m = 0
        for q in _qubits(self.nqubits, qubits, 1, self.nqubits, "subsystem"):
            m |= 1 << q
        return m

    def purity(self, qubits: Sequence[int], *, mom_k: int = 1) -> ShadowEstimate:
        """Tr(rho_A^2): U-statistic over distinct settings (needs n_snapshots >= 2 mom_k)."""
        k = _abi.check_int("mom_k", mom_k, 1, 2 ** 31 - 1)
        if self.n_snapshots < 2 * k:
            raise ValueError("purity needs n_snapshots >= 2 mom_k (%d < %d)" % (self.n_snapshots, 2 * k))
        e = HyqShadowEstimate()
        rc = lib.hyq_shadow_purity(self.ptr, self._mask(qubits), k, byref(e))
        if rc < 0:
            _fail(rc, "hyq_shadow_purity")
        return ShadowEstimate._of(e)

    def renyi2(self, qubits: Sequence[int], *, mom_k: int = 1, clamp_physical: bool = True) -> Renyi2Result:
        k = _abi.check_int("mom_k", mom_k, 1, 2 ** 31 - 1)
        if self.n_snapshots < 2 * k:
            raise ValueError("renyi2 needs n_snapshots >= 2 mom_k (%d < %d)" % (self.n_snapshots, 2 * k))
        r = HyqShadowRenyi2()
        rc = lib.hyq_shadow_renyi2(self.ptr, self._mask(qubits), k, _flag("clamp_physical", clamp_physical), byref(r))
        if rc < 0:
            raise HyqError(rc, "hyq_shadow_renyi2: %s (purity_raw = %r)" % (lib.hyq_shadow_status_text(rc).decode(),
                                                                         float(r.purity_raw)))
        return Renyi2Result(float(r.s2_bits), float(r.purity_raw), float(r.purity_used), bool(r.was_clamped),
                            ShadowEstimate._of(r.purity))

    def overlap(self, other: "ShadowData", qubits: Sequence[int], *, mom_k: int = 1,
                shared_bases: Union[str, int] = "auto") -> ShadowEstimate:
        """Tr(rho_A sigma_A); shared_bases 'auto' / 'shared' / 'independent' (shared omits the s == t pairs)."""
        if not isinstance(other, ShadowData):
            raise TypeError("other must be a ShadowData, got %r" % type(other).__name__)
        # Trap #47: shared_bases=False must not alias HYQ_SHADOW_BASES_AUTO (== 0); only the names or exact ints
        if isinstance(shared_bases, str):
            pol = _POLICY.get(shared_bases)
        elif isinstance(shared_bases, int) and not isinstance(shared_bases, bool):
            pol = shared_bases
        else:
            raise TypeError("shared_bases must be 'auto', 'shared', 'independent' or HYQ_SHADOW_BASES_* (an int; bool "
                            "refused), got %r" % type(shared_bases).__name__)
        if pol not in (0, 1, 2):
            raise ValueError("shared_bases must be 'auto', 'shared' or 'independent'")
        m = self._mask(qubits)
        if m >> other.nqubits:
            raise ValueError("subsystem exceeds the other shadow's %d qubits" % other.nqubits)
        e = HyqShadowEstimate()
        rc = lib.hyq_shadow_overlap(self.ptr, other.ptr, m, _abi.check_int("mom_k", mom_k, 1, 2 ** 31 - 1), pol, byref(e))
        if rc < 0:
            _fail(rc, "hyq_shadow_overlap")
        return ShadowEstimate._of(e)

    def reconstruct_dense(self, qubits: Sequence[int], *, project_cptp: bool = False) -> List[List[complex]]:
        qs = _qubits(self.nqubits, qubits, 1, 10, "reconstruct_dense")
        d = 1 << len(qs)
        buf = (c_double * (2 * d * d))()
        rc = lib.hyq_shadow_reconstruct_dense(self.ptr, (c_int32 * len(qs))(*qs), len(qs), _flag("project_cptp", project_cptp), buf)
        if rc < 0:
            _fail(rc, "hyq_shadow_reconstruct_dense")
        return _matrix(buf, d)

    def __repr__(self) -> str:
        if self.closed:
            return "ShadowData(closed)"
        return "ShadowData(nqubits=%d, n_snapshots=%d, reps=%d, nnz=%d, flags=0x%x)" % (
            self.nqubits, self.n_snapshots, self.reps, self.nnz, self.flags)


class ShadowCollector(Algorithm):
    """hyq_shadow_collector_new as an Algorithm: run it with hyq.run / run_python_loop, then take() the data."""

    def __init__(self, circuit, *, theta: Optional[Sequence[float]] = None, bases=None, n_snapshots: int = 1000,
                 reps: int = 1, fold: int = 1, seed: int = 1, max_items_per_request: int = 1024):
        _require()
        pins: list = []
        cp = _circuit_ptr(circuit, pins)
        n, npar = int(cp.contents.nqubits), int(cp.contents.nparams)
        if not 1 <= n <= HYQ_SHADOW_MAX_QUBITS:
            raise ValueError("circuit has %d qubits; shadows support 1..62" % n)
        th = None
        if npar > 0:
            if theta is None or len(theta) != npar:
                raise ValueError("theta needs exactly nparams = %d values" % npar)
            vals = [_abi.check_float("theta", v) for v in theta]
            if not all(math.isfinite(v) for v in vals):
                raise ValueError("theta values must be finite")
            th = _abi.doubles(vals)
        elif theta:
            raise ValueError("circuit has no parameters; theta must be empty")
        o = HyqShadowCollectOptions()
        lib.hyq_shadow_collect_options_init(byref(o))
        o.n_snapshots = _abi.check_int("n_snapshots", n_snapshots, 1, 1 << 40)
        o.reps = _abi.check_int("reps", reps, 1, U64 // o.n_snapshots)
        f = _abi.check_int("fold", fold, 1, 2 ** 31 - 1)
        if f % 2 == 0:
            raise ValueError("fold must be odd")
        o.fold, o.seed = f, _abi.check_int("seed", seed, 0, U64)
        o.max_items_per_request = _abi.check_int("max_items_per_request", max_items_per_request, 0, 1 << 40)
        b = None
        if bases is not None:
            b, S = _bases_array(n, bases)
            if S != o.n_snapshots:
                raise ValueError("bases has %d rows, n_snapshots = %d" % (S, o.n_snapshots))
        raw = lib.hyq_shadow_collector_new(cp, ctypes.cast(th, _PD) if th is not None else None, b, byref(o))
        super().__init__(raw, "hyq_shadow_collector_new", tuple(pins) + (th, b, o))
        self.nqubits, self.n_snapshots, self.reps = n, int(o.n_snapshots), int(o.reps)

    def take(self) -> ShadowData:
        """The collected data (ownership moves to the returned ShadowData); HyqError if not done or taken."""
        raw = lib.hyq_shadow_collector_take(self.ptr)
        if not raw:
            raise HyqError(_abi.HYQ_E_ARG, "hyq_shadow_collector_take: not done yet, failed, or already taken")
        return ShadowData(raw, "hyq_shadow_collector_take")


def shadow_collect(circuit, backend: Backend, *, theta: Optional[Sequence[float]] = None, bases=None, budget=None,
                   **options) -> ShadowData:
    """Collect a shadow of circuit (optionally at theta) on any Backend; options as ShadowCollector."""
    from .algorithms import run
    if not isinstance(backend, Backend):
        raise TypeError("backend must be a hyq Backend, got %r" % type(backend).__name__)
    col = ShadowCollector(circuit, theta=theta, bases=bases, **options)
    try:
        run(col, backend, budget)
        return col.take()
    finally:
        col.close()


__all__ = ["HYQ_SHADOW_BASES_AUTO", "HYQ_SHADOW_BASES_INDEPENDENT", "HYQ_SHADOW_BASES_SHARED", "HYQ_SHADOW_X",
           "HYQ_SHADOW_Y", "HYQ_SHADOW_Z", "Renyi2Result", "ShadowCollector", "ShadowData", "ShadowEstimate",
           "sample_bases", "shadow_collect"]
