"""VQA optimizer shootout: every r025a / r025b optimizer on the same VQE problem, CPU vs GPU.

One open-chain transverse-field Ising Hamiltonian (n qubits, J = 1, h = 0.7), one RY-CZ ansatz (n + 2 * bonds
parameters; bonds defaults to 2n, because the library default bond count grows exponentially in n), the same seeded
x0, and the same circuit budget (an upper bound) for every optimizer: evaluation-based arms get budget // c - 1 energy
evaluations (c = circuits per energy: 1 exact, else one per QWC group), step-based arms the step count a measured
linear cost model allows. An untrained random control (one CMA-ES generation of budget // c - 1 draws, sigma = pi,
no update) and E(x0) are printed for reference (Trap #2). Each row reports E - E_exact (exact from numpy when it is
installed, else E only), units, circuits, shots, 2Q gates, wall time, the report flags and qpu_equivalent, on
NoiselessSim (CPU) and, on a CUDA build, GpuNoiselessSim (GPU), plus the GPU / CPU energy agreement.

Stdlib only (numpy optional, for the exact reference). On CPU-only builds the GPU column is skipped and the script
exits 0. Run from the repo root:
    PYTHONPATH=py python3 examples/vqa_optimizer_shootout.py [--qubits 8] [--bonds 16] [--budget 6000] [--shots 0] [--json out.json]
"""
import argparse
import json
import math
import random
import sys
import time

import hyq
from hyq import CMAES, COBYLA, SPSA, VQE, NoiselessSim, Observable, _abi, run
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


def contenders(A, H, x0, shots: int):
    """(name, kind, builder(units)) triples. kind "evals": units = energy evaluations (max_evals); kind "steps": units =
    optimizer steps, whose circuit cost is measured by probing (per-step cost differs: (1 + 2U) PSR evaluations times the
    QWC groups, plus metric / overlap items)."""
    vo = {"shots_per_group": shots, "seed": 5}
    return [
        ("random control (untrained)", "evals",
         lambda u: VQE(A, H, CMAES(x0, max_evals=u, pop_size=u, sigma0=math.pi, seed=11), **vo)),
        ("COBYLA", "evals", lambda u: VQE(A, H, COBYLA(x0, max_evals=u, rhobeg=0.3), **vo)),
        ("SPSA (1st order)", "evals", lambda u: VQE(A, H, SPSA(x0, max_evals=u, a=0.2, seed=3), **vo)),
        ("SPSA2 (2nd order)", "evals", lambda u: VQE(A, H, ho.SPSA2(x0, max_evals=u, seed=3), **vo)),
        ("Powell", "evals", lambda u: VQE(A, H, ho.Powell(x0, max_evals=u), **vo)),
        ("Nelder-Mead", "evals", lambda u: VQE(A, H, ho.NelderMead(x0, max_evals=u, initial_step=0.3), **vo)),
        ("Rotosolve", "evals", lambda u: VQE(A, H, ho.RotosolveOpt(A, x0, max_evals=u), **vo)),
        ("PSR + L-BFGS", "steps", lambda u: VQE(A, H, ho.PSROpt(A, ho.LBFGS(x0, max_evals=u)), **vo)),
        ("PSR + Adam", "steps", lambda u: VQE(A, H, ho.PSROpt(A, ho.Adam(x0, lr=0.05, max_iters=u)), **vo)),
        ("FD + L-BFGS", "steps", lambda u: VQE(A, H, ho.FDGradOpt(ho.LBFGS(x0, max_evals=u)), **vo)),
        ("GradVQE Adam (natural)", "steps", lambda u: ho.GradVQE(A, H, ho.Adam(x0, lr=0.05, max_iters=u), metric="block_diag",
                                                                 shots_per_group=shots, metric_shots=shots)),
        ("QN-SPSA", "steps", lambda u: ho.QNSPSA(A, H, x0, max_steps=u, a=0.4, reg_lambda=0.3, shots_per_group=shots,
                                                 overlap_shots=shots, seed=2)),
    ]


def circuits(mk, u: int, mkb) -> int:
    with mkb() as be:
        alg = mk(u)
        try:
            return run(alg, be).cost.circuits
        finally:
            alg.close()


