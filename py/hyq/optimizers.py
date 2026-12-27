"""Classical, gradient and circuit-aware optimizers (r025a include/hyq/opt_ext.h, r025b include/hyq/grad.h).

    import hyq
    from hyq import optimizers as ho
    g = ho.LBFGS(x0)                                     # hyq_grad_opt: ask() -> (rc, x, need_value, need_grad)
    vqe = hyq.VQE(ansatz, H, ho.PSROpt(ansatz, g))       # exact Wierichs shift rule -> any hyq_opt consumer
    rep = hyq.run(vqe, backend)
    gv = ho.GradVQE(ansatz, H, ho.Adam(x0, lr=0.05), metric="block_diag")   # natural-gradient Adam
    q = ho.QNSPSA(ansatz, H, x0, a=0.2, reg_lambda=0.3); hyq.run(q, backend); q.trajectory()
    s = ho.inspect_param_spectrum(ansatz)                # [ParamSpectrum(n_occurrences, fourier_degree, ...)]
    r = ho.eval_psr_gradient(ansatz, H, theta, backend)  # one request: E, Var E, grad, grad_var

Gradient optimizers (Adam / AMSGrad / SGD / LBFGS) own a `hyq_grad_opt *`; every bridge that holds one
(FDGradOpt, PSROpt, GradVQE) borrows it: closing the optimizer while a bridge lives defers the C destroy until the
bridge is gone (Trap #38), and the bridges never pass owns_inner / owns_grad_opt = 1 to C. SPSA2 / Powell /
NelderMead / FDGradOpt / PSROpt / RotosolveOpt are `HyqOpt`s, accepted by VQE, QAOA, VQD and SSVQE.

Options are strict: unknown names raise, integers are range-checked and never wrapped (Trap #38), bools are refused
for integer fields while 0 / 1 switches accept bool / 0 / 1 only (Trap #47), every double must be finite (bounds:
-inf / +inf allowed, NaN refused), and every array must have exactly the length the C side reads. The struct
layouts are checked against the C *_options_init() struct_size at import.
"""
from __future__ import annotations

import ctypes
import math
from ctypes import CFUNCTYPE, POINTER, Structure, byref, c_double, c_int, c_int32, c_size_t, c_uint32, c_uint64, c_void_p
from dataclasses import dataclass
from typing import List, Optional, Sequence, Tuple

from . import _abi
from .algorithms import Algorithm, HyqOpt, Observable
from .backends import Backend, Handle, _PCIRC
from .primitives import _cp
from .report import Cost, HyqError

lib = _abi.lib

# ------------------------------------------------------------------ enums (opt_ext.h / grad.h)
HYQ_LR_CONSTANT, HYQ_LR_COSINE, HYQ_LR_INV_SQRT = 0, 1, 2
HYQ_LS_STRONG_WOLFE, HYQ_LS_ARMIJO = 0, 1
HYQ_FD_CENTRAL, HYQ_FD_FORWARD = 0, 1
HYQ_GRAD_MAX_DEGREE = 64
HYQ_GRAD_METRIC_NONE, HYQ_GRAD_METRIC_DIAG, HYQ_GRAD_METRIC_BLOCK_DIAG, HYQ_GRAD_METRIC_FULL = 0, 1, 2, 3
HYQ_GRAD_OVERLAP_ADJOINT, HYQ_GRAD_OVERLAP_DESTRUCTIVE_SWAP, HYQ_GRAD_OVERLAP_SWAP_TEST = 1, 2, 3
HYQ_PSR_STRICT, HYQ_PSR_FALLBACK_FD = 0, 1

_SCHED = {"constant": 0, "cosine": 1, "inv_sqrt": 2}
_LS = {"strong_wolfe": 0, "armijo": 1}
_FDMODE = {"central": 0, "forward": 1}
_METRIC = {"none": 0, "diag": 1, "block_diag": 2, "full": 3}
_OVERLAP = {"adjoint": 1, "destructive_swap": 2, "swap_test": 3}
_POLICY = {"strict": 0, "fallback_fd": 1}

# ------------------------------------------------------------------ structs
GASK_FN = CFUNCTYPE(c_int, c_void_p, POINTER(POINTER(c_double)), POINTER(c_int32), POINTER(c_int32))
GTELL_FN = CFUNCTYPE(c_int, c_void_p, c_double, c_double, POINTER(c_double), POINTER(c_double))


class HyqGradOpt(Structure):
    _fields_ = [("abi", c_uint32), ("self", c_void_p), ("ask", GASK_FN), ("tell", GTELL_FN), ("best", _abi.BEST_FN),
                ("error", _abi.ERR_FN), ("destroy", _abi.DESTROY_FN)]


class HyqAdamOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("max_iters", c_size_t), ("lr", c_double), ("beta1", c_double),
                ("beta2", c_double), ("eps", c_double), ("amsgrad", c_int32), ("weight_decay", c_double),
                ("max_grad_norm", c_double), ("lr_schedule", c_int32), ("schedule_steps", c_size_t),
                ("lr_min", c_double), ("snr_damping", c_double), ("track_value", c_int32), ("grad_tol", c_double)]


class HyqSgdOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("max_iters", c_size_t), ("lr", c_double), ("momentum", c_double),
                ("nesterov", c_int32), ("max_grad_norm", c_double), ("lr_schedule", c_int32),
                ("schedule_steps", c_size_t), ("lr_min", c_double), ("snr_damping", c_double),
                ("track_value", c_int32), ("grad_tol", c_double)]


class HyqLbfgsOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("max_iters", c_size_t), ("max_evals", c_size_t), ("memory", c_size_t),
                ("grad_tol", c_double), ("ftol", c_double), ("line_search", c_int32), ("c1", c_double),
                ("c2", c_double), ("max_line_evals", c_size_t), ("curvature_eps", c_double),
                ("lower", POINTER(c_double)), ("upper", POINTER(c_double))]


class HyqFdOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("mode", c_int32), ("step", c_double), ("relative_step", c_int32),
                ("owns_inner", c_int32)]


class HyqSpsa2Options(Structure):
    _fields_ = [("struct_size", c_size_t), ("max_evals", c_size_t), ("a", c_double), ("c", c_double),
                ("c_tilde", c_double), ("alpha", c_double), ("gamma", c_double), ("A", c_double),
                ("hessian_floor", c_double), ("max_step_norm", c_double), ("warmup_iters", c_size_t),
                ("seed", c_uint64)]


class HyqPowellOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("max_evals", c_size_t), ("ftol", c_double), ("xtol", c_double),
                ("line_tol", c_double), ("initial_step", c_double)]


class HyqNelderMeadOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("max_evals", c_size_t), ("ftol", c_double), ("xtol", c_double),
                ("initial_step", c_double), ("restarts", c_size_t)]


class HyqParamSpectrum(Structure):
    _fields_ = [("n_occurrences", c_size_t), ("fourier_degree", c_int32), ("is_commensurate", c_int32),
                ("base_scale", c_double), ("max_abs_scale", c_double)]


class HyqGradEvalOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("shots_per_group", c_uint64), ("metric_shots", c_uint64),
                ("group_commuting", c_int32), ("fold", c_int32), ("metric_kind", c_int32), ("overlap_mode", c_int32),
                ("request_id", c_uint64)]


class HyqGradEvalInfo(Structure):
    _fields_ = [("value", c_double), ("value_var", c_double), ("flags", c_uint32), ("reserved", c_uint32),
                ("nitems", c_size_t), ("cost", _abi.HyqCost)]


class HyqPsrOptOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("policy", c_int32), ("max_fourier_degree", c_int32),
                ("owns_inner", c_int32), ("reserved", c_int32), ("fd_step", c_double)]


class HyqRotosolveOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("max_evals", c_size_t), ("max_sweeps", c_size_t), ("ftol", c_double),
                ("dead_tol", c_double), ("max_fourier_degree", c_int32), ("reserved", c_int32)]


class HyqQnspsaOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("max_steps", c_size_t), ("a", c_double), ("c", c_double),
                ("alpha", c_double), ("gamma", c_double), ("A", c_double), ("metric_c", c_double),
                ("reg_lambda", c_double), ("max_step_norm", c_double), ("overlap_mode", c_int32),
                ("group_commuting", c_int32), ("blocking", c_int32), ("reserved", c_int32),
                ("blocking_tol", c_double), ("shots_per_group", c_uint64), ("overlap_shots", c_uint64),
                ("seed", c_uint64)]


class HyqGradVqeOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("shots_per_group", c_uint64), ("metric_shots", c_uint64),
                ("group_commuting", c_int32), ("fold", c_int32), ("metric_kind", c_int32), ("overlap_mode", c_int32),
                ("reg_lambda", c_double), ("owns_grad_opt", c_int32), ("reserved", c_int32)]


#: LP64 sizes of the structs without a struct_size field (no *_options_init() to ask)
_FIXED_SIZES = {HyqGradOpt: 56, HyqParamSpectrum: 32, HyqGradEvalInfo: 64}

