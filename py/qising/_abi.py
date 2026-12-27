"""ctypes mirror of include/qising/core.h and include/qising/solvers.h (QISING_ABI = 1).

Standard library only. The shared library is located through QISING_LIB, else build/libqising.{dylib,so}
under the repository root. Every struct size is checked against the struct_size written by the library's own
*_init function (and the sample set against its LP64 static_assert) at import time.

ctypes.CDLL releases the GIL for the duration of every foreign call, so long C solves never block other
Python threads. Callbacks re-acquire it for their Python body only.
"""

import ctypes
import numbers
import os
import sys
from ctypes import (CFUNCTYPE, POINTER, Structure, c_char, c_char_p, c_double, c_int8, c_int32, c_int64,
                    c_size_t, c_uint8, c_uint32, c_uint64, c_void_p)
from pathlib import Path

QISING_ABI = 1

OK, E_ARG, E_UNSUPPORTED, E_NUMERIC, E_BACKEND, E_BUDGET, E_MEMORY, E_EMBED = 0, -1, -2, -3, -4, -5, -6, -7
STATUS_NAMES = {OK: "OK", E_ARG: "E_ARG", E_UNSUPPORTED: "E_UNSUPPORTED", E_NUMERIC: "E_NUMERIC",
                E_BACKEND: "E_BACKEND", E_BUDGET: "E_BUDGET", E_MEMORY: "E_MEMORY", E_EMBED: "E_EMBED"}

FLAG_PRESOLVED, FLAG_QUADRATIZED, FLAG_EMBEDDED, FLAG_AUTOSCALED = 1 << 0, 1 << 1, 1 << 2, 1 << 3
FLAG_FP32_DYNAMICS, FLAG_IC0_SHIFTED, FLAG_EXACT_REF, FLAG_LINE_SEARCH = 1 << 4, 1 << 5, 1 << 6, 1 << 7
FLAG_NAMES = {FLAG_PRESOLVED: "PRESOLVED", FLAG_QUADRATIZED: "QUADRATIZED", FLAG_EMBEDDED: "EMBEDDED",
              FLAG_AUTOSCALED: "AUTOSCALED", FLAG_FP32_DYNAMICS: "FP32_DYNAMICS", FLAG_IC0_SHIFTED: "IC0_SHIFTED",
              FLAG_EXACT_REF: "EXACT_REF", FLAG_LINE_SEARCH: "LINE_SEARCH"}

BACKENDS = {"cpu_sa": 0, "cpu_tabu": 1, "cpu_sqa_pimc": 2, "cuda_bsb": 3, "cuda_dsb": 4, "cuda_pt": 5,
            "ext_physical_qpu": 6, "ref_krylov_fp64": 7}
MODES = {"optimize": 0, "sample_dist": 1}
VARTYPES = {"spin": 0, "binary": 1}
MATRIX_TYPES = {"general": 0, "spd": 1}
PRECONDS = {"none": 0, "jacobi": 1, "ic0": 2}
ENCODINGS = {"balanced_binary": 0, "equal_weight": 1}
TOPOLOGY_FAMILIES = {"generic": 0, "chimera": 1, "pegasus": 2, "zephyr": 3}


class SampleOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("backend", c_int32), ("mode", c_int32), ("num_reads", c_int32),
                ("num_sweeps", c_int32), ("seed", c_uint64), ("beta_min", c_double), ("beta_max", c_double),
                ("beta", c_double), ("gamma", c_double), ("gamma_start", c_double), ("gamma_end", c_double),
                ("penalty_safety", c_double), ("chain_kappa", c_double), ("trotter_slices", c_int32),
                ("use_presolve", c_int32), ("greedy_polish", c_int32), ("tabu_tenure", c_int32),
                ("tabu_restarts", c_int32), ("num_threads", c_int32), ("burn_in_sweeps", c_int32),
                ("thin_sweeps", c_int32), ("num_chains", c_int32), ("auto_scale", c_int32),
                ("pt_num_replicas", c_int32), ("reserved", c_int32), ("cuda_stream", c_void_p)]