def units_for(kind: str, mk, budget: int, c_per_e: int, mkb) -> int:
    """Units that keep the contender at or under `budget` circuits. "evals": budget // c_per_e - 1 (one evaluation held
    back for the final <H>(best) measurement); "steps": linear cost model C(u) = base + per * u measured at u = 1, 2."""
    if kind == "evals":
        return max(1, budget // c_per_e - 1)
    c1, c2 = circuits(mk, 1, mkb), circuits(mk, 2, mkb)
    per = max(1, c2 - c1)
    return max(1, (budget - (c1 - per)) // per)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--qubits", type=int, default=8)
    ap.add_argument("--bonds", type=int, default=0, help="RY-CZ bonds (0 = 2 * qubits)")
    ap.add_argument("--budget", type=int, default=6000, help="circuits per optimizer (an upper bound for every arm)")
    ap.add_argument("--shots", type=int, default=0, help="shots per QWC group (0 = exact expectations)")
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--json", default=None, help="write the table as JSON here")
    args = ap.parse_args()
    if args.qubits < 2 or args.qubits > 20:
        ap.error("--qubits must be in 2..20")
    if args.budget < 1 or args.shots < 0 or args.bonds < 0:
        ap.error("--budget >= 1, --shots >= 0 and --bonds >= 0 are required")
    n = args.qubits
    H = tfim(n)
    A = hyq.ry_cz(n, args.bonds if args.bonds > 0 else 2 * n)
    rng = random.Random(args.seed)
    x0 = [rng.uniform(-0.3, 0.3) for _ in range(A.nparams)]
    E0 = exact_ground(H, n)
    gpu = hyq.gpu_available()
    cpu = lambda: NoiselessSim(_abi.HYQ_SIM_NATIVE_SV, 0, 7)  # noqa: E731
    with cpu() as be:  # circuits per energy evaluation: 1 exact, else one per QWC group
        alg = VQE(A, H, ho.Powell(x0, max_evals=1), shots_per_group=args.shots, seed=5)
        c_per_e = run(alg, be).cost.circuits
        alg.close()
        Ex0 = ho.eval_psr_gradient(A, H, x0, be, shots_per_group=args.shots).value
    print("TFIM n = %d, RY-CZ P = %d, budget <= %d circuits per arm, shots %d (%d circuit(s) per energy), exact E0 = %s, GPU: %s"
          % (n, A.nparams, args.budget, args.shots, c_per_e, "%.10f" % E0 if E0 is not None else "n/a (no numpy)",
             hyq.gpu_info().name if gpu else "none (CPU-only build or no device)"))
    backs = [("cpu", cpu)]
    if gpu:
        from hyq import GpuNoiselessSim
        backs.append(("gpu", lambda: GpuNoiselessSim(_abi.HYQ_SIM_NATIVE_SV, 0, 7)))
    rows = []
    ref = (Ex0 - E0) if E0 is not None else Ex0
    print("%-27s %14.6e   (reference: the shared start x0, not a contender)" % ("E(x0) untrained start", ref))
    hdr = "%-27s %14s %6s %8s %11s %12s %9s" % ("optimizer", "E - E0" if E0 is not None else "E", "units", "circuits",
                                               "shots", "2Q gates", "cpu s")
    print(hdr + ("   %9s %10s" % ("gpu s", "|dE| g/c") if gpu else "") + "   flags (qpu_equivalent)")
    for name, kind, mk in contenders(A, H, x0, args.shots):
        u = units_for(kind, mk, args.budget, c_per_e, cpu)
        row = {"optimizer": name, "kind": kind, "units": u}
        for bname, mkb in backs:
            with mkb() as be:
                alg = mk(u)
                t0 = time.perf_counter()
                rep = run(alg, be)
                dt = time.perf_counter() - t0
                alg.close()
            row[bname] = {"E": rep.values[0], "circuits": rep.cost.circuits, "shots": rep.cost.shots,
                          "two_qubit_gates": rep.cost.two_qubit_gates, "seconds": dt, "flags": rep.flags,
                          "flag_names": rep.flag_names, "qpu_equivalent": rep.qpu_equivalent}
        c = row["cpu"]
        line = "%-27s %14.6e %6d %8d %11d %12d %9.3f" % (name, c["E"] - E0 if E0 is not None else c["E"], u, c["circuits"],
                                                         c["shots"], c["two_qubit_gates"], c["seconds"])
        if gpu:
            g = row["gpu"]
            line += "   %9.3f %10.2e" % (g["seconds"], abs(g["E"] - c["E"]))
        print(line + "   %s (%s)" % ("|".join(c["flag_names"]) or "-", "yes" if c["qpu_equivalent"] else "no"))
        rows.append(row)
    # sanity: every arm finite, within budget, variational; the random control is present
    for r in rows:
        for bname, _ in backs:
            b = r[bname]
            assert math.isfinite(b["E"]), r["optimizer"]
            assert b["circuits"] <= args.budget, (r["optimizer"], b["circuits"], args.budget)
            assert E0 is None or args.shots > 0 or b["E"] >= E0 - 1e-9, r["optimizer"]
    assert rows[0]["optimizer"].startswith("random control")
    if args.json:
        with open(args.json, "w") as f:
            json.dump({"qubits": n, "nparams": A.nparams, "budget": args.budget, "shots": args.shots,
                       "circuits_per_energy": c_per_e, "E0": E0, "E_x0": Ex0, "gpu": gpu, "rows": rows}, f, indent=1)
        print("wrote %s" % args.json)
    return 0


if __name__ == "__main__":
    sys.exit(main())
