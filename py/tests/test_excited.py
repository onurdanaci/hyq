"""r023b: excited-state algorithms (GEVP, QSE, NO-QKD, VQD, SSVQE) from Python (stdlib only). Run: make test-excited.

Oracle: dense Pauli matrices from the _pysv statevector helpers and a stdlib cyclic Jacobi (eigenvalues AND
eigenvectors of real-symmetric / complex-Hermitian matrices via the 2N real embedding); Pauli products from a
single-qubit multiplication table (independent of the header's mod-4 formula).
  * gate_gevp: rank deficiency (duplicate + collinear operators), scale invariance at 1e-150 H / 1e+150 H (< 1e-10),
    no NaN / ghost eigenvalues; NaN / S == 0 refused.
  * gate_subspace (kill gate 2): 4Q transverse-field Heisenberg chain and a 4-mode JW spinless-fermion chain:
    Krylov-excitation QSE {I, H, H^2} on (v0 + v1 + v2) / sqrt 3, 16 Z-string Pauli excitations on |+>^4 and 4-state
    NO-QKD on mixtures of v0..v3 recover E0, E1, E2 < 1e-6 (exact), each beating an equal-budget random control
    (Trap #2); at 8192 shots (EXACT flag clear) every E0..E2 lies within 3.5 sigma over 10 backend seeds and the
    first-order sigma is calibrated (rms z in (0.5, 1.5)) for the well-conditioned subspaces (Z-string QSE, cond(S) = 1;
    near-orthogonal NO-QKD, cond(S) ~ 5). The Krylov power basis (cond ~ 1e5 - 1e6) is exact-mode only.
  * gate_variational (kill gate 3): 3Q non-commuting H, ry_cz ansatz: VQD with ADJOINT / DESTRUCTIVE_SWAP /
    SWAP_TEST and SSVQE w = [3, 2, 1] reach E0 < E1 < E2 within 2e-3, VQD overlaps < 5e-3; weights [2, 2] refused
    (ValueError in Python, NULL from C).
  * gate_validation: strict option parsing (Trap #47 / #38), argument errors.
  * gate_gpu (CUDA builds): QSE / NO-QKD / VQD on GpuNoiselessSim == NoiselessSim.
"""
from __future__ import annotations

import cmath
import ctypes
import math
import random
import sys
import time
from pathlib import Path

import hyq
from hyq import COBYLA, CMAES, HyqError, NoiselessSim, Observable, RefStatevector
from hyq import _abi
from hyq import excited as hx

sys.path.insert(0, str(Path(__file__).resolve().parent))
from _pysv import pauli_apply  # noqa: E402

CHECKS = FAILS = 0
RNG = random.Random(0x023B)


def check(ok: bool, msg: str) -> None:
    global CHECKS, FAILS
    CHECKS += 1
    if not ok:
        FAILS += 1
        print("FAIL: " + msg)


def raises(exc, fn, *a, **kw):
    try:
        fn(*a, **kw)
    except exc as e:
        return e
    return None


# ================================================================== oracle
_TABLE = {  # single-qubit products a * b = phase * c, letters I X Y Z
    ("I", "I"): (1, "I"), ("I", "X"): (1, "X"), ("I", "Y"): (1, "Y"), ("I", "Z"): (1, "Z"),
    ("X", "I"): (1, "X"), ("X", "X"): (1, "I"), ("X", "Y"): (1j, "Z"), ("X", "Z"): (-1j, "Y"),
    ("Y", "I"): (1, "Y"), ("Y", "X"): (-1j, "Z"), ("Y", "Y"): (1, "I"), ("Y", "Z"): (1j, "X"),
    ("Z", "I"): (1, "Z"), ("Z", "X"): (1j, "Y"), ("Z", "Y"): (-1j, "X"), ("Z", "Z"): (1, "I"),
}


def _letter(x, z, q):
    b = ((x >> q) & 1, (z >> q) & 1)
    return {(0, 0): "I", (1, 0): "X", (1, 1): "Y", (0, 1): "Z"}[b]


def pmul_table(x1, z1, x2, z2, n):
    ph, x, z = 1 + 0j, 0, 0
    for q in range(n):
        p, c = _TABLE[(_letter(x1, z1, q), _letter(x2, z2, q))]
        ph *= p
        if c in "XY":
            x |= 1 << q
        if c in "YZ":
            z |= 1 << q
    return ph, x, z


