"""r022a: local-Clifford classical shadows from Python (stdlib only). Run: make test-shadows.

  * import-time layout checks; sample_bases (determinism, uniformity); from_bitstrings / from_counts round trips;
  * collector on NoiselessSim: Pauli / observable estimates vs a pure-Python statevector oracle (z-scores),
    deterministic Tr(krdm P) == estimate_pauli(P) orientation identities, CPTP projection, reconstruct_dense vs the
    explicit Kronecker mean of snapshot_factors (< 1e-13), purity / Renyi-2 / overlap U-statistics;
  * collector on ibmq-ourense NoisySim SUPEROP_2N (estimates vs the exact noisy tailed averages) and TRAJECTORIES
    (deterministic per seed, consistent with SUPEROP_2N); readout inverse via ro_u / ro_d;
  * 16-qubit GHZ shadow on NoiselessSim (incl. a k = 4 RDM on a permuted qubit list); fold = 3 on SUPEROP_2N;
    argument validation and backend-failure propagation;
  * CUDA build only: GpuNoiselessSim / GpuNoisySim collect IDENTICAL counts to the CPU engines at equal seed.
"""
from __future__ import annotations

import ctypes
import math
import random
import sys
import time
from pathlib import Path

import hyq
from hyq import Compiler, Hardware, HyqError, NoiselessSim, NoisySim, Observable, RefStatevector, ShadowData, param
from hyq import _abi
from hyq import shadows as hs

sys.path.insert(0, str(Path(__file__).resolve().parent))
from _pysv import PySV, expect, label_xz  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
OURENSE = ROOT / "hardware_configs" / "ibmq-ourense-2019-09-29"
CLIP = dict(cp_policy=_abi.HYQ_CP_CLIP_AER)
CHECKS = FAILS = 0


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


TH = [0.37, -1.21, 0.83, 2.05, -0.44]


def prep(c, A):
    c.ry(0, A[0]); c.rx(1, A[1]); c.h(2)
    c.cx(0, 1); c.rz(1, A[2]); c.s(2)
    c.rzz(1, 2, A[3]); c.u3(0, A[4], 0.5, 0.3)
    c.cz(0, 2); c.sx(1)
    return c


def bell(c, A=None):
    c.h(0); c.cx(0, 1)
    return c


def hyc(builder, n, k=0):
    return builder(hyq.Circuit(n, k), [param(i) for i in range(k)])


def all_labels(n):
    out = []
    for i in range(1, 4 ** n):
        s, v = "", i
        for _ in range(n):
            s = "IXYZ"[v % 4] + s
            v //= 4
        out.append(s)
    return out


PAULI = {"I": ((1, 0), (0, 1)), "X": ((0, 1), (1, 0)), "Y": ((0, -1j), (1j, 0)), "Z": ((1, 0), (0, -1))}


