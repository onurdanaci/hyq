"""Hadamard-test and SWAP-test primitives (r022a, include/hyq/primitives.h): stdlib ctypes wrappers.

    import hyq
    c = hyq.hadamard_unitary(prep, U, imag_part="imag")      # OwnedCircuit: run, draw, compile, to_circuit()
    v = hyq.eval_overlap(U_a, U_b, hyq.NoiselessSim(), theta=[...])   # PrimValue: v.value == <psi_a|psi_b>
    hyq.eval_swap_test(U_a, U_b, backend, shots=4000).value.real       # Tr(rho sigma)

Every builder returns an OwnedCircuit (a C hyq_owned_circuit with a content-hashed id). Combined circuits take
theta = [theta of the first operand..., theta of the second..., ...]. imag_part: "real" (<Z_anc> = Re), "imag"
(<Z_anc> = Im) or "body" (the controlled body only). Controlled lowering is exact for all 18 gates (only a global
phase of the whole circuit may differ).
"""
from __future__ import annotations

import ctypes
import math
from ctypes import POINTER, Structure, byref, c_double, c_int, c_int32, c_size_t, c_uint32, c_uint64, c_void_p
from dataclasses import dataclass
from typing import Dict, List, Optional, Sequence, Tuple

from . import _abi
from .algorithms import Circuit, Observable, pauli_label
from .backends import Backend, Handle, _circuit_ptr, _PCIRC
from .report import Cost, HyqError

lib = _abi.lib
U64 = (1 << 64) - 1

HYQ_PRIM_MAX_QUBITS = 62
HYQ_PRIM_BODY_ONLY, HYQ_PRIM_REAL, HYQ_PRIM_IMAG = -1, 0, 1
HYQ_OVERLAP_CTRL_BOTH, HYQ_OVERLAP_CTRL_UDAG_U = 0, 1
_IMAG = {"body": -1, "real": 0, "imag": 1}
_MODE = {"ctrl_both": 0, "udag_u": 1}


class HyqPrimEvalOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("shots", c_uint64), ("fold", c_int32), ("use_averages", c_int32),
                ("request_id", c_uint64)]


class HyqPrimValue(Structure):
    _fields_ = [("re", c_double), ("im", c_double), ("var_re", c_double), ("var_im", c_double), ("flags", c_uint32),
                ("reserved", c_uint32), ("cost", _abi.HyqCost)]