def obs_mul(A, B, n):
    """Pauli-sum product (lists of (x, z, coeff)); Hermitian results must have real merged coefficients."""
    acc = {}
    for x1, z1, c1 in A:
        for x2, z2, c2 in B:
            ph, x, z = pmul_table(x1, z1, x2, z2, n)
            acc[(x, z)] = acc.get((x, z), 0j) + ph * c1 * c2
    out = []
    for (x, z), c in sorted(acc.items()):
        if abs(c) > 1e-14:
            assert abs(c.imag) < 1e-12, "non-Hermitian product"
            out.append((x, z, c.real))
    return out


def dense(terms, n):
    dim = 1 << n
    M = [[0j] * dim for _ in range(dim)]
    for c in range(dim):
        e = [0j] * dim
        e[c] = 1.0
        for x, z, k in terms:
            v = pauli_apply(e, x, z)
            for r in range(dim):
                M[r][c] += k * v[r]
    return M


def jacobi(A):
    """Real symmetric eigen-decomposition (cyclic Jacobi): (ascending eigenvalues, eigenvector columns)."""
    n = len(A)
    a = [list(map(float, r)) for r in A]
    V = [[1.0 if i == j else 0.0 for j in range(n)] for i in range(n)]
    for _ in range(100):
        off = sum(a[p][q] ** 2 for p in range(n) for q in range(p + 1, n))
        if off < 1e-30:
            break
        for p in range(n):
            for q in range(p + 1, n):
                if abs(a[p][q]) < 1e-300:
                    continue
                th = (a[q][q] - a[p][p]) / (2 * a[p][q])
                t = (1.0 if th >= 0 else -1.0) / (abs(th) + math.sqrt(th * th + 1))
                c = 1 / math.sqrt(t * t + 1)
                s = t * c
                for k in range(n):
                    akp, akq = a[k][p], a[k][q]
                    a[k][p], a[k][q] = c * akp - s * akq, s * akp + c * akq
                for k in range(n):
                    apk, aqk = a[p][k], a[q][k]
                    a[p][k], a[q][k] = c * apk - s * aqk, s * apk + c * aqk
                for k in range(n):
                    vkp, vkq = V[k][p], V[k][q]
                    V[k][p], V[k][q] = c * vkp - s * vkq, s * vkp + c * vkq
    order = sorted(range(n), key=lambda i: a[i][i])
    return [a[i][i] for i in order], [[V[k][i] for k in range(n)] for i in order]


def herm_eigvals(M):
    """Eigenvalues of a complex Hermitian matrix via the real 2N embedding (pairs averaged)."""
    n = len(M)
    E = [[0.0] * (2 * n) for _ in range(2 * n)]
    for i in range(n):
        for j in range(n):
            v = complex(M[i][j])
            E[i][j] = E[i + n][j + n] = v.real
            E[i][j + n], E[i + n][j] = -v.imag, v.imag
    ev, _ = jacobi(E)
    return [0.5 * (ev[2 * i] + ev[2 * i + 1]) for i in range(n)]


# ================================================================== Hamiltonians
def tf_heisenberg(n):
    t = []
    for q in range(n - 1):
        b = (1 << q) | (1 << (q + 1))
        t += [(b, 0, 1.0), (b, b, 0.8), (0, b, 0.6)]
    for q in range(n):
        t += [(1 << q, 0, 0.5 + 0.1 * q), (0, 1 << q, 0.3 - 0.05 * q)]
    return t + [(0, 0, 0.2)]


def jw_fermion_chain(n):
    """Spinless JW chain on n_modes = n: -t/2 (X X + Y Y) hopping, mode-dependent Z, Z Z interaction."""
    t = []
    for q in range(n - 1):
        b = (1 << q) | (1 << (q + 1))
        t += [(b, 0, -0.5), (b, b, -0.5), (0, b, 0.35)]
    for q in range(n):
        t += [(0, 1 << q, 0.4 * (q + 1) - 0.9)]
    t += [(1, 0, 0.15)]  # small pairing-breaking field: removes the number-sector degeneracies
    return t


def spectrum(terms, n):
    M = dense(terms, n)
    return jacobi([[M[i][j].real for j in range(len(M))] for i in range(len(M))])


def obs(terms):
    return Observable([(x, z, c) for x, z, c in terms])


