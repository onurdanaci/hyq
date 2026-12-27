"""Context, BQM, HUBO, sampling and the physical-QPU callback adapter (standard library only).

numpy / scipy are optional: an ndarray input is passed to C without a copy when it is already C-contiguous with
the C element type (else one conversion), and every buffer handed to C is pinned in a local tuple for the whole
foreign call. Plain Python sequences and dicts go through ctypes arrays and give bitwise identical results.
"""

import array
import ctypes
from ctypes import POINTER, byref, c_double, c_int8, c_int32, c_int64, c_uint8, c_uint64, c_void_p  # noqa: F401

from . import _abi
from ._abi import lib

_NP = None


def _numpy():
    """numpy or None, imported lazily (never at package import)."""
    global _NP
    if _NP is None:
        try:
            import numpy  # noqa: optional fast path
            _NP = numpy
        except ImportError:
            _NP = False
    return _NP or None


def _is_ndarray(x):
    np = _numpy()
    return np is not None and isinstance(x, np.ndarray)


class QisingError(RuntimeError):
    """A qising call returned a negative status. .code is the QISING_E_* value."""

    def __init__(self, code, message):
        self.code = code
        super().__init__("%s (%s)" % (message, _abi.STATUS_NAMES.get(code, code)))


class QisingCallbackError(QisingError):
    """A Python physical-QPU callback raised; the original exception is __cause__."""


# ================================================================== handles (Trap #38)
class Handle:
    """One C object: borrow counting, deferred destroy, idempotent close, context manager, __del__."""

    def _init_handle(self, raw, what, deps=()):
        self._raw, self._what, self._closed, self._borrowers, self._active = raw, what, False, 0, 0
        self._deps = ()
        for d in deps:
            d._retain()
            self._deps += (d,)

    @property
    def closed(self):
        return getattr(self, "_closed", True)

    def _check_usable(self):
        if self.closed or self._raw is None:
            raise ValueError("%s is closed" % getattr(self, "_what", type(self).__name__))
        for d in self._deps:
            d._check_usable()

    def _retain(self):
        self._check_usable()
        self._borrowers += 1

    def _release(self):
        self._borrowers -= 1
        if self._closed and self._borrowers == 0:
            self._destroy_now()

    def close(self):
        """Idempotent. While borrowed, the C destroy waits for the last borrower."""
        if self.closed:
            return
        self._closed = True
        if self._borrowers == 0:
            self._destroy_now()

    def _destroy_now(self):
        raw, self._raw = self._raw, None
        if raw is not None:
            self._free(raw)
        deps, self._deps = self._deps, ()
        for d in deps:
            d._release()

    def _free(self, raw):
        raise NotImplementedError

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()

    def __del__(self):
        try:
            self.close()
        except Exception:  # interpreter shutdown: the library may already be gone
            pass


class _Borrow:
    """with _Borrow(a, b): keeps each handle retained (usable, not destroyed) across one C call."""

    def __init__(self, *hs):
        self.hs = [h for h in hs if h is not None]

    def __enter__(self):
        done = []
        try:
            for h in self.hs:
                h._retain()
                h._active += 1  # a C call is running on h (dependents only retain)
                done.append(h)
        except Exception:
            for h in done:
                h._active -= 1
                h._release()
            raise
        return self

    def __exit__(self, *exc):
        for h in self.hs:
            h._active -= 1
            h._release()


# ================================================================== buffers
_INT_RANGE = {c_int32: (-2 ** 31, 2 ** 31 - 1), c_int64: (-2 ** 63, 2 ** 63 - 1), c_int8: (-128, 127)}


