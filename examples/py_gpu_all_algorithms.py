"""Smoke runner for all 7 hyq algorithms (VQLS, VQE, SKQD, RTQKLS, HHL, QKernel, QAOA) on GpuNoiselessSim.

Stdlib only (Python >= 3.9). On CPU-only builds (macOS / HYQ_CUDA=0), prints a clean skip message and exits 0.
Run from the repo root:  PYTHONPATH=py python3 examples/py_gpu_all_algorithms.py
"""
import sys

import hyq
from hyq import (COBYLA, HHL, QAOA, RTQKLS, SKQD, SPSA, VQE, VQLS, Circuit, Csr, GpuNoiselessSim, Observable, QKernel,
                 _abi, param, run)


def m8() -> Observable:
    ring = [(0, (1 << i) | (1 << ((i + 1) % 8)), 1.0) for i in range(8)]
    diag = [(0, (1 << i) | (1 << (i + 4)), 1.4) for i in range(4)]
    return Observable(ring + diag)


def make_algorithms():
    fm = lambda: Circuit(1, 2).ry(0, param(0)).rz(0, param(1))  # noqa: E731
    x6 = [[0.1, 0.2], [-0.4, 0.5], [0.7, -0.3], [0.2, 0.9], [-0.6, 0.1], [1.1, -0.8]]
    y6 = [1.0, -1.0, 1.0, -1.0, 1.0, -1.0]
    a_pauli = [("II", 1.5), ("ZI", 0.3), ("IX", 0.2)]
    vqe_c = Circuit(2, 2).ry(0, param(0)).ry(1, param(1)).cx(0, 1)
    vqe_h = Observable([("ZZ", 1.0), ("XI", 0.5), ("IZ", -0.3)])
    return [
        ("VQLS", lambda: VQLS(Csr.from_dense([[2.0, 0.5], [0.5, 1.0]]), [1.0, 0.0], max_iters=10)),
        ("VQE", lambda: VQE(vqe_c, vqe_h, SPSA([0.1, 0.2], max_evals=40, seed=3), shots_per_group=500, seed=5)),
        ("SKQD", lambda: SKQD(Observable([("ZZ", 1.0), ("XI", 0.4), ("IX", 0.4)]), Circuit(2, 0).x(0),
                              krylov_dim=3, shots_per_step=500, seed=2)),
        ("RTQKLS", lambda: RTQKLS(Observable(a_pauli), Circuit(2, 0).h(0), shots_per_circuit=1000, seed=4)),
        ("HHL", lambda: HHL(Observable(a_pauli), Circuit(2, 0).h(0), shots=2000, seed=4)),
        ("QKernel", lambda: QKernel(fm(), x6, y6, n_train=4, task_kind=_abi.HYQ_KERNEL_TASK_SVM, shots_per_entry=300)),
        ("QAOA", lambda: QAOA(8, m8(), COBYLA([0.2, 0.4, 0.4, 0.2], max_evals=60), depth_p=2,
                              shots_per_eval=1024, final_sample_shots=256, seed=3)),
    ]


def main() -> int:
    if not hyq.gpu_available():
        print("CPU-only build; GPU all-algorithms smoke runner skipped cleanly.")
        return 0

    print(f"Running all 7 algorithms on {hyq.gpu_info()}")
    print(f"{'algorithm':9s} | {'nval':>4s} | {'circ':>4s} | {'shots':>7s} | {'qpu_eq':>6s} | {'value[0]':>10s} | flags")
    with GpuNoiselessSim(_abi.HYQ_SIM_NATIVE_SV, 0, 11) as gpu:
        for name, factory in make_algorithms():
            alg = factory()
            try:
                r = run(alg, gpu)
            finally:
                alg.close()
            v0 = f"{r.values[0]:+.5f}" if r.values else "n/a"
            flags = "|".join(r.flag_names) or "NONE"
            print(f"{name:9s} | {len(r.values):4d} | {r.cost.circuits:4d} | {r.cost.shots:7d} | "
                  f"{str(r.qpu_equivalent):>6s} | {v0:>10s} | {flags}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
