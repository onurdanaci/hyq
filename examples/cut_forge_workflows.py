"""Four 8-qubit hybrid workflows on 4-qubit and smaller registers: horizontal circuit cutting and entanglement forging.

Sections (stdlib only; p027 v2 sec. 5, kill gates G6 / G7):
  W1  8Q VQE on the 185-term active-space benchmark, in blocked-spin Jordan-Wigner order.
      Track (a) 4Q+4Q forging with the Eddins hop ansatz, k = 1 / 3 references, against the exact 8Q mirror and FCI.
      Track (b) multi-cut, 4Q+4Q (k_cuts 2) and 4 x 2Q (k_cuts 3), with Murris block-coordinate VQE over a mux.
  W2  8Q VQLS, A x = b with A a 16-term Pauli sum and b = H^8 |0>. 4 x 2Q blocks with 3 cut bridge CZs: the
      denominator is a cut <A^2> and the numerator a cut <b|A|psi> (CTRL_BOTH block factors). Compared with an
      equal-budget random control, and with a 4Q+4Q single-cut companion.
  W3  8Q real-time quantum Krylov diagonalization (Toeplitz S, H) on a 3-cluster transverse-field Ising chain. Only
      the 2 bridge RZZs per Trotter step are cut, so lag 3 has 6 cuts (T_b = 64). No variational parameters.
  W4  8Q QAOA Max-Cut on a 3-cluster weighted graph, p = 1 and 2 (the bridge RZZs are cut), plus a 4 x 2Q chain
      routed over 4 simulated 3-qubit nodes through MuxBackend.
  N   Noisy 5-qubit IBM Ourense (SUPEROP_2N), with ReadoutFix(max_exec_qubits) against the readout-free reference,
      ZNE(1, 3, 5), and two noisy devices behind MuxBackend.
  G   CPU vs CUDA parity on every workflow's quantities (NATIVE_SV / PTM_PAULI / SUPEROP_2N noiseless, PTM_PAULI /
      SUPEROP_2N noisy, and TRAJECTORIES shots), when a CUDA device is present.

HYQ_USE_GPU=0 runs on the CPU only. HYQ_USE_GPU=1 also runs W1-W4 on GpuNoiselessSim, and fails if there is no
CUDA device. If the variable is unset, W1-W4 run on the CPU and section G checks the GPU when one is present. Cut
and forged workloads are thousands of 2-5 qubit circuits, so they are launch-bound on a GPU (W1-W4 take ~450 s on an
RTX 3050 Ti vs ~10 s on a laptop CPU); the GPU is for wide or noisy bodies. Run from the repo root:
    PYTHONPATH=py python3 examples/cut_forge_workflows.py
The script exits 1 if any of its built-in checks fails.
"""
import cmath
import json
import math
import os
import random
import sys
import time
from pathlib import Path

import hyq
from hyq import Circuit, NoiselessSim, Observable, _abi
from hyq import cut
from hyq import cut_ffsim as cf
from hyq.algorithms import COBYLA, param

ROOT = Path(__file__).resolve().parents[1]
OURENSE = ROOT / "hardware_configs" / "ibmq-ourense-2019-09-29"
FAILS = []


def expect(ok, msg):
    if not ok:
        FAILS.append(msg)
        print("    CHECK FAILED: " + msg)


# ======================================================================== small stdlib linear algebra
def jacobi_eigs(a):
    """Eigenvalues (ascending) of a small real symmetric matrix (cyclic Jacobi)."""
    a = [row[:] for row in a]
    k = len(a)
    for _ in range(100):
        off = sum(a[i][j] ** 2 for i in range(k) for j in range(k) if i != j)
        if off < 1e-30:
            break
        for p in range(k):
            for q in range(p + 1, k):
                if abs(a[p][q]) < 1e-300:
                    continue
                tau = (a[q][q] - a[p][p]) / (2 * a[p][q])
                t = (1.0 if tau >= 0 else -1.0) / (abs(tau) + math.sqrt(1 + tau * tau))
                cs = 1 / math.sqrt(1 + t * t)
                sn = t * cs
                for r in range(k):
                    arp, arq = a[r][p], a[r][q]
                    a[r][p], a[r][q] = cs * arp - sn * arq, sn * arp + cs * arq
                for r in range(k):
                    apr, aqr = a[p][r], a[q][r]
                    a[p][r], a[q][r] = cs * apr - sn * aqr, sn * apr + cs * aqr
    return sorted(a[i][i] for i in range(k))


def pauli_on_basis(x, z, b):
    """P|b> = phase |b ^ x> for P = i^{popc(x & z)} X^x Z^z (hyq convention)."""
    ph = 1j ** (bin(x & z).count("1") % 4) * (-1) ** (bin(z & b).count("1") & 1)
    return ph, b ^ x


def apply_obs(terms, v):
    out = [0j] * len(v)
    for x, z, c in terms:
        for b, a in enumerate(v):
            if a:
                ph, b2 = pauli_on_basis(x, z, b)
                out[b2] += c * ph * a
    return out


def vdot(u, v):
    return sum(a.conjugate() * b for a, b in zip(u, v))


def pauli_mul(p, q):
    """(x, z) products in the hyq convention: P_p P_q = phase * P_r."""
    (x1, z1), (x2, z2) = p, q
    x, z = x1 ^ x2, z1 ^ z2
    # X^x1 Z^z1 X^x2 Z^z2 = (-1)^{popc(z1 & x2)} X^x Z^z, then re-normalize the i^{popc(x & z)} prefactors
    k = bin(x1 & z1).count("1") + bin(x2 & z2).count("1") - bin(x & z).count("1") + 2 * bin(z1 & x2).count("1")
    return 1j ** (k % 4), (x, z)


def obs_square(terms):
    acc = {}
    for x1, z1, c1 in terms:
        for x2, z2, c2 in terms:
            ph, k = pauli_mul((x1, z1), (x2, z2))
            acc[k] = acc.get(k, 0j) + ph * c1 * c2
    out = []
    for (x, z), c in sorted(acc.items()):
        if abs(c.imag) > 1e-12:
            raise ValueError("A^2 has an imaginary coefficient")
        if abs(c.real) > 1e-15:
            out.append((x, z, c.real))
    return out


# ======================================================================== circuits
def place(c, owned, qoff, poff):
    """Append an OwnedCircuit's ops to Circuit c, shifted by qoff qubits and poff parameters."""
    for op in owned.ops:
        o = _abi.HyqOp.from_buffer_copy(op)
        for t in range(2):
            if o.q[t] >= 0:
                o.q[t] += qoff
        o.x, o.z = o.x << qoff, o.z << qoff
        for t in range(3):
            if o.a[t].param >= 0:
                o.a[t].param += poff
        c._ops.append(o)


def value(backend, circ, O, theta=None):
    m, _, _, _ = backend.eval_averages(circ, [O], theta=theta)
    return m[0]


def angle(theta, i):
    return param(i) if theta is None else float(theta[i])


