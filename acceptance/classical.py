"""Pure-stdlib classical references and equal-budget controls for the r012 acceptance suite (Python >= 3.9).

Nothing here reads a quantum result: every function is an independent classical computation on the same problem.
Vectors are lists of complex numbers; dense matrices are lists of rows.
"""
from __future__ import annotations

import cmath
import math
import random
from typing import Callable, List, Sequence, Tuple

Vec = List[complex]
Mat = List[List[complex]]


# ------------------------------------------------------------------ Pauli algebra (bit q of x/z = qubit q)
def popcount(v: int) -> int:
    return bin(v).count("1")


def pauli_apply(terms: Sequence[Tuple[int, int, float]], n: int, v: Sequence[complex]) -> Vec:
    """sum_k c_k P_k |v>, P = i^{#Y} X^x Z^z (Y = iXZ)."""
    out = [0j] * (1 << n)
    for x, z, c in terms:
        ph = (1j) ** popcount(x & z) * c
        for b, a in enumerate(v):
            if a:
                out[b ^ x] += (-ph if popcount(b & z) & 1 else ph) * a
    return out


def pauli_matrix(terms, n: int) -> Mat:
    N = 1 << n
    M = [[0j] * N for _ in range(N)]
    for x, z, c in terms:
        ph = (1j) ** popcount(x & z) * c
        for b in range(N):
            M[b ^ x][b] += -ph if popcount(b & z) & 1 else ph
    return M


def element(terms, s: int, t: int) -> complex:
    """<s| H |t>."""
    acc = 0j
    for x, z, c in terms:
        if t ^ x == s:
            ph = (1j) ** popcount(x & z) * c
            acc += -ph if popcount(t & z) & 1 else ph
    return acc


# ------------------------------------------------------------------ dense linear algebra
def dot(u: Sequence[complex], v: Sequence[complex]) -> complex:
    return sum(a.conjugate() * b for a, b in zip(u, v))


def norm(v: Sequence[complex]) -> float:
    return math.sqrt(sum(abs(a) ** 2 for a in v))


def matvec(M: Mat, v: Sequence[complex]) -> Vec:
    return [sum(a * b for a, b in zip(row, v)) for row in M]


def solve(M: Mat, b: Sequence[complex]) -> Vec:
    """Gaussian elimination with partial pivoting (copies its inputs)."""
    n = len(M)
    A = [list(r) + [b[i]] for i, r in enumerate(M)]
    for c in range(n):
        p = max(range(c, n), key=lambda r: abs(A[r][c]))
        if abs(A[p][c]) == 0.0:
            raise ZeroDivisionError("singular matrix")
        A[c], A[p] = A[p], A[c]
        for r in range(n):
            if r != c and A[r][c] != 0:
                f = A[r][c] / A[c][c]
                A[r] = [a - f * e for a, e in zip(A[r], A[c])]
    return [A[i][n] / A[i][i] for i in range(n)]


def jacobi_eigh(S: List[List[float]], sweeps: int = 100) -> Tuple[List[float], List[List[float]]]:
    """Real symmetric eigensolver. Returns (eigenvalues ascending, eigenvectors as columns of V)."""
    n = len(S)
    A = [list(map(float, r)) for r in S]
    V = [[1.0 if i == j else 0.0 for j in range(n)] for i in range(n)]
    for _ in range(sweeps):
        off = sum(A[i][j] ** 2 for i in range(n) for j in range(i + 1, n))
        if off < 1e-30 * max(1.0, sum(A[i][i] ** 2 for i in range(n))):
            break
        for p in range(n):
            for q in range(p + 1, n):
                if abs(A[p][q]) < 1e-300:
                    continue
                th = (A[q][q] - A[p][p]) / (2.0 * A[p][q])
                t = (1.0 if th >= 0 else -1.0) / (abs(th) + math.sqrt(th * th + 1.0))
                c = 1.0 / math.sqrt(t * t + 1.0)
                s = t * c
                for k in range(n):
                    a, b = A[k][p], A[k][q]
                    A[k][p], A[k][q] = c * a - s * b, s * a + c * b
                for k in range(n):
                    a, b = A[p][k], A[q][k]
                    A[p][k], A[q][k] = c * a - s * b, s * a + c * b
                for k in range(n):
                    a, b = V[k][p], V[k][q]
                    V[k][p], V[k][q] = c * a - s * b, s * a + c * b
    order = sorted(range(n), key=lambda i: A[i][i])
    return [A[i][i] for i in order], [[V[r][i] for i in order] for r in range(n)]


