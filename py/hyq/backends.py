"""Backend handles: C-backed simulators and wrappers, the compiler, and the Python-implemented QPU adapter.

Ownership: hyq wrappers (Record, Replay, ZNE, ReadoutFix, NoisySim) BORROW their inner backend / compiler / hardware.
Every C-backed handle derives from `Handle`, which counts borrowers: close() on a borrowed handle marks it closed at
once (any use through it, or through a wrapper that borrows it, raises ValueError) but defers the C destroy until the
last borrower is destroyed, so no close()/GC order can leave a C wrapper holding a freed pointer.
"""
from __future__ import annotations

import ctypes
import math
import os
from ctypes import POINTER, byref, c_double, c_int32, c_size_t, c_uint64
from dataclasses import dataclass
from typing import Callable, Dict, List, Optional, Sequence, Tuple

from . import _abi
from .draw import NANGLES, CircuitSnapshot, NativeSnapshot
from .hardware import Hardware
from .report import Cost, HyqError

lib = _abi.lib
U64 = (1 << 64) - 1
_fill = _abi.fill_options  # kept for algorithms.py


class Handle:
    """Lifecycle of one C object: borrow counting, deferred destroy, logical close, context manager, __del__."""

    def _init_handle(self, raw, what: str, deps: Sequence["Handle"] = ()) -> None:
        self._raw, self._what, self._closed, self._borrowers = raw, what, False, 0
        self._deps: Tuple[Handle, ...] = ()
        for d in deps:  # the C object now holds raw pointers into each dependency
            d._retain()
            self._deps += (d,)

    @property
    def closed(self) -> bool:
        return getattr(self, "_closed", True)

    def _check_usable(self) -> None:
        if self.closed or self._raw is None:
            raise ValueError("%s is closed" % getattr(self, "_what", type(self).__name__))
        for d in self._deps:
            d._check_usable()

    def _retain(self) -> None:
        self._check_usable()
        self._borrowers += 1

    def _release(self) -> None:
        self._borrowers -= 1
        if self._closed and self._borrowers == 0:
            self._destroy_now()

    def close(self) -> None:
        """Idempotent. While borrowed, the C destroy is deferred until the last borrower is destroyed."""
        if self.closed:
            return
        self._closed = True
        if self._borrowers == 0:
            self._destroy_now()

    def _destroy_now(self) -> None:
        raw, self._raw = self._raw, None
        if raw is not None:
            self._free(raw)
        deps, self._deps = self._deps, ()
        for d in deps:
            d._release()

    def _free(self, raw) -> None:
        raise NotImplementedError

    def __enter__(self):
        return self

    def __exit__(self, *exc) -> None:
        self.close()

    def __del__(self):
        try:
            self.close()
        except Exception:  # interpreter shutdown: the library may already be gone
            pass


_PCIRC = POINTER(_abi.HyqCircuit)


def _circuit_ptr(c, pins: list):
    """POINTER(hyq_circuit) for a hyq Circuit, a raw POINTER(HyqCircuit), or a CircuitSnapshot (rebuilt with its
    original id, so id-keyed backend randomness and compiler routing replay); None stays None."""
    if c is None:
        return None
    if isinstance(c, CircuitSnapshot):
        h = c.to_c()
        pins.append(h)
        return h.ptr
    p = c if isinstance(c, _PCIRC) else getattr(c, "ptr", None)
    if not isinstance(p, _PCIRC):
        raise TypeError("expected a hyq Circuit, POINTER(HyqCircuit) or CircuitSnapshot, got %s" % type(c).__name__)
    if not p:
        raise ValueError("NULL hyq_circuit pointer")
    pins.append(c)
    return p


def _theta_values(theta, nparams: int) -> Optional[Tuple[float, ...]]:
    """Exactly nparams finite floats (None for a parameter-free circuit). Non-finite -> HyqError(HYQ_E_ARG)."""
    if nparams == 0:
        if theta is not None and len(theta) != 0:
            raise ValueError("theta has %d values but the circuit has no parameters" % len(theta))
        return None
    if theta is None:
        raise ValueError("theta is required: the circuit has nparams = %d" % nparams)
    vals = tuple(_abi.check_float("theta[%d]" % i, v) for i, v in enumerate(theta))
    if len(vals) != nparams:
        raise ValueError("theta has %d values, the circuit needs nparams = %d" % (len(vals), nparams))
    for i, v in enumerate(vals):
        if not math.isfinite(v):
            raise HyqError(_abi.HYQ_E_ARG, "theta[%d] must be finite, got %r" % (i, v))
    return vals