# ------------------------------------------------------------------ prototypes
_P = POINTER
_PD = _P(c_double)
_PG = _P(HyqGradOpt)
_PO = _P(_abi.HyqOpt)
_PA = _P(_abi.HyqAlg)
_PObs = _P(_abi.HyqObservable)
_PB = _P(_abi.HyqBackend)
_OPTS = {  # kind -> options struct (hyq_<kind>_options_init)
    "adam": HyqAdamOptions, "sgd": HyqSgdOptions, "lbfgs": HyqLbfgsOptions, "fd": HyqFdOptions,
    "spsa2": HyqSpsa2Options, "powell": HyqPowellOptions, "nelder_mead": HyqNelderMeadOptions,
    "grad_eval": HyqGradEvalOptions, "psr_opt": HyqPsrOptOptions, "rotosolve": HyqRotosolveOptions,
    "qnspsa": HyqQnspsaOptions, "grad_vqe": HyqGradVqeOptions,
}
_SIGS = {"hyq_%s_options_init" % k: (None, [_P(T)]) for k, T in _OPTS.items()}
_SIGS.update({
    "hyq_adam_new": (_PG, [c_size_t, _PD, _P(HyqAdamOptions)]),
    "hyq_sgd_new": (_PG, [c_size_t, _PD, _P(HyqSgdOptions)]),
    "hyq_lbfgs_new": (_PG, [c_size_t, _PD, _P(HyqLbfgsOptions)]),
    "hyq_fd_grad_opt_new": (_PO, [c_size_t, _PG, _P(HyqFdOptions)]),
    "hyq_spsa2_new": (_PO, [c_size_t, _PD, _P(HyqSpsa2Options)]),
    "hyq_powell_new": (_PO, [c_size_t, _PD, _P(HyqPowellOptions)]),
    "hyq_nelder_mead_new": (_PO, [c_size_t, _PD, _P(HyqNelderMeadOptions)]),
    "hyq_inspect_param_spectrum": (c_int, [_PCIRC, _P(HyqParamSpectrum)]),
    "hyq_eval_psr_gradient": (c_int, [_PCIRC, _PObs, _PD, _PB, _P(HyqGradEvalOptions), _P(HyqGradEvalInfo), _PD, _PD]),
    "hyq_eval_fubini_study": (c_int, [_PCIRC, _PD, _PB, _P(HyqGradEvalOptions), _P(HyqGradEvalInfo), _PD]),
    "hyq_psr_opt_new": (_PO, [_PCIRC, _PG, _P(HyqPsrOptOptions)]),
    "hyq_rotosolve_opt_new": (_PO, [_PCIRC, _PD, _P(HyqRotosolveOptions)]),
    "hyq_qnspsa_new": (_PA, [_PCIRC, _PObs, _PD, _P(HyqQnspsaOptions)]),
    "hyq_qnspsa_trajectory": (c_int, [_PA, _P(c_size_t), _P(_PD)]),
    "hyq_grad_vqe_new": (_PA, [_PCIRC, _PObs, _PG, _P(HyqGradVqeOptions)]),
    "hyq_grad_vqe_trajectory": (c_int, [_PA, _P(c_size_t), _P(_PD)]),
})
#: False if the loaded libhyq predates r025a / r025b
HAVE_OPTIMIZER_SYMBOLS = all(hasattr(lib, s) for s in _SIGS)
if HAVE_OPTIMIZER_SYMBOLS:
    for _name, (_res, _args) in _SIGS.items():
        _f = getattr(lib, _name)
        _f.restype, _f.argtypes = _res, _args


def _layout_check() -> None:
    """ctypes sizeof == the struct_size the C *_options_init() writes, for every options struct; fixed LP64 sizes
    for the vtable / info / spectrum structs."""
    bad = ["%s: ctypes %d != %d" % (T.__name__, ctypes.sizeof(T), n) for T, n in _FIXED_SIZES.items()
           if ctypes.sizeof(T) != n]
    if HAVE_OPTIMIZER_SYMBOLS:
        for kind, T in _OPTS.items():
            buf = (ctypes.c_ubyte * 512)()
            getattr(lib, "hyq_%s_options_init" % kind)(ctypes.cast(buf, _P(T)))
            size = c_size_t.from_buffer(buf).value
            if size != ctypes.sizeof(T):
                bad.append("%s: C sizeof %d != ctypes %d" % (T.__name__, size, ctypes.sizeof(T)))
    if bad:
        raise ImportError("hyq.optimizers: struct layout mismatch: " + "; ".join(bad))


_layout_check()


def _require() -> None:
    if not HAVE_OPTIMIZER_SYMBOLS:
        raise HyqError(_abi.HYQ_E_UNSUPPORTED, "this libhyq predates r025a / r025b (no opt_ext.h / grad.h symbols)")


# ------------------------------------------------------------------ strict parsing
_SWITCHES = {"amsgrad", "track_value", "nesterov", "relative_step", "group_commuting", "blocking"}
#: set only through dedicated constructor arguments (enums as names, ownership never from Python)
_HIDDEN = {"struct_size", "reserved", "lower", "upper", "owns_inner", "owns_grad_opt", "lr_schedule", "line_search",
           "mode", "policy", "metric_kind", "overlap_mode"}