class HwSchedule(Structure):
    _fields_ = [("struct_size", c_size_t), ("num_points", c_int32), ("reserved", c_int32),
                ("time_us", POINTER(c_double)), ("s_frac", POINTER(c_double)), ("annealing_time_us", c_double),
                ("programming_thermalization_us", c_double), ("readout_thermalization_us", c_double)]


class HardwareGraph(Structure):
    _fields_ = [("struct_size", c_size_t), ("num_qubits", c_int32), ("num_edges", c_int32),
                ("edges", POINTER(c_int32)), ("qubit_active", POINTER(c_uint8)), ("h_range", c_double * 2),
                ("j_range", c_double * 2), ("hardware_id_hash", c_uint64), ("topology_family", c_int32),
                ("reserved", c_int32)]


class GpuInfo(Structure):
    _fields_ = [("struct_size", c_size_t), ("available", c_int32), ("device_count", c_int32),
                ("device_id", c_int32), ("cc_major", c_int32), ("cc_minor", c_int32), ("reserved", c_int32),
                ("total_vram_bytes", c_uint64), ("free_vram_bytes", c_uint64), ("name", c_char * 256)]


class SampleSet(Structure):
    _fields_ = [("num_reads", c_int32), ("num_vars", c_int32), ("vartype", c_int32), ("backend", c_int32),
                ("mode", c_int32), ("vars_fixed_presolve", c_int32), ("flags", c_uint32), ("reserved", c_int32),
                ("samples", POINTER(c_int8)), ("energies", POINTER(c_double)), ("min_energy", c_double),
                ("chain_break_fraction", c_double), ("mean_accept_rate", c_double), ("wall_time_sec", c_double)]


class LinsolveOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("inner_sample_opts", SampleOptions), ("matrix_type", c_int32),
                ("precond", c_int32), ("encoding", c_int32), ("bits_per_var", c_int32),
                ("max_outer_iters", c_int32), ("use_line_search", c_int32), ("factored_cuda_sb", c_int32),
                ("reserved", c_int32), ("rel_tol", c_double), ("atol", c_double)]


class LinsolveStats(Structure):
    _fields_ = [("struct_size", c_size_t), ("status", c_int32), ("outer_iters", c_int32), ("flags", c_uint32),
                ("num_logical_spins", c_int32), ("num_couplers", c_int64), ("rel_residual", c_double),
                ("final_box_delta", c_double), ("min_ising_energy", c_double), ("mean_accept_rate", c_double),
                ("wall_time_sec", c_double)]


# int32_t (*)(void *user, int32_t n_phys, const double *h, int32_t n_couplers, const int32_t *uv,
#             const double *j, const qising_hw_schedule_t *sched, int32_t reads, uint64_t seed, int8_t *out)
PHYSICAL_QPU_FN = CFUNCTYPE(c_int32, c_void_p, c_int32, POINTER(c_double), c_int32, POINTER(c_int32),
                            POINTER(c_double), POINTER(HwSchedule), c_int32, c_uint64, POINTER(c_int8))


# ================================================================== library loader
def _candidates():
    env = os.environ.get("QISING_LIB")
    if env:
        return [Path(env)]
    root = Path(__file__).resolve().parents[2]
    names = ["libqising.dylib", "libqising.so"] if sys.platform == "darwin" else ["libqising.so", "libqising.dylib"]
    return [root / "build" / n for n in names]


def _load():
    tried = []
    for p in _candidates():
        tried.append(str(p))
        if p.is_file():
            return ctypes.CDLL(str(p))
    raise ImportError("qising: shared library libqising not found (set QISING_LIB or run `make qising`); tried: "
                      + ", ".join(tried))


lib = _load()


def _proto(name, restype, argtypes):
    f = getattr(lib, name)
    f.restype = restype
    f.argtypes = argtypes