def _check_angles(cp, theta: Optional[Tuple[float, ...]], what: str) -> None:
    """Trap #48: every gate angle the backend will evaluate, `scale * theta[param] + shift` (or the constant
    `shift`), must be finite. A +-Inf angle makes cos / sin NaN and silently collapses sampled histograms."""
    c = cp.contents
    for i in range(int(c.nops)):
        op = c.ops[i]
        g = int(op.gate)
        for k in range(NANGLES[g] if 0 <= g < len(NANGLES) else 0):
            a = op.a[k]
            if a.param >= 0:
                if theta is None or a.param >= len(theta):
                    raise HyqError(_abi.HYQ_E_ARG, "%s op %d angle %d refers to theta[%d] outside nparams"
                                   % (what, i, k, a.param))
                v = a.scale * theta[a.param] + a.shift
            else:
                v = a.shift
            if not math.isfinite(v):
                raise HyqError(_abi.HYQ_E_NUMERIC, "%s op %d (%s) angle %d is not finite (%r): bound gate angle "
                               "overflows binary64" % (what, i, _abi.GATES[g], k, v))


def _check_tail(tp) -> None:
    if tp is not None and int(tp.contents.nparams) != 0:
        raise ValueError("tail must be parameter-free (core.h), it has nparams = %d" % int(tp.contents.nparams))


def _check_fold(fold) -> int:
    return _abi.check_int("fold", fold, 1, 2 ** 31 - 1)


class Backend(Handle):
    """Owns one `hyq_backend *`."""

    def __init__(self, ptr, what: str, deps: Sequence[Handle] = ()):
        if not ptr:
            raise HyqError(_abi.HYQ_E_ARG, "%s returned NULL (invalid arguments or out of memory)" % what)
        self._init_handle(ptr, what, deps)

    @property
    def ptr(self):
        self._check_usable()
        return self._raw

    def error(self) -> str:
        if self.closed or self._raw is None:
            return "%s is closed" % getattr(self, "_what", "backend")
        b = self._raw.contents
        return _abi.c_string(b.error(b.self)) if b.error else ""

    def run_raw(self, request_ptr):
        """Call backend->run on a raw POINTER(hyq_request); returns (rc, POINTER(hyq_reply))."""
        out = POINTER(_abi.HyqReply)()
        b = self.ptr.contents
        return b.run(b.self, request_ptr, byref(out)), out

    def _eval_one(self, circ, kind: int, theta, tail, fold, shots, req_id, observables=()):
        """Run a one-item request; every ctypes buffer stays pinned in `pins` until the reply is copied."""
        pins: list = []
        bp = _circuit_ptr(circ, pins)
        tp = _circuit_ptr(tail, pins)
        _check_tail(tp)
        th = _theta_values(theta, int(bp.contents.nparams))
        _check_angles(bp, th, "circuit")
        if tp is not None:
            _check_angles(tp, None, "tail")
        tharr = _abi.doubles(th) if th is not None else None
        item = _abi.HyqItem(circuit=bp, theta=ctypes.cast(tharr, POINTER(c_double)) if tharr is not None else None,
                            tail=tp, kind=kind, fold=_check_fold(fold), shots=_abi.check_int("shots", shots, 0, U64))
        if kind == _abi.HYQ_AVERAGES:
            obs = list(observables)
            if not obs:
                raise ValueError("eval_averages needs at least one observable")
            for i, o in enumerate(obs):
                if not isinstance(getattr(o, "_obs", None), _abi.HyqObservable):
                    raise TypeError("observables[%d] must be a hyq Observable" % i)
            oarr = (_abi.HyqObservable * len(obs))(*[o._obs for o in obs])
            pins += [obs, oarr]
            item.nobs, item.obs = len(obs), ctypes.cast(oarr, POINTER(_abi.HyqObservable))
        rid = _abi.check_int("req_id", req_id, 0, U64)
        req = _abi.HyqRequest(id=rid, nitems=1, items=ctypes.pointer(item))
        pins += [tharr, item, req]
        rc, rep = self.run_raw(ctypes.pointer(req))
        if rc < 0:
            raise HyqError(rc, self.error())
        if not rep or rep.contents.request_id != rid or rep.contents.nitems != 1 or not rep.contents.results:
            raise HyqError(_abi.HYQ_E_BACKEND, "reply does not match request %d" % rid)
        r = rep.contents.results[0]
        if r.status < 0:  # Trap #20: a failed item's payload pointers are never read
            raise HyqError(int(r.status), "item failed: %s" % self.error())
        return r, Cost.from_c(rep.contents.cost), len(observables) if kind == _abi.HYQ_AVERAGES else 0

    def eval_averages(self, circ, observables, *, theta=None, tail=None, fold: int = 1, shots: int = 0,
                      req_id: int = 1) -> Tuple[List[float], List[float], int, Cost]:
        """One AVERAGES item: returns (means, variances, flags, cost). `circ` may be a Circuit, a raw pointer, or a
        CircuitSnapshot (keeps its original id). theta needs exactly nparams values when nparams > 0.
        The request holds one item (position 0): seeded simulators key shot noise on request id and item position,
        so a captured item replays bit-identically only if it was also at position 0 (exact shots = 0 always agree)."""
        r, cost, n = self._eval_one(circ, _abi.HYQ_AVERAGES, theta, tail, fold, shots, req_id, list(observables))
        if not (r.mean and r.var):
            raise HyqError(_abi.HYQ_E_BACKEND, "AVERAGES reply without mean / var arrays")
        return list(r.mean[:n]), list(r.var[:n]), int(r.flags), cost

    def eval_counts(self, circ, *, theta=None, tail=None, fold: int = 1, shots: int = 1024,
                    req_id: int = 1) -> Tuple[Dict[int, int], int, Cost]:
        """One COUNTS item (position 0, see eval_averages): returns ({bitstring: count}, flags, cost)."""
        r, cost, _ = self._eval_one(circ, _abi.HYQ_COUNTS, theta, tail, fold, shots, req_id)
        n = int(r.nkeys)
        if n and not (r.keys and r.counts):
            raise HyqError(_abi.HYQ_E_BACKEND, "COUNTS reply with nkeys = %d but NULL keys / counts" % n)
        return {int(r.keys[i]): int(r.counts[i]) for i in range(n)}, int(r.flags), cost

    def _free(self, raw) -> None:
        b = raw.contents
        if b.destroy:
            b.destroy(b.self)