_P = POINTER
_POC = c_void_p  # opaque hyq_owned_circuit *
_PB = _P(_abi.HyqBackend)
_PD = _P(c_double)
_PO = _P(HyqPrimEvalOptions)
_PV = _P(HyqPrimValue)
_SIGS = {
    "hyq_owned_circuit_get": (_PCIRC, [_POC]),
    "hyq_owned_circuit_destroy": (None, [_POC]),
    "hyq_prim_controlled_new": (c_int, [_PCIRC, _P(_POC)]),
    "hyq_prim_adjoint_new": (c_int, [_PCIRC, _P(_POC)]),
    "hyq_prim_hadamard_pauli_new": (c_int, [_PCIRC, c_uint64, c_uint64, c_int32, _P(_POC)]),
    "hyq_prim_hadamard_pauli_rot_new": (c_int, [_PCIRC, c_uint64, c_uint64, _abi.HyqAngle, c_int32, _P(_POC)]),
    "hyq_prim_hadamard_unitary_new": (c_int, [_PCIRC, _PCIRC, c_int32, _P(_POC)]),
    "hyq_prim_overlap_hadamard_new": (c_int, [_PCIRC, _PCIRC, c_int32, c_int32, _P(_POC)]),
    "hyq_prim_matrix_element_pauli_new": (c_int, [_PCIRC, _PCIRC, c_uint64, c_uint64, c_int32, _P(_POC)]),
    "hyq_prim_swap_test_new": (c_int, [_PCIRC, _PCIRC, _P(_POC)]),
    "hyq_prim_destructive_swap_new": (c_int, [_PCIRC, _PCIRC, _P(_POC)]),
    "hyq_prim_destructive_swap_parity": (c_int, [c_int32, c_size_t, _P(c_uint64), _P(c_uint64), _PD, _PD]),
    "hyq_prim_multicopy_swap_new": (c_int, [_PCIRC, _PCIRC, c_int32, _P(_POC)]),
    "hyq_prim_helstrom_classifier_new": (c_int, [_PCIRC, _PCIRC, _PCIRC, c_int32, c_double, _P(_POC)]),
    "hyq_prim_eval_options_init": (None, [_PO]),
    "hyq_prim_eval_hadamard_unitary": (c_int, [_PCIRC, _PCIRC, _PD, _PB, _PO, _PV]),
    "hyq_prim_eval_overlap": (c_int, [_PCIRC, _PCIRC, c_int32, _PD, _PB, _PO, _PV]),
    "hyq_prim_eval_matrix_element": (c_int, [_PCIRC, _PCIRC, _P(_abi.HyqObservable), _PD, _PB, _PO, _PV]),
    "hyq_prim_eval_swap_test": (c_int, [_PCIRC, _PCIRC, _PD, _PB, _PO, _PV]),
    "hyq_prim_eval_destructive_swap": (c_int, [_PCIRC, _PCIRC, _PD, _PB, _PO, _PV]),
    "hyq_prim_eval_multicopy_swap": (c_int, [_PCIRC, _PCIRC, c_int32, _PD, _PB, _PO, _PV]),
    "hyq_prim_eval_helstrom": (c_int, [_PCIRC, _PCIRC, _PCIRC, c_int32, c_double, _PD, _PB, _PO, _PV]),
}
#: False if the loaded libhyq predates r022a
HAVE_PRIM_SYMBOLS = all(hasattr(lib, s) for s in _SIGS)
if HAVE_PRIM_SYMBOLS:
    for _name, (_res, _args) in _SIGS.items():
        _f = getattr(lib, _name)
        _f.restype, _f.argtypes = _res, _args


def _layout_check() -> None:
    if not HAVE_PRIM_SYMBOLS:
        return
    o = HyqPrimEvalOptions()
    lib.hyq_prim_eval_options_init(byref(o))
    if o.struct_size != ctypes.sizeof(HyqPrimEvalOptions):
        raise ImportError("hyq.primitives: hyq_prim_eval_options C sizeof %d != ctypes %d" %
                          (o.struct_size, ctypes.sizeof(HyqPrimEvalOptions)))
    if ctypes.sizeof(HyqPrimValue) != 72 or HyqPrimValue.cost.offset != 40:
        raise ImportError("hyq.primitives: hyq_prim_value layout mismatch (sizeof %d)" % ctypes.sizeof(HyqPrimValue))


_layout_check()


def _require() -> None:
    if not HAVE_PRIM_SYMBOLS:
        raise HyqError(_abi.HYQ_E_UNSUPPORTED, "this libhyq predates r022a (no hyq_prim_* symbols)")


_RC_TEXT = {_abi.HYQ_E_ARG: "invalid argument", _abi.HYQ_E_NUMERIC: "non-finite bound angle (Trap #48) or result",
            _abi.HYQ_E_BACKEND: "backend reply failed validation", _abi.HYQ_E_MEMORY: "out of memory"}


