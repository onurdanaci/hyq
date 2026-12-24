"""r012 acceptance suite: Gates A1 (noiseless), A2 (noisy, 3 hardware configs) and A4 (honesty) against libhyq.

Stdlib-only Python >= 3.9. Run from the repo root:  PYTHONPATH=py HYQ_LIB=build/libhyq.dylib python3 acceptance/run_acceptance.py
Every classical control and every independent re-check lives in acceptance/classical.py (pure stdlib).
Every configuration below is fixed in this file before the run: no initial angle, cutoff, step size, or padding reads
a known ground energy or linear-system solution (honesty rule 5); the exact answers are computed only to score arms.

Writes every arm's Report.to_json() (plus the measured comparison numbers) to $HYQ_ACCEPT_OUT
(default build/acceptance-<host>.json) and exits 1 if any gate fails.
"""
import ctypes
import json
import math
import os
import platform
import socket
import statistics
import sys
import tempfile
import time
from ctypes import POINTER, byref, c_double
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import classical as cl  # noqa: E402
from hyq import (CMAES, COBYLA, SKQD, SPSA, VQE, VQLS, HHL, RTQKLS, QKernel, Circuit, Compiler, Csr,  # noqa: E402
                 Hardware, HyqError, NoisySim, Observable, ReadoutFix, Record, RefStatevector, Replay, Report, ZNE,
                 param, promote_log, run)
from hyq import _abi  # noqa: E402
from hyq._abi import lib  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
CFG = ROOT / "hardware_configs"
OURENSE, EAGLE, HERON = "ibmq-ourense-2019-09-29", "synthetic-eagle-14q", "synthetic-heron-14q"

PASS, FAIL, ARMS, TABLES = [], [], [], {}


def check(cond: bool, msg: str) -> bool:
    (PASS if cond else FAIL).append(msg)
    print("  [%s] %s" % ("ok" if cond else "FAIL", msg))
    return cond


def arm(gate: str, name: str, rep: Report, **measured) -> Report:
    """Gate A4 on every arm: valid JSON round trip + honesty rules 1, 3, 4."""
    text = rep.to_json()
    back = Report.from_json(text)
    d = json.loads(text)
    ok = (back.values == rep.values and back.flags == rep.flags and back.cost.circuits == rep.cost.circuits
          and back.cost.shots == rep.cost.shots)
    exact = bool(rep.flags & (_abi.HYQ_FLAG_EXACT | _abi.HYQ_FLAG_SYNTHETIC_SHOTS))
    shotless = rep.cost.shots == 0
    honest = (rep.qpu_equivalent == (not exact) and (not shotless or exact)  # shots == 0 arms must carry EXACT
              and rep.cost.circuits > 0 and 0 < rep.quantum_size and 0 < rep.problem_size
              and all(math.isfinite(v) for v in rep.values) and math.isfinite(rep.error))
    if not (ok and honest):
        check(False, "A4 %s/%s: JSON round trip %s, honesty %s (flags %s, qpu_equivalent %s, shots %d, sizes %d/%d)"
              % (gate, name, ok, honest, rep.flag_names, rep.qpu_equivalent, rep.cost.shots, rep.problem_size,
                 rep.quantum_size))
    ARMS.append({"gate": gate, "arm": name, "report": d, "measured": measured,
                 "a4_json_roundtrip": ok, "a4_honesty": honest})
    return rep


def cost_s(r: Report) -> str:
    return "circ %d shots %d 2q %d flags %s qpu_eq %s" % (r.cost.circuits, r.cost.shots, r.cost.two_qubit_gates,
                                                         "|".join(r.flag_names) or "-", r.qpu_equivalent)


def table(key: str, header: str, rows) -> None:
    TABLES[key] = {"header": header, "rows": rows}
    print("  | " + header + " |")
    for r in rows:
        print("  | " + " | ".join(str(c) for c in r) + " |")


def hw(name: str) -> Hardware:
    return Hardware.from_json(CFG / name)


def hw_dict(name: str) -> dict:
    with open(CFG / name / "hardware.json", "r", encoding="utf-8") as fh:
        return json.load(fh)


def raw_eval(backend, circ: Circuit, theta, obs_list, shots: int = 0, fold: int = 1):
    """One AVERAGES item straight through backend.run (no algorithm): returns the per-observable means."""
    th = (c_double * max(len(theta), 1))(*theta) if theta else None
    oa = (_abi.HyqObservable * len(obs_list))(*[o.ptr.contents for o in obs_list])
    it = _abi.HyqItem(circuit=circ.ptr, theta=th, tail=None, kind=_abi.HYQ_AVERAGES, fold=fold, shots=shots,
                      nobs=len(obs_list), obs=oa)
    rq = _abi.HyqRequest(id=1, nitems=1, items=ctypes.pointer(it))
    rc, rep = backend.run_raw(ctypes.pointer(rq))
    if rc != 0:
        raise HyqError(rc, backend.error())
    res = rep.contents.results[0]
    return [res.mean[i] for i in range(len(obs_list))], res.flags


# ================================================================== A1.1 VQE 4Q
def a1_vqe() -> None:
    print("\nA1.1 VQE 4Q (SPSA / CMAES / COBYLA) vs exact diagonalization, untrained control at equal budget")
    n, L = 4, 3
    terms = ([(0, 0b0011, 1.0), (0, 0b0110, 1.0), (0, 0b1100, 1.0)] + [(1 << q, 0, 0.7) for q in range(n)]
             + [(0, 1 << q, 0.2 * (q + 1)) for q in range(n)])
    E0 = cl.hermitian_lowest(cl.pauli_matrix(terms, n))

    def ansatz():
        c, ops, p = Circuit(n, n * L), [], 0
        for _ in range(L):
            for q in range(n):
                c.ry(q, param(p)); ops.append(("RY", (q,), p)); p += 1
            for q in range(n - 1):
                c.cx(q, q + 1); ops.append(("CX", (q, q + 1), None))
        return c, ops

    def exact_e(th, ops):
        return cl.expectation(terms, n, cl.simulate([(g, qs, (th[a],) if a is not None else ()) for g, qs, a in ops], n))

    R = cl.rng(7)
    x0 = [R.uniform(-math.pi, math.pi) for _ in range(n * L)]  # random start, never derived from E0
    E = 600
    opts = {"SPSA": lambda: SPSA(x0, max_evals=E, seed=1), "CMAES": lambda: CMAES(x0, max_evals=E, seed=1, sigma0=0.5),
            "COBYLA": lambda: COBYLA(x0, max_evals=E, rhobeg=0.5),
            "untrained": lambda: CMAES(x0, max_evals=E, seed=1, sigma0=1e-12, tol=0.0)}
    rows, err = [], {}
    for name, mk in opts.items():
        for shots in (0, 1000):
            c, ops = ansatz()
            r = run(VQE(c, Observable(terms), mk(), shots_per_group=shots, group_commuting=1, seed=3), RefStatevector(5))
            ee = exact_e(r.values[1:], ops)
            err[(name, shots)] = ee - E0
            arm("A1.1", "vqe-%s-shots%d" % (name, shots), r, E0=E0, E_exact_theta=ee, error=ee - E0)
            if shots == 0:
                check(abs(r.values[0] - ee) <= 1e-9, "VQE %s exact arm: reported E %.10f == stdlib statevector <H>(theta)"
                      " %.10f" % (name, r.values[0], ee))
            check(r.qpu_equivalent == (shots > 0), "VQE %s shots %d labelled qpu_equivalent %s" % (name, shots, shots > 0))
            rows.append([name, shots, "%.5f" % r.values[0], "%.5f" % ee, "%.4f" % (ee - E0), r.cost.circuits,
                         r.cost.shots, "|".join(r.flag_names) or "-", r.qpu_equivalent])
    table("A1.1", "arm | shots/group | E reported | <H>(theta) exact | error vs E0=%.6f | circuits | shots | flags | "
          "qpu_eq" % E0, rows)
    for shots in (0, 1000):
        u = err[("untrained", shots)]
        for name in ("SPSA", "CMAES", "COBYLA"):
            check(err[(name, shots)] < u / 2, "VQE %s shots %d: error %.4f < half the untrained control %.4f"
                  % (name, shots, err[(name, shots)], u))
    check(min(err[("CMAES", 0)], err[("COBYLA", 0)]) <= 0.1,
          "VQE best exact-arm error %.4f <= 0.1" % min(err[("CMAES", 0)], err[("COBYLA", 0)]))
    # random search at the evaluation budget: 600 uniform angle vectors scored by the stdlib statevector (an optimistic
    # control, since it reads exact energies)
    Rs = cl.rng(99)
    rs = min(exact_e([Rs.uniform(-math.pi, math.pi) for _ in range(n * L)], ansatz()[1]) for _ in range(E)) - E0
    TABLES["A1.1"]["random_search_best_error"] = rs
    print("  random search, %d uniform draws scored exactly: best error %.4f" % (E, rs))
    for (name, shots), e in sorted(err.items()):
        if name != "untrained":
            check(e < rs, "VQE %s shots %d: error %.4f < best of %d exact-scored random draws %.4f" % (name, shots, e, E, rs))


