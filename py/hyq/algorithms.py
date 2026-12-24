"""Problem builders (Circuit, Observable, Csr), optimizer and algorithm handles, and the two drive loops.

`run()` calls C `hyq_run`; `run_python_loop()` steps the same vtables from Python and reproduces hyq_run's status
codes: abi check, budget validation, quote validation, pre-request and post-run budget checks, reply checks, uint64
cost overflow. Every array handed to C is pinned on the owning Python object and length-checked first, because the
C entry points take no separate lengths.
"""
from __future__ import annotations

import ctypes
import hashlib
import math
import struct
from ctypes import POINTER, byref, c_double, c_int32, c_size_t
from typing import Iterable, List, Optional, Sequence, Tuple, Union

from . import _abi
from .backends import Backend, Handle, _fill
from .draw import CircuitSnapshot
from .report import Cost, HyqError, Report

lib = _abi.lib
U64 = (1 << 64) - 1
AngleSpec = Union[float, int, Tuple[int, float, float]]

#: (qubit operands, angle operands) of each gate in the ABI enum; PAULI_ROT takes its qubits from the x / z masks
ARITY = {"H": (1, 0), "X": (1, 0), "Y": (1, 0), "Z": (1, 0), "S": (1, 0), "SDG": (1, 0), "SX": (1, 0),
         "RX": (1, 1), "RY": (1, 1), "RZ": (1, 1), "PRX": (1, 2), "U3": (1, 3),
         "CX": (2, 0), "CZ": (2, 0), "ECR": (2, 0), "SWAP": (2, 0), "RZZ": (2, 1), "PAULI_ROT": (0, 1)}


# ================================================================== builders
def _angle(a: AngleSpec) -> _abi.HyqAngle:
    """int or float -> constant angle; (param, scale, shift) -> scale * theta[param] + shift."""
    if isinstance(a, tuple):
        if len(a) != 3:
            raise ValueError("parametrized angle must be (param, scale, shift)")
        p, scale, shift = a
        return _abi.HyqAngle(_abi.check_int("param", p, 0, 2 ** 31 - 1), 0, _abi.check_float("scale", scale),
                             _abi.check_float("shift", shift))
    return _abi.HyqAngle(-1, 0, 0.0, _abi.check_float("angle", a))


def param(index: int, scale: float = 1.0, shift: float = 0.0) -> Tuple[int, float, float]:
    """Angle spec bound to theta[index]."""
    return (_abi.check_int("param", index, 0, 2 ** 31 - 1), float(scale), float(shift))


