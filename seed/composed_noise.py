"""
composed_noise.py - pre-composed thermal relaxation + depolarizing noise, anchored to a
measured average gate infidelity (noise model of arXiv:1909.02611, Suppl. Note III.C).

Every composed one-qubit channel here is described by three numbers:

    u = P(0 -> 1),   d = P(1 -> 0),   c = factor multiplying the coherences rho_01, rho_10

Column-major superoperator, vec(rho) = (rho00, rho10, rho01, rho11):

        [ 1-u  0  0   d  ]
    S = [  0   c  0   0  ]        average gate infidelity = (u + d + 2(1-c)) / 6
        [  0   0  c   0  ]
        [  u   0  0  1-d ]

Conventions
  * eps is the AVERAGE gate infidelity (what Qiskit calls the gate error). If you have a
    process (entanglement) infidelity e, use eps = e * dim / (dim + 1).
  * T2 is the total T2, not T_phi. Any 0 < T2 <= 2*T1 works, with no special cases.
  * p is the paper's / Qiskit's depolarizing parameter, E(rho) = (1-p) rho + p I/dim, lam = 1-p.
    The `prob` of DepolarizingNoise in Qulacs and Scaluq is 3p/4, that of
    TwoQubitDepolarizingNoise in Qulacs is 15p/16.
  * Two-qubit matrices are little-endian: the first qubit listed is the low bit.
"""
from __future__ import annotations

from dataclasses import dataclass
import numpy as np

I2 = np.eye(2, dtype=complex)


# --------------------------------------------------------------------------- the channel
@dataclass(frozen=True)
class Channel:
    u: float
    d: float
    c: float

    @property
    def infidelity(self) -> float:
        """Average gate infidelity of this channel alone."""
        return (self.u + self.d + 2 * (1 - self.c)) / 6

    def superop(self) -> np.ndarray:
        """4x4 matrix acting on column-major vec(rho)."""
        u, d, c = self.u, self.d, self.c
        return np.array([[1 - u, 0, 0, d], [0, c, 0, 0], [0, 0, c, 0], [u, 0, 0, 1 - d]], dtype=complex)

    def kraus(self) -> list[np.ndarray]:
        """Minimal Kraus set (at most 4) whose first element is sqrt(w) * identity."""
        A, D, c = 1 - self.u, 1 - self.d, self.c
        s = A + D - 2 * c
        if s < 1e-15:  # no dephasing at all: K1 vanishes
            w, K1 = c, np.zeros((2, 2), complex)
        else:
            w = max((A * D - c * c) / s, 0.0)
            K1 = np.diag([A - c, c - D]).astype(complex) / np.sqrt(s)
        ks = [
            np.sqrt(w) * I2,
            K1,
            np.sqrt(max(self.u, 0.0)) * np.array([[0, 0], [1, 0]], complex),
            np.sqrt(max(self.d, 0.0)) * np.array([[0, 1], [0, 0]], complex),
        ]
        return [ks[0]] + [k for k in ks[1:] if np.abs(k).max() > 1e-12]

    def pauli_twirl(self) -> list[float]:
        """[pI, pX, pY, pZ]: same average infidelity, but the decay towards |0> is lost."""
        zz = 1 - self.u - self.d
        px = (1 - zz) / 4
        pz = (1 + zz - 2 * self.c) / 4
        return [1 - 2 * px - pz, px, px, pz]


def compose(t, T1, T2, lam=1.0, pe=0.0, order="depol_first") -> Channel:
    """Compose relaxation over time t with a depolarizing channel of strength p = 1 - lam.

    order="depol_first": E_relax o E_depol, what Qiskit Aer does.
    order="relax_first": E_depol o E_relax.
    The infidelity is the same for both; only the pull towards |0> differs, by p(1-e^{-t/T1}).
    """
    if not 0 < T2 <= 2 * T1 * (1 + 1e-12):
        raise ValueError(f"need 0 < T2 <= 2*T1, got T1={T1}, T2={T2}")
    a, b = np.exp(-t / T1), np.exp(-t / T2)
    shift = (1 - 2 * pe) * (1 - a)
    if order == "relax_first":
        shift *= lam
    elif order != "depol_first":
        raise ValueError(order)
    return Channel((1 - shift - lam * a) / 2, (1 + shift - lam * a) / 2, lam * b)