# ================================================================== A1.2 VQLS 8x8 non-symmetric
def a1_vqls() -> None:
    print("\nA1.2 VQLS 8x8 non-symmetric (3Q), shots_per_setting 2000")
    A = [[3.0, 0.6, 0, 0, 0.2, 0, 0, 0], [0.1, 3.2, 0.5, 0, 0, 0.3, 0, 0], [0, 0.2, 2.8, 0.7, 0, 0, 0.1, 0],
         [0, 0, 0.3, 3.1, 0.4, 0, 0, 0.2], [0.4, 0, 0, 0.1, 2.9, 0.6, 0, 0], [0, 0.2, 0, 0, 0.3, 3.3, 0.5, 0],
         [0, 0, 0.5, 0, 0, 0.1, 3.0, 0.4], [0.3, 0, 0, 0.2, 0, 0, 0.6, 2.7]]
    b = [1.0, 0.5, -0.3, 0.8, 0.2, -0.6, 0.4, 0.1]
    check(any(A[i][j] != A[j][i] for i in range(8) for j in range(8)), "A is non-symmetric")
    xe = cl.solve([[complex(v) for v in r] for r in A], b)

    def resid(x):
        return cl.norm([a - bb for a, bb in zip(cl.matvec(A, x), b)]) / cl.norm(b)

    rows, res = [], {}
    for name, kw in (("raw", dict(refine_passes=0, purify_state=0)), ("raw-purify", dict(refine_passes=0, purify_state=1)),
                     ("refined", dict(refine_passes=8, purify_state=0)),
                     ("refined-purify", dict(refine_passes=8, purify_state=1)),
                     ("untrained", dict(max_iters=0, refine_passes=0))):
        r = run(VQLS(Csr.from_dense(A), b, shots_per_setting=2000, seed=5, **kw), RefStatevector(5))
        rr = resid(r.values)
        res[name] = (rr, r)
        arm("A1.2", "vqls-" + name, r, residual_stdlib=rr, fidelity=cl.fidelity(r.values, xe))
        check(abs(rr - r.error) <= 1e-9 * max(1.0, rr), "VQLS %s: reported residual %.3e == stdlib ||Ax-b||/||b|| %.3e"
              % (name, r.error, rr))
        rows.append([name, "%.3e" % rr, "%.6f" % cl.fidelity(r.values, xe), r.cost.circuits, r.cost.shots,
                     "|".join(r.flag_names) or "-", r.qpu_equivalent])
    # equal-budget random control: independent max_iters = 0 draws until the circuits match the trained raw arm
    budget = res["raw"][1].cost.circuits
    spent, draws, seed = 0, [], 100
    while spent < budget:
        r = run(VQLS(Csr.from_dense(A), b, shots_per_setting=2000, seed=seed, max_iters=0, refine_passes=0),
                RefStatevector(seed))
        spent += r.cost.circuits; draws.append(resid(r.values)); seed += 1
    rows.append(["random x%d (equal circuits)" % len(draws), "best %.3e / median %.3e" % (min(draws), statistics.median(draws)),
                 "-", spent, "-", "-", "-"])
    table("A1.2", "arm | residual ||Ax-b||/||b|| | fidelity vs A^-1 b | circuits | shots | flags | qpu_eq", rows)
    TABLES["A1.2"]["random_control"] = {"draws": len(draws), "circuits": spent, "best": min(draws),
                                        "median": statistics.median(draws)}
    check(res["raw"][0] <= 0.05, "VQLS raw (refine 0) residual %.3e <= 0.05" % res["raw"][0])
    check(res["refined"][0] <= 1e-6, "VQLS refined (refine 8) residual %.3e <= 1e-6" % res["refined"][0])
    check(res["raw-purify"][0] <= 0.05 and res["refined-purify"][0] <= 1e-6,
          "VQLS purify_state 1 arms: raw %.3e <= 0.05, refined %.3e <= 1e-6" % (res["raw-purify"][0],
                                                                             res["refined-purify"][0]))
    check(res["untrained"][0] > 10 * res["raw"][0], "VQLS untrained (max_iters 0) residual %.3e > 10x trained raw"
          % res["untrained"][0])
    check(min(draws) > res["raw"][0], "VQLS trained raw %.3e beats the best of %d random draws at equal circuits (%.3e)"
          % (res["raw"][0], len(draws), min(draws)))


# ================================================================== A1.3 SKQD 8Q
def skqd_problem():
    n, ne, t, U = 8, 4, 0.15, 0.3
    eps = [-1.2, -1.0, -0.85, -0.7, 0.6, 0.75, 0.9, 1.1]
    terms, const = [], 0.0
    for i, e in enumerate(eps):  # e n_i = e/2 (I - Z_i)
        const += e / 2; terms.append((0, 1 << i, -e / 2))
    for i in range(n - 1):  # U n_i n_{i+1}
        const += U / 4
        terms += [(0, 1 << i, -U / 4), (0, 1 << (i + 1), -U / 4), (0, (1 << i) | (1 << (i + 1)), U / 4)]
    for i in range(n):
        for j in range(i + 1, n):  # long-range hopping t/(1+|i-j|) (XX + YY)/2
            h, m = t / (1 + abs(i - j)), (1 << i) | (1 << j)
            terms += [(m, 0, h / 2), (m, m, h / 2)]
    terms.append((0, 0, const))
    return n, ne, terms


