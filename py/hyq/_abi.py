"""ctypes mirror of the frozen hyq C99 ABI (HYQ_ABI = 3): loader, 30 LP64 structs, callback types, prototypes.

Every struct size is asserted at import time; a mismatch raises ImportError instead of corrupting memory later.
"""
from __future__ import annotations

import ctypes
import os
import sys
from ctypes import (CFUNCTYPE, POINTER, Structure, c_char, c_char_p, c_double, c_int, c_int32, c_size_t, c_uint32,
                    c_uint64, c_void_p)
from pathlib import Path

HYQ_ABI = 3

# ---- status codes (core.h) ----
HYQ_OK = HYQ_DONE = 0
HYQ_NEED_DATA = 1
HYQ_E_ARG, HYQ_E_UNSUPPORTED, HYQ_E_NUMERIC, HYQ_E_BACKEND = -1, -2, -3, -4
HYQ_E_BUDGET, HYQ_E_MEMORY, HYQ_E_CALIBRATION = -5, -6, -7
STATUS_NAMES = {0: "HYQ_OK", 1: "HYQ_NEED_DATA", -1: "HYQ_E_ARG", -2: "HYQ_E_UNSUPPORTED", -3: "HYQ_E_NUMERIC",
                -4: "HYQ_E_BACKEND", -5: "HYQ_E_BUDGET", -6: "HYQ_E_MEMORY", -7: "HYQ_E_CALIBRATION"}

# ---- gates (core.h) ----
GATES = ("H", "X", "Y", "Z", "S", "SDG", "SX", "RX", "RY", "RZ", "PRX", "U3", "CX", "CZ", "ECR", "SWAP", "RZZ",
         "PAULI_ROT")
(HYQ_H, HYQ_X, HYQ_Y, HYQ_Z, HYQ_S, HYQ_SDG, HYQ_SX, HYQ_RX, HYQ_RY, HYQ_RZ, HYQ_PRX, HYQ_U3, HYQ_CX, HYQ_CZ, HYQ_ECR,
 HYQ_SWAP, HYQ_RZZ, HYQ_PAULI_ROT) = range(18)

HYQ_AVERAGES, HYQ_COUNTS, HYQ_EXACT_STATE, HYQ_QUBO, HYQ_ANALOG = 1, 2, 3, 4, 5
HYQ_FLAG_EXACT, HYQ_FLAG_NOISELESS, HYQ_FLAG_MITIGATED, HYQ_FLAG_SYNTHETIC_SHOTS, HYQ_FLAG_ZNE_FALLBACK = 1, 2, 4, 8, 16
HYQ_ZNE_LINEAR, HYQ_ZNE_RICHARDSON, HYQ_ZNE_EXPONENTIAL, HYQ_ZNE_EXP_ASYMPTOTIC = 1, 2, 3, 4
# compile.h / sim.h
HYQ_COMPILER_QISKIT_C, HYQ_COMPILER_TKET_CPP = 1, 2
HYQ_DD_NONE, HYQ_DD_CPMG, HYQ_DD_XY4 = 0, 1, 2
(HYQ_SIM_NATIVE_SV, HYQ_SIM_SCALUQ_SV, HYQ_SIM_QULACS_SV, HYQ_SIM_PTM_PAULI, HYQ_SIM_SUPEROP_2N, HYQ_SIM_DENSITY_MAT,
 HYQ_SIM_TRAJECTORIES) = range(1, 8)
HYQ_NOISE_DEPOL_FIRST, HYQ_NOISE_THERMAL_FIRST, HYQ_NOISE_DIRECT_PTM = 1, 2, 3
HYQ_2Q_CORRELATED_DEPOL, HYQ_2Q_LOCAL_DEPOL = 1, 2
HYQ_CP_STRICT, HYQ_CP_CLIP_AER, HYQ_CP_RESCALE_TIME = 0, 1, 2
HYQ_OVERROT_NONE, HYQ_OVERROT_XY, HYQ_OVERROT_Z = 0, 1, 2
# alg.h
HYQ_KERNEL_FIDELITY, HYQ_KERNEL_PROJECTED, HYQ_KERNEL_SWAP_CLASSIFIER = 1, 2, 3
HYQ_KERNEL_TASK_GRAM_ONLY, HYQ_KERNEL_TASK_KRR, HYQ_KERNEL_TASK_SVM, HYQ_KERNEL_TASK_HELSTROM = 0, 1, 2, 3


