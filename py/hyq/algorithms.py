"""Problem builders (Circuit, Observable, Csr), optimizer and algorithm handles, and the two drive loops.

`run()` calls C `hyq_run`; `run_python_loop()` steps the same vtables from Python (next -> quote/budget -> backend.run
-> feed) and must agree with `run()` bit for bit. Every array handed to C is pinned on the owning Python object.
"""
from __future__ import annotations

import ctypes
import hashlib
import math
import struct
from ctypes import POINTER, byref, c_double, c_int32, c_size_t, c_uint64
from typing import Iterable, List, Optional, Sequence, Tuple, Union

from . import _abi
from .backends import Backend, _fill
from .report import Cost, HyqError, Report

lib = _abi.lib
U64 = (1 << 64) - 1
AngleSpec = Union[float, int, Tuple[int, float, float]]


# ================================================================== builders
def _angle(a: AngleSpec) -> _abi.HyqAngle:
    """float -> constant angle; (param, scale, shift) -> scale * theta[param] + shift."""
    if isinstance(a, tuple):
        p, scale, shift = a
        return _abi.HyqAngle(int(p), 0, float(scale), float(shift))
    return _abi.HyqAngle(-1, 0, 0.0, float(a))


def param(index: int, scale: float = 1.0, shift: float = 0.0) -> Tuple[int, float, float]:
    """Angle spec bound to theta[index]."""
    return (int(index), float(scale), float(shift))


class Circuit:
    """Mutable gate list; `.ptr` freezes it into a pinned `hyq_circuit` whose id is a content hash (63-bit, != 0)."""

    def __init__(self, nqubits: int, nparams: int = 0):
        self.nqubits, self.nparams = int(nqubits), int(nparams)
        self._ops: List[_abi.HyqOp] = []
        self._frozen = None

    def add(self, gate: Union[int, str], q0: int, q1: int = -1, angles: Sequence[AngleSpec] = (),
            x: int = 0, z: int = 0) -> "Circuit":
        if self._frozen is not None:
            raise ValueError("Circuit is frozen once handed to C (its id is a content hash)")
        g = _abi.GATES.index(gate) if isinstance(gate, str) else int(gate)
        if len(angles) > 3:
            raise ValueError("at most 3 angles per op")
        op = _abi.HyqOp(gate=g, x=int(x), z=int(z))
        op.q[0], op.q[1] = int(q0), int(q1)
        for i, a in enumerate(angles):
            op.a[i] = _angle(a)
        self._ops.append(op)
        return self

    def __getattr__(self, name: str):  # c.h(0), c.cx(0, 1), c.ry(0, param(0)), c.rzz(0, 1, 0.3), ...
        up = name.upper()
        if up in _abi.GATES:
            def gate(*qs_and_angles, **kw):
                qs = [v for v in qs_and_angles if isinstance(v, int) and not isinstance(v, bool)]
                angs = list(qs_and_angles[len(qs):])
                return self.add(up, qs[0], qs[1] if len(qs) > 1 else -1, angs, **kw)
            return gate
        raise AttributeError(name)

    @property
    def nops(self) -> int:
        return len(self._ops)

    @property
    def ptr(self):
        if self._frozen is None:
            ops = (_abi.HyqOp * max(1, len(self._ops)))(*self._ops)
            h = hashlib.blake2b(struct.pack("<ii", self.nqubits, self.nparams), digest_size=8)
            h.update(bytes(ops)[:ctypes.sizeof(_abi.HyqOp) * len(self._ops)])
            cid = (int.from_bytes(h.digest(), "little") & ((1 << 63) - 1)) or 1
            c = _abi.HyqCircuit(id=cid, nqubits=self.nqubits, nparams=self.nparams, nops=len(self._ops),
                                ops=ctypes.cast(ops, POINTER(_abi.HyqOp)))
            self._frozen = (ops, c, ctypes.pointer(c))
        return self._frozen[2]

    @property
    def id(self) -> int:
        return int(self.ptr.contents.id)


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
                out.append((x, z, float(t[1])))
            else:
                out.append((int(t[0]), int(t[1]), float(t[2])))
        if not out:
            raise ValueError("Observable needs at least one term")
        self.terms = out
        self._arr = (_abi.HyqPauli * len(out))(*[_abi.HyqPauli(x, z, c) for x, z, c in out])
        self._obs = _abi.HyqObservable(len(out), ctypes.cast(self._arr, POINTER(_abi.HyqPauli)))
        self.ptr = ctypes.pointer(self._obs)


