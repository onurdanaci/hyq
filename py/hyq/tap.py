"""Zero-C-change circuit interception: `CircuitTap` (a pass-through backend) and `peek_circuits`.

The tap is a `PythonQpuBackend` that deep-copies (a sample of) the request items an algorithm sends, then forwards
the request unchanged to the inner backend and returns its reply bit-for-bit. It borrows `inner` like the C wrappers
do (closing `inner` or the optional `compiler` makes the tap unusable; their C destroy waits for the tap), forwards
the inner quote, and works with `hyq.run()`, `hyq.run_python_loop()`, and outside or inside `ZNE(...)`. Captured
items are compiled as they are captured, so `.circuits`, `.native` and `.results` stay readable after the tap, the
inner backend and the compiler are all closed.
"""
from __future__ import annotations

import random
from ctypes import POINTER, byref
from typing import Dict, List, Optional, Tuple

from . import _abi
from .backends import U64, Backend, Compiler, ItemResult, PythonQpuBackend, Request, forward_to
from .draw import CircuitSnapshot, NativeSnapshot
from .report import Cost, HyqError

SAMPLES = ("unique", "first", "random")


def _snap_item(req_id: int, it, idx: int, step: int) -> CircuitSnapshot:
    """Deep copy of one live hyq_item; theta is read only when nparams > 0 (parameter-free items may carry a dummy
    pointer), the tail only when non-NULL."""
    return CircuitSnapshot.from_hyq_circuit_ptr(
        it.circuit, theta=it.theta, tail_ptr=it.tail if it.tail else None, fold=int(it.fold), kind=int(it.kind),
        shots=int(it.shots), req_id=int(req_id), item_idx=idx, alg_step=step,
        label="step %d · req %d · item %d · fold %d" % (step, req_id, idx, int(it.fold)))


def _obs_terms(it) -> Optional[Tuple[Tuple[Tuple[int, int, float], ...], ...]]:
    if it.kind != _abi.HYQ_AVERAGES or not it.obs:
        return None
    out = []
    for j in range(int(it.nobs)):
        o = it.obs[j]
        out.append(tuple((int(o.terms[k].x), int(o.terms[k].z), float(o.terms[k].coeff)) for k in range(int(o.nterms))))
    return tuple(out)


def _copy_result(r: ItemResult) -> ItemResult:
    return ItemResult(r.status, r.flags, *(list(v) if v is not None else None
                                           for v in (r.mean, r.var, r.keys, r.counts, r.state)))