class OwnedCircuit(Handle):
    """A C hyq_owned_circuit: `.ptr` is a POINTER(HyqCircuit) usable with any Backend.eval_* / Compiler call while
    this object lives. Content-hashed id (no heap address). A Handle: `.closed`, `with ...:`, and Trap #38 borrow
    counting (an Algorithm built on it defers the C destroy until the Algorithm is gone)."""

    def __init__(self, raw: int, what: str):
        if not raw:
            raise HyqError(_abi.HYQ_E_ARG, "%s returned NULL" % what)
        self._init_handle(c_void_p(raw), what)
        self._ptr = lib.hyq_owned_circuit_get(self._raw)

    def _free(self, raw) -> None:
        self._ptr = None
        lib.hyq_owned_circuit_destroy(raw)

    @property
    def ptr(self):
        self._check_usable()
        return self._ptr

    nqubits = property(lambda self: int(self.ptr.contents.nqubits))
    nparams = property(lambda self: int(self.ptr.contents.nparams))
    nops = property(lambda self: int(self.ptr.contents.nops))
    id = property(lambda self: int(self.ptr.contents.id))

    @property
    def ops(self) -> List[_abi.HyqOp]:
        c = self.ptr.contents
        return [_abi.HyqOp.from_buffer_copy(c.ops[i]) for i in range(c.nops)]

    def to_circuit(self) -> Circuit:
        """A mutable hyq.Circuit copy (its .ptr gets a Python content id): draw / snapshot / compile it."""
        c = Circuit(self.nqubits, self.nparams)
        c._ops = self.ops
        return c

    def draw(self, output: str = "auto", theta: Optional[Sequence[float]] = None, **kw):
        return self.to_circuit().draw(output, theta=theta, **kw)

    def __repr__(self) -> str:
        if self.closed or self._raw is None:
            return "OwnedCircuit(closed)"
        return "OwnedCircuit(nqubits=%d, nparams=%d, nops=%d, id=0x%016x)" % (self.nqubits, self.nparams, self.nops, self.id)


@dataclass(frozen=True)
class PrimValue:
    value: complex
    var_re: float
    var_im: float
    flags: int
    cost: Cost

    @property
    def std_error(self) -> Tuple[float, float]:
        return math.sqrt(max(self.var_re, 0.0)), math.sqrt(max(self.var_im, 0.0))


def _cp(c, pins: list):
    p = _circuit_ptr(c, pins)
    if p is None:
        raise TypeError("a circuit is required")
    return p


def _strict_enum(name: str, v, table: dict):
    """A name from table or an exact int (Trap #47: bool and float refused, never coerced)."""
    if isinstance(v, str):
        return table.get(v)
    if isinstance(v, int) and not isinstance(v, bool):
        return v
    raise TypeError("%s must be one of %s or an int constant (bool / float refused), got %r" % (name, sorted(table), type(v).__name__))


def _imag(v) -> int:
    r = _strict_enum("imag_part", v, _IMAG)
    if r not in (-1, 0, 1):
        raise ValueError("imag_part must be 'real', 'imag' or 'body' (or HYQ_PRIM_REAL / IMAG / BODY_ONLY)")
    return r


def _xz(nq: int, pauli) -> Tuple[int, int]:
    if isinstance(pauli, str):
        if len(pauli) > nq:
            raise ValueError("Pauli label %r longer than nqubits = %d" % (pauli, nq))
        return pauli_label(pauli)
    x, z = pauli
    lim = (1 << nq) - 1
    return _abi.check_int("x", x, 0, lim), _abi.check_int("z", z, 0, lim)


def _build(fn: str, *args) -> OwnedCircuit:
    _require()
    out = c_void_p()
    rc = getattr(lib, fn)(*args, byref(out))
    if rc < 0:
        raise HyqError(rc, "%s: %s" % (fn, _RC_TEXT.get(rc, "status %d" % rc)))
    return OwnedCircuit(out.value, fn)


def controlled(U) -> OwnedCircuit:
    """U on qubits 0..n-1 controlled by qubit n."""
    pins: list = []
    return _build("hyq_prim_controlled_new", _cp(U, pins))


def adjoint(U) -> OwnedCircuit:
    pins: list = []
    return _build("hyq_prim_adjoint_new", _cp(U, pins))


def hadamard_pauli(prep, pauli, imag_part="real") -> OwnedCircuit:
    """<Z_anc> = Re / Im <psi|P|psi>; pauli: Qiskit-order label or (x, z)."""
    pins: list = []
    p = _cp(prep, pins)
    x, z = _xz(int(p.contents.nqubits), pauli)
    return _build("hyq_prim_hadamard_pauli_new", p, x, z, _imag(imag_part))