class RefStatevector(Backend):
    def __init__(self, seed: int = 1):
        super().__init__(lib.hyq_ref_statevector_new(_abi.check_int("seed", seed, 0, U64)), "hyq_ref_statevector_new")


class NoiselessSim(Backend):
    def __init__(self, method: int = _abi.HYQ_SIM_NATIVE_SV, nthreads: int = 0, seed: int = 1):
        super().__init__(lib.hyq_sim_noiseless_new(_abi.check_int("method", method, -2 ** 31, 2 ** 31 - 1),
                                                   _abi.check_int("nthreads", nthreads, 0, 2 ** 31 - 1),
                                                   _abi.check_int("seed", seed, 0, U64)), "hyq_sim_noiseless_new")


class Compiler(Handle):
    """Owns one `hyq_compiler *` (not a backend). Pins the hardware table it was built for."""

    def __init__(self, hw: Hardware, **options):
        self._opts = _fill(_abi.HyqCompileOptions(), lib.hyq_compile_options_init, options, "Compiler")
        self._hw = hw
        h = lib.hyq_compiler_new(hw.ptr, byref(self._opts))
        if not h:
            raise HyqError(_abi.HYQ_E_ARG, "hyq_compiler_new returned NULL")
        self._init_handle(h, "Compiler")

    @property
    def handle(self):
        self._check_usable()
        return self._raw

    def error(self) -> str:
        return _abi.c_string(lib.hyq_compiler_error(self._raw)) if not self.closed and self._raw else \
            "Compiler is closed"

    def _compile(self, circ, tail, fold, twirl_instance, pins: list):
        bp, tp = _circuit_ptr(circ, pins), _circuit_ptr(tail, pins)
        out = POINTER(_abi.HyqNative)()
        rc = lib.hyq_compiler_run(self.handle, bp, tp, _check_fold(fold),
                                  _abi.check_int("twirl_instance", twirl_instance, 0, U64), byref(out))
        if rc < 0:
            raise HyqError(rc, self.error())
        if not out:
            raise HyqError(_abi.HYQ_E_BACKEND, "hyq_compiler_run returned no native circuit")
        return out, bp, tp

    def _qasm3(self, nat, theta: Optional[Tuple[float, ...]]) -> str:
        """Two-pass export: size query (buf NULL, cap 0), then a written + 1 buffer (NUL included)."""
        arr = _abi.doubles(theta) if theta is not None else None
        need, got = c_size_t(0), c_size_t(0)
        rc = lib.hyq_compiler_export_qasm3(self.handle, nat, arr, None, 0, byref(need))
        if rc < 0:
            raise HyqError(rc, self.error())
        buf = ctypes.create_string_buffer(need.value + 1)
        rc = lib.hyq_compiler_export_qasm3(self.handle, nat, arr, buf, need.value + 1, byref(got))
        if rc < 0:
            raise HyqError(rc, self.error())
        if got.value != need.value:
            raise HyqError(_abi.HYQ_E_BACKEND, "QASM3 size changed between passes (%d -> %d)" % (need.value, got.value))
        return buf.raw[:got.value].decode("utf-8")

    def _prepare(self, circ, tail, theta, need_theta: bool, pins: list):
        """Validate everything before any C call: circuit, parameter-free tail, finite theta, finite angles."""
        bp, tp = _circuit_ptr(circ, pins), _circuit_ptr(tail, pins)
        _check_tail(tp)
        npar = int(bp.contents.nparams)
        th = _theta_values(theta, npar) if theta is not None or (need_theta and npar > 0) else None
        if th is not None or npar == 0:
            _check_angles(bp, th, "circuit")
        if tp is not None:
            _check_angles(tp, None, "tail")
        return th

    def compile_snapshot(self, circ, *, tail=None, fold: int = 1, twirl_instance: int = 0, theta=None,
                         include_qasm3: bool = False) -> NativeSnapshot:
        """Compile and deep-copy the result at once (the next compile call reuses the compiler's buffer).
        include_qasm3 binds `theta`, which is then required when nparams > 0."""
        if not isinstance(include_qasm3, bool):
            raise TypeError("include_qasm3 must be a bool")
        pins: list = []
        th = self._prepare(circ, tail, theta, include_qasm3, pins)
        nat, bp, tp = self._compile(circ, tail, fold, twirl_instance, pins)
        qasm = self._qasm3(nat, th) if include_qasm3 else None
        return NativeSnapshot.from_native_ptr(nat, fold=fold, twirl_instance=twirl_instance, body_id=int(bp.contents.id),
                                              tail_id=int(tp.contents.id) if tp else None, theta=th, qasm3=qasm)

    def layout(self, circ, *, tail=None) -> List[int]:
        """Final physical qubit of each logical qubit (fold 1, twirl instance 0)."""
        return list(self.compile_snapshot(circ, tail=tail).layout)

    def to_qasm3(self, circ, *, tail=None, fold: int = 1, twirl_instance: int = 0, theta=None) -> str:
        """OpenQASM 3 of the compiled circuit with theta bound (required when nparams > 0)."""
        pins: list = []
        th = self._prepare(circ, tail, theta, True, pins)  # raises before compiling
        nat, _, _ = self._compile(circ, tail, fold, twirl_instance, pins)
        return self._qasm3(nat, th)

    def draw(self, circ, *, tail=None, fold: int = 1, twirl_instance: int = 0, theta=None, output: str = "auto", **kw):
        return self.compile_snapshot(circ, tail=tail, fold=fold, twirl_instance=twirl_instance,
                                     theta=theta).draw(output, **kw)

    def _free(self, raw) -> None:
        lib.hyq_compiler_destroy(raw)


