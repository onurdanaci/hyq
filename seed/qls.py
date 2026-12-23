"""Thin Python layer: builds the measurement circuits once, then hands a C function pointer to EPANET.

    q = QLS(hw, nq=3, shots=200, refine_tol=1e-2)   # hw: a noisy_core.Hardware table for nq qubits
    x = q.solve(A, b)                       # any symmetric positive definite A
    q.attach(epanet_library)                # ENsetlinearsolver on EPANET's default project; no Python in the loop
"""
import ctypes as C, subprocess
import numpy as np, scipy.sparse as sp
import noisy_core as nc

D, I = nc.D, nc.I
CB = C.CFUNCTYPE(C.c_int, C.c_int, I, I, D, D, D, C.c_void_p)
_lib = None


def lib():
    global _lib
    if _lib is None:
        nc._core()
        L = C.CDLL(nc._build("libqls.so", ["qls.cpp", "libnoisycore.so"], nc.cxx("qls.cpp", "libqls.so", "libnoisycore.so")))
        L.qls_new.restype = C.c_void_p; L.qls_new.argtypes = [C.c_int, C.c_int, C.POINTER(C.c_void_p), I, C.c_int, D, D]
        L.qls_free.argtypes = [C.c_void_p]; L.qls_stats.argtypes = [C.c_void_p, D]; L.qls_set.argtypes = [C.c_void_p, C.POINTER(_Opt)]
        L.qls_ansatz.argtypes = L.qls_tomography.argtypes = [C.c_void_p, D, D]
        L.qls_callback.argtypes = [C.c_int, I, I, D, D, D, C.c_void_p]
        _lib = L
    return _lib


class _Opt(C.Structure):
    _fields_ = [(k, C.c_int) for k in "max_deg iters max_refine train starts recycle undo_readout purify".split()] + [(k, C.c_double) for k in "strong inner_tol refine_tol shots".split()] + [("seed", C.c_longlong)]


def circuits(nq, ncz):
    """RY on all qubits, then CZ gates on alternating bonds with RY on both ends (real amplitudes), then the basis change
    for each XOR mask. Reaches every real state from 3 CZ on 3 qubits and 7 CZ on 4 qubits."""
    bonds = [q for _ in range(ncz + 1) for s in (0, 1) for q in range(s, nq - 1, 2)][:ncz]
    base, k = [("ry", [q], q) for q in range(nq)], nq
    for q in bonds:
        base += [("cz", [q, q + 1]), ("ry", [q], k), ("ry", [q + 1], k + 1)]; k += 2
    out = []
    for m in range(2 ** nq):
        b = [q for q in range(nq) if m >> q & 1]
        out.append(base + [("cx", [b[0], q]) for q in b[1:]] + ([("h", [b[0]])] if b else []))
    return out, k


class QLS:
    """nq: qubits for the core (classical elimination stops at 2**nq nodes). train: "exact" trains the angles on the ansatz
    state and measures only the result on the (noisy) device, "device" runs every cost evaluation there, "none" is a control."""
    def __init__(self, hw, nq=3, cz=None, noise=True, twirl=True, idle=False, dd=False, readout=True, shots=0, max_deg=2, strong=.9, train="exact", starts=30,
                 iters=40, inner_tol=.01, refine_tol=1e-6, max_refine=60, recycle=False, undo_readout=True, purify=True, seed=1, level=3):
        cz = {1: 0, 2: 1, 3: 4, 4: 9}[nq] if cz is None else cz
        cs, self.nparams = circuits(nq, cz); self.native = [nc.transpile(c, nq, hw, level) for c in cs]
        self.jobs = [nc.Job(c, [({0: "Z"}, 1.)], hw, noise=noise, twirl=twirl, idle=idle, dd=dd, readout=readout) for c in self.native]
        lay = np.concatenate([c.layout for c in self.native]).astype(np.int32); self.hw, self.nq = hw, nq; L = lib()
        self._free = L.qls_free
        self._q = L.qls_new(nq, cz, (C.c_void_p * len(cs))(*[j._j for j in self.jobs]), nc._i(lay), hw.n, nc._d(hw.ro_u), nc._d(hw.ro_d))
        L.qls_set(self._q, _Opt(max_deg, iters, max_refine, {"device": 0, "exact": 1, "none": 2}[train], starts, recycle, undo_readout and readout, purify, strong, inner_tol, refine_tol, float(shots), seed))

    def solve(self, A, b):
        A = sp.csc_matrix(A); A.sort_indices(); p, r, v = A.indptr.astype(np.int32), A.indices.astype(np.int32), A.data.astype(float)
        b = np.ascontiguousarray(b, float); x = np.zeros(len(b))
        if lib().qls_callback(len(b), nc._i(p), nc._i(r), nc._d(v), nc._d(b), nc._d(x), self._q):
            raise RuntimeError("matrix is not positive definite")
        return x

    def attach(self, epanet, mode=1):
        """mode 1 hands over the scaled correction system, which is what a low-precision solver needs."""
        f = epanet.ENsetlinearsolver; f.argtypes = [C.c_void_p, C.c_void_p, C.c_int]
        return f(C.cast(lib().qls_callback, C.c_void_p), self._q, mode)

    def stats(self):
        """Counters since the last call. rule_core: nodes left when the exact elimination rules stop; mean_residual: of single VQLS runs;
        max_kappa: worst condition number of a scaled core. Runs stall once kappa times the state error of the device nears 1."""
        o = np.zeros(11); lib().qls_stats(self._q, nc._d(o)); return dict(zip("solves core_solves rule_core max_core vqls_runs circuits shots unfinished worst_residual mean_residual max_kappa".split(), o.tolist()))

    def ansatz(self, theta):
        t, v = np.ascontiguousarray(theta, float), np.zeros(2 ** self.nq); lib().qls_ansatz(self._q, nc._d(t), nc._d(v)); return v

    def tomography(self, theta):
        t, v = np.ascontiguousarray(theta, float), np.zeros(4 ** self.nq); lib().qls_tomography(self._q, nc._d(t), nc._d(v)); return v.reshape(2 ** self.nq, -1)

    def __del__(self):
        if getattr(self, "_q", None):
            self._free(self._q); self._q = None