def hadamard_pauli_rot(prep, pauli, angle, imag_part="real") -> OwnedCircuit:
    """<Z_anc> = Re / Im <psi|exp(-i angle/2 P)|psi>; angle: a number or hyq.param(index, scale, shift) on prep's theta."""
    from .algorithms import _angle
    pins: list = []
    p = _cp(prep, pins)
    x, z = _xz(int(p.contents.nqubits), pauli)
    if not (x | z):
        raise ValueError("the rotation Pauli must not be the identity")
    return _build("hyq_prim_hadamard_pauli_rot_new", p, x, z, _angle(angle), _imag(imag_part))


def hadamard_unitary(prep, U, imag_part="real") -> OwnedCircuit:
    """<Z_anc> = Re / Im <psi|U|psi>; theta = [theta_prep..., theta_U...]."""
    pins: list = []
    return _build("hyq_prim_hadamard_unitary_new", _cp(prep, pins), _cp(U, pins), _imag(imag_part))


def _mode(m) -> int:
    r = _strict_enum("mode", m, _MODE)
    if r not in (0, 1):
        raise ValueError("mode must be 'ctrl_both' or 'udag_u'")
    return r


def overlap_hadamard(U_a, U_b, mode="ctrl_both", imag_part="real") -> OwnedCircuit:
    """<X_anc> + i <Y_anc> = <psi_a|psi_b> (not the conjugate)."""
    pins: list = []
    return _build("hyq_prim_overlap_hadamard_new", _cp(U_a, pins), _cp(U_b, pins), _mode(mode), _imag(imag_part))


def matrix_element_pauli(U_a, U_b, pauli, imag_part="real") -> OwnedCircuit:
    """Measure Z_anc prod_{q in supp P} Z_q: Re / Im <psi_a|P|psi_b>."""
    pins: list = []
    a = _cp(U_a, pins)
    x, z = _xz(int(a.contents.nqubits), pauli)
    return _build("hyq_prim_matrix_element_pauli_new", a, _cp(U_b, pins), x, z, _imag(imag_part))


def swap_test(U_a, U_b) -> OwnedCircuit:
    pins: list = []
    return _build("hyq_prim_swap_test_new", _cp(U_a, pins), _cp(U_b, pins))


def destructive_swap(U_a, U_b) -> OwnedCircuit:
    pins: list = []
    return _build("hyq_prim_destructive_swap_new", _cp(U_a, pins), _cp(U_b, pins))


def destructive_swap_parity(n: int, counts: Dict[int, int]) -> Tuple[float, float]:
    """(mean, var_mean) of (-1)^popcount(a & b) from a 2n-qubit histogram."""
    _require()
    nn = _abi.check_int("n", n, 1, 31)
    ks = sorted(counts)
    if not ks:
        raise ValueError("empty histogram")
    keys = [_abi.check_int("bitstring", k, 0, (1 << (2 * nn)) - 1) for k in ks]
    cs = [_abi.check_int("count", counts[k], 0, U64) for k in ks]
    m, v = c_double(), c_double()
    rc = lib.hyq_prim_destructive_swap_parity(nn, len(keys), (c_uint64 * len(keys))(*keys), (c_uint64 * len(cs))(*cs),
                                              byref(m), byref(v))
    if rc < 0:
        raise HyqError(rc, "hyq_prim_destructive_swap_parity: %s" % _RC_TEXT.get(rc, "status %d" % rc))
    return m.value, v.value


def multicopy_swap(U_a, U_b, n_copies: int = 2) -> OwnedCircuit:
    pins: list = []
    return _build("hyq_prim_multicopy_swap_new", _cp(U_a, pins), _cp(U_b, pins), _abi.check_int("n_copies", n_copies, 1, 62))