def a1_skqd() -> None:
    print("\nA1.3 SKQD 8Q number-conserving (4 particles, 70-state sector) vs exact diag + symmetry-matched random control")
    n, ne, terms = skqd_problem()
    sector = [s for s in range(1 << n) if cl.popcount(s) == ne]
    E0 = cl.subspace_lowest(terms, sector)
    ref = min(sector, key=lambda s: cl.element(terms, s, s).real)  # lowest diagonal configuration (no E0 input)
    c = Circuit(n, 0)
    for q in range(n):
        if ref >> q & 1:
            c.x(q)
    rows = []
    for shots in (500, 2000):
        r = run(SKQD(Observable(terms), c, [(0xFF, ne)], krylov_dim=8, shots_per_step=shots, seed=11), RefStatevector(5))
        dim = int(r.values[1])
        R, errs = cl.rng(1), []
        others = [s for s in sector if s != ref]
        for _ in range(20):
            R.shuffle(others)
            errs.append(cl.subspace_lowest(terms, [ref] + others[:dim - 1]) - E0)
        med = statistics.median(errs)
        e = r.values[0] - E0
        arm("A1.3", "skqd-shots%d" % shots, r, E0=E0, error=e, dim=dim, random_median=med, random_min=min(errs))
        rows.append([shots, "%.6f" % r.values[0], "%.3f" % (1e3 * e), dim, "%.3f" % (1e3 * med), "%.3f" % (1e3 * min(errs)),
                     "%.1f" % (med / max(e, 1e-300)), r.cost.circuits, r.cost.shots, "|".join(r.flag_names) or "-",
                     r.qpu_equivalent])
        check(e >= -1e-9, "SKQD shots %d: variational (E %.6f >= E0 %.6f)" % (shots, r.values[0], E0))
        check(e <= 1.0e-3, "SKQD shots %d: error %.3f mHa <= 1.0 mHa" % (shots, 1e3 * e))
        check(med >= 10 * e, "SKQD shots %d: >= 10x better than %d-dim random symmetry-matched control (median %.3f mHa,"
              " ratio %.1f)" % (shots, dim, 1e3 * med, med / max(e, 1e-300)))
    eref = cl.element(terms, ref, ref).real
    rows.append(["reference determinant only", "%.6f" % eref, "%.3f" % (1e3 * (eref - E0)), 1, "-", "-", "-", 0, 0, "-", "-"])
    table("A1.3", "shots/step | E | error (mHa) vs E0=%.6f | subspace dim | random median (mHa) | random best (mHa) | ratio |"
          " circuits | shots | flags | qpu_eq" % E0, rows)


# ================================================================== A1.4 RT-QKLS
def a1_rtqkls() -> None:
    print("\nA1.4 RT-QKLS 3Q (ZNE off) vs exact classical Krylov and equal-dimension random subspace projection")
    n, K, dt = 3, 6, 0.75
    terms = [(0, 0, 2.0), (0, 1, 0.3), (0, 2, -0.2), (0, 4, 0.25), (3, 0, 0.35), (6, 0, 0.3), (0, 5, 0.15), (1, 0, 0.2)]
    A = cl.pauli_matrix(terms, n)
    Ar = [[v.real for v in row] for row in A]
    bv = cl.simulate([("H", (0,), ()), ("H", (1,), ()), ("CX", (1, 2), ())], n)
    basis = [cl.matvec(cl.expm_ih(Ar, k * dt), bv) for k in range(K)]
    kry = cl.lstsq_residual(A, basis, bv)
    R = cl.rng(3)
    rnd = [cl.lstsq_residual(A, [[complex(R.gauss(0, 1), R.gauss(0, 1)) for _ in range(1 << n)] for _ in range(K)], bv)
           for _ in range(21)]
    med = statistics.median(rnd)
    rows, res = [], {}
    for shots in (0, 200000):
        r = run(RTQKLS(Observable(terms), Circuit(n, 0).h(0).h(1).cx(1, 2), krylov_dim=K, dt=dt, shots_per_circuit=shots,
                       seed=4), RefStatevector(4))
        cvec = [complex(r.values[2 * k], r.values[2 * k + 1]) for k in range(K)]
        x = [sum(ck * bk[i] for ck, bk in zip(cvec, basis)) for i in range(1 << n)]
        rr = cl.norm([a - bb for a, bb in zip(cl.matvec(A, x), bv)]) / cl.norm(bv)
        res[shots] = rr
        arm("A1.4", "rtqkls-shots%d" % shots, r, residual_stdlib=rr, exact_krylov=kry, random_median=med)
        rows.append([shots, "%.4e" % rr, "%.2e" % kry, "%.3e" % med, r.cost.circuits, r.cost.shots,
                     "|".join(r.flag_names) or "-", r.qpu_equivalent, "gated" if shots == 0 else "reported (not gated)"])
    table("A1.4", "shots/circuit | residual (x rebuilt from c_k by stdlib e^{-iAk dt}) | exact Krylov K=%d | random K-dim median |"
          " circuits | shots | flags | qpu_eq | gate" % K, rows)
    check(res[0] <= 0.03, "RT-QKLS exact arm (EXACT, qpu_equivalent False) residual %.4f <= 0.03" % res[0])
    check(res[0] < med / 10, "RT-QKLS residual %.4f < 1/10 of random %d-dim subspace median %.3f" % (res[0], K, med))
    check(kry <= res[0], "exact classical Krylov %.2e <= quantum residual (Trotter + regularization floor)" % kry)
    check(res[200000] < med / 3, "RT-QKLS 200k-shot arm (reported, regression bound only) residual %.4f < random median / 3"
          % res[200000])


# ================================================================== A1.5 HHL 5Q
HHL_SYSTEMS = {  # 1-qubit A = a I + bz Z + bx X (+ by Y): exact eigenvalues a +- |b|; Pauli terms (x, z, coeff)
    "1q-a": [(0, 0, 1.5), (0, 1, 0.6), (1, 0, 0.5)], "1q-b": [(0, 0, 1.6), (0, 1, 0.9), (1, 0, 0.4)],
    "1q-c": [(0, 0, 2.0), (0, 1, 1.0), (1, 0, 0.6)], "1q-d": [(0, 0, 1.4), (0, 1, 0.7), (1, 0, 0.35), (1, 1, 0.2)]}
HHL_B = {"H": [("H", (0,), ())], "RY(1.2)": [("RY", (0,), (1.2,))], "RY(2.0)": [("RY", (0,), (2.0,))]}
HHL_GATED = ("1q-c", "H")  # declared before the re-strike runs; the full 4 x 3 sweep below is reported and gated too


def hhl_prep(name: str, n: int) -> Circuit:
    c = Circuit(n, 0)
    for g, qs, ang in HHL_B[name] if n == 1 else name:
        getattr(c, g.lower())(*(list(qs) + list(ang)))
    return c