class Circuit:
    """Mutable gate list; `.ptr` freezes it into a pinned `hyq_circuit` whose id is a content hash (63-bit, != 0).

    Gate methods follow the ABI arity exactly: c.h(0), c.ry(0, theta), c.u3(0, a, b, c), c.cx(0, 1), c.rzz(0, 1, t),
    c.pauli_rot(t, x=mask, z=mask). Qubits come first, then angles; integers in angle position are angles."""

    def __init__(self, nqubits: int, nparams: int = 0):
        self.nqubits = _abi.check_int("nqubits", nqubits, 1, 62)
        self.nparams = _abi.check_int("nparams", nparams, 0, 2 ** 31 - 1)
        self._ops: List[_abi.HyqOp] = []
        self._frozen = None

    def add(self, gate: Union[int, str], q0: int = -1, q1: int = -1, angles: Sequence[AngleSpec] = (),
            x: int = 0, z: int = 0) -> "Circuit":
        if self._frozen is not None:
            raise ValueError("Circuit is frozen once handed to C (its id is a content hash)")
        g = _abi.GATES.index(gate.upper()) if isinstance(gate, str) else _abi.check_int("gate", gate, 0, 17)
        if len(angles) > 3:
            raise ValueError("at most 3 angles per op")
        op = _abi.HyqOp(gate=g, x=_abi.check_int("x", x, 0, U64), z=_abi.check_int("z", z, 0, U64))
        op.q[0] = _abi.check_int("q0", q0, -2 ** 31, 2 ** 31 - 1)
        op.q[1] = _abi.check_int("q1", q1, -2 ** 31, 2 ** 31 - 1)
        for i in range(3):  # unused slots are constant 0 (param = -1), never theta[0]
            op.a[i] = _angle(angles[i]) if i < len(angles) else _abi.HyqAngle(-1, 0, 0.0, 0.0)
        self._ops.append(op)
        return self

    def __getattr__(self, name: str):
        up = name.upper()
        if up not in ARITY:
            raise AttributeError(name)
        nq, na = ARITY[up]

        def gate(*args, **kw):
            if len(args) != nq + na:
                raise TypeError("%s takes %d qubit(s) and %d angle(s), got %d positional arguments"
                                % (name, nq, na, len(args)))
            qs = list(args[:nq])
            if up == "PAULI_ROT":
                if set(kw) - {"x", "z"} or not (kw.get("x", 0) | kw.get("z", 0)):
                    raise ValueError("pauli_rot needs a non-zero x and/or z mask")
                m = kw.get("x", 0) | kw.get("z", 0)
                qs = [(m & -m).bit_length() - 1]  # lowest acted-on qubit, for display only
            elif kw:
                raise TypeError("%s takes no keyword arguments" % name)
            return self.add(up, qs[0] if qs else -1, qs[1] if len(qs) > 1 else -1, list(args[nq:]), **kw)

        return gate

    @property
    def nops(self) -> int:
        return len(self._ops)

    def _content_id(self) -> int:
        """The id `.ptr` assigns (63-bit content hash, != 0), computed without freezing the circuit."""
        ops = (_abi.HyqOp * max(1, len(self._ops)))(*self._ops)
        h = hashlib.blake2b(struct.pack("<ii", self.nqubits, self.nparams), digest_size=8)
        h.update(bytes(ops)[:ctypes.sizeof(_abi.HyqOp) * len(self._ops)])
        return (int.from_bytes(h.digest(), "little") & ((1 << 63) - 1)) or 1

    @property
    def ptr(self):
        if self._frozen is None:
            ops = (_abi.HyqOp * max(1, len(self._ops)))(*self._ops)
            cid = self._content_id()
            c = _abi.HyqCircuit(id=cid, nqubits=self.nqubits, nparams=self.nparams, nops=len(self._ops),
                                ops=ctypes.cast(ops, POINTER(_abi.HyqOp)))
            self._frozen = (ops, c, ctypes.pointer(c))
        return self._frozen[2]

    @property
    def id(self) -> int:
        return int(self.ptr.contents.id)

    def snapshot(self, theta: Optional[Sequence[float]] = None, tail: Optional["Circuit"] = None) -> CircuitSnapshot:
        """Immutable deep copy (does not freeze this circuit); `theta` must have exactly nparams values."""
        return CircuitSnapshot.from_circuit(self, theta=theta, tail=tail)

    def draw(self, output: str = "auto", theta: Optional[Sequence[float]] = None, tail: Optional["Circuit"] = None,
             **kw):
        """See hyq.draw.draw: 'text', 'svg', 'mpl' or 'auto'."""
        return self.snapshot(theta, tail).draw(output, **kw)

    def _repr_svg_(self) -> str:
        return self.snapshot()._repr_svg_()


def pauli_label(label: str) -> Tuple[int, int]:
    """Qiskit order: label[-1 - q] acts on qubit q. Returns (x, z) bitmasks."""
    x = z = 0
    for q, ch in enumerate(reversed(label.upper())):
        if ch not in "IXYZ":
            raise ValueError("bad Pauli letter %r" % ch)
        if ch in "XY":
            x |= 1 << q
        if ch in "ZY":
            z |= 1 << q
    return x, z