class CircuitTap(PythonQpuBackend):
    """Pass-through backend capturing up to `max_circuits` items.

    sample: 'unique' first item of each distinct (circuit_id, tail_id, fold); 'first' the first items in order;
    'random' a seed-deterministic uniform reservoir (Algorithm R) over the whole item stream.
    compiler: when given (borrowed), each captured item is compiled at the end of the request that captured it
    (random-reservoir items evicted within the same request are never compiled). A failed compile never fails the
    run: its `.native` entry is None and `.compile_errors` holds the message.
    """

    def __init__(self, inner: Backend, *, compiler: Optional[Compiler] = None, sample: str = "unique",
                 max_circuits: int = 8, seed: int = 42, include_qasm3: bool = False):
        if not isinstance(inner, Backend):
            raise TypeError("inner must be a hyq Backend")
        if sample not in SAMPLES:
            raise ValueError("sample must be one of %s, got %r" % (", ".join(SAMPLES), sample))
        if compiler is not None and not isinstance(compiler, Compiler):
            raise TypeError("compiler must be a hyq Compiler or None")
        if compiler is not None:
            compiler._check_usable()  # a closed compiler is refused here, not at first use
        if not isinstance(include_qasm3, bool):
            raise TypeError("include_qasm3 must be a bool")
        self._max = _abi.check_int("max_circuits", max_circuits, 1, 2 ** 31 - 1)
        self._rng = random.Random(_abi.check_int("seed", seed, 0, U64))
        self._sample, self._compiler, self._include_qasm3 = sample, compiler, include_qasm3
        self._inner = inner
        self._forward = forward_to(inner)
        self._caps: List[CircuitSnapshot] = []
        self._obs: List[Optional[tuple]] = []
        self._res: List[Optional[ItemResult]] = []
        self._tokens: List[Tuple[int, int]] = []
        self._captured_keys: set = set()
        self._hits: Dict[Tuple[int, Optional[int], int], int] = {}
        self._nat: List[Optional[NativeSnapshot]] = []
        self._compile_errors: Dict[int, str] = {}
        self.seen_items = self.seen_requests = 0
        deps = (inner,) if compiler is None else (inner, compiler)
        held = []
        try:  # Trap #38: borrow-count every dependency (validates each is usable)
            for d in deps:
                d._retain()
                held.append(d)
            super().__init__(self._execute, quote=self._quote_inner, name="CircuitTap")
        except BaseException:
            for d in held:
                d._release()
            raise
        self._deps = deps

    # ------------------------------------------------------------ backend plumbing
    def _quote_inner(self, req: Request) -> Cost:
        """Mirror the inner backend's quote, so budgets behave as without the tap."""
        b = self._inner.ptr.contents
        if not b.quote:
            return Cost(req.nitems, req.total_shots(), 0, 0.0)
        c = _abi.HyqCost()
        rc = b.quote(b.self, req.raw, byref(c))
        if rc < 0:
            raise HyqError(rc, self._inner.error())
        return Cost.from_c(c)

    def _execute(self, req: Request):
        self.seen_requests += 1
        step = self.seen_requests
        pending = []
        for i in range(req.nitems):  # capture while the request's pointers are valid
            slot = self._observe(req, i, step)
            if slot is not None:
                pending.append((slot, i))
        results, cost = self._forward(req)
        for slot, i in pending:
            if self._tokens[slot] == (step, i):  # still holds this request's item (not evicted meanwhile)
                self._res[slot] = _copy_result(results[i])
                if self._compiler is not None:
                    self._compile_slot(slot)
        return results, cost

    def _compile_slot(self, slot: int) -> None:
        s = self._caps[slot]
        try:
            self._nat[slot] = self._compiler.compile_snapshot(s, tail=s.tail, fold=s.fold, theta=s.theta,
                                                              include_qasm3=self._include_qasm3)
            self._compile_errors.pop(slot, None)
        except (HyqError, ValueError, TypeError) as exc:  # inspection never fails the algorithm's run
            self._nat[slot] = None
            self._compile_errors[slot] = "%s: %s" % (type(exc).__name__, exc)

    def _observe(self, req: Request, i: int, step: int) -> Optional[int]:
        it = req.item(i)
        self.seen_items += 1
        key = (int(it.circuit.contents.id) if it.circuit else 0, int(it.tail.contents.id) if it.tail else None,
               int(it.fold))
        self._hits[key] = self._hits.get(key, 0) + 1
        n = len(self._caps)
        if self._sample == "unique":
            if key in self._captured_keys or n >= self._max:
                return None
            slot = n
        elif self._sample == "first":
            if n >= self._max:
                return None
            slot = n
        else:
            if n < self._max:
                slot = n
            else:
                j = self._rng.randrange(self.seen_items)
                if j >= self._max:
                    return None
                slot = j
        if not it.circuit:
            raise ValueError("request %d item %d has a NULL circuit" % (req.id, i))
        snap, obs = _snap_item(req.id, it, i, step), _obs_terms(it)
        if slot == n:
            self._caps.append(snap)
            self._obs.append(obs)
            self._res.append(None)
            self._nat.append(None)
            self._tokens.append((step, i))
        else:
            self._caps[slot], self._obs[slot], self._res[slot], self._tokens[slot] = snap, obs, None, (step, i)
            self._nat[slot] = None
            self._compile_errors.pop(slot, None)
        self._captured_keys.add(key)
        return slot

    # ------------------------------------------------------------ inspection
    @property
    def circuits(self) -> List[CircuitSnapshot]:
        return list(self._caps)

    @property
    def results(self) -> List[Optional[ItemResult]]:
        """The inner backend's result for each captured item (deep copies), aligned with `.circuits`."""
        return [_copy_result(r) if r is not None else None for r in self._res]

    @property
    def observables(self) -> List[Optional[tuple]]:
        """AVERAGES items: ((x, z, coeff), ...) per observable, aligned with `.circuits`; None for other kinds."""
        return list(self._obs)

    @property
    def native(self) -> List[Optional[NativeSnapshot]]:
        """Compiled captured items (same fold, twirl instance 0), aligned with `.circuits`; None where the compile
        failed (see `.compile_errors`); [] without a compiler. Readable after every handle is closed."""
        return list(self._nat) if self._compiler is not None else []

    @property
    def compile_errors(self) -> Dict[int, str]:
        """Capture slot -> error text of a failed compile."""
        return dict(self._compile_errors)

    def summary(self) -> dict:
        hits = [{"circuit_id": s.circuit_id, "tail_id": s.tail.circuit_id if s.tail is not None else None,
                 "fold": s.fold, "hits": self._hits.get((s.circuit_id, s.tail.circuit_id if s.tail is not None
                                                         else None, s.fold), 0)} for s in self._caps]
        return {"sample": self._sample, "max_circuits": self._max, "seen_requests": self.seen_requests,
                "seen_items": self.seen_items, "captured": len(self._caps), "unique_keys": len(self._hits),
                "captured_hits": hits}

    def show(self, output: str = "auto", native: bool = False, **kw) -> list:
        """One drawing per captured item (compiled ones when native=True)."""
        return [s.draw(output, **kw) for s in (self.native if native else self._caps) if s is not None]

    def __repr__(self) -> str:
        return "CircuitTap(sample=%r, captured=%d, seen_items=%d)" % (self._sample, len(self._caps), self.seen_items)


