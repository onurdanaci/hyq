"""Dissipative Quantum Eigensolver (r026a include/hyq/dqe.h): stdlib ctypes wrappers (r026b).

    import hyq
    H = hyq.Observable([("ZZ", 1.0), ("XI", 0.7), ("IX", 0.7), ("IZ", 0.2)])
    alg = hyq.DQELindblad(2, H, init_circuit=prep, couplings=[hyq.Observable([("IY", 1)]), hyq.Observable([("ZI", 1)])],
                          rounds=6, tau=1.0)                        # Mode A: quadrature-filtered Lindblad cooling
    rep = hyq.run(alg, backend)                                     # values = [E_final]
    alg.history()                                                   # [(ancillas, energy, variance, jump_rate), ...]
    alg.circuit()                                                   # OwnedCircuit of the lowest-energy checkpoint
    hyq.run(hyq.DQELocal(3, H, sweeps=2), backend)                  # Mode B: 3-op local weak-measurement cooling

One fresh bath ancilla per channel (a_m = n + m), so checkpoint k is an (n + ancillas_k)-qubit circuit and
<H x I_anc> on the system bits is the reduced energy. Options mirror hyq_dqe_{lindblad,local}_options field by field;
the enum fields are set through `filter=` ("erf" | "gaussian"), `split=` ("first" | "strang"), `eval_schedule=`
("progressive" | "batch_all" | "final_only") and `kick=` ("cycle_support" | "first_qubit"), as names or the exact
HYQ_DQE_* ints. Validation is strict: bools are refused for integer fields, 0 / 1 switches accept only bool / 0 / 1
(Trap #47), integers are range-checked and never wrapped (Trap #38), floats must be finite.
"""
from __future__ import annotations

import ctypes
import math
from ctypes import POINTER, Structure, byref, c_double, c_int, c_int32, c_size_t, c_uint32, c_uint64, c_void_p
from typing import List, Optional, Sequence, Tuple

from . import _abi
from .algorithms import Algorithm, Observable
from .backends import _PCIRC, Backend
from .primitives import OwnedCircuit, _cp
from .report import Cost, HyqError

lib = _abi.lib

HYQ_DQE_MAX_QUBITS, HYQ_DQE_MAX_QUAD_ORDER = 62, 512
HYQ_DQE_FILTER_ERF, HYQ_DQE_FILTER_GAUSSIAN = 1, 2
HYQ_DQE_SPLIT_FIRST, HYQ_DQE_SPLIT_STRANG = 1, 2
HYQ_DQE_EVAL_PROGRESSIVE, HYQ_DQE_EVAL_BATCH_ALL, HYQ_DQE_EVAL_FINAL_ONLY = 1, 2, 3
HYQ_DQE_KICK_CYCLE_SUPPORT, HYQ_DQE_KICK_FIRST_QUBIT = 1, 2
_FILTER = {"erf": 1, "gaussian": 2}
_SPLIT = {"first": 1, "strang": 2}
_SCHED = {"progressive": 1, "batch_all": 2, "final_only": 3}
_KICK = {"cycle_support": 1, "first_qubit": 2}


class HyqDqeLindbladOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("rounds", c_int32), ("filter_kind", c_int32), ("quad_order", c_int32),
                ("split_order", c_int32), ("trotter_order", c_int32), ("trotter_steps_ds", c_int32),
                ("dilation_substeps", c_int32), ("coherent_drift", c_int32), ("eval_schedule", c_int32),
                ("group_commuting", c_int32), ("fold", c_int32), ("stall_rounds", c_int32),
                ("measure_ancilla_jumps", c_int32), ("reserved", c_int32), ("tau", c_double), ("gap_est", c_double),
                ("spec_bound", c_double), ("filter_sigma", c_double), ("quad_s_max", c_double),
                ("energy_tol", c_double), ("shots_per_group", c_uint64), ("seed", c_uint64)]


class HyqDqeLocalOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("sweeps", c_int32), ("max_steps", c_int32), ("kick_kind", c_int32),
                ("weight_proportional", c_int32), ("sort_by_weight", c_int32), ("eval_schedule", c_int32),
                ("group_commuting", c_int32), ("fold", c_int32), ("stall_rounds", c_int32),
                ("measure_ancilla_jumps", c_int32), ("strength", c_double), ("cooling_decay", c_double),
                ("energy_tol", c_double), ("shots_per_group", c_uint64), ("seed", c_uint64)]


