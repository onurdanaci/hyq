"""Excited-state algorithms (r023b, include/hyq/excited.h): stdlib ctypes wrappers.

    import hyq
    E, C, cond = hyq.gevp_solve(H, S, sv_tol=1e-8)                    # regularized Hermitian GEVP H c = E S c
    r = hyq.run(hyq.QSE(ref, H, [I, X0, Y1], ref_theta=th, n_states=3), backend)        # operator QSE
    r = hyq.run(hyq.NOQKD([U0, U1, U2], H, thetas=[t0, t1, t2], n_states=3), backend)   # multi-state NO-QKD
    r = hyq.run(hyq.VQD(ansatz, H, n_states=3, overlap="swap_test"), backend)           # deflation
    r = hyq.run(hyq.SSVQE(ansatz, H, hyq.CMAES(x0), weights=[3, 2, 1]), backend)       # subspace search

Reports: QSE / NOQKD values = [E_0..E_{k-1}, sigma_0..sigma_{k-1}] (subspace_split splits them); VQD values =
[E_0..E_{K-1}, theta_0*..]; SSVQE values = [E_0..E_{K-1}, theta*]. Options are validated strictly: bools are refused
for integer fields and 0 / 1 switches accept only bool / 0 / 1 (Trap #47), integers are range-checked (Trap #38).
"""
from __future__ import annotations

import ctypes
import math
from ctypes import POINTER, Structure, byref, c_double, c_int, c_int32, c_size_t, c_uint64
from typing import List, Optional, Sequence, Tuple

from . import _abi
from .algorithms import Algorithm, HyqOpt, Observable
from .backends import _PCIRC
from .primitives import _cp
from .report import HyqError, Report

lib = _abi.lib

HYQ_EXCITED_OVERLAP_ADJOINT, HYQ_EXCITED_OVERLAP_DESTRUCTIVE_SWAP, HYQ_EXCITED_OVERLAP_SWAP_TEST = 1, 2, 3
_OVERLAP = {"adjoint": 1, "destructive_swap": 2, "swap_test": 3}
#: VQD internal optimizers: 1..3 opt.h; 5..8 r025b grad.h (L-BFGS / Adam through the STRICT shift-rule bridge,
#: Rotosolve, 2-SPSA); 4 is not a VQD kind (QNG is an algorithm, not a hyq_opt)
HYQ_VQD_OPT_COBYLA, HYQ_VQD_OPT_SPSA, HYQ_VQD_OPT_CMAES = 1, 2, 3
HYQ_VQD_OPT_LBFGS_PSR, HYQ_VQD_OPT_ADAM_PSR, HYQ_VQD_OPT_ROTOSOLVE, HYQ_VQD_OPT_SPSA2 = 5, 6, 7, 8
_OPTKIND = {"cobyla": 1, "spsa": 2, "cmaes": 3, "lbfgs_psr": 5, "adam_psr": 6, "rotosolve": 7, "spsa2": 8}


class HyqQseOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("n_states", c_int32), ("group_commuting", c_int32), ("fold", c_int32),
                ("reserved", c_int32), ("shots_per_group", c_uint64), ("sv_tol", c_double), ("seed", c_uint64)]


class HyqNoqkdOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("n_states", c_int32), ("group_commuting", c_int32),
                ("measure_diagonal", c_int32), ("fold", c_int32), ("shots_per_group", c_uint64), ("sv_tol", c_double),
                ("seed", c_uint64)]


class HyqVqdOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("n_states", c_int32), ("overlap_mode", c_int32),
                ("group_commuting", c_int32), ("default_opt_kind", c_int32), ("max_evals_per_state", c_size_t),
                ("shots_per_group", c_uint64), ("overlap_shots", c_uint64), ("beta_default", c_double),
                ("betas", POINTER(c_double)), ("init_thetas", POINTER(c_double)), ("seed", c_uint64)]


class HyqSsvqeOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("n_states", c_int32), ("group_commuting", c_int32),
                ("shots_per_group", c_uint64), ("basis_states", POINTER(c_uint64)), ("weights", POINTER(c_double)),
                ("seed", c_uint64)]