def a1_hhl() -> None:
    print("\nA1.5 HHL 5Q (1 system + 3 clock + 1 ancilla) vs exact A^-1 b / ||A^-1 b||; t0 = pi / ||A||_1 (signed-QPE Nyquist)")
    rows, sweep = [], []
    for sn, terms in HHL_SYSTEMS.items():
        A = cl.pauli_matrix(terms, 1)
        a0 = sum(c for x, z, c in terms if x == 0 and z == 0)
        rad = math.sqrt(sum(c * c for x, z, c in terms if x or z))
        ev = (a0 - rad, a0 + rad)
        l1 = sum(abs(c) for _, _, c in terms)  # a priori spectral bound: |lambda|_max <= ||A||_1
        t0 = math.pi / l1                      # hyq_hhl decodes the clock signed: |lambda|_max * t0 <= pi
        check(ev[1] * t0 <= math.pi + 1e-12, "HHL %s: lambda_max t0 = %.3f <= pi" % (sn, ev[1] * t0))
        for bn, ops in HHL_B.items():
            bv = cl.simulate(ops, 1)
            xe = cl.solve(A, bv)
            ctrl = cl.fidelity(bv, xe)  # no-inversion control: |b> itself
            gated = (sn, bn) == HHL_GATED
            for m, shots in ((3, 0), (3, 4096), (2, 0), (4, 0)):
                if shots and not gated:
                    continue
                r = run(HHL(Observable(terms), hhl_prep(bn, 1), clock_qubits=m, evolution_time=t0, inv_scale_c=0.9,
                            trotter_steps=8, shots=shots, seed=3), RefStatevector(3))
                x = [complex(r.values[1 + 2 * i], r.values[2 + 2 * i]) for i in range(2)]
                f = cl.fidelity(x, xe)
                tag = "hhl-%s-%s-m%d-shots%d" % (sn, bn, m, shots)
                arm("A1.5", tag, r, fidelity=f, survival=r.values[0], eigenvalues=list(ev), t0=t0,
                    no_inversion_fidelity=ctrl, clock_qubits=m, circuit_qubits=1 + m + 1)
                if m == 3 and shots == 0:
                    sweep.append((sn, bn, f, ctrl))
                    check(f > ctrl, "HHL %s b=%s m=3: fidelity %.4f beats no-inversion control %.4f" % (sn, bn, f, ctrl))
                rows.append([sn, "%.3f, %.3f" % ev, bn, 1 + m + 1, shots, "%.5f" % f, "%.4f" % r.values[0], "%.4f" % ctrl,
                             r.cost.circuits, r.cost.shots, "|".join(r.flag_names) or "-", r.qpu_equivalent,
                             "GATED" if gated and m == 3 else "sweep" if m == 3 else "reported"])
                if gated and m == 3:
                    need = 0.96 if shots == 0 else 0.93
                    check(f >= need and r.qpu_equivalent == (shots > 0) and ctrl < 0.90,
                          "HHL gated %s b=%s 5Q shots %d: fidelity %.5f >= %.2f (no-inversion control %.4f < 0.90), "
                          "survival %.4f, qpu_equivalent %s" % (sn, bn, shots, f, need, ctrl, r.values[0], shots > 0))
    # 2-qubit system on 5Q (2 clock bits) at the Nyquist-valid t0, and the aliasing the old t0 = pi/2 produced (Trap #40)
    terms2 = [(0, 0, 2.0), (0, 1, -0.5), (2, 0, -0.35), (1, 2, 0.2)]
    A2 = cl.pauli_matrix(terms2, 2)
    ev2 = cl.jacobi_eigh([[v.real for v in row] for row in A2])[0]
    for bname, ops, prep, t0, note in (
            ("H H", [("H", (0,), ()), ("H", (1,), ())], [("H", (0,), ()), ("H", (1,), ())],
             math.pi / sum(abs(c) for _, _, c in terms2), "reported (t0 = pi/||A||_1)"),
            ("X X", [("X", (0,), ()), ("X", (1,), ())], [("X", (0,), ()), ("X", (1,), ())], math.pi / 2,
             "reported: t0 = pi/2 violates |lambda|_max t0 <= pi")):
        bv = cl.simulate(ops, 2)
        xe = cl.solve(A2, bv)
        r = run(HHL(Observable(terms2), hhl_prep(prep, 2), clock_qubits=2, evolution_time=t0, inv_scale_c=0.9,
                    trotter_steps=8, shots=0, seed=3), RefStatevector(3))
        x = [complex(r.values[1 + 2 * i], r.values[2 + 2 * i]) for i in range(4)]
        f = cl.fidelity(x, xe)
        arm("A1.5", "hhl-2q-%s-t0%.3f" % (bname.replace(" ", ""), t0), r, fidelity=f, t0=t0, eigenvalues=ev2)
        rows.append(["2q non-commuting", "%.3f..%.3f" % (ev2[0], ev2[-1]), bname, 5, 0, "%.5f" % f, "%.4f" % r.values[0],
                     "%.4f" % cl.fidelity(bv, xe), r.cost.circuits, r.cost.shots, "|".join(r.flag_names), r.qpu_equivalent,
                     note + " (lambda_max t0 = %.2f pi)" % (ev2[-1] * t0 / math.pi)])
    table("A1.5", "system | eigenvalues | b | circuit qubits | shots | fidelity | survival values[0] | no-inversion control |"
          " circuits | shots | flags | qpu_eq | role", rows)
    fs = sorted(f for _, _, f, _ in sweep)
    med = statistics.median(fs)
    TABLES["A1.5"]["sweep"] = {"n": len(fs), "min": fs[0], "median": med, "max": fs[-1]}
    check(med >= 0.95, "HHL 5Q sweep (4 systems x 3 inputs, m=3, exact): median fidelity %.4f >= 0.95 (min %.4f, max %.4f)"
          % (med, fs[0], fs[-1]))


# ================================================================== A1.6 QKernel
def kernel_data():
    R = cl.rng(2026)
    X, Y = [], []
    while len(X) < 40:  # label = sign(cos a cos b) with a 0.1 margin; fixed seed, fixed 24/16 split
        a, b = R.uniform(0, math.pi), R.uniform(0, math.pi)
        s = math.cos(a) * math.cos(b)
        if abs(s) >= 0.1:
            X.append([a, b]); Y.append(1.0 if s > 0 else -1.0)
    return X, Y, 24


SWAP_X = [[0.3, 0.0], [2.6, 0.4], [0.5, 0.2], [2.4, -0.3], [0.1, -0.4], [2.9, 0.6], [0.7, 0.5], [2.2, 0.1], [0.4, 0.9],
          [2.7, -0.7]]
SWAP_Y = [1.0, -1.0] + [0.0] * 8
SWAP_TRUTH = [1.0, -1.0] * 4  # test rows sit in the clusters of training row 0 (+1) / row 1 (-1) by construction


def swap_fm():
    return Circuit(1, 2).ry(0, param(0)).rz(0, param(1))


def swap_alg(shots: int = 0) -> QKernel:
    return QKernel(swap_fm(), SWAP_X, SWAP_Y, n_train=2, kernel_kind=_abi.HYQ_KERNEL_SWAP_CLASSIFIER,
                   task_kind=_abi.HYQ_KERNEL_TASK_HELSTROM, shots_per_entry=shots, seed=9)


def contrast(z, ref) -> float:
    return sum(a * b for a, b in zip(z, ref)) / sum(b * b for b in ref)