# ================================================================== gates
def gate_gevp() -> None:
    N, D = 4, 6
    A = [[0j] * N for _ in range(N)]
    for i in range(N):
        for j in range(i, N):
            v = complex(RNG.uniform(-1, 1), 0.0 if i == j else RNG.uniform(-1, 1))
            A[i][j], A[j][i] = v, v.conjugate()
    evA = herm_eigvals(A)
    V = [[complex(RNG.uniform(-1, 1), RNG.uniform(-1, 1)) for _ in range(N)] for _ in range(4)]
    V.append(list(V[0]))               # duplicate operator
    V.append([2j * v for v in V[1]])   # collinear operator
    S = [[sum(V[k][i].conjugate() * V[l][i] for i in range(N)) for l in range(D)] for k in range(D)]
    H = [[sum(V[k][i].conjugate() * sum(A[i][j] * V[l][j] for j in range(N)) for i in range(N)) for l in range(D)] for k in range(D)]
    worst = 0.0
    for f in (1.0, 1e-150, 1e150):
        E, C, cond = hx.gevp_solve([[h * f for h in r] for r in H], S)
        check(len(E) == N, "rank-deficient GEVP keeps rank %d (want %d) at scale %g" % (len(E), N, f))
        check(all(math.isfinite(e) for e in E), "no NaN eigenvalue at scale %g" % f)
        worst = max(worst, max(abs(e - a * f) / abs(a * f) for e, a in zip(E, evA)))
        check(math.isfinite(cond) and cond >= 1.0, "cond(S) finite >= 1 (%.3e)" % cond)
        for k, c in enumerate(C):  # S-orthonormal eigenvectors
            nrm = sum(c[i].conjugate() * S[i][j] * c[j] for i in range(D) for j in range(D))
            check(abs(nrm - 1) < 1e-9, "eigenvector %d S-normalized (%.3e)" % (k, abs(nrm - 1)))
    check(worst < 1e-10, "GEVP eigenvalues == oracle at scales 1, 1e-150, 1e150: worst rel err %.2e" % worst)
    e = raises(HyqError, hx.gevp_solve, [[1, 0], [0, 2]], [[0, 0], [0, 0]])
    check(e is not None and e.rc == _abi.HYQ_E_NUMERIC, "S == 0 -> HyqError(E_NUMERIC)")
    e = raises(HyqError, hx.gevp_solve, [[float("nan"), 0], [0, 2]], [[1, 0], [0, 1]])
    check(e is not None and e.rc == _abi.HYQ_E_NUMERIC, "NaN in H -> HyqError(E_NUMERIC)")
    check(raises(ValueError, hx.gevp_solve, [[1, 0]], [[1]]) is not None, "non-square H refused")
    E, _, _ = hx.gevp_solve([[0, 0], [0, 0]], [[1, 0], [0, 1]])
    check(E == [0.0, 0.0], "H == 0 -> E == 0 (Trap #30)")
    print("  GEVP: worst rel err %.2e over 1 / 1e-150 / 1e150 scales (rank 4 of 6)" % worst)


def _mix_state(vs, coeffs):
    v = [sum(c * u[i] for c, u in zip(coeffs, vs)) for i in range(len(vs[0]))]
    nrm = math.sqrt(sum(abs(a) ** 2 for a in v))
    return [a / nrm for a in v]


def _z_scan(mk, ev, nseeds=10):
    """z = (E_m - exact) / sigma_m over backend seeds; also checks EXACT is clear."""
    zs, exact_flag = [], False
    for seed in range(nseeds):
        r = hyq.run(mk(), RefStatevector(seed=200 + seed))
        exact_flag |= bool(r.flags & _abi.HYQ_FLAG_EXACT)
        E, sg = hx.subspace_split(r)
        zs += [(x - e) / si if si > 0 else float("inf") for x, e, si in zip(E, ev, sg)]
    return zs, exact_flag