def _fill(T, kind: str, options: dict, what: str, preset: Optional[dict] = None):
    o = T()
    getattr(lib, "hyq_%s_options_init" % kind)(byref(o))
    types = {f[0]: f[1] for f in T._fields_}
    for k in options:
        if k in _HIDDEN or k not in types:
            valid = sorted(n for n in types if n not in _HIDDEN)
            raise TypeError("%s: unknown option %r (valid: %s)" % (what, k, ", ".join(valid)))
    items = dict(preset or {})
    items.update(options)
    for k, v in items.items():
        t = types[k]
        if k in _SWITCHES:  # Trap #47: bool / 0 / 1 only
            if isinstance(v, bool):
                v = 1 if v else 0
            elif not isinstance(v, int) or v not in (0, 1):
                raise ValueError("%s.%s must be a bool or 0 / 1, got %r" % (what, k, v))
        elif t is c_double:
            v = _abi.check_float("%s.%s" % (what, k), v)
            if not math.isfinite(v):
                raise ValueError("%s.%s must be finite, got %r" % (what, k, v))
        elif t is c_int32:  # Trap #38: range-checked, never wrapped (bool refused)
            v = _abi.check_int("%s.%s" % (what, k), v, -2 ** 31, 2 ** 31 - 1)
        elif t in (c_size_t, c_uint64):  # negative refused, never taken modulo 2^64
            v = _abi.check_int("%s.%s" % (what, k), v, 0, (1 << (8 * ctypes.sizeof(t))) - 1)
        else:
            raise TypeError("%s: option %r is set through a dedicated argument" % (what, k))
        setattr(o, k, v)
    return o


def _enum(name: str, v, table: dict) -> int:
    """A name from table or an exact int constant (bool / float refused, Trap #47)."""
    if isinstance(v, str):
        if v.lower() not in table:
            raise ValueError("%s must be one of %s, got %r" % (name, sorted(table), v))
        return table[v.lower()]
    return _abi.check_int(name, v, -2 ** 31, 2 ** 31 - 1)


def _seq(name: str, vals):
    """N2: text and byte strings iterate as characters / small ints, never as a parameter vector."""
    if isinstance(vals, (str, bytes, bytearray, memoryview)):
        raise TypeError("%s must be a sequence of numbers, not %s" % (name, type(vals).__name__))
    return vals


def _finite(name: str, vals, n: Optional[int] = None) -> List[float]:
    out = [_abi.check_float(name, v) for v in _seq(name, vals)]
    if n is not None and len(out) != n:
        raise ValueError("%s needs exactly %d values, got %d" % (name, n, len(out)))
    if not all(math.isfinite(v) for v in out):
        raise ValueError("%s must be finite (NaN / Inf refused)" % name)
    return out


def _bounds(name: str, vals, n: int) -> List[float]:
    out = [_abi.check_float(name, v) for v in _seq(name, vals)]
    if len(out) != n:
        raise ValueError("%s needs exactly nparams = %d values, got %d" % (name, n, len(out)))
    if any(math.isnan(v) for v in out):
        raise ValueError("%s must not contain NaN (-inf / +inf are allowed)" % name)
    return out


def _x0(x0) -> Tuple[int, List[float]]:
    x = _finite("x0", x0)
    if not x:
        raise ValueError("x0 must have at least one entry")
    return len(x), x


def _nparams(ap) -> int:
    return int(ap.contents.nparams)


