"""Quantum natural gradient, McLachlan VarQITE and shadow-pool ADAPT-VQE (r023c, include/hyq/adaptive.h).

    import hyq
    q = hyq.QNG(ansatz, H, theta0, metric="block_diag", step_size=0.2, max_steps=60)
    r = hyq.run(q, backend); q.trajectory()                      # [E_0 .. E_K]
    v = hyq.VarQITE(ansatz, H, theta0, step_size=0.01, max_steps=150, grad_tol=0.0)   # dtau = step_size
    a = hyq.ShadowAdapt(ref, H, pool, use_exact_gradients=True, inner="cobyla")
    r = hyq.run(a, backend); a.history(); a.circuit()            # [(pool index, max |g|, E)], OwnedCircuit

Reports: QNG / VarQITE values = [E_final, theta_final...], error = ||grad E||_inf at the final point;
ShadowAdapt values = [E_final, theta_0 .. theta_{m-1}], error = max_k |g_k| at the last screening. Options are
validated strictly: bools are refused for integer fields and 0 / 1 switches accept only bool / 0 / 1 (Trap #47),
integers are range-checked (Trap #38).
"""
from __future__ import annotations

import ctypes
import math
from ctypes import POINTER, Structure, byref, c_double, c_int, c_int32, c_size_t, c_uint64, c_void_p
from typing import List, Optional, Sequence, Tuple

from . import _abi
from .algorithms import Algorithm, Observable
from .backends import _PCIRC
from .primitives import OwnedCircuit, _cp
from .report import HyqError

lib = _abi.lib

HYQ_METRIC_DIAG, HYQ_METRIC_BLOCK_DIAG, HYQ_METRIC_FULL = 1, 2, 3
HYQ_ADAPT_INNER_COBYLA, HYQ_ADAPT_INNER_SPSA, HYQ_ADAPT_INNER_CMAES, HYQ_ADAPT_INNER_QNG = 1, 2, 3, 4
#: r025b grad.h inner optimizers (5..9): L-BFGS / Adam on exact untied PSR gradients (hyq_grad_vqe), Rotosolve and
#: 2-SPSA (hyq_vqe), QN-SPSA (hyq_qnspsa)
HYQ_ADAPT_INNER_LBFGS_PSR, HYQ_ADAPT_INNER_ADAM_PSR, HYQ_ADAPT_INNER_ROTOSOLVE = 5, 6, 7
HYQ_ADAPT_INNER_SPSA2, HYQ_ADAPT_INNER_QNSPSA = 8, 9
_METRIC = {"diag": 1, "block_diag": 2, "full": 3}
_OVERLAP = {"adjoint": 1, "destructive_swap": 2, "swap_test": 3}
_INNER = {"cobyla": 1, "spsa": 2, "cmaes": 3, "qng": 4, "lbfgs_psr": 5, "adam_psr": 6, "rotosolve": 7, "spsa2": 8,
          "qnspsa": 9}


class HyqQngOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("metric_kind", c_int32), ("overlap_mode", c_int32),
                ("group_commuting", c_int32), ("clip_psd", c_int32), ("enforce_monotonic", c_int32),
                ("max_backtracks", c_int32), ("max_steps", c_size_t), ("step_size", c_double),
                ("reg_lambda", c_double), ("grad_tol", c_double), ("shots_per_group", c_uint64),
                ("metric_shots", c_uint64), ("seed", c_uint64)]


class HyqShadowAdaptOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("max_ops", c_size_t), ("use_exact_gradients", c_int32),
                ("allow_repeat_adjacent", c_int32), ("mom_k", c_int32), ("inner_opt_kind", c_int32),
                ("inner_max_evals", c_size_t), ("n_snapshots", c_size_t), ("shadow_reps", c_uint64),
                ("inner_shots_per_group", c_uint64), ("group_commuting", c_int32), ("fold", c_int32),
                ("grad_tol", c_double), ("inner_rhobeg", c_double), ("ro_u", POINTER(c_double)),
                ("ro_d", POINTER(c_double)), ("seed", c_uint64)]