def _ptr_array(seq, ctype, np_dtype, pins, what, lo=None, hi=None):
    """POINTER(ctype) to the elements of seq (ndarray: zero-copy when dtype and layout already match).

    Strict (Trap #47, Carbon r024d RA-3): integer buffers take integer dtypes / ints only (bool and float
    rejected) and are range-checked before any cast, so nothing wraps; FP64 buffers take numbers, never bool.
    """
    if ctype is not c_double:
        rlo, rhi = _INT_RANGE[ctype]
        lo, hi = rlo if lo is None else lo, rhi if hi is None else hi
    if _is_ndarray(seq):
        np = _numpy()
        k = seq.dtype.kind
        if ctype is c_double:
            if k not in "fiu":
                raise TypeError("%s must be a real numeric array (bool / complex / object rejected), got dtype %s"
                                % (what, seq.dtype))
        else:
            if k not in "iu":
                raise TypeError("%s must be an integer array (bool and float rejected), got dtype %s" % (what, seq.dtype))
            if seq.size and (int(seq.min()) < lo or int(seq.max()) > hi):
                raise ValueError("%s has values outside [%d, %d]" % (what, lo, hi))
        a = np.ascontiguousarray(seq, dtype=np_dtype)
        if a.ndim != 1:
            raise ValueError("%s must be one-dimensional" % what)
        pins.append(a)
        return a.ctypes.data_as(POINTER(ctype)), int(a.shape[0])
    vals = list(seq)
    if ctype is c_double:
        vals = [_abi.check_float(what, v) for v in vals]
    else:
        vals = [_abi.check_int(what, v, lo, hi) for v in vals]
    buf = (ctype * max(1, len(vals)))(*vals)
    pins.append(buf)
    return ctypes.cast(buf, POINTER(ctype)), len(vals)


def _spins(sample, n, what="sample"):
    """int8 buffer of exactly n values in {-1, 0, 1} (the C side checks the vartype domain); never wraps."""
    pins = []
    p, k = _ptr_array(sample, c_int8, "int8", pins, what, -1, 1)
    if k != n:
        raise ValueError("%s has %d values, model has %d variables" % (what, k, n))
    return p, pins


def _int_list(x):
    np = _numpy()
    if np is not None and isinstance(x, np.integer):
        return int(x)
    return x


def _coo_of(J):
    """(rows, cols, vals, n) from a dict {(i, j): v}, a (rows, cols, vals) triple (any iterables), a scipy.sparse
    matrix, a 2-D ndarray or a dense list of rows; n is the square matrix order (None for dict / triple). Every
    off-diagonal entry is a term; diagonal entries move into the offset (Carbon r024d RA-4: shape kept)."""
    if J is None:
        return [], [], [], None
    if isinstance(J, dict):
        rows, cols, vals = [], [], []
        for k, v in J.items():
            if not (isinstance(k, tuple) and len(k) == 2):
                raise TypeError("J keys must be (i, j) pairs, got %r" % (k,))
            rows.append(_int_list(k[0]))
            cols.append(_int_list(k[1]))
            vals.append(v)
        return rows, cols, vals, None
    if isinstance(J, tuple) and len(J) == 3:  # COO triple; single-pass iterables are materialized once
        r, c, v = (x if _is_ndarray(x) else list(x) for x in J)
        return r, c, v, None
    if hasattr(J, "tocoo") and hasattr(J, "shape"):  # scipy.sparse
        if len(J.shape) != 2 or J.shape[0] != J.shape[1]:
            raise ValueError("sparse J must be square, got shape %r" % (tuple(J.shape),))
        c = J.tocoo()
        np = _numpy()
        if c.data.dtype.kind not in "fiu":
            raise TypeError("sparse J must have a real numeric dtype, got %s" % c.data.dtype)
        return c.row, c.col, c.data, int(J.shape[0])  # uncast: _ptr_array range-checks first (RA1-1)
    if _is_ndarray(J):
        np = _numpy()
        if J.ndim != 2 or J.shape[0] != J.shape[1]:
            raise ValueError("dense J must be a square two-dimensional array, got shape %r" % (J.shape,))
        if J.dtype.kind not in "fiu":
            raise TypeError("dense J must have a real numeric dtype, got %s" % J.dtype)
        r, c = np.nonzero(J)
        return r.astype(np.int32), c.astype(np.int32), np.ascontiguousarray(J[r, c], np.float64), int(J.shape[0])
    if isinstance(J, list):  # dense list of rows
        m = len(J)
        rows, cols, vals = [], [], []
        for i, row in enumerate(J):
            if not isinstance(row, (list, tuple)) or len(row) != m:
                raise ValueError("dense J must be square: row %d has %s entries, expected %d"
                                 % (i, len(row) if isinstance(row, (list, tuple)) else "no", m))
            for j, v in enumerate(row):
                v = _abi.check_float("J[%d][%d]" % (i, j), v)
                if v != 0.0:
                    rows.append(i)
                    cols.append(j)
                    vals.append(v)
        return rows, cols, vals, m
    raise TypeError("unsupported coupler container %r" % type(J).__name__)