# ======================================================================== W1 data: 4 spatial modes, chemist's (pq|rs)
H1_UT = (-2.4011006251073086, 8.539631425112362e-16, -2.249721433955915e-16, 0.40830953793357566, -2.3860177520091184,
         0.23631299151657315, -1.8813977948060993e-15, -1.4959251512474108, 3.193249976689147e-16, -1.474604217981216)
G2_UNIQ = (0.6331385068757565, -1.0565207992733464e-16, 0.04722322683562776, 0.5986255206209039, -1.9775598665888546e-16,
           0.7829953774743391, 3.7790612077545547e-16, 0.028579677066486814, 2.887727091264909e-17, 0.07092757725539232,
           -0.043220615041406896, -1.3326847082013268e-16, -0.12129208436711149, -3.08709235615622e-16, 0.068610005644724,
           0.5715070289847536, -4.704227092452031e-16, 0.5490612850714506, -2.1723394953243096e-16, -0.044565605841048885,
           0.5971404514284617, -0.09042653030701792, 1.1014524825501753e-16, -0.16011082222436138, 1.688400517438877e-16,
           0.07837729360916937, -0.037926800071066614, 0.15245490467329892, 4.721618543475171e-16, -0.002338636822065716,
           4.465453192429899e-16, 0.04441669671215579, -3.05867924617993e-16, 8.562831315829662e-19, 1.9491193514865316e-17,
           0.06895321629286282, 1.0679085236118968e-16, 0.04760276193376169, -4.200093683932096e-16, 0.06453104398458777,
           -3.110246481055473e-16, -6.131988532790004e-16, 4.1703245544499954e-16, 0.05790133115583348, 0.11533312279527623,
           0.6108565727439855, -1.101864824138286e-16, 0.6083488464946442, 3.9838984401003373e-16, -0.04151100291061912,
           0.5663523719913514, -0.09323215923598309, 6.331043678655802e-16, 3.3170168819401274e-16, 0.6196226543531135)
E_CORE = -69.10487996820807
REFS = [0b0011, 0b0101, 0b1010]
HF_MASK = 0x33  # blocked spin: mode (p, sigma) -> p + 4 sigma; 2 alpha + 2 beta in the lowest modes


def tensors(N=4):
    h = [[0.0] * N for _ in range(N)]
    it = iter(H1_UT)
    for p in range(N):
        for q in range(p, N):
            h[p][q] = h[q][p] = next(it)
    g = [[[[0.0] * N for _ in range(N)] for _ in range(N)] for _ in range(N)]
    pairs = [(p, q) for p in range(N) for q in range(p + 1)]
    it = iter(G2_UNIQ)
    for a, (p, q) in enumerate(pairs):
        for (r, s) in pairs[:a + 1]:
            v = next(it)
            for (i, j) in ((p, q), (q, p)):
                for (k, l) in ((r, s), (s, r)):
                    g[i][j][k][l] = g[k][l][i][j] = v
    return h, g


def sector_fci(terms, nq=8, na=2, nb=2):
    """Lowest eigenvalue in the (na, nb) particle sector (blocked spin), by Jacobi on the projected matrix."""
    basis = [b for b in range(1 << nq) if bin(b & 0xF).count("1") == na and bin(b >> 4).count("1") == nb]
    idx = {b: i for i, b in enumerate(basis)}
    M = [[0.0] * len(basis) for _ in basis]
    for j, b in enumerate(basis):
        for x, z, c in terms:
            ph, b2 = pauli_on_basis(x, z, b)
            if b2 in idx:
                M[idx[b2]][j] += (c * ph).real
    return jacobi_eigs(M)[0]


def forged_mirror(sim, U, theta, refs, H):
    """Independent 8Q check: h_nm from |s_n>, (|s_n> + |s_m>)/sqrt2 under U (x) U on the uncut 8-qubit register."""
    N, P = U.nqubits, U.nparams
    s = [b | (b << N) for b in refs]

    def energy(prep):
        c = Circuit(2 * N, 2 * P)
        prep(c)
        place(c, U, 0, 0)
        place(c, U, N, P)
        return value(sim, c, H, list(theta) + list(theta))

    def basis(sn):
        return lambda c: [c.x(q) for q in range(2 * N) if sn >> q & 1]

    def sup(sn, sm):
        d = next(q for q in range(2 * N) if not (sn >> q & 1) and (sm >> q & 1))

        def prep(c):
            basis(sn)(c)
            c.h(d)
            for q in range(2 * N):
                if q != d and ((sn ^ sm) >> q & 1):
                    c.cx(d, q)
        return prep

    k = len(s)
    h = [[0.0] * k for _ in range(k)]
    for n in range(k):
        h[n][n] = energy(basis(s[n]))
    for n in range(k):
        for m in range(n + 1, k):
            h[n][m] = h[m][n] = energy(sup(s[n], s[m])) - 0.5 * (h[n][n] + h[m][m])
    return jacobi_eigs(h)[0]


def schmidt_circuit(U):
    """lambda0 |0011>|0011> + lambda1 |0101>|0101> + lambda2 |1010>|1010>, then U (x) U (params: a, b, theta...).
    Sector A holds the label in (q2, q3) = 00 / 10 / 01 and decodes q0 = NOT q3, q1 = NOT q2. Two CX gates copy the
    label to sector B, the only gates that cross the 4Q | 4Q cut, and B decodes it the same way."""
    c = Circuit(8, 2 + U.nparams)
    c.ry(3, param(0))                       # amp(q3 = 1) = sin(a / 2) = lambda2
    c.x(3)                                  # RY(b) on q2, controlled on q3 = 0: amp(q2 = 1) / amp(q2 = 0) = tan(b / 2)
    c.ry(2, param(1, 0.5))
    c.cx(3, 2)
    c.ry(2, param(1, -0.5))
    c.cx(3, 2)
    c.x(3)
    c.cx(2, 6)
    c.cx(3, 7)
    for base in (0, 4):
        c.x(base)
        c.cx(base + 3, base)
        c.x(base + 1)
        c.cx(base + 2, base + 1)
    place(c, U, 0, 2)
    place(c, U, 4, 2)
    return c


def w1_circuit(kind, theta=None):
    """Track (b) ansatz from the reference determinant: RY^8, intra-block CZ ladder, RY^8, bridge gates, RY^8."""
    c = Circuit(8, 0 if theta is not None else (25 if kind == "4+4" else 24))
    for q in range(8):
        if HF_MASK >> q & 1:
            c.x(q)
    p = 0
    for q in range(8):
        c.ry(q, angle(theta, p)); p += 1
    intra = [(0, 1), (1, 2), (2, 3), (4, 5), (5, 6), (6, 7)] if kind == "4+4" else [(0, 1), (2, 3), (4, 5), (6, 7)]
    for a, b in intra:
        c.cz(a, b)
    for q in range(8):
        c.ry(q, angle(theta, p)); p += 1
    if kind == "4+4":  # alpha-beta correlators of the same spatial mode cross the 4Q|4Q cut
        c.rzz(0, 4, angle(theta, p)); p += 1
        c.cz(1, 5)
    else:
        for a, b in ((1, 2), (3, 4), (5, 6)):
            c.cz(a, b)
    for q in range(8):
        c.ry(q, angle(theta, p)); p += 1
    return c