def gate_subspace() -> None:
    n = 4
    be = RefStatevector(seed=23)
    plus = hyq.prep_amplitudes([0.25] * 16)                 # |+>^4: Z-string excitations are S-orthonormal
    zops = [obs([(0, s, 1.0)]) for s in range(16)]
    for name, terms in (("TF-Heisenberg", tf_heisenberg(n)), ("JW fermion chain", jw_fermion_chain(n))):
        ev, vecs = spectrum(terms, n)
        check(min(ev[1] - ev[0], ev[2] - ev[1], ev[3] - ev[2]) > 1e-3, "%s: E0..E3 non-degenerate (%s)" % (name, ev[:4]))
        H = obs(terms)
        Hn = [(x, z, c) for x, z, c in terms if x | z]
        # ---- QSE (exact): Krylov excitations {I, H, H^2} on (v0 + v1 + v2) / sqrt 3 -> rank 3, span{v0, v1, v2}
        ref3 = hyq.prep_amplitudes(_mix_state(vecs[:3], [1, 1, 1]))
        kops = [obs([(0, 0, 1.0)]), obs(Hn), obs(obs_mul(Hn, Hn, n))]
        a = hx.QSE(ref3, H, kops, n_states=3)
        r = hyq.run(a, be)
        E, _ = hx.subspace_split(r)
        err_k = max(abs(x - e) for x, e in zip(E, ev[:3]))
        rank_k, cond_k = a.diagnostics()
        check(len(E) == 3 and err_k < 1e-6 and rank_k == 3, "%s: Krylov QSE {I, H, H^2} E0..E2 err %.2e < 1e-6 (rank %d)" % (name, err_k, rank_k))
        check(bool(r.flags & _abi.HYQ_FLAG_EXACT), "%s: exact QSE reports HYQ_FLAG_EXACT" % name)
        ctl = [obs([(0, 0, 1.0)])] + [obs([(RNG.randrange(1, 16), RNG.randrange(16), 1.0)]) for _ in range(2)]
        Ec, _ = hx.subspace_split(hyq.run(hx.QSE(ref3, H, ctl, n_states=3), be))
        err_kc = abs(Ec[0] - ev[0])
        check(err_kc > 1e-3 and err_k < err_kc, "%s: Krylov QSE (%.1e) beats 3 random Pauli operators (%.1e)" % (name, err_k, err_kc))
        # ---- QSE (exact): 16 Z-string Pauli excitations on |+>^4 -> S = I, full span
        a = hx.QSE(plus, H, zops, n_states=3)
        E, _ = hx.subspace_split(hyq.run(a, be))
        err_z = max(abs(x - e) for x, e in zip(E, ev[:3]))
        rank_z, cond_z = a.diagnostics()
        check(err_z < 1e-6 and rank_z == 16 and cond_z < 1 + 1e-9, "%s: Z-string QSE E0..E2 err %.2e, rank %d, cond %.3f" % (name, err_z, rank_z, cond_z))
        rops = [obs([(RNG.randrange(16), RNG.randrange(16), 1.0)]) for _ in range(16)]  # equal budget: 16 random Paulis
        Ec, _ = hx.subspace_split(hyq.run(hx.QSE(plus, H, rops, n_states=3), be))
        err_zc = abs(Ec[0] - ev[0])
        check(err_zc > 1e-3 and err_z < err_zc, "%s: Z-string QSE (%.1e) beats 16 random Paulis (%.1e)" % (name, err_z, err_zc))
        # ---- NO-QKD (exact): random mixtures (ill-conditioned) and near-orthogonal mixtures of v0..v3
        sts_r = [hyq.prep_amplitudes(_mix_state(vecs[:4], [RNG.uniform(-1, 1) for _ in range(4)])) for _ in range(4)]
        sts_w = [hyq.prep_amplitudes(_mix_state(vecs[:4], [1.0 if j == k else RNG.uniform(-0.3, 0.3) for j in range(4)])) for k in range(4)]
        conds = []
        for sts in (sts_r, sts_w):
            a = hx.NOQKD(sts, H, n_states=3)
            E, _ = hx.subspace_split(hyq.run(a, be))
            err_n = max(abs(x - e) for x, e in zip(E, ev[:3]))
            conds.append(a.diagnostics()[1])
            check(len(E) == 3 and err_n < 1e-6, "%s: exact NO-QKD E0..E2 err %.2e < 1e-6 (cond %.1f)" % (name, err_n, conds[-1]))
        ctl = [hyq.prep_amplitudes([RNG.uniform(-1, 1) for _ in range(16)]) for _ in range(4)]
        Ec, _ = hx.subspace_split(hyq.run(hx.NOQKD(ctl, H, n_states=3), be))
        err_nc = abs(Ec[0] - ev[0])
        check(err_nc > 1e-3 and err_n < err_nc, "%s: NO-QKD (%.1e) beats 4 random states (%.1e)" % (name, err_n, err_nc))
        print("  %s: Krylov QSE err %.1e (cond %.1e, ctl %.1e); Z-string QSE err %.1e (ctl %.1e); NO-QKD err %.1e (cond %.0f / %.1f, ctl %.1e)"
              % (name, err_k, cond_k, err_kc, err_z, err_zc, err_n, conds[0], conds[1], err_nc))
        # ---- sampled 8192 shots: calibration of the first-order sigma over 10 backend seeds (well-conditioned S)
        for lab, mk in (("Z-string QSE ungrouped", lambda: hx.QSE(plus, H, zops, n_states=3, shots_per_group=8192, group_commuting=0)),
                        ("Z-string QSE QWC", lambda: hx.QSE(plus, H, zops, n_states=3, shots_per_group=8192)),
                        ("NO-QKD ungrouped", lambda: hx.NOQKD(sts_w, H, n_states=3, shots_per_group=8192, group_commuting=0)),
                        ("NO-QKD QWC + measured S_ii", lambda: hx.NOQKD(sts_w, H, n_states=3, shots_per_group=8192, measure_diagonal=1))):
            zs, ex = _z_scan(mk, ev)
            rms = math.sqrt(sum(z * z for z in zs) / len(zs))
            mx = max(abs(z) for z in zs)
            check(not ex, "%s %s: sampled runs clear HYQ_FLAG_EXACT" % (name, lab))
            check(mx < 3.5, "%s %s: every E0..E2 within 3.5 sigma over 10 seeds (max |z| %.2f)" % (name, lab, mx))
            check(0.5 < rms < 1.5, "%s %s: sigma calibrated, rms z %.2f in (0.5, 1.5)" % (name, lab, rms))
            print("    sampled %-28s rms z %.2f, max |z| %.2f" % (lab, rms, mx))
    be.close()