def _seq_len(x):
    return int(x.shape[0]) if _is_ndarray(x) else len(x)


def _seq_max(x):
    if _is_ndarray(x):
        return int(x.max()) if x.shape[0] else -1
    return max(x) if len(x) else -1


# ================================================================== context
class Context(Handle):
    """qising_context_t: error buffer, VRAM limit, physical-QPU registration and the embedding cache."""

    def __init__(self):
        raw = c_void_p()
        rc = lib.qising_context_create(byref(raw))
        if rc != _abi.OK or not raw.value:
            raise QisingError(rc, "qising_context_create failed")
        self._qpu = None
        self._init_handle(raw, "Context")

    def _free(self, raw):
        lib.qising_context_destroy(raw)

    @property
    def raw(self):
        self._check_usable()
        return self._raw

    @property
    def last_error(self):
        if self._raw is None:
            return ""
        return (lib.qising_context_last_error(self._raw) or b"").decode("utf-8", "replace")

    def check(self, rc, what):
        if rc < 0:
            raise QisingError(rc, "%s: %s" % (what, self.last_error))
        return rc

    def set_vram_limit(self, nbytes):
        self.check(lib.qising_context_set_vram_limit(self.raw, _abi.check_int("bytes", nbytes, 0, (1 << 64) - 1)),
                   "set_vram_limit")

    def embedding_stats(self):
        """(embed_calls, cache_hits) since creation."""
        a, b = c_uint64(), c_uint64()
        self.check(lib.qising_embedding_stats(self.raw, byref(a), byref(b)), "embedding_stats")
        return a.value, b.value

    def set_physical_qpu(self, adapter):
        """Register a PhysicalQpuAdapter (None unregisters). The graph and schedule are copied by C; the adapter
        (and its CFUNCTYPE thunk) is kept alive by this context. Refused while a call borrows the context (e.g.
        from inside the callback): C is then using the registered graph (Carbon r024d RA-5e)."""
        self._check_usable()
        if self._active > 0:
            raise QisingError(_abi.E_ARG, "set_physical_qpu: the context is in use by a running call")
        if adapter is None:
            self.check(lib.qising_context_set_physical_qpu_callback(self.raw, _abi.PHYSICAL_QPU_FN(), None, None,
                                                                    None), "unregister physical QPU")
            self._qpu = None
            return
        if not isinstance(adapter, PhysicalQpuAdapter):
            raise TypeError("adapter must be a PhysicalQpuAdapter")
        pins = []
        g = adapter._graph_struct(pins)
        s = adapter._schedule_struct(pins)
        self.check(lib.qising_context_set_physical_qpu_callback(self.raw, adapter._thunk, None, byref(g),
                                                                byref(s) if s is not None else None),
                   "set_physical_qpu")
        del pins
        self._qpu = adapter

    def _raise_callback(self):
        a = self._qpu
        if a is not None and a._last_exc is not None:
            exc, a._last_exc = a._last_exc, None
            if not isinstance(exc, Exception):  # KeyboardInterrupt, SystemExit, ...: re-raised as themselves
                raise exc
            raise QisingCallbackError(_abi.E_BACKEND, "physical QPU callback raised %s: %s"
                                      % (type(exc).__name__, exc)) from exc


def gpu_info():
    """dict of qising_gpu_probe (available = 0 in a USE_CUDA=0 build)."""
    g = _abi.GpuInfo()
    lib.qising_gpu_info_init(byref(g))
    rc = lib.qising_gpu_probe(byref(g))
    return {"status": rc, "available": g.available, "device_count": g.device_count, "device_id": g.device_id,
            "cc": (g.cc_major, g.cc_minor), "total_vram_bytes": g.total_vram_bytes,
            "free_vram_bytes": g.free_vram_bytes, "name": g.name.decode("utf-8", "replace")}