def hermitian_lowest(H: Mat) -> float:
    """Lowest eigenvalue of a Hermitian matrix via the real 2n x 2n embedding [[Re, -Im], [Im, Re]]."""
    n = len(H)
    if all(abs(H[i][j].imag) < 1e-15 for i in range(n) for j in range(n)):
        return jacobi_eigh([[H[i][j].real for j in range(n)] for i in range(n)])[0][0]
    R = [[0.0] * (2 * n) for _ in range(2 * n)]
    for i in range(n):
        for j in range(n):
            R[i][j] = R[i + n][j + n] = H[i][j].real
            R[i][j + n], R[i + n][j] = -H[i][j].imag, H[i][j].imag
    return jacobi_eigh(R)[0][0]


def lanczos_lowest(apply: Callable[[Vec], Vec], v0: Vec, m: int = 80) -> float:
    """Lowest eigenvalue in the Krylov space of v0 (full reorthogonalization); exact once m >= sector dimension."""
    q = [a / norm(v0) for a in v0]
    Q, alpha, beta = [q], [], []
    for k in range(m):
        w = apply(Q[-1])
        a = dot(Q[-1], w).real
        alpha.append(a)
        for u in Q:  # full reorthogonalization (twice)
            c = dot(u, w)
            w = [x - c * y for x, y in zip(w, u)]
        for u in Q:
            c = dot(u, w)
            w = [x - c * y for x, y in zip(w, u)]
        b = norm(w)
        if b < 1e-12 or k == m - 1:
            break
        beta.append(b)
        Q.append([x / b for x in w])
    n = len(alpha)
    T = [[0.0] * n for _ in range(n)]
    for i in range(n):
        T[i][i] = alpha[i]
        if i + 1 < n:
            T[i][i + 1] = T[i + 1][i] = beta[i]
    return jacobi_eigh(T)[0][0]


def subspace_lowest(terms, basis: Sequence[int]) -> float:
    """Lowest eigenvalue of H projected onto computational basis states `basis` (distinct bitstrings)."""
    B = list(basis)
    return hermitian_lowest([[element(terms, s, t) for t in B] for s in B])


def expm_ih(A_real_sym: List[List[float]], t: float) -> Mat:
    """exp(-i A t) for real symmetric A, via its eigendecomposition."""
    w, V = jacobi_eigh(A_real_sym)
    n = len(w)
    ph = [cmath.exp(-1j * l * t) for l in w]
    return [[sum(V[i][k] * ph[k] * V[j][k] for k in range(n)) for j in range(n)] for i in range(n)]


def lstsq_residual(A: Mat, cols: Sequence[Vec], b: Sequence[complex]) -> float:
    """min_c ||A (sum_k c_k cols_k) - b|| / ||b|| by modified Gram-Schmidt on the columns A cols_k."""
    W = [matvec(A, c) for c in cols]
    Q: List[Vec] = []
    for w in W:
        for u in Q:
            cc = dot(u, w)
            w = [x - cc * y for x, y in zip(w, u)]
        nw = norm(w)
        if nw > 1e-12 * max(1.0, norm(b)):
            Q.append([x / nw for x in w])
    r = list(b)
    for u in Q:
        cc = dot(u, r)
        r = [x - cc * y for x, y in zip(r, u)]
    return norm(r) / norm(b)


def fidelity(u: Sequence[complex], v: Sequence[complex]) -> float:
    return abs(dot(u, v)) ** 2 / (norm(u) ** 2 * norm(v) ** 2)


