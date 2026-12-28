"""Dissipative Quantum Eigensolver (DQE) demo: cool to the ground state by handing entropy to fresh ancillas.

Six short sections, stdlib only:
  1. Zero-overlap 2-qubit TFIM. Start in |+->, which has exactly zero overlap with the ground state (the ground state
     is in the opposite X0X1 parity sector). Mode A (DQELindblad) cools it anyway. Each round adds one ancilla and
     measures its jump rate, which falls as the system cools. Control: an equal-budget *unfiltered* bath, with the
     same pool, rounds, ancillas and kick strength sqrt(tau) but no energy filter. It heats toward the
     infinite-temperature state instead.
  2. Frustrated 3-qubit XXZ triangle from |000>, again with zero ground overlap, plus the same unfiltered control.
  3. Mode A vs Mode B (DQELocal), on a frustration-free 3-qubit ferromagnetic Ising chain (Mode B is exact) and on
     the frustrated triangle (Mode B only precools; Mode A's filter is needed).
  4. ASCII drawing of one DQELocal step: RY on the ancilla; PAULI_ROT(Y_a x P_b); kick.
  5. Noisy resilience on the 5-qubit IBM Ourense calibration through the real compiler, using the PTM_PAULI,
     SUPEROP_2N and TRAJECTORIES engines.
  6. CPU vs GPU parity (CUDA SV / PTM / SO), when a CUDA device is present.

HYQ_USE_GPU=0 runs on the CPU only. HYQ_USE_GPU=1 runs sections 1-3 and 5 on the GPU and fails if there is no CUDA
device. If the variable is unset, the GPU is used when one is available. Run from the repo root:
    PYTHONPATH=py python3 examples/dqe_cooling_demo.py
The script exits 1 if any of its built-in sanity checks fails.
"""
import math
import os
import sys
import time
from pathlib import Path

import hyq
from hyq import Circuit, NoiselessSim, Observable, _abi

ROOT = Path(__file__).resolve().parents[1]
FAILS = []


def expect(ok, msg):
    if not ok:
        FAILS.append(msg)
        print("  !! check failed: " + msg)


# ------------------------------------------------------------ tiny dense helpers (2^n <= 8, for the exact reference)
def pauli_apply(v, x, z):
    """P v for P = i^{popc(x&z)} X^x Z^z (bit q of the index = qubit q)"""
    ph = 1j ** bin(x & z).count("1")
    out = [0j] * len(v)
    for b, a in enumerate(v):
        out[b ^ x] += ph * (-1) ** bin(b & z).count("1") * a
    return out


def dense(n, terms):
    d = 1 << n
    M = [[0.0] * d for _ in range(d)]
    for j in range(d):
        e = [0j] * d
        e[j] = 1
        for x, z, c in terms:
            col = pauli_apply(e, x, z)
            for i in range(d):
                M[i][j] += c * col[i]
    assert all(abs(M[i][j].imag) < 1e-12 for i in range(d) for j in range(d) if isinstance(M[i][j], complex))
    return [[complex(M[i][j]).real for j in range(d)] for i in range(d)]


def eigh(M):
    """Jacobi for a small real-symmetric matrix: (eigenvalues, eigenvectors as rows), ascending"""
    n = len(M)
    A = [r[:] for r in M]
    V = [[float(i == j) for j in range(n)] for i in range(n)]
    for _ in range(100):
        if sum(A[p][q] ** 2 for p in range(n) for q in range(p + 1, n)) < 1e-30:
            break
        for p in range(n):
            for q in range(p + 1, n):
                if abs(A[p][q]) < 1e-300:
                    continue
                th = (A[q][q] - A[p][p]) / (2 * A[p][q])
                t = (1.0 if th >= 0 else -1.0) / (abs(th) + math.sqrt(th * th + 1))
                c, s = 1 / math.sqrt(t * t + 1), t / math.sqrt(t * t + 1)
                for k in range(n):
                    A[k][p], A[k][q] = c * A[k][p] - s * A[k][q], s * A[k][p] + c * A[k][q]
                for k in range(n):
                    A[p][k], A[q][k] = c * A[p][k] - s * A[q][k], s * A[p][k] + c * A[q][k]
                for k in range(n):
                    V[k][p], V[k][q] = c * V[k][p] - s * V[k][q], s * V[k][p] + c * V[k][q]
    order = sorted(range(n), key=lambda i: A[i][i])
    return [A[i][i] for i in order], [[V[k][i] for k in range(n)] for i in order]