class NoisySim(Backend):
    """hyq_sim_noisy_new with the C compile callback passed directly (no Python trampoline)."""

    def __init__(self, hw: Hardware, compiler: Optional[Compiler] = None, seed: int = 1, **sim_options):
        self._opts = _fill(_abi.HyqSimOptions(), lib.hyq_sim_options_init, sim_options, "NoisySim")
        self._hw = hw
        cb = _abi.COMPILER_RUN_ADDR if compiler is not None else None
        ch = compiler.handle if compiler is not None else None
        super().__init__(lib.hyq_sim_noisy_new(hw.ptr, byref(self._opts), cb, ch, _abi.check_int("seed", seed, 0, U64)),
                         "hyq_sim_noisy_new", (compiler,) if compiler is not None else ())


class ZNE(Backend):
    def __init__(self, inner: Backend, folds: Sequence[int] = (1, 3, 5), kind: int = _abi.HYQ_ZNE_RICHARDSON):
        fl = [_abi.check_int("folds[%d]" % i, f, 1, 2 ** 31 - 1) for i, f in enumerate(folds)]
        if not fl:
            raise ValueError("ZNE needs at least one fold")
        self._folds = (c_int32 * len(fl))(*fl)
        super().__init__(lib.hyq_zne_new(inner.ptr, self._folds, len(fl), _abi.check_int("kind", kind, 0, 2 ** 31 - 1)),
                         "hyq_zne_new", (inner,))


