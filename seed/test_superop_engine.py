"""Checks the C++ engine against qulacs.DensityMatrix on random noisy circuits."""
import numpy as np, qulacs
from qulacs.gate import DenseMatrix
from scipy.stats import unitary_group
import composed_noise as cn, superop_engine as se

CX = np.array([[1, 0, 0, 0], [0, 0, 0, 1], [0, 0, 1, 0], [0, 1, 0, 0]], complex)


def random_ops(n, count, scale, rs):
    ops = []
    for _ in range(count):
        q = int(rs.randint(n)); T = (rs.uniform(30, 100), rs.uniform(20, 60))
        ops.append((unitary_group.rvs(2, random_state=rs), [q], [cn.one_qubit_noise(6e-2 * scale, 1.0 * scale, *T)]))
        if n > 1:
            j, k = map(int, rs.permutation(n)[:2])
            U = CX if rs.rand() < .5 else unitary_group.rvs(4, random_state=rs)
            ops.append((U, [j, k], cn.pair_noise_local(9e-2 * scale, 1.0 * scale, T, (60., 50.))))
    return ops


def reference(ops, n):
    dm = qulacs.DensityMatrix(n)
    for U, qs, cs in ops:
        DenseMatrix(qs, U).update_quantum_state(dm)
        for q, c in zip(qs, cs):
            cn.qulacs_cptp_gate(c, q).update_quantum_state(dm)
    return dm.get_matrix()


def test_engine():
    rs = np.random.RandomState(0)
    for n in (1, 2, 3, 4, 6, 8):
        for scale in (1.0, 0.02):
            ops = random_ops(n, 30, scale, rs); ref = reference(ops, n)
            for k in (2, 3, 5, 6, 7):
                rho, info = se.run(ops, n, k=k)
                assert abs(rho - ref).max() < 1e-12, (n, k)
        print(f"n={n}: ok, purity {np.trace(ref @ ref).real:.3f}, {info}")


if __name__ == "__main__":
    test_engine(); print("ALL PASSED")