_P = c_void_p  # opaque handles
_I32, _I64, _D, _U64 = POINTER(c_int32), POINTER(c_int64), POINTER(c_double), POINTER(c_uint64)
_PROTOS = [
    ("qising_abi_version", c_int32, []),
    ("qising_sample_options_init", None, [POINTER(SampleOptions)]),
    ("qising_hw_schedule_init", None, [POINTER(HwSchedule)]),
    ("qising_hardware_graph_init", None, [POINTER(HardwareGraph)]),
    ("qising_gpu_info_init", None, [POINTER(GpuInfo)]),
    ("qising_gpu_probe", c_int32, [POINTER(GpuInfo)]),
    ("qising_sampleset_free", None, [POINTER(SampleSet)]),
    ("qising_context_create", c_int32, [POINTER(c_void_p)]),
    ("qising_context_destroy", None, [_P]),
    ("qising_context_last_error", c_char_p, [_P]),
    ("qising_context_set_vram_limit", c_int32, [_P, c_uint64]),
    ("qising_context_set_physical_qpu_callback", c_int32,
     [_P, PHYSICAL_QPU_FN, c_void_p, POINTER(HardwareGraph), POINTER(HwSchedule)]),
    ("qising_bqm_create_ising_coo", c_int32, [_P, c_int32, _D, c_int64, _I32, _I32, _D, c_double, POINTER(c_void_p)]),
    ("qising_bqm_create_qubo_coo", c_int32, [_P, c_int32, _D, c_int64, _I32, _I32, _D, c_double, POINTER(c_void_p)]),
    ("qising_bqm_update_linear_and_offset", c_int32, [_P, _D, c_double]),
    ("qising_bqm_eval_energy", c_int32, [_P, c_int32, POINTER(c_int8), _D]),
    ("qising_bqm_get_info", c_int32, [_P, _I32, _I64, _D, _U64, _I32]),
    ("qising_bqm_export_ising", c_int32, [_P, _D, _I32, _I32, _D, _D]),
    ("qising_bqm_export_qubo", c_int32, [_P, _D, _I32, _I32, _D, _D]),
    ("qising_bqm_destroy", None, [_P]),
    ("qising_hubo_create", c_int32, [_P, c_int32, c_int32, c_int64, _I64, _I32, _D, c_double, POINTER(c_void_p)]),
    ("qising_hubo_eval_energy", c_int32, [_P, c_int32, POINTER(c_int8), _D]),
    ("qising_hubo_destroy", None, [_P]),
    ("qising_embedding_find_or_cache", c_int32, [_P, _P, POINTER(HardwareGraph), POINTER(c_void_p)]),
    ("qising_embedding_stats", c_int32, [_P, _U64, _U64]),
    ("qising_embedding_get_info", c_int32, [_P, _I32, _I32, _I32]),
    ("qising_embedding_get_chain", c_int32, [_P, c_int32, _I32, POINTER(_I32)]),
    ("qising_sample_bqm", c_int32, [_P, _P, POINTER(SampleOptions), POINTER(POINTER(SampleSet))]),
    ("qising_sample_hubo", c_int32, [_P, _P, POINTER(SampleOptions), POINTER(POINTER(SampleSet))]),
    ("qising_linsolve_options_init", None, [POINTER(LinsolveOptions)]),
    ("qising_linsolve_stats_init", None, [POINTER(LinsolveStats)]),
    ("qising_linsolver_create", c_int32, [_P, POINTER(LinsolveOptions), POINTER(c_void_p)]),
    ("qising_linsolver_destroy", None, [_P]),
    ("qising_linsolver_analyze_csr", c_int32, [_P, c_int32, c_int32, _I64, _I32]),
    ("qising_linsolver_get_topology", c_int32, [_P, _I32, _I64, _U64]),
    ("qising_linsolver_solve_csr", c_int32, [_P, _D, _D, _D, c_int32, POINTER(LinsolveStats)]),
    ("qising_solve_binary_least_squares_csr", c_int32,
     [_P, c_int32, c_int32, _I64, _I32, _D, _D, c_double, POINTER(SampleOptions), POINTER(c_int8), _D,
      POINTER(POINTER(SampleSet))]),
    ("qising_solve_bqm_lns", c_int32, [_P, _P, c_int32, c_int32, POINTER(SampleOptions), POINTER(POINTER(SampleSet))]),
]
for _n, _r, _a in _PROTOS:
    _proto(_n, _r, _a)