_P = POINTER
_PD = _P(c_double)
_PA = _P(_abi.HyqAlg)
_SIGS = {
    "hyq_qse_options_init": (None, [_P(HyqQseOptions)]),
    "hyq_noqkd_options_init": (None, [_P(HyqNoqkdOptions)]),
    "hyq_vqd_options_init": (None, [_P(HyqVqdOptions)]),
    "hyq_ssvqe_options_init": (None, [_P(HyqSsvqeOptions)]),
    "hyq_gevp_solve_hermitian": (c_int, [c_size_t, _PD, _PD, _PD, _PD, c_double, _P(c_size_t), _PD, _PD, _PD, _PD]),
    "hyq_qse_new": (_PA, [_PCIRC, _PD, _P(_abi.HyqObservable), _P(_abi.HyqObservable), c_size_t, _P(HyqQseOptions)]),
    "hyq_noqkd_new": (_PA, [_P(_PCIRC), _P(_PD), c_size_t, _P(_abi.HyqObservable), _P(HyqNoqkdOptions)]),
    "hyq_vqd_new": (_PA, [_PCIRC, _P(_abi.HyqObservable), _P(_P(_abi.HyqOpt)), _P(HyqVqdOptions)]),
    "hyq_ssvqe_new": (_PA, [_PCIRC, _P(_abi.HyqObservable), _P(_abi.HyqOpt), _P(HyqSsvqeOptions)]),
    "hyq_qse_diagnostics": (c_int, [_PA, _P(c_size_t), _PD]),
    "hyq_vqd_max_overlap": (c_int, [_PA, _PD]),
}
#: False if the loaded libhyq predates r023b
HAVE_EXCITED_SYMBOLS = all(hasattr(lib, s) for s in _SIGS)
if HAVE_EXCITED_SYMBOLS:
    for _name, (_res, _args) in _SIGS.items():
        _f = getattr(lib, _name)
        _f.restype, _f.argtypes = _res, _args


def _layout_check() -> None:
    if not HAVE_EXCITED_SYMBOLS:
        return
    for T, fn in ((HyqQseOptions, "hyq_qse_options_init"), (HyqNoqkdOptions, "hyq_noqkd_options_init"),
                  (HyqVqdOptions, "hyq_vqd_options_init"), (HyqSsvqeOptions, "hyq_ssvqe_options_init")):
        buf = (ctypes.c_ubyte * 512)()
        getattr(lib, fn)(ctypes.cast(buf, POINTER(T)))
        size = c_size_t.from_buffer(buf).value
        if size != ctypes.sizeof(T):
            raise ImportError("hyq.excited: %s C sizeof %d != ctypes %d" % (T.__name__, size, ctypes.sizeof(T)))


_layout_check()


def _require() -> None:
    if not HAVE_EXCITED_SYMBOLS:
        raise HyqError(_abi.HYQ_E_UNSUPPORTED, "this libhyq predates r023b (no hyq_qse_* / hyq_vqd_* symbols)")


_SWITCHES = ("group_commuting", "measure_diagonal")
_HIDDEN = ("struct_size", "reserved", "betas", "init_thetas", "basis_states", "weights")


def _fill(T, init: str, options: dict, what: str, preset: Optional[dict] = None):
    o = T()
    getattr(lib, init)(byref(o))
    types = {f[0]: f[1] for f in T._fields_}
    items = dict(preset or {})
    items.update(options)
    for k, v in items.items():
        if k in _HIDDEN or k not in types:
            raise ValueError("unknown %s option %r" % (what, k))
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


def _nparams(p) -> int:
    return int(p.contents.nparams)


def _theta(name: str, theta, nparams: int):
    if nparams == 0:
        if theta is not None and len(theta) != 0:
            raise ValueError("%s has %d values but the circuit has no parameters" % (name, len(theta)))
        return None
    if theta is None or len(theta) != nparams:
        raise ValueError("%s needs exactly %d values" % (name, nparams))
    return _abi.doubles(_floats(name, theta))