class HyqDqeRoundValue(Structure):
    _fields_ = [("energy", c_double), ("energy_var", c_double), ("anc_jump_rate", c_double),
                ("total_qubits", c_int32), ("flags", c_uint32), ("cost", _abi.HyqCost)]


_P = POINTER
_PD = _P(c_double)
_PA = _P(_abi.HyqAlg)
_PO = _P(_abi.HyqObservable)
_SIGS = {
    "hyq_dqe_lindblad_options_init": (None, [_P(HyqDqeLindbladOptions)]),
    "hyq_dqe_local_options_init": (None, [_P(HyqDqeLocalOptions)]),
    "hyq_dqe_lindblad_circuit_new": (c_int, [c_int32, _PCIRC, _PD, _PO, _PO, c_size_t, _P(HyqDqeLindbladOptions),
                                             c_int32, _P(c_void_p)]),
    "hyq_dqe_local_circuit_new": (c_int, [c_int32, _PCIRC, _PD, _PO, _P(HyqDqeLocalOptions), c_int32, _P(c_void_p)]),
    "hyq_dqe_eval_round": (c_int, [_PCIRC, c_int32, _PO, _P(_abi.HyqBackend), c_uint64, c_int32, c_int32, c_int32,
                                   c_uint64, _P(HyqDqeRoundValue)]),
    "hyq_dqe_lindblad_new": (_PA, [c_int32, _PCIRC, _PD, _PO, _PO, c_size_t, _P(HyqDqeLindbladOptions)]),
    "hyq_dqe_local_new": (_PA, [c_int32, _PCIRC, _PD, _PO, _P(HyqDqeLocalOptions)]),
    "hyq_dqe_history": (c_int, [_PA, _P(c_size_t), _P(_P(c_int32)), _P(_PD), _P(_PD), _P(_PD)]),
    "hyq_dqe_circuit": (c_int, [_PA, c_int32, _P(c_void_p)]),
}
#: False if the loaded libhyq predates r026a
HAVE_DQE_SYMBOLS = all(hasattr(lib, s) for s in _SIGS)
if HAVE_DQE_SYMBOLS:
    for _name, (_res, _args) in _SIGS.items():
        _f = getattr(lib, _name)
        _f.restype, _f.argtypes = _res, _args


def _layout_check() -> None:
    """C sizeof (written by *_options_init into struct_size) == ctypes sizeof: 128 B Lindblad, 88 B Local."""
    if not HAVE_DQE_SYMBOLS:
        return
    for T, fn, want in ((HyqDqeLindbladOptions, "hyq_dqe_lindblad_options_init", 128),
                        (HyqDqeLocalOptions, "hyq_dqe_local_options_init", 88)):
        buf = (ctypes.c_ubyte * 512)()
        getattr(lib, fn)(ctypes.cast(buf, POINTER(T)))
        size = c_size_t.from_buffer(buf).value
        if size != ctypes.sizeof(T) or size != want:
            raise ImportError("hyq.dqe: %s C sizeof %d, ctypes %d, header %d" % (T.__name__, size, ctypes.sizeof(T), want))


_layout_check()


def _require() -> None:
    if not HAVE_DQE_SYMBOLS:
        raise HyqError(_abi.HYQ_E_UNSUPPORTED, "this libhyq predates r026a (no hyq_dqe_* symbols)")


_SWITCHES = ("coherent_drift", "group_commuting", "measure_ancilla_jumps", "weight_proportional", "sort_by_weight")
#: never set through **options: struct bookkeeping, and the enums (set through filter= / split= / eval_schedule= / kick=)
_HIDDEN = ("struct_size", "reserved", "filter_kind", "split_order", "eval_schedule", "kick_kind")


def _enum(name: str, v, table: dict) -> int:
    """A name from table or an exact int constant (Trap #47: bool and float refused, never coerced)."""
    if isinstance(v, str):
        if v.lower() not in table:
            raise ValueError("%s must be one of %s, got %r" % (name, sorted(table), v))
        return table[v.lower()]
    if isinstance(v, bool) or not isinstance(v, int):
        raise TypeError("%s must be one of %s or an int constant (bool / float refused), got %r"
                        % (name, sorted(table), type(v).__name__))
    return _abi.check_int(name, v, -2 ** 31, 2 ** 31 - 1)