# ------------------------------------------------------------------ classical kernel controls (same split)
def rbf(a, b, gamma: float) -> float:
    return math.exp(-gamma * sum((x - y) ** 2 for x, y in zip(a, b)))


def linear(a, b) -> float:
    return sum(x * y for x, y in zip(a, b))


def krr_predict(K_train: List[List[float]], y: Sequence[float], K_test_train: List[List[float]], lam: float) -> List[float]:
    n = len(K_train)
    alpha = solve([[complex(K_train[i][j] + (lam if i == j else 0.0)) for j in range(n)] for i in range(n)],
                  [complex(v) for v in y])
    return [sum(k * a.real for k, a in zip(row, alpha)) for row in K_test_train]


def svm_predict(K: List[List[float]], y: Sequence[float], K_test_train: List[List[float]], C: float = 10.0,
                iters: int = 2000) -> List[float]:
    """Dual SVM by projected coordinate ascent on a bias-free hinge loss (deterministic sweep order)."""
    n = len(K)
    a = [0.0] * n
    for _ in range(iters):
        changed = 0.0
        for i in range(n):
            g = 1.0 - y[i] * sum(a[j] * y[j] * K[i][j] for j in range(n))
            if K[i][i] > 0:
                new = min(C, max(0.0, a[i] + g / K[i][i]))
                changed = max(changed, abs(new - a[i]))
                a[i] = new
        if changed < 1e-12:
            break
    return [sum(a[j] * y[j] * row[j] for j in range(n)) for row in K_test_train]


def nn1_predict(Xtr, ytr, Xte) -> List[float]:
    return [ytr[min(range(len(Xtr)), key=lambda m: sum((a - b) ** 2 for a, b in zip(Xtr[m], x)))] for x in Xte]


def accuracy(pred: Sequence[float], truth: Sequence[float]) -> float:
    return sum((p > 0) == (t > 0) for p, t in zip(pred, truth)) / len(truth)


def rng(seed: int) -> random.Random:
    return random.Random(seed)


# ------------------------------------------------------------------ tiny statevector simulator (independent check)
def simulate(ops: Sequence[Tuple[str, Tuple[int, ...], Tuple[float, ...]]], n: int) -> Vec:
    """ops: (gate, qubits, angles) with gate in H, X, RX, RY, RZ, CX, CZ; |0...0> start, bit q = qubit q."""
    N = 1 << n
    v = [0j] * N
    v[0] = 1.0 + 0j
    r2 = 1.0 / math.sqrt(2.0)
    for g, qs, ang in ops:
        if g in ("CX", "CZ"):
            c, t = qs
            for b in range(N):
                if (b >> c) & 1:
                    if g == "CZ" and (b >> t) & 1:
                        v[b] = -v[b]
                    elif g == "CX" and not (b >> t) & 1:
                        b1 = b | (1 << t)
                        v[b], v[b1] = v[b1], v[b]
            continue
        q = qs[0]
        if g == "H":
            m = ((r2, r2), (r2, -r2))
        elif g == "X":
            m = ((0, 1), (1, 0))
        elif g == "RY":
            cth, sth = math.cos(ang[0] / 2), math.sin(ang[0] / 2)
            m = ((cth, -sth), (sth, cth))
        elif g == "RX":
            cth, sth = math.cos(ang[0] / 2), math.sin(ang[0] / 2)
            m = ((cth, -1j * sth), (-1j * sth, cth))
        elif g == "RZ":
            m = ((cmath.exp(-0.5j * ang[0]), 0), (0, cmath.exp(0.5j * ang[0])))
        else:
            raise ValueError(g)
        bit = 1 << q
        for b in range(N):
            if not b & bit:
                a0, a1 = v[b], v[b | bit]
                v[b], v[b | bit] = m[0][0] * a0 + m[0][1] * a1, m[1][0] * a0 + m[1][1] * a1
    return v


def expectation(terms, n: int, v: Sequence[complex]) -> float:
    return dot(v, pauli_apply(terms, n, v)).real