class Observable:
    """Real-weighted Pauli sum. Terms: (label, coeff) with Qiskit-order labels, or (x, z, coeff) bitmasks."""

    def __init__(self, terms: Iterable):
        out = []
        for t in terms:
            if len(t) == 2:
                x, z = pauli_label(t[0])
                out.append((x, z, _abi.check_float("coeff", t[1])))
            else:
                out.append((_abi.check_int("x", t[0], 0, U64), _abi.check_int("z", t[1], 0, U64),
                            _abi.check_float("coeff", t[2])))
        if not out:
            raise ValueError("Observable needs at least one term")
        self.terms = out
        self._arr = (_abi.HyqPauli * len(out))(*[_abi.HyqPauli(x, z, c) for x, z, c in out])
        self._obs = _abi.HyqObservable(len(out), ctypes.cast(self._arr, POINTER(_abi.HyqPauli)))
        self.ptr = ctypes.pointer(self._obs)


class Csr:
    """Real CSR matrix (size_t row_ptr, int32 col_ind) with pinned arrays; structure validated before C sees it."""

    def __init__(self, nrows: int, ncols: int, row_ptr: Sequence[int], col_ind: Sequence[int],
                 values: Sequence[float]):
        nr = _abi.check_int("nrows", nrows, 1, 2 ** 31 - 1)
        nc = _abi.check_int("ncols", ncols, 1, 2 ** 31 - 1)
        rp = [_abi.check_int("row_ptr[%d]" % i, v, 0, U64) for i, v in enumerate(row_ptr)]
        ci = [_abi.check_int("col_ind[%d]" % i, v, 0, nc - 1) for i, v in enumerate(col_ind)]
        if len(rp) != nr + 1 or rp[0] != 0 or any(rp[i] > rp[i + 1] for i in range(nr)):
            raise ValueError("row_ptr must have nrows + 1 non-decreasing entries starting at 0")
        if len(ci) != len(values) or rp[-1] != len(values):
            raise ValueError("col_ind / values must have row_ptr[nrows] = %d entries" % rp[-1])
        self.nrows, self.ncols = nr, nc
        self._rp = (c_size_t * len(rp))(*rp)
        self._ci = (c_int32 * max(1, len(ci)))(*ci)
        self._v = _abi.doubles([_abi.check_float("values", v) for v in values])
        self._csr = _abi.HyqCsr(nr, nc, ctypes.cast(self._rp, POINTER(c_size_t)),
                                ctypes.cast(self._ci, POINTER(c_int32)), ctypes.cast(self._v, POINTER(c_double)))
        self.ptr = ctypes.pointer(self._csr)

    @classmethod
    def from_dense(cls, rows: Sequence[Sequence[float]]) -> "Csr":
        rp, ci, v = [0], [], []
        for r in rows:
            if len(r) != len(rows[0]):
                raise ValueError("dense matrix must be rectangular")
            for j, a in enumerate(r):
                if a != 0.0:
                    ci.append(j)
                    v.append(float(a))
            rp.append(len(v))
        return cls(len(rows), len(rows[0]) if rows else 0, rp, ci, v)


