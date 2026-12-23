"""Backend handles: C-backed simulators and wrappers, the compiler, and the Python-implemented QPU adapter.

Ownership: hyq wrappers (Record, Replay, ZNE, ReadoutFix, NoisySim) BORROW their inner backend / compiler / hardware;
the Python wrapper pins the borrowed object (`_inner`, `_fallback`, `_compiler`, `_hw`) so it outlives the wrapper.
"""
from __future__ import annotations

import ctypes
import time
from ctypes import POINTER, byref, c_double, c_int32, c_uint64
from dataclasses import dataclass
from typing import Callable, List, Optional, Sequence, Tuple

from . import _abi
from .hardware import Hardware
from .report import Cost, HyqError

lib = _abi.lib


class Backend:
    """Owns one `hyq_backend *`. close() is idempotent; also a context manager."""

    def __init__(self, ptr, what: str):
        if not ptr:
            raise HyqError(_abi.HYQ_E_ARG, "%s returned NULL (invalid arguments or out of memory)" % what)
        self._ptr = ptr
        self._what = what

    @property
    def ptr(self):
        if self._ptr is None:
            raise ValueError("%s is closed" % self._what)
        return self._ptr

    @property
    def closed(self) -> bool:
        return self._ptr is None

    def error(self) -> str:
        if self._ptr is None:
            return "%s is closed" % self._what
        b = self._ptr.contents
        return _abi.c_string(b.error(b.self)) if b.error else ""

    def run_raw(self, request_ptr):
        """Call backend->run on a raw POINTER(hyq_request); returns (rc, POINTER(hyq_reply))."""
        out = POINTER(_abi.HyqReply)()
        b = self.ptr.contents
        return b.run(b.self, request_ptr, byref(out)), out

    def close(self) -> None:
        p, self._ptr = self._ptr, None
        if p:
            b = p.contents
            if b.destroy:
                b.destroy(b.self)

    def __enter__(self):
        return self

    def __exit__(self, *exc) -> None:
        self.close()

    def __del__(self):
        try:
            self.close()
        except Exception:  # interpreter shutdown: the library may already be gone
            pass


class RefStatevector(Backend):
    def __init__(self, seed: int = 1):
        super().__init__(lib.hyq_ref_statevector_new(seed), "hyq_ref_statevector_new")


class NoiselessSim(Backend):
    def __init__(self, method: int = _abi.HYQ_SIM_NATIVE_SV, nthreads: int = 0, seed: int = 1):
        super().__init__(lib.hyq_sim_noiseless_new(method, nthreads, seed), "hyq_sim_noiseless_new")


def _fill(struct, init_fn, kwargs: dict, what: str):
    init_fn(byref(struct))
    names = {f[0] for f in struct._fields_} - {"struct_size"}
    for k, v in kwargs.items():
        if k not in names:
            raise TypeError("%s: unknown option %r (valid: %s)" % (what, k, ", ".join(sorted(names))))
        setattr(struct, k, v)
    return struct


class Compiler:
    """Owns one `hyq_compiler *` (not a backend). Pins the hardware table it was built for."""

    def __init__(self, hw: Hardware, **options):
        self._opts = _fill(_abi.HyqCompileOptions(), lib.hyq_compile_options_init, options, "Compiler")
        self._hw = hw
        self._handle = lib.hyq_compiler_new(hw.ptr, byref(self._opts))
        if not self._handle:
            raise HyqError(_abi.HYQ_E_ARG, "hyq_compiler_new returned NULL")

    @property
    def handle(self):
        if self._handle is None:
            raise ValueError("Compiler is closed")
        return self._handle

    def error(self) -> str:
        return _abi.c_string(lib.hyq_compiler_error(self._handle)) if self._handle else "Compiler is closed"

    def close(self) -> None:
        h, self._handle = self._handle, None
        if h:
            lib.hyq_compiler_destroy(h)

    def __enter__(self):
        return self

    def __exit__(self, *exc) -> None:
        self.close()

    def __del__(self):
        try:
            self.close()
        except Exception:
            pass


class NoisySim(Backend):
    """hyq_sim_noisy_new with the C compile callback passed directly (no Python trampoline)."""

    def __init__(self, hw: Hardware, compiler: Optional[Compiler] = None, seed: int = 1, **sim_options):
        self._opts = _fill(_abi.HyqSimOptions(), lib.hyq_sim_options_init, sim_options, "NoisySim")
        self._hw, self._compiler = hw, compiler
        cb = _abi.COMPILER_RUN_ADDR if compiler is not None else None
        super().__init__(lib.hyq_sim_noisy_new(hw.ptr, byref(self._opts), cb,
                                               compiler.handle if compiler is not None else None, seed),
                         "hyq_sim_noisy_new")