def _fill(T, init: str, options: dict, what: str, enums: dict):
    o = T()
    getattr(lib, init)(byref(o))
    types = {f[0]: f[1] for f in T._fields_}
    for k, v in options.items():
        if k in _HIDDEN or k not in types:
            hint = " (use filter= / split= / eval_schedule= / kick=)" if k in _HIDDEN[2:] else ""
            raise ValueError("unknown %s option %r%s" % (what, k, hint))
        t = types[k]
        if k in _SWITCHES:
            if isinstance(v, bool):
                v = 1 if v else 0
            elif isinstance(v, int) and v in (0, 1):
                v = int(v)
            else:
                raise ValueError("%s must be a bool or 0 / 1, got %r" % (k, v))
        elif t is c_double:
            v = _abi.check_float(k, v)
            if not math.isfinite(v):
                raise ValueError("%s must be finite, got %r" % (k, v))
        elif t is c_int32:  # Trap #38: range-checked, never wrapped (bool rejected by check_int)
            v = _abi.check_int(k, v, -2 ** 31, 2 ** 31 - 1)
        else:  # c_uint64
            v = _abi.check_int(k, v, 0, (1 << 64) - 1)
        setattr(o, k, v)
    for k, v in enums.items():
        setattr(o, k, v)
    return o


def _nq(nqubits) -> int:
    return _abi.check_int("nqubits", nqubits, 1, HYQ_DQE_MAX_QUBITS)


def _init(init_circuit, init_theta, pins: list):
    """(POINTER(HyqCircuit) or None, theta array or None); theta must match the circuit's nparams exactly."""
    if init_circuit is None:
        if init_theta is not None:
            raise ValueError("init_theta given without init_circuit")
        return None, None
    p = _cp(init_circuit, pins)
    npar = int(p.contents.nparams)
    if npar == 0:
        if init_theta is not None and len(init_theta) != 0:
            raise ValueError("init_theta has %d values but init_circuit has no parameters" % len(init_theta))
        return p, None
    if init_theta is None or len(init_theta) != npar:
        raise ValueError("init_theta needs exactly %d values" % npar)
    vals = [_abi.check_float("init_theta", v) for v in init_theta]
    if not all(math.isfinite(v) for v in vals):
        raise ValueError("init_theta values must be finite (Trap #48)")
    th = _abi.doubles(vals)
    pins.append(th)
    return p, ctypes.cast(th, _PD)


def _obs(name: str, H) -> Observable:
    if not isinstance(H, Observable):
        raise TypeError("%s must be a hyq Observable, got %r" % (name, type(H).__name__))
    return H


def _couplings(couplings, pins: list):
    if couplings is None:
        return None, 0
    cs = list(couplings)
    if not cs:
        raise ValueError("couplings must be None (default {Z, X, Y} pool) or a non-empty list of Observables")
    for i, c in enumerate(cs):
        _obs("couplings[%d]" % i, c)
    arr = (_abi.HyqObservable * len(cs))(*[c._obs for c in cs])
    pins.extend([cs, arr])
    return ctypes.cast(arr, _PO), len(cs)


_RC_TEXT = {_abi.HYQ_E_ARG: "invalid argument (see include/hyq/dqe.h 4.2 validation)",
            _abi.HYQ_E_NUMERIC: "non-finite angle or result (Trap #48)",
            _abi.HYQ_E_BACKEND: "backend reply failed validation", _abi.HYQ_E_MEMORY: "out of memory or circuit too large"}


def _lind_opts(filter, split, eval_schedule, options):
    return _fill(HyqDqeLindbladOptions, "hyq_dqe_lindblad_options_init", options, "DQELindblad",
                 {"filter_kind": _enum("filter", filter, _FILTER), "split_order": _enum("split", split, _SPLIT),
                  "eval_schedule": _enum("eval_schedule", eval_schedule, _SCHED)})


def _loc_opts(kick, eval_schedule, options):
    return _fill(HyqDqeLocalOptions, "hyq_dqe_local_options_init", options, "DQELocal",
                 {"kick_kind": _enum("kick", kick, _KICK), "eval_schedule": _enum("eval_schedule", eval_schedule, _SCHED)})