# ================================================================== optimizers
class HyqOpt(Handle):
    """Owns one `hyq_opt *` (ask/tell/best usable from Python too)."""

    _kind = ""
    _opts_type = None

    def __init__(self, x0: Sequence[float], **options):
        self.n = len(x0)
        self._opts = _fill(self._opts_type(), getattr(lib, "hyq_%s_options_init" % self._kind), options,
                           type(self).__name__)
        self._x0 = _abi.doubles([_abi.check_float("x0", v) for v in x0])
        self._last_np: Optional[int] = None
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

    def ask(self) -> Tuple[int, List[List[float]]]:
        """Returns (status, batch of points); status HYQ_DONE (0) means nothing to evaluate."""
        o = self.ptr.contents
        m, pts = c_size_t(0), POINTER(c_double)()
        rc = o.ask(o.self, byref(m), byref(pts))
        if rc < 0:
            raise HyqError(rc, self.error())
        k = int(m.value)
        self._last_np = k if rc == _abi.HYQ_NEED_DATA else None
        flat = pts[:k * self.n] if k else []
        return rc, [list(flat[i * self.n:(i + 1) * self.n]) for i in range(k)]

    def tell(self, values: Sequence[float], variances: Optional[Sequence[float]] = None) -> int:
        """`values` (and `variances`) must have exactly as many entries as the last ask() returned points."""
        if self._last_np is None:
            raise ValueError("tell() without a pending ask()")
        if len(values) != self._last_np or (variances is not None and len(variances) != self._last_np):
            raise ValueError("tell() needs exactly %d values / variances (the last ask batch)" % self._last_np)
        o = self.ptr.contents
        v = _abi.doubles([_abi.check_float("values", x) for x in values])
        var = _abi.doubles([_abi.check_float("variances", x) for x in variances]) if variances is not None else None
        rc = o.tell(o.self, v, var)
        if rc < 0:
            raise HyqError(rc, self.error())
        self._last_np = None
        return rc

    def best(self) -> Tuple[List[float], float]:
        o = self.ptr.contents
        x, f = (c_double * max(1, self.n))(), c_double()
        rc = o.best(o.self, x, byref(f))
        if rc < 0:
            raise HyqError(rc, self.error())
        return list(x[:self.n]), f.value

    def _free(self, raw) -> None:
        raw.contents.destroy(raw.contents.self)


class SPSA(HyqOpt):
    _kind, _opts_type = "spsa", _abi.HyqSpsaOptions


class CMAES(HyqOpt):
    _kind, _opts_type = "cmaes", _abi.HyqCmaesOptions


class COBYLA(HyqOpt):
    _kind, _opts_type = "cobyla", _abi.HyqCobylaOptions


# ================================================================== algorithms
class Algorithm(Handle):
    """Owns one `hyq_alg *`; `_pins` keeps every borrowed input alive, `deps` (an optimizer) are borrow-counted."""

    def __init__(self, ptr, what: str, pins: tuple, deps: Sequence[Handle] = ()):
        self._pins = pins
        if not ptr:
            raise HyqError(_abi.HYQ_E_ARG, "%s rejected its arguments" % what)
        self._init_handle(ptr, what, deps)

    @property
    def ptr(self):
        self._check_usable()
        return self._raw

    def error(self) -> str:
        if self.closed or self._raw is None:
            return "%s is closed" % getattr(self, "_what", "algorithm")
        a = self._raw.contents
        return _abi.c_string(a.error(a.self))

    def report(self, cost: Optional[Cost] = None) -> Report:
        a = self.ptr.contents
        r = _abi.HyqReport()
        rc = a.report(a.self, byref(r))
        if rc < 0:
            raise HyqError(rc, self.error(), cost)
        vals = list(r.values[:r.nvalues]) if r.nvalues and r.values else []
        return Report(int(r.converged), int(r.flags), float(r.error), int(r.problem_size), int(r.quantum_size),
                      vals, cost if cost is not None else Cost())

    def _free(self, raw) -> None:
        raw.contents.destroy(raw.contents.self)


def _opts(T, kind: str, kw: dict):
    return _fill(T(), getattr(lib, "hyq_%s_options_init" % kind), kw, kind)


class VQE(Algorithm):
    def __init__(self, ansatz: Circuit, H: Observable, opt: HyqOpt, **options):
        o = _opts(_abi.HyqVqeOptions, "vqe", options)
        super().__init__(lib.hyq_vqe_new(ansatz.ptr, H.ptr, opt.ptr, byref(o)), "hyq_vqe_new", (ansatz, H, o), (opt,))
        self.opt = opt  # borrowed by C: closing it while this VQE lives is deferred (Handle)