# ================================================================== core.h
class HyqAngle(Structure):
    _fields_ = [("param", c_int32), ("reserved", c_int32), ("scale", c_double), ("shift", c_double)]


class HyqOp(Structure):
    _fields_ = [("gate", c_int32), ("q", c_int32 * 2), ("reserved", c_int32), ("a", HyqAngle * 3),
                ("x", c_uint64), ("z", c_uint64)]


class HyqCircuit(Structure):
    _fields_ = [("id", c_uint64), ("nqubits", c_int32), ("nparams", c_int32), ("nops", c_size_t),
                ("ops", POINTER(HyqOp))]


class HyqPauli(Structure):
    _fields_ = [("x", c_uint64), ("z", c_uint64), ("coeff", c_double)]


class HyqObservable(Structure):
    _fields_ = [("nterms", c_size_t), ("terms", POINTER(HyqPauli))]


class HyqItem(Structure):
    _fields_ = [("circuit", POINTER(HyqCircuit)), ("theta", POINTER(c_double)), ("tail", POINTER(HyqCircuit)),
                ("kind", c_int32), ("fold", c_int32), ("shots", c_uint64), ("nobs", c_size_t),
                ("obs", POINTER(HyqObservable))]


class HyqRequest(Structure):
    _fields_ = [("id", c_uint64), ("nitems", c_size_t), ("items", POINTER(HyqItem))]


class HyqCost(Structure):
    _fields_ = [("circuits", c_uint64), ("shots", c_uint64), ("two_qubit_gates", c_uint64), ("seconds", c_double)]


class HyqResult(Structure):
    _fields_ = [("status", c_int32), ("flags", c_uint32), ("mean", POINTER(c_double)), ("var", POINTER(c_double)),
                ("nkeys", c_size_t), ("keys", POINTER(c_uint64)), ("counts", POINTER(c_uint64)),
                ("state", POINTER(c_double))]


class HyqReply(Structure):
    _fields_ = [("request_id", c_uint64), ("nitems", c_size_t), ("results", POINTER(HyqResult)), ("cost", HyqCost)]


RUN_FN = CFUNCTYPE(c_int, c_void_p, POINTER(HyqRequest), POINTER(POINTER(HyqReply)))
ERR_FN = CFUNCTYPE(c_void_p, c_void_p)  # const char * returned as an address: never a temporary Python bytes object
DESTROY_FN = CFUNCTYPE(None, c_void_p)
QUOTE_FN = CFUNCTYPE(c_int, c_void_p, POINTER(HyqRequest), POINTER(HyqCost))


class HyqBackend(Structure):
    _fields_ = [("abi", c_uint32), ("self", c_void_p), ("run", RUN_FN), ("error", ERR_FN), ("destroy", DESTROY_FN),
                ("quote", QUOTE_FN)]


class HyqReport(Structure):
    _fields_ = [("converged", c_int32), ("flags", c_uint32), ("nvalues", c_size_t), ("values", POINTER(c_double)),
                ("error", c_double), ("problem_size", c_uint64), ("quantum_size", c_uint64)]


NEXT_FN = CFUNCTYPE(c_int, c_void_p, POINTER(POINTER(HyqRequest)))
FEED_FN = CFUNCTYPE(c_int, c_void_p, POINTER(HyqReply))
REPORT_FN = CFUNCTYPE(c_int, c_void_p, POINTER(HyqReport))


class HyqAlg(Structure):
    _fields_ = [("abi", c_uint32), ("self", c_void_p), ("next", NEXT_FN), ("feed", FEED_FN), ("report", REPORT_FN),
                ("error", ERR_FN), ("destroy", DESTROY_FN)]


