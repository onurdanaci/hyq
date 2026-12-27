"""Linear solver, binary / L0 least squares and LNS over the qising samplers (standard library only).

Matrices: scipy.sparse (zero-copy for canonical CSR with int64 indptr, int32 indices, float64 data; otherwise
one conversion), a 2-D ndarray, a dense list of lists, or a CSR tuple (n_rows, n_cols, indptr, indices, data).
All paths produce the same canonical CSR (row-major, ascending columns, duplicates summed), so results are
bitwise identical whichever container the caller uses.
"""

from ctypes import POINTER, byref, c_double, c_int8, c_int32, c_int64, c_void_p

from . import _abi
from ._abi import lib
from .core import BQM, Handle, QisingError, SampleSetResult, _Borrow, _is_ndarray, _numpy, _ptr_array, _take_set, \
    sample_options


class Csr:
    """Canonical CSR view. Buffers stay referenced by this object for as long as C may read them."""

    def __init__(self, n_rows, n_cols, indptr, indices, data):
        self.n_rows, self.n_cols = n_rows, n_cols
        self.indptr, self.indices, self.data = indptr, indices, data

    @property
    def nnz(self):
        return len(self.indices)


def as_csr(A):
    """Csr from scipy.sparse, a 2-D ndarray, a dense list of lists or a CSR tuple."""
    if isinstance(A, Csr):
        return A
    if hasattr(A, "tocsr") and hasattr(A, "shape"):  # scipy.sparse: zero-copy when already canonical / typed
        np = _numpy()
        c = A.tocsr()
        if not c.has_canonical_format:
            c = c.copy()
            c.sum_duplicates()
        return Csr(int(c.shape[0]), int(c.shape[1]), np.ascontiguousarray(c.indptr, np.int64),
                   np.ascontiguousarray(c.indices, np.int32), np.ascontiguousarray(c.data, np.float64))
    if _is_ndarray(A):
        np = _numpy()
        if A.ndim != 2:
            raise ValueError("dense matrix must be two-dimensional")
        m, n = A.shape
        rows, cols = np.nonzero(A)
        counts = np.bincount(rows, minlength=m)
        indptr = np.zeros(m + 1, np.int64)
        np.cumsum(counts, out=indptr[1:])
        return Csr(int(m), int(n), indptr, cols.astype(np.int32), np.ascontiguousarray(A[rows, cols], np.float64))
    if isinstance(A, tuple) and len(A) == 5:
        return Csr(_abi.check_int("n_rows", A[0], 0, 2 ** 31 - 1), _abi.check_int("n_cols", A[1], 0, 2 ** 31 - 1),
                   A[2], A[3], A[4])
    if isinstance(A, (list, tuple)):
        m = len(A)
        n = len(A[0]) if m else 0
        indptr, indices, data = [0], [], []
        for i, row in enumerate(A):
            if len(row) != n:
                raise ValueError("ragged dense matrix (row %d)" % i)
            for j, v in enumerate(row):
                if v != 0:
                    indices.append(j)
                    data.append(_abi.check_float("A[%d][%d]" % (i, j), v))
            indptr.append(len(indices))
        return Csr(m, n, indptr, indices, data)
    raise TypeError("unsupported matrix container %r" % type(A).__name__)


def _vec_out(n, like):
    """FP64 output buffer: an ndarray when the caller passed ndarrays, else a ctypes array."""
    if _is_ndarray(like):
        np = _numpy()
        return np.zeros(n, np.float64)
    return (c_double * max(1, n))()


def _vec_ptr(v):
    if _is_ndarray(v):
        return v.ctypes.data_as(POINTER(c_double))
    return v


def _vec_list(v, n):
    return v if _is_ndarray(v) else list(v[:n])


class LinsolveResult:
    def __init__(self, st):
        self.status, self.outer_iters, self.flags = st.status, st.outer_iters, st.flags
        self.num_logical_spins, self.num_couplers = st.num_logical_spins, st.num_couplers
        self.rel_residual, self.final_box_delta = st.rel_residual, st.final_box_delta
        self.min_ising_energy, self.mean_accept_rate = st.min_ising_energy, st.mean_accept_rate
        self.wall_time_sec = st.wall_time_sec

    @property
    def converged(self):
        return self.status == 0

    def as_dict(self):
        return dict(self.__dict__)

    def __repr__(self):
        return "LinsolveResult(status=%d, outer_iters=%d, rel_residual=%.3e)" % (
            self.status, self.outer_iters, self.rel_residual)


def linsolve_options(sample=None, **kw):
    """qising_linsolve_options_t: solver fields as keywords, inner sampler fields as the dict `sample`."""
    o = _abi.LinsolveOptions()
    lib.qising_linsolve_options_init(byref(o))
    _abi.fill_struct(o, kw, "linsolve options")
    if sample:
        _abi.fill_struct(o.inner_sample_opts, sample, "inner sample options")
    return o