BLOCKS = {"4+4": [0, 0, 0, 0, 1, 1, 1, 1], "4x2": [0, 0, 1, 1, 2, 2, 3, 3], "3+3+2": [0, 0, 0, 1, 1, 1, 2, 2]}


def w1(sim, out):
    print("\n[W1] 8Q VQE, 185-term active-space benchmark (blocked-spin JW), E_core = %.8f" % E_CORE)
    h1, g2 = tensors()
    H8 = cf.blocked_jw_from_fermion_tensors(h1, g2, E_CORE)
    ident = sum(1 for x, z, _ in H8.terms if x == 0 and z == 0)
    a_only = sum(1 for x, z, _ in H8.terms if (x | z) and not ((x | z) >> 4))
    b_only = sum(1 for x, z, _ in H8.terms if (x | z) and not ((x | z) & 0xF))
    cross = len(H8.terms) - ident - a_only - b_only
    print("    census: %d terms = %d identity + %d A-only + %d B-only + %d A x B" % (len(H8.terms), ident, a_only, b_only, cross))
    expect((len(H8.terms), ident, a_only, b_only, cross) == (185, 1, 28, 28, 128), "185-term census")
    t = time.time()
    E_fci = sector_fci(H8.terms)
    hf = Circuit(8)
    for q in range(8):
        if HF_MASK >> q & 1:
            hf.x(q)
    E_rhf = value(sim, hf, H8)
    print("    E_RHF %.8f   E_FCI (2a,2b sector, 36 x 36 Jacobi) %.8f   correlation %.6f mHa  (%.2f s)"
          % (E_rhf, E_fci, (E_rhf - E_fci) * 1e3, time.time() - t))
    expect(abs(E_fci + 74.99542977) <= 1e-7 and abs(E_rhf + 74.96292721) <= 1e-7, "E_FCI / E_RHF reference values")

    # ---- Track (a): 4Q + 4Q forging, Eddins hop ansatz (3 layers, 9 parameters)
    U = cut.forge_hop_ansatz(4, 3)
    rng = random.Random(1)
    t = time.time()
    best = None
    for _ in range(8):  # multi-start: the hop-ansatz landscape has a 2.54 mHa local minimum
        x0 = [rng.uniform(-0.5, 0.5) for _ in range(U.nparams)]
        r = hyq.run(cut.ForgedVQE(U, REFS, H8, COBYLA(x0, max_evals=4000, rhobeg=0.4, rhoend=1e-9)), sim)
        if best is None or r.values[0] < best[0]:
            best = (r.values[0], list(r.values[1 + len(REFS):]), r)
    E_f, th = best[0], best[1]
    r1 = hyq.run(cut.ForgedVQE(U, REFS[:1], H8, COBYLA([0.1] * U.nparams, max_evals=2000, rhobeg=0.4, rhoend=1e-9)), sim)
    E_k1 = r1.values[0]
    f = cut.forge_eval_energy(U, th, REFS, H8, sim)
    E_mir = forged_mirror(sim, U, th, REFS, H8)
    E_heis = cut.forge_eval_energy(U, th, REFS, H8, sim, picture="heisenberg").energy
    E_prod = cut.forge_eval_energy(U, th, REFS, H8, sim, prep="product").energy
    print("    Track (a) 4Q+4Q forging, EDDINS_CZ x 3 layers (9 params), 8 COBYLA starts (%.1f s):" % (time.time() - t))
    print("      k = 1 {0b0011}:         E %.8f  (%.4f mHa above FCI; a product state)" % (E_k1, (E_k1 - E_fci) * 1e3))
    print("      k = 3 {0011,0101,1010}: E %.8f  (%.4f mHa above FCI), lambda = (%s)"
          % (f.energy, (f.energy - E_fci) * 1e3, ", ".join("%+.6f" % v for v in f.lambdas)))
    print("      exact 8Q mirror of the forged state at theta*: %.12f  |dE| %.1e" % (E_mir, abs(f.energy - E_mir)))
    print("      Heisenberg %.12f  product prep %.12f  (|d| %.1e / %.1e)"
          % (E_heis, E_prod, abs(E_heis - f.energy), abs(E_prod - f.energy)))
    expect(abs(f.energy - E_mir) <= 1e-8, "G3.2 forged == exact forged state at theta* (%.1e)" % abs(f.energy - E_mir))
    expect(abs(E_heis - f.energy) <= 1e-12 and abs(E_prod - f.energy) <= 1e-12, "Schrodinger / Heisenberg / product")
    expect((f.energy - E_fci) * 1e3 < 1.6, "k = 3 forging within 1.6 mHa of FCI")
    expect(abs(E_k1 - E_rhf) <= 1e-6, "k = 1 forging (optimized separately) == E_RHF (%.1e)" % abs(E_k1 - E_rhf))
    out["w1_theta"], out["w1_E"] = th, f.energy

    # ---- Track (b): the same Schmidt state as one 8Q circuit, cut instead of forged (4Q + 4Q, 2 cut CX gates)
    c = schmidt_circuit(U)
    plan = cut.CutPlan(c, 2, BLOCKS["4+4"])
    info = plan.info
    lam = f.lambdas
    x_star = [2 * math.asin(lam[2]), 2 * math.atan2(lam[1], lam[0])] + list(th)
    E_cs = cut.cut_eval_observable(plan, H8, x_star, sim).value
    devs = [NoiselessSim(_abi.HYQ_SIM_NATIVE_SV, 0, 7) for _ in range(2)]
    mux = cut.MuxBackend(devs, max_qubits=[5, 5])
    t = time.time()
    rng = random.Random(5)
    bestc = None
    for _ in range(6):
        x0 = [rng.uniform(-0.5, 0.5) for _ in range(c.nparams)]
        r = hyq.run(cut.CutVQE(plan, H8, COBYLA(x0, max_evals=4000, rhobeg=0.4, rhoend=1e-9)), mux)
        if bestc is None or r.values[0] < bestc[0]:
            bestc = (r.values[0], list(r.values[1:1 + c.nparams]), r.cost.circuits)
    dt_c = time.time() - t
    t = time.time()
    r0 = random.Random(11)
    rb = hyq.run(cut.CutBlockVQE(plan, H8, [r0.uniform(-0.5, 0.5) for _ in range(c.nparams)], surrogate="homotopy",
                                 max_sweeps=20), mux)
    dt_b = time.time() - t
    worst = 0.0
    rr = random.Random(3)
    for tt in [x_star, bestc[1]] + [[rr.uniform(-math.pi, math.pi) for _ in range(c.nparams)] for _ in range(3)]:
        worst = max(worst, abs(cut.cut_eval_observable(plan, H8, tt, mux).value - value(sim, c, H8, tt)))
    print("    Track (b) the same Schmidt state as one 8Q circuit: label prep in A, 2 CX copy it across the 4Q|4Q cut,")
    print("    local decode, then U (x) U. k_cuts %d, T^2 %d, dedup %d sub-circuits, max width %dQ, over MuxBackend(2 x 5Q):"
          % (info.ncut_ops, info.full_cpm_terms, info.deduplicated_subcircuits, info.max_exec_qubits))
    print("      at forging's (lambda*, theta*):      E %.12f  |cut - forged| %.1e" % (E_cs, abs(E_cs - f.energy)))
    print("      CutVQE, 6 COBYLA starts (%.1f s):      E %.8f  (%.4f mHa above FCI, %d sub-circuits run)"
          % (dt_c, bestc[0], (bestc[0] - E_fci) * 1e3, bestc[2]))
    print("      Murris HOMOTOPY block VQE, 20 sweeps from a random start (%.1f s): E %.8f  (%.4f mHa above FCI)"
          % (dt_b, rb.values[0], (rb.values[0] - E_fci) * 1e3))
    print("      cut vs uncut 8Q at 5 parameter points: max |diff| %.1e" % worst)
    expect(abs(E_cs - f.energy) <= 1e-12, "W1 cut Schmidt circuit == forged energy (%.1e)" % abs(E_cs - f.energy))
    expect(worst <= 1e-12, "W1 4+4 cut == uncut 8Q (%.1e)" % worst)
    expect((info.ncut_ops, info.full_cpm_terms, info.deduplicated_subcircuits, info.max_exec_qubits) == (2, 16, 20, 5),
           "W1 4+4 plan census")
    expect((bestc[0] - E_fci) * 1e3 < 1.6, "W1 Track (b) CutVQE within 1.6 mHa")
    out["w1b_4+4"] = (plan, bestc[1])
    mux.close()
    for d in devs:
        d.close()
    # ---- 4 x 2Q: a generic RY-CZ circuit with 3 bridge CZs over 4 x 3Q devices (routing and parity)
    c4 = w1_circuit("4x2")
    plan4 = cut.CutPlan(c4, 4, BLOCKS["4x2"])
    i4 = plan4.info
    nodes = [NoiselessSim(_abi.HYQ_SIM_NATIVE_SV, 0, 7) for _ in range(4)]
    mux4 = cut.MuxBackend(nodes, max_qubits=[3] * 4)
    r0 = random.Random(11)
    r4 = hyq.run(cut.CutBlockVQE(plan4, H8, [r0.uniform(-0.02, 0.02) for _ in range(c4.nparams)], surrogate="homotopy",
                                 max_sweeps=10), mux4)
    th4 = list(r4.values[1:1 + c4.nparams])
    worst = 0.0
    for tt in [th4] + [[rr.uniform(-math.pi, math.pi) for _ in range(c4.nparams)] for _ in range(3)]:
        worst = max(worst, abs(cut.cut_eval_observable(plan4, H8, tt, mux4).value - value(sim, w1_circuit("4x2", tt), H8)))
    print("    4 x 2Q generic RY-CZ circuit, 3 cut bridge CZs over MuxBackend(4 x 3Q): k_cuts %d, T^2 %d, dedup %d, width %dQ"
          % (i4.ncut_ops, i4.full_cpm_terms, i4.deduplicated_subcircuits, i4.max_exec_qubits))
    print("      HOMOTOPY block VQE (10 sweeps): E %.8f, %.4f mHa above RHF (the determinant is a stationary point of this"
          % (r4.values[0], (r4.values[0] - E_rhf) * 1e3))
    print("      number-breaking ansatz, so it routes and reconstructs exactly but finds no correlation); |cut - 8Q| %.1e"
          % worst)
    expect(worst <= 1e-12, "W1 4x2 cut == uncut 8Q (%.1e)" % worst)
    expect((i4.ncut_ops, i4.deduplicated_subcircuits, i4.max_exec_qubits) == (3, 26, 3), "W1 4x2 plan census")
    out["w1b_4x2"] = (plan4, th4)
    mux4.close()
    for n_ in nodes:
        n_.close()
    out["H8"] = H8