# ================================================================== models
class BQM(Handle):
    """Binary quadratic model. vartype 'spin': E = offset + sum h_i s_i + sum J_ij s_i s_j; 'binary': the QUBO
    E = offset + sum h_i x_i + sum J_ij x_i x_j. J: dict {(i, j): v}, (rows, cols, vals), scipy.sparse or dense;
    duplicate / mirrored entries are summed, diagonal entries move into the offset (s^2 = 1, x^2 = x)."""

    def __init__(self, ctx, h=None, J=None, offset=0.0, vartype="spin", num_variables=None):
        vt = _abi.check_choice("vartype", vartype, _abi.VARTYPES)
        rows, cols, vals, mn = _coo_of(J)
        if h is not None and not _is_ndarray(h):
            h = list(h)  # single-pass iterables are materialized once
        pins = []
        n = num_variables
        if n is None:
            n = max(_seq_len(h) if h is not None else 0, max(_seq_max(rows), _seq_max(cols)) + 1, mn or 0)
        elif mn is not None and mn != n:
            raise ValueError("J is %d x %d but num_variables = %r" % (mn, mn, n))
        n = _abi.check_int("num_variables", n, 0, 2 ** 31 - 1)
        pr, nr = _ptr_array(rows, c_int32, "int32", pins, "J row")
        pc, nc = _ptr_array(cols, c_int32, "int32", pins, "J col")
        pv, nv = _ptr_array(vals, c_double, "float64", pins, "J value")
        if not nr == nc == nv:
            raise ValueError("J rows / cols / values lengths differ (%d, %d, %d)" % (nr, nc, nv))
        ph = None
        if h is not None:
            ph, nh = _ptr_array(h, c_double, "float64", pins, "h")
            if nh != n:
                raise ValueError("len(h) = %d but num_variables = %d" % (nh, n))
        raw = c_void_p()
        fn = lib.qising_bqm_create_qubo_coo if vt == 1 else lib.qising_bqm_create_ising_coo
        with _Borrow(ctx):
            rc = fn(ctx.raw, n, ph, nr, pr, pc, pv, _abi.check_float("offset", offset), byref(raw))
            ctx.check(rc, "BQM")
        del pins
        self._init_handle(raw, "BQM", (ctx,))
        self.ctx = ctx

    def _free(self, raw):
        lib.qising_bqm_destroy(raw)

    @property
    def raw(self):
        self._check_usable()
        return self._raw

    def info(self):
        n, m, off, th, vt = c_int32(), c_int64(), c_double(), c_uint64(), c_int32()
        self.ctx.check(lib.qising_bqm_get_info(self.raw, byref(n), byref(m), byref(off), byref(th), byref(vt)),
                       "bqm_get_info")
        return {"num_variables": n.value, "num_couplers": m.value, "offset": off.value, "topology_hash": th.value,
                "vartype": "binary" if vt.value == 1 else "spin"}

    @property
    def num_variables(self):
        return self.info()["num_variables"]

    @property
    def vartype(self):
        return self.info()["vartype"]

    def energy(self, sample, vartype=None):
        vt = _abi.check_choice("vartype", vartype or self.vartype, _abi.VARTYPES)
        buf, pins = _spins(sample, self.num_variables)
        e = c_double()
        self.ctx.check(lib.qising_bqm_eval_energy(self.raw, vt, buf, byref(e)), "bqm_eval_energy")
        del pins
        return e.value

    def export_ising(self):
        """(h list, {(i, j): J} with i < j, offset) of the canonical spin model."""
        inf = self.info()
        n, m = inf["num_variables"], inf["num_couplers"]
        h = (c_double * max(1, n))()
        r, c = (c_int32 * max(1, m))(), (c_int32 * max(1, m))()
        j, off = (c_double * max(1, m))(), c_double()
        self.ctx.check(lib.qising_bqm_export_ising(self.raw, h, r, c, j, byref(off)), "bqm_export_ising")
        return list(h[:n]), {(r[k], c[k]): j[k] for k in range(m)}, off.value