# ================================================================== algorithms
class _DQE(Algorithm):
    def history(self) -> List[Tuple[int, float, float, float]]:
        """[(ancillas, energy, variance, jump_rate)] over the evaluated checkpoints (jump_rate -1.0 when not measured)."""
        n = c_size_t(0)
        anc, E, V, J = _P(c_int32)(), _PD(), _PD(), _PD()
        rc = lib.hyq_dqe_history(self.ptr, byref(n), byref(anc), byref(E), byref(V), byref(J))
        if rc < 0:
            raise HyqError(rc, "hyq_dqe_history: %s" % _RC_TEXT.get(rc, "status %d" % rc))
        return [(int(anc[k]), float(E[k]), float(V[k]), float(J[k])) for k in range(n.value)]

    def circuit(self, checkpoint: int = -1) -> OwnedCircuit:
        """Owned copy of checkpoint `checkpoint` (-1: the lowest-energy evaluated one, or the final target if none)."""
        k = _abi.check_int("checkpoint", checkpoint, -1, 2 ** 31 - 1)
        out = c_void_p()
        rc = lib.hyq_dqe_circuit(self.ptr, k, byref(out))
        if rc < 0:
            raise HyqError(rc, "hyq_dqe_circuit(%d): %s" % (k, _RC_TEXT.get(rc, "status %d" % rc)))
        return OwnedCircuit(out.value, "hyq_dqe_circuit")


class DQELindblad(_DQE):
    """Mode A: Ding-Chen-Lin quadrature-filtered single-ancilla Lindblad cooling, one ancilla per round.
    couplings: None (the 3n pool {Z_0, X_0, Y_0, Z_1, ...}) or a list of Hermitian Observables A^(r), used cyclically.
    Options (hyq_dqe_lindblad_options): rounds, quad_order, trotter_order, trotter_steps_ds, dilation_substeps,
    coherent_drift, group_commuting, fold, stall_rounds, measure_ancilla_jumps, tau, gap_est, spec_bound,
    filter_sigma, quad_s_max, energy_tol, shots_per_group, seed. Report values = [E_final]."""

    def __init__(self, nqubits: int, H: Observable, init_circuit=None, init_theta=None, couplings=None,
                 filter="erf", split="strang", eval_schedule="progressive", **options):
        _require()
        n = _nq(nqubits)
        _obs("H", H)
        o = _lind_opts(filter, split, eval_schedule, options)
        pins: list = []
        cp, th = _init(init_circuit, init_theta, pins)
        ca, nc = _couplings(couplings, pins)
        super().__init__(lib.hyq_dqe_lindblad_new(n, cp, th, H.ptr, ca, nc, byref(o)), "hyq_dqe_lindblad_new",
                         (init_circuit, pins, H, o))


class DQELocal(_DQE):
    """Mode B: Cubitt weak-measurement local-projector cooling (RY; PAULI_ROT(Y_a x P_b); CX | CZ kick), one ancilla
    per step; checkpoints at sweep boundaries 0, B, 2B, ..., S. Options (hyq_dqe_local_options): sweeps, max_steps,
    weight_proportional, sort_by_weight, group_commuting, fold, stall_rounds, measure_ancilla_jumps, strength,
    cooling_decay, energy_tol, shots_per_group, seed. Report values = [E_final]."""

    def __init__(self, nqubits: int, H: Observable, init_circuit=None, init_theta=None, kick="cycle_support",
                 eval_schedule="progressive", **options):
        _require()
        n = _nq(nqubits)
        _obs("H", H)
        o = _loc_opts(kick, eval_schedule, options)
        pins: list = []
        cp, th = _init(init_circuit, init_theta, pins)
        super().__init__(lib.hyq_dqe_local_new(n, cp, th, H.ptr, byref(o)), "hyq_dqe_local_new",
                         (init_circuit, pins, H, o))


# ================================================================== circuit builders and the one-request evaluator
def _built(fn: str, rc: int, out: c_void_p) -> OwnedCircuit:
    if rc < 0:
        raise HyqError(rc, "%s: %s" % (fn, _RC_TEXT.get(rc, "status %d" % rc)))
    return OwnedCircuit(out.value, fn)


def dqe_lindblad_circuit(nqubits: int, H: Observable, round_upto: int, init_circuit=None, init_theta=None,
                         couplings=None, filter="erf", split="strang", **options) -> OwnedCircuit:
    """The parameter-free (nqubits + round_upto)-qubit Mode A circuit after round_upto rounds (0: the bound init)."""
    _require()
    n = _nq(nqubits)
    _obs("H", H)
    o = _lind_opts(filter, split, "progressive", options)
    k = _abi.check_int("round_upto", round_upto, 0, HYQ_DQE_MAX_QUBITS)
    pins: list = []
    cp, th = _init(init_circuit, init_theta, pins)
    ca, nc = _couplings(couplings, pins)
    out = c_void_p()
    rc = lib.hyq_dqe_lindblad_circuit_new(n, cp, th, H.ptr, ca, nc, byref(o), k, byref(out))
    return _built("hyq_dqe_lindblad_circuit_new", rc, out)