class VQLS(Algorithm):
    def __init__(self, A: Csr, b: Sequence[float], **options):
        if len(b) != A.nrows:
            raise ValueError("VQLS: len(b) = %d must equal A.nrows = %d" % (len(b), A.nrows))
        o, bb = _opts(_abi.HyqVqlsOptions, "vqls", options), _abi.doubles([_abi.check_float("b", v) for v in b])
        super().__init__(lib.hyq_vqls_new(A.ptr, bb, byref(o)), "hyq_vqls_new", (A, bb, o))


class SKQD(Algorithm):
    def __init__(self, H: Observable, ref_prep: Circuit, symmetries: Sequence[Tuple[int, int]] = (), **options):
        o = _opts(_abi.HyqSkqdOptions, "skqd", options)
        rules = [_abi.HyqSymmetryRule(_abi.check_int("mask", m, 0, U64), _abi.check_int("popcount", p, 0, 64), 0)
                 for m, p in symmetries]
        sym = (_abi.HyqSymmetryRule * max(1, len(rules)))(*rules)
        o.nsymmetries = len(rules)
        o.symmetries = ctypes.cast(sym, POINTER(_abi.HyqSymmetryRule)) if rules else None
        super().__init__(lib.hyq_skqd_new(H.ptr, ref_prep.ptr, byref(o)), "hyq_skqd_new", (H, ref_prep, o, sym))


class RTQKLS(Algorithm):
    def __init__(self, A: Observable, b_prep: Circuit, **options):
        o = _opts(_abi.HyqRtqklsOptions, "rtqkls", options)
        super().__init__(lib.hyq_rtqkls_new(A.ptr, b_prep.ptr, byref(o)), "hyq_rtqkls_new", (A, b_prep, o))


class HHL(Algorithm):
    def __init__(self, A: Observable, b_prep: Circuit, **options):
        o = _opts(_abi.HyqHhlOptions, "hhl", options)
        super().__init__(lib.hyq_hhl_new(A.ptr, b_prep.ptr, byref(o)), "hyq_hhl_new", (A, b_prep, o))


class QKernel(Algorithm):
    """X: nsamples rows of feature_map.nparams features. y (optional): one label per row (nsamples).
    sample_weights (optional): one weight per training row (n_train, or nsamples when n_train = 0)."""

    def __init__(self, feature_map: Circuit, X: Sequence[Sequence[float]], y: Optional[Sequence[float]] = None,
                 sample_weights: Optional[Sequence[float]] = None, **options):
        o = _opts(_abi.HyqQkernelOptions, "qkernel", options)
        ns, nf = len(X), (len(X[0]) if X else 0)
        if ns == 0 or any(len(r) != nf for r in X):
            raise ValueError("X must be a non-empty rectangular list of rows")
        if nf != feature_map.nparams:
            raise ValueError("X has %d features but the feature map has %d parameters" % (nf, feature_map.nparams))
        if y is not None and len(y) != ns:
            raise ValueError("y needs one label per row (%d), got %d" % (ns, len(y)))
        ntr = int(o.n_train) or ns
        if sample_weights is not None and len(sample_weights) != ntr:
            raise ValueError("sample_weights needs one weight per training row (%d), got %d" % (ntr, len(sample_weights)))
        xs = _abi.doubles([_abi.check_float("X", v) for r in X for v in r])
        ys = _abi.doubles([_abi.check_float("y", v) for v in y]) if y is not None else None
        sw = _abi.doubles([_abi.check_float("sample_weights", v) for v in sample_weights]) \
            if sample_weights is not None else None
        if sw is not None:
            o.sample_weights = ctypes.cast(sw, POINTER(c_double))
        super().__init__(lib.hyq_qkernel_new(feature_map.ptr, xs, ns, nf, ys, byref(o)), "hyq_qkernel_new",
                         (feature_map, xs, ys, sw, o))


# ================================================================== QAOA (r016: additive include/hyq/qaoa.h)
HYQ_QAOA_MIXER_X = 1
HYQ_QAOA_MIXER_XY_RING = 2
HYQ_QAOA_MAX_DEPTH = 65536