class HUBO(Handle):
    """Higher-order model: terms {(v0, v1, ...): coefficient} in vartype 'spin' or 'binary'."""

    def __init__(self, ctx, terms, offset=0.0, vartype="spin", num_variables=None):
        vt = _abi.check_choice("vartype", vartype, _abi.VARTYPES)
        tp, tv, cf = [0], [], []
        for key, v in terms.items():
            key = tuple(key) if isinstance(key, (tuple, list)) else (key,)
            tv.extend(_int_list(i) for i in key)
            tp.append(len(tv))
            cf.append(v)
        n = num_variables if num_variables is not None else (max(tv) + 1 if tv else 0)
        n = _abi.check_int("num_variables", n, 0, 2 ** 31 - 1)
        pins = []
        ptp, _ = _ptr_array(tp, c_int64, "int64", pins, "term_ptr")
        ptv, _ = _ptr_array(tv, c_int32, "int32", pins, "term_vars")
        pcf, _ = _ptr_array(cf, c_double, "float64", pins, "coefficient")
        raw = c_void_p()
        with _Borrow(ctx):
            ctx.check(lib.qising_hubo_create(ctx.raw, n, vt, len(cf), ptp, ptv, pcf,
                                             _abi.check_float("offset", offset), byref(raw)), "HUBO")
        del pins
        self._init_handle(raw, "HUBO", (ctx,))
        self.ctx, self._n, self._vt = ctx, n, vt

    def _free(self, raw):
        lib.qising_hubo_destroy(raw)

    @property
    def raw(self):
        self._check_usable()
        return self._raw

    @property
    def num_variables(self):
        return self._n

    def energy(self, sample, vartype=None):
        vt = _abi.check_choice("vartype", vartype, _abi.VARTYPES) if vartype is not None else self._vt
        buf, pins = _spins(sample, self._n)
        e = c_double()
        self.ctx.check(lib.qising_hubo_eval_energy(self.raw, vt, buf, byref(e)), "hubo_eval_energy")
        del pins
        return e.value


# ================================================================== sample sets
_BACKEND_NAMES = {v: k for k, v in _abi.BACKENDS.items()}
_MODE_NAMES = {v: k for k, v in _abi.MODES.items()}


class SampleSetResult:
    """A copied qising_sampleset_t: samples (list of tuples, row-major), energies (exact FP64), provenance."""

    def __init__(self, samples, energies, vartype, backend, mode, flags, min_energy, chain_break_fraction,
                 mean_accept_rate, wall_time_sec, vars_fixed_presolve, info=None):
        self.samples, self.energies = samples, energies
        self.vartype, self.backend, self.mode, self.flags = vartype, backend, mode, flags
        self.min_energy, self.chain_break_fraction = min_energy, chain_break_fraction
        self.mean_accept_rate, self.wall_time_sec = mean_accept_rate, wall_time_sec
        self.vars_fixed_presolve = vars_fixed_presolve
        self.info = info or {}

    @property
    def num_reads(self):
        return len(self.samples)

    @property
    def flag_names(self):
        return [name for bit, name in sorted(_abi.FLAG_NAMES.items()) if self.flags & bit]

    def lowest(self):
        k = min(range(len(self.energies)), key=self.energies.__getitem__)
        return self.samples[k], self.energies[k]

    def to_numpy(self):
        np = _numpy()
        if np is None:
            raise ImportError("qising: SampleSetResult.to_numpy needs numpy (pip install numpy)")
        return np.array(self.samples, dtype=np.int8), np.array(self.energies, dtype=np.float64)

    def __repr__(self):
        return "SampleSetResult(reads=%d, min_energy=%r, backend=%s, flags=%s)" % (
            self.num_reads, self.min_energy, self.backend, "|".join(self.flag_names) or "0")

    @classmethod
    def _from_c(cls, p):
        s = p.contents
        R, n = s.num_reads, s.num_vars
        flat = array.array("b", ctypes.string_at(s.samples, R * n)) if R * n else array.array("b")
        samples = [tuple(flat[r * n:(r + 1) * n]) for r in range(R)]
        energies = list(s.energies[:R]) if R else []
        return cls(samples, energies, "binary" if s.vartype == 1 else "spin", _BACKEND_NAMES.get(s.backend, s.backend),
                   _MODE_NAMES.get(s.mode, s.mode), s.flags, s.min_energy, s.chain_break_fraction,
                   s.mean_accept_rate, s.wall_time_sec, s.vars_fixed_presolve)