class HyqBudget(Structure):
    _fields_ = [("max_circuits", c_uint64), ("max_shots", c_uint64), ("max_seconds", c_double)]


# ================================================================== device.h
class HyqHardware(Structure):
    _fields_ = [("device_name", c_char * 64), ("calibration_timestamp", c_char * 32), ("nqubits", c_int32),
                ("npairs", c_int32), ("native_mask", c_uint32), ("virtual_rz", c_int32), ("temperature_k", c_double),
                ("freq_ghz", POINTER(c_double)), ("T1", POINTER(c_double)), ("T2", POINTER(c_double)),
                ("T2star", POINTER(c_double)), ("eps1", POINTER(c_double)), ("t1", POINTER(c_double)),
                ("ro_u", POINTER(c_double)), ("ro_d", POINTER(c_double)), ("pairs", POINTER(c_int32)),
                ("eps2", POINTER(c_double)), ("t2", POINTER(c_double)), ("gst_ptm1", POINTER(c_double)),
                ("gst_ptm2", POINTER(c_double))]


class HyqNative(Structure):
    _fields_ = [("nphysical", c_int32), ("nlogical", c_int32), ("nparams", c_int32), ("nangles", c_int32),
                ("nops", c_size_t), ("gate", POINTER(c_int32)), ("q0", POINTER(c_int32)), ("q1", POINTER(c_int32)),
                ("ang_base", POINTER(c_int32)), ("op_flags", POINTER(c_uint32)), ("idle_before", POINTER(c_double)),
                ("ptr", POINTER(c_int32)), ("idx", POINTER(c_int32)), ("coef", POINTER(c_double)),
                ("off", POINTER(c_double)), ("layout", POINTER(c_int32))]


# ================================================================== opt.h
ASK_FN = CFUNCTYPE(c_int, c_void_p, POINTER(c_size_t), POINTER(POINTER(c_double)))
TELL_FN = CFUNCTYPE(c_int, c_void_p, POINTER(c_double), POINTER(c_double))
BEST_FN = CFUNCTYPE(c_int, c_void_p, POINTER(c_double), POINTER(c_double))


class HyqOpt(Structure):
    _fields_ = [("abi", c_uint32), ("self", c_void_p), ("ask", ASK_FN), ("tell", TELL_FN), ("best", BEST_FN),
                ("error", ERR_FN), ("destroy", DESTROY_FN)]


class HyqSpsaOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("max_evals", c_size_t), ("a", c_double), ("c", c_double),
                ("alpha", c_double), ("gamma", c_double), ("A", c_double), ("seed", c_uint64)]


class HyqCmaesOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("max_evals", c_size_t), ("pop_size", c_size_t), ("sigma0", c_double),
                ("tol", c_double), ("seed", c_uint64)]


class HyqCobylaOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("max_evals", c_size_t), ("rhobeg", c_double), ("rhoend", c_double)]


# ================================================================== compile.h / sim.h
class HyqCompileOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("backend_kind", c_int32), ("opt_level", c_int32),
                ("noise_aware", c_int32), ("fold_one_qubit", c_int32), ("pauli_twirl_2q", c_int32),
                ("dd_kind", c_int32), ("dd_min_idle_us", c_double), ("seed", c_uint64)]


class HyqSimOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("method", c_int32), ("noise_order", c_int32),
                ("two_q_noise_model", c_int32), ("cp_policy", c_int32), ("fuse_superops", c_int32),
                ("cache_block_qubits", c_int32), ("twirl_samples", c_int32), ("analytic_shots", c_int32),
                ("overrot_axis", c_int32), ("overrot_angle_rad", c_double), ("nthreads", c_int32)]


# ================================================================== alg.h
class HyqCsr(Structure):
    _fields_ = [("nrows", c_size_t), ("ncols", c_size_t), ("row_ptr", POINTER(c_size_t)),
                ("col_ind", POINTER(c_int32)), ("values", POINTER(c_double))]


class HyqVqeOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("shots_per_group", c_uint64), ("group_commuting", c_int32),
                ("seed", c_uint64)]


class HyqVqlsOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("shots_per_setting", c_uint64), ("ansatz_bonds", c_int32),
                ("max_iters", c_int32), ("refine_passes", c_int32), ("purify_state", c_int32),
                ("gn_damping", c_double), ("tol", c_double), ("seed", c_uint64)]


class HyqSymmetryRule(Structure):
    _fields_ = [("mask", c_uint64), ("popcount", c_int32), ("reserved", c_int32)]


class HyqSkqdOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("krylov_dim", c_int32), ("trotter_steps", c_int32), ("dt", c_double),
                ("shots_per_step", c_uint64), ("nsymmetries", c_size_t), ("symmetries", POINTER(HyqSymmetryRule)),
                ("seed", c_uint64)]


class HyqRtqklsOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("krylov_dim", c_int32), ("trotter_steps", c_int32), ("dt", c_double),
                ("svd_reg_cutoff", c_double), ("assume_toeplitz", c_int32), ("shots_per_circuit", c_uint64),
                ("seed", c_uint64)]


class HyqHhlOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("clock_qubits", c_int32), ("trotter_steps", c_int32),
                ("evolution_time", c_double), ("inv_scale_c", c_double), ("shots", c_uint64), ("seed", c_uint64)]


class HyqQkernelOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("kernel_kind", c_int32), ("task_kind", c_int32),
                ("fidelity_copies", c_int32), ("clip_psd", c_int32), ("rbf_gamma", c_double),
                ("reg_lambda", c_double), ("sample_weights", POINTER(c_double)), ("shots_per_entry", c_uint64),
                ("n_train", c_size_t), ("seed", c_uint64)]


# ---- the 30 LP64 sizes from the brief: asserted at import ----
SIZEOF = {
    HyqAngle: 24, HyqOp: 104, HyqCircuit: 32, HyqPauli: 24, HyqObservable: 16, HyqItem: 56, HyqRequest: 24,
    HyqCost: 32, HyqResult: 56, HyqReply: 56, HyqBackend: 48, HyqReport: 48, HyqAlg: 56, HyqBudget: 24,
    HyqHardware: 224, HyqNative: 112,
    HyqOpt: 56, HyqSpsaOptions: 64, HyqCmaesOptions: 48, HyqCobylaOptions: 32,
    HyqCompileOptions: 48, HyqSimOptions: 64,
    HyqCsr: 40, HyqVqeOptions: 32, HyqVqlsOptions: 56, HyqSymmetryRule: 16, HyqSkqdOptions: 56,
    HyqRtqklsOptions: 56, HyqHhlOptions: 48, HyqQkernelOptions: 72,
}
C_NAMES = {
    HyqAngle: "hyq_angle", HyqOp: "hyq_op", HyqCircuit: "hyq_circuit", HyqPauli: "hyq_pauli",
    HyqObservable: "hyq_observable", HyqItem: "hyq_item", HyqRequest: "hyq_request", HyqCost: "hyq_cost",
    HyqResult: "hyq_result", HyqReply: "hyq_reply", HyqBackend: "hyq_backend", HyqReport: "hyq_report",
    HyqAlg: "hyq_alg", HyqBudget: "hyq_budget", HyqHardware: "hyq_hardware", HyqNative: "hyq_native",
    HyqOpt: "hyq_opt", HyqSpsaOptions: "hyq_spsa_options", HyqCmaesOptions: "hyq_cmaes_options",
    HyqCobylaOptions: "hyq_cobyla_options", HyqCompileOptions: "hyq_compile_options",
    HyqSimOptions: "hyq_sim_options", HyqCsr: "hyq_csr", HyqVqeOptions: "hyq_vqe_options",
    HyqVqlsOptions: "hyq_vqls_options", HyqSymmetryRule: "hyq_symmetry_rule", HyqSkqdOptions: "hyq_skqd_options",
    HyqRtqklsOptions: "hyq_rtqkls_options", HyqHhlOptions: "hyq_hhl_options",
    HyqQkernelOptions: "hyq_qkernel_options",
}
if len(SIZEOF) != 30:
    raise ImportError("hyq: internal error, expected 30 ABI structs")