class HyqQaoaOptions(ctypes.Structure):
    """hyq_qaoa_options (qaoa.h). Not one of the 30 frozen HYQ_ABI = 3 structs: its layout is checked at import
    against the struct_size the C init writes."""
    _fields_ = [("struct_size", c_size_t), ("depth_p", c_int32), ("mixer_kind", c_int32),
                ("init_bitstring", ctypes.c_uint64), ("shots_per_eval", ctypes.c_uint64),
                ("final_sample_shots", ctypes.c_uint64), ("seed", ctypes.c_uint64)]


lib.hyq_qaoa_options_init.restype, lib.hyq_qaoa_options_init.argtypes = None, [POINTER(HyqQaoaOptions)]
lib.hyq_qaoa_new.restype = POINTER(_abi.HyqAlg)
lib.hyq_qaoa_new.argtypes = [c_int32, POINTER(_abi.HyqObservable), POINTER(HyqQaoaOptions), POINTER(_abi.HyqOpt)]
lib.hyq_qaoa_eval_cost.restype = c_double
lib.hyq_qaoa_eval_cost.argtypes = [c_int32, POINTER(_abi.HyqObservable), ctypes.c_uint64]


def _qaoa_layout_check() -> None:
    o = HyqQaoaOptions()
    lib.hyq_qaoa_options_init(byref(o))
    if o.struct_size != ctypes.sizeof(HyqQaoaOptions):
        raise ImportError("hyq_qaoa_options: C sizeof %d != ctypes %d" % (o.struct_size, ctypes.sizeof(HyqQaoaOptions)))


_qaoa_layout_check()


def qaoa_eval_cost(nqubits: int, cost_H: Observable, bitstring: int) -> float:
    """Classical C(z) = sum_t c_t (-1)^popcount(z & z_t) of a diagonal cost Hamiltonian (hyq_qaoa_eval_cost)."""
    nq = _abi.check_int("nqubits", nqubits, 1, 62)
    if not isinstance(cost_H, Observable):
        raise TypeError("cost_H must be an Observable, got %r" % type(cost_H).__name__)
    z = _abi.check_int("bitstring", bitstring, 0, (1 << nq) - 1)
    v = lib.hyq_qaoa_eval_cost(nq, cost_H.ptr, z)
    if math.isnan(v):
        raise ValueError("cost_H is not a valid diagonal %d-qubit cost (x != 0, a z bit >= nqubits, or a non-finite "
                         "coefficient)" % nq)
    return v


