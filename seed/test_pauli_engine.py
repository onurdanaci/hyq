"""Checks the Pauli-basis engine against qulacs.DensityMatrix, and offline twirling/folding against
literally running every folded gate and averaging over all 16 twirls."""
import numpy as np, qulacs
from qulacs.gate import DenseMatrix, CPTP
from scipy.stats import unitary_group
import composed_noise as cn, pauli_engine as pe

CX = np.array([[1, 0, 0, 0], [0, 0, 0, 1], [0, 0, 1, 0], [0, 1, 0, 0]], complex)
CZ = np.diag([1, 1, 1, -1]).astype(complex)
P2 = [np.kron(b, a) for b in pe.P1 for a in pe.P1]


def circuit(n, count, rs, clifford):
    ops = []
    for _ in range(count):
        T = [(rs.uniform(50, 150), rs.uniform(30, 90)) for _ in range(2)]
        ops.append((unitary_group.rvs(2, random_state=rs), [int(rs.randint(n))], [cn.one_qubit_noise(2e-3, .05, *T[0])]))
        if n > 1:
            U = (CX, CZ)[rs.randint(2)] if clifford or rs.rand() < .5 else unitary_group.rvs(4, random_state=rs)
            ops.append((U, list(map(int, rs.permutation(n)[:2])), cn.pair_noise_local(3e-2, .5, *T)))
    return ops


def brute(ops, n, fold, twirl):
    dm = qulacs.DensityMatrix(n)
    for U, qs, cs in ops:
        if len(qs) == 1:
            DenseMatrix(qs, U).update_quantum_state(dm); cn.qulacs_cptp_gate(cs[0], qs[0]).update_quantum_state(dm); continue
        Ks = [np.kron(b, a) for b in cs[1].kraus() for a in cs[0].kraus()]
        for i in range(fold):
            V = U if i % 2 == 0 else U.conj().T
            if twirl:                                   # P' (noise o V) P averaged over all P, P' = V P V^dag
                Ks_ = [V @ P @ V.conj().T @ K @ V @ P / 4 for P in P2 for K in Ks]
            else:
                Ks_ = [K @ V for K in Ks]
            CPTP([DenseMatrix(qs, K) for K in Ks_]).update_quantum_state(dm)
    return dm.get_matrix()


def test_all():
    rs = np.random.RandomState(0)
    for n in (1, 2, 3, 5):
        for clifford in (False, True):
            ops = circuit(n, 6, rs, clifford)
            for fold in (1, 3):
                for twirl in ((False, True) if clifford else (False,)):
                    ref = brute(ops, n, fold, twirl)
                    for k in (2, 3, 6):
                        r, info = pe.run(ops, n, fold, twirl, k)
                        assert abs(pe.density_matrix(r, n) - ref).max() < 1e-12, (n, clifford, fold, twirl, k)
        z = np.array([1 - 2 * (i & 1) for i in range(2 ** n)])
        assert abs(pe.expval(r, {0: "Z"}) - (np.diag(ref).real * z).sum()) < 1e-12
        print(f"n={n}: ok", info)


if __name__ == "__main__":
    test_all(); print("ALL PASSED")