# ======================================================================== W2: VQLS
A_TERMS = ([(0, 0, 2.5)] + [(1 << q, 0, -0.25) for q in range(8)] +
           [(0, (1 << a) | (1 << (a + 1)), -0.20) for a in (0, 2, 4, 6)] +
           [(0, (1 << a) | (1 << (a + 1)), -0.15) for a in (1, 3, 5)])


def w2_circuit(theta=None, bridges=((1, 2), (3, 4), (5, 6))):
    c = Circuit(8, 0 if theta is not None else 32)
    p = 0
    for layer in range(4):
        for q in range(8):
            c.ry(q, angle(theta, p)); p += 1
        if layer in (0, 2):
            for a in (0, 2, 4, 6):
                c.cz(a, a + 1)
        elif layer == 1:
            for a, b in bridges:
                c.cz(a, b)
    return c


def ry_cz_state(theta, bridges=((1, 2), (3, 4), (5, 6))):
    """Independent stdlib statevector of w2_circuit (real amplitudes)."""
    v = [0.0] * 256
    v[0] = 1.0
    p = 0
    for layer in range(4):
        for q in range(8):
            cth, sth = math.cos(theta[p] / 2), math.sin(theta[p] / 2)
            p += 1
            m = 1 << q
            for b in range(256):
                if not b & m:
                    a0, a1 = v[b], v[b | m]
                    v[b], v[b | m] = cth * a0 - sth * a1, sth * a0 + cth * a1
        pairs = [(0, 1), (2, 3), (4, 5), (6, 7)] if layer in (0, 2) else (list(bridges) if layer == 1 else [])
        for a, b_ in pairs:
            mm = (1 << a) | (1 << b_)
            for b in range(256):
                if b & mm == mm:
                    v[b] = -v[b]
    return v


def solve_cg(terms, b):
    x = [0j] * len(b)
    r = list(b)
    pv = list(r)
    rs = vdot(r, r).real
    for _ in range(400):
        Ap = apply_obs(terms, pv)
        al = rs / vdot(pv, Ap).real
        x = [xi + al * pi for xi, pi in zip(x, pv)]
        r = [ri - al * ai for ri, ai in zip(r, Ap)]
        rn = vdot(r, r).real
        if rn < 1e-30:
            break
        pv = [ri + rn / rs * pi for ri, pi in zip(r, pv)]
        rs = rn
    return x


def w2_pieces(plan_b, plan, A, A2, theta, be):
    me = cut.cut_eval_matrix_element(plan_b, [], plan, theta, be, A)
    num = me.value ** 2 + me.value_im ** 2
    den = cut.cut_eval_observable(plan, A2, theta, be).value
    return num, den