def _layout_check():
    """struct_size written by each *_init must equal ctypes.sizeof of the mirror (LP64 layout of the C ABI)."""
    bad = []
    for T, init in ((SampleOptions, lib.qising_sample_options_init), (HwSchedule, lib.qising_hw_schedule_init),
                    (HardwareGraph, lib.qising_hardware_graph_init), (GpuInfo, lib.qising_gpu_info_init),
                    (LinsolveOptions, lib.qising_linsolve_options_init),
                    (LinsolveStats, lib.qising_linsolve_stats_init)):
        s = T()
        init(ctypes.byref(s))
        if s.struct_size != ctypes.sizeof(T):
            bad.append("%s: C %d vs ctypes %d" % (T.__name__, s.struct_size, ctypes.sizeof(T)))
    if ctypes.sizeof(c_void_p) == 8 and ctypes.sizeof(SampleSet) != 80:
        bad.append("SampleSet: ctypes %d vs C 80" % ctypes.sizeof(SampleSet))
    if lib.qising_abi_version() != QISING_ABI:
        bad.append("ABI: library %d vs bindings %d" % (lib.qising_abi_version(), QISING_ABI))
    if bad:
        raise ImportError("qising: ABI layout mismatch: " + "; ".join(bad))


_layout_check()


# ================================================================== argument guards (Trap #47)
_UNSIGNED = {c_size_t: (1 << 64) - 1, c_uint64: (1 << 64) - 1, c_uint32: (1 << 32) - 1}


def _is_boolish(v):
    return isinstance(v, bool) or type(v).__name__ == "bool_"  # Python bool, numpy.bool_


def check_int(name, v, lo, hi):
    """Integers only (int and numpy integer scalars); bool, float and str are rejected (Trap #47)."""
    if _is_boolish(v) or not isinstance(v, numbers.Integral):
        raise TypeError("%s must be an integer (bool, float and str rejected), got %r" % (name, type(v).__name__))
    v = int(v)
    if not lo <= v <= hi:
        raise ValueError("%s = %d outside [%d, %d]" % (name, v, lo, hi))
    return v


def check_float(name, v):
    if _is_boolish(v) or not isinstance(v, numbers.Real):
        raise TypeError("%s must be a number (bool and str rejected), got %r" % (name, type(v).__name__))
    return float(v)


def check_choice(name, v, table):
    if isinstance(v, str):
        k = v.lower()
        if k not in table:
            raise ValueError("%s: unknown value %r (valid: %s)" % (name, v, ", ".join(sorted(table))))
        return table[k]
    v = check_int(name, v, -2 ** 31, 2 ** 31 - 1)
    if v not in table.values():
        raise ValueError("%s: unknown value %d" % (name, v))
    return v


_CHOICES = {"backend": BACKENDS, "mode": MODES, "matrix_type": MATRIX_TYPES, "precond": PRECONDS,
            "encoding": ENCODINGS}
_BOOLS = {"use_presolve", "greedy_polish", "auto_scale", "use_line_search", "factored_cuda_sb"}


def fill_struct(struct, kwargs, what):
    """Validated field overrides on an *_init-defaulted struct: enum names accepted for enum fields, 0/1 flags
    accept bool, unsigned fields reject negatives, unknown names, reserved and pointer fields raise TypeError."""
    types = {f[0]: f[1] for f in struct._fields_}
    for k, v in kwargs.items():
        if k not in types or k in ("struct_size", "reserved", "cuda_stream", "inner_sample_opts"):
            valid = sorted(t for t in types if t not in ("struct_size", "reserved", "cuda_stream", "inner_sample_opts"))
            raise TypeError("%s: unknown or read-only option %r (valid: %s)" % (what, k, ", ".join(valid)))
        t = types[k]
        if k in _CHOICES:
            v = check_choice("%s.%s" % (what, k), v, _CHOICES[k])
        elif k in _BOOLS and isinstance(v, bool):
            v = int(v)
        elif t in _UNSIGNED:
            v = check_int("%s.%s" % (what, k), v, 0, _UNSIGNED[t])
        elif t is c_int32:
            v = check_int("%s.%s" % (what, k), v, -2 ** 31, 2 ** 31 - 1)
        elif t is c_double:
            v = check_float("%s.%s" % (what, k), v)
        else:
            raise TypeError("%s: option %r cannot be set here" % (what, k))
        setattr(struct, k, v)
    return struct