# ================================================================== gradient optimizers (hyq_grad_opt)
class GradOpt(Handle):
    """Owns one `hyq_grad_opt *`. ask() -> (status, x, need_value, need_grad); tell(value, value_var, grad, grad_var);
    best() -> (x, value). Borrowed (deferred destroy) by FDGradOpt, PSROpt and GradVQE."""

    _kind = ""
    _opts_type = None
    _preset: dict = {}

    def __init__(self, x0: Sequence[float], *, lr_schedule=None, **options):
        _require()
        self.n, x = _x0(x0)
        preset = dict(self._preset)
        if lr_schedule is not None:
            preset["lr_schedule"] = _enum("lr_schedule", lr_schedule, _SCHED)
        self._opts = _fill(self._opts_type, self._kind, options, type(self).__name__, preset)
        self._create(x)

    def _create(self, x: List[float], pins: tuple = ()) -> None:
        self._x0 = _abi.doubles(x)
        self._pins = pins
        self._pending: Optional[Tuple[int, int]] = None
        p = getattr(lib, "hyq_%s_new" % self._kind)(self.n, self._x0, byref(self._opts))
        if not p:
            raise HyqError(_abi.HYQ_E_ARG, "hyq_%s_new rejected its arguments" % self._kind)
        self._init_handle(p, type(self).__name__)

    @property
    def ptr(self):
        self._check_usable()
        return self._raw

    def error(self) -> str:
        if self.closed or self._raw is None:
            return "%s is closed" % type(self).__name__
        o = self._raw.contents
        return _abi.c_string(o.error(o.self))

    def ask(self) -> Tuple[int, List[float], bool, bool]:
        """(HYQ_NEED_DATA, x, need_value, need_grad), or (HYQ_DONE, [], False, False) once finished."""
        o = self.ptr.contents
        x, nv, ng = _PD(), c_int32(0), c_int32(0)
        rc = o.ask(o.self, byref(x), byref(nv), byref(ng))
        if rc < 0:
            raise HyqError(rc, self.error())
        if rc != _abi.HYQ_NEED_DATA:
            self._pending = None
            return rc, [], False, False
        self._pending = (int(nv.value), int(ng.value))
        return rc, list(x[:self.n]), bool(nv.value), bool(ng.value)

    def tell(self, value: Optional[float] = None, value_var: float = 0.0, grad: Optional[Sequence[float]] = None,
             grad_var: Optional[Sequence[float]] = None) -> int:
        """value (and value_var) iff the last ask() needed a value; grad (nparams, and optional grad_var) iff it
        needed a gradient. A rejected tell raises HyqError and keeps the request outstanding."""
        if self._pending is None:
            raise ValueError("tell() without a pending ask()")
        nv, ng = self._pending
        if nv and value is None:
            raise ValueError("the last ask() needs a value")
        if ng and grad is None:
            raise ValueError("the last ask() needs a gradient")
        v = _abi.check_float("value", value) if value is not None else math.nan
        vv = _abi.check_float("value_var", value_var)
        g = None
        if grad is not None:
            gl = [_abi.check_float("grad", x) for x in _seq("grad", grad)]
            if len(gl) != self.n:
                raise ValueError("grad needs exactly nparams = %d values" % self.n)
            g = _abi.doubles(gl)
        gv = None
        if grad_var is not None:
            gl = [_abi.check_float("grad_var", x) for x in _seq("grad_var", grad_var)]
            if len(gl) != self.n:
                raise ValueError("grad_var needs exactly nparams = %d values" % self.n)
            gv = _abi.doubles(gl)
        o = self.ptr.contents
        rc = o.tell(o.self, v, vv, ctypes.cast(g, _PD) if g is not None else None,
                    ctypes.cast(gv, _PD) if gv is not None else None)
        if rc < 0:
            raise HyqError(rc, self.error())
        self._pending = None
        return rc

    def best(self) -> Tuple[List[float], float]:
        o = self.ptr.contents
        x, f = (c_double * self.n)(), c_double()
        rc = o.best(o.self, x, byref(f))
        if rc < 0:
            raise HyqError(rc, self.error())
        return list(x), f.value

    def _free(self, raw) -> None:
        raw.contents.destroy(raw.contents.self)


class Adam(GradOpt):
    """Adam / AdamW (weight_decay > 0). Options: max_iters, lr, beta1, beta2, eps, amsgrad, weight_decay,
    max_grad_norm, schedule_steps, lr_min, snr_damping, track_value, grad_tol; lr_schedule: "constant" | "cosine" |
    "inv_sqrt"."""
    _kind, _opts_type = "adam", HyqAdamOptions


class AMSGrad(Adam):
    """Adam with the running-max second moment (amsgrad = 1, fixed)."""

    def __init__(self, x0: Sequence[float], **options):
        if "amsgrad" in options:
            raise TypeError("AMSGrad: amsgrad is fixed to 1 (use Adam(amsgrad=...) instead)")
        super().__init__(x0, amsgrad=1, **options)


class SGD(GradOpt):
    """SGD with optional (Nesterov) momentum. Options: max_iters, lr, momentum, nesterov, max_grad_norm,
    schedule_steps, lr_min, snr_damping, track_value, grad_tol; lr_schedule as Adam."""
    _kind, _opts_type = "sgd", HyqSgdOptions


class LBFGS(GradOpt):
    """L-BFGS, or L-BFGS-B when lower / upper (nparams entries each, -inf / +inf allowed) are given.
    line_search: "strong_wolfe" (default) | "armijo". Options: max_iters, max_evals, memory, grad_tol, ftol, c1, c2,
    max_line_evals, curvature_eps."""
    _kind, _opts_type = "lbfgs", HyqLbfgsOptions

    def __init__(self, x0: Sequence[float], *, lower: Optional[Sequence[float]] = None,
                 upper: Optional[Sequence[float]] = None, line_search="strong_wolfe", **options):
        _require()
        self.n, x = _x0(x0)
        self._opts = _fill(HyqLbfgsOptions, "lbfgs", options, "LBFGS",
                           {"line_search": _enum("line_search", line_search, _LS)})
        lo = up = None
        if lower is not None:
            lo = _abi.doubles(_bounds("lower", lower, self.n))
            self._opts.lower = ctypes.cast(lo, _PD)
        if upper is not None:
            up = _abi.doubles(_bounds("upper", upper, self.n))
            self._opts.upper = ctypes.cast(up, _PD)
        self._create(x, (lo, up))  # C copies the bounds at creation; pinned anyway for the call


# ================================================================== hyq_opt optimizers
class _Opt(HyqOpt):
    """A HyqOpt built by this module (strict options, finite x0); ask / tell / best come from HyqOpt."""

    def _create_opt(self, p, what: str, n: int, pins: tuple, deps: Sequence[Handle] = ()) -> None:
        self.n = n
        self._pins = pins
        self._last_np = None
        if not p:
            raise HyqError(_abi.HYQ_E_ARG, "%s rejected its arguments" % what)
        self._init_handle(p, type(self).__name__, deps)


