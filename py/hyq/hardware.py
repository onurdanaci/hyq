"""Strict loader for hardware_configs/*/hardware.json -> pinned `hyq_hardware` (device.h)."""
from __future__ import annotations

import ctypes
import json
import math
from ctypes import POINTER, c_double, c_int32
from pathlib import Path

from . import _abi

#: the exact 21-key whitelist; anything else is rejected
KEYS = frozenset({"device_name", "calibration_timestamp", "native_gates", "native_mask", "nqubits", "npairs",
                  "virtual_rz", "temperature_k", "freq_ghz", "T1", "T2", "T2star", "eps1", "t1", "ro_u", "ro_d",
                  "pairs", "eps2", "t2", "gst_ptm1", "gst_ptm2"})
REQUIRED = frozenset({"device_name", "calibration_timestamp", "nqubits", "npairs", "T1", "T2", "eps1", "t1", "ro_u",
                      "ro_d", "pairs", "eps2", "t2"})
#: per-qubit arrays (length nqubits), per-pair arrays (length npairs), and the long tables
QUBIT_ARRAYS = ("freq_ghz", "T1", "T2", "T2star", "eps1", "t1", "ro_u", "ro_d")
PAIR_ARRAYS = ("eps2", "t2")
#: optional pointer arrays: JSON null (or absent) leaves the C pointer NULL
OPTIONAL_ARRAYS = frozenset({"freq_ghz", "T2star", "gst_ptm1", "gst_ptm2"})
#: physical ranges (lo, hi, lo_inclusive): times > 0, durations / frequencies >= 0, probabilities in [0, 1]
RANGES = {"freq_ghz": (0.0, math.inf, True), "T1": (0.0, math.inf, False), "T2": (0.0, math.inf, False),
          "T2star": (0.0, math.inf, False), "t1": (0.0, math.inf, True), "t2": (0.0, math.inf, True),
          "eps1": (0.0, 1.0, True), "eps2": (0.0, 1.0, True), "ro_u": (0.0, 1.0, True), "ro_d": (0.0, 1.0, True)}
NATIVE_GATE_BITS = {name: bit for bit, name in enumerate(_abi.GATES) if name != "PAULI_ROT"}  # H = 0 .. RZZ = 16
ALLOWED_MASK = (1 << 17) - 1


def _int(key: str, v, lo: int, hi: int) -> int:
    if isinstance(v, bool) or not isinstance(v, int):
        raise ValueError("hardware.json: %s must be an integer (bool is rejected), got %r" % (key, type(v).__name__))
    if not lo <= v <= hi:
        raise ValueError("hardware.json: %s = %d outside [%d, %d]" % (key, v, lo, hi))
    return v


def _num(key: str, v) -> float:
    if isinstance(v, bool) or not isinstance(v, (int, float)):
        raise ValueError("hardware.json: %s must be a number (bool is rejected), got %r" % (key, type(v).__name__))
    f = float(v)
    if not math.isfinite(f):
        raise ValueError("hardware.json: %s must be finite" % key)
    return f


def _array(key: str, v, n: int, kind=float) -> list:
    if not isinstance(v, list):
        raise ValueError("hardware.json: %s must be an array" % key)
    if len(v) != n:
        raise ValueError("hardware.json: %s has %d entries, expected %d" % (key, len(v), n))
    if kind is int:
        return [_int("%s[%d]" % (key, i), e, -2 ** 31, 2 ** 31 - 1) for i, e in enumerate(v)]
    out = [_num("%s[%d]" % (key, i), e) for i, e in enumerate(v)]
    if key in RANGES:
        lo, hi, inc = RANGES[key]
        for i, e in enumerate(out):
            if not ((e >= lo if inc else e > lo) and e <= hi):
                raise ValueError("hardware.json: %s[%d] = %r outside its physical range %s%g, %g]"
                                 % (key, i, e, "[" if inc else "(", lo, hi))
    return out


def _text(key: str, v, max_bytes: int) -> bytes:
    if not isinstance(v, str):
        raise ValueError("hardware.json: %s must be a string" % key)
    b = v.encode("utf-8")
    if len(b) > max_bytes or b"\0" in b:
        raise ValueError("hardware.json: %s must be <= %d UTF-8 bytes without NUL" % (key, max_bytes))
    return b


