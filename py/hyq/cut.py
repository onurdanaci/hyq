"""Multi-cut circuit cutting & entanglement forging (r027a include/hyq/cut.h): stdlib ctypes wrappers (r027b).

    import hyq
    from hyq import cut
    plan = cut.CutPlan(circ, 4, [0, 0, 1, 1, 2, 2, 3, 3])          # or CutPlan(circ, 4, max_block_qubits=2): auto partition
    r = cut.cut_eval_observable(plan, H, theta, backend)            # r.value == uncut <H> (CPM, exact mode)
    sub = plan.subcircuit(1, 0, 3, "real")                          # an OwnedCircuit: sub.draw("text"), any Backend
    mux = cut.MuxBackend([qpu_a, qpu_b], max_qubits=[3, 5])         # one hyq_backend over several small registers
    hyq.run(cut.CutBlockVQE(plan, H, theta0, surrogate="homotopy"), mux)
    f = cut.forge_eval_energy(U, theta, [0b0011, 0b0101, 0b1010], H8, backend)   # 2N-qubit <H> from N-qubit circuits
    hyq.run(cut.ForgedVQE(U, [0b0011, 0b0101, 0b1010], H8, hyq.COBYLA(theta0)), backend)

Options mirror the C structs field by field (hyq_cut_options, hyq_forge_options, hyq_cut_block_opt_options). Enum
fields are set through dedicated keywords as names or the exact HYQ_* ints: model= ("cpm" | "spm_diag" | "spm_cross" |
"spm_custom", with custom_pairs=[(i, j), ...]), norm= ("none" | "trace"), picture= ("schrodinger" | "heisenberg"),
prep= ("entangling" | "product"), lambdas= ("jacobi" or a list of fixed weights), surrogate= ("sub" | "sign" |
"homotopy"), inner_opt= ("rotosolve" | "psr_gd" | "cobyla"), policy= ("body_round_robin" | "tightest_fit"). Validation is
strict: bools are refused for integer fields, 0 / 1 switches accept only bool / 0 / 1 (Trap #47), integers, uint64
bitstrings and size_t pair indices are range-checked and never wrapped (Trap #38), and every angle and weight must be
finite (Trap #48: HyqError(HYQ_E_NUMERIC), the code the C library returns). Only the standard library is imported.
"""
from __future__ import annotations

import concurrent.futures
import ctypes
import math
import os
from ctypes import POINTER, Structure, byref, c_double, c_int, c_int32, c_size_t, c_uint32, c_uint64, c_void_p
from dataclasses import dataclass, field
from typing import List, Optional, Sequence, Tuple

from . import _abi
from .algorithms import Algorithm, HyqOpt, Observable
from .backends import _PCIRC, Backend, Handle, ItemResult, PythonQpuBackend, Request, copy_reply
from .primitives import OwnedCircuit, _cp
from .report import Cost, HyqError

lib = _abi.lib
U64 = (1 << 64) - 1
SIZE_MAX = (1 << (8 * ctypes.sizeof(c_size_t))) - 1

HYQ_CUT_MAX_QUBITS, HYQ_CUT_MAX_BLOCKS, HYQ_CUT_MAX_SCHMIDT_K, HYQ_CUT_DEFAULT_MAX_TERMS = 62, 32, 64, 1024
HYQ_FORGE_FLAG_NOISY_JACOBI_BIAS = 1 << 16
HYQ_FORGE_PICTURE_SCHRODINGER, HYQ_FORGE_PICTURE_HEISENBERG = 1, 2
HYQ_FORGE_PREP_ENTANGLING, HYQ_FORGE_PREP_PRODUCT = 1, 2
HYQ_FORGE_LAMBDA_JACOBI, HYQ_FORGE_LAMBDA_FIXED = 1, 2
HYQ_FORGE_HOP_EDDINS_CZ, HYQ_FORGE_HOP_GIVENS = 1, 2
HYQ_CUT_MODEL_CPM, HYQ_CUT_MODEL_SPM_DIAG, HYQ_CUT_MODEL_SPM_CROSS, HYQ_CUT_MODEL_SPM_CUSTOM = 1, 2, 3, 4
HYQ_CUT_NORM_NONE, HYQ_CUT_NORM_TRACE = 0, 1
HYQ_CUT_SURROGATE_SUB, HYQ_CUT_SURROGATE_SIGN, HYQ_CUT_SURROGATE_HOMOTOPY = 1, 2, 3
HYQ_CUT_INNER_OPT_ROTOSOLVE, HYQ_CUT_INNER_OPT_PSR_GD, HYQ_CUT_INNER_OPT_COBYLA = 1, 2, 3
HYQ_CUT_MUX_BODY_ROUND_ROBIN, HYQ_CUT_MUX_BODY_TIGHTEST_FIT = 1, 2

_PICTURE = {"schrodinger": 1, "heisenberg": 2}
_PREP = {"entangling": 1, "product": 2}
_HOP = {"eddins_cz": 1, "givens": 2}
_MODEL = {"cpm": 1, "spm_diag": 2, "spm_cross": 3, "spm_custom": 4}
_NORM = {"none": 0, "trace": 1}
_SURR = {"sub": 1, "sign": 2, "homotopy": 3}
_INNER = {"rotosolve": 1, "psr_gd": 2, "cobyla": 3}
_POLICY = {"body_round_robin": 1, "tightest_fit": 2}
_IMAG = {"body": -1, "real": 0, "imag": 1}


# ================================================================== LP64 structs (cut.h, zero implicit padding)
class HyqForgeOptions(Structure):  # 72 B
    _fields_ = [("struct_size", c_size_t), ("picture", c_int32), ("prep_kind", c_int32), ("lambda_mode", c_int32),
                ("spin_symmetric", c_int32), ("skip_pauli_symmetries", c_int32), ("group_commuting", c_int32),
                ("fold", c_int32), ("max_product_hamming", c_int32), ("shots_per_group", c_uint64),
                ("copysamples", c_uint64), ("seed", c_uint64), ("fixed_lambdas", POINTER(c_double))]


class HyqForgeEvalResult(Structure):  # 80 B
    _fields_ = [("energy", c_double), ("energy_var", c_double), ("lambda_l1_norm", c_double),
                ("sampling_l1_overhead", c_double), ("unique_subcircuits", c_size_t), ("flags", c_uint32),
                ("reserved", c_uint32), ("cost", _abi.HyqCost)]


class HyqCutPlanInfo(Structure):  # 48 B
    _fields_ = [("nqubits", c_int32), ("nblocks", c_int32), ("max_block_qubits", c_int32), ("max_exec_qubits", c_int32),
                ("ncut_ops", c_size_t), ("total_branches", c_uint64), ("full_cpm_terms", c_uint64),
                ("deduplicated_subcircuits", c_size_t)]


class HyqCutOptions(Structure):  # 80 B
    _fields_ = [("struct_size", c_size_t), ("model", c_int32), ("norm_mode", c_int32), ("group_commuting", c_int32),
                ("fold", c_int32), ("deduplicate_local", c_int32), ("reserved", c_int32), ("max_cut_terms", c_size_t),
                ("shots_per_group", c_uint64), ("seed", c_uint64), ("ncustom_pairs", c_size_t),
                ("custom_pair_i", POINTER(c_size_t)), ("custom_pair_j", POINTER(c_size_t))]


class HyqCutEvalResult(Structure):  # 88 B
    _fields_ = [("value", c_double), ("value_im", c_double), ("variance", c_double), ("trace_m", c_double),
                ("terms_evaluated", c_size_t), ("subcircuits_run", c_size_t), ("flags", c_uint32),
                ("variational_safe", c_int32), ("cost", _abi.HyqCost)]


