"""Noisy-circuit simulation in the Pauli basis, with twirling and gate folding done offline.

    r, info = run(ops, n, fold=3, twirl=True)
    expval(r, {0: "Z", 1: "Z"})                 # <Z0 Z1>: one array lookup

ops: sequence of (U, qubits, noise) in circuit order; first qubit listed = low bit of U.
noise: None, one composed_noise.Channel per qubit, or (two-qubit gates) a 16x16 column-major superoperator.
fold (odd) folds two-qubit gates only, G -> G (G^dag G)^((fold-1)/2). twirl=True replaces the noise of
each two-qubit CLIFFORD gate by its exact Pauli-twirl average (infinitely many random instances).
Compiles pauli_engine.cpp with g++ on first use (Linux and macOS, OpenMP). Double precision, CPU.
"""
import ctypes, os, subprocess
import numpy as np
from composed_noise import superop, superop_pair

_here = os.path.dirname(os.path.abspath(__file__))
_so, _src = os.path.join(_here, "libpauli.so"), os.path.join(_here, "pauli_engine.cpp")
P1 = [np.eye(2), np.array([[0, 1], [1, 0]]), np.array([[0, -1j], [1j, 0]]), np.diag([1, -1])]
_V = {1: np.array([p.T.reshape(-1) for p in P1]).T,
      2: np.array([np.kron(P1[i >> 2], P1[i & 3]).T.reshape(-1) for i in range(16)]).T}


def _lib():
    if not os.path.exists(_so) or os.path.getmtime(_so) < os.path.getmtime(_src):
        from noisy_core import cxx
        subprocess.check_call(cxx("pauli_engine.cpp", "libpauli.so"), cwd=_here)
    f = ctypes.CDLL(_so).pauli_run
    f.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int] + [ctypes.c_void_p] * 3 + [ctypes.c_int]
    f.restype = ctypes.c_int
    return f


def ptm(S):
    """Column-major superoperator (4x4 or 16x16) -> real Pauli transfer matrix."""
    V = _V[1 if len(S) == 4 else 2]
    R = (V.conj().T @ S @ V).real / (2 if len(S) == 4 else 4)
    R[abs(R) < 1e-15] = 0
    return R


def is_monomial(R):
    return bool(np.all((abs(R) > 1e-12).sum(1) <= 1))


def compile_ops(ops, fold=1, twirl=False):
    if fold < 1 or fold % 2 == 0:
        raise ValueError("fold must be odd and positive")
    acc, out = {}, []
    for U, qubits, noise in ops:
        G = ptm(superop([np.asarray(U, complex)]))
        if len(qubits) == 1:
            q, = qubits
            if noise is not None and noise[0] is not None:
                G = ptm(noise[0].superop()) @ G
            acc[q] = G @ acc.get(q, np.eye(4))
            continue
        out += [(1, (q, 0), acc.pop(q)) for q in qubits if q in acc]
        local = noise is not None and not isinstance(noise, np.ndarray)
        if local and not twirl and fold == 1:             # cheapest exact form: gate, then two local channels
            out.append((2 if is_monomial(G) else 3, tuple(qubits), G))
            for q, ch in zip(qubits, noise):
                if ch is not None:
                    acc[q] = ptm(ch.superop())
            continue
        N = np.eye(16) if noise is None else ptm(superop_pair(*noise) if local else noise)
        if twirl:
            if not is_monomial(G):
                raise ValueError("Pauli twirling needs a Clifford two-qubit gate")
            N = np.diag(np.diag(N))
        M = N @ G
        M = M @ np.linalg.matrix_power(N @ G.T @ M, (fold - 1) // 2)
        out.append((2 if is_monomial(M) else 3, tuple(qubits), M))
    return out + [(1, (q, 0), m) for q, m in acc.items()]


def initial_state(n):
    """|0...0>: r_P = 1 for every P made of I and Z only."""
    r = np.ones(1)
    for _ in range(n):
        r = np.kron(r, [1., 0., 0., 1.])
    return r


def run_compiled(comp, n, r=None, k=6):
    r = initial_state(n) if r is None else r
    if r.dtype != np.float64 or r.shape != (4 ** n,) or not r.flags.c_contiguous:
        raise ValueError("r must be a contiguous float64 array of length 4**n")
    if any(not 0 <= q < n for kd, qs, _ in comp for q in qs[:1 if kd == 1 else 2]):
        raise ValueError("qubit index out of range")
    mats = np.zeros((len(comp), 256))
    for row, (kind, _, M) in zip(mats, comp):
        if kind == 2:
            src = abs(M).argmax(1); row[:16] = src; row[16:32] = M[np.arange(16), src]
        else:
            row[:M.size] = M.reshape(-1)
    kinds = np.array([c[0] for c in comp], np.int32); qs = np.array([c[1] for c in comp], np.int32)
    return r, _lib()(r.ctypes.data, n, len(comp), kinds.ctypes.data, qs.ctypes.data, mats.ctypes.data, k)


def run(ops, n, fold=1, twirl=False, k=6):
    comp = compile_ops(ops, fold, twirl)
    r, passes = run_compiled(comp, n, k=k)
    return r, {"gates": len(ops), "fused_ops": len(comp), "memory_passes": passes}


def expval(r, pauli):
    """Expectation value of a Pauli string given as {qubit: 'X'|'Y'|'Z'}."""
    return r[sum("IXYZ".index(p) << 2 * q for q, p in pauli.items())]


def density_matrix(r, n):
    """For checks on small n only."""
    T = np.array(P1) / 2                                    # (P, row, col)
    t = r.reshape((4,) * n).astype(complex)                 # axes: qubit n-1 ... 0
    for _ in range(n):
        t = np.tensordot(t, T, axes=(0, 0))                 # appends (row, col) of qubit n-1, then n-2, ...
    return t.transpose(list(range(0, 2 * n, 2)) + list(range(1, 2 * n, 2))).reshape(2 ** n, 2 ** n)