class Csr:
    """Real CSR matrix (size_t row_ptr, int32 col_ind) with pinned arrays."""

    def __init__(self, nrows: int, ncols: int, row_ptr: Sequence[int], col_ind: Sequence[int],
                 values: Sequence[float]):
        if len(row_ptr) != nrows + 1 or len(col_ind) != len(values) or row_ptr[-1] != len(values):
            raise ValueError("inconsistent CSR arrays")
        self.nrows, self.ncols = int(nrows), int(ncols)
        self._rp = (c_size_t * len(row_ptr))(*row_ptr)
        self._ci = (c_int32 * max(1, len(col_ind)))(*col_ind)
        self._v = _abi.doubles(values)
        self._csr = _abi.HyqCsr(self.nrows, self.ncols, ctypes.cast(self._rp, POINTER(c_size_t)),
                                ctypes.cast(self._ci, POINTER(c_int32)), ctypes.cast(self._v, POINTER(c_double)))
        self.ptr = ctypes.pointer(self._csr)

    @classmethod
    def from_dense(cls, rows: Sequence[Sequence[float]]) -> "Csr":
        rp, ci, v = [0], [], []
        for r in rows:
            for j, a in enumerate(r):
                if a != 0.0:
                    ci.append(j)
                    v.append(float(a))
            rp.append(len(v))
        return cls(len(rows), len(rows[0]) if rows else 0, rp, ci, v)


# ================================================================== optimizers
class HyqOpt:
    """Owns one `hyq_opt *` (ask/tell/best usable from Python too)."""

    _kind = ""
    _opts_type = None

    def __init__(self, x0: Sequence[float], **options):
        self.n = len(x0)
        self._opts = _fill(self._opts_type(), getattr(lib, "hyq_%s_options_init" % self._kind), options,
                           type(self).__name__)
        self._x0 = _abi.doubles(x0)
        self._ptr = getattr(lib, "hyq_%s_new" % self._kind)(self.n, self._x0, byref(self._opts))
        if not self._ptr:
            raise HyqError(_abi.HYQ_E_ARG, "hyq_%s_new rejected its arguments" % self._kind)

    @property
    def ptr(self):
        if self._ptr is None:
            raise ValueError("%s is closed" % type(self).__name__)
        return self._ptr

    def error(self) -> str:
        if self._ptr is None:
            return "closed"
        o = self._ptr.contents
        return _abi.c_string(o.error(o.self))

    def ask(self) -> Tuple[int, List[List[float]]]:
        """Returns (status, batch of points); status HYQ_DONE (0) means nothing to evaluate."""
        o = self.ptr.contents
        m, pts = c_size_t(0), POINTER(c_double)()
        rc = o.ask(o.self, byref(m), byref(pts))
        if rc < 0:
            raise HyqError(rc, self.error())
        k = int(m.value)
        flat = pts[:k * self.n] if k else []
        return rc, [list(flat[i * self.n:(i + 1) * self.n]) for i in range(k)]

    def tell(self, values: Sequence[float], variances: Optional[Sequence[float]] = None) -> int:
        o = self.ptr.contents
        v = _abi.doubles(values)
        var = _abi.doubles(variances) if variances is not None else None
        rc = o.tell(o.self, v, var)
        if rc < 0:
            raise HyqError(rc, self.error())
        return rc

    def best(self) -> Tuple[List[float], float]:
        o = self.ptr.contents
        x, f = (c_double * max(1, self.n))(), c_double()
        rc = o.best(o.self, x, byref(f))
        if rc < 0:
            raise HyqError(rc, self.error())
        return list(x[:self.n]), f.value

    def close(self) -> None:
        p, self._ptr = self._ptr, None
        if p:
            p.contents.destroy(p.contents.self)

    def __enter__(self):
        return self

    def __exit__(self, *exc) -> None:
        self.close()

    def __del__(self):
        try:
            self.close()
        except Exception:
            pass


class SPSA(HyqOpt):
    _kind, _opts_type = "spsa", _abi.HyqSpsaOptions


class CMAES(HyqOpt):
    _kind, _opts_type = "cmaes", _abi.HyqCmaesOptions


class COBYLA(HyqOpt):
    _kind, _opts_type = "cobyla", _abi.HyqCobylaOptions


# ================================================================== algorithms
class Algorithm:
    """Owns one `hyq_alg *`; `_pins` keeps every borrowed input (circuits, observables, arrays, optimizer) alive."""

    def __init__(self, ptr, what: str, pins: tuple):
        self._pins = pins
        if not ptr:
            raise HyqError(_abi.HYQ_E_ARG, "%s rejected its arguments" % what)
        self._ptr, self._what = ptr, what

    @property
    def ptr(self):
        if self._ptr is None:
            raise ValueError("%s is closed" % self._what)
        return self._ptr

    def error(self) -> str:
        if self._ptr is None:
            return "closed"
        a = self._ptr.contents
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

    def close(self) -> None:
        p, self._ptr = self._ptr, None
        if p:
            p.contents.destroy(p.contents.self)

    def __enter__(self):
        return self

    def __exit__(self, *exc) -> None:
        self.close()

    def __del__(self):
        try:
            self.close()
        except Exception:
            pass


def _opts(T, kind: str, kw: dict):
    return _fill(T(), getattr(lib, "hyq_%s_options_init" % kind), kw, kind)