# ================================================================== GEVP
def _square(name: str, M) -> Tuple[int, List[complex]]:
    rows = [list(r) for r in M]
    n = len(rows)
    if n == 0 or any(len(r) != n for r in rows):
        raise ValueError("%s must be a non-empty square matrix" % name)
    out = []
    for r in rows:
        for v in r:
            if isinstance(v, bool) or not isinstance(v, (int, float, complex)):
                raise ValueError("%s entries must be numbers (bool rejected)" % name)
            out.append(complex(v))
    return n, out


def gevp_solve(H, S, sv_tol: float = 1e-8) -> Tuple[List[float], List[List[complex]], float]:
    """H c = E S c for Hermitian H, S (nested lists of real / complex). Returns (eigenvalues ascending (kept rank r),
    eigenvectors as r lists of dim complex components (S-orthonormal), cond(S) over the kept directions).
    Non-finite input / S == 0 / no kept direction => HyqError(HYQ_E_NUMERIC)."""
    _require()
    n, h = _square("H", H)
    m, s = _square("S", S)
    if m != n:
        raise ValueError("H and S must have the same size")
    tol = _abi.check_float("sv_tol", sv_tol)
    Hr, Hi = _abi.doubles([v.real for v in h]), _abi.doubles([v.imag for v in h])
    Sr, Si = _abi.doubles([v.real for v in s]), _abi.doubles([v.imag for v in s])
    E, Cr, Ci = (c_double * n)(), (c_double * (n * n))(), (c_double * (n * n))()
    rank, cond = c_size_t(0), c_double(0.0)
    rc = lib.hyq_gevp_solve_hermitian(n, Hr, Hi, Sr, Si, tol, byref(rank), E, Cr, Ci, byref(cond))
    if rc < 0:
        raise HyqError(rc, "hyq_gevp_solve_hermitian failed (status %d)" % rc)
    r = int(rank.value)
    vecs = [[complex(Cr[i * n + k], Ci[i * n + k]) for i in range(n)] for k in range(r)]
    return list(E[:r]), vecs, cond.value


def subspace_split(report: Report) -> Tuple[List[float], List[float]]:
    """QSE / NOQKD report values -> (energies, standard errors)."""
    v = report.values
    k = len(v) // 2
    return list(v[:k]), list(v[k:2 * k])


# ================================================================== QSE / NO-QKD
class _Subspace(Algorithm):
    def diagnostics(self) -> Tuple[int, float]:
        """(kept rank, cond(S)) after the run; HyqError(HYQ_E_ARG) before it finished."""
        rank, cond = c_size_t(0), c_double(0.0)
        rc = lib.hyq_qse_diagnostics(self.ptr, byref(rank), byref(cond))
        if rc < 0:
            raise HyqError(rc, "hyq_qse_diagnostics: the subspace solve has not finished")
        return int(rank.value), cond.value


class QSE(_Subspace):
    """Operator QSE in span{E_i |psi>}, psi = ref_state(ref_theta)|0>; excit_ops are Observables (include the
    identity to keep psi). Options: n_states, group_commuting, fold, shots_per_group, sv_tol, seed."""

    def __init__(self, ref_state, H: Observable, excit_ops: Sequence[Observable], ref_theta=None, **options):
        _require()
        ops = list(excit_ops)
        if not ops or not all(isinstance(o, Observable) for o in ops):
            raise ValueError("excit_ops must be a non-empty list of Observables")
        if not isinstance(H, Observable):
            raise TypeError("H must be an Observable")
        o = _fill(HyqQseOptions, "hyq_qse_options_init", options, "QSE")
        pins: list = []
        rp = _cp(ref_state, pins)
        th = _theta("ref_theta", ref_theta, _nparams(rp))
        arr = (_abi.HyqObservable * len(ops))(*[op._obs for op in ops])
        super().__init__(lib.hyq_qse_new(rp, th, H.ptr, arr, len(ops), byref(o)), "hyq_qse_new",
                         (ref_state, pins, th, H, ops, arr, o))