def helstrom_classifier(U_plus, U_minus, U_test, n_copies: int = 1, weight_plus: float = 0.5) -> OwnedCircuit:
    """<Z_A Z_L> = w+ |<psi+|psi~>|^(2 n_c) - (1 - w+) |<psi-|psi~>|^(2 n_c); A, L = the last two qubits."""
    pins: list = []
    w = _abi.check_float("weight_plus", weight_plus)
    if not 0.0 <= w <= 1.0:
        raise ValueError("weight_plus must be in [0, 1]")
    return _build("hyq_prim_helstrom_classifier_new", _cp(U_plus, pins), _cp(U_minus, pins), _cp(U_test, pins),
                  _abi.check_int("n_copies", n_copies, 1, 62), w)


# ------------------------------------------------------------------ evaluators
def _eval(fn: str, ptrs: list, extra_mid: tuple, theta, nparams: int, backend: Backend, shots: int, fold: int,
          request_id: int, use_averages: bool = True) -> PrimValue:
    _require()
    if not isinstance(backend, Backend):
        raise TypeError("backend must be a hyq Backend, got %r" % type(backend).__name__)
    th = list(theta) if theta is not None else []
    if len(th) != nparams:
        raise ValueError("theta needs exactly %d values (operand parameters concatenated), got %d" % (nparams, len(th)))
    vals = [_abi.check_float("theta", v) for v in th]
    if not all(math.isfinite(v) for v in vals):
        raise ValueError("theta values must be finite")
    arr = _abi.doubles(vals) if th else None
    o = HyqPrimEvalOptions()
    lib.hyq_prim_eval_options_init(byref(o))
    o.shots = _abi.check_int("shots", shots, 0, U64)
    f = _abi.check_int("fold", fold, 1, 2 ** 31 - 1)
    if f % 2 == 0:
        raise ValueError("fold must be odd")
    if not isinstance(use_averages, bool):
        raise TypeError("use_averages must be a bool, got %r" % type(use_averages).__name__)
    o.fold, o.use_averages = f, 1 if use_averages else 0
    o.request_id = _abi.check_int("request_id", request_id, 0, U64)
    v = HyqPrimValue()
    rc = getattr(lib, fn)(*ptrs, *extra_mid, ctypes.cast(arr, _PD) if arr is not None else None, backend.ptr, byref(o), byref(v))
    if rc < 0:
        raise HyqError(rc, "%s: %s | backend: %s" % (fn, _RC_TEXT.get(rc, "status %d" % rc), backend.error()))
    return PrimValue(complex(v.re, v.im), float(v.var_re), float(v.var_im), int(v.flags), Cost.from_c(v.cost))


def _np(*ps) -> int:
    return sum(int(p.contents.nparams) for p in ps)


def eval_hadamard_unitary(prep, U, backend: Backend, *, theta=None, shots: int = 0, fold: int = 1,
                          request_id: int = 0) -> PrimValue:
    """<psi|U|psi> in one request (body shared by the X / Y ancilla tails)."""
    pins: list = []
    a, b = _cp(prep, pins), _cp(U, pins)
    return _eval("hyq_prim_eval_hadamard_unitary", [a, b], (), theta, _np(a, b), backend, shots, fold, request_id)


def eval_overlap(U_a, U_b, backend: Backend, *, mode="ctrl_both", theta=None, shots: int = 0, fold: int = 1,
                 request_id: int = 0) -> PrimValue:
    pins: list = []
    a, b = _cp(U_a, pins), _cp(U_b, pins)
    return _eval("hyq_prim_eval_overlap", [a, b], (_mode(mode),), theta, _np(a, b), backend, shots, fold, request_id)