class VQE(Algorithm):
    def __init__(self, ansatz: Circuit, H: Observable, opt: HyqOpt, **options):
        o = _opts(_abi.HyqVqeOptions, "vqe", options)
        super().__init__(lib.hyq_vqe_new(ansatz.ptr, H.ptr, opt.ptr, byref(o)), "hyq_vqe_new", (ansatz, H, opt, o))
        self.opt = opt  # borrowed by C: must outlive this object


class VQLS(Algorithm):
    def __init__(self, A: Csr, b: Sequence[float], **options):
        o, bb = _opts(_abi.HyqVqlsOptions, "vqls", options), _abi.doubles(b)
        super().__init__(lib.hyq_vqls_new(A.ptr, bb, byref(o)), "hyq_vqls_new", (A, bb, o))


class SKQD(Algorithm):
    def __init__(self, H: Observable, ref_prep: Circuit, symmetries: Sequence[Tuple[int, int]] = (), **options):
        o = _opts(_abi.HyqSkqdOptions, "skqd", options)
        sym = (_abi.HyqSymmetryRule * max(1, len(symmetries)))(
            *[_abi.HyqSymmetryRule(int(m), int(p), 0) for m, p in symmetries])
        o.nsymmetries = len(symmetries)
        o.symmetries = ctypes.cast(sym, POINTER(_abi.HyqSymmetryRule)) if symmetries else None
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
    def __init__(self, feature_map: Circuit, X: Sequence[Sequence[float]], y: Optional[Sequence[float]] = None,
                 sample_weights: Optional[Sequence[float]] = None, **options):
        o = _opts(_abi.HyqQkernelOptions, "qkernel", options)
        ns, nf = len(X), (len(X[0]) if X else 0)
        if any(len(r) != nf for r in X):
            raise ValueError("X must be rectangular")
        xs = _abi.doubles([v for r in X for v in r])
        ys = _abi.doubles(y) if y is not None else None
        sw = _abi.doubles(sample_weights) if sample_weights is not None else None
        if sw is not None:
            o.sample_weights = ctypes.cast(sw, POINTER(c_double))
        super().__init__(lib.hyq_qkernel_new(feature_map.ptr, xs, ns, nf, ys, byref(o)), "hyq_qkernel_new",
                         (feature_map, xs, ys, sw, o))


# ================================================================== drive loops
def _budget(b) -> Optional[_abi.HyqBudget]:
    if b is None or isinstance(b, _abi.HyqBudget):
        return b
    if isinstance(b, dict):
        return _abi.HyqBudget(int(b.get("max_circuits", 0)), int(b.get("max_shots", 0)),
                              float(b.get("max_seconds", 0.0)))
    raise TypeError("budget must be None, a dict, or HyqBudget")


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
    """Python mirror of hyq_run: next -> quote + pre-request budget check -> backend.run -> reply checks -> feed."""
    b = _budget(budget)
    a = alg.ptr.contents
    tot = [0, 0, 0, 0.0]

    def cost() -> Cost:
        return Cost(tot[0], tot[1], tot[2], tot[3])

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
        if b is not None:
            q = _abi.HyqCost()
            be = backend.ptr.contents
            if be.quote:
                qrc = be.quote(be.self, req, byref(q))
                if qrc < 0:
                    _fail(qrc, alg, backend, cost())
            else:
                q.circuits = r.nitems
                shots = sum(int(r.items[i].shots) for i in range(r.nitems))
                if shots > U64:
                    raise HyqError(_abi.HYQ_E_BUDGET, "shot quote overflows uint64", cost())
                q.shots = shots
            if ((b.max_circuits and tot[0] + q.circuits > b.max_circuits)
                    or (b.max_shots and tot[1] + q.shots > b.max_shots)
                    or (b.max_seconds > 0.0 and tot[3] + q.seconds > b.max_seconds)):
                raise HyqError(_abi.HYQ_E_BUDGET, "next request would exceed the budget", cost())
        rc, rep = backend.run_raw(req)
        if rc < 0:
            _fail(rc, alg, backend, cost())
        if not rep or rep.contents.request_id != r.id or rep.contents.nitems != r.nitems:
            raise HyqError(_abi.HYQ_E_BACKEND, "reply does not match request %d" % r.id, cost())
        c = rep.contents.cost
        if not (math.isfinite(c.seconds) and c.seconds >= 0.0):
            raise HyqError(_abi.HYQ_E_BACKEND, "reply cost.seconds must be finite and >= 0", cost())
        tot[0], tot[1], tot[2], tot[3] = tot[0] + c.circuits, tot[1] + c.shots, tot[2] + c.two_qubit_gates, \
            tot[3] + c.seconds
        if max(tot[0], tot[1], tot[2]) > U64:
            raise HyqError(_abi.HYQ_E_NUMERIC, "cost counter overflows uint64", cost())
        rc = a.feed(a.self, rep)
        if rc < 0:
            _fail(rc, alg, backend, cost())
    return alg.report(cost())