class NOQKD(_Subspace):
    """Multi-state NO-QKD in span{U_i(theta_i)|0>} (equal widths n <= 61). thetas[i] may be None for a
    parameter-free U_i. Options: n_states, group_commuting, measure_diagonal, fold, shots_per_group, sv_tol, seed."""

    def __init__(self, states: Sequence, H: Observable, thetas: Optional[Sequence] = None, **options):
        _require()
        sts = list(states)
        if not sts:
            raise ValueError("NOQKD needs at least one state")
        if thetas is not None and len(thetas) != len(sts):
            raise ValueError("thetas needs one entry per state")
        if not isinstance(H, Observable):
            raise TypeError("H must be an Observable")
        o = _fill(HyqNoqkdOptions, "hyq_noqkd_options_init", options, "NOQKD")
        pins: list = []
        cps = [_cp(c, pins) for c in sts]
        ths = [_theta("thetas[%d]" % i, thetas[i] if thetas is not None else None, _nparams(p)) for i, p in enumerate(cps)]
        carr = (_PCIRC * len(cps))(*cps)
        tarr = (_PD * len(cps))(*[ctypes.cast(t, _PD) if t is not None else _PD() for t in ths])
        super().__init__(lib.hyq_noqkd_new(carr, tarr, len(cps), H.ptr, byref(o)), "hyq_noqkd_new",
                         (sts, pins, ths, carr, tarr, H, o))


# ================================================================== VQD / SSVQE
class VQD(Algorithm):
    """Variational quantum deflation. optimizers: None (internal default_opt_kind = "cobyla" | "spsa" | "cmaes" |
    "lbfgs_psr" | "adam_psr" | "rotosolve" | "spsa2" (the last four need grad.h, r025b; lbfgs_psr / adam_psr /
    rotosolve reject an incommensurate ansatz, Trap #52),
    max_evals_per_state, x0 = init_thetas rows or seeded U[-1, 1]) or n_states borrowed HyqOpt objects. overlap:
    "adjoint" | "destructive_swap" | "swap_test". betas: n_states - 1 penalties > 0 (default 2.5 ||H||_1 + 1)."""

    def __init__(self, ansatz, H: Observable, optimizers: Optional[Sequence[HyqOpt]] = None, overlap="adjoint",
                 betas: Optional[Sequence[float]] = None, init_thetas: Optional[Sequence[Sequence[float]]] = None,
                 default_opt_kind="cobyla", **options):
        _require()
        if not isinstance(H, Observable):
            raise TypeError("H must be an Observable")
        o = _fill(HyqVqdOptions, "hyq_vqd_options_init", options, "VQD",
                  {"overlap_mode": _enum("overlap", overlap, _OVERLAP),
                   "default_opt_kind": _enum("default_opt_kind", default_opt_kind, _OPTKIND)})
        K = int(o.n_states)
        pins: list = []
        ap = _cp(ansatz, pins)
        npar = _nparams(ap)
        bb = ti = oarr = None
        deps: Tuple[HyqOpt, ...] = ()
        if betas is not None:
            bl = _floats("betas", betas)
            if len(bl) != max(K - 1, 0) or any(b <= 0.0 for b in bl):
                raise ValueError("betas needs exactly n_states - 1 = %d values > 0" % max(K - 1, 0))
            bb = _abi.doubles(bl)
            o.betas = ctypes.cast(bb, _PD)
        if init_thetas is not None:
            rows = [list(r) for r in init_thetas]
            if len(rows) != K or any(len(r) != npar for r in rows):
                raise ValueError("init_thetas needs n_states = %d rows of %d values" % (K, npar))
            ti = _abi.doubles(_floats("init_thetas", [v for r in rows for v in r]))
            o.init_thetas = ctypes.cast(ti, _PD)
        if optimizers is not None:
            opts = list(optimizers)
            if len(opts) != K or not all(isinstance(x, HyqOpt) for x in opts):
                raise ValueError("optimizers needs exactly n_states = %d HyqOpt objects" % K)
            if any(x.n != npar for x in opts):
                raise ValueError("every optimizer must have nparams = %d (the ansatz)" % npar)
            if len({id(x) for x in opts}) != K or len({_addr(x.ptr) for x in opts}) != K:
                raise ValueError("optimizers must be distinct: one borrowed HyqOpt per state")
            oarr = (_P(_abi.HyqOpt) * K)(*[x.ptr for x in opts])
            deps = tuple(opts)
        super().__init__(lib.hyq_vqd_new(ap, H.ptr, oarr, byref(o)), "hyq_vqd_new",
                         (ansatz, pins, H, o, bb, ti, oarr), deps)
        self.n_states, self.nparams, self.optimizers = K, npar, deps

    def max_overlap(self) -> float:
        """Largest |<psi_k*|psi_j*>|^2 (j < k) measured at the final points."""
        v = c_double(0.0)
        rc = lib.hyq_vqd_max_overlap(self.ptr, byref(v))
        if rc < 0:
            raise HyqError(rc, "hyq_vqd_max_overlap failed")
        return v.value