def eval_matrix_element(U_a, U_b, O: Observable, backend: Backend, *, theta=None, shots: int = 0, fold: int = 1,
                        request_id: int = 0) -> PrimValue:
    """<psi_a|O|psi_b> for a Pauli-sum Observable (2 items per qubit-wise-commuting group)."""
    if not isinstance(O, Observable):
        raise TypeError("O must be a hyq Observable, got %r" % type(O).__name__)
    pins: list = []
    a, b = _cp(U_a, pins), _cp(U_b, pins)
    lim = (1 << int(a.contents.nqubits)) - 1
    for x, z, _ in O.terms:
        if (x | z) & ~lim:
            raise ValueError("observable acts on a qubit >= nqubits = %d" % int(a.contents.nqubits))
    return _eval("hyq_prim_eval_matrix_element", [a, b], (O.ptr,), theta, _np(a, b), backend, shots, fold, request_id)


def eval_swap_test(U_a, U_b, backend: Backend, *, theta=None, shots: int = 0, fold: int = 1,
                   request_id: int = 0) -> PrimValue:
    pins: list = []
    a, b = _cp(U_a, pins), _cp(U_b, pins)
    return _eval("hyq_prim_eval_swap_test", [a, b], (), theta, _np(a, b), backend, shots, fold, request_id)


def eval_destructive_swap(U_a, U_b, backend: Backend, *, theta=None, shots: int = 0, fold: int = 1,
                          use_averages: bool = True, request_id: int = 0) -> PrimValue:
    """COUNTS parity when shots > 0 and (n > 6 or not use_averages), else the 4^n-term diagonal observable (n <= 6)."""
    pins: list = []
    a, b = _cp(U_a, pins), _cp(U_b, pins)
    if shots == 0 and int(a.contents.nqubits) > 6:
        raise ValueError("shots = 0 uses the 4^n-term observable: n <= 6 only (got n = %d)" % int(a.contents.nqubits))
    return _eval("hyq_prim_eval_destructive_swap", [a, b], (), theta, _np(a, b), backend, shots, fold, request_id,
                 use_averages)


def eval_multicopy_swap(U_a, U_b, backend: Backend, *, n_copies: int = 2, theta=None, shots: int = 0, fold: int = 1,
                        request_id: int = 0) -> PrimValue:
    pins: list = []
    a, b = _cp(U_a, pins), _cp(U_b, pins)
    return _eval("hyq_prim_eval_multicopy_swap", [a, b], (_abi.check_int("n_copies", n_copies, 1, 62),), theta,
                 _np(a, b), backend, shots, fold, request_id)


def eval_helstrom(U_plus, U_minus, U_test, backend: Backend, *, n_copies: int = 1, weight_plus: float = 0.5,
                  theta=None, shots: int = 0, fold: int = 1, request_id: int = 0) -> PrimValue:
    pins: list = []
    a, b, c = _cp(U_plus, pins), _cp(U_minus, pins), _cp(U_test, pins)
    w = _abi.check_float("weight_plus", weight_plus)
    if not 0.0 <= w <= 1.0:
        raise ValueError("weight_plus must be in [0, 1]")
    # the C signature places (n_copies, weight_plus) between the circuits and theta
    return _eval("hyq_prim_eval_helstrom", [a, b, c], (_abi.check_int("n_copies", n_copies, 1, 62), w), theta,
                 _np(a, b, c), backend, shots, fold, request_id)


__all__ = ["HYQ_OVERLAP_CTRL_BOTH", "HYQ_OVERLAP_CTRL_UDAG_U", "HYQ_PRIM_BODY_ONLY", "HYQ_PRIM_IMAG", "HYQ_PRIM_REAL",
           "OwnedCircuit", "PrimValue", "adjoint", "controlled", "destructive_swap", "destructive_swap_parity",
           "eval_destructive_swap", "eval_hadamard_unitary", "eval_helstrom", "eval_matrix_element",
           "eval_multicopy_swap", "eval_overlap", "eval_swap_test", "hadamard_pauli", "hadamard_pauli_rot",
           "hadamard_unitary", "helstrom_classifier", "matrix_element_pauli", "multicopy_swap", "overlap_hadamard",
           "swap_test"]