class _X0Opt(_Opt):
    _kind = ""
    _opts_type = None

    def __init__(self, x0: Sequence[float], **options):
        _require()
        n, x = _x0(x0)
        self._opts = _fill(self._opts_type, self._kind, options, type(self).__name__)
        self._x0 = _abi.doubles(x)
        self._create_opt(getattr(lib, "hyq_%s_new" % self._kind)(n, self._x0, byref(self._opts)),
                         "hyq_%s_new" % self._kind, n, (self._x0, self._opts))


class SPSA2(_X0Opt):
    """Second-order SPSA (Spall 2000; 4-point batches, Jacobi PSD floor). Options: max_evals, a, c, c_tilde, alpha,
    gamma, A, hessian_floor, max_step_norm, warmup_iters, seed."""
    _kind, _opts_type = "spsa2", HyqSpsa2Options


class Powell(_X0Opt):
    """Powell conjugate directions with Brent line searches. Options: max_evals, ftol, xtol, line_tol, initial_step."""
    _kind, _opts_type = "powell", HyqPowellOptions


class NelderMead(_X0Opt):
    """Gao-Han adaptive Nelder-Mead. Options: max_evals, ftol, xtol, initial_step, restarts."""
    _kind, _opts_type = "nelder_mead", HyqNelderMeadOptions


class FDGradOpt(_Opt):
    """Finite-difference bridge: a GradOpt driven through hyq_opt batches (central 2n(+1) / forward n+1 points).
    mode: "central" | "forward". Options: step, relative_step. The GradOpt is borrowed (owns_inner = 0)."""

    def __init__(self, inner: GradOpt, *, mode="central", **options):
        _require()
        if not isinstance(inner, GradOpt):
            raise TypeError("inner must be a hyq GradOpt (Adam, AMSGrad, SGD, LBFGS)")
        self._opts = _fill(HyqFdOptions, "fd", options, "FDGradOpt", {"mode": _enum("mode", mode, _FDMODE)})
        self.inner = inner
        self._create_opt(lib.hyq_fd_grad_opt_new(inner.n, inner.ptr, byref(self._opts)), "hyq_fd_grad_opt_new",
                         inner.n, (self._opts,), (inner,))


class PSROpt(_Opt):
    """Exact parameter-shift bridge (Wierichs 2R-point rule per parameter) from a GradOpt to hyq_opt.
    policy: "strict" (default: rejects incommensurate parameters, Trap #52) | "fallback_fd". Options:
    max_fourier_degree, fd_step. The GradOpt is borrowed (owns_inner = 0)."""

    def __init__(self, circuit, inner: GradOpt, *, policy="strict", **options):
        _require()
        if not isinstance(inner, GradOpt):
            raise TypeError("inner must be a hyq GradOpt (Adam, AMSGrad, SGD, LBFGS)")
        pins: list = []
        cp = _cp(circuit, pins)
        npar = _nparams(cp)
        if npar != inner.n:
            raise ValueError("inner has nparams = %d, the circuit has %d" % (inner.n, npar))
        self._opts = _fill(HyqPsrOptOptions, "psr_opt", options, "PSROpt",
                           {"policy": _enum("policy", policy, _POLICY)})
        self.inner = inner
        self._create_opt(lib.hyq_psr_opt_new(cp, inner.ptr, byref(self._opts)), "hyq_psr_opt_new (STRICT rejects "
                         "incommensurate parameters, Trap #52)", npar, (circuit, pins, self._opts), (inner,))


class RotosolveOpt(_Opt):
    """Rotosolve / generalized (Fourier-degree R) Rotosolve on the circuit's parameters; rejects incommensurate
    parameters (Trap #52). Options: max_evals, max_sweeps, ftol, dead_tol, max_fourier_degree."""

    def __init__(self, circuit, x0: Sequence[float], **options):
        _require()
        pins: list = []
        cp = _cp(circuit, pins)
        npar = _nparams(cp)
        x = _finite("x0", x0, npar)
        self._opts = _fill(HyqRotosolveOptions, "rotosolve", options, "RotosolveOpt")
        self._x0 = _abi.doubles(x)
        self._create_opt(lib.hyq_rotosolve_opt_new(cp, self._x0, byref(self._opts)), "hyq_rotosolve_opt_new "
                         "(rejects incommensurate parameters, Trap #52)", npar, (circuit, pins, self._x0, self._opts))


# ================================================================== algorithms
def _traj(fn, alg) -> List[float]:
    n, p = c_size_t(0), _PD()
    rc = fn(alg.ptr, byref(n), byref(p))
    if rc < 0:
        raise HyqError(rc, "%s failed" % fn.__name__)
    return [p[i] for i in range(n.value)]