def h3():
    """3Q non-commuting real H."""
    return [(3, 0, 0.9), (3, 3, 0.7), (0, 3, 0.5), (6, 0, 1.1), (6, 6, 0.4), (0, 6, -0.6), (1, 0, 0.45), (2, 0, -0.3),
            (4, 0, 0.25), (0, 1, 0.35), (0, 4, -0.2), (0, 0, 0.1)]


def gate_variational() -> None:
    n = 3
    terms = h3()
    ev, _ = spectrum(terms, n)
    H = obs(terms)
    U = hyq.ry_cz(n, nbonds=8)
    be = RefStatevector(seed=31)
    for mode in ("adjoint", "destructive_swap", "swap_test"):
        t0 = time.perf_counter()
        errs, ovs = [], []
        for seed in (1, 2, 3, 4):  # seed scan: internal CMA-ES from seeded U[-1, 1] starts
            alg = hx.VQD(U, H, n_states=3, overlap=mode, default_opt_kind="cmaes", max_evals_per_state=6000, seed=seed)
            r = hyq.run(alg, be)
            E = r.values[:3]
            errs.append(max(abs(a - b) for a, b in zip(E, ev[:3])))
            ovs.append(alg.max_overlap())
            th = [r.values[3 + k * alg.nparams:3 + (k + 1) * alg.nparams] for k in range(3)]
            fid = max(hyq.eval_swap_test(U, U, be, theta=th[k] + th[j]).value.real for k in range(3) for j in range(k))
            check(abs(fid - ovs[-1]) < 1e-9, "VQD %s seed %d: max_overlap %.3e == independent SWAP-test fidelity %.3e" % (mode, seed, ovs[-1], fid))
            check(E[0] < E[1] < E[2], "VQD %s seed %d: E0 < E1 < E2 (%s)" % (mode, seed, E))
            check(len(r.values) == 3 + 3 * alg.nparams, "VQD %s report layout [E, theta*]" % mode)
        check(max(errs) < 2e-3, "VQD %s: E0..E2 within %.2e < 2e-3 over 4 seeds" % (mode, max(errs)))
        check(max(ovs) < 5e-3, "VQD %s: max off-diagonal overlap %.2e < 5e-3" % (mode, max(ovs)))
        print("  VQD %-16s worst err %.1e, overlap %.1e over 4 seeds (%.2f s)" % (mode, max(errs), max(ovs), time.perf_counter() - t0))
    # borrowed optimizers (one per state)
    x0s = [[RNG.uniform(-1, 1) for _ in range(U.nparams)] for _ in range(3)]
    opts = [CMAES(x, max_evals=6000, seed=9 + i) for i, x in enumerate(x0s)]
    alg = hx.VQD(U, H, opts, n_states=3, overlap="swap_test")
    r = hyq.run(alg, be)
    err = max(abs(a - b) for a, b in zip(r.values[:3], ev[:3]))
    check(err < 2e-3, "VQD with borrowed CMA-ES optimizers err %.2e" % err)
    # SSVQE weights [3, 2, 1]: one unitary must map |0>, |1>, |2> onto v0, v1, v2 -> 12 bonds (8 stalls on 1-2 of 6
    # seeds on both libm's); seed scan over 3 CMA-ES starts
    t0 = time.perf_counter()
    U12 = hyq.ry_cz(n, nbonds=12)
    errs = []
    for seed in (1, 2, 3):
        R = random.Random(seed)
        opt = CMAES([R.uniform(-0.5, 0.5) for _ in range(U12.nparams)], max_evals=20000, seed=seed)
        r = hyq.run(hx.SSVQE(U12, H, opt, weights=[3, 2, 1], n_states=3), be)
        E = r.values[:3]
        errs.append(max(abs(a - b) for a, b in zip(E, ev[:3])))
        check(E[0] < E[1] < E[2] and len(r.values) == 3 + U12.nparams, "SSVQE seed %d: E0 < E1 < E2 (%s), layout [E, theta*]" % (seed, E))
    check(max(errs) < 2e-3, "SSVQE w=[3,2,1]: E0..E2 within %.2e < 2e-3 over 3 seeds" % max(errs))
    print("  SSVQE w=[3,2,1] worst err %.1e over 3 seeds (%.2f s)" % (max(errs), time.perf_counter() - t0))
    opt = CMAES([0.0] * U.nparams, max_evals=10)
    # weights [2, 2] refused in Python and in C
    check(raises(ValueError, hx.SSVQE, U, H, opt, weights=[2, 2], n_states=2) is not None, "SSVQE weights [2, 2] -> ValueError")
    o = hx.HyqSsvqeOptions()
    hx.lib.hyq_ssvqe_options_init(ctypes.byref(o))
    w = (ctypes.c_double * 2)(2.0, 2.0)
    o.weights = ctypes.cast(w, ctypes.POINTER(ctypes.c_double))
    p = hx.lib.hyq_ssvqe_new(U.ptr, H.ptr, opt.ptr, ctypes.byref(o))
    check(not p, "C hyq_ssvqe_new(weights [2, 2]) -> NULL")
    # exact overlap estimators at NON-orthogonal points (2 evals, close starts): max_overlap == SWAP-test fidelity
    # (real ry_cz states AND complex ry_rz HEA states: |psi^T phi|^2 == |<psi|phi>|^2 only for real amplitudes)
    for Ux in (U, hyq.hea(n, layers=2, rot="ry_rz", entangler="cx", topology="linear")):
        row0 = [RNG.uniform(-1, 1) for _ in range(Ux.nparams)]
        row1 = [v + RNG.uniform(-0.4, 0.4) for v in row0]
        for mode in ("adjoint", "destructive_swap", "swap_test"):
            alg = hx.VQD(Ux, H, n_states=2, overlap=mode, max_evals_per_state=2, init_thetas=[row0, row1])
            r = hyq.run(alg, be)
            t0_, t1_ = r.values[2:2 + alg.nparams], r.values[2 + alg.nparams:2 + 2 * alg.nparams]
            F = hyq.eval_swap_test(Ux, Ux, be, theta=t1_ + t0_).value.real
            check(F > 1e-2 and abs(alg.max_overlap() - F) < 1e-12, "exact %s overlap at a non-orthogonal point %.6f == SWAP-test %.6f (nparams %d)" % (mode, alg.max_overlap(), F, Ux.nparams))
    # sampled VQD (ADJOINT / DESTRUCTIVE_SWAP histograms): the final overlap estimate agrees with the exact
    # fidelity of the reported theta* (independent SWAP-test evaluator) within 5 sigma (+ 5 / N)
    N = 4096
    for mode in ("adjoint", "destructive_swap"):
        alg = hx.VQD(U, H, n_states=2, overlap=mode, shots_per_group=N, max_evals_per_state=80, default_opt_kind="spsa", seed=2)
        r = hyq.run(alg, be)
        check(not r.flags & _abi.HYQ_FLAG_EXACT and r.error > 0 and all(math.isfinite(v) for v in r.values), "sampled VQD %s runs" % mode)
        t0_, t1_ = r.values[2:2 + alg.nparams], r.values[2 + alg.nparams:2 + 2 * alg.nparams]
        F = hyq.eval_swap_test(U, U, be, theta=t1_ + t0_).value.real
        Fh = alg.max_overlap()
        tol = 5 * math.sqrt(max(F * (1 - F), 0.0) / N) * (2 if mode == "destructive_swap" else 1) + 5.0 / N
        check(abs(Fh - F) < tol, "sampled VQD %s: overlap estimate %.4f vs exact %.4f (tol %.4f)" % (mode, Fh, F, tol))
    be.close()