def dqe_local_circuit(nqubits: int, H: Observable, steps_upto: int, init_circuit=None, init_theta=None,
                      kick="cycle_support", **options) -> OwnedCircuit:
    """The parameter-free (nqubits + steps_upto)-qubit Mode B circuit after steps_upto local steps (0: the bound init)."""
    _require()
    n = _nq(nqubits)
    _obs("H", H)
    o = _loc_opts(kick, "progressive", options)
    k = _abi.check_int("steps_upto", steps_upto, 0, HYQ_DQE_MAX_QUBITS)
    pins: list = []
    cp, th = _init(init_circuit, init_theta, pins)
    out = c_void_p()
    rc = lib.hyq_dqe_local_circuit_new(n, cp, th, H.ptr, byref(o), k, byref(out))
    return _built("hyq_dqe_local_circuit_new", rc, out)


def _switch(name: str, v) -> int:
    if isinstance(v, bool):
        return 1 if v else 0
    if isinstance(v, int) and v in (0, 1):
        return int(v)
    raise ValueError("%s must be a bool or 0 / 1, got %r" % (name, v))


def dqe_eval_round(circuit, n_sys: int, H: Observable, backend: Backend, *, shots_per_group: int = 0,
                   group_commuting=True, fold: int = 1, measure_last_ancilla=False, request_id: int = 1) -> dict:
    """One request: <H x I_anc> of a cooled circuit (and <(I - Z_{N-1})/2> with measure_last_ancilla). Returns
    {energy, energy_var, anc_jump_rate (-1.0 if not measured), total_qubits, flags, cost}."""
    _require()
    if not isinstance(backend, Backend):
        raise TypeError("backend must be a hyq Backend, got %r" % type(backend).__name__)
    _obs("H", H)
    pins: list = []
    cp = _cp(circuit, pins)
    ns = _abi.check_int("n_sys", n_sys, 1, HYQ_DQE_MAX_QUBITS)
    f = _abi.check_int("fold", fold, 1, 2 ** 31 - 1)
    if f % 2 == 0:
        raise ValueError("fold must be odd")
    v = HyqDqeRoundValue()
    rc = lib.hyq_dqe_eval_round(cp, ns, H.ptr, backend.ptr, _abi.check_int("shots_per_group", shots_per_group, 0, (1 << 64) - 1),
                                _switch("group_commuting", group_commuting), f,
                                _switch("measure_last_ancilla", measure_last_ancilla),
                                _abi.check_int("request_id", request_id, 0, (1 << 64) - 1), byref(v))
    if rc < 0:
        raise HyqError(rc, "hyq_dqe_eval_round: %s | backend: %s" % (_RC_TEXT.get(rc, "status %d" % rc), backend.error()))
    return {"energy": float(v.energy), "energy_var": float(v.energy_var), "anc_jump_rate": float(v.anc_jump_rate),
            "total_qubits": int(v.total_qubits), "flags": int(v.flags), "cost": Cost.from_c(v.cost)}


__all__ = ["HAVE_DQE_SYMBOLS", "DQELindblad", "DQELocal", "HyqDqeLindbladOptions", "HyqDqeLocalOptions",
           "HyqDqeRoundValue", "dqe_eval_round", "dqe_lindblad_circuit", "dqe_local_circuit",
           "HYQ_DQE_EVAL_BATCH_ALL", "HYQ_DQE_EVAL_FINAL_ONLY", "HYQ_DQE_EVAL_PROGRESSIVE", "HYQ_DQE_FILTER_ERF",
           "HYQ_DQE_FILTER_GAUSSIAN", "HYQ_DQE_KICK_CYCLE_SUPPORT", "HYQ_DQE_KICK_FIRST_QUBIT", "HYQ_DQE_MAX_QUAD_ORDER",
           "HYQ_DQE_MAX_QUBITS", "HYQ_DQE_SPLIT_FIRST", "HYQ_DQE_SPLIT_STRANG"]