class QNSPSA(Algorithm):
    """Quantum-natural SPSA (Gacon et al. 2021): 2 energy + 4 overlap circuits per step (one request), running
    unbiased Fubini-Study estimate, PSD-regularized preconditioning. overlap: "adjoint" | "destructive_swap" |
    "swap_test". Options: max_steps, a, c, alpha, gamma, A, metric_c, reg_lambda, max_step_norm, group_commuting,
    blocking, blocking_tol, shots_per_group, overlap_shots, seed. Report: [E_final, theta...]."""

    def __init__(self, ansatz, H: Observable, theta0: Sequence[float], *, overlap="adjoint", **options):
        _require()
        if not isinstance(H, Observable):
            raise TypeError("H must be an Observable")
        o = _fill(HyqQnspsaOptions, "qnspsa", options, "QNSPSA", {"overlap_mode": _enum("overlap", overlap, _OVERLAP)})
        pins: list = []
        ap = _cp(ansatz, pins)
        npar = _nparams(ap)
        if npar < 1:
            raise ValueError("the ansatz needs nparams >= 1")
        ta = _abi.doubles(_finite("theta0", theta0, npar))
        super().__init__(lib.hyq_qnspsa_new(ap, H.ptr, ta, byref(o)), "hyq_qnspsa_new", (ansatz, pins, H, o, ta), ())
        self.nparams = npar

    def trajectory(self) -> List[float]:
        """(E(theta_k + c_k Delta) + E(theta_k - c_k Delta)) / 2 at EVERY step so far, blocked steps included (with
        blocking, a rejected step still records its gradient-pair mean; the final <H>(theta) is in the report)."""
        return _traj(lib.hyq_qnspsa_trajectory, self)


class GradVQE(Algorithm):
    """VQE driven by a GradOpt with exact untied-PSR gradients (one request of 1 + 2U <H> items per step); with
    metric "diag" | "block_diag" | "full" the optimizer receives (g_PSD + reg_lambda I)^-1 grad (natural gradient).
    Options: shots_per_group, metric_shots, group_commuting, fold, reg_lambda. The GradOpt is borrowed
    (owns_grad_opt = 0). Report: [E_best, theta...]."""

    def __init__(self, ansatz, H: Observable, grad_opt: GradOpt, *, metric="none", overlap="adjoint", **options):
        _require()
        if not isinstance(H, Observable):
            raise TypeError("H must be an Observable")
        if not isinstance(grad_opt, GradOpt):
            raise TypeError("grad_opt must be a hyq GradOpt (Adam, AMSGrad, SGD, LBFGS)")
        o = _fill(HyqGradVqeOptions, "grad_vqe", options, "GradVQE",
                  {"metric_kind": _enum("metric", metric, _METRIC), "overlap_mode": _enum("overlap", overlap, _OVERLAP)})
        pins: list = []
        ap = _cp(ansatz, pins)
        npar = _nparams(ap)
        if npar != grad_opt.n:
            raise ValueError("grad_opt has nparams = %d, the ansatz has %d" % (grad_opt.n, npar))
        super().__init__(lib.hyq_grad_vqe_new(ap, H.ptr, grad_opt.ptr, byref(o)), "hyq_grad_vqe_new",
                         (ansatz, pins, H, o), (grad_opt,))
        self.grad_opt, self.nparams = grad_opt, npar

    def trajectory(self) -> List[float]:
        """<H>(x) of every request that carried a value (need_value), in order. Empty when the GradOpt asks for no
        values (e.g. Adam(track_value=False)); the final <H>(best) measurement is in the report, not here."""
        return _traj(lib.hyq_grad_vqe_trajectory, self)


# ================================================================== one-shot evaluators
@dataclass(frozen=True)
class ParamSpectrum:
    n_occurrences: int
    fourier_degree: int
    is_commensurate: bool
    base_scale: float
    max_abs_scale: float


@dataclass(frozen=True)
class PsrGradient:
    value: float
    value_var: float
    grad: List[float]
    grad_var: List[float]
    flags: int
    nitems: int
    cost: Cost


@dataclass(frozen=True)
class FubiniStudy:
    metric: List[List[float]]
    flags: int
    nitems: int
    cost: Cost


def inspect_param_spectrum(circuit) -> List[ParamSpectrum]:
    """Per parameter: occurrences, Fourier degree R_p (sum |s_u| / base), commensurability, base and max |scale|."""
    _require()
    pins: list = []
    cp = _cp(circuit, pins)
    n = _nparams(cp)
    out = (HyqParamSpectrum * max(1, n))()
    rc = lib.hyq_inspect_param_spectrum(cp, out)
    if rc < 0:
        raise HyqError(rc, "hyq_inspect_param_spectrum failed")
    return [ParamSpectrum(int(s.n_occurrences), int(s.fourier_degree), bool(s.is_commensurate), float(s.base_scale),
                          float(s.max_abs_scale)) for s in out[:n]]