if ctypes.sizeof(c_void_p) != 8 or ctypes.sizeof(c_size_t) != 8:
    raise ImportError("hyq: an LP64 platform is required (8-byte pointers and size_t)")
_bad = ["%s: ctypes %d != %d" % (C_NAMES[t], ctypes.sizeof(t), n) for t, n in SIZEOF.items() if ctypes.sizeof(t) != n]
if _bad:
    raise ImportError("hyq: ABI struct size mismatch: " + "; ".join(_bad))


# ================================================================== library loader
def _candidates() -> list:
    env = os.environ.get("HYQ_LIB")
    if env:
        return [Path(env)]
    root = Path(__file__).resolve().parents[2]
    names = ["libhyq.dylib", "libhyq.so"] if sys.platform == "darwin" else ["libhyq.so", "libhyq.dylib"]
    out = [root / "build" / n for n in names]
    for sub in sorted((root / "build").glob("*/")) if (root / "build").is_dir() else []:
        out += [sub / n for n in names]
    return out


def _load() -> ctypes.CDLL:
    tried = []
    for p in _candidates():
        tried.append(str(p))
        if p.is_file():
            return ctypes.CDLL(str(p))
    raise RuntimeError("hyq: shared library libhyq not found (set HYQ_LIB or run `make all`); tried: "
                       + ", ".join(tried))


lib = _load()


def _proto(name: str, restype, argtypes) -> None:
    f = getattr(lib, name)
    f.restype = restype
    f.argtypes = argtypes


_PB, _PA, _PO = POINTER(HyqBackend), POINTER(HyqAlg), POINTER(HyqOpt)
_PC, _PObs, _PD = POINTER(HyqCircuit), POINTER(HyqObservable), POINTER(c_double)
_proto("hyq_run", c_int, [_PA, _PB, POINTER(HyqBudget), POINTER(HyqCost)])
_proto("hyq_record_new", _PB, [_PB, c_char_p])
_proto("hyq_replay_new", _PB, [c_char_p, _PB])
_proto("hyq_zne_new", _PB, [_PB, POINTER(c_int32), c_size_t, c_int32])
_proto("hyq_readout_fix_new", _PB, [_PB, _PD, _PD, c_int32])
_proto("hyq_ref_statevector_new", _PB, [c_uint64])
for _k, _T in (("spsa", HyqSpsaOptions), ("cmaes", HyqCmaesOptions), ("cobyla", HyqCobylaOptions)):
    _proto("hyq_%s_options_init" % _k, None, [POINTER(_T)])
    _proto("hyq_%s_new" % _k, _PO, [c_size_t, _PD, POINTER(_T)])
_proto("hyq_gauss_newton_step", c_int, [c_size_t, c_size_t, _PD, _PD, c_double, _PD])
_proto("hyq_compile_options_init", None, [POINTER(HyqCompileOptions)])
_proto("hyq_compiler_new", c_void_p, [POINTER(HyqHardware), POINTER(HyqCompileOptions)])
_proto("hyq_compiler_run", c_int, [c_void_p, _PC, _PC, c_int32, c_uint64, POINTER(POINTER(HyqNative))])
_proto("hyq_compiler_export_qasm3", c_int, [c_void_p, POINTER(HyqNative), _PD, ctypes.c_char_p, c_size_t,
                                             POINTER(c_size_t)])
_proto("hyq_compiler_error", c_void_p, [c_void_p])
_proto("hyq_compiler_destroy", None, [c_void_p])
_proto("hyq_sim_options_init", None, [POINTER(HyqSimOptions)])
_proto("hyq_sim_noiseless_new", _PB, [c_int32, c_int32, c_uint64])
# compile_cb is typed c_void_p: the C symbol hyq_compiler_run is passed directly, never a Python trampoline
_proto("hyq_sim_noisy_new", _PB, [POINTER(HyqHardware), POINTER(HyqSimOptions), c_void_p, c_void_p, c_uint64])
for _k, _T in (("vqe", HyqVqeOptions), ("vqls", HyqVqlsOptions), ("skqd", HyqSkqdOptions),
               ("rtqkls", HyqRtqklsOptions), ("hhl", HyqHhlOptions), ("qkernel", HyqQkernelOptions)):
    _proto("hyq_%s_options_init" % _k, None, [POINTER(_T)])