def peek_circuits(alg, *, compiler: Optional[Compiler] = None, max_circuits: int = 4,
                  include_qasm3: bool = False) -> list:
    """Snapshot up to `max_circuits` items of the algorithm's next request WITHOUT running them.

    This calls `alg->next()` once, which advances the algorithm: it is left waiting for a reply to that request, so
    run a fresh algorithm afterwards. Returns [CircuitSnapshot], or [(CircuitSnapshot, NativeSnapshot)] when a
    compiler is given; [] when the algorithm is already done.
    """
    n = _abi.check_int("max_circuits", max_circuits, 1, 2 ** 31 - 1)
    if not isinstance(include_qasm3, bool):
        raise TypeError("include_qasm3 must be a bool")
    if compiler is not None:
        if not isinstance(compiler, Compiler):
            raise TypeError("compiler must be a hyq Compiler or None")
        compiler._check_usable()
    ptr = getattr(alg, "ptr", None)  # validates every argument before next() advances the algorithm
    if not isinstance(ptr, POINTER(_abi.HyqAlg)) or not ptr:
        raise TypeError("alg must be an open hyq Algorithm")
    a = ptr.contents
    req = POINTER(_abi.HyqRequest)()
    rc = a.next(a.self, byref(req))
    if rc < 0:
        raise HyqError(rc, alg.error())
    if rc == _abi.HYQ_DONE or not req:
        return []
    r = Request(req)
    snaps = [_snap_item(r.id, r.item(i), i, 1) for i in range(min(n, r.nitems))]
    if compiler is None:
        return snaps
    return [(s, compiler.compile_snapshot(s, tail=s.tail, fold=s.fold, theta=s.theta, include_qasm3=include_qasm3))
            for s in snaps]


__all__ = ["CircuitTap", "peek_circuits"]