_P = POINTER
_PD = _P(c_double)
_PA = _P(_abi.HyqAlg)
_SIGS = {
    "hyq_qng_options_init": (None, [_P(HyqQngOptions)]),
    "hyq_varqite_options_init": (None, [_P(HyqQngOptions)]),
    "hyq_shadow_adapt_options_init": (None, [_P(HyqShadowAdaptOptions)]),
    "hyq_qng_new": (_PA, [_PCIRC, _P(_abi.HyqObservable), _PD, _P(HyqQngOptions)]),
    "hyq_varqite_new": (_PA, [_PCIRC, _P(_abi.HyqObservable), _PD, _P(HyqQngOptions)]),
    "hyq_shadow_adapt_new": (_PA, [_PCIRC, _P(_abi.HyqObservable), _P(_abi.HyqObservable), c_size_t,
                                   _P(HyqShadowAdaptOptions)]),
    "hyq_qng_trajectory": (c_int, [_PA, _P(c_size_t), _P(_PD)]),
    "hyq_shadow_adapt_circuit": (c_int, [_PA, _P(c_void_p)]),
    "hyq_shadow_adapt_history": (c_int, [_PA, _P(c_size_t), _P(_P(c_int32)), _P(_PD), _P(_PD)]),
}
#: False if the loaded libhyq predates r023c
HAVE_ADAPTIVE_SYMBOLS = all(hasattr(lib, s) for s in _SIGS)
if HAVE_ADAPTIVE_SYMBOLS:
    for _name, (_res, _args) in _SIGS.items():
        _f = getattr(lib, _name)
        _f.restype, _f.argtypes = _res, _args


def _layout_check() -> None:
    if not HAVE_ADAPTIVE_SYMBOLS:
        return
    for T, fn in ((HyqQngOptions, "hyq_qng_options_init"), (HyqQngOptions, "hyq_varqite_options_init"),
                  (HyqShadowAdaptOptions, "hyq_shadow_adapt_options_init")):
        buf = (ctypes.c_ubyte * 512)()
        getattr(lib, fn)(ctypes.cast(buf, POINTER(T)))
        size = c_size_t.from_buffer(buf).value
        if size != ctypes.sizeof(T):
            raise ImportError("hyq.adaptive: %s C sizeof %d != ctypes %d" % (T.__name__, size, ctypes.sizeof(T)))


_layout_check()


def _require() -> None:
    if not HAVE_ADAPTIVE_SYMBOLS:
        raise HyqError(_abi.HYQ_E_UNSUPPORTED, "this libhyq predates r023c (no hyq_qng_* / hyq_shadow_adapt_* symbols)")


_SWITCHES = ("group_commuting", "clip_psd", "enforce_monotonic", "use_exact_gradients", "allow_repeat_adjacent")
_HIDDEN = ("struct_size", "ro_u", "ro_d", "metric_kind", "overlap_mode", "inner_opt_kind")


def _fill(T, init: str, options: dict, what: str, preset: dict):
    o = T()
    getattr(lib, init)(byref(o))
    types = {f[0]: f[1] for f in T._fields_}
    for k in options:
        if k in _HIDDEN or k not in types:
            raise ValueError("unknown %s option %r" % (what, k))
    items = dict(preset)
    items.update(options)
    for k, v in items.items():
        t = types[k]
        if k in _SWITCHES:
            if isinstance(v, bool):
                v = 1 if v else 0
            elif not isinstance(v, int) or v not in (0, 1):
                raise ValueError("%s must be a bool or 0 / 1, got %r" % (k, v))
        elif t is c_double:
            v = _abi.check_float(k, v)
            if not math.isfinite(v):
                raise ValueError("%s must be finite, got %r" % (k, v))
        elif t is c_int32:  # Trap #38: range-checked, never wrapped (bool rejected by check_int)
            v = _abi.check_int(k, v, -2 ** 31, 2 ** 31 - 1)
        else:  # c_uint64 / c_size_t
            v = _abi.check_int(k, v, 0, (1 << (8 * ctypes.sizeof(t))) - 1)
        setattr(o, k, v)
    return o