def sample_options(**kw):
    """qising_sample_options_t from defaults plus validated overrides (backend / mode by name or value)."""
    o = _abi.SampleOptions()
    lib.qising_sample_options_init(byref(o))
    return _abi.fill_struct(o, kw, "sample options")


def _take_set(ctx, rc, out, what):
    try:
        ctx._raise_callback()
        ctx.check(rc, what)
        return SampleSetResult._from_c(out)
    finally:
        if out:
            lib.qising_sampleset_free(out)


def sample(ctx, model, **opts):
    """qising_sample_bqm / qising_sample_hubo with keyword options; returns a SampleSetResult."""
    o = sample_options(**opts)
    out = POINTER(_abi.SampleSet)()
    fn = lib.qising_sample_hubo if isinstance(model, HUBO) else lib.qising_sample_bqm
    if not isinstance(model, (BQM, HUBO)):
        raise TypeError("model must be a BQM or HUBO")
    with _Borrow(ctx, model):
        rc = fn(ctx.raw, model.raw, byref(o), byref(out))
        return _take_set(ctx, rc, out, "sample")


def embedding(ctx, bqm, graph=None):
    """Chains of the cached embedding of bqm on the registered (or given HardwareGraph) graph: list of lists."""
    p = c_void_p()
    with _Borrow(ctx, bqm):
        ctx.check(lib.qising_embedding_find_or_cache(ctx.raw, bqm.raw, byref(graph) if graph is not None else None,
                                                     byref(p)), "embedding")
        n = c_int32()
        lib.qising_embedding_get_info(p, byref(n), None, None)
        chains = []
        for i in range(n.value):
            ln, q = c_int32(), POINTER(c_int32)()
            lib.qising_embedding_get_chain(p, i, byref(ln), byref(q))
            chains.append(list(q[:ln.value]))
        return chains