def _eval_opts(shots_per_group: int, metric_shots: int, group_commuting, fold: int, metric, overlap,
               request_id: int) -> HyqGradEvalOptions:
    return _fill(HyqGradEvalOptions, "grad_eval",
                 {"shots_per_group": shots_per_group, "metric_shots": metric_shots, "group_commuting": group_commuting,
                  "fold": fold, "request_id": request_id}, "grad_eval",
                 {"metric_kind": _enum("metric", metric, _METRIC), "overlap_mode": _enum("overlap", overlap, _OVERLAP)})


def _theta(ap, theta) -> ctypes.Array:
    n = _nparams(ap)
    if n < 1:
        raise ValueError("the ansatz needs nparams >= 1")
    return _abi.doubles(_finite("theta", theta, n))


def eval_psr_gradient(ansatz, H: Observable, theta: Sequence[float], backend: Backend, *, shots_per_group: int = 0,
                      group_commuting=True, fold: int = 1, request_id: int = 0) -> PsrGradient:
    """E, Var E, grad and grad_var in ONE request of (1 + 2U) <H> evaluations (U = gate occurrences, untied rule)."""
    _require()
    if not isinstance(H, Observable):
        raise TypeError("H must be an Observable")
    if not isinstance(backend, Backend):
        raise TypeError("backend must be a hyq Backend, got %r" % type(backend).__name__)
    pins: list = []
    ap = _cp(ansatz, pins)
    ta = _theta(ap, theta)
    n = _nparams(ap)
    o = _eval_opts(shots_per_group, 0, group_commuting, fold, "block_diag", "adjoint", request_id)
    info, g, gv = HyqGradEvalInfo(), (c_double * n)(), (c_double * n)()
    rc = lib.hyq_eval_psr_gradient(ap, H.ptr, ta, backend.ptr, byref(o), byref(info), g, gv)
    if rc < 0:
        raise HyqError(rc, "hyq_eval_psr_gradient failed | backend: %s" % backend.error())
    return PsrGradient(info.value, info.value_var, list(g), list(gv), int(info.flags), int(info.nitems),
                       Cost.from_c(info.cost))


def eval_fubini_study(ansatz, theta: Sequence[float], backend: Backend, *, metric="block_diag", overlap="adjoint",
                      metric_shots: int = 0, fold: int = 1, request_id: int = 0) -> FubiniStudy:
    """The Fubini-Study metric g (nparams x nparams, symmetric): "diag" | "block_diag" | "full", in ONE request."""
    _require()
    if not isinstance(backend, Backend):
        raise TypeError("backend must be a hyq Backend, got %r" % type(backend).__name__)
    if _enum("metric", metric, _METRIC) == HYQ_GRAD_METRIC_NONE:
        raise ValueError("metric must be 'diag', 'block_diag' or 'full'")
    pins: list = []
    ap = _cp(ansatz, pins)
    ta = _theta(ap, theta)
    n = _nparams(ap)
    o = _eval_opts(0, metric_shots, True, fold, metric, overlap, request_id)
    info, m = HyqGradEvalInfo(), (c_double * (n * n))()
    rc = lib.hyq_eval_fubini_study(ap, ta, backend.ptr, byref(o), byref(info), m)
    if rc < 0:
        raise HyqError(rc, "hyq_eval_fubini_study failed | backend: %s" % backend.error())
    return FubiniStudy([list(m[i * n:(i + 1) * n]) for i in range(n)], int(info.flags), int(info.nitems),
                       Cost.from_c(info.cost))


__all__ = ["HAVE_OPTIMIZER_SYMBOLS", "HYQ_LR_CONSTANT", "HYQ_LR_COSINE", "HYQ_LR_INV_SQRT", "HYQ_LS_STRONG_WOLFE",
           "HYQ_LS_ARMIJO", "HYQ_FD_CENTRAL", "HYQ_FD_FORWARD", "HYQ_GRAD_MAX_DEGREE", "HYQ_GRAD_METRIC_NONE",
           "HYQ_GRAD_METRIC_DIAG", "HYQ_GRAD_METRIC_BLOCK_DIAG", "HYQ_GRAD_METRIC_FULL", "HYQ_GRAD_OVERLAP_ADJOINT",
           "HYQ_GRAD_OVERLAP_DESTRUCTIVE_SWAP", "HYQ_GRAD_OVERLAP_SWAP_TEST", "HYQ_PSR_STRICT", "HYQ_PSR_FALLBACK_FD",
           "GradOpt", "Adam", "AMSGrad", "SGD", "LBFGS", "FDGradOpt", "SPSA2", "Powell", "NelderMead", "PSROpt",
           "RotosolveOpt", "QNSPSA", "GradVQE", "ParamSpectrum", "PsrGradient", "FubiniStudy",
           "inspect_param_spectrum", "eval_psr_gradient", "eval_fubini_study"]