def _enum(name: str, v, table: dict) -> int:
    if isinstance(v, str):
        if v.lower() not in table:
            raise ValueError("%s must be one of %s, got %r" % (name, sorted(table), v))
        return table[v.lower()]
    return _abi.check_int(name, v, -2 ** 31, 2 ** 31 - 1)


def _floats(name: str, vals) -> List[float]:
    out = [_abi.check_float(name, v) for v in vals]
    if not all(math.isfinite(v) for v in out):
        raise ValueError("%s must be finite" % name)
    return out


class _Natural(Algorithm):
    _new = ""
    _init = ""
    _what = ""

    def __init__(self, ansatz, H: Observable, theta0: Sequence[float], metric, overlap="adjoint", **options):
        _require()
        if not isinstance(H, Observable):
            raise TypeError("H must be an Observable")
        preset = {"overlap_mode": _enum("overlap", overlap, _OVERLAP)}
        if metric is not None:
            preset["metric_kind"] = _enum("metric", metric, _METRIC)
        o = _fill(HyqQngOptions, self._init, options, self._what, preset)
        pins: list = []
        ap = _cp(ansatz, pins)
        npar = int(ap.contents.nparams)
        th = _floats("theta0", theta0)
        if npar < 1 or len(th) != npar:
            raise ValueError("theta0 needs exactly nparams = %d values (nparams >= 1)" % npar)
        ta = _abi.doubles(th)
        super().__init__(getattr(lib, self._new)(ap, H.ptr, ta, byref(o)), self._new, (ansatz, pins, H, o, ta), ())
        self.nparams = npar

    def trajectory(self) -> List[float]:
        """Energies E_0 .. E_K at every accepted iterate so far."""
        n, p = c_size_t(0), _PD()
        rc = lib.hyq_qng_trajectory(self.ptr, byref(n), byref(p))
        if rc < 0:
            raise HyqError(rc, "hyq_qng_trajectory failed")
        return [p[i] for i in range(n.value)]


class QNG(_Natural):
    """Quantum natural gradient: theta <- theta - step_size (g + reg_lambda I)^-1 grad E. metric: "diag" |
    "block_diag" (default) | "full"; overlap (DIAG / FULL fidelities): "adjoint" | "destructive_swap" | "swap_test".
    Options: group_commuting, clip_psd, enforce_monotonic, max_backtracks, max_steps, step_size, reg_lambda,
    grad_tol, shots_per_group, metric_shots, seed."""
    _new, _init, _what = "hyq_qng_new", "hyq_qng_options_init", "QNG"

    def __init__(self, ansatz, H: Observable, theta0: Sequence[float], metric="block_diag", overlap="adjoint", **options):
        super().__init__(ansatz, H, theta0, metric, overlap, **options)


class VarQITE(_Natural):
    """McLachlan variational imaginary-time evolution: step_size = dtau, g dtheta = -(dtau / 2) grad E.
    metric default "full"; same options as QNG."""
    _new, _init, _what = "hyq_varqite_new", "hyq_varqite_options_init", "VarQITE"

    def __init__(self, ansatz, H: Observable, theta0: Sequence[float], metric="full", overlap="adjoint", **options):
        super().__init__(ansatz, H, theta0, metric, overlap, **options)