class LinearSolver(Handle):
    """qising_linsolver_t: analyse a pattern once (encoding, embedding), then solve many value sets on it."""

    def __init__(self, ctx, sample=None, **opts):
        self._opts = linsolve_options(sample, **opts)
        raw = c_void_p()
        with _Borrow(ctx):
            ctx.check(lib.qising_linsolver_create(ctx.raw, byref(self._opts), byref(raw)), "linsolver_create")
        self._init_handle(raw, "LinearSolver", (ctx,))
        self.ctx = ctx
        self._shape = None

    def _free(self, raw):
        lib.qising_linsolver_destroy(raw)

    def analyze(self, A):
        a = as_csr(A)
        pins = []
        ip, _ = _ptr_array(a.indptr, c_int64, "int64", pins, "indptr")
        ix, _ = _ptr_array(a.indices, c_int32, "int32", pins, "indices")
        with _Borrow(self, self.ctx):
            self.ctx.check(lib.qising_linsolver_analyze_csr(self._raw, a.n_rows, a.n_cols, ip, ix), "linsolver_analyze")
            self.ctx._raise_callback()
        del pins
        self._shape = (a.n_rows, a.n_cols, a.nnz)
        return self

    def solve(self, A, b, x0=None):
        """x (ndarray when b is one, else list) and a LinsolveResult. A must have the analysed pattern."""
        a = as_csr(A)
        if self._shape is None:
            self.analyze(a)
        if (a.n_rows, a.n_cols, a.nnz) != self._shape:
            raise ValueError("matrix pattern %r differs from the analysed %r" % ((a.n_rows, a.n_cols, a.nnz), self._shape))
        pins = []
        pv, _ = _ptr_array(a.data, c_double, "float64", pins, "values")
        pb, nb = _ptr_array(b, c_double, "float64", pins, "b")
        if nb != a.n_rows:
            raise ValueError("len(b) = %d but A has %d rows" % (nb, a.n_rows))
        x = _vec_out(a.n_cols, b)
        if x0 is not None:
            vals = list(x0)
            if len(vals) != a.n_cols:
                raise ValueError("len(x0) = %d but A has %d columns" % (len(vals), a.n_cols))
            for i, v in enumerate(vals):
                x[i] = _abi.check_float("x0", v)
        st = _abi.LinsolveStats()
        lib.qising_linsolve_stats_init(byref(st))
        with _Borrow(self, self.ctx):
            rc = lib.qising_linsolver_solve_csr(self._raw, pv, pb, _vec_ptr(x), 1 if x0 is not None else 0, byref(st))
            self.ctx._raise_callback()
            self.ctx.check(rc, "linsolver_solve")
        del pins
        return _vec_list(x, a.n_cols), LinsolveResult(st)

    def topology(self):
        n, m, h = c_int32(), c_int64(), _abi.c_uint64()
        with _Borrow(self):
            rc = lib.qising_linsolver_get_topology(self._raw, byref(n), byref(m), byref(h))
        if rc < 0:
            raise QisingError(rc, "linsolver_get_topology: call analyze() first")
        return {"num_logical_spins": n.value, "num_couplers": m.value, "topology_hash": h.value}


def solve_linear(ctx, A, b, x0=None, sample=None, **opts):
    """One-shot Ax = b (or min ||Ax - b||); returns (x, LinsolveResult)."""
    with LinearSolver(ctx, sample, **opts) as s:
        return s.analyze(A).solve(A, b, x0)


def binary_least_squares(ctx, A, b, l0_penalty=0.0, **sample_opts):
    """min ||A x - b||^2 + l0_penalty |x|_0 over x in {0, 1}^n: (x list, residual norm, SampleSetResult)."""
    a = as_csr(A)
    pins = []
    ip, _ = _ptr_array(a.indptr, c_int64, "int64", pins, "indptr")
    ix, _ = _ptr_array(a.indices, c_int32, "int32", pins, "indices")
    pv, _ = _ptr_array(a.data, c_double, "float64", pins, "values")
    pb, nb = _ptr_array(b, c_double, "float64", pins, "b")
    if nb != a.n_rows:
        raise ValueError("len(b) = %d but A has %d rows" % (nb, a.n_rows))
    o = sample_options(**sample_opts)
    xo = (c_int8 * max(1, a.n_cols))()
    res = c_double()
    out = POINTER(_abi.SampleSet)()
    with _Borrow(ctx):
        rc = lib.qising_solve_binary_least_squares_csr(ctx.raw, a.n_rows, a.n_cols, ip, ix, pv, pb,
                                                       _abi.check_float("l0_penalty", l0_penalty), byref(o), xo,
                                                       byref(res), byref(out))
        ss = _take_set(ctx, rc, out, "binary_least_squares")
    del pins
    return list(xo[:a.n_cols]), res.value, ss


def lns(ctx, bqm, subproblem_size, max_iters, **sample_opts):
    """Large-neighbourhood search; returns the best read as a SampleSetResult."""
    if not isinstance(bqm, BQM):
        raise TypeError("bqm must be a qising.BQM")
    o = sample_options(**sample_opts)
    out = POINTER(_abi.SampleSet)()
    with _Borrow(ctx, bqm):
        rc = lib.qising_solve_bqm_lns(ctx.raw, bqm.raw, _abi.check_int("subproblem_size", subproblem_size, 1, 2 ** 31 - 1),
                                      _abi.check_int("max_iters", max_iters, 0, 2 ** 31 - 1), byref(o), byref(out))
        return _take_set(ctx, rc, out, "lns")


__all__ = ["Csr", "as_csr", "LinearSolver", "LinsolveResult", "linsolve_options", "solve_linear",
           "binary_least_squares", "lns", "SampleSetResult"]