# --------------------------------------------------------------------- the infidelity anchor
class CoherenceLimited(ValueError):
    """T1/T2 alone already give more infidelity than the measured value."""


def _s(t, T1, T2):
    return np.exp(-t / T1) + 2 * np.exp(-t / T2)


def relaxation_floor(t, *T1T2) -> float:
    """Average gate infidelity from relaxation alone, for one or two (T1, T2) pairs."""
    dim = 2 ** len(T1T2)
    f_pro = np.prod([(1 + _s(t, *q)) / 4 for q in T1T2])
    return dim / (dim + 1) * (1 - f_pro)


def _feasible_time(eps, t, qubits, on_infeasible):
    """Return the relaxation time to use, or None when the depolarizing part must be zero."""
    floor = relaxation_floor(t, *qubits)
    if eps >= floor:
        return t, False
    msg = (f"measured infidelity {eps:.3e} is below the T1/T2 floor {floor:.3e}: no physical "
           f"depolarizing strength can match it")
    if on_infeasible == "raise":
        raise CoherenceLimited(msg + ". Pass on_infeasible='clip' or 'rescale'.")
    if on_infeasible == "clip":  # Aer: keep T1/T2, drop the depolarizing part, miss the anchor
        return t, True
    if on_infeasible == "rescale":  # hit the anchor by shortening the effective relaxation time
        lo, hi = 0.0, t
        for _ in range(200):
            mid = (lo + hi) / 2
            lo, hi = (mid, hi) if relaxation_floor(mid, *qubits) < eps else (lo, mid)
        return (lo + hi) / 2, True
    raise ValueError(on_infeasible)


def one_qubit_noise(eps, t, T1, T2, pe=0.0, order="depol_first", on_infeasible="raise") -> Channel:
    """Composed channel after a one-qubit gate; its average infidelity equals eps."""
    t, clipped = _feasible_time(eps, t, [(T1, T2)], on_infeasible)
    lam = 1.0 if clipped else 3 * (1 - 2 * eps) / _s(t, T1, T2)
    return compose(t, T1, T2, lam, pe, order)


def pair_noise_local(eps, t, qj, qk, pe=(0.0, 0.0), order="depol_first", on_infeasible="raise"):
    """Independent channels on j and k after a two-qubit gate, with one common depolarizing
    strength chosen so that the PAIR has average infidelity eps. qj = (T1, T2) of qubit j."""
    t, clipped = _feasible_time(eps, t, [qj, qk], on_infeasible)
    if clipped:
        lam = 1.0
    else:
        sj, sk = _s(t, *qj), _s(t, *qk)
        lam = (-(sj + sk) + np.sqrt((sj + sk) ** 2 + 4 * sj * sk * (15 - 20 * eps))) / (2 * sj * sk)
    return compose(t, *qj, lam, pe[0], order), compose(t, *qk, lam, pe[1], order)


def pair_noise_correlated(eps, t, qj, qk, pe=(0.0, 0.0), on_infeasible="raise"):
    """The paper's / Aer's version: (p2, relax_j, relax_k). Apply a genuine two-qubit
    depolarizing channel of strength p2 first, then the relaxation channels."""
    t, clipped = _feasible_time(eps, t, [qj, qk], on_infeasible)
    if clipped:
        p2 = 0.0
    else:
        p2 = 1 - 5 * (3 - 4 * eps) / ((1 + _s(t, *qj)) * (1 + _s(t, *qk)) - 1)
    return p2, compose(t, *qj, pe=pe[0]), compose(t, *qk, pe=pe[1])


# ------------------------------------------------------------ superoperators (column-major)
def superop(kraus) -> np.ndarray:
    """sum_i conj(K_i) (x) K_i. Also use it for a unitary: superop([U])."""
    return sum(np.kron(np.conj(k), k) for k in map(np.asarray, kraus))


def superop_pair(ch_j: Channel, ch_k: Channel) -> np.ndarray:
    """16x16 superoperator of ch_j on the low qubit and ch_k on the high qubit."""
    return superop([np.kron(kk, kj) for kk in ch_k.kraus() for kj in ch_j.kraus()])