class ShadowAdapt(Algorithm):
    """ADAPT-VQE screened by one classical-shadow batch (or one exact item) per macro-step. ref: parameter-free
    circuit; pool: Observables whose terms commute pairwise (non-identity, non-zero coefficients). inner: "cobyla" |
    "spsa" | "cmaes" | "qng" | "lbfgs_psr" | "adam_psr" | "rotosolve" | "spsa2" | "qnspsa" (5..9 need a libhyq with
    grad.h, r025b; inner_rhobeg is Adam's lr / 2-SPSA's and QN-SPSA's a when > 0). ro_u / ro_d: optional per-qubit readout-inverse rates for the shadow estimates.
    Options: max_ops, use_exact_gradients, allow_repeat_adjacent, mom_k, inner_max_evals, n_snapshots, shadow_reps,
    inner_shots_per_group, group_commuting, fold, grad_tol, inner_rhobeg, seed."""

    def __init__(self, ref, H: Observable, pool: Sequence[Observable], inner="cobyla",
                 ro_u: Optional[Sequence[float]] = None, ro_d: Optional[Sequence[float]] = None, **options):
        _require()
        if not isinstance(H, Observable):
            raise TypeError("H must be an Observable")
        ops = list(pool)
        if not ops or not all(isinstance(p, Observable) for p in ops):
            raise ValueError("pool must be a non-empty list of Observables")
        o = _fill(HyqShadowAdaptOptions, "hyq_shadow_adapt_options_init", options, "ShadowAdapt",
                  {"inner_opt_kind": _enum("inner", inner, _INNER)})
        pins: list = []
        rp = _cp(ref, pins)
        n = int(rp.contents.nqubits)
        if int(rp.contents.nparams) != 0:
            raise ValueError("ref must be parameter-free (nparams == 0)")
        ua = da = None
        if (ro_u is None) != (ro_d is None):
            raise ValueError("ro_u and ro_d go together")
        if ro_u is not None:
            ul, dl = _floats("ro_u", ro_u), _floats("ro_d", ro_d)
            if len(ul) != n or len(dl) != n:
                raise ValueError("ro_u / ro_d need exactly nqubits = %d values" % n)
            ua, da = _abi.doubles(ul), _abi.doubles(dl)
            o.ro_u, o.ro_d = ctypes.cast(ua, _PD), ctypes.cast(da, _PD)
        arr = (_abi.HyqObservable * len(ops))(*[p._obs for p in ops])
        super().__init__(lib.hyq_shadow_adapt_new(rp, H.ptr, arr, len(ops), byref(o)), "hyq_shadow_adapt_new",
                         (ref, pins, H, ops, arr, o, ua, da), ())
        self.pool_size = len(ops)

    def history(self) -> List[Tuple[int, float, float]]:
        """Per macro-step (pool index or -1 at the stopping screening, max_k |g_k|, energy)."""
        n, ix, g, e = c_size_t(0), _P(c_int32)(), _PD(), _PD()
        rc = lib.hyq_shadow_adapt_history(self.ptr, byref(n), byref(ix), byref(g), byref(e))
        if rc < 0:
            raise HyqError(rc, "hyq_shadow_adapt_history failed")
        return [(int(ix[i]), g[i], e[i]) for i in range(n.value)]

    def circuit(self) -> OwnedCircuit:
        """Owned copy of the current ADAPT circuit (ref + appended rotations)."""
        raw = c_void_p()
        rc = lib.hyq_shadow_adapt_circuit(self.ptr, byref(raw))
        if rc < 0 or not raw.value:
            raise HyqError(rc if rc < 0 else _abi.HYQ_E_MEMORY, "hyq_shadow_adapt_circuit failed")
        return OwnedCircuit(raw.value, "hyq_shadow_adapt_circuit")


__all__ = ["HAVE_ADAPTIVE_SYMBOLS", "HYQ_METRIC_DIAG", "HYQ_METRIC_BLOCK_DIAG", "HYQ_METRIC_FULL",
           "HYQ_ADAPT_INNER_COBYLA", "HYQ_ADAPT_INNER_SPSA", "HYQ_ADAPT_INNER_CMAES", "HYQ_ADAPT_INNER_QNG",
           "HYQ_ADAPT_INNER_LBFGS_PSR", "HYQ_ADAPT_INNER_ADAM_PSR", "HYQ_ADAPT_INNER_ROTOSOLVE", "HYQ_ADAPT_INNER_SPSA2",
           "HYQ_ADAPT_INNER_QNSPSA",
           "QNG", "VarQITE", "ShadowAdapt"]