class QAOA(Algorithm):
    """QAOA on a diagonal cost Hamiltonian (Z / ZZ / Z...Z terms only). The optimizer is borrowed and must ask
    2 * depth_p parameters: (gamma_0..gamma_{p-1}, beta_0..beta_{p-1}). Report values: [best expected cost,
    best sampled bitstring (-1.0 without final sampling), its cost (0.0 without), gamma..., beta...];
    `QAOA.unpack(report)` turns them into a dict."""

    def __init__(self, nqubits: int, cost_H: Observable, opt: HyqOpt, *, depth_p: int = 2,
                 mixer_kind: int = HYQ_QAOA_MIXER_X, init_bitstring: int = 0, shots_per_eval: int = 0,
                 final_sample_shots: int = 0, seed: int = 1):
        if not isinstance(cost_H, Observable):
            raise TypeError("cost_H must be an Observable, got %r" % type(cost_H).__name__)
        if not isinstance(opt, HyqOpt):
            raise TypeError("opt must be a HyqOpt (SPSA, CMAES, COBYLA), got %r" % type(opt).__name__)
        nq = _abi.check_int("nqubits", nqubits, 1, 62)
        p = _abi.check_int("depth_p", depth_p, 1, HYQ_QAOA_MAX_DEPTH)
        if opt.n != 2 * p:  # C cannot see the optimizer's dimension: a mismatch would over-read its point buffer
            raise ValueError("the optimizer has %d parameters; QAOA with depth_p = %d needs 2 * depth_p = %d" % (opt.n, p, 2 * p))
        o = HyqQaoaOptions()
        lib.hyq_qaoa_options_init(byref(o))
        o.depth_p = _abi.check_int("depth_p", depth_p, 1, HYQ_QAOA_MAX_DEPTH)
        o.mixer_kind = _abi.check_int("mixer_kind", mixer_kind, HYQ_QAOA_MIXER_X, HYQ_QAOA_MIXER_XY_RING)
        o.init_bitstring = _abi.check_int("init_bitstring", init_bitstring, 0, U64)
        o.shots_per_eval = _abi.check_int("shots_per_eval", shots_per_eval, 0, U64)
        o.final_sample_shots = _abi.check_int("final_sample_shots", final_sample_shots, 0, U64)
        o.seed = _abi.check_int("seed", seed, 0, U64)
        self.nqubits, self.depth_p = nq, int(o.depth_p)
        super().__init__(lib.hyq_qaoa_new(nq, cost_H.ptr, byref(o), opt.ptr), "hyq_qaoa_new", (cost_H, o), (opt,))
        self.opt = opt  # borrowed by C: closing it while this QAOA lives is deferred (Handle, Trap #38)

    def unpack(self, report: Report) -> dict:
        v, p = report.values, self.depth_p
        if len(v) != 3 + 2 * p:
            raise ValueError("report has %d values, expected %d for depth_p = %d" % (len(v), 3 + 2 * p, p))
        sampled = v[1] >= 0.0
        return {"best_expected_cost": v[0], "best_bitstring": int(v[1]) if sampled else None,
                "best_sampled_cost": v[2] if sampled else None, "gamma": list(v[3:3 + p]), "beta": list(v[3 + p:])}


# ================================================================== drive loops
_BUDGET_KEYS = {"max_circuits", "max_shots", "max_seconds"}


def _budget(b) -> Optional[_abi.HyqBudget]:
    """None (unlimited), a HyqBudget (passed through unchanged, as hyq_run would see it), or a dict whose keys must be
    max_circuits / max_shots (integers >= 0) and max_seconds (finite >= 0); 0 means unlimited for each."""
    if b is None or isinstance(b, _abi.HyqBudget):
        return b
    if not isinstance(b, dict):
        raise TypeError("budget must be None, a dict, or HyqBudget")
    unknown = set(b) - _BUDGET_KEYS
    if unknown:
        raise ValueError("unknown budget key(s) %s (valid: %s)" % (sorted(unknown), sorted(_BUDGET_KEYS)))
    sec = _abi.check_float("max_seconds", b.get("max_seconds", 0.0))
    if not (math.isfinite(sec) and sec >= 0.0):
        raise ValueError("max_seconds must be finite and >= 0")
    return _abi.HyqBudget(_abi.check_int("max_circuits", b.get("max_circuits", 0), 0, U64),
                          _abi.check_int("max_shots", b.get("max_shots", 0), 0, U64), sec)


def _fail(rc: int, alg: Algorithm, backend: Backend, cost: Cost):
    parts = [t for t in (backend.error(), alg.error()) if t and not t.endswith("no error")]
    raise HyqError(rc, " | ".join(parts) or "no error text", cost)


def run(alg: Algorithm, backend: Backend, budget=None) -> Report:
    """C `hyq_run` to completion, then the algorithm's report. Raises HyqError (with .rc and .cost) on rc < 0."""
    b = _budget(budget)
    total = _abi.HyqCost()
    rc = lib.hyq_run(alg.ptr, backend.ptr, byref(b) if b is not None else None, byref(total))
    cost = Cost.from_c(total)
    if rc < 0:
        _fail(rc, alg, backend, cost)
    return alg.report(cost)