class HyqCutPsdReport(Structure):  # 104 B
    _fields_ = [("min_eigval", c_double), ("max_eigval", c_double), ("trace_m", c_double), ("neg_mass", c_double),
                ("gram_min_eigval", c_double), ("gram_max_eigval", c_double), ("is_psd", c_int32),
                ("algebraic_psd", c_int32), ("gram_clipped", c_int32), ("reserved", c_int32), ("gram_dim", c_size_t),
                ("cost", _abi.HyqCost)]


class HyqCutBlockOptOptions(Structure):  # 72 B
    _fields_ = [("struct_size", c_size_t), ("surrogate_kind", c_int32), ("inner_opt_kind", c_int32),
                ("max_sweeps", c_int32), ("inner_steps", c_int32), ("homotopy_warmup_sweeps", c_int32),
                ("polish_true_cost", c_int32), ("homotopy_t_start", c_double), ("homotopy_t_end", c_double),
                ("inner_lr", c_double), ("sign_zero_tol", c_double), ("ftol", c_double)]


#: header sizes (cut.h "LP64 layout" comments)
STRUCT_SIZES = {HyqForgeOptions: 72, HyqForgeEvalResult: 80, HyqCutPlanInfo: 48, HyqCutOptions: 80,
                HyqCutEvalResult: 88, HyqCutPsdReport: 104, HyqCutBlockOptOptions: 72}

_P = POINTER
_PD = _P(c_double)
_PA = _P(_abi.HyqAlg)
_PO = _P(_abi.HyqObservable)
_PB = _P(_abi.HyqBackend)
_PU64 = _P(c_uint64)
_PPLAN = c_void_p
_SIGS = {
    "hyq_forge_options_init": (None, [_P(HyqForgeOptions)]),
    "hyq_cut_options_init": (None, [_P(HyqCutOptions)]),
    "hyq_cut_block_opt_options_init": (None, [_P(HyqCutBlockOptOptions)]),
    "hyq_forge_hop_ansatz_nparams": (c_int32, [c_int32, c_int32, c_int32]),
    "hyq_forge_hop_ansatz_new": (c_int, [c_int32, c_int32, c_int32, _P(c_void_p)]),
    "hyq_forge_prep_phi_circuit_new": (c_int, [c_int32, c_uint64, c_uint64, c_int32, _PCIRC, _P(c_void_p)]),
    "hyq_forge_solve_lambdas_jacobi": (c_int, [c_size_t, _PD, _PD, _PD]),
    "hyq_forge_eval_energy": (c_int, [_PCIRC, _PCIRC, _PD, _PD, _PU64, _PU64, c_size_t, _PO, _PB,
                                      _P(HyqForgeOptions), _P(HyqForgeEvalResult), _PD, _PD]),
    "hyq_forge_vqe_new": (_PA, [_PCIRC, _PCIRC, _PU64, _PU64, c_size_t, _PO, _P(_abi.HyqOpt), _P(HyqForgeOptions)]),
    "hyq_forge_vqe_lambdas": (c_int, [_PA, _P(c_size_t), _P(_PD), _P(_PD)]),
    "hyq_cut_auto_partition": (c_int, [_PCIRC, c_int32, c_int32, _P(c_int32), _P(c_size_t)]),
    "hyq_cut_plan_new": (c_int, [_PCIRC, c_int32, _P(c_int32), _P(_PPLAN)]),
    "hyq_cut_plan_destroy": (None, [_PPLAN]),
    "hyq_cut_plan_inspect": (c_int, [_PPLAN, _P(HyqCutPlanInfo), _P(c_int32), _PU64]),
    "hyq_cut_plan_subcircuit_new": (c_int, [_PPLAN, c_int32, c_size_t, c_size_t, c_int32, _P(c_void_p)]),
    "hyq_cut_eval_observable": (c_int, [_PPLAN, _PO, _PD, _PB, _P(HyqCutOptions), _P(HyqCutEvalResult)]),
    "hyq_cut_eval_matrix_element": (c_int, [_PPLAN, _PD, _PPLAN, _PD, _PO, _PB, _P(HyqCutOptions),
                                            _P(HyqCutEvalResult)]),
    "hyq_cut_check_trace_psd": (c_int, [_PPLAN, _PD, _PB, _P(HyqCutOptions), c_double, _P(HyqCutPsdReport)]),
    "hyq_cut_vqe_new": (_PA, [_PPLAN, _PO, _P(_abi.HyqOpt), _P(HyqCutOptions)]),
    "hyq_cut_block_vqe_new": (_PA, [_PPLAN, _PO, _PD, _P(HyqCutOptions), _P(HyqCutBlockOptOptions)]),
    "hyq_cut_block_vqe_trajectory": (c_int, [_PA, _P(c_size_t), _P(_PD), _P(_PD)]),
    "hyq_cut_mux_backend_new": (_PB, [_P(_PB), c_size_t, _P(c_int32), c_int32]),
}
#: False if the loaded libhyq predates r027a
HAVE_CUT_SYMBOLS = all(hasattr(lib, s) for s in _SIGS)
if HAVE_CUT_SYMBOLS:
    for _name, (_res, _args) in _SIGS.items():
        _f = getattr(lib, _name)
        _f.restype, _f.argtypes = _res, _args

#: (struct, field) -> byte offset from the cut.h "offset N:" comments (checked at import; the test re-derives all)
_OFFSETS = {(HyqForgeOptions, "shots_per_group"): 40, (HyqForgeOptions, "fixed_lambdas"): 64,
            (HyqForgeEvalResult, "unique_subcircuits"): 32, (HyqForgeEvalResult, "cost"): 48,
            (HyqCutPlanInfo, "ncut_ops"): 16, (HyqCutPlanInfo, "deduplicated_subcircuits"): 40,
            (HyqCutOptions, "reserved"): 28, (HyqCutOptions, "max_cut_terms"): 32, (HyqCutOptions, "custom_pair_j"): 72,
            (HyqCutEvalResult, "variational_safe"): 52, (HyqCutEvalResult, "cost"): 56,
            (HyqCutPsdReport, "is_psd"): 48, (HyqCutPsdReport, "gram_dim"): 64, (HyqCutPsdReport, "cost"): 72,
            (HyqCutBlockOptOptions, "polish_true_cost"): 28, (HyqCutBlockOptOptions, "ftol"): 64}


def _layout_check() -> None:
    """C sizeof (written by the three *_options_init into struct_size) == ctypes sizeof == header, for all 7 structs."""
    for T, want in STRUCT_SIZES.items():
        if ctypes.sizeof(T) != want:
            raise ImportError("hyq.cut: ctypes %s is %d B, header %d B" % (T.__name__, ctypes.sizeof(T), want))
    for (T, f), off in _OFFSETS.items():
        if getattr(T, f).offset != off:
            raise ImportError("hyq.cut: %s.%s at offset %d, header %d" % (T.__name__, f, getattr(T, f).offset, off))
    if not HAVE_CUT_SYMBOLS:
        return
    for T, fn in ((HyqForgeOptions, "hyq_forge_options_init"), (HyqCutOptions, "hyq_cut_options_init"),
                  (HyqCutBlockOptOptions, "hyq_cut_block_opt_options_init")):
        buf = (ctypes.c_ubyte * 512)()
        getattr(lib, fn)(ctypes.cast(buf, POINTER(T)))
        size = c_size_t.from_buffer(buf).value
        if size != ctypes.sizeof(T):
            raise ImportError("hyq.cut: %s C sizeof %d, ctypes %d" % (T.__name__, size, ctypes.sizeof(T)))