_proto("hyq_vqe_new", _PA, [_PC, _PObs, _PO, POINTER(HyqVqeOptions)])
_proto("hyq_vqls_new", _PA, [POINTER(HyqCsr), _PD, POINTER(HyqVqlsOptions)])
_proto("hyq_skqd_new", _PA, [_PObs, _PC, POINTER(HyqSkqdOptions)])
_proto("hyq_rtqkls_new", _PA, [_PObs, _PC, POINTER(HyqRtqklsOptions)])
_proto("hyq_hhl_new", _PA, [_PObs, _PC, POINTER(HyqHhlOptions)])
_proto("hyq_qkernel_new", _PA, [_PC, _PD, c_size_t, c_size_t, _PD, POINTER(HyqQkernelOptions)])

# ---- runtime ABI check: libhyq exports no version symbol, so read the abi field of a live C vtable ----
_probe = lib.hyq_ref_statevector_new(1)
if not _probe:
    raise ImportError("hyq: hyq_ref_statevector_new failed during the ABI check")
LIB_ABI = int(_probe.contents.abi)
if LIB_ABI != HYQ_ABI:  # never call through a vtable of unknown layout (Trap #22): leak the probe and stop
    raise ImportError("hyq: libhyq reports abi %d, these bindings require HYQ_ABI == %d" % (LIB_ABI, HYQ_ABI))
_probe.contents.destroy(_probe.contents.self)
del _probe

#: address of the C compile callback, for hyq_sim_noisy_new
COMPILER_RUN_ADDR = ctypes.cast(lib.hyq_compiler_run, c_void_p)


def c_string(addr) -> str:
    """Decode a `const char *` returned as an address (None / 0 => empty string)."""
    if not addr:
        return ""
    return ctypes.string_at(addr).decode("utf-8", "replace")


def doubles(values) -> ctypes.Array:
    vals = [float(v) for v in values]
    return (c_double * max(1, len(vals)))(*vals)


_UNSIGNED = {c_size_t: (1 << 64) - 1, c_uint64: (1 << 64) - 1, c_uint32: (1 << 32) - 1}


def check_int(name: str, v, lo: int, hi: int) -> int:
    if isinstance(v, bool) or not isinstance(v, int):
        raise ValueError("%s must be an integer (bool rejected), got %r" % (name, type(v).__name__))
    if not lo <= v <= hi:
        raise ValueError("%s = %d outside [%d, %d]" % (name, v, lo, hi))
    return v


def check_float(name: str, v) -> float:
    if isinstance(v, bool) or not isinstance(v, (int, float)):
        raise ValueError("%s must be a number (bool rejected), got %r" % (name, type(v).__name__))
    return float(v)


def fill_options(struct, init_fn, kwargs: dict, what: str):
    """init_fn(&struct) defaults, then validated overrides: unsigned fields reject negatives (no modulo-2^64 wrap),
    int32 fields are range-checked, pointer fields cannot be set this way, and unknown names raise TypeError."""
    init_fn(ctypes.byref(struct))
    types = {f[0]: f[1] for f in struct._fields_ if f[0] != "struct_size"}
    for k, v in kwargs.items():
        if k not in types:
            raise TypeError("%s: unknown option %r (valid: %s)" % (what, k, ", ".join(sorted(types))))
        t = types[k]
        if t in _UNSIGNED:
            v = check_int("%s.%s" % (what, k), v, 0, _UNSIGNED[t])
        elif t is c_int32:
            v = check_int("%s.%s" % (what, k), v, -2 ** 31, 2 ** 31 - 1)
        elif t is c_double:
            v = check_float("%s.%s" % (what, k), v)
        else:
            raise TypeError("%s: option %r is set through a dedicated argument" % (what, k))
        setattr(struct, k, v)
    return struct