# ================================================================== physical QPU adapter
class PhysicalQpuAdapter:
    """Bridges a Python annealer to QISING_BACKEND_EXT_PHYSICAL_QPU.

    sample_fn(h, couplers, j, num_reads, seed, schedule) -> num_reads rows of num_qubits spins (+-1), where h is a
    list over all qubits, couplers a list of (u, v) and j the matching coupler values (already autoscaled into the
    hardware ranges). The CFUNCTYPE body never lets a Python exception cross into C: it stores the exception,
    returns QISING_E_BACKEND, and sample() re-raises it as QisingCallbackError after the C call returns.
    """

    def __init__(self, sample_fn, num_qubits, edges, active=None, h_range=(-4.0, 4.0), j_range=(-1.0, 1.0),
                 hardware_id=0, topology_family="generic", schedule=None):
        self.sample_fn = sample_fn
        self.num_qubits = _abi.check_int("num_qubits", num_qubits, 0, 2 ** 31 - 3)
        self.edges = [(_abi.check_int("edge u", u, 0, num_qubits - 1),
                       _abi.check_int("edge v", v, 0, num_qubits - 1)) for u, v in edges]  # no int() coercion
        self.active = None if active is None else [1 if a else 0 for a in active]
        if self.active is not None and len(self.active) != num_qubits:
            raise ValueError("active mask length %d != num_qubits %d" % (len(self.active), num_qubits))
        self.h_range = (_abi.check_float("h_range lo", h_range[0]), _abi.check_float("h_range hi", h_range[1]))
        self.j_range = (_abi.check_float("j_range lo", j_range[0]), _abi.check_float("j_range hi", j_range[1]))
        self.hardware_id = _abi.check_int("hardware_id", hardware_id, 0, (1 << 64) - 1)
        self.topology_family = _abi.check_choice("topology_family", topology_family, _abi.TOPOLOGY_FAMILIES)
        self.schedule = schedule
        self.calls = 0
        self._last_exc = None
        self._thunk = _abi.PHYSICAL_QPU_FN(self._call)

    def _graph_struct(self, pins):
        g = _abi.HardwareGraph()
        lib.qising_hardware_graph_init(byref(g))
        flat = [x for e in self.edges for x in e]
        eb = (c_int32 * max(1, len(flat)))(*flat)
        pins.append(eb)
        g.num_qubits, g.num_edges, g.edges = self.num_qubits, len(self.edges), ctypes.cast(eb, POINTER(c_int32))
        if self.active is not None:
            ab = (c_uint8 * max(1, self.num_qubits))(*self.active)
            pins.append(ab)
            g.qubit_active = ctypes.cast(ab, POINTER(c_uint8))
        g.h_range[0], g.h_range[1] = self.h_range
        g.j_range[0], g.j_range[1] = self.j_range
        g.hardware_id_hash, g.topology_family = self.hardware_id, self.topology_family
        return g

    def _schedule_struct(self, pins):
        if self.schedule is None:
            return None
        s = _abi.HwSchedule()
        lib.qising_hw_schedule_init(byref(s))
        pts = list(self.schedule.get("points", []))  # single-pass iterables materialized once
        if pts:  # strict numbers: bool / str rejected, never float()-coerced (Carbon r024d RA1-3)
            t = (c_double * len(pts))(*[_abi.check_float("schedule time_us", p[0]) for p in pts])
            f = (c_double * len(pts))(*[_abi.check_float("schedule s_frac", p[1]) for p in pts])
            pins.extend((t, f))
            s.num_points, s.time_us, s.s_frac = len(pts), ctypes.cast(t, POINTER(c_double)), ctypes.cast(f, POINTER(c_double))
        for k in ("annealing_time_us", "programming_thermalization_us", "readout_thermalization_us"):
            if k in self.schedule:
                setattr(s, k, _abi.check_float(k, self.schedule[k]))
        return s

    def _call(self, user, n_phys, h, nc, uv, j, sched, reads, seed, out):
        try:
            self.calls += 1
            hl = list(h[:n_phys]) if n_phys else []
            cpl = [(uv[2 * k], uv[2 * k + 1]) for k in range(nc)]
            jl = list(j[:nc]) if nc else []
            sd = None
            if sched:
                s = sched.contents
                sd = {"annealing_time_us": s.annealing_time_us,
                      "programming_thermalization_us": s.programming_thermalization_us,
                      "readout_thermalization_us": s.readout_thermalization_us,
                      "points": [(s.time_us[k], s.s_frac[k]) for k in range(s.num_points)]}
            rows = self.sample_fn(hl, cpl, jl, reads, seed, sd)
            flat = array.array("b")
            count = 0
            for row in rows:
                if _is_ndarray(row):
                    if row.dtype.kind not in "iu":
                        raise TypeError("physical read must hold integer spins, got dtype %s" % row.dtype)
                    row = row.tolist()
                row = [_abi.check_int("physical spin", x, -1, 1) for x in row]  # bool / float rejected
                if len(row) != n_phys:
                    raise ValueError("physical read has %d spins, expected %d" % (len(row), n_phys))
                if any(x == 0 for x in row):
                    raise ValueError("physical read contains a value other than +-1")
                flat.extend(row)
                count += 1
            if count != reads:
                raise ValueError("physical sampler returned %d reads, expected %d" % (count, reads))
            if count:
                ctypes.memmove(out, flat.tobytes(), len(flat))
            return _abi.OK
        except BaseException as exc:  # never across ctypes (it would silently return 0 == QISING_OK)
            self._last_exc = exc
            return _abi.E_BACKEND


__all__ = ["QisingError", "QisingCallbackError", "Handle", "Context", "BQM", "HUBO", "SampleSetResult",
           "PhysicalQpuAdapter", "sample", "sample_options", "embedding", "gpu_info"]