def run_python_loop(alg: Algorithm, backend: Backend, budget=None) -> Report:
    """Python mirror of hyq_run (same status codes):
    abi != HYQ_ABI or budget.max_seconds < 0 / NaN -> E_ARG; per request: next -> backend quote if present (even
    without a budget; seconds must be finite >= 0, else E_BACKEND) -> [budget] pre-request check (E_BUDGET) -> run -> reply id / count / seconds checks
    (E_BACKEND) -> uint64 accumulation (overflow E_BACKEND) -> [budget] post-run check of the totals (E_BUDGET) -> feed."""
    b = _budget(budget)
    tot = [0, 0, 0, 0.0]

    def cost() -> Cost:
        return Cost(tot[0], tot[1], tot[2], tot[3])

    a, be = alg.ptr.contents, backend.ptr.contents
    if a.abi != _abi.HYQ_ABI or be.abi != _abi.HYQ_ABI:
        raise HyqError(_abi.HYQ_E_ARG, "vtable abi mismatch (alg %d, backend %d, need %d)"
                       % (a.abi, be.abi, _abi.HYQ_ABI), cost())
    if b is not None and not b.max_seconds >= 0.0:
        raise HyqError(_abi.HYQ_E_ARG, "budget.max_seconds must be >= 0", cost())

    def over(c, s, sec) -> bool:
        return bool((b.max_circuits and c > b.max_circuits) or (b.max_shots and s > b.max_shots)
                    or (b.max_seconds > 0.0 and sec > b.max_seconds))

    while True:
        req = POINTER(_abi.HyqRequest)()
        rc = a.next(a.self, byref(req))
        if rc < 0:
            _fail(rc, alg, backend, cost())
        if rc == _abi.HYQ_DONE:
            break
        if rc != _abi.HYQ_NEED_DATA or not req:
            raise HyqError(_abi.HYQ_E_ARG, "alg->next returned %d without a request" % rc, cost())
        r = req.contents
        q = _abi.HyqCost()
        if be.quote:  # hyq_run asks for the quote even without a budget
            qrc = be.quote(be.self, req, byref(q))
            if qrc < 0:
                _fail(qrc, alg, backend, cost())
            if not (math.isfinite(q.seconds) and q.seconds >= 0.0):
                raise HyqError(_abi.HYQ_E_BACKEND, "quote seconds must be finite and >= 0", cost())
        if b is not None:
            if not be.quote:
                q.circuits = r.nitems
                shots = sum(int(r.items[i].shots) for i in range(r.nitems))
                if shots > U64:
                    raise HyqError(_abi.HYQ_E_BUDGET, "shot quote overflows uint64", cost())
                q.shots = shots
            if over(tot[0] + q.circuits, tot[1] + q.shots, tot[3] + q.seconds):
                raise HyqError(_abi.HYQ_E_BUDGET, "next request would exceed the budget", cost())
        rc, rep = backend.run_raw(req)
        if rc < 0:
            _fail(rc, alg, backend, cost())
        if not rep or rep.contents.request_id != r.id or rep.contents.nitems != r.nitems:
            raise HyqError(_abi.HYQ_E_BACKEND, "reply does not match request %d" % r.id, cost())
        c = rep.contents.cost
        if not (math.isfinite(c.seconds) and c.seconds >= 0.0):
            raise HyqError(_abi.HYQ_E_BACKEND, "reply cost.seconds must be finite and >= 0", cost())
        n0, n1, n2 = tot[0] + c.circuits, tot[1] + c.shots, tot[2] + c.two_qubit_gates
        if max(n0, n1, n2) > U64:
            raise HyqError(_abi.HYQ_E_BACKEND, "cost counter overflows uint64", cost())
        tot[0], tot[1], tot[2], tot[3] = n0, n1, n2, tot[3] + c.seconds
        if b is not None and over(tot[0], tot[1], tot[3]):
            raise HyqError(_abi.HYQ_E_BUDGET, "reported cost exceeds the budget", cost())
        rc = a.feed(a.self, rep)
        if rc < 0:
            _fail(rc, alg, backend, cost())
    return alg.report(cost())