def kron_label(label):
    """Matrix of a Qiskit-order label (rightmost char = subsystem entry 0 = bit 0)."""
    m = [[1 + 0j]]
    for ch in label:  # leftmost = highest bit = outermost Kronecker factor
        p = PAULI[ch]
        m = [[m[i // 2][j // 2] * p[i % 2][j % 2] for j in range(2 * len(m))] for i in range(2 * len(m))]
    return m


def tr_prod(A, B):
    return sum(A[i][j] * B[j][i] for i in range(len(A)) for j in range(len(A)))


def kron(A, B):
    """A (x) B with B on the LOW bits."""
    return [[A[i // len(B)][j // len(B)] * B[i % len(B)][j % len(B)] for j in range(len(A) * len(B))]
            for i in range(len(A) * len(B))]


def cholesky_psd(M, eps=1e-12) -> bool:
    n = len(M)
    L = [[0j] * n for _ in range(n)]
    for i in range(n):
        for j in range(i + 1):
            s = M[i][j] + (eps if i == j else 0) - sum(L[i][k] * L[j][k].conjugate() for k in range(j))
            if i == j:
                if s.real <= 0:
                    return False
                L[i][i] = complex(math.sqrt(s.real))
            else:
                L[i][j] = s / L[j][j]
    return True


# ------------------------------------------------------------------ gates
def gate_layout_sampling_ingest() -> None:
    check(hs.HAVE_SHADOW_SYMBOLS, "libhyq exports the hyq_shadow_* symbols")
    o = hs.HyqShadowCollectOptions()
    _abi.lib.hyq_shadow_collect_options_init(ctypes.byref(o))
    check(o.struct_size == ctypes.sizeof(o) and o.n_snapshots == 1000 and o.reps == 1 and o.fold == 1 and o.seed == 1
          and o.max_items_per_request == 1024, "collect options defaults")
    e = hs.HyqShadowEstOptions()
    _abi.lib.hyq_shadow_est_options_init(ctypes.byref(e))
    check(e.struct_size == ctypes.sizeof(e) and e.mom_k == 1 and e.alpha == 0.05 and not e.ro_u, "est options defaults")
    check(ctypes.sizeof(hs.HyqShadowEstimate) == 48 and ctypes.sizeof(hs.HyqShadowRenyi2) == 80
          and ctypes.sizeof(hs.HyqShadowInfo) == 40, "output struct sizes 48 / 80 / 40")
    b1, b2 = hyq.sample_bases(5, 3000, 9), hyq.sample_bases(5, 3000, 9)
    flat = [v for r in b1 for v in r]
    cnt = [flat.count(k) for k in (1, 2, 3)]
    chi2 = sum((c - len(flat) / 3) ** 2 / (len(flat) / 3) for c in cnt)
    check(b1 == b2 and b1 != hyq.sample_bases(5, 3000, 10) and set(flat) == {1, 2, 3} and chi2 < 13.8,
          "sample_bases deterministic, seed-sensitive, uniform (chi2 %.2f, 2 dof)" % chi2)
    check(raises(ValueError, hyq.sample_bases, 0, 10) is not None and raises(ValueError, hyq.sample_bases, 63, 10)
          is not None, "sample_bases nqubits range")
    # round trips
    rng = random.Random(4)
    bases = hyq.sample_bases(3, 6, 2)
    shots = [[rng.randrange(8) for _ in range(5)] for _ in range(6)]
    d = ShadowData.from_bitstrings(3, bases, shots)
    hist = []
    for r in shots:
        h = {}
        for v in r:
            h[v] = h.get(v, 0) + 1
        hist.append(h)
    d2 = ShadowData.from_counts(3, bases, hist)
    check(d.nqubits == 3 and d.n_snapshots == 6 and d.reps == 5 and d.bases == bases and
          all(d.row(s) == hist[s] == d2.row(s) for s in range(6)) and d.nnz == d2.nnz == sum(map(len, hist)),
          "from_bitstrings / from_counts round trip (%r)" % d)
    for P in ("XYZ", "ZZI", "IYX"):
        a, b = d.estimate_pauli(P), d2.estimate_pauli(P)
        check(a == b, "bitstrings and counts give identical estimates (%s)" % P)
    f = d.snapshot_factors(0, 0)
    s0 = sorted(v for v in shots[0])[0]
    for q in range(3):
        basis, bit = bases[0][q], (s0 >> q) & 1
        sgn = -1 if bit else 1
        P = PAULI["XYZ"[basis - 1]]
        want = [[0.5 * ((1 if i == j else 0) + 3 * sgn * P[i][j]) for j in range(2)] for i in range(2)]
        check(all(abs(f[q][i][j] - want[i][j]) < 1e-15 for i in range(2) for j in range(2)),
              "snapshot factor qubit %d (basis %d, bit %d)" % (q, basis, bit))
    check(raises(ValueError, ShadowData.from_bitstrings, 3, [[1, 2]], [[0]]) is not None, "bases row width")
    check(raises(ValueError, ShadowData.from_bitstrings, 3, [[1, 2, 4]], [[0]]) is not None, "basis value 4")
    check(raises(ValueError, ShadowData.from_bitstrings, 3, [[1, 2, 3]], [[8]]) is not None, "bitstring >= 2^n")
    check(raises(ValueError, ShadowData.from_counts, 3, [[1, 2, 3]] * 2, [{0: 2}, {1: 3}]) is not None,
          "non-uniform reps")
    d.close()
    check(raises(ValueError, d.estimate_pauli, "XII") is not None and "closed" in repr(d), "closed data refuses use")


def gate_noiseless_estimates() -> None:
    P = hyc(prep, 3, 5)
    psi = prep(PySV(3), TH).a
    t0 = time.perf_counter()
    d = hyq.shadow_collect(P, NoiselessSim(seed=3), theta=TH, n_snapshots=6000, reps=3, seed=21)
    dt = time.perf_counter() - t0
    check(d.n_snapshots == 6000 and d.reps == 3 and d.flags & _abi.HYQ_FLAG_NOISELESS, "collected %r" % d)
    zs = []
    for lab in all_labels(3):
        x, z = label_xz(lab)
        e = d.estimate_pauli(lab)
        zs.append((e.mean - expect(psi, x, z)) / e.std_error)
        check(e.ci_low <= e.mean <= e.ci_high and e.hits > 0, "CI brackets the mean (%s)" % lab)
    zmax, zrms = max(map(abs, zs)), math.sqrt(sum(v * v for v in zs) / len(zs))
    check(zmax < 4.0 and 0.5 < zrms < 1.6, "63 Pauli estimates vs oracle: max |z| %.2f, rms z %.2f" % (zmax, zrms))
    O = Observable([("XYZ", 0.7), ("ZZI", -0.4), ("IIY", 1.3), ("III", 0.25), ("YXI", -0.9)])
    w = sum(cf * expect(psi, x, z) for x, z, cf in O.terms)
    e = d.estimate_observable(O, mom_k=10)
    zo = (e.mean - w) / e.std_error
    check(abs(zo) < 4.5, "observable MoM K=10: %.4f vs %.4f (z %.2f)" % (e.mean, w, zo))
    bloch, rho1 = d.one_rdm()
    for q in range(3):
        ex = [d.estimate_pauli("I" * (2 - q) + c + "I" * q).mean for c in "XYZ"]
        check(max(abs(a - b) for a, b in zip(bloch[q], ex)) < 1e-12, "1-RDM Bloch == estimate_pauli (qubit %d)" % q)
        r = rho1[q]
        check(abs(r[0][1] - (bloch[q][0] - 1j * bloch[q][1]) / 2) < 1e-12 and abs(r[0][0] - (1 + bloch[q][2]) / 2) < 1e-12,
              "rho1 = (I + r.sigma)/2 (qubit %d)" % q)
    # krdm orientation: entry k <-> qubits[k]; Tr(rho P) == estimate_pauli of the embedded label
    qs = [2, 0]
    rho = d.krdm(qs)
    worst = 0.0
    for lab in all_labels(2):
        full = ["I"] * 3
        for k, q in enumerate(qs):
            full[2 - q] = lab[1 - k]
        worst = max(worst, abs(tr_prod(rho, kron_label(lab)) - d.estimate_pauli("".join(full)).mean))
    check(worst < 1e-12, "Tr(krdm([2,0]) P) == estimate_pauli (worst %.1e)" % worst)
    # exact reduced state from the oracle, projected vs unprojected error
    exact = [[0j] * 4 for _ in range(4)]
    for lab in [""] + all_labels(2):
        lab = lab or "II"
        full = ["I"] * 3
        for k, q in enumerate(qs):
            full[2 - q] = lab[1 - k]
        x, z = label_xz("".join(full))
        m = kron_label(lab)
        v = expect(psi, x, z)
        for i in range(4):
            for j in range(4):
                exact[i][j] += v * m[i][j] / 4
    rp = d.krdm(qs, project_cptp=True)
    fro = lambda A: math.sqrt(sum(abs(A[i][j] - exact[i][j]) ** 2 for i in range(4) for j in range(4)))
    check(fro(rp) <= fro(rho) + 1e-12 and abs(sum(rp[i][i] for i in range(4)) - 1) < 1e-12 and cholesky_psd(rp),
          "CPTP projection: trace 1, PSD, error %.4f <= %.4f" % (fro(rp), fro(rho)))
    check(fro(rho) < 0.12, "2-RDM Frobenius error %.4f" % fro(rho))
    dense = d.reconstruct_dense(qs)
    check(max(abs(dense[i][j] - rho[i][j]) for i in range(4) for j in range(4)) < 1e-12,
          "reconstruct_dense == krdm (mom_k = 1)")
    print("  NoiselessSim 3Q, 6000 x 3: collect %.3f s | 63 Paulis max |z| %.2f rms %.2f | 2-RDM err %.4f -> %.4f projected"
          % (dt, zmax, zrms, fro(rho), fro(rp)))
    # explicit Kronecker mean of snapshot_factors on a small data set
    s = hyq.shadow_collect(P, NoiselessSim(seed=4), theta=TH, n_snapshots=40, reps=2, seed=5)
    acc = [[0j] * 8 for _ in range(8)]
    for sn in range(40):
        for rp_ in range(2):
            f = s.snapshot_factors(sn, rp_)
            m = kron(f[2], kron(f[1], f[0]))
            for i in range(8):
                for j in range(8):
                    acc[i][j] += m[i][j] / 80
    rd = s.reconstruct_dense([0, 1, 2])
    err = max(abs(rd[i][j] - acc[i][j]) for i in range(8) for j in range(8))
    check(err < 1e-13, "reconstruct_dense == explicit Kronecker mean (|d| %.1e)" % err)


def gate_ustats() -> None:
    B = hyc(bell, 2)
    d = hyq.shadow_collect(B, NoiselessSim(seed=8), n_snapshots=3000, reps=4, seed=31)
    p0, p01 = d.purity([0]), d.purity([0, 1])
    z0, z1 = (p0.mean - 0.5) / p0.std_error, (p01.mean - 1.0) / p01.std_error
    check(abs(z0) < 4.5 and abs(z1) < 4.5 and p0.hits == 3000 * 2999 // 2,
          "Bell purity: qubit 0 %.4f (z %.2f), both %.4f (z %.2f), %d pairs" % (p0.mean, z0, p01.mean, z1, p0.hits))
    r = d.renyi2([1], mom_k=5)
    check(abs(r.s2_bits - 1.0) < 0.05 and r.purity.hits > 0, "Renyi-2 of half a Bell pair %.4f bits" % r.s2_bits)
    r0 = d.renyi2([0, 1])
    check(r0.s2_bits >= 0.0 and (r0.was_clamped or r0.purity_used == r0.purity_raw), "Renyi-2 of the pure pair: %.4f bits "
          "(raw purity %.4f, clamped %s)" % (r0.s2_bits, r0.purity_raw, r0.was_clamped))
    # overlap of two different pure 3Q states, independent and shared bases
    P = hyc(prep, 3, 5)
    TH2 = [v + 0.25 for v in TH]
    a, b = prep(PySV(3), TH).a, prep(PySV(3), TH2).a
    F = abs(sum(u.conjugate() * v for u, v in zip(a, b))) ** 2
    da = hyq.shadow_collect(P, NoiselessSim(seed=1), theta=TH, n_snapshots=2500, reps=4, seed=41)
    db = hyq.shadow_collect(P, NoiselessSim(seed=2), theta=TH2, n_snapshots=2500, reps=4, seed=42)
    e = da.overlap(db, [0, 1, 2])
    ze = (e.mean - F) / e.std_error
    check(abs(ze) < 4.5 and e.hits == 2500 * 2500, "overlap independent %.4f vs %.4f (z %.2f, %d pairs)"
          % (e.mean, F, ze, e.hits))
    bases = da.bases
    dc = hyq.shadow_collect(P, NoiselessSim(seed=3), theta=TH2, bases=bases, n_snapshots=2500, reps=4, seed=43)
    e2 = da.overlap(dc, [0, 1, 2], shared_bases="shared")
    z2 = (e2.mean - F) / e2.std_error
    check(abs(z2) < 4.5 and e2.hits == 2500 * 2499, "overlap shared bases %.4f (z %.2f, %d pairs: s == t omitted)"
          % (e2.mean, z2, e2.hits))
    check(da.overlap(dc, [0, 1, 2]).hits == e2.hits, "auto policy detects identical bases")
    # r022a Re-Strike #1, BLOCKER-01 (Trap #47): no bool / float / string coercion of policies and flags
    for bad in (False, True, 1.0, None):
        check(raises(TypeError, da.overlap, dc, [0, 1], shared_bases=bad) is not None, "shared_bases=%r -> TypeError (False no longer aliases AUTO)" % (bad,))
    check(da.overlap(dc, [0, 1], shared_bases=hyq.shadows.HYQ_SHADOW_BASES_INDEPENDENT).hits == 2500 * 2500,
          "integer policy constant still accepted")
    for kw, fn in (("project_cptp", lambda v: da.krdm([0, 1], project_cptp=v)), ("clamp_physical", lambda v: da.renyi2([0], clamp_physical=v)),
                   ("project_cptp", lambda v: da.reconstruct_dense([0], project_cptp=v))):
        for bad in ("false", 1, 0.0, None):
            check(raises(TypeError, fn, bad) is not None, "%s=%r -> TypeError" % (kw, bad))
    # BLOCKER-02: tiny blocks never report a zero-width CI
    d20 = hyq.shadow_collect(B, NoiselessSim(seed=9), n_snapshots=20, reps=1, seed=51)
    pk = d20.purity([0, 1], mom_k=10)
    check(pk.var_mean > 0.0 and pk.ci_high > pk.ci_low, "Bell purity S = 20, mom_k = 10: var_mean %.3g > 0 (was 0.0)" % pk.var_mean)
    d2 = hyq.shadow_collect(B, NoiselessSim(seed=9), n_snapshots=2, reps=1, seed=52)
    p2 = d2.purity([0, 1])
    check(math.isinf(p2.var_mean) and math.isinf(p2.ci_low) and math.isinf(p2.ci_high), "purity S = 2: infinite CI")
    e20 = d20.overlap(hyq.shadow_collect(B, NoiselessSim(seed=10), n_snapshots=20, reps=1, seed=53), [0, 1], mom_k=20,
                      shared_bases="independent")
    check(e20.var_mean > 0.0, "independent overlap S = K: var_mean %.3g > 0 (was 0.0)" % e20.var_mean)
    r1 = ShadowData.from_bitstrings(1, [[3], [3], [3]], [[0], [0], [0]]).renyi2([0])
    check(r1.s2_bits == 0.0 and math.copysign(1.0, r1.s2_bits) > 0, "renyi2 at purity 1: +0.0 bits (never -0.0)")
    print("  U-statistics: Bell purity %.4f / %.4f, S2 %.4f bits | overlap %.4f indep, %.4f shared, exact %.4f"
          % (p0.mean, p01.mean, r.s2_bits, e.mean, e2.mean, F))


def gate_collector_api() -> None:
    B = hyc(bell, 2)
    r1 = hyq.shadow_collect(B, NoiselessSim(seed=5), n_snapshots=500, reps=2, seed=7, max_items_per_request=64)
    r2 = hyq.shadow_collect(B, NoiselessSim(seed=5), n_snapshots=500, reps=2, seed=7, max_items_per_request=64)
    r3 = hyq.shadow_collect(B, NoiselessSim(seed=5), n_snapshots=500, reps=2, seed=7)
    check(r1.bases == r2.bases and all(r1.row(s) == r2.row(s) for s in range(500)),
          "same seeds and chunking -> identical shadow")
    # backends key shot noise on (request id, item position): other chunking = other samples, same settings
    check(r3.bases == r1.bases and all(sum(r3.row(s).values()) == 2 for s in range(500)),
          "other request chunking keeps the bases and per-setting totals")
    col = hyq.ShadowCollector(B, n_snapshots=50, seed=3)
    check(raises(HyqError, col.take) is not None, "take() before the run -> HyqError")
    rep = hyq.run(col, RefStatevector(2))
    check(rep.values[:2] == [50.0, 1.0] and rep.converged, "collector report [S, reps, nnz] = %r" % rep.values)
    dd = col.take()
    check(dd.n_snapshots == 50 and raises(HyqError, col.take) is not None, "take() moves ownership once")
    col.close()
    big = hyq.Circuit(17)
    big.h(0)
    e = raises(HyqError, hyq.shadow_collect, big, RefStatevector(1), n_snapshots=10)
    check(e is not None, "backend failure propagates (17Q on the 16Q reference simulator)")
    P = hyc(prep, 3, 5)
    check(raises(ValueError, hyq.ShadowCollector, P, theta=TH[:4]) is not None, "short theta -> ValueError")
    check(raises(ValueError, hyq.ShadowCollector, P, theta=[float("inf")] * 5) is not None, "inf theta -> ValueError")
    check(raises(ValueError, hyq.ShadowCollector, B, fold=2) is not None, "even fold -> ValueError")
    check(raises(ValueError, hyq.ShadowCollector, B, n_snapshots=3, bases=[[1, 2]] * 2) is not None, "bases rows != S")
    big2 = hyq.Circuit(1, 1)
    big2.ry(0, param(0, 4.0))
    e = raises(HyqError, hyq.shadow_collect, big2, RefStatevector(1), theta=[1e308], n_snapshots=5)
    check(e is not None and e.rc == _abi.HYQ_E_NUMERIC, "Trap #48: non-finite bound angle -> HYQ_E_NUMERIC")
    d = r1
    check(raises(ValueError, d.estimate_pauli, "XXX") is not None, "label longer than n")
    check(raises(ValueError, d.estimate_pauli, "XX", mom_k=501) is not None, "mom_k > S")
    check(raises(ValueError, d.purity, [0], mom_k=300) is not None, "purity S < 2K")
    check(raises(ValueError, d.purity, [0, 0]) is not None, "duplicate subsystem qubit")
    check(raises(ValueError, d.krdm, []) is not None, "krdm k = 0")
    check(raises(ValueError, d.estimate_pauli, "XX", ro_u=[0.6, 0.0], ro_d=[0.5, 0.0]) is not None, "ro_u + ro_d >= 1")
    check(raises(ValueError, d.estimate_pauli, "XX", ro_u=[0.1, 0.1]) is not None, "ro_u without ro_d")
    check(raises(TypeError, d.overlap, object(), [0]) is not None, "overlap needs ShadowData")
    check(raises(ValueError, d.estimate_observable, Observable([("XXX", 1.0)])) is not None, "observable beyond n")


def gate_noisy() -> None:
    hw = Hardware.from_json(OURENSE)
    B = hyc(bell, 2)
    with Compiler(hw) as comp:
        with NoisySim(hw, comp, seed=3, method=_abi.HYQ_SIM_SUPEROP_2N, **CLIP) as ns:
            d = hyq.shadow_collect(B, ns, n_snapshots=4000, reps=4, seed=51)
            hh = hyq.Circuit(2)
            hh.h(0); hh.h(1)
            zz = Observable([("ZZ", 1.0)])
            ex_zz = ns.eval_averages(B, [zz])[0][0]
            ex_xx = ns.eval_averages(B, [zz], tail=hh)[0][0]
            ez, ex = d.estimate_pauli("ZZ"), d.estimate_pauli("XX")
            z1, z2 = (ez.mean - ex_zz) / ez.std_error, (ex.mean - ex_xx) / ex.std_error
            check(abs(z1) < 4.5 and abs(z2) < 4.5 and not d.flags & _abi.HYQ_FLAG_NOISELESS,
                  "SUPEROP_2N shadow vs exact noisy tailed averages: ZZ %.4f/%.4f (z %.2f), XX %.4f/%.4f (z %.2f)"
                  % (ez.mean, ex_zz, z1, ex.mean, ex_xx, z2))
            u, dn = list(hw.struct.ro_u[:2]), list(hw.struct.ro_d[:2])
            em = d.estimate_pauli("ZZ", ro_u=u, ro_d=dn)
            check(em.mean > ez.mean, "readout inverse raises ZZ (%.4f -> %.4f)" % (ez.mean, em.mean))
            # fold = 3 (gate folding) through the collector vs the exact folded noisy average
            f3 = hyq.shadow_collect(B, ns, n_snapshots=4000, reps=4, seed=53, fold=3)
            ex3 = ns.eval_averages(B, [zz], fold=3)[0][0]
            e3 = f3.estimate_pauli("ZZ")
            z3 = (e3.mean - ex3) / e3.std_error
            check(abs(z3) < 4.5 and ex3 < ex_zz - 1e-6, "fold = 3 shadow ZZ %.4f vs exact folded %.4f (z %.2f; fold 1 %.4f)"
                  % (e3.mean, ex3, z3, ex_zz))
            d2 = hyq.shadow_collect(B, ns, n_snapshots=4000, reps=4, seed=51)
            check(all(d.row(s) == d2.row(s) for s in range(0, 4000, 97)), "SUPEROP_2N collect deterministic")
        rows = []
        for _ in range(2):
            with NoisySim(hw, comp, seed=17, method=_abi.HYQ_SIM_TRAJECTORIES, **CLIP) as nt:
                t = hyq.shadow_collect(B, nt, n_snapshots=2000, reps=2, seed=52)
                rows.append([t.row(s) for s in range(2000)])
        check(rows[0] == rows[1], "TRAJECTORIES collect deterministic for the same seed")
        et = t.estimate_pauli("ZZ")
        zt = (et.mean - ex_zz) / et.std_error
        check(abs(zt) < 4.5, "TRAJECTORIES ZZ %.4f vs exact noisy %.4f (z %.2f)" % (et.mean, ex_zz, zt))
        print("  noisy ourense: SUPEROP_2N ZZ %.4f (exact %.4f) XX %.4f (exact %.4f) mitigated ZZ %.4f | fold 3 ZZ %.4f "
              "(exact %.4f) | TRAJ ZZ %.4f" % (ez.mean, ex_zz, ex.mean, ex_xx, em.mean, e3.mean, ex3, et.mean))


def gate_ghz16() -> None:
    n = 16
    g = hyq.Circuit(n)
    g.h(0)
    for q in range(n - 1):
        g.cx(q, q + 1)
    t0 = time.perf_counter()
    d = hyq.shadow_collect(g, NoiselessSim(seed=9), n_snapshots=600, reps=8, seed=61)
    dt = time.perf_counter() - t0
    e = d.estimate_pauli("Z" + "I" * (n - 2) + "Z")
    z1 = (e.mean - 1.0) / e.std_error
    p = d.purity([7])
    z2 = (p.mean - 0.5) / p.std_error
    check(abs(z1) < 4.5 and abs(z2) < 4.5, "16Q GHZ: Z0 Z15 %.4f (z %.2f), purity(q7) %.4f (z %.2f)"
          % (e.mean, z1, p.mean, z2))
    # k = 4 RDM on a permuted qubit list: orientation identity for all 255 Paulis, projection, GHZ marginal
    qs = [3, 0, 7, 1]
    rho, rp = d.krdm(qs), d.krdm(qs, project_cptp=True)
    worst = 0.0
    for lab in all_labels(4):
        full = ["I"] * n
        for k, q in enumerate(qs):
            full[n - 1 - q] = lab[3 - k]
        worst = max(worst, abs(tr_prod(rho, kron_label(lab)) - d.estimate_pauli("".join(full)).mean))
    ghz = [[0.5 if (i, j) in ((0, 0), (0, 15), (15, 0), (15, 15)) else 0.0 for j in range(16)] for i in range(16)]
    fro = lambda A: math.sqrt(sum(abs(A[i][j] - ghz[i][j]) ** 2 for i in range(16) for j in range(16)))
    check(worst < 1e-12, "k = 4 RDM: Tr(rho P) == estimate_pauli for 255 Paulis (worst %.1e)" % worst)
    check(abs(sum(rp[i][i] for i in range(16)) - 1) < 1e-12 and cholesky_psd(rp) and fro(rp) <= fro(rho) + 1e-12
          and fro(rho) < 2 * math.sqrt((10 ** 4 - 1) / 16 / d.n_snapshots),
          "k = 4 RDM vs GHZ marginal: error %.4f -> %.4f projected (expected ~%.2f), PSD"
          % (fro(rho), fro(rp), math.sqrt((10 ** 4 - 1) / 16 / d.n_snapshots)))
    print("  16Q GHZ, 600 x 8 on NoiselessSim: %.3f s | Z0Z15 %.4f | purity(q7) %.4f | 4-RDM err %.3f -> %.3f projected"
          % (dt, e.mean, p.mean, fro(rho), fro(rp)))


def gate_gpu() -> None:
    if not hyq.gpu_available():
        print("  GPU: CPU-only build or no device -> GPU parity skipped")
        return
    from hyq import GpuNoiselessSim, GpuNoisySim
    P = hyc(prep, 3, 5)

    def same(a, b):
        return a.bases == b.bases and all(a.row(s) == b.row(s) for s in range(a.n_snapshots))
    for method in (_abi.HYQ_SIM_NATIVE_SV, _abi.HYQ_SIM_PTM_PAULI, _abi.HYQ_SIM_SUPEROP_2N):
        with NoiselessSim(method, 0, 19) as bc, GpuNoiselessSim(method, 0, 19) as bg:
            a = hyq.shadow_collect(P, bc, theta=TH, n_snapshots=1500, reps=3, seed=71)
            b = hyq.shadow_collect(P, bg, theta=TH, n_snapshots=1500, reps=3, seed=71)
            check(same(a, b), "GpuNoiselessSim method %d: identical shadow counts to the CPU at equal seed" % method)
    hw = Hardware.from_json(OURENSE)
    B = hyc(bell, 2)
    with Compiler(hw) as comp:
        for method in (_abi.HYQ_SIM_SUPEROP_2N, _abi.HYQ_SIM_PTM_PAULI, _abi.HYQ_SIM_TRAJECTORIES):
            with NoisySim(hw, comp, seed=23, method=method, **CLIP) as nc, \
                    GpuNoisySim(hw, comp, seed=23, method=method, **CLIP) as ng:
                a = hyq.shadow_collect(B, nc, n_snapshots=1000, reps=2, seed=72)
                b = hyq.shadow_collect(B, ng, n_snapshots=1000, reps=2, seed=72)
                check(same(a, b), "GpuNoisySim method %d: identical shadow counts to the CPU at equal seed" % method)
    print("  GPU: GpuNoiselessSim (3 methods) + GpuNoisySim (3 methods) shadow counts compared to CPU")


def main() -> int:
    t0 = time.perf_counter()
    print("hyq shadows (r022a) — lib %s" % _abi.lib._name)
    for g in (gate_layout_sampling_ingest, gate_noiseless_estimates, gate_ustats, gate_collector_api, gate_noisy,
              gate_ghz16, gate_gpu):
        g()
    print("test_shadows.py: %d checks, %d failures (%.2f s)" % (CHECKS, FAILS, time.perf_counter() - t0))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