class ZNE(Backend):
    def __init__(self, inner: Backend, folds: Sequence[int] = (1, 3, 5), kind: int = _abi.HYQ_ZNE_RICHARDSON):
        self._folds = (c_int32 * len(folds))(*folds)
        self._inner = inner
        super().__init__(lib.hyq_zne_new(inner.ptr, self._folds, len(folds), kind), "hyq_zne_new")


class ReadoutFix(Backend):
    def __init__(self, inner: Backend, ro_u: Sequence[float], ro_d: Sequence[float], nqubits: int):
        self._u, self._d = _abi.doubles(ro_u), _abi.doubles(ro_d)
        self._inner = inner
        super().__init__(lib.hyq_readout_fix_new(inner.ptr, self._u, self._d, nqubits), "hyq_readout_fix_new")


class Record(Backend):
    """hyq_record_new: opens log_path with "w" (TRUNCATES an existing file) and flushes every completed request."""

    def __init__(self, inner: Backend, log_path: str):
        self._inner = inner
        self.log_path = str(log_path)
        super().__init__(lib.hyq_record_new(inner.ptr, self.log_path.encode()), "hyq_record_new")


class Replay(Backend):
    """hyq_replay_new: serves logged requests from log_path; anything else goes to `fallback` (may be None)."""

    def __init__(self, log_path: str, fallback: Optional[Backend] = None):
        self._fallback = fallback
        self.log_path = str(log_path)
        super().__init__(lib.hyq_replay_new(self.log_path.encode(), fallback.ptr if fallback is not None else None),
                         "hyq_replay_new")


# ================================================================== Python-implemented QPU adapter
class TransientBackendError(Exception):
    """Raise from an executor for a retryable failure (queue hiccup, dropped connection)."""


@dataclass
class ItemResult:
    status: int = 0
    flags: int = 0
    mean: Optional[List[float]] = None
    var: Optional[List[float]] = None
    keys: Optional[List[int]] = None
    counts: Optional[List[int]] = None
    state: Optional[List[float]] = None


class Request:
    """Read-only view of the `hyq_request` passed to an executor (valid only during the call)."""

    def __init__(self, ptr):
        self.raw = ptr
        r = ptr.contents
        self.id, self.nitems = int(r.id), int(r.nitems)
        self._items = r.items

    def item(self, i: int) -> _abi.HyqItem:
        if not 0 <= i < self.nitems:
            raise IndexError(i)
        return self._items[i]

    def total_shots(self) -> int:
        return sum(int(self._items[i].shots) for i in range(self.nitems))


def copy_reply(request: Request, reply_ptr) -> Tuple[List[ItemResult], Cost]:
    """Deep-copy a C reply into Python values (bit-exact), e.g. to emulate a remote device with a local backend."""
    rep = reply_ptr.contents
    if rep.request_id != request.id or rep.nitems != request.nitems:
        raise RuntimeError("reply does not match request %d" % request.id)
    out = []
    for i in range(request.nitems):
        r, it = rep.results[i], request.item(i)
        res = ItemResult(status=int(r.status), flags=int(r.flags))
        if r.status >= 0:
            if it.kind == _abi.HYQ_AVERAGES:
                n = int(it.nobs)
                res.mean = list(r.mean[:n]) if r.mean else None
                res.var = list(r.var[:n]) if r.var else None
            elif it.kind == _abi.HYQ_COUNTS:
                n = int(r.nkeys)
                res.keys, res.counts = list(r.keys[:n]), list(r.counts[:n])
            elif it.kind == _abi.HYQ_EXACT_STATE and r.state:
                res.state = list(r.state[:2 << int(it.circuit.contents.nqubits)])
        out.append(res)
    return out, Cost.from_c(rep.cost)


def forward_to(backend: Backend) -> Callable[[Request], Tuple[List[ItemResult], Cost]]:
    """Executor that runs each request on a C backend and returns deep copies (a stand-in for a remote QPU)."""

    def execute(request: Request):
        rc, rep = backend.run_raw(request.raw)
        if rc < 0:
            raise HyqError(rc, backend.error())
        return copy_reply(request, rep)

    return execute