def gate_validation() -> None:
    U = hyq.ry_cz(2, nbonds=1)
    H = obs([(3, 0, 1.0), (0, 1, 0.5)])
    ops = [obs([(0, 0, 1.0)]), obs([(1, 0, 1.0)])]
    th = [0.1] * U.nparams
    check(raises(ValueError, hx.QSE, U, H, ops, ref_theta=th, n_states=True) is not None, "bool n_states refused (Trap #47)")
    check(raises(ValueError, hx.QSE, U, H, ops, ref_theta=th, group_commuting=2) is not None, "group_commuting 2 refused")
    check(raises(ValueError, hx.QSE, U, H, ops, ref_theta=th, bogus=1) is not None, "unknown option refused")
    check(raises(ValueError, hx.QSE, U, H, ops, ref_theta=th, shots_per_group=-1) is not None, "negative shots refused (Trap #38)")
    check(raises(ValueError, hx.QSE, U, H, ops, ref_theta=th, sv_tol=float("nan")) is not None, "NaN sv_tol refused")
    check(raises(ValueError, hx.QSE, U, H, ops) is not None, "missing ref_theta refused")
    check(raises(ValueError, hx.QSE, U, H, [], ref_theta=th) is not None, "empty excit_ops refused")
    check(raises(HyqError, hx.QSE, U, H, ops, ref_theta=th, fold=2) is not None, "even fold -> C NULL -> HyqError")
    check(raises(HyqError, hx.QSE, U, H, [obs([(1 << 5, 0, 1.0)])], ref_theta=th) is not None, "operator beyond n -> HyqError")
    check(raises(ValueError, hx.NOQKD, [U, U], H, thetas=[th]) is not None, "NOQKD thetas length checked")
    check(raises(ValueError, hx.NOQKD, [U], H, thetas=[th], measure_diagonal="yes") is not None, "measure_diagonal 'yes' refused")
    check(raises(HyqError, hx.NOQKD, [U, hyq.ry_cz(3, nbonds=1)], H, thetas=[th, [0.0] * 5]) is not None, "NOQKD mixed widths -> HyqError")
    check(raises(ValueError, hx.VQD, U, H, overlap="nope") is not None, "unknown overlap refused")
    check(raises(ValueError, hx.VQD, U, H, n_states=3, betas=[1.0]) is not None, "betas length checked")
    check(raises(ValueError, hx.VQD, U, H, n_states=2, betas=[-1.0]) is not None, "negative beta refused")
    check(raises(ValueError, hx.VQD, U, H, n_states=2, init_thetas=[[0.0] * U.nparams]) is not None, "init_thetas rows checked")
    check(raises(ValueError, hx.VQD, U, H, [COBYLA([0.0] * U.nparams)], n_states=2) is not None, "optimizer count checked")
    check(raises(ValueError, hx.VQD, U, H, [COBYLA([0.0]), COBYLA([0.0])], n_states=2) is not None, "optimizer nparams checked")
    check(raises(HyqError, hx.VQD, U, H, n_states=5) is not None, "n_states > 2^n -> HyqError")
    shared = COBYLA([0.0] * U.nparams)
    check(raises(ValueError, hx.VQD, U, H, [shared, shared], n_states=2) is not None, "the same optimizer for two states refused (Re-Strike #1)")
    v = hx.VQD(U, H, n_states=2, max_evals_per_state=5)
    check(raises(HyqError, v.max_overlap) is not None, "max_overlap before the run -> HyqError (Re-Strike #1)")
    check(raises(ValueError, hx.SSVQE, U, H, COBYLA([0.0] * U.nparams), basis_states=[1, 1], n_states=2) is not None, "duplicate basis states refused")
    check(raises(ValueError, hx.SSVQE, U, H, COBYLA([0.0] * U.nparams), basis_states=[0, 4], n_states=2) is not None, "basis state >= 2^n refused")
    alg = hx.QSE(U, H, ops, ref_theta=th)
    check(raises(HyqError, alg.diagnostics) is not None, "diagnostics before the run -> HyqError")
    with RefStatevector(seed=1) as be:
        hyq.run(alg, be)
    rank, cond = alg.diagnostics()
    check(rank >= 1 and cond >= 1.0, "diagnostics after the run: rank %d, cond %.2e" % (rank, cond))
    th_bad = list(th)
    th_bad[0] = 1e308 * 10
    check(raises((ValueError, HyqError), hx.QSE, U, H, ops, ref_theta=th_bad) is not None, "non-finite ref_theta refused (Trap #48)")