_layout_check()


def _require() -> None:
    if not HAVE_CUT_SYMBOLS:
        raise HyqError(_abi.HYQ_E_UNSUPPORTED, "this libhyq predates r027a (no hyq_cut_* / hyq_forge_* symbols)")


_RC_TEXT = {_abi.HYQ_E_ARG: "invalid argument (see include/hyq/cut.h validation)",
            _abi.HYQ_E_UNSUPPORTED: "unsupported (S(n, K) > 2^20, NORM_TRACE matrix element, or a too-wide item)",
            _abi.HYQ_E_NUMERIC: "non-finite angle, weight or result (Trap #48), or |Tr M| <= 1e-15 under NORM_TRACE",
            _abi.HYQ_E_BACKEND: "backend failed or its reply failed validation",
            _abi.HYQ_E_BUDGET: "branch-pair count exceeds max_cut_terms", _abi.HYQ_E_MEMORY: "out of memory"}


def _fail(fn: str, rc: int, backend: Optional[Backend] = None):
    msg = "%s: %s" % (fn, _RC_TEXT.get(rc, "status %d" % rc))
    if backend is not None:
        msg += " | backend: %s" % backend.error()
    raise HyqError(rc, msg)


# ================================================================== validation helpers (Traps #38 / #47 / #48)
def _enum(name: str, v, table: dict) -> int:
    """A name from table or an exact int constant (Trap #47: bool and float refused, never coerced)."""
    if isinstance(v, str):
        if v.lower() not in table:
            raise ValueError("%s must be one of %s, got %r" % (name, sorted(table), v))
        return table[v.lower()]
    if isinstance(v, bool) or not isinstance(v, int):
        raise TypeError("%s must be one of %s or an int constant (bool / float refused), got %r"
                        % (name, sorted(table), type(v).__name__))
    if v not in table.values():  # exact header constants only (C refuses the rest; pure-Python paths must too)
        raise ValueError("%s must be one of %s (%s), got %r" % (name, sorted(table.values()), sorted(table), v))
    return int(v)


def _switch(name: str, v) -> int:
    if isinstance(v, bool):
        return 1 if v else 0
    if isinstance(v, int) and v in (0, 1):
        return int(v)
    raise ValueError("%s must be a bool or 0 / 1, got %r" % (name, v))


def _finite(name: str, v) -> float:
    x = _abi.check_float(name, v)
    if not math.isfinite(x):
        raise HyqError(_abi.HYQ_E_NUMERIC, "%s must be finite, got %r (Trap #48)" % (name, v))
    return x


def _fill(T, init: str, options: dict, what: str, switches: Tuple[str, ...], hidden: Tuple[str, ...]):
    o = T()
    getattr(lib, init)(byref(o))
    types = {f[0]: f[1] for f in T._fields_}
    for k, v in options.items():
        if k in hidden or k not in types or k == "struct_size":
            raise TypeError("unknown %s option %r (enums and pointers use their own keyword)" % (what, k))
        t = types[k]
        if k in switches:
            v = _switch(k, v)
        elif t is c_double:
            v = _finite(k, v)
        elif t is c_int32:  # Trap #38: range-checked, never wrapped (bool rejected by check_int)
            v = _abi.check_int(k, v, -2 ** 31, 2 ** 31 - 1)
        elif t in (c_uint64, c_size_t):
            v = _abi.check_int(k, v, 0, U64 if t is c_uint64 else SIZE_MAX)
        else:
            raise TypeError("%s option %r is set through a dedicated keyword" % (what, k))
        setattr(o, k, v)
    return o


def _cut_opts(options: dict, pins: list, model="cpm", norm="none", custom_pairs=None) -> HyqCutOptions:
    o = _fill(HyqCutOptions, "hyq_cut_options_init", options, "cut",
              ("group_commuting", "deduplicate_local"), ("reserved", "model", "norm_mode", "ncustom_pairs",
                                                         "custom_pair_i", "custom_pair_j"))
    o.model = _enum("model", model, _MODEL)
    o.norm_mode = _enum("norm", norm, _NORM)
    if custom_pairs is not None and o.model != HYQ_CUT_MODEL_SPM_CUSTOM:
        raise ValueError("custom_pairs requires model='spm_custom' (C ignores them under any other model)")
    if custom_pairs is None and o.model == HYQ_CUT_MODEL_SPM_CUSTOM:
        raise ValueError("model='spm_custom' requires custom_pairs")
    if custom_pairs is not None:
        prs = [tuple(p) for p in custom_pairs]
        if not prs or any(len(p) != 2 for p in prs):
            raise ValueError("custom_pairs must be a non-empty list of (i, j) branch-index pairs")
        ii = (c_size_t * len(prs))(*[_abi.check_int("custom_pairs[%d][0]" % n, p[0], 0, SIZE_MAX) for n, p in enumerate(prs)])
        jj = (c_size_t * len(prs))(*[_abi.check_int("custom_pairs[%d][1]" % n, p[1], 0, SIZE_MAX) for n, p in enumerate(prs)])
        pins.extend([ii, jj])
        o.ncustom_pairs, o.custom_pair_i, o.custom_pair_j = len(prs), ctypes.cast(ii, _P(c_size_t)), ctypes.cast(jj, _P(c_size_t))
    return o


def _theta(name: str, theta, nparams: int, pins: list):
    """None for a parameter-free circuit; else exactly nparams finite floats (Trap #48 -> HYQ_E_NUMERIC)."""
    if nparams == 0:
        if theta is not None and len(theta) != 0:
            raise ValueError("%s has %d values but the circuit has no parameters" % (name, len(theta)))
        return None
    if theta is None or len(theta) != nparams:
        raise ValueError("%s needs exactly %d values" % (name, nparams))
    arr = _abi.doubles([_finite("%s[%d]" % (name, i), v) for i, v in enumerate(theta)])
    pins.append(arr)
    return ctypes.cast(arr, _PD)


def _obs(name: str, H) -> Observable:
    if not isinstance(H, Observable):
        raise TypeError("%s must be a hyq Observable, got %r" % (name, type(H).__name__))
    return H


def _backend(b) -> Backend:
    if not isinstance(b, Backend):
        raise TypeError("backend must be a hyq Backend, got %r" % type(b).__name__)
    return b


def _opt(opt, nparams: int, what: str) -> HyqOpt:
    """A hyq_opt (SPSA, CMAES, COBYLA) of exactly nparams dimensions. hyq_opt carries no dimension under HYQ_ABI = 3:
    C reads ask() points and writes best() into nparams-sized buffers, so a mismatch is a heap over-read / overflow
    (Trap #38). Gradient optimizers (GradOpt) drive GradVQE / PSROpt, not these algorithms."""
    if not isinstance(opt, HyqOpt):
        raise TypeError("opt must be a hyq_opt optimizer (SPSA, CMAES, COBYLA), got %r (GradOpt drives GradVQE / "
                        "PSROpt)" % type(opt).__name__)
    if opt.n != nparams:
        raise ValueError("%s needs an optimizer over %d parameters, got one over %d (Trap #38)" % (what, nparams, opt.n))
    return opt


def _bits(name: str, bits, nbits: int, pins: list):
    """uint64 sector bitmasks, each < 2^nbits (Trap #38: range-checked before marshaling, never wrapped)."""
    vals = [_abi.check_int("%s[%d]" % (name, i), b, 0, (1 << nbits) - 1) for i, b in enumerate(bits)]
    if not vals:
        raise ValueError("%s must be non-empty" % name)
    arr = (c_uint64 * len(vals))(*vals)
    pins.append(arr)
    return ctypes.cast(arr, _PU64), len(vals)