class ReadoutFix(Backend):
    def __init__(self, inner: Backend, ro_u: Sequence[float], ro_d: Sequence[float], nqubits: int):
        nq = _abi.check_int("nqubits", nqubits, 1, 62)
        if len(ro_u) != nq or len(ro_d) != nq:
            raise ValueError("ReadoutFix: ro_u and ro_d need exactly nqubits = %d entries (got %d, %d)"
                             % (nq, len(ro_u), len(ro_d)))
        self._u = _abi.doubles([_abi.check_float("ro_u", v) for v in ro_u])
        self._d = _abi.doubles([_abi.check_float("ro_d", v) for v in ro_d])
        super().__init__(lib.hyq_readout_fix_new(inner.ptr, self._u, self._d, nq), "hyq_readout_fix_new", (inner,))


class Record(Backend):
    """hyq_record_new: opens log_path with "w" (TRUNCATES an existing file) and flushes every completed request.

    Resume pattern: Record(Replay(log, fallback=live), log + ".part"), then promote_log(log + ".part", log)."""

    def __init__(self, inner: Backend, log_path: str):
        self.log_path = str(log_path)
        super().__init__(lib.hyq_record_new(inner.ptr, self.log_path.encode()), "hyq_record_new", (inner,))


class Replay(Backend):
    """hyq_replay_new: serves logged requests from log_path; anything else goes to `fallback` (may be None)."""

    def __init__(self, log_path: str, fallback: Optional[Backend] = None):
        self.log_path = str(log_path)
        super().__init__(lib.hyq_replay_new(self.log_path.encode(), fallback.ptr if fallback is not None else None),
                         "hyq_replay_new", (fallback,) if fallback is not None else ())


def promote_log(part: str, log: str) -> bool:
    """Atomically replace `log` by the re-recorded `part` only if `part` holds strictly more (a resumed run replays the
    whole log before appending), so a second crash during the resume can never shrink the log. Close the Record
    first. Returns True if promoted; a stale or shorter part is left in place for inspection."""
    if not os.path.isfile(part):
        return False
    if os.path.isfile(log) and os.path.getsize(part) <= os.path.getsize(log):
        return False
    os.replace(part, log)
    return True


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


def _u64s(name: str, values) -> List[int]:
    return [_abi.check_int("%s[%d]" % (name, i), v, 0, U64) for i, v in enumerate(values)]


def _cost_c(c: Cost) -> _abi.HyqCost:
    """Counters are validated (no modulo-2^64 wrap); seconds is passed through so hyq_run applies its own check."""
    return _abi.HyqCost(_abi.check_int("cost.circuits", c.circuits, 0, U64), _abi.check_int("cost.shots", c.shots, 0, U64),
                        _abi.check_int("cost.two_qubit_gates", c.two_qubit_gates, 0, U64),
                        _abi.check_float("cost.seconds", c.seconds))


def _status_of(exc: HyqError) -> int:
    """A HyqError's own negative int32 status; anything else maps to HYQ_E_BACKEND."""
    rc = exc.rc
    return rc if isinstance(rc, int) and -2 ** 31 <= rc < 0 else _abi.HYQ_E_BACKEND