def a1_qkernel() -> None:
    print("\nA1.6 QKernel FIDELITY / PROJECTED (2Q, 24 train / 16 test) and 5Q SWAP_CLASSIFIER vs RBF / linear / 1-NN")
    X, Y, NT = kernel_data()
    Xtr, ytr, Xte, yte = X[:NT], Y[:NT], X[NT:], Y[NT:]
    yp = ytr + [0.0] * (len(X) - NT)  # len(y) == len(X); C reads y[:n_train]
    lam = 0.05

    def fm():
        return Circuit(2, 2).ry(0, param(0)).ry(1, param(1)).cz(0, 1).ry(0, param(1)).ry(1, param(0))

    S = [cl.simulate([("RY", (0,), (x[0],)), ("RY", (1,), (x[1],)), ("CZ", (0, 1), ()), ("RY", (0,), (x[1],)),
                      ("RY", (1,), (x[0],))], 2) for x in X]
    Kq = [[abs(cl.dot(S[i], S[j])) ** 2 for j in range(len(X))] for i in range(len(X))]
    krr_ind = cl.krr_predict([r[:NT] for r in Kq[:NT]], ytr, [r[:NT] for r in Kq[NT:]], lam)
    rows = []
    for kk, kn in ((_abi.HYQ_KERNEL_FIDELITY, "FIDELITY"), (_abi.HYQ_KERNEL_PROJECTED, "PROJECTED")):
        for task, tn in ((_abi.HYQ_KERNEL_TASK_KRR, "KRR"), (_abi.HYQ_KERNEL_TASK_SVM, "SVM")):
            for shots in (0, 2000):
                r = run(QKernel(fm(), X, yp, n_train=NT, kernel_kind=kk, task_kind=task, reg_lambda=lam,
                                shots_per_entry=shots, seed=5), RefStatevector(5))
                acc = cl.accuracy(r.values, yte)
                arm("A1.6", "qkernel-%s-%s-shots%d" % (kn, tn, shots), r, accuracy=acc)
                rows.append(["%s %s" % (kn, tn), shots, "%.3f" % acc, r.cost.circuits, r.cost.shots,
                             "|".join(r.flag_names) or "-", r.qpu_equivalent])
                if kk == _abi.HYQ_KERNEL_FIDELITY and task == _abi.HYQ_KERNEL_TASK_KRR and shots == 0:
                    d = max(abs(a - b) for a, b in zip(krr_ind, r.values))
                    check(d <= 1e-9, "FIDELITY KRR exact == stdlib Gram |<phi_i|phi_j>|^2 + stdlib ridge solve (max diff "
                                     "%.2e)" % d)
                check(len(r.values) == len(Xte), "%s %s shots %d: one decision value per test row" % (kn, tn, shots))
    gamma = 1.0  # fixed a priori (features in [0, pi]); not tuned on the test split
    Kr = [[cl.rbf(a, b, gamma) for b in Xtr] for a in Xtr]
    Krt = [[cl.rbf(a, b, gamma) for b in Xtr] for a in Xte]
    Kl = [[cl.linear(a, b) for b in Xtr] for a in Xtr]
    Klt = [[cl.linear(a, b) for b in Xtr] for a in Xte]
    classical = {"RBF KRR (gamma 1)": cl.krr_predict(Kr, ytr, Krt, lam), "RBF SVM (gamma 1)": cl.svm_predict(Kr, ytr, Krt),
                 "linear KRR": cl.krr_predict(Kl, ytr, Klt, lam), "linear SVM": cl.svm_predict(Kl, ytr, Klt),
                 "1-NN": cl.nn1_predict(Xtr, ytr, Xte)}
    for k, v in classical.items():
        rows.append(["classical " + k, "-", "%.3f" % cl.accuracy(v, yte), 0, 0, "-", "-"])
    major = max(sum(v > 0 for v in yte), sum(v < 0 for v in yte)) / len(yte)
    rows.append(["majority class", "-", "%.3f" % major, 0, 0, "-", "-"])
    table("A1.6", "model | shots/entry | test accuracy (16 rows) | circuits | shots | flags | qpu_eq", rows)
    TABLES["A1.6"]["classical"] = {k: cl.accuracy(v, yte) for k, v in classical.items()}
    for row in rows:
        if row[0].startswith(("FIDELITY", "PROJECTED")):
            check(float(row[2]) > major, "%s shots %s: accuracy %s > majority-class %.3f" % (row[0], row[1], row[2], major))
    # 5Q SWAP classifier (Blank et al.): exact <Z_a Z_l> == sum_m w_m y_m |<phi_m|phi~>|^2 recomputed in stdlib
    r = run(swap_alg(), RefStatevector(1))
    st = [cl.simulate([("RY", (0,), (x[0],)), ("RZ", (0,), (x[1],))], 1) for x in SWAP_X]
    ind = [sum(0.5 * SWAP_Y[m] * abs(cl.dot(st[m], st[t])) ** 2 for m in range(2)) for t in range(2, len(SWAP_X))]
    d = max(abs(a - b) for a, b in zip(ind, r.values))
    acc, nn = cl.accuracy(r.values, SWAP_TRUTH), cl.accuracy(cl.nn1_predict(SWAP_X[:2], SWAP_Y[:2], SWAP_X[2:]), SWAP_TRUTH)
    arm("A1.6", "swap-helstrom-exact", r, accuracy=acc, nn1_accuracy=nn, stdlib_max_diff=d)
    print("  SWAP_CLASSIFIER/HELSTROM 5Q exact: accuracy %.2f (1-NN control %.2f); %s" % (acc, nn, cost_s(r)))
    TABLES["A1.6"]["swap"] = {"accuracy": acc, "nn1": nn, "values": r.values}
    check(d <= 1e-12, "SWAP Helstrom exact <Z_a Z_l> == stdlib sum_m w_m y_m |<phi_m|phi~>|^2 (max diff %.2e)" % d)
    check(acc == 1.0, "SWAP Helstrom exact classifies all 8 test rows (1-NN control %.2f)" % nn)