class Hardware:
    """Validated calibration table. `ptr` is a POINTER(hyq_hardware); every backing array is pinned on this object."""

    def __init__(self, data: dict, source: str = "<dict>"):
        if not isinstance(data, dict):
            raise ValueError("hardware.json: top level must be an object")
        data = {k: v for k, v in data.items() if not (v is None and k in OPTIONAL_ARRAYS)}
        unknown = sorted(set(data) - KEYS)
        if unknown:
            raise ValueError("hardware.json: unknown key(s) %s in %s" % (", ".join(unknown), source))
        missing = sorted(REQUIRED - set(data))
        if missing:
            raise ValueError("hardware.json: missing key(s) %s in %s" % (", ".join(missing), source))
        if "native_gates" not in data and "native_mask" not in data:
            raise ValueError("hardware.json: one of native_gates / native_mask is required")
        nq = _int("nqubits", data["nqubits"], 1, 62)
        npairs = _int("npairs", data["npairs"], 0, 1 << 20)
        mask = None
        if "native_gates" in data:
            g = data["native_gates"]
            if not isinstance(g, list) or not all(isinstance(x, str) for x in g):
                raise ValueError("hardware.json: native_gates must be an array of gate names")
            bad = [x for x in g if x not in NATIVE_GATE_BITS]
            if bad:
                raise ValueError("hardware.json: native_gates has non-native or unknown gate(s) %s" % bad)
            mask = 0
            for x in g:
                mask |= 1 << NATIVE_GATE_BITS[x]
        if "native_mask" in data:
            m = _int("native_mask", data["native_mask"], 0, 2 ** 32 - 1)
            if m & ~ALLOWED_MASK:
                raise ValueError("hardware.json: native_mask sets bit HYQ_PAULI_ROT (17) or >= 18 (0x%x)" % m)
            if mask is not None and m != mask:
                raise ValueError("hardware.json: native_mask 0x%x disagrees with native_gates (0x%x)" % (m, mask))
            mask = m
        if mask == 0:
            raise ValueError("hardware.json: the native gate set is empty")
        self.name = data["device_name"]
        hw = _abi.HyqHardware()
        hw.device_name = _text("device_name", data["device_name"], 63)
        hw.calibration_timestamp = _text("calibration_timestamp", data["calibration_timestamp"], 31)
        hw.nqubits, hw.npairs, hw.native_mask = nq, npairs, mask
        hw.virtual_rz = _int("virtual_rz", data.get("virtual_rz", 0), 0, 1)
        hw.temperature_k = _num("temperature_k", data.get("temperature_k", 0.0))
        self._pins = {}
        for key in QUBIT_ARRAYS:
            if key in data:
                setattr(hw, key, self._pin(key, _array(key, data[key], nq), c_double))
        pairs = _array("pairs", data["pairs"], 2 * npairs, int)
        if any(not 0 <= q < nq for q in pairs) or any(pairs[2 * i] == pairs[2 * i + 1] for i in range(npairs)):
            raise ValueError("hardware.json: pairs must hold distinct qubit indices in [0, nqubits)")
        edges = [tuple(pairs[2 * i:2 * i + 2]) for i in range(npairs)]  # directed: (a, b) and (b, a) are distinct
        if len(set(edges)) != npairs:
            raise ValueError("hardware.json: duplicate directed coupler in pairs")
        hw.pairs = self._pin("pairs", pairs, c_int32)
        for key in PAIR_ARRAYS:
            setattr(hw, key, self._pin(key, _array(key, data[key], npairs), c_double))
        if "gst_ptm1" in data:
            hw.gst_ptm1 = self._pin("gst_ptm1", _array("gst_ptm1", data["gst_ptm1"], 16 * nq), c_double)
        if "gst_ptm2" in data:
            hw.gst_ptm2 = self._pin("gst_ptm2", _array("gst_ptm2", data["gst_ptm2"], 256 * npairs), c_double)
        self._hw = hw
        self.ptr = ctypes.pointer(hw)
        self.nqubits, self.npairs, self.native_mask = nq, npairs, mask

    def _pin(self, key: str, values: list, ctype):
        arr = (ctype * max(1, len(values)))(*values)
        self._pins[key] = arr
        return ctypes.cast(arr, POINTER(ctype))

    @property
    def struct(self) -> _abi.HyqHardware:
        return self._hw

    @classmethod
    def from_json(cls, path) -> "Hardware":
        p = Path(path)
        if p.is_dir():
            p = p / "hardware.json"
        with open(p, "r", encoding="utf-8") as fh:
            return cls(json.load(fh), str(p))

    def __repr__(self) -> str:
        return "Hardware(%r, nqubits=%d, npairs=%d, native_mask=0x%x)" % (self.name, self.nqubits, self.npairs,
                                                                          self.native_mask)


def load(path) -> Hardware:
    return Hardware.from_json(path)
