"""VQA optimizer shootout: every r025a / r025b optimizer on the same VQE problem, CPU vs GPU.

One open-chain transverse-field Ising Hamiltonian (n qubits, J = 1, h = 0.7), one RY-CZ ansatz (n + 2 * bonds
parameters; bonds defaults to 2n, because the library default bond count grows exponentially in n), the same seeded
x0, and a comparable circuit budget for every optimizer. Each row reports E - E_exact (exact from numpy when it is
installed, else E only), circuits, shots and wall time, on NoiselessSim (CPU) and, on a CUDA build,
GpuNoiselessSim (GPU), plus the GPU / CPU energy agreement.

Stdlib only (numpy optional, for the exact reference). On CPU-only builds the GPU column is skipped and the script
exits 0. Run from the repo root:
    PYTHONPATH=py python3 examples/vqa_optimizer_shootout.py [--qubits 8] [--bonds 16] [--budget 6000] [--shots 0] [--json out.json]
"""
import argparse
import json
import random
import sys
import time

import hyq
from hyq import COBYLA, SPSA, VQE, NoiselessSim, Observable, _abi, run
from hyq import optimizers as ho


def tfim(n: int, J: float = 1.0, h: float = 0.7) -> Observable:
    terms = [(0, (1 << i) | (1 << (i + 1)), J) for i in range(n - 1)]
    terms += [(1 << i, 0, h) for i in range(n)]
    return Observable(terms)


def exact_ground(H: Observable, n: int):
    try:
        import numpy as np
    except ImportError:
        return None
    d = 1 << n
    M = np.zeros((d, d))
    idx = np.arange(d)
    for x, z, c in H.terms:
        sign = np.array([-1.0 if bin(i & z).count("1") & 1 else 1.0 for i in range(d)])
        M[idx ^ x, idx] += c * sign
    return float(np.linalg.eigvalsh(M)[0])


def contenders(A, H, x0, budget: int, shots: int):
    """(name, builder) pairs; each builder returns a fresh hyq_alg with roughly `budget` circuits."""
    P = len(x0)
    vo = {"shots_per_group": shots, "seed": 5}
    psr_steps = max(1, budget // (2 * P + 1))
    return [
        ("COBYLA", lambda: VQE(A, H, COBYLA(x0, max_evals=budget, rhobeg=0.3), **vo)),
        ("SPSA (1st order)", lambda: VQE(A, H, SPSA(x0, max_evals=budget, a=0.2, seed=3), **vo)),
        ("SPSA2 (2nd order)", lambda: VQE(A, H, ho.SPSA2(x0, max_evals=budget, seed=3), **vo)),
        ("Powell", lambda: VQE(A, H, ho.Powell(x0, max_evals=budget), **vo)),
        ("Nelder-Mead", lambda: VQE(A, H, ho.NelderMead(x0, max_evals=budget, initial_step=0.3), **vo)),
        ("Rotosolve", lambda: VQE(A, H, ho.RotosolveOpt(A, x0, max_evals=budget), **vo)),
        ("PSR + L-BFGS", lambda: VQE(A, H, ho.PSROpt(A, ho.LBFGS(x0, max_evals=psr_steps)), **vo)),
        ("PSR + Adam", lambda: VQE(A, H, ho.PSROpt(A, ho.Adam(x0, lr=0.05, max_iters=psr_steps)), **vo)),
        ("FD + L-BFGS", lambda: VQE(A, H, ho.FDGradOpt(ho.LBFGS(x0, max_evals=psr_steps)), **vo)),
        ("GradVQE Adam (natural)", lambda: ho.GradVQE(A, H, ho.Adam(x0, lr=0.05, max_iters=max(1, budget // (4 * P))),
                                                      metric="block_diag", shots_per_group=shots, metric_shots=shots)),
        ("QN-SPSA", lambda: ho.QNSPSA(A, H, x0, max_steps=max(1, budget // 6), a=0.4, reg_lambda=0.3,
                                      shots_per_group=shots, overlap_shots=shots, seed=2)),
    ]


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--qubits", type=int, default=8)
    ap.add_argument("--bonds", type=int, default=0, help="RY-CZ bonds (0 = 2 * qubits)")
    ap.add_argument("--budget", type=int, default=6000, help="approximate circuits per optimizer")
    ap.add_argument("--shots", type=int, default=0, help="shots per QWC group (0 = exact expectations)")
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--json", default=None, help="write the table as JSON here")
    args = ap.parse_args()
    n = args.qubits
    H = tfim(n)
    A = hyq.ry_cz(n, args.bonds if args.bonds > 0 else 2 * n)
    rng = random.Random(args.seed)
    x0 = [rng.uniform(-0.3, 0.3) for _ in range(A.nparams)]
    E0 = exact_ground(H, n)
    gpu = hyq.gpu_available()
    print("TFIM n = %d, RY-CZ P = %d, budget ~%d circuits, shots %d, exact E0 = %s, GPU: %s"
          % (n, A.nparams, args.budget, args.shots, "%.10f" % E0 if E0 is not None else "n/a (no numpy)",
             hyq.gpu_info().name if gpu else "none (CPU-only build or no device)"))
    backs = [("cpu", lambda: NoiselessSim(_abi.HYQ_SIM_NATIVE_SV, 0, 7))]
    if gpu:
        from hyq import GpuNoiselessSim
        backs.append(("gpu", lambda: GpuNoiselessSim(_abi.HYQ_SIM_NATIVE_SV, 0, 7)))
    rows = []
    hdr = "%-24s %14s %8s %11s %9s" % ("optimizer", "E - E0" if E0 is not None else "E", "circuits", "shots", "cpu s")
    print(hdr + ("   %9s %10s" % ("gpu s", "|dE| g/c") if gpu else ""))
    for name, mk in contenders(A, H, x0, args.budget, args.shots):
        row = {"optimizer": name}
        for bname, mkb in backs:
            with mkb() as be:
                alg = mk()
                t0 = time.perf_counter()
                rep = run(alg, be)
                dt = time.perf_counter() - t0
                alg.close()
            row[bname] = {"E": rep.values[0], "circuits": rep.cost.circuits, "shots": rep.cost.shots, "seconds": dt}
        c = row["cpu"]
        line = "%-24s %14.6e %8d %11d %9.3f" % (name, c["E"] - E0 if E0 is not None else c["E"], c["circuits"],
                                               c["shots"], c["seconds"])
        if gpu:
            g = row["gpu"]
            line += "   %9.3f %10.2e" % (g["seconds"], abs(g["E"] - c["E"]))
        print(line)
        rows.append(row)
    if args.json:
        with open(args.json, "w") as f:
            json.dump({"qubits": n, "nparams": A.nparams, "budget": args.budget, "shots": args.shots, "E0": E0,
                       "gpu": gpu, "rows": rows}, f, indent=1)
        print("wrote %s" % args.json)
    return 0


if __name__ == "__main__":
    sys.exit(main())