# ================================================================== A2.1 cross-checks, ReadoutFix, Record/Replay
def a2_crosscheck() -> None:
    print("\nA2.1 PTM_PAULI vs DENSITY_MAT, ReadoutFix (compiled layout), Record/Replay bitwise resume")
    rows = []
    for name in (OURENSE, EAGLE, HERON):
        h = hw(name)
        cp = _abi.HYQ_CP_CLIP_AER if name == OURENSE else _abi.HYQ_CP_STRICT
        for tw in (0, 1):
            comp = Compiler(h, pauli_twirl_2q=tw)
            v = []
            for m in (_abi.HYQ_SIM_PTM_PAULI, _abi.HYQ_SIM_DENSITY_MAT):
                r = run(swap_alg(), NoisySim(h, comp, method=m, cp_policy=cp))
                v.append(r)
            d = max(abs(a - b) for a, b in zip(v[0].values, v[1].values))
            arm("A2.1", "ptm-vs-dm-%s-tw%d" % (name, tw), v[1], max_diff_vs_ptm=d)
            rows.append([name, tw, "%.2e" % d, "%.4f" % contrast(v[0].values, run(swap_alg(), RefStatevector(1)).values)])
            check(d <= 1e-9, "%s twirl %d: PTM_PAULI == DENSITY_MAT on the 5Q SWAP classifier (max diff %.2e)"
                  % (name, tw, d))
    table("A2.1-ptm-dm", "config | pauli_twirl_2q | max |PTM - DM| (5Q SWAP classifier) | noisy contrast a", rows)
    # native fractional RZZ on heron-14q (CZ + RZZ device): PTM vs DM on a parametrized RZZ circuit
    hh = hw(HERON)
    for tw in (0, 1):
        ch = Compiler(hh, pauli_twirl_2q=tw)
        cz = Circuit(4, 3).h(0).h(1).h(2).h(3).rzz(0, 1, param(0)).rzz(1, 2, param(1)).rzz(2, 3, param(2)).ry(1, 0.4)
        oz = [Observable([(1 << q, 0, 1.0) for q in range(4)] + [(0, 0b0110, 0.5)])]
        thz = [0.37, -0.81, 1.23]
        vp, _ = raw_eval(NoisySim(hh, ch, method=_abi.HYQ_SIM_PTM_PAULI, cp_policy=_abi.HYQ_CP_STRICT), cz, thz, oz)
        vd, _ = raw_eval(NoisySim(hh, ch, method=_abi.HYQ_SIM_DENSITY_MAT, cp_policy=_abi.HYQ_CP_STRICT), cz, thz, oz)
        vi, _ = raw_eval(RefStatevector(1), cz, thz, oz)
        check(abs(vp[0] - vd[0]) <= 1e-9, "heron-14q native RZZ twirl %d: PTM %.12f == DM %.12f (noiseless %.6f)"
              % (tw, vp[0], vd[0], vi[0]))

    # ReadoutFix with the compiled layout: logical l reads physical layout[l]
    h = hw(OURENSE)
    comp = Compiler(h, pauli_twirl_2q=0)
    nq = 4  # star circuit: routing on Ourense's T topology moves logical qubits (non-identity layout)
    body = Circuit(nq, 0).x(0).x(2).x(3).cx(3, 0).cx(3, 1).cx(3, 2)
    nat = POINTER(_abi.HyqNative)()
    rc = lib.hyq_compiler_run(comp.handle, body.ptr, None, 1, 0, byref(nat))
    check(rc == 0, "hyq_compiler_run on the readout probe circuit (rc %d)" % rc)
    lay = [nat.contents.layout[i] for i in range(nq)]
    check(lay != list(range(nq)), "readout probe routes to a non-identity layout %s" % lay)
    ru = [h.struct.ro_u[lay[i]] for i in range(nq)]
    rd = [h.struct.ro_d[lay[i]] for i in range(nq)]
    d0 = hw_dict(OURENSE)
    d0["ro_u"] = [0.0] * len(d0["ro_u"]); d0["ro_d"] = [0.0] * len(d0["ro_d"])
    h0 = Hardware(d0, "ourense with ro_u = ro_d = 0")
    comp0 = Compiler(h0, pauli_twirl_2q=0)
    obs = [Observable([(0, 1 << q, 1.0)]) for q in range(nq)]
    ns = NoisySim(h, comp, method=_abi.HYQ_SIM_DENSITY_MAT, cp_policy=_abi.HYQ_CP_CLIP_AER, seed=3)
    ref, _ = raw_eval(NoisySim(h0, comp0, method=_abi.HYQ_SIM_DENSITY_MAT, cp_policy=_abi.HYQ_CP_CLIP_AER), body, [], obs)
    raw, _ = raw_eval(ns, body, [], obs)
    fix, ff = raw_eval(ReadoutFix(ns, ru, rd, nq), body, [], obs)
    bad, _ = raw_eval(ReadoutFix(ns, ru[::-1], rd[::-1], nq), body, [], obs)
    sh_raw, _ = raw_eval(ns, body, [], obs, shots=200000)
    sh_fix, sff = raw_eval(ReadoutFix(ns, ru, rd, nq), body, [], obs, shots=200000)
    rows = [["readout-free reference", " ".join("%.5f" % v for v in ref), "-"],
            ["raw (readout error on)", " ".join("%.5f" % v for v in raw), "%.2e" % max(abs(a - b) for a, b in zip(raw, ref))],
            ["ReadoutFix(layout %s)" % lay, " ".join("%.5f" % v for v in fix), "%.2e" % max(abs(a - b) for a, b in zip(fix, ref))],
            ["ReadoutFix(reversed layout)", " ".join("%.5f" % v for v in bad), "%.2e" % max(abs(a - b) for a, b in zip(bad, ref))],
            ["raw 200k shots", " ".join("%.5f" % v for v in sh_raw), "%.2e" % max(abs(a - b) for a, b in zip(sh_raw, ref))],
            ["ReadoutFix 200k shots", " ".join("%.5f" % v for v in sh_fix), "%.2e" % max(abs(a - b) for a, b in zip(sh_fix, ref))]]
    table("A2.1-readout", "ourense 4Q star probe | <Z_0> .. <Z_3> | max dev from readout-free", rows)
    df = max(abs(a - b) for a, b in zip(fix, ref))
    check(df <= 1e-9, "ReadoutFix with compiled layout recovers the readout-free <Z_q> (max dev %.2e; raw %.2e)"
          % (df, max(abs(a - b) for a, b in zip(raw, ref))))
    check(max(abs(a - b) for a, b in zip(bad, ref)) > 100 * max(df, 1e-12),
          "a reversed layout mapping does not recover it (dev %.2e)" % max(abs(a - b) for a, b in zip(bad, ref)))
    check(bool(ff & _abi.HYQ_FLAG_MITIGATED) and bool(sff & _abi.HYQ_FLAG_MITIGATED), "ReadoutFix sets MITIGATED")
    check(max(abs(a - b) for a, b in zip(sh_fix, ref)) <= 5 * math.sqrt(1.0 / 200000) / 0.96,
          "ReadoutFix on 200k shots within 5 sigma of the readout-free value")

    # Record / Replay bitwise resume on a noisy, shot-based 4Q VQE (ourense, CLIP_AER)
    n = 4
    terms = [(0, 0b0011, 1.0), (0, 0b0110, 1.0), (0, 0b1100, 1.0)] + [(1 << q, 0, 0.7) for q in range(n)]

    def vqe():
        c = Circuit(n, 2 * n)
        for l in range(2):
            for q in range(n):
                c.ry(q, param(l * n + q))
            for q in range(n - 1):
                c.cx(q, q + 1)
        return VQE(c, Observable(terms), SPSA([0.1] * (2 * n), max_evals=60, seed=2), shots_per_group=500,
                   group_commuting=1, seed=7)

    comp1 = Compiler(h, pauli_twirl_2q=1)
    with tempfile.TemporaryDirectory() as td:
        log = os.path.join(td, "vqe.log")
        live = NoisySim(h, comp1, method=_abi.HYQ_SIM_PTM_PAULI, cp_policy=_abi.HYQ_CP_CLIP_AER, seed=21)
        rec = Record(live, log)
        full = run(vqe(), rec)
        rec.close()
        rep = run(vqe(), Replay(log))  # no fallback: every request must come from the log
        same = rep.values == full.values and rep.flags == full.flags and rep.cost.shots == full.cost.shots
        check(same, "Replay(log) without fallback reproduces the recorded noisy VQE bitwise (E %.17g)" % full.values[0])
        # crash mid-run: a budget stops a recording after a third of the circuits
        crash = os.path.join(td, "crash.log")
        live2 = NoisySim(h, comp1, method=_abi.HYQ_SIM_PTM_PAULI, cp_policy=_abi.HYQ_CP_CLIP_AER, seed=21)
        rec2 = Record(live2, crash)
        rcb = None
        try:
            run(vqe(), rec2, budget={"max_circuits": full.cost.circuits // 3})
        except HyqError as e:
            rcb = e.rc
        rec2.close()
        check(rcb == _abi.HYQ_E_BUDGET, "budget stop mid-run -> HYQ_E_BUDGET (%s)" % rcb)
        live3 = NoisySim(h, comp1, method=_abi.HYQ_SIM_PTM_PAULI, cp_policy=_abi.HYQ_CP_CLIP_AER, seed=21)
        rec3 = Record(Replay(crash, fallback=live3), crash + ".part")
        res = run(vqe(), rec3)
        rec3.close()
        promoted = promote_log(crash + ".part", crash)
        resumed = res.values == full.values and res.cost.shots == full.cost.shots
        check(resumed and promoted, "resume = Record(Replay(crash, fallback=live), part) + promote_log: bitwise equal to the"
                                    " uninterrupted run (promoted %s)" % promoted)
        rep2 = run(vqe(), Replay(crash))
        check(rep2.values == full.values, "promoted log now replays the whole run with no fallback")
        arm("A2.1", "record-replay-vqe-ourense", full, replay_bitwise=same, resume_bitwise=resumed)


# ================================================================== A2.2 Ourense SWAP classifier
def a2_ourense() -> None:
    print("\nA2.2 ibmq-ourense-2019-09-29 5Q SWAP_CLASSIFIER: CP_STRICT, CLIP_AER, ZNE, over-rotation, equal-shot arm")
    h = hw(OURENSE)
    ex = run(swap_alg(), RefStatevector(1))
    comp = Compiler(h, pauli_twirl_2q=1)
    rc = None
    try:
        run(swap_alg(), NoisySim(h, comp, method=_abi.HYQ_SIM_PTM_PAULI, cp_policy=_abi.HYQ_CP_STRICT))
    except HyqError as e:
        rc = e.rc
    check(rc == _abi.HYQ_E_CALIBRATION, "ourense CP_STRICT -> HYQ_E_CALIBRATION (-7) (got %s)" % rc)
    rows = []
    res = {}
    for tw in (0, 1):
        for orot in (0.0, 0.10):
            cmp_ = Compiler(h, pauli_twirl_2q=tw)
            kw = dict(overrot_axis=_abi.HYQ_OVERROT_XY, overrot_angle_rad=orot) if orot else {}
            ns = NoisySim(h, cmp_, method=_abi.HYQ_SIM_PTM_PAULI, cp_policy=_abi.HYQ_CP_CLIP_AER, **kw)
            r = run(swap_alg(), ns)
            z = run(swap_alg(), ZNE(ns, (1, 3, 5), _abi.HYQ_ZNE_EXPONENTIAL))
            tag = "tw%d-orot%.2f" % (tw, orot)
            res[tag] = (contrast(r.values, ex.values), contrast(z.values, ex.values))
            arm("A2.2", "swap-raw-" + tag, r, contrast=res[tag][0], accuracy=cl.accuracy(r.values, SWAP_TRUTH))
            arm("A2.2", "swap-zneEXP135-" + tag, z, contrast=res[tag][1], accuracy=cl.accuracy(z.values, SWAP_TRUTH))
            rows.append([tw, "%.2f" % orot, "%.4f" % res[tag][0], "%.4f" % res[tag][1], "%.2f" % cl.accuracy(r.values, SWAP_TRUTH),
                         "%.2f" % cl.accuracy(z.values, SWAP_TRUTH), cost_s(r), cost_s(z)])
    table("A2.2-analytic", "pauli_twirl_2q | XY over-rotation (rad) | contrast a raw | a ZNE EXP(1,3,5) | acc raw | acc ZNE |"
          " cost raw | cost ZNE", rows)
    for tag, (a_raw, a_z) in res.items():
        check(abs(a_z - 1.0) < abs(a_raw - 1.0), "%s: ZNE EXP(1,3,5) moves the contrast toward 1 (%.4f -> %.4f)"
              % (tag, a_raw, a_z))
    check(abs(res["tw1-orot0.10"][1] - 1.0) <= 0.05, "over-rotation 0.10: twirled ZNE contrast %.4f within 0.05 of 1"
          " (untwirled ZNE %.4f: coherent error is not an exponential decay)" % (res["tw1-orot0.10"][1],
                                                                                res["tw0-orot0.10"][1]))
    # equal total shots: 30000 unmitigated vs 15000 per fold x folds (1, 3), LINEAR -> predicted variance x (9+1)/4 x 2 = 5
    ns = NoisySim(h, comp, method=_abi.HYQ_SIM_PTM_PAULI, cp_policy=_abi.HYQ_CP_CLIP_AER, seed=1)
    rows = []
    raw = run(swap_alg(30000), ns)
    arm("A2.2", "swap-30000-unmitigated", raw, contrast=contrast(raw.values, ex.values))
    rows.append(["unmitigated 30000/entry", "%.4f" % contrast(raw.values, ex.values), "%.5f" % raw.error, "1.000", cost_s(raw)])
    for kind, kn in ((_abi.HYQ_ZNE_LINEAR, "LINEAR"), (_abi.HYQ_ZNE_EXPONENTIAL, "EXPONENTIAL")):
        z = run(swap_alg(15000), ZNE(ns, (1, 3), kind))
        an = run(swap_alg(), ZNE(ns, (1, 3), kind))
        vr = (z.error / raw.error) ** 2
        arm("A2.2", "swap-15000x2-zne%s" % kn, z, contrast=contrast(z.values, ex.values), variance_ratio=vr,
            analytic_contrast=contrast(an.values, ex.values))
        rows.append(["ZNE %s (1,3) 15000/fold" % kn, "%.4f (analytic %.4f)" % (contrast(z.values, ex.values),
                                                                             contrast(an.values, ex.values)),
                     "%.5f" % z.error, "%.3f" % vr, cost_s(z)])
        check(z.cost.shots == raw.cost.shots and z.qpu_equivalent and raw.qpu_equivalent,
              "ZNE %s equal-shot arm: %d shots == unmitigated %d, both QPU-equivalent" % (kn, z.cost.shots, raw.cost.shots))
        if kind == _abi.HYQ_ZNE_LINEAR:
            check(4.0 <= vr <= 6.0, "LINEAR (1,3) variance inflation %.3f ~ predicted 5.0" % vr)
    rs, zs = [], []
    for s in range(1, 25):
        nss = NoisySim(h, comp, method=_abi.HYQ_SIM_PTM_PAULI, cp_policy=_abi.HYQ_CP_CLIP_AER, seed=s)
        rs.append(contrast(run(swap_alg(30000), nss).values, ex.values))
        zs.append(contrast(run(swap_alg(15000), ZNE(nss, (1, 3), _abi.HYQ_ZNE_LINEAR)).values, ex.values))
    emp = statistics.variance(zs) / statistics.variance(rs)
    rows.append(["empirical over 24 backend seeds (LINEAR)", "raw mean %.4f / ZNE mean %.4f" % (statistics.mean(rs),
                                                                                          statistics.mean(zs)),
                 "sd %.5f / %.5f" % (statistics.stdev(rs), statistics.stdev(zs)), "%.2f" % emp, "-"])
    table("A2.2-equal-shots", "arm (total shots per entry 30000) | contrast a | std-error | variance ratio vs raw | cost",
          rows)
    check(2.0 <= emp <= 10.0, "empirical LINEAR variance ratio over 24 seeds %.2f consistent with 5.0" % emp)


# ================================================================== A2.3 eagle / heron
def a2_devices() -> None:
    print("\nA2.3 synthetic-eagle-14q (ECR) / synthetic-heron-14q (CZ, RZZ): CP_STRICT, noisy 10Q VQE, 6Q DM spot check")
    n, L = 10, 2
    terms = [(0, (1 << q) | (1 << (q + 1)), 1.0) for q in range(n - 1)] + [(1 << q, 0, 0.8) for q in range(n)]
    E0 = cl.lanczos_lowest(lambda v: cl.pauli_apply(terms, n, v), [complex(1.0 + 0.01 * i) for i in range(1 << n)], 60)

    def ansatz():
        c, ops, p = Circuit(n, n * L), [], 0
        for _ in range(L):
            for q in range(n):
                c.ry(q, param(p)); ops.append(("RY", (q,), p)); p += 1
            for q in range(n - 1):
                c.cz(q, q + 1); ops.append(("CZ", (q, q + 1), None))
        return c, ops

    def exact_e(th, ops):
        return cl.expectation(terms, n, cl.simulate([(g, qs, (th[a],) if a is not None else ()) for g, qs, a in ops], n))

    R = cl.rng(5)
    x0 = [R.uniform(-0.5, 0.5) for _ in range(n * L)]
    H = Observable(terms)
    rows = []
    for name in (EAGLE, HERON):
        h = hw(name)
        comp = Compiler(h, pauli_twirl_2q=1)
        ns = NoisySim(h, comp, method=_abi.HYQ_SIM_PTM_PAULI, cp_policy=_abi.HYQ_CP_STRICT)
        c, ops = ansatz()
        t0 = time.perf_counter()
        r = run(VQE(c, H, COBYLA(x0, max_evals=400, rhobeg=0.6), shots_per_group=0, group_commuting=1, seed=3), ns)
        tv = time.perf_counter() - t0
        th = r.values[1:]
        u = run(VQE(c, H, CMAES(x0, max_evals=400, sigma0=1e-12, tol=0.0, seed=1), shots_per_group=0, group_commuting=1,
                    seed=3), ns)
        e_raw, _ = raw_eval(ns, c, th, [H])
        e_zne, zf = raw_eval(ZNE(ns, (1, 3, 5), _abi.HYQ_ZNE_EXPONENTIAL), c, th, [H])
        e_ex = exact_e(th, ops)
        arm("A2.3", "vqe10-%s" % name, r, E0=E0, E_exact_theta=e_ex, E_zne=e_zne[0], seconds=tv)
        arm("A2.3", "vqe10-untrained-%s" % name, u, E0=E0)
        rows.append([name, "%.4f" % r.values[0], "%.4f" % u.values[0], "%.4f" % e_zne[0], "%.4f" % e_ex, "%.4f" % E0,
                     r.cost.circuits, r.cost.two_qubit_gates, "|".join(r.flag_names), "%.1f s" % tv])
        check(abs(e_raw[0] - r.values[0]) <= 1e-9, "%s: re-evaluated noisy <H>(theta*) == VQE best (%.6f)" % (name, e_raw[0]))
        check(r.values[0] < u.values[0] - 1.0, "%s: trained noisy E %.4f below the untrained control %.4f at equal evals"
              % (name, r.values[0], u.values[0]))
        check(abs(e_zne[0] - e_ex) < abs(e_raw[0] - e_ex) and bool(zf & _abi.HYQ_FLAG_MITIGATED),
              "%s: ZNE EXP(1,3,5) %.4f closer to noiseless <H>(theta*) %.4f than raw %.4f" % (name, e_zne[0], e_ex, e_raw[0]))
        # <= 11-qubit DENSITY_MAT spot check
        c6 = Circuit(6, 6)
        for q in range(6):
            c6.ry(q, param(q))
        for q in range(5):
            c6.cz(q, q + 1)
        H6 = Observable([(0, (1 << q) | (1 << (q + 1)), 1.0) for q in range(5)] + [(1 << q, 0, 0.8) for q in range(6)])
        th6 = [0.4 + 0.1 * q for q in range(6)]
        vp, _ = raw_eval(ns, c6, th6, [H6])
        vd, _ = raw_eval(NoisySim(h, comp, method=_abi.HYQ_SIM_DENSITY_MAT, cp_policy=_abi.HYQ_CP_STRICT), c6, th6, [H6])
        check(abs(vp[0] - vd[0]) <= 1e-9, "%s 6Q: PTM_PAULI %.12f == DENSITY_MAT %.12f" % (name, vp[0], vd[0]))
    table("A2.3", "config | noisy VQE E | untrained control | ZNE EXP(1,3,5) at theta* | noiseless <H>(theta*) | E0 |"
          " circuits | 2q gates | flags | wall", rows)


# ================================================================== A2.4 fold scaling
HOT = 15  # hot theta-rebind evaluations per fold (brief: >= 5)


def a2_fold() -> None:
    print("\nA2.4 PTM_PAULI fold scaling (heron-14q, cache_block_qubits 6, shots 0, twirl 1, twirl_samples 0)")
    h = hw(HERON)
    comp = Compiler(h, pauli_twirl_2q=1)
    res, rows = {}, []
    for nq, fuse in ((10, 1), (12, 1), (10, 0)):
        ns = NoisySim(h, comp, method=_abi.HYQ_SIM_PTM_PAULI, cp_policy=_abi.HYQ_CP_STRICT, fuse_superops=fuse,
                      cache_block_qubits=6, twirl_samples=0)
        c = Circuit(nq, 2 * nq)
        p = 0
        for _ in range(2):
            for q in range(nq):
                c.ry(q, param(p)); p += 1
            for q in range(nq - 1):
                c.cz(q, q + 1)
        obs = [Observable([(0, 1 << q, 1.0 / nq) for q in range(nq)])]
        for fold in (1, 3, 5):
            raw_eval(ns, c, [0.1] * (2 * nq), obs, fold=fold)  # one warm-up per fold (compile + cache)
        # folds interleaved round by round, so OpenMP / thermal drift hits every fold alike (sequential blocks of 7
        # measured t5/t1 = 1.634 once on laptop-01 from 10 ms-scale scheduling jitter; standalone reruns gave 0.99-1.15)
        ts = {1: [], 3: [], 5: []}
        for k in range(HOT):
            th = [0.1 + 0.01 * (k + 1) * (j % 3) for j in range(2 * nq)]  # hot theta rebind
            for fold in (1, 3, 5):
                t0 = time.perf_counter()
                raw_eval(ns, c, th, obs, fold=fold)
                ts[fold].append(time.perf_counter() - t0)
        med = {f: statistics.median(v) for f, v in ts.items()}
        res[(nq, fuse)] = med
        rows.append([nq, fuse, "%.4f" % med[1], "%.4f" % med[3], "%.4f" % med[5], "%.3f" % (med[5] / med[1])])
    table("A2.4", "qubits | fuse_superops | t fold 1 (s) | t fold 3 | t fold 5 | t5/t1 (median of %d interleaved hot)"
          % HOT, rows)
    for nq in (10, 12):
        rr = res[(nq, 1)][5] / res[(nq, 1)][1]
        check(rr <= 1.55, "%dQ fused t5/t1 %.3f <= 1.55" % (nq, rr))
    ru = res[(10, 0)][5] / res[(10, 0)][1]
    check(ru >= 2.5, "10Q unfused reference t5/t1 %.3f >= 2.5 (folding is real work without fusion)" % ru)


def main() -> int:
    t0 = time.time()
    host = socket.gethostname().split(".")[0]
    print("hyq r012 acceptance on %s (%s %s, Python %s)" % (host, platform.system(), platform.machine(),
                                                         platform.python_version()))
    gates = [a1_vqe, a1_vqls, a1_skqd, a1_rtqkls, a1_hhl, a1_qkernel, a2_crosscheck, a2_ourense, a2_devices, a2_fold]
    only = os.environ.get("HYQ_ACCEPT_ONLY")
    for g in gates:
        if only and only not in g.__name__:
            continue
        try:
            g()
        except Exception as e:  # a crashing gate is a failing gate, never a silent skip
            check(False, "%s raised %s: %s" % (g.__name__, type(e).__name__, e))
    bad = [a for a in ARMS if not (a["a4_json_roundtrip"] and a["a4_honesty"])]
    check(not bad, "A4: %d arms emit valid Report.to_json() with honest flags / qpu_equivalent / sizes / cost"
          % len(ARMS))
    out = Path(os.environ.get("HYQ_ACCEPT_OUT", str(ROOT / "build" / ("acceptance-%s.json" % host))))
    out.parent.mkdir(parents=True, exist_ok=True)
    with open(out, "w", encoding="utf-8") as fh:
        json.dump({"host": host, "python": platform.python_version(), "seconds": time.time() - t0, "pass": len(PASS),
                   "fail": FAIL, "tables": TABLES, "arms": ARMS}, fh, indent=1,
                  allow_nan=False)
    print("\nacceptance: %d passed, %d failed in %.1f s (%d arms) -> %s" % (len(PASS), len(FAIL), time.time() - t0,
                                                                          len(ARMS), os.path.relpath(out, ROOT)))
    for f in FAIL:
        print("FAILED: " + f)
    return 1 if FAIL else 0


if __name__ == "__main__":
    sys.exit(main())