# ================================================================== result types
@dataclass
class CutEvalResult:
    value: float
    value_im: float
    variance: float
    trace_m: float
    terms_evaluated: int
    subcircuits_run: int
    flags: int
    variational_safe: int
    cost: Cost

    @classmethod
    def from_c(cls, r: HyqCutEvalResult) -> "CutEvalResult":
        return cls(float(r.value), float(r.value_im), float(r.variance), float(r.trace_m), int(r.terms_evaluated),
                   int(r.subcircuits_run), int(r.flags), int(r.variational_safe), Cost.from_c(r.cost))


@dataclass
class PsdReport:
    min_eigval: float
    max_eigval: float
    trace_m: float
    neg_mass: float
    gram_min_eigval: float
    gram_max_eigval: float
    is_psd: int
    algebraic_psd: int
    gram_clipped: int
    gram_dim: int
    cost: Cost

    @classmethod
    def from_c(cls, r: HyqCutPsdReport) -> "PsdReport":
        return cls(float(r.min_eigval), float(r.max_eigval), float(r.trace_m), float(r.neg_mass), float(r.gram_min_eigval),
                   float(r.gram_max_eigval), int(r.is_psd), int(r.algebraic_psd), int(r.gram_clipped), int(r.gram_dim),
                   Cost.from_c(r.cost))


@dataclass
class ForgeEvalResult:
    energy: float
    energy_var: float
    lambda_l1_norm: float
    sampling_l1_overhead: float
    unique_subcircuits: int
    flags: int
    cost: Cost
    lambdas: List[float] = field(default_factory=list)
    h_matrix: List[List[float]] = field(default_factory=list)


@dataclass
class PlanInfo:
    nqubits: int
    nblocks: int
    max_block_qubits: int
    max_exec_qubits: int
    ncut_ops: int
    total_branches: int
    full_cpm_terms: int
    deduplicated_subcircuits: int


# ================================================================== Track (b): plans and evaluators
def cut_auto_partition(circuit, nblocks: int, max_block_qubits: int) -> Tuple[List[int], int]:
    """Exact minimum sum_g log2(S_g) K-way partition: (qubit_block, ncut_ops). HYQ_E_UNSUPPORTED if S(n, K) > 2^20."""
    _require()
    pins: list = []
    cp = _cp(circuit, pins)
    n = int(cp.contents.nqubits)
    K = _abi.check_int("nblocks", nblocks, 2, HYQ_CUT_MAX_BLOCKS)
    mb = _abi.check_int("max_block_qubits", max_block_qubits, 1, HYQ_CUT_MAX_QUBITS)
    qb = (c_int32 * max(1, n))()
    nc = c_size_t(0)
    rc = lib.hyq_cut_auto_partition(cp, K, mb, qb, byref(nc))
    if rc < 0:
        _fail("hyq_cut_auto_partition", rc)
    return [int(qb[i]) for i in range(n)], int(nc.value)