class PythonQpuBackend(Backend):
    """`hyq_backend` implemented in Python around `executor(request) -> (list[ItemResult], Cost)`.

    Exceptions never cross into C: run/quote catch every Exception, store its text in a persistent 512-byte buffer
    that error() returns by address, and return HYQ_E_BACKEND. TransientBackendError (or `transient` types) are retried
    up to `max_retries` times. Callbacks, reply, results, and payload arrays stay pinned until the next run()/close().
    """

    def __init__(self, executor: Callable, quote: Optional[Callable] = None, max_retries: int = 0,
                 transient: Tuple[type, ...] = (TransientBackendError,), name: str = "PythonQpuBackend"):
        self._executor, self._quote_fn = executor, quote
        self._max_retries, self._transient, self._name = int(max_retries), tuple(transient), name
        self.calls = self.retries = 0
        self._err_buf = ctypes.create_string_buffer(512)
        self._set_error_text("no error")
        self._reply = self._results = None
        self._payload: list = []
        self._cb_run = _abi.RUN_FN(self._run)
        self._cb_error = _abi.ERR_FN(self._error)
        self._cb_destroy = _abi.DESTROY_FN(self._destroy)
        self._cb_quote = _abi.QUOTE_FN(self._quote)
        self._vt = _abi.HyqBackend(abi=_abi.HYQ_ABI, self=None, run=self._cb_run, error=self._cb_error,
                                   destroy=self._cb_destroy, quote=self._cb_quote)
        super().__init__(ctypes.pointer(self._vt), name)

    def _set_error_text(self, text: str) -> None:
        b = text.encode("utf-8", "replace")[:511]
        ctypes.memset(self._err_buf, 0, 512)
        ctypes.memmove(self._err_buf, b, len(b))

    def _error(self, _self):
        return ctypes.addressof(self._err_buf)

    def _destroy(self, _self) -> None:
        self._reply = self._results = None
        self._payload = []

    def _quote(self, _self, req_p, out_p) -> int:
        try:
            req = Request(req_p)
            c = self._quote_fn(req) if self._quote_fn else Cost(req.nitems, req.total_shots(), 0, 0.0)
            out_p.contents.circuits, out_p.contents.shots = int(c.circuits), int(c.shots)
            out_p.contents.two_qubit_gates, out_p.contents.seconds = int(c.two_qubit_gates), float(c.seconds)
            return _abi.HYQ_OK
        except Exception as exc:  # noqa: BLE001 - nothing may escape into C
            self._set_error_text("%s quote: %s: %s" % (self._name, type(exc).__name__, exc))
            return _abi.HYQ_E_BACKEND

    def _run(self, _self, req_p, out_pp) -> int:
        try:
            if not req_p or not out_pp:
                raise ValueError("NULL request or output pointer")
            req = Request(req_p)
            attempt = 0
            while True:
                try:
                    self.calls += 1
                    results, cost = self._executor(req)
                    break
                except self._transient:
                    attempt += 1
                    self.retries += 1
                    if attempt > self._max_retries:
                        raise
            self._publish(req, results, cost)
            out_pp[0] = ctypes.pointer(self._reply)
            return _abi.HYQ_OK
        except Exception as exc:  # noqa: BLE001 - nothing may escape into C
            self._set_error_text("%s: %s: %s" % (self._name, type(exc).__name__, exc))
            return _abi.HYQ_E_BACKEND

    def _publish(self, req: Request, results: Sequence[ItemResult], cost: Cost) -> None:
        if len(results) != req.nitems:
            raise ValueError("executor returned %d results for %d items" % (len(results), req.nitems))
        arr = (_abi.HyqResult * max(1, req.nitems))()
        pins: list = []

        def pin(values, ctype):
            a = (ctype * max(1, len(values)))(*values)
            pins.append(a)
            return ctypes.cast(a, POINTER(ctype))

        for i, r in enumerate(results):
            arr[i].status, arr[i].flags = int(r.status), int(r.flags)
            if r.mean is not None:
                arr[i].mean = pin(r.mean, c_double)
            if r.var is not None:
                arr[i].var = pin(r.var, c_double)
            if r.keys is not None:
                if r.counts is None or len(r.counts) != len(r.keys):
                    raise ValueError("item %d: keys and counts must have equal length" % i)
                arr[i].nkeys = len(r.keys)
                arr[i].keys, arr[i].counts = pin(r.keys, c_uint64), pin(r.counts, c_uint64)
            if r.state is not None:
                arr[i].state = pin(r.state, c_double)
        c = _abi.HyqCost(int(cost.circuits), int(cost.shots), int(cost.two_qubit_gates), float(cost.seconds))
        self._results, self._payload = arr, pins
        self._reply = _abi.HyqReply(request_id=req.id, nitems=req.nitems,
                                    results=ctypes.cast(arr, POINTER(_abi.HyqResult)), cost=c)

    def close(self) -> None:  # the vtable lives in Python memory: drop pins instead of calling into C
        if self._ptr is not None:
            self._ptr = None
            self._destroy(None)

    def __repr__(self) -> str:  # never shows executor internals (which may hold credentials)
        return "%s(calls=%d, retries=%d)" % (self._name, self.calls, self.retries)


def wall_seconds() -> float:
    return time.perf_counter()