def ground_projector(n, terms):
    """(E0, gap, Observable of the projector onto the ground eigenspace)"""
    w, vecs = eigh(dense(n, terms))
    g = [v for e, v in zip(w, vecs) if e < w[0] + 1e-9]
    gap = next(e for e in w if e > w[0] + 1e-9) - w[0]
    proj = []
    for x in range(1 << n):
        for z in range(1 << n):
            c = sum(sum(a.conjugate() * b for a, b in zip(v, pauli_apply(v, x, z))) for v in g).real / (1 << n)
            if abs(c) > 1e-13:
                proj.append((x, z, c))
    return w[0], gap, Observable(proj)


def heis(edges, ax, ay, az, hz, n):
    t = []
    for i, j, J in edges:
        m = (1 << i) | (1 << j)
        t += [(m, 0, J * ax), (m, m, J * ay), (0, m, J * az)]
    return t + [(0, 1 << q, hz) for q in range(n)] if hz else t


def unfiltered(n, init_gates, pool, rounds, tau):
    """Equal-budget control: round r adds ancilla n + r and applies exp(-i sqrt(tau) A_r x X_a), with no filter"""
    c = Circuit(n + rounds)
    init_gates(c)
    for r in range(rounds):
        x, z = pool[r % len(pool)]
        c.pauli_rot(2 * math.sqrt(tau), x=x | (1 << (n + r)), z=z)
    return c


def curve(alg, n, P, be):
    """[(ancillas, E, F_gs, jump_rate)] per evaluated checkpoint"""
    out = []
    for k, (anc, E, _, J) in enumerate(alg.history()):
        F = hyq.dqe_eval_round(alg.circuit(k), n, P, be)["energy"]
        out.append((anc, E, F, J))
    return out


def show(rows, head):
    print("    %-30s anc   E          F_gs    jump" % head)
    for anc, E, F, J in rows:
        print("    %-30s %3d  %+9.5f   %6.4f  %s" % ("", anc, E, F, "%.4f" % J if J >= 0 else "  -"))


# ------------------------------------------------------------ backends
def pick_backends():
    flag = os.environ.get("HYQ_USE_GPU", "")
    have = hyq.gpu_available()
    if flag == "1" and not have:
        print("HYQ_USE_GPU=1 but this build / host has no CUDA device")
        sys.exit(1)
    use = have and flag != "0"
    cpu = NoiselessSim(_abi.HYQ_SIM_NATIVE_SV, 0, 7)
    main = hyq.GpuNoiselessSim(_abi.HYQ_SIM_NATIVE_SV, 0, 7) if use else cpu
    print("hyq DQE demo | backend: %s | HYQ_USE_GPU=%s | CUDA available: %s"
          % ("GpuNoiselessSim(NATIVE_SV)" if use else "NoiselessSim(NATIVE_SV)", flag or "unset", have))
    return use, cpu, main