class CutPlan(Handle):
    """An immutable validated K-block horizontal partition plan (`hyq_cut_plan *`; owns a copy of the circuit).
    qubit_block None: hyq_cut_auto_partition with max_block_qubits (default ceil(n / K)). A Handle: `.close()`,
    `with`, borrow counting (algorithms built on it defer the C destroy)."""

    def __init__(self, circuit, nblocks: int, qubit_block: Optional[Sequence[int]] = None, *,
                 max_block_qubits: Optional[int] = None):
        _require()
        pins: list = []
        cp = _cp(circuit, pins)
        n = int(cp.contents.nqubits)
        K = _abi.check_int("nblocks", nblocks, 2, HYQ_CUT_MAX_BLOCKS)
        if qubit_block is None:
            mb = -(-n // K) if max_block_qubits is None else max_block_qubits
            qubit_block, _ = cut_auto_partition(circuit, K, mb)
        elif max_block_qubits is not None:
            raise ValueError("max_block_qubits is only used when qubit_block is None (auto partition)")
        qbl = list(qubit_block)
        if len(qbl) != n:
            raise ValueError("qubit_block needs exactly nqubits = %d entries, got %d" % (n, len(qbl)))
        qb = (c_int32 * n)(*[_abi.check_int("qubit_block[%d]" % q, v, 0, K - 1) for q, v in enumerate(qbl)])
        out = c_void_p()
        rc = lib.hyq_cut_plan_new(cp, K, qb, byref(out))
        if rc < 0:
            _fail("hyq_cut_plan_new", rc)
        self._init_handle(out, "CutPlan")
        self.qubit_block = qbl
        i = HyqCutPlanInfo()
        bq = (c_int32 * K)()
        bb = (c_uint64 * K)()
        rc = lib.hyq_cut_plan_inspect(self._raw, byref(i), bq, bb)
        if rc < 0:
            self.close()
            _fail("hyq_cut_plan_inspect", rc)
        self.info = PlanInfo(int(i.nqubits), int(i.nblocks), int(i.max_block_qubits), int(i.max_exec_qubits),
                             int(i.ncut_ops), int(i.total_branches), int(i.full_cpm_terms), int(i.deduplicated_subcircuits))
        self.block_qubits = [int(bq[k]) for k in range(K)]
        self.block_branches = [int(bb[k]) for k in range(K)]
        self.nparams = int(cp.contents.nparams)

    def _free(self, raw) -> None:
        lib.hyq_cut_plan_destroy(raw)

    @property
    def ptr(self):
        self._check_usable()
        return self._raw

    @property
    def max_exec_qubits(self) -> int:
        """The widest register any sub-circuit needs: size ReadoutFix / device layouts with this."""
        return self.info.max_exec_qubits

    def subcircuit(self, block_k: int, branch_i: int, branch_j: int, imag_part="real") -> OwnedCircuit:
        """Block k's sub-circuit for global branch pair (i, j): n_k qubits when i|_k == j|_k, else the (n_k + 1)-qubit
        0-Toffoli cut-local Hadamard circuit ("body" | "real" | "imag"; IMAG needs differing local branches)."""
        k = _abi.check_int("block_k", block_k, 0, self.info.nblocks - 1)
        T = self.info.total_branches
        bi = _abi.check_int("branch_i", branch_i, 0, min(T - 1, SIZE_MAX))
        bj = _abi.check_int("branch_j", branch_j, 0, min(T - 1, SIZE_MAX))
        ip = _enum("imag_part", imag_part, _IMAG)
        out = c_void_p()
        rc = lib.hyq_cut_plan_subcircuit_new(self.ptr, k, bi, bj, ip, byref(out))
        if rc < 0:
            _fail("hyq_cut_plan_subcircuit_new", rc)
        return OwnedCircuit(out.value, "hyq_cut_plan_subcircuit_new")


def _plan(p) -> CutPlan:
    if not isinstance(p, CutPlan):
        raise TypeError("plan must be a hyq.cut.CutPlan, got %r" % type(p).__name__)
    return p


def cut_eval_observable(plan: CutPlan, O: Observable, theta, backend: Backend, *, model="cpm", norm="none",
                        custom_pairs=None, **options) -> CutEvalResult:
    """Reconstructed <O>_theta (CPM exact, or an SPM subset). options: group_commuting, fold, deduplicate_local,
    max_cut_terms, shots_per_group, seed."""
    _require()
    _plan(plan), _obs("O", O), _backend(backend)
    pins: list = []
    o = _cut_opts(options, pins, model, norm, custom_pairs)
    th = _theta("theta", theta, plan.nparams, pins)
    r = HyqCutEvalResult()
    rc = lib.hyq_cut_eval_observable(plan.ptr, O.ptr, th, backend.ptr, byref(o), byref(r))
    if rc < 0:
        _fail("hyq_cut_eval_observable", rc, backend)
    return CutEvalResult.from_c(r)


def cut_eval_matrix_element(plan_a: CutPlan, theta_a, plan_b: CutPlan, theta_b, backend: Backend, O=None, *,
                            model="cpm", custom_pairs=None, **options) -> CutEvalResult:
    """<psi_a|O|psi_b> (O None: overlap) via CTRL_BOTH block factors; value + i value_im."""
    _require()
    _plan(plan_a), _plan(plan_b), _backend(backend)
    if O is not None:
        _obs("O", O)
    pins: list = []
    o = _cut_opts(options, pins, model, "none", custom_pairs)
    ta = _theta("theta_a", theta_a, plan_a.nparams, pins)
    tb = _theta("theta_b", theta_b, plan_b.nparams, pins)
    r = HyqCutEvalResult()
    rc = lib.hyq_cut_eval_matrix_element(plan_a.ptr, ta, plan_b.ptr, tb, O.ptr if O is not None else None, backend.ptr,
                                         byref(o), byref(r))
    if rc < 0:
        _fail("hyq_cut_eval_matrix_element", rc, backend)
    return CutEvalResult.from_c(r)


def cut_check_trace_psd(plan: CutPlan, theta, backend: Backend, psd_tol: float = 0.0, *, model="spm_diag",
                        custom_pairs=None, **options) -> PsdReport:
    """T x T Gram-factorized PSD / variational-bound check of the chosen branch-pair model (H4 report)."""
    _require()
    _plan(plan), _backend(backend)
    pins: list = []
    o = _cut_opts(options, pins, model, "none", custom_pairs)
    th = _theta("theta", theta, plan.nparams, pins)
    r = HyqCutPsdReport()
    rc = lib.hyq_cut_check_trace_psd(plan.ptr, th, backend.ptr, byref(o), _finite("psd_tol", psd_tol), byref(r))
    if rc < 0:
        _fail("hyq_cut_check_trace_psd", rc, backend)
    return PsdReport.from_c(r)


class CutVQE(Algorithm):
    """hyq_opt-driven VQE whose every energy is a cut reconstruction (report values = [E_best, theta_best...],
    quantum_size = 2^max_exec_qubits). The plan is deep-copied by C; opt is borrowed (borrow-counted)."""

    def __init__(self, plan: CutPlan, H: Observable, opt, *, model="cpm", norm="none", custom_pairs=None, **options):
        _require()
        _plan(plan), _obs("H", H), _opt(opt, plan.nparams, "CutVQE")
        pins: list = []
        o = _cut_opts(options, pins, model, norm, custom_pairs)
        super().__init__(lib.hyq_cut_vqe_new(plan.ptr, H.ptr, opt.ptr, byref(o)), "hyq_cut_vqe_new", (plan, H, o, pins), (opt,))
        self.opt = opt


class CutBlockVQE(Algorithm):
    """Murris Ch. 4 Sub / Sign / Homotopy block-coordinate VQE (plan, H, theta0 deep-copied by C).
    Block options: max_sweeps, inner_steps, homotopy_warmup_sweeps, polish_true_cost, homotopy_t_start,
    homotopy_t_end, inner_lr, sign_zero_tol, ftol. cut_options: a dict for hyq_cut_options (model= etc. inside).
    inner_opt "cobyla" is a derivative-free compass trust-region search, not Powell's COBYLA."""

    def __init__(self, plan: CutPlan, H: Observable, theta0, *, surrogate="homotopy", inner_opt="psr_gd",
                 cut_options: Optional[dict] = None, **options):
        _require()
        _plan(plan), _obs("H", H)
        pins: list = []
        co_kw = dict(cut_options or {})
        model, norm, cps = co_kw.pop("model", "cpm"), co_kw.pop("norm", "none"), co_kw.pop("custom_pairs", None)
        co = _cut_opts(co_kw, pins, model, norm, cps)
        bo = _fill(HyqCutBlockOptOptions, "hyq_cut_block_opt_options_init", options, "CutBlockVQE", ("polish_true_cost",),
                   ("surrogate_kind", "inner_opt_kind"))
        bo.surrogate_kind = _enum("surrogate", surrogate, _SURR)
        bo.inner_opt_kind = _enum("inner_opt", inner_opt, _INNER)
        th = _theta("theta0", theta0, plan.nparams, pins)
        super().__init__(lib.hyq_cut_block_vqe_new(plan.ptr, H.ptr, th, byref(co), byref(bo)), "hyq_cut_block_vqe_new",
                         (plan, H, co, bo, pins))

    def trajectory(self) -> List[Tuple[float, float]]:
        """[(energy, homotopy_t)] per completed sweep (energies are true <H> after cache refresh)."""
        n = c_size_t(0)
        E, t = _PD(), _PD()
        rc = lib.hyq_cut_block_vqe_trajectory(self.ptr, byref(n), byref(E), byref(t))
        if rc < 0:
            _fail("hyq_cut_block_vqe_trajectory", rc)
        return [(float(E[i]), float(t[i])) for i in range(n.value)]


# ================================================================== Track (a): forging
def forge_hop_ansatz_nparams(nqubits: int, layers: int, variant="eddins_cz") -> int:
    _require()
    return int(lib.hyq_forge_hop_ansatz_nparams(_abi.check_int("nqubits", nqubits, -2 ** 31, 2 ** 31 - 1),
                                                _abi.check_int("layers", layers, -2 ** 31, 2 ** 31 - 1),
                                                _enum("variant", variant, _HOP)))


def forge_hop_ansatz(nqubits: int, layers: int, variant="eddins_cz") -> OwnedCircuit:
    """Brick-wall number-preserving hop (CZ-dressed, Eddins) or Givens ansatz, layers * (nqubits - 1) params."""
    _require()
    out = c_void_p()
    rc = lib.hyq_forge_hop_ansatz_new(_abi.check_int("nqubits", nqubits, 2, HYQ_CUT_MAX_QUBITS // 2),
                                      _abi.check_int("layers", layers, 1, 2 ** 31 - 1), _enum("variant", variant, _HOP),
                                      byref(out))
    if rc < 0:
        _fail("hyq_forge_hop_ansatz_new", rc)
    return OwnedCircuit(out.value, "hyq_forge_hop_ansatz_new")


def forge_prep_phi_circuit(n_sector_qubits: int, b_n: int, b_m: Optional[int] = None, phase_p: int = 0,
                           U=None) -> OwnedCircuit:
    """|b_n> (b_m None or == b_n, phase 0) or SM.3 |phi^p_{b_n, b_m}> (p in 0..3), then the sector unitary U."""
    _require()
    N = _abi.check_int("n_sector_qubits", n_sector_qubits, 1, 31)
    bn = _abi.check_int("b_n", b_n, 0, (1 << N) - 1)
    bm = bn if b_m is None else _abi.check_int("b_m", b_m, 0, (1 << N) - 1)
    p = _abi.check_int("phase_p", phase_p, 0, 3)
    pins: list = []
    up = _cp(U, pins) if U is not None else None
    out = c_void_p()
    rc = lib.hyq_forge_prep_phi_circuit_new(N, bn, bm, p, up, byref(out))
    if rc < 0:
        _fail("hyq_forge_prep_phi_circuit_new", rc)
    return OwnedCircuit(out.value, "hyq_forge_prep_phi_circuit_new")


def _square(h) -> Tuple[int, List[float]]:
    rows = [list(r) for r in h]
    k = len(rows)
    if k == 0 or any(len(r) != k for r in rows):
        raise ValueError("h must be a non-empty k x k matrix (list of rows)")
    return k, [_finite("h[%d][%d]" % (i, j), v) for i, r in enumerate(rows) for j, v in enumerate(r)]


def forge_solve_lambdas(h) -> Tuple[float, List[float]]:
    """Exact scale-normalized Jacobi ground state of a real symmetric k x k h: (E_0, lambda), ||lambda||_2 = 1."""
    _require()
    k, flat = _square(h)
    if k > 4096:
        raise ValueError("k = %d > 4096" % k)
    hb = _abi.doubles(flat)
    E, lam = c_double(0.0), (c_double * k)()
    rc = lib.hyq_forge_solve_lambdas_jacobi(k, hb, byref(E), lam)
    if rc < 0:
        _fail("hyq_forge_solve_lambdas_jacobi", rc)
    return float(E.value), [float(lam[i]) for i in range(k)]


def _forge_opts(options: dict, pins: list, picture, prep, lambdas, k: int) -> HyqForgeOptions:
    o = _fill(HyqForgeOptions, "hyq_forge_options_init", options, "forge",
              ("spin_symmetric", "skip_pauli_symmetries", "group_commuting"),
              ("picture", "prep_kind", "lambda_mode", "fixed_lambdas"))
    o.picture = _enum("picture", picture, _PICTURE)
    o.prep_kind = _enum("prep", prep, _PREP)
    if isinstance(lambdas, str) or isinstance(lambdas, int):
        o.lambda_mode = _enum("lambdas", lambdas, {"jacobi": 1})
        if o.lambda_mode == HYQ_FORGE_LAMBDA_FIXED:
            raise ValueError("lambdas: pass the fixed weights as a list to select HYQ_FORGE_LAMBDA_FIXED")
    else:
        vals = [_finite("lambdas[%d]" % i, v) for i, v in enumerate(lambdas)]
        if len(vals) != k:
            raise ValueError("fixed lambdas need exactly k = %d weights, got %d" % (k, len(vals)))
        arr = _abi.doubles(vals)
        pins.append(arr)
        o.lambda_mode, o.fixed_lambdas = HYQ_FORGE_LAMBDA_FIXED, ctypes.cast(arr, _PD)
    return o


def _sectors(circuit_A, circuit_B, bitstrings_A, bitstrings_B, pins: list):
    ca = _cp(circuit_A, pins)
    N = int(ca.contents.nqubits)
    if N > 31:
        raise ValueError("sector circuits have at most 31 qubits (2N <= 62)")
    cb = _cp(circuit_B, pins) if circuit_B is not None else None
    if cb is not None and int(cb.contents.nqubits) != N:
        raise ValueError("circuit_B must have the same qubit count as circuit_A (%d)" % N)
    ba, k = _bits("bitstrings_A", bitstrings_A, N, pins)
    bb = None
    if bitstrings_B is not None:
        bb, kb = _bits("bitstrings_B", bitstrings_B, N, pins)
        if kb != k:
            raise ValueError("bitstrings_B needs k = %d entries, got %d" % (k, kb))
    if k > HYQ_CUT_MAX_SCHMIDT_K:
        raise ValueError("k = %d > %d reference bitstrings" % (k, HYQ_CUT_MAX_SCHMIDT_K))
    return ca, cb, ba, bb, k, N


def forge_eval_energy(circuit_A, theta_A, bitstrings_A, H: Observable, backend: Backend, *, circuit_B=None,
                      theta_B=None, bitstrings_B=None, picture="schrodinger", prep="entangling", lambdas="jacobi",
                      **options) -> ForgeEvalResult:
    """Forged 2N-qubit <H> (bits 0..N-1 sector A, N..2N-1 sector B). options: spin_symmetric (default 1; must be
    0 with circuit_B / bitstrings_B), skip_pauli_symmetries, group_commuting, fold, max_product_hamming,
    shots_per_group, copysamples, seed. Returns the energy, the lambdas used and the k x k h matrix."""
    _require()
    _obs("H", H), _backend(backend)
    pins: list = []
    ca, cb, ba, bb, k, N = _sectors(circuit_A, circuit_B, bitstrings_A, bitstrings_B, pins)
    o = _forge_opts(options, pins, picture, prep, lambdas, k)
    ta = _theta("theta_A", theta_A, int(ca.contents.nparams), pins)
    tb = _theta("theta_B", theta_B, int(cb.contents.nparams), pins) if cb is not None else None
    if cb is None and theta_B is not None:
        raise ValueError("theta_B given without circuit_B")
    r = HyqForgeEvalResult()
    lam, hm = (c_double * k)(), (c_double * (k * k))()
    rc = lib.hyq_forge_eval_energy(ca, cb, ta, tb, ba, bb, k, H.ptr, backend.ptr, byref(o), byref(r), lam, hm)
    if rc < 0:
        _fail("hyq_forge_eval_energy", rc, backend)
    return ForgeEvalResult(float(r.energy), float(r.energy_var), float(r.lambda_l1_norm), float(r.sampling_l1_overhead),
                           int(r.unique_subcircuits), int(r.flags), Cost.from_c(r.cost), [float(lam[i]) for i in range(k)],
                           [[float(hm[i * k + j]) for j in range(k)] for i in range(k)])


class ForgedVQE(Algorithm):
    """Variational entanglement forging: opt drives theta_A (+ theta_B when circuit_B is given or spin_symmetric = 0),
    the inner SM.10 Jacobi solve sets lambda at every evaluation. Report values = [E_best, lambda_best..., theta_best...]."""

    def __init__(self, circuit_A, bitstrings_A, H: Observable, opt, *, circuit_B=None, bitstrings_B=None,
                 picture="schrodinger", prep="entangling", lambdas="jacobi", **options):
        _require()
        _obs("H", H)
        pins: list = []
        ca, cb, ba, bb, k, _ = _sectors(circuit_A, circuit_B, bitstrings_A, bitstrings_B, pins)
        o = _forge_opts(options, pins, picture, prep, lambdas, k)
        npA = int(ca.contents.nparams)
        npB = int(cb.contents.nparams) if cb is not None else npA
        _opt(opt, npA + (0 if o.spin_symmetric == 1 else npB), "ForgedVQE")  # forge.c: np = npA + (split ? npB : 0)
        self.k = k
        super().__init__(lib.hyq_forge_vqe_new(ca, cb, ba, bb, k, H.ptr, opt.ptr, byref(o)), "hyq_forge_vqe_new",
                         (circuit_A, circuit_B, H, o, pins), (opt,))
        self.opt = opt

    def lambdas(self) -> Tuple[List[float], List[List[float]]]:
        """(lambda_best, h_best) of the best evaluated point."""
        kk = c_size_t(0)
        lp, hp = _PD(), _PD()
        rc = lib.hyq_forge_vqe_lambdas(self.ptr, byref(kk), byref(lp), byref(hp))
        if rc < 0:
            _fail("hyq_forge_vqe_lambdas", rc)
        k = kk.value
        return [float(lp[i]) for i in range(k)], [[float(hp[i * k + j]) for j in range(k)] for i in range(k)]


# ================================================================== multi-backend multiplexing
def _backends(backends) -> List[Backend]:
    bs = list(backends)
    if not bs:
        raise ValueError("need at least one inner backend")
    for i, b in enumerate(bs):
        if not isinstance(b, Backend):
            raise TypeError("backends[%d] must be a hyq Backend, got %r" % (i, type(b).__name__))
    return bs


def _maxq(max_qubits, n: int) -> Optional[List[int]]:
    if max_qubits is None:
        return None
    mq = [_abi.check_int("max_qubits[%d]" % i, v, 1, HYQ_CUT_MAX_QUBITS) for i, v in enumerate(max_qubits)]
    if len(mq) != n:
        raise ValueError("max_qubits needs one width per backend (%d), got %d" % (n, len(mq)))
    return mq


class MuxBackend(Backend):
    """C hyq_cut_mux_backend_new: one hyq_backend over several (borrowed, retained until close) inner backends.
    Routes whole contiguous (circuit, theta, fold) body groups round-robin (or tightest width-eligible fit with
    max_qubits); quote() sums the inner quotes on the exact run() split (atomic HYQ_E_BUDGET in hyq_run), and error()
    reports the partial spend when an inner backend fails mid-batch."""

    def __init__(self, backends: Sequence[Backend], *, max_qubits: Optional[Sequence[int]] = None,
                 policy="body_round_robin"):
        _require()
        bs = _backends(backends)
        mq = _maxq(max_qubits, len(bs))
        pol = _enum("policy", policy, _POLICY)
        self._arr = (_PB * len(bs))(*[b.ptr for b in bs])
        self._mq = (c_int32 * len(bs))(*mq) if mq is not None else None
        self.inner = tuple(bs)
        super().__init__(lib.hyq_cut_mux_backend_new(self._arr, len(bs), self._mq, pol), "hyq_cut_mux_backend_new", bs)


def _same_body(x: _abi.HyqItem, y: _abi.HyqItem) -> bool:
    """C mux_same_body: same circuit pointer and fold, and bit-identical theta values."""
    if not x.circuit or ctypes.addressof(x.circuit.contents) != ctypes.addressof(y.circuit.contents) or x.fold != y.fold:
        return False
    if not x.theta and not y.theta:
        return True
    if not x.theta or not y.theta:
        return False
    n = int(x.circuit.contents.nparams)
    return ctypes.string_at(x.theta, 8 * n) == ctypes.string_at(y.theta, 8 * n)


def _closure(h) -> set:
    """Keys of h and of everything whose state its run() touches: Handle._deps, the inner backends of mux layers, and
    a cloud adapter's compiler, manifest (also keyed by its file, so two manifests on one file share a lane),
    transport and the transport's simulator."""
    seen, keys, stack = set(), set(), [h]
    while stack:
        x = stack.pop()
        if x is None or id(x) in seen:
            continue
        seen.add(id(x))
        keys.add(id(x))
        stack.extend(getattr(x, "_deps", ()) or ())
        inner = getattr(x, "inner", ())
        if isinstance(inner, tuple):
            stack.extend(inner)
        for attr in ("compiler", "manifest", "transport", "sim"):
            stack.append(getattr(x, attr, None))
        path = getattr(x, "path", None) if hasattr(x, "_db") else None
        if path is not None:
            keys.add("manifest:" + os.path.realpath(str(path)))
    return keys


def _thread_bound(h) -> bool:
    """True when h's run() uses an object tied to the thread that created it: an open sqlite3 JobManifest
    (sqlite3 connections default to check_same_thread). Such lanes run on the calling thread."""
    seen, stack = set(), [h]
    while stack:
        x = stack.pop()
        if x is None or id(x) in seen:
            continue
        seen.add(id(x))
        if getattr(x, "_db", None) is not None:
            return True
        stack.extend(getattr(x, "_deps", ()) or ())
        inner = getattr(x, "inner", ())
        if isinstance(inner, tuple):
            stack.extend(inner)
        for attr in ("compiler", "manifest", "transport", "sim"):
            stack.append(getattr(x, attr, None))
    return False


def _lanes(bs: Sequence[Backend]) -> List[int]:
    """Union of backends whose dependency closures intersect (the same object twice, ZNE(sim) + sim, ...): one lane,
    run sequentially, because a C backend's run() is not re-entrant and its reply payload is borrowed."""
    cl = [_closure(b) for b in bs]
    lane = list(range(len(bs)))

    def root(i):
        while lane[i] != i:
            lane[i] = lane[lane[i]]
            i = lane[i]
        return i
    for i in range(len(bs)):
        for j in range(i):
            if cl[i] & cl[j]:
                lane[root(i)] = root(j)
    return [root(i) for i in range(len(bs))]


class ParallelMultiQpuBackend(PythonQpuBackend):
    """Python mirror of MuxBackend that runs the per-backend sub-requests concurrently (ThreadPoolExecutor; Eddins
    SM.8): the same routing (whole contiguous body groups, round-robin reset per request, or tightest width-eligible
    fit), the same summed quote(), and a partial-spend error when an inner backend fails after others completed.
    Concurrency is per lane: inner backends that share state (the same object twice, or wrappers over one simulator
    such as ZNE(sim) and sim, found through the Handle dependency graph) share a lane and run in order, each reply
    deep-copied before the next run (the r027a BLOCKER-01 hazard). Cloud adapters sharing a Compiler, transport,
    transport simulator or manifest file share a lane too. A lane holding any adapter that owns an open SQLite
    JobManifest runs whole, in order, on the calling thread (sqlite3 connections are bound to the thread that opened
    them; under serialize=True that is every backend): it still overlaps the other lanes, but two SQLite-manifest
    adapters run one after the other. max_workers counts the calling thread: at 1, or with no other lane, everything
    runs in order on the calling thread and no pool is created. A backend captured only inside a Python executor
    closure is invisible to the graph: give such backends their own simulators, or pass serialize=True.
    The inner backends are dependencies (Handle._deps): closing one makes this backend unusable.
    Results are returned in item order."""

    def __init__(self, backends: Sequence[Backend], *, max_qubits: Optional[Sequence[int]] = None,
                 policy="body_round_robin", max_workers: Optional[int] = None, serialize: bool = False):
        bs = _backends(backends)
        if not isinstance(serialize, bool):
            raise TypeError("serialize must be a bool")
        self.inner = tuple(bs)
        self.lanes = [0] * len(bs) if serialize else _lanes(bs)
        self._mq = _maxq(max_qubits, len(bs))
        self._policy = _enum("policy", policy, _POLICY)
        self._workers = _abi.check_int("max_workers", len(bs) if max_workers is None else max_workers, 1, 1024)
        self._bound = self._bound_lanes(bs)
        held = []
        try:  # Trap #38: borrow every inner backend (validates each is usable); undo on any failure
            for b in bs:
                b._retain()
                held.append(b)
            super().__init__(self._execute, quote=self._quote_split, name="ParallelMultiQpuBackend")
        except BaseException:
            for b in held:
                b._release()
            raise
        self._deps = tuple(bs)  # Handle._check_usable / _destroy_now now cover the inner backends
    def _bound_lanes(self, bs) -> List[bool]:
        """Per backend: does its lane hold a thread-bound backend? Propagated over the whole lane (and over lane 0
        under serialize=True), so one lane never splits between the calling thread and a worker thread."""
        tied = {self.lanes[i] for i, b in enumerate(bs) if _thread_bound(b)}
        return [self.lanes[i] in tied for i in range(len(bs))]

    def _route(self, req: Request) -> List[int]:
        nb, route, rr, g0 = len(self.inner), [], 0, 0
        for i in range(req.nitems):
            it = req.item(i)
            if not it.circuit:
                raise HyqError(_abi.HYQ_E_ARG, "item %d has no circuit" % i)
            if i > 0 and _same_body(it, req.item(g0)):
                route.append(route[g0])
                continue
            g0 = i
            w = int(it.circuit.contents.nqubits)
            if it.tail and int(it.tail.contents.nqubits) > w:
                w = int(it.tail.contents.nqubits)
            pick = None
            if self._policy == HYQ_CUT_MUX_BODY_TIGHTEST_FIT and self._mq is not None:
                fits = [m for m in self._mq if m >= w]
                if fits:
                    best = min(fits)
                    pick = next(c for c in ((rr + k) % nb for k in range(nb)) if self._mq[c] == best)
            else:
                pick = next((c for c in ((rr + k) % nb for k in range(nb)) if self._mq is None or self._mq[c] >= w), None)
            if pick is None:
                raise HyqError(_abi.HYQ_E_UNSUPPORTED, "no inner backend is wide enough for a %d-qubit item" % w)
            rr = (pick + 1) % nb
            route.append(pick)
        return route

    @staticmethod
    def _subrequest(req: Request, idx: List[int]):
        items = (_abi.HyqItem * max(1, len(idx)))(*[req.item(i) for i in idx])
        sub = _abi.HyqRequest(id=req.id, nitems=len(idx), items=ctypes.cast(items, POINTER(_abi.HyqItem)))
        return items, sub

    def _split(self, req: Request):
        route = self._route(req)
        groups = {}
        for i, b in enumerate(route):
            groups.setdefault(b, []).append(i)
        return [(b, idx) + self._subrequest(req, idx) for b, idx in sorted(groups.items())]

    def _quote_split(self, req: Request) -> Cost:
        total = Cost()
        for b, idx, _items, sub in self._split(req):
            be = self.inner[b]
            vt = be.ptr.contents
            if vt.quote:
                c = _abi.HyqCost()
                rc = vt.quote(vt.self, ctypes.pointer(sub), byref(c))
                if rc < 0:
                    raise HyqError(rc, "inner backend %d quote failed: %s" % (b, be.error()))
                q = Cost.from_c(c)
                if not (math.isfinite(q.seconds) and q.seconds >= 0.0):
                    raise HyqError(_abi.HYQ_E_BACKEND, "inner backend %d quoted invalid seconds %r" % (b, q.seconds))
            else:
                q = Cost(len(idx), sum(int(req.item(i).shots) for i in idx), 0, 0.0)
            total = Cost(total.circuits + q.circuits, total.shots + q.shots, total.two_qubit_gates + q.two_qubit_gates,
                         total.seconds + q.seconds)
            if max(total.circuits, total.shots, total.two_qubit_gates) > U64 or not math.isfinite(total.seconds):
                raise HyqError(_abi.HYQ_E_ARG, "summed quote overflows uint64 (checked, never saturated: cut.h atomic budget)")
        return total

    def _execute(self, req: Request):
        parts = self._split(req)

        def one(part):
            b, idx, _items, sub = part
            be = self.inner[b]
            sp = ctypes.pointer(sub)
            rc, rep = be.run_raw(sp)
            if rc < 0:
                raise HyqError(rc, "inner backend %d failed (%d): %s" % (b, rc, be.error()))
            return b, idx, copy_reply(Request(sp), rep)

        def lane(group):  # one lane: its sub-requests in backend order, each reply deep-copied before the next run
            out = []
            for part in group:
                try:
                    out.append((None, one(part)))
                except Exception as e:  # collect every failure; completed sub-requests still count as spent
                    out.append((e, None))
            return out

        for b in self.inner:  # a closed inner backend fails the whole request before anything runs
            b._check_usable()
        bound = self._bound_lanes(self.inner)  # re-derived per request; a lane is thread-bound as a whole
        groups = {}
        for part in parts:  # every thread-bound lane joins one group that runs on this (the calling) thread
            key = ("caller",) if bound[part[0]] else ("lane", self.lanes[part[0]])
            groups.setdefault(key, []).append(part)
        results: List[Optional[ItemResult]] = [None] * req.nitems
        spent, failures = Cost(), []
        here = groups.pop(("caller",), None)
        work = [g for _, g in sorted(groups.items())]
        slots = self._workers - (1 if here else 0)  # the calling thread counts against max_workers
        if not work or slots <= 0:  # no pool: every lane in order on the calling thread
            outs = ([lane(here)] if here else []) + [lane(g) for g in work]
        else:
            with concurrent.futures.ThreadPoolExecutor(max_workers=min(slots, len(work))) as ex:
                futs = [ex.submit(lane, g) for g in work]
                outs = [lane(here)] if here else []
                outs += [f.result() for f in futs]
        for out in outs:
            for err, got in out:
                if err is not None:
                    failures.append(err)
                    continue
                b, idx, (res, cost) = got
                spent = Cost(spent.circuits + cost.circuits, spent.shots + cost.shots,
                             spent.two_qubit_gates + cost.two_qubit_gates, spent.seconds + cost.seconds)
                for i, r in zip(idx, res):
                    results[i] = r
        if failures:
            e0 = failures[0]
            rc = e0.rc if isinstance(e0, HyqError) else _abi.HYQ_E_BACKEND
            done = len(parts) - len(failures)
            msg = str(e0) if done == 0 else (  # spend first (C mux_run order), so a long inner error cannot truncate it
                "%d inner backend(s) completed; partial spend circuits=%d shots=%d two_qubit_gates=%d seconds=%.9g; "
                "inner error: %s" % (done, spent.circuits, spent.shots, spent.two_qubit_gates, spent.seconds, e0))
            raise HyqError(rc, msg, spent)
        return results, spent


__all__ = ["HAVE_CUT_SYMBOLS", "STRUCT_SIZES", "CutBlockVQE", "CutEvalResult", "CutPlan", "CutVQE", "ForgeEvalResult",
           "ForgedVQE", "HyqCutBlockOptOptions", "HyqCutEvalResult", "HyqCutOptions", "HyqCutPlanInfo", "HyqCutPsdReport",
           "HyqForgeEvalResult", "HyqForgeOptions", "MuxBackend", "ParallelMultiQpuBackend", "PlanInfo", "PsdReport",
           "cut_auto_partition", "cut_check_trace_psd", "cut_eval_matrix_element", "cut_eval_observable",
           "forge_eval_energy", "forge_hop_ansatz", "forge_hop_ansatz_nparams", "forge_prep_phi_circuit",
           "forge_solve_lambdas",
           "HYQ_CUT_DEFAULT_MAX_TERMS", "HYQ_CUT_INNER_OPT_COBYLA", "HYQ_CUT_INNER_OPT_PSR_GD",
           "HYQ_CUT_INNER_OPT_ROTOSOLVE", "HYQ_CUT_MAX_BLOCKS", "HYQ_CUT_MAX_QUBITS", "HYQ_CUT_MAX_SCHMIDT_K",
           "HYQ_CUT_MODEL_CPM", "HYQ_CUT_MODEL_SPM_CROSS", "HYQ_CUT_MODEL_SPM_CUSTOM", "HYQ_CUT_MODEL_SPM_DIAG",
           "HYQ_CUT_MUX_BODY_ROUND_ROBIN", "HYQ_CUT_MUX_BODY_TIGHTEST_FIT", "HYQ_CUT_NORM_NONE", "HYQ_CUT_NORM_TRACE",
           "HYQ_CUT_SURROGATE_HOMOTOPY", "HYQ_CUT_SURROGATE_SIGN", "HYQ_CUT_SURROGATE_SUB", "HYQ_FORGE_FLAG_NOISY_JACOBI_BIAS",
           "HYQ_FORGE_HOP_EDDINS_CZ", "HYQ_FORGE_HOP_GIVENS", "HYQ_FORGE_LAMBDA_FIXED", "HYQ_FORGE_LAMBDA_JACOBI",
           "HYQ_FORGE_PICTURE_HEISENBERG", "HYQ_FORGE_PICTURE_SCHRODINGER", "HYQ_FORGE_PREP_ENTANGLING",
           "HYQ_FORGE_PREP_PRODUCT"]