def w2(sim, out):
    print("\n[W2] 8Q VQLS: A = 2.5 I - 0.25 sum X - 0.20 (Z0Z1+Z2Z3+Z4Z5+Z6Z7) - 0.15 (Z1Z2+Z3Z4+Z5Z6), b = H^8|0>")
    A = Observable(A_TERMS)
    A2 = Observable(obs_square(A_TERMS))
    bvec = [1 / 16.0 + 0j] * 256
    xs = solve_cg(A_TERMS, bvec)
    nx = math.sqrt(vdot(xs, xs).real)
    xs = [v / nx for v in xs]
    hb = Circuit(8)
    for q in range(8):
        hb.h(q)
    plan_b = cut.CutPlan(hb, 4, BLOCKS["4x2"])
    plan = cut.CutPlan(w2_circuit(), 4, BLOCKS["4x2"])
    info = plan.info

    def fid(theta):
        v = ry_cz_state(theta)
        return abs(sum(a.conjugate() * b for a, b in zip(xs, v))) ** 2

    def cost(theta):
        n, d = w2_pieces(plan_b, plan, A, A2, theta, sim)
        return 1.0 - n / d

    # coordinate descent: with every other angle fixed, num and den are each a + b cos t + c sin t, so a 3-point fit
    # per coordinate gives the exact 1-D cost; minimize it on a fine grid (Rotosolve generalized to a ratio)
    rng = random.Random(7)
    th = [rng.uniform(-0.3, 0.3) + (math.pi / 2 if i < 8 else 0.0) for i in range(32)]
    t = time.time()
    evals = 0
    hist = [cost(th)]
    for sweep in range(8):
        for i in range(32):
            pts = []
            for s in (0.0, 2 * math.pi / 3, -2 * math.pi / 3):
                tt = list(th)
                tt[i] = th[i] + s
                pts.append(w2_pieces(plan_b, plan, A, A2, tt, sim))
                evals += 1

            def fit(vals):
                a0 = sum(vals) / 3
                bc = (2 / 3) * (vals[0] - 0.5 * vals[1] - 0.5 * vals[2])
                bs = (vals[1] - vals[2]) / math.sqrt(3)
                return a0, bc, bs
            fn, fd = fit([p[0] for p in pts]), fit([p[1] for p in pts])
            bestv, bests = None, 0.0
            for g in range(720):
                s = g * 2 * math.pi / 720
                n_ = fn[0] + fn[1] * math.cos(s) + fn[2] * math.sin(s)
                d_ = fd[0] + fd[1] * math.cos(s) + fd[2] * math.sin(s)
                cval = 1 - n_ / d_
                if bestv is None or cval < bestv:
                    bestv, bests = cval, s
            th[i] += bests
        hist.append(cost(th))
    dt = time.time() - t
    F = fid(th)
    # uncut 8Q references at the same theta: <A^2> and <b|A|psi> on the full 8-qubit register
    c8 = w2_circuit(th)
    me8 = hyq.eval_matrix_element(hb, c8, A, sim)
    n8, d8 = abs(me8.value) ** 2, value(sim, c8, A2)
    n_c, d_c = w2_pieces(plan_b, plan, A, A2, th, sim)
    dpar = max(abs(n8 - n_c), abs(d8 - d_c))
    # analytic check of the cost: 1 - |<b|A|psi>|^2 / <psi|A^2|psi> from the stdlib statevector
    v = ry_cz_state(th)
    Av = apply_obs(A_TERMS, v)
    c_ref = 1 - abs(vdot(bvec, Av)) ** 2 / vdot(Av, Av).real
    # Trap #2 control: the same number of (num, den) evaluations spent on random parameter draws, best cost kept
    draws = [[rng.uniform(-math.pi, math.pi) for _ in range(32)] for _ in range(evals)]
    scored = sorted((cost(d), fid(d)) for d in draws)
    rand_f = sorted(f_ for _, f_ in scored)
    med, best_rand = rand_f[len(rand_f) // 2], scored[0][1]
    print("    4 x 2Q blocks, 3 cut bridge CZs: k_cuts %d, T^2 %d, dedup %d sub-circuits, max width %dQ"
          % (info.ncut_ops, info.full_cpm_terms, info.deduplicated_subcircuits, info.max_exec_qubits))
    print("    cost per sweep: %s  (%d (num, den) evaluations, %.1f s)" % ("  ".join("%.5f" % h for h in hist), evals, dt))
    print("    fidelity |<x*|psi(theta*)>|^2 = %.6f; equal-budget random control (%d draws): best-cost draw %.4f, median %.4f"
          % (F, len(rand_f), best_rand, med))
    print("    cut vs uncut 8Q (num, den) |diff| %.1e; cost vs stdlib statevector |diff| %.1e" % (dpar, abs(cost(th) - c_ref)))
    expect(F >= 0.97, "W2 fidelity %.4f >= 0.97" % F)
    expect(F > 5 * best_rand, "W2 > 5x the best equal-budget random draw (%.4f)" % best_rand)
    expect(dpar <= 1e-12 and abs(cost(th) - c_ref) <= 1e-12, "W2 cut == uncut (%.1e)" % dpar)
    expect((info.ncut_ops, info.full_cpm_terms, info.deduplicated_subcircuits, info.max_exec_qubits) == (3, 64, 26, 3),
           "W2 plan census")
    # 4Q + 4Q companion: the same ansatz with only the (3, 4) bridge crossing the cut
    plan2 = cut.CutPlan(w2_circuit(), 2, BLOCKS["4+4"])
    plan2_b = cut.CutPlan(hb, 2, BLOCKS["4+4"])
    n2, d2 = w2_pieces(plan2_b, plan2, A, A2, th, sim)
    i2 = plan2.info
    print("    companion 4Q+4Q: k_cuts %d, T^2 %d, dedup %d, width %dQ: cost %.6f (|d| vs 4 x 2Q %.1e)"
          % (i2.ncut_ops, i2.full_cpm_terms, i2.deduplicated_subcircuits, i2.max_exec_qubits, 1 - n2 / d2,
             abs((1 - n2 / d2) - cost(th))))
    expect(abs((1 - n2 / d2) - cost(th)) <= 1e-12, "W2 4Q+4Q companion == 4 x 2Q")
    out["w2"] = (plan_b, plan, A, A2, th)


# ======================================================================== W3: real-time Krylov
INTRA, BRIDGE, HX, DT = [(0, 1), (1, 2), (3, 4), (4, 5), (6, 7)], [(2, 3), (5, 6)], 0.7, 0.40


def tfim():
    terms = [(0, (1 << a) | (1 << b), -1.0) for a, b in INTRA] + [(0, (1 << a) | (1 << b), -0.35) for a, b in BRIDGE]
    return terms + [(1 << q, 0, -HX) for q in range(8)]


def w3_circuit(steps):
    c = Circuit(8)
    for q in range(8):
        c.ry(q, 0.65)
    for _ in range(steps):
        for a, b in INTRA:
            c.rzz(a, b, -2.0 * DT)
        for a, b in BRIDGE:
            c.rzz(a, b, -0.70 * DT)
        for q in range(8):
            c.rx(q, -2.0 * HX * DT)
    return c


def lanczos_min(terms, n=256, iters=80):
    rng = random.Random(5)
    v = [complex(rng.uniform(-1, 1)) for _ in range(n)]
    nv = math.sqrt(vdot(v, v).real)
    V = [[a / nv for a in v]]
    al, be = [], []
    for j in range(iters):
        w = apply_obs(terms, V[-1])
        a = vdot(V[-1], w).real
        al.append(a)
        for u in V:  # full re-orthogonalization
            cc = vdot(u, w)
            w = [wi - cc * ui for wi, ui in zip(w, u)]
        b = math.sqrt(vdot(w, w).real)
        if b < 1e-12 or j == iters - 1:
            break
        be.append(b)
        V.append([wi / b for wi in w])
    k = len(al)
    T = [[0.0] * k for _ in range(k)]
    for i in range(k):
        T[i][i] = al[i]
        if i + 1 < k:
            T[i][i + 1] = T[i + 1][i] = be[i]
    return jacobi_eigs(T)[0]


def w3_gram(H, M, be, toeplitz=False):
    """Krylov Gram pair on |psi_m> = U^m |ref>, every element a cut CTRL_BOTH matrix element.
    Exact (default): S_ij = <psi_i|psi_j>, H_ij = <psi_i|H|psi_j>, both sides cut (T_a T_b <= 4096 at M = 4).
    toeplitz=True: the shortcut S_d = <ref|U^d|ref>, H_d = <ref|H U^d|ref> (T_a = 1); exact for S (U is unitary)
    but not for H, because the Trotter step does not commute with H."""
    plans = [cut.CutPlan(w3_circuit(m), 3, BLOCKS["3+3+2"]) for m in range(M)]
    S = [[0j] * M for _ in range(M)]
    Hm = [[0j] * M for _ in range(M)]
    terms = 0
    for i in range(M):
        for j in range(i, M):
            a, b = (plans[0], plans[j - i]) if toeplitz else (plans[i], plans[j])
            s = cut.cut_eval_matrix_element(a, [], b, [], be, max_cut_terms=4096)
            h = cut.cut_eval_matrix_element(a, [], b, [], be, H, max_cut_terms=4096)
            terms = max(terms, h.terms_evaluated)
            S[i][j], Hm[i][j] = complex(s.value, s.value_im), complex(h.value, h.value_im)
            S[j][i], Hm[j][i] = S[i][j].conjugate(), Hm[i][j].conjugate()
    return S, Hm, plans, terms


def w3(sim, out):
    print("\n[W3] 8Q real-time Krylov on a 3-cluster TFIM: J_intra 1.0, J_bridge 0.35 (cut), h_x 0.7, dt 0.40")
    H = Observable(tfim())
    E0 = lanczos_min(tfim())
    Einit = value(sim, w3_circuit(0), H)
    print("    E0 (Lanczos) %.6f, reference RY(0.65)^8: E %.6f; only the 2 bridge RZZs per Trotter step are cut"
          % (E0, Einit))
    print("      %3s %10s %10s %8s %6s %13s %12s" % ("M", "k_cut(max)", "T_a T_b", "width", "", "E_QKD", "err removed"))
    t = time.time()
    Es = {}
    for M in (2, 3, 4):
        S, Hm, plans, terms = w3_gram(H, M, sim)
        ev, _, _ = hyq.gevp_solve(Hm, S)
        Es[M] = ev[0]
        print("      %3d %10d %10d %7dQ %6s %13.6f %11.1f%%" % (M, plans[-1].info.ncut_ops, terms,
                                                            max(p.info.max_exec_qubits for p in plans), "", ev[0],
                                                            100 * (Einit - ev[0]) / (Einit - E0)))
    dt = time.time() - t
    # uncut 8Q references for the M = 4 Gram pair
    worst = 0.0
    for i in range(4):
        for j in range(i, 4):
            su = complex(hyq.eval_overlap(w3_circuit(i), w3_circuit(j), sim).value)
            hu = complex(hyq.eval_matrix_element(w3_circuit(i), w3_circuit(j), H, sim).value)
            worst = max(worst, abs(S[i][j] - su), abs(Hm[i][j] - hu))
    St, Ht, _, tt = w3_gram(H, 4, sim, toeplitz=True)
    evt = hyq.gevp_solve(Ht, St)[0][0]
    print("    cut vs uncut 8Q Gram elements max |diff| %.1e (%.1f s); zero variational parameters" % (worst, dt))
    print("    Toeplitz shortcut H_d = <ref|H U^d|ref> (T_a = 1, T_b <= %d) at M = 4: %.6f, below E0: not variational"
          % (tt, evt))
    print("    under Trotter error, so the exact two-sided Gram above is the one reported")
    expect(worst <= 1e-12, "W3 cut == uncut Gram elements (%.1e)" % worst)
    expect(all(e >= E0 - 1e-9 for e in Es.values()), "W3 exact Gram energies are variational")
    expect(Es[2] >= Es[3] >= Es[4], "W3 energies decrease with M")
    expect(plans[-1].info.ncut_ops == 6 and max(p.info.max_exec_qubits for p in plans) <= 4, "W3 lag-3 census")
    expect((Einit - Es[4]) / (Einit - E0) >= 0.45, "W3 M = 4 removes >= 45%% of the error (%.1f%%)"
           % (100 * (Einit - Es[4]) / (Einit - E0)))
    out["w3"] = H


# ======================================================================== W4: QAOA Max-Cut
EDGES3 = [(0, 1, 1.0), (1, 2, 1.0), (0, 2, 1.0), (3, 4, 1.0), (4, 5, 1.0), (3, 5, 1.0), (6, 7, 1.2), (2, 3, 0.5), (5, 6, 0.5)]
EDGES4 = [(0, 1, 1.0), (2, 3, 1.0), (4, 5, 1.0), (6, 7, 1.0), (1, 2, 0.5), (3, 4, 0.5), (5, 6, 0.5)]


def maxcut_h(edges):
    return Observable([(0, (1 << a) | (1 << b), w / 2) for a, b, w in edges] + [(0, 0, -sum(w for _, _, w in edges) / 2)])


def brute_maxcut(edges):
    return max(sum(w for a, b, w in edges if (z >> a & 1) != (z >> b & 1)) for z in range(256))


def w4(sim, out):
    print("\n[W4] 8Q QAOA Max-Cut, 3 clusters (3+3+2: two triangles + a dimer, bridges (2,3), (5,6) at weight 0.5)")
    HC = maxcut_h(EDGES3)
    opt_cut = brute_maxcut(EDGES3)
    print("    exact Max-Cut %.4f (brute force over 256 cuts)" % opt_cut)
    expect(abs(opt_cut - 6.2) <= 1e-12, "W4 optimum 6.2")
    print("      %2s %6s %5s %6s %6s %12s %7s %9s" % ("p", "k_cut", "T^2", "dedup", "width", "<H_C>", "ratio", "|cut-8Q|"))
    rng = random.Random(4)
    for p in (1, 2):
        ans = hyq.qaoa_ansatz(8, HC, p)
        plan = cut.CutPlan(ans, 3, BLOCKS["3+3+2"])
        info = plan.info
        best = None
        for _ in range(6 if p == 1 else 8):
            x0 = [rng.uniform(0.1, 1.0) for _ in range(p)] + [rng.uniform(0.1, 1.0) for _ in range(p)]
            r = hyq.run(cut.CutVQE(plan, HC, COBYLA(x0, max_evals=300, rhobeg=0.3, rhoend=1e-8)), sim)
            if best is None or r.values[0] < best[0]:
                best = (r.values[0], list(r.values[1:1 + 2 * p]))
        E, th = best
        d8 = abs(cut.cut_eval_observable(plan, HC, th, sim).value - value(sim, ans, HC, th))
        ratio = -E / opt_cut
        print("      %2d %6d %5d %6d %5dQ %12.6f %7.4f %9.1e" % (p, info.ncut_ops, info.full_cpm_terms,
                                                             info.deduplicated_subcircuits, info.max_exec_qubits, E, ratio, d8))
        expect(d8 <= 1e-12, "W4 p=%d cut == uncut (%.1e)" % (p, d8))
        expect(ratio >= (0.89 if p == 1 else 0.94), "W4 p=%d ratio %.4f" % (p, ratio))
        expect(info.ncut_ops == 2 * p and info.max_exec_qubits <= 4, "W4 p=%d census" % p)
        out["w4_p%d" % p] = (plan, HC, th, ans)
    # 4 x 2Q chain over 4 simulated 3-qubit nodes
    H4 = maxcut_h(EDGES4)
    opt4 = brute_maxcut(EDGES4)
    ans = hyq.qaoa_ansatz(8, H4, 1)
    plan = cut.CutPlan(ans, 4, BLOCKS["4x2"])
    info = plan.info
    nodes = [NoiselessSim(_abi.HYQ_SIM_NATIVE_SV, 0, 7) for _ in range(4)]
    mux = cut.MuxBackend(nodes, max_qubits=[3] * 4)
    best = None
    for _ in range(4):
        x0 = [rng.uniform(0.1, 1.0), rng.uniform(0.1, 1.0)]
        r = hyq.run(cut.CutVQE(plan, H4, COBYLA(x0, max_evals=200, rhobeg=0.3, rhoend=1e-8)), mux)
        if best is None or r.values[0] < best[0]:
            best = (r.values[0], list(r.values[1:3]), r.cost.circuits)
    d8 = abs(cut.cut_eval_observable(plan, H4, best[1], mux).value - value(sim, ans, H4, best[1]))
    print("    4 x 2Q chain (4 dimers, 3 bridges, Max-Cut %.1f), p = 1 over MuxBackend of 4 x 3Q nodes: k_cuts %d, "
          "T^2 %d, dedup %d, width %dQ" % (opt4, info.ncut_ops, info.full_cpm_terms, info.deduplicated_subcircuits,
                                           info.max_exec_qubits))
    print("      <H_C> %.6f, ratio %.4f, |cut - 8Q| %.1e, %d sub-circuits run" % (best[0], -best[0] / opt4, d8, best[2]))
    expect(d8 <= 1e-12 and info.deduplicated_subcircuits == 26 and info.max_exec_qubits == 3, "W4 4 x 2Q mux")
    mux.close()
    for n in nodes:
        n.close()


# ======================================================================== noisy Ourense
def noisy(out):
    print("\n[N] Noisy 5-qubit IBM Ourense (2019-09-29), SUPEROP_2N through the hyq compiler")
    if not OURENSE.exists():
        print("    calibration snapshot missing: skipped")
        return
    hw = hyq.Hardware.from_json(OURENSE)
    d0 = json.loads((OURENSE / "hardware.json").read_text())
    d0["ro_u"], d0["ro_d"] = [0.0] * len(d0["ro_u"]), [0.0] * len(d0["ro_d"])
    hw0 = hyq.Hardware(d0, "ourense-readout-free")
    ref = NoiselessSim(_abi.HYQ_SIM_NATIVE_SV, 0, 7)
    so = dict(method=_abi.HYQ_SIM_SUPEROP_2N, cp_policy=_abi.HYQ_CP_CLIP_AER)
    plan4, HC, th4, _ = out["w4_p1"]
    U, thf, H8 = cut.forge_hop_ansatz(4, 3), out["w1_theta"], out["H8"]
    plan_b, thb = out["w1b_4+4"]
    with hyq.Compiler(hw) as comp:
        with hyq.NoisySim(hw, comp, seed=9, **so) as dm, hyq.NoisySim(hw0, comp, seed=9, **so) as dm0:
            print("      %-34s %12s %12s %12s %20s %7s" % ("quantity (register)", "noiseless", "noisy", "readout-free",
                                                       "ReadoutFix (shots)", "sigma"))
            def cutv(plan, O, th):  # Track (b): (value, variance, flags)
                def f(be, **kw):
                    r = cut.cut_eval_observable(plan, O, th, be, **kw)
                    return r.value, r.variance, r.flags
                return f

            def forged(be, **kw):  # Track (a): forged energy on 4Q registers
                r = cut.forge_eval_energy(U, thf, REFS, H8, be, **kw)
                return r.energy, r.energy_var, r.flags
            # ReadoutFix(m) takes one static slice ro_u[:m] / ro_d[:m] for the whole request, while the compiler routes
            # sub-circuits onto different physical layouts; Ourense's readout rates are near-uniform (1.1 - 3.1 %), so
            # the residual stays well inside the shot error here. On strongly asymmetric devices, slice per item with
            # hyq.providers.slice_physical_readout instead.
            for name, fn, m, shots in (("W1 forged E (4Q, Track a)", forged, 4, 20000),
                                       ("W4 p=1 cut <H_C> (4Q, Track b)", cutv(plan4, HC, th4), 4, 20000),
                                       ("W1 4+4 cut <H> (5Q, Track b)", cutv(plan_b, H8, thb), 5, 20000)):
                En, Ed, E0 = fn(ref)[0], fn(dm)[0], fn(dm0)[0]
                with hyq.ReadoutFix(dm, list(hw.struct.ro_u[:m]), list(hw.struct.ro_d[:m]), m) as fx:
                    val, var, flags = fn(fx, shots_per_group=shots)
                sd = math.sqrt(max(var, 0.0))
                sig = abs(val - E0) / sd if sd > 0 else float("inf")
                print("      %-34s %12.5f %12.5f %12.5f %12.5f +- %.4f %6.2f" % (name, En, Ed, E0, val, sd, sig))
                expect(bool(flags & _abi.HYQ_FLAG_MITIGATED) and sd > 0 and sig <= 4.0,
                       "ReadoutFix(%d) %s %.2f sigma" % (m, name, sig))
            # Track (a) on 4Q registers: exact noisy forging (readout included, then readout-free) and ZNE
            fn_ = cut.forge_eval_energy(U, thf, REFS, H8, ref).energy
            fd = cut.forge_eval_energy(U, thf, REFS, H8, dm)
            f0 = cut.forge_eval_energy(U, thf, REFS, H8, dm0)
            with hyq.ZNE(dm0, (1, 3, 5)) as zn:
                fz = cut.forge_eval_energy(U, thf, REFS, H8, zn)
            print("      W1 forged E (4Q): noiseless %.5f, noisy %.5f, readout-free %.5f, readout-free + ZNE(1,3,5) %.5f"
                  % (fn_, fd.energy, f0.energy, fz.energy))
            expect(abs(fz.energy - fn_) < abs(f0.energy - fn_), "ZNE moves the forged energy toward noiseless")
            with hyq.ZNE(dm, (1, 3, 5)) as zn:
                rz = cut.cut_eval_observable(plan4, HC, th4, zn)
            print("      W4 p=1 cut <H_C> with ZNE(1,3,5): %.5f (raw %.5f, noiseless %.5f)"
                  % (rz.value, cut.cut_eval_observable(plan4, HC, th4, dm).value, cut.cut_eval_observable(plan4, HC, th4, ref).value))
            with hyq.NoisySim(hw, comp, seed=9, **so) as dmb:
                mux = cut.MuxBackend([dm, dmb])
                a = cut.cut_eval_observable(plan4, HC, th4, mux).value
                b = cut.cut_eval_observable(plan4, HC, th4, dm).value
                print("      two noisy Ourense devices behind MuxBackend: %.12f == single device %.12f" % (a, b))
                expect(abs(a - b) <= 1e-12, "noisy mux == single noisy device")
                mux.close()
    ref.close()


# ======================================================================== CPU vs GPU
def probe(be, out, shots=0):
    """Every workflow's quantities on one backend (sub-circuits only: <= 5 qubits)."""
    v = []
    U, thf, H8 = cut.forge_hop_ansatz(4, 3), out["w1_theta"], out["H8"]
    kw = {"shots_per_group": shots} if shots else {}
    f = cut.forge_eval_energy(U, thf, REFS, H8, be, **kw)
    v.append(("W1 forged E", f.energy, f.energy_var))
    for kind in ("4+4", "4x2"):
        plan, th = out["w1b_" + kind]
        r = cut.cut_eval_observable(plan, H8, th, be, **kw)
        v.append(("W1 cut %s" % kind, r.value, r.variance))
    plan_b, plan, A, A2, th = out["w2"]
    r = cut.cut_eval_observable(plan, A2, th, be, **kw)
    v.append(("W2 <A^2>", r.value, r.variance))
    if not shots:
        me = cut.cut_eval_matrix_element(plan_b, [], plan, th, be, A)
        v.append(("W2 <b|A|psi>", me.value, 0.0))
        S, Hm, _, _ = w3_gram(out["w3"], 4, be)
        v += [("W3 S_03 re", S[0][3].real, 0.0), ("W3 S_03 im", S[0][3].imag, 0.0), ("W3 H_23 re", Hm[2][3].real, 0.0),
              ("W3 H_23 im", Hm[2][3].imag, 0.0), ("W3 H_33", Hm[3][3].real, 0.0)]
    for p in (1, 2):
        plan, HC, th, _ = out["w4_p%d" % p]
        r = cut.cut_eval_observable(plan, HC, th, be, **kw)
        v.append(("W4 p=%d" % p, r.value, r.variance))
    return v


def gpu_parity(out):
    print("\n[G] CPU vs GPU parity")
    if not hyq.gpu_available():
        print("    no CUDA device: skipped")
        return
    print("    %s" % hyq.gpu_info())
    for name, m in (("NATIVE_SV", _abi.HYQ_SIM_NATIVE_SV), ("PTM_PAULI", _abi.HYQ_SIM_PTM_PAULI),
                    ("SUPEROP_2N", _abi.HYQ_SIM_SUPEROP_2N)):
        with NoiselessSim(m, 0, 7) as c, hyq.GpuNoiselessSim(m, 0, 7) as g:
            pc, pg = probe(c, out), probe(g, out)
        d = max(abs(a[1] - b[1]) for a, b in zip(pc, pg))
        print("    noiseless %-11s %2d quantities, GPU == CPU max |diff| %.1e" % (name, len(pc), d))
        expect(d <= 1e-11, "GPU noiseless %s parity %.1e" % (name, d))
    if not OURENSE.exists():
        return
    hw = hyq.Hardware.from_json(OURENSE)
    with hyq.Compiler(hw) as comp:
        for name, m in (("PTM_PAULI", _abi.HYQ_SIM_PTM_PAULI), ("SUPEROP_2N", _abi.HYQ_SIM_SUPEROP_2N)):
            with hyq.NoisySim(hw, comp, seed=9, method=m, cp_policy=_abi.HYQ_CP_CLIP_AER) as c, \
                    hyq.GpuNoisySim(hw, comp, seed=9, method=m, cp_policy=_abi.HYQ_CP_CLIP_AER) as g:
                pc, pg = probe(c, out), probe(g, out)
            d = max(abs(a[1] - b[1]) for a, b in zip(pc, pg))
            print("    Ourense   %-11s %2d quantities, GPU == CPU max |diff| %.1e" % (name, len(pc), d))
            expect(d <= 1e-11, "GPU noisy %s parity %.1e" % (name, d))
        with hyq.NoisySim(hw, comp, seed=9, method=_abi.HYQ_SIM_TRAJECTORIES, cp_policy=_abi.HYQ_CP_CLIP_AER) as c, \
                hyq.GpuNoisySim(hw, comp, seed=11, method=_abi.HYQ_SIM_TRAJECTORIES, cp_policy=_abi.HYQ_CP_CLIP_AER) as g:
            pc, pg = probe(c, out, shots=4000), probe(g, out, shots=4000)
        # every shot quantity (Track (a) forged energy and Track (b) cut values) carries a variance on both sides
        pos = all(a[2] > 0 and b[2] > 0 for a, b in zip(pc, pg))
        zs = [abs(a[1] - b[1]) / math.sqrt(a[2] + b[2]) for a, b in zip(pc, pg) if a[2] + b[2] > 0]
        print("    Ourense   TRAJECTORIES (4000 shots/group, independent seeds) %d / %d quantities (forged + cut), "
              "max |CPU - GPU| = %.2f sigma" % (len(zs), len(pc), max(zs)))
        for (nm, a, va), (_, b, vb) in zip(pc, pg):
            print("      %-12s CPU %.6f +- %.6f  GPU %.6f +- %.6f" % (nm, a, math.sqrt(va), b, math.sqrt(vb)))
        expect(pos and len(zs) == len(pc) == 6 and max(zs) <= 3.5,
               "GPU TRAJECTORIES: all 6 shot quantities positive-variance and within 3.5 sigma (%.2f)" % max(zs))


# ======================================================================== main
def main():
    t0 = time.time()
    flag = os.environ.get("HYQ_USE_GPU", "")
    have = hyq.gpu_available()
    if flag == "1" and not have:
        print("HYQ_USE_GPU=1 but this build / host has no CUDA device")
        return 1
    use = have and flag == "1"
    sim = hyq.GpuNoiselessSim(_abi.HYQ_SIM_NATIVE_SV, 0, 7) if use else NoiselessSim(_abi.HYQ_SIM_NATIVE_SV, 0, 7)
    print("hyq cutting & forging workflows | backend: %s | HYQ_USE_GPU=%s | CUDA available: %s"
          % ("GpuNoiselessSim(NATIVE_SV)" if use else "NoiselessSim(NATIVE_SV)", flag or "unset", have))
    out = {}
    for w in (w1, w2, w3, w4):
        t = time.time()
        w(sim, out)
        print("    (%s: %.1f s)" % (w.__name__.upper(), time.time() - t))
    noisy(out)
    if flag != "0":
        gpu_parity(out)
    sim.close()
    print("\n%s in %.1f s" % ("all demo checks passed" if not FAILS else "%d demo check(s) FAILED" % len(FAILS),
                              time.time() - t0))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