class PythonQpuBackend(Backend):
    """`hyq_backend` implemented in Python around `executor(request) -> (list[ItemResult], Cost)`.

    Exceptions never cross into C: run/quote catch every Exception, store its text in a persistent 512-byte buffer
    that error() returns by address, and return HYQ_E_BACKEND, except that a HyqError keeps its own negative status
    (a wrapped C backend's E_CALIBRATION, E_UNSUPPORTED, ... pass through). A successful call resets the text. Payloads are
    validated against the request before any pointer reaches C (exact AVERAGES nobs, COUNTS keys/counts pairs, EXACT_STATE
    2 * 2^n doubles, uint64 ranges). TransientBackendError (or `transient` types) is retried up to `max_retries` times.
    Callbacks, reply, results, and payload arrays stay pinned until the next run()/close(). A closed adapter refuses
    to execute, even when called directly from C.
    """

    def __init__(self, executor: Callable, quote: Optional[Callable] = None, max_retries: int = 0,
                 transient: Tuple[type, ...] = (TransientBackendError,), name: str = "PythonQpuBackend"):
        self._executor, self._quote_fn = executor, quote
        self._max_retries = _abi.check_int("max_retries", max_retries, 0, 1000)
        self._transient, self._name = tuple(transient), name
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

    def error(self) -> str:  # the buffer outlives close(): last error text stays readable
        return self._err_buf.value.decode("utf-8", "replace") if not self.closed else \
            "%s is closed" % self._name

    def _error(self, _self):
        return ctypes.addressof(self._err_buf)

    def _destroy(self, _self) -> None:
        self._reply = self._results = None
        self._payload = []

    def _refuse_if_closed(self) -> bool:
        if self.closed or self._raw is None:
            self._set_error_text("%s is closed: request refused" % self._name)
            return True
        return False

    def _quote(self, _self, req_p, out_p) -> int:
        try:
            if self._refuse_if_closed():
                return _abi.HYQ_E_BACKEND
            req = Request(req_p)
            c = self._quote_fn(req) if self._quote_fn else Cost(req.nitems, req.total_shots(), 0, 0.0)
            out_p[0] = _cost_c(c)
            self._set_error_text("no error")
            return _abi.HYQ_OK
        except HyqError as exc:  # keep the original status (e.g. E_CALIBRATION from a wrapped C backend)
            self._set_error_text("%s quote: %s" % (self._name, exc.message))
            return _status_of(exc)
        except Exception as exc:  # noqa: BLE001 - nothing may escape into C
            self._set_error_text("%s quote: %s: %s" % (self._name, type(exc).__name__, exc))
            return _abi.HYQ_E_BACKEND

    def _run(self, _self, req_p, out_pp) -> int:
        try:
            if self._refuse_if_closed():
                return _abi.HYQ_E_BACKEND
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
            self._set_error_text("no error")
            return _abi.HYQ_OK
        except HyqError as exc:  # keep the original status (e.g. E_CALIBRATION from a wrapped C backend)
            self._set_error_text("%s: %s" % (self._name, exc.message))
            return _status_of(exc)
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
            it = req.item(i)
            arr[i].status = _abi.check_int("status", r.status, -2 ** 31, 2 ** 31 - 1)
            arr[i].flags = _abi.check_int("flags", r.flags, 0, 2 ** 32 - 1)
            if r.status < 0:
                continue  # failed item: payload pointers stay NULL (core.h)
            if (r.keys is None) != (r.counts is None):
                raise ValueError("item %d: keys and counts must be given together" % i)
            if it.kind == _abi.HYQ_AVERAGES:
                n = int(it.nobs)
                if r.mean is None or r.var is None or len(r.mean) != n or len(r.var) != n:
                    raise ValueError("item %d (AVERAGES): mean and var need exactly nobs = %d entries" % (i, n))
            elif it.kind == _abi.HYQ_COUNTS and r.keys is None:
                raise ValueError("item %d (COUNTS): keys and counts are required" % i)
            elif it.kind == _abi.HYQ_EXACT_STATE:
                n = 2 << int(it.circuit.contents.nqubits)
                if r.state is None or len(r.state) != n:
                    raise ValueError("item %d (EXACT_STATE): state needs exactly 2 * 2^n = %d doubles" % (i, n))
            if r.mean is not None:
                arr[i].mean = pin([_abi.check_float("mean", v) for v in r.mean], c_double)
            if r.var is not None:
                arr[i].var = pin([_abi.check_float("var", v) for v in r.var], c_double)
            if r.keys is not None:
                if len(r.counts) != len(r.keys):
                    raise ValueError("item %d: keys and counts must have equal length" % i)
                arr[i].nkeys = len(r.keys)
                arr[i].keys, arr[i].counts = pin(_u64s("keys", r.keys), c_uint64), pin(_u64s("counts", r.counts), c_uint64)
            if r.state is not None:
                arr[i].state = pin([_abi.check_float("state", v) for v in r.state], c_double)
        c = _cost_c(cost)
        self._results, self._payload = arr, pins
        self._reply = _abi.HyqReply(request_id=req.id, nitems=req.nitems,
                                    results=ctypes.cast(arr, POINTER(_abi.HyqResult)), cost=c)

    def _free(self, raw) -> None:  # the vtable lives in Python memory: drop pins instead of calling into C
        self._destroy(None)

    def __repr__(self) -> str:  # never shows executor internals (which may hold credentials)
        return "%s(calls=%d, retries=%d)" % (self._name, self.calls, self.retries)