def main():
    t0 = time.time()
    use_gpu, cpu, be = pick_backends()

    # 1 -------------------------------------------------------------- zero-overlap 2Q TFIM
    print("\n[1] 2-qubit TFIM  H = -Z0Z1 - 0.8 (X0 + X1), from |+->  (X0X1 = -1: zero ground-state overlap)")
    tf = [(0, 3, -1.0), (1, 0, -0.8), (2, 0, -0.8)]
    E0, gap, P = ground_projector(2, tf)

    def plus_minus(c):
        c.h(0)
        c.x(1)
        c.h(1)

    init = Circuit(2)
    plus_minus(init)
    a = hyq.DQELindblad(2, Observable(tf), init_circuit=init, rounds=10, measure_ancilla_jumps=True)
    hyq.run(a, be)
    rows = curve(a, 2, P, be)
    print("    E0 %.5f, gap %.4f, default pool {Z, X, Y} per qubit, tau 1, auto filter" % (E0, gap))
    show(rows, "DQELindblad (filtered)")
    pool = [(0, 1), (1, 0), (1, 1), (0, 2), (2, 0), (2, 2)]  # Z0 X0 Y0 Z1 X1 Y1, the C default order
    ctl = unfiltered(2, plus_minus, pool, 10, 1.0)
    cE = hyq.dqe_eval_round(ctl, 2, Observable(tf), be)["energy"]
    cF = hyq.dqe_eval_round(ctl, 2, P, be)["energy"]
    print("    %-30s %3d  %+9.5f   %6.4f" % ("unfiltered bath (control)", 10, cE, cF))
    j = [r[3] for r in rows[1:]]
    early, late = sum(j[:5]) / 5, sum(j[5:]) / 5
    print("    jump witness: mean ancilla jump rate %.4f over rounds 1-5 -> %.4f over rounds 6-10 (the bath finds"
          % (early, late))
    print("    less energy to remove; single rounds vary with the pool operator, so compare averages)")
    expect(abs(rows[0][2]) < 1e-12, "TFIM initial overlap %.2e" % rows[0][2])
    expect(rows[-1][2] > 0.9 and rows[-1][2] > cF + 0.5, "TFIM F %.4f vs control %.4f" % (rows[-1][2], cF))
    expect(late < 0.5 * early, "jump rate falls as the system cools: %.4f -> %.4f" % (early, late))

    # 2 -------------------------------------------------------------- frustrated XXZ triangle
    print("\n[2] 3-qubit XXZ triangle (XY 0.5, Z 0.4, h_z 0.2), from |000>  (E = +1.8, zero ground overlap)")
    tri = heis([(0, 1, 1), (1, 2, 1), (0, 2, 1)], 0.5, 0.5, 0.4, 0.2, 3)
    TRI = Observable(tri)
    E0t, gapt, Pt = ground_projector(3, tri)
    xy = [(1 << q, z) for q in range(3) for z in (0, 1 << q)]  # X0 Y0 X1 Y1 X2 Y2
    a = hyq.DQELindblad(3, TRI, couplings=[Observable([(x, z, 1.0)]) for x, z in xy], rounds=6, gap_est=0.4,
                        tau=2.0, measure_ancilla_jumps=True)
    hyq.run(a, be)
    rt = curve(a, 3, Pt, be)
    print("    E0 %.5f, gap %.4f, pool {X_j, Y_j}, gap_est 0.4, tau 2" % (E0t, gapt))
    show(rt, "DQELindblad (filtered)")
    ctl = unfiltered(3, lambda c: None, xy, 6, 2.0)
    cE = hyq.dqe_eval_round(ctl, 3, TRI, be)["energy"]
    cF = hyq.dqe_eval_round(ctl, 3, Pt, be)["energy"]
    print("    %-30s %3d  %+9.5f   %6.4f" % ("unfiltered bath (control)", 6, cE, cF))
    expect(rt[-1][2] > 0.85 and rt[-1][1] < cE - 1.0, "triangle F %.4f E %.4f vs control %.4f" % (rt[-1][2], rt[-1][1], cE))

    # 3 -------------------------------------------------------------- Mode A vs Mode B
    print("\n[3] Mode A (Lindblad, filtered) vs Mode B (local weak-measurement, no filter)")
    fe = [(0, 3, -1.0), (0, 6, -1.0)] + [(0, 1 << q, -0.5) for q in range(3)]
    FE = Observable(fe)
    E0f, _, Pf = ground_projector(3, fe)
    bA = hyq.DQELindblad(3, FE, init_circuit=hyq.prep_bitstring(3, 5), rounds=6, tau=2.0,
                         couplings=[Observable([(x, z, 1.0)]) for x, z in xy])
    EA = hyq.run(bA, be).values[0]
    bB = hyq.DQELocal(3, FE, init_circuit=hyq.prep_bitstring(3, 5), strength=1.0, max_steps=10)
    EB = hyq.run(bB, be).values[0]
    FA = hyq.dqe_eval_round(bA.circuit(), 3, Pf, be)["energy"]
    FB = hyq.dqe_eval_round(bB.circuit(), 3, Pf, be)["energy"]
    tB = hyq.DQELocal(3, TRI, max_steps=12)
    hyq.run(tB, be)
    ht = tB.history()
    FtB = hyq.dqe_eval_round(tB.circuit(), 3, Pt, be)["energy"]
    print("    %-42s %-24s %s" % ("model", "Mode A (R 6, {X_j, Y_j})", "Mode B"))
    print("    %-42s E %+.5f F %.4f   E %+.5f F %.4f (S 10, strength 1)" % ("ferro Ising + Z field 3Q, |101> (E0 %.2f)" % E0f, EA, FA, EB, FB))
    print("    %-42s E %+.5f F %.4f   E %+.5f F %.4f (S 12, defaults)" % ("XXZ triangle from |000> (E0 %.2f)" % E0t,
                                                                          rt[-1][1], rt[-1][2], ht[-1][1], FtB))
    print("    frustration-free: every local term can be cooled at once, so Mode B is exact without any time")
    print("    evolution under H; frustrated: local projectors fight each other and Mode B only precools")
    print("    (%.0f%% of the gap closed), while Mode A's energy filter reaches the ground state"
          % (100 * (ht[0][1] - min(h[1] for h in ht)) / (ht[0][1] - E0t)))
    expect(abs(EB - E0f) < 1e-3 and FB > 0.999, "Mode B ferro exact: E %.6f F %.4f" % (EB, FB))
    expect(FA > 0.99 and FtB < rt[-1][2] - 0.3, "Mode A ferro F %.4f; Mode B triangle F %.4f below Mode A %.4f" % (FA, FtB, rt[-1][2]))

    # 4 -------------------------------------------------------------- ASCII drawing
    print("\n[4] One DQELocal step on the triangle (system q0..q2, ancilla q3):")
    one = hyq.dqe_local_circuit(3, TRI, 1)
    print("\n".join("    " + ln for ln in one.draw("text").splitlines()))

    # 5 -------------------------------------------------------------- noisy resilience
    print("\n[5] Noisy resilience: 2Q problem  H = Z0Z1 + 0.7 (X0 + X1) + 0.2 Z0, pool {Y0, Z1}, R 3 (N 5) on Ourense")
    g2 = Observable([(0, 3, 1.0), (1, 0, 0.7), (2, 0, 0.7), (0, 1, 0.2)])
    g2pool = [Observable([(1, 1, 1.0)]), Observable([(0, 2, 1.0)])]

    def mk(**kw):
        return hyq.DQELindblad(2, g2, couplings=g2pool, rounds=3, **kw)

    a = mk()
    hyq.run(a, cpu)
    print("    %-34s %s" % ("noiseless", "  ".join("%+.4f" % h[1] for h in a.history())))
    hw = hyq.Hardware.from_json(ROOT / "hardware_configs" / "ibmq-ourense-2019-09-29")
    with hyq.Compiler(hw) as comp:
        for name, m, shots in (("PTM_PAULI", _abi.HYQ_SIM_PTM_PAULI, 0), ("SUPEROP_2N", _abi.HYQ_SIM_SUPEROP_2N, 0),
                               ("TRAJECTORIES (4000 shots/group)", _abi.HYQ_SIM_TRAJECTORIES, 4000)):
            cls = hyq.GpuNoisySim if (use_gpu and shots == 0) else hyq.NoisySim
            with cls(hw, comp, seed=9, method=m, cp_policy=_abi.HYQ_CP_CLIP_AER) as nb:
                a = mk(shots_per_group=shots)
                r = hyq.run(a, nb)
                tail = "" if shots == 0 else "  (final +- %.4f)" % r.error
                print("    %-34s %s%s" % ("Ourense " + name, "  ".join("%+.4f" % h[1] for h in a.history()), tail))
                expect(a.history()[-1][1] < a.history()[0][1] - 0.5, "noisy %s still cools" % name)
    print("    the bath keeps removing energy under noise; gate errors set a floor above E0 = -1.7649")

    # 6 -------------------------------------------------------------- CPU vs GPU
    print("\n[6] CPU vs GPU parity")
    if not hyq.gpu_available():
        print("    no CUDA device: skipped")
    else:
        for name, m in (("NATIVE_SV", _abi.HYQ_SIM_NATIVE_SV), ("PTM_PAULI", _abi.HYQ_SIM_PTM_PAULI),
                        ("SUPEROP_2N", _abi.HYQ_SIM_SUPEROP_2N)):
            with NoiselessSim(m, 0, 7) as c, hyq.GpuNoiselessSim(m, 0, 7) as g:
                d = 0.0
                for mkk in (lambda: hyq.DQELindblad(3, TRI, couplings=[Observable([(x, z, 1.0)]) for x, z in xy],
                                                    rounds=4, gap_est=0.4, tau=2.0, measure_ancilla_jumps=True),
                            lambda: hyq.DQELocal(3, FE, init_circuit=hyq.prep_bitstring(3, 5), max_steps=6)):
                    ac, ag = mkk(), mkk()
                    hyq.run(ac, c)
                    hyq.run(ag, g)
                    d = max([d] + [abs(x - y) for hc, hg in zip(ac.history(), ag.history()) for x, y in zip(hc, hg)])
            print("    %-11s GPU == CPU  max |diff| %.1e" % (name, d))
            expect(d <= 1e-11, "GPU %s parity %.1e" % (name, d))
    print("\n%s in %.1f s" % ("all demo checks passed" if not FAILS else "%d demo check(s) FAILED" % len(FAILS),
                              time.time() - t0))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