def superop_depol2(p2) -> np.ndarray:
    v = np.eye(4).reshape(-1)
    return ((1 - p2) * np.eye(16) + p2 * np.outer(v, v) / 4).astype(complex)


def vec_targets(qubits, n) -> list[int]:
    """Qubits of a 2n-qubit state vector that a superoperator on `qubits` acts on
    (row index of rho = qubits 0..n-1, column index = qubits n..2n-1)."""
    return list(qubits) + [q + n for q in qubits]


def compile_vectorized(ops, n):
    """Turn a noisy n-qubit circuit into the shortest list of 4x4 matrices on a 2n-qubit vector.

    ops: sequence of (U, qubits, channels) in circuit order, one Channel (or None) per qubit.
    Returns [(matrix, targets), ...]. All one-qubit gates, their noise and the noise of the
    previous two-qubit gate collapse into one 4x4 per qubit between two-qubit gates."""
    acc, out = {}, []

    def flush(q):
        if q in acc:
            out.append((acc.pop(q), vec_targets([q], n)))

    for U, qubits, channels in ops:
        U = np.asarray(U, complex)
        if len(qubits) == 1:
            q, = qubits
            acc[q] = superop([U]) @ acc.get(q, np.eye(4))
        else:
            for q in qubits:
                flush(q)
            out.append((U, list(qubits)))
            out.append((U.conj(), [q + n for q in qubits]))
        for q, ch in zip(qubits, channels or ()):
            if ch is not None:
                acc[q] = ch.superop() @ acc.get(q, np.eye(4))
    for q in list(acc):
        flush(q)
    return out


def average_infidelity(S) -> float:
    """Average gate infidelity of a superoperator (of the noise alone, without the gate)."""
    dim = round(np.sqrt(S.shape[0]))
    return dim / (dim + 1) * (1 - np.trace(S).real / dim ** 2)


# ----------------------------------------------------------------------- simulator adapters
def qulacs_superop_gate(S, qubits, n):
    """Superoperator as a dense matrix gate on qulacs.QuantumState(2n)."""
    from qulacs.gate import DenseMatrix
    return DenseMatrix(vec_targets(qubits, n), S)


def scaluq_superop_gate(S, qubits, n):
    """Superoperator as a dense matrix gate on scaluq StateVector(2n)."""
    import scaluq
    return scaluq.default.f64.gate.DenseMatrix(vec_targets(qubits, n), np.ascontiguousarray(S))


def qulacs_cptp_gate(ch: Channel, q: int):
    """Plain CPTP gate. The faster choice on qulacs.DensityMatrix."""
    from qulacs.gate import CPTP, DenseMatrix
    return CPTP([DenseMatrix(q, k) for k in ch.kraus()])


def qulacs_noise_gate(ch: Channel, q: int):
    """The faster choice on QuantumState: with probability w it does nothing at all, so most
    shots never touch the state. Same channel as qulacs_cptp_gate, also on DensityMatrix."""
    from qulacs.gate import CPTP, DenseMatrix, Identity, Probabilistic
    k0, *rest = ch.kraus()
    w = abs(k0[0, 0]) ** 2
    if not rest or 1 - w < 1e-15:
        return Identity(q)
    # likeliest first: Qulacs applies Kraus operators in turn until the sampled one is reached
    rest = sorted(rest, key=lambda k: -np.linalg.norm(k))
    return Probabilistic([w, 1 - w], [Identity(q), CPTP([DenseMatrix(q, k / np.sqrt(1 - w)) for k in rest])])


def scaluq_noise_gate(ch: Channel, q: int):
    """Scaluq has no CPTP gate, so sample K_i with the fixed probability p_i = tr(K_i^dag K_i)/2
    and apply K_i/sqrt(p_i). States come out unnormalized: average <psi|O|psi> WITHOUT
    normalizing. That average is exact in expectation, on StateVector and StateVectorBatched."""
    import scaluq
    g = scaluq.default.f64.gate
    ks = ch.kraus()
    p = [np.linalg.norm(k) ** 2 / 2 for k in ks]
    gates = [g.I()] + [g.DenseMatrix([q], np.ascontiguousarray(k / np.sqrt(pi))) for k, pi in zip(ks[1:], p[1:])]
    p[0] = 1 - sum(p[1:])
    return g.Probabilistic(p, gates)