def _addr(p) -> int:
    """Address behind a ctypes pointer (0 for NULL)."""
    return ctypes.cast(p, ctypes.c_void_p).value or 0


class SSVQE(Algorithm):
    """Subspace-search VQE: one borrowed optimizer minimizes sum_k w_k <x_k|U^dag H U|x_k>. weights strictly
    decreasing > 0 (default K..1); basis_states distinct bitstrings < 2^n (default 0..K-1)."""

    def __init__(self, ansatz, H: Observable, opt: HyqOpt, weights: Optional[Sequence[float]] = None,
                 basis_states: Optional[Sequence[int]] = None, **options):
        _require()
        if not isinstance(H, Observable):
            raise TypeError("H must be an Observable")
        if not isinstance(opt, HyqOpt):
            raise TypeError("opt must be a HyqOpt")
        o = _fill(HyqSsvqeOptions, "hyq_ssvqe_options_init", options, "SSVQE")
        pins: list = []
        ap = _cp(ansatz, pins)
        n, npar, K = int(ap.contents.nqubits), _nparams(ap), int(o.n_states)
        if opt.n != npar:
            raise ValueError("opt must have nparams = %d (the ansatz)" % npar)
        wa = ba = None
        if weights is not None:
            wl = _floats("weights", weights)
            if len(wl) != K:
                raise ValueError("weights needs exactly n_states = %d values" % K)
            if any(w <= 0.0 for w in wl) or any(not wl[i] < wl[i - 1] for i in range(1, K)):
                raise ValueError("weights must be > 0 and strictly decreasing, got %r" % (wl,))
            wa = _abi.doubles(wl)
            o.weights = ctypes.cast(wa, _PD)
        if basis_states is not None:
            bl = [_abi.check_int("basis_states", b, 0, (1 << n) - 1) for b in basis_states]
            if len(bl) != K or len(set(bl)) != K:
                raise ValueError("basis_states needs n_states = %d distinct bitstrings" % K)
            ba = (c_uint64 * K)(*bl)
            o.basis_states = ctypes.cast(ba, POINTER(c_uint64))
        super().__init__(lib.hyq_ssvqe_new(ap, H.ptr, opt.ptr, byref(o)), "hyq_ssvqe_new",
                         (ansatz, pins, H, o, wa, ba), (opt,))
        self.n_states, self.nparams, self.opt = K, npar, opt


__all__ = ["HAVE_EXCITED_SYMBOLS", "HYQ_EXCITED_OVERLAP_ADJOINT", "HYQ_EXCITED_OVERLAP_DESTRUCTIVE_SWAP",
           "HYQ_EXCITED_OVERLAP_SWAP_TEST", "HYQ_VQD_OPT_COBYLA", "HYQ_VQD_OPT_SPSA", "HYQ_VQD_OPT_CMAES",
           "HYQ_VQD_OPT_LBFGS_PSR", "HYQ_VQD_OPT_ADAM_PSR", "HYQ_VQD_OPT_ROTOSOLVE", "HYQ_VQD_OPT_SPSA2", "QSE", "NOQKD",
           "VQD", "SSVQE", "gevp_solve", "subspace_split"]