def gate_gpu() -> None:
    if not hyq.gpu_available():
        print("  GPU: CPU-only build or no device -> GPU parity skipped")
        return
    from hyq import GpuNoiselessSim
    n = 4
    terms = tf_heisenberg(n)
    ev, vecs = spectrum(terms, n)
    H = obs(terms)
    sts = [hyq.prep_amplitudes(_mix_state(vecs[:4], [RNG.uniform(-1, 1) for _ in range(4)])) for _ in range(4)]
    ref = hyq.prep_amplitudes(_mix_state(vecs[:3], [1, 1, 1]))
    Hn = [(x, z, c) for x, z, c in terms if x | z]
    ops = [obs([(0, 0, 1.0)]), obs(Hn), obs(obs_mul(Hn, Hn, n))]
    U = hyq.ry_cz(3, nbonds=8)
    H3 = obs(h3())
    row0 = [RNG.uniform(-1, 1) for _ in range(U.nparams)]  # fixed points: optimizer trajectories are not compared
    row1 = [v + 0.3 for v in row0]
    worst = 0.0
    with NoiselessSim(_abi.HYQ_SIM_NATIVE_SV, 0, 13) as bc, GpuNoiselessSim(_abi.HYQ_SIM_NATIVE_SV, 0, 13) as bg:
        for mk in (lambda: hx.QSE(ref, H, ops, n_states=3), lambda: hx.NOQKD(sts, H, n_states=3),
                   lambda: hx.VQD(U, H3, n_states=2, overlap="swap_test", max_evals_per_state=2, init_thetas=[row0, row1])):
            a, g = hyq.run(mk(), bc).values, hyq.run(mk(), bg).values
            worst = max(worst, max(abs(u - v) for u, v in zip(a, g)))
    check(worst < 1e-9, "GpuNoiselessSim QSE / NO-QKD / VQD (fixed points) == CPU (worst %.2e)" % worst)
    print("  GPU: QSE / NO-QKD / VQD parity worst |d| %.2e" % worst)


def main() -> int:
    t0 = time.perf_counter()
    print("hyq excited (r023b) — lib %s" % _abi.lib._name)
    check(hx.HAVE_EXCITED_SYMBOLS, "libhyq exports the r023b symbols")
    for x1 in range(8):
        for z1 in range(8):
            for x2 in range(8):
                for z2 in range(8):
                    ph, x, z = pmul_table(x1, z1, x2, z2, 3)
                    e = (bin(x1 & z1).count("1") + bin(x2 & z2).count("1") - bin((x1 ^ x2) & (z1 ^ z2)).count("1")
                         + 2 * bin(z1 & x2).count("1")) % 4
                    if abs(ph - 1j ** e) > 1e-15 or x != x1 ^ x2 or z != z1 ^ z2:
                        check(False, "header Pauli product formula vs table at %d %d %d %d" % (x1, z1, x2, z2))
    check(True, "header Pauli product formula == single-qubit table on all 4096 3Q pairs")
    for g in (gate_gevp, gate_subspace, gate_variational, gate_validation, gate_gpu):
        g()
    print("test_excited.py: %d checks, %d failures (%.2f s)" % (CHECKS, FAILS, time.perf_counter() - t0))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
