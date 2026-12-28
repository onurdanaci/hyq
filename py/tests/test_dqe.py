"""r026b: Dissipative Quantum Eigensolver (r026a include/hyq/dqe.h) from Python, stdlib only.
Run: PYTHONPATH=py HYQ_LIB=build/libhyq.<so|dylib> python3 py/tests/test_dqe.py

This is also the committed engine tier of the r026a kill gates (the alg/ boundary forbids sim.h in C tests):
  * gate_layout: HAVE_DQE_SYMBOLS, 128 / 88 B option structs, header defaults read back through ctypes.
  * gate_parity (C == Py): Mode A (ERF / GAUSSIAN x FIRST / STRANG x PROGRESSIVE / BATCH_ALL / FINAL_ONLY, jumps on /
    off) and Mode B (CYCLE_SUPPORT / FIRST_QUBIT, weight_proportional, cooling_decay): C hyq_run == the Python
    hyq_run mirror bitwise; every checkpoint circuit's content id == the standalone builder's; dqe_eval_round of
    every checkpoint == the history bitwise; G2 (pool {Y0, Z1}) and G3 J1-J2 (tau 2) reproduce the r026a C values.
  * gate_engines (G5): NATIVE_SV / PTM_PAULI / SUPEROP_2N / DENSITY_MAT == RefStatevector <= 1e-11 (Mode A N 8,
    Mode B random n = 1..3 incl. step-resolved expectations); CUDA SV / PTM / SO == CPU <= 1e-11 when present.
  * gate_wide_modeb (G3 Mode B beyond the 16-qubit oracle): frustrated triangle precools >= 70% at S = 20 (N 23);
    frustration-free 4Q ferro Ising reaches E0 to 1e-3 (N 18).
  * gate_noisy (G5): Ourense calibration through the real compiler: the exact noisy channel cools well below E_init
    and stays above E0; TRAJECTORIES within 4 sigma; ZNE(1,3,5) and ReadoutFix(n_sys) compose with FLAG_MITIGATED;
    ReadoutFix(n_sys) refuses measure_ancilla_jumps (the jump observable sits on ancilla N-1, outside n_sys: why
    dqe.h makes 0 the default); GPU noisy == CPU.
  * gate_tools: CircuitTap captures the DQE requests; hyq.draw text / svg of a 1-step DQELocal; QSE on the cooled
    circuit (identity excitation) returns E_final; the py/hyq/providers offline mock cloud adapter runs both modes
    within 4.5 sigma of exact (energies and jump rates).
  * gate_validation: Trap #47 / #38 option parsing, enums, Trap #48 init angles, C-side E_ARG / E_NUMERIC / E_BUDGET,
    closed handles.
"""
from __future__ import annotations

import math
import random
import sys
import time
from pathlib import Path

import hyq
from hyq import HyqError, NoiselessSim, Observable, RefStatevector
from hyq import _abi
from hyq import dqe as hd

ROOT = Path(__file__).resolve().parents[2]
OURENSE = ROOT / "hardware_configs" / "ibmq-ourense-2019-09-29"
CHECKS = FAILS = 0
RNG = random.Random(0x026B)


def check(ok: bool, msg: str) -> None:
    global CHECKS, FAILS
    CHECKS += 1
    if not ok:
        FAILS += 1
        print("  FAIL: " + msg)


def note(msg: str) -> None:
    print("  note: " + msg)


def raises(excs, fn, *a, **kw):
    try:
        fn(*a, **kw)
    except excs as e:
        return e
    except Exception as e:  # wrong exception type
        return ("wrong", e)
    return None


def rc_of(e) -> int:
    return e.rc if isinstance(e, HyqError) else 0


# ------------------------------------------------------------------ models
G2_H = Observable([(0, 3, 1.0), (1, 0, 0.7), (2, 0, 0.7), (0, 1, 0.2)])          # Z0Z1 + 0.7 X0 + 0.7 X1 + 0.2 Z0
G2_POOL = [Observable([(1, 1, 1.0)]), Observable([(0, 2, 1.0)])]                 # {Y0, Z1}


def heis(n, edges, ax, ay, az, hz):
    t = []
    for i, j, J in edges:
        m = (1 << i) | (1 << j)
        t += [(m, 0, J * ax), (m, m, J * ay), (0, m, J * az)]
    if hz:
        t += [(0, 1 << q, hz) for q in range(n)]
    return Observable(t)


TRI = heis(3, [(0, 1, 1), (1, 2, 1), (0, 2, 1)], 0.5, 0.5, 0.4, 0.2)
J1J2 = heis(4, [(0, 1, .5), (1, 2, .5), (2, 3, .5), (0, 2, .25), (1, 3, .25)], 1, 1, 1, 0)


def jacobi_top(M):
    """real-symmetric Jacobi: (eigenvalues ascending, eigenvector of the largest)"""
    n = len(M)
    A = [row[:] for row in M]
    V = [[float(i == j) for j in range(n)] for i in range(n)]
    for _ in range(100):
        off = sum(A[p][q] ** 2 for p in range(n) for q in range(p + 1, n))
        if off < 1e-30:
            break
        for p in range(n):
            for q in range(p + 1, n):
                if abs(A[p][q]) < 1e-300:
                    continue
                th = (A[q][q] - A[p][p]) / (2 * A[p][q])
                t = (1.0 if th >= 0 else -1.0) / (abs(th) + math.sqrt(th * th + 1))
                c = 1 / math.sqrt(t * t + 1)
                s = t * c
                for k in range(n):
                    akp, akq = A[k][p], A[k][q]
                    A[k][p], A[k][q] = c * akp - s * akq, s * akp + c * akq
                for k in range(n):
                    apk, aqk = A[p][k], A[q][k]
                    A[p][k], A[q][k] = c * apk - s * aqk, s * apk + c * aqk
                for k in range(n):
                    vkp, vkq = V[k][p], V[k][q]
                    V[k][p], V[k][q] = c * vkp - s * vkq, s * vkp + c * vkq
    w = [A[i][i] for i in range(n)]
    top = max(range(n), key=lambda i: w[i])
    return sorted(w), [V[k][top] for k in range(n)]


def g2_prep():
    # dense real H for Z0Z1 + 0.7 X0 + 0.7 X1 + 0.2 Z0 (bit q of the index = qubit q)
    M = [[0.0] * 4 for _ in range(4)]
    for b in range(4):
        z0, z1 = 1 - 2 * (b & 1), 1 - 2 * ((b >> 1) & 1)
        M[b][b] += z0 * z1 + 0.2 * z0
        M[b ^ 1][b] += 0.7
        M[b ^ 2][b] += 0.7
    w, v = jacobi_top(M)
    return w, hyq.prep_amplitudes(v)


def bits(n, mask):
    return hyq.prep_bitstring(n, mask)


# ------------------------------------------------------------------ gates
def gate_layout():
    import ctypes
    check(hd.HAVE_DQE_SYMBOLS, "DQE symbols present")
    check(ctypes.sizeof(hd.HyqDqeLindbladOptions) == 128 and ctypes.sizeof(hd.HyqDqeLocalOptions) == 88,
          "option sizes %d / %d" % (ctypes.sizeof(hd.HyqDqeLindbladOptions), ctypes.sizeof(hd.HyqDqeLocalOptions)))
    o = hd.HyqDqeLindbladOptions()
    hd.lib.hyq_dqe_lindblad_options_init(ctypes.byref(o))
    check((o.struct_size, o.rounds, o.filter_kind, o.split_order, o.trotter_order, o.coherent_drift, o.eval_schedule,
           o.group_commuting, o.fold, o.stall_rounds, o.measure_ancilla_jumps, o.tau, o.seed)
          == (128, 4, 1, 2, 2, 1, 1, 1, 1, 2, 0, 1.0, 1), "Lindblad defaults")
    l = hd.HyqDqeLocalOptions()
    hd.lib.hyq_dqe_local_options_init(ctypes.byref(l))
    check((l.struct_size, l.sweeps, l.max_steps, l.kick_kind, l.weight_proportional, l.sort_by_weight, l.strength, l.seed)
          == (88, 2, 0, 1, 1, 1, 0.5, 1), "Local defaults")
    check(all(hasattr(hyq, s) for s in ("DQELindblad", "DQELocal", "dqe_eval_round", "dqe_lindblad_circuit",
                                         "dqe_local_circuit")), "re-exported from hyq")


def _parity_one(tag, make, build):
    """make() -> fresh alg; build(k) -> standalone circuit for checkpoint k (or None)"""
    ref = RefStatevector(5)
    a, b = make(), make()
    ra = hyq.run(a, ref)
    rb = hyq.run_python_loop(b, ref)
    ha, hb = a.history(), b.history()
    ok = ha == hb and ra.values == rb.values and ra.error == rb.error and ra.flags == rb.flags
    check(ok, "%s: C hyq_run == Python loop bitwise" % tag)
    ids = evals = True
    for i, (anc, E, V, J) in enumerate(ha):
        k = i if len(ha) > 1 else -1  # FINAL_ONLY: one point at the final checkpoint
        c = a.circuit(k) if k >= 0 else a.circuit()
        if build is not None and len(ha) > 1:
            s = build(i)
            ids &= s.id == c.id and s.nqubits == c.nqubits
        nsys = c.nqubits - anc
        v = hyq.dqe_eval_round(c, nsys, a._pins[2], ref, measure_last_ancilla=J >= 0.0)
        evals &= v["energy"] == E and (J < 0.0 or v["anc_jump_rate"] == J)
    check(ids, "%s: checkpoint circuits == standalone builder (content id)" % tag)
    check(evals, "%s: dqe_eval_round of each checkpoint == history bitwise" % tag)
    return ha


def gate_parity():
    w, prep = g2_prep()
    check(abs(w[3] - 1.764907) < 1e-5 and abs(w[0] + 1.764907) < 1e-5, "G2 spectrum %s" % w)
    nconf = 0
    for filt in ("erf", "gaussian"):
        for split in ("first", "strang"):
            for sched in ("progressive", "batch_all", "final_only"):
                for jumps in (False, True):
                    kw = dict(rounds=3, measure_ancilla_jumps=jumps, quad_order=6)
                    if filt == "gaussian":
                        kw.update(spec_bound=2.0, filter_sigma=0.5)
                    h = _parity_one("A %s/%s/%s/j%d" % (filt, split, sched, jumps),
                                    lambda: hyq.DQELindblad(2, G2_H, init_circuit=prep, couplings=G2_POOL, filter=filt,
                                                            split=split, eval_schedule=sched, **kw),
                                    lambda k: hyq.dqe_lindblad_circuit(2, G2_H, k, init_circuit=prep, couplings=G2_POOL,
                                                                       filter=filt, split=split, **kw))
                    nconf += 1
                    check(len(h) == (1 if sched == "final_only" else 4), "history length %d" % len(h))
    for kick in ("cycle_support", "first_qubit"):
        for wp in (True, False):
            for decay in (0.0, 0.7):
                kw = dict(sweeps=2, weight_proportional=wp, cooling_decay=decay, measure_ancilla_jumps=True)
                _parity_one("B %s/wp%d/decay%.1f" % (kick, wp, decay),
                            lambda: hyq.DQELocal(3, TRI, init_circuit=bits(3, 0), kick=kick, max_steps=10,
                                                 **{k: v for k, v in kw.items() if k != "sweeps"}),
                            None)
                nconf += 1
    note("C == Py parity: %d configurations (Mode A 24, Mode B 8)" % nconf)
    # r026a C values (alg/tests/test_dqe.c notes)
    a = hyq.DQELindblad(2, G2_H, init_circuit=prep, couplings=G2_POOL, rounds=6)
    E = hyq.run(a, RefStatevector(1)).values[0]
    check(abs(E + 1.6090) < 6e-5 and a.history()[0][1] > 1.7649, "G2 E6 %.6f (C: -1.6090)" % E)
    b = hyq.DQELindblad(4, J1J2, init_circuit=bits(4, 0xA), rounds=6, tau=2.0)
    E = hyq.run(b, RefStatevector(1)).values[0]
    check(abs(E + 2.5077) < 6e-5 and abs(b.history()[0][1] + 1.0) < 1e-12, "G3 J1-J2 E6 %.6f (C: -2.5077)" % E)
    note("G2 E6 %.6f, J1-J2 E6 %.6f via Python == r026a C" % (a.history()[-1][1], E))


def _engines():
    return [("NATIVE_SV", _abi.HYQ_SIM_NATIVE_SV), ("PTM_PAULI", _abi.HYQ_SIM_PTM_PAULI),
            ("SUPEROP_2N", _abi.HYQ_SIM_SUPEROP_2N), ("DENSITY_MAT", _abi.HYQ_SIM_DENSITY_MAT)]


def _hist(alg, backend):
    hyq.run(alg, backend)
    return [h[1] for h in alg.history()], [h[3] for h in alg.history()]


def gate_engines():
    w, prep = g2_prep()

    def mk_a():
        return hyq.DQELindblad(2, G2_H, init_circuit=prep, couplings=G2_POOL, rounds=6, measure_ancilla_jumps=True)

    def mk_b():
        return hyq.DQELocal(2, G2_H, max_steps=6, measure_ancilla_jumps=True)

    refA, refAJ = _hist(mk_a(), RefStatevector(1))
    refB, refBJ = _hist(mk_b(), RefStatevector(1))
    # Mode B random H, step-resolved expectations of every system Pauli (G1 engine part)
    cases = []
    for n in (1, 2, 3):
        for _ in range(2):
            terms = []
            while len(terms) < 4:
                x, z = RNG.randrange(1 << n), RNG.randrange(1 << n)
                if x | z:
                    terms.append((x, z, RNG.uniform(-1, 1)))
            H = Observable(terms)
            allp = [(x, z) for x in range(1 << n) for z in range(1 << n) if x | z]
            probes = [Observable([(x, z, 1.0)]) for x, z in RNG.sample(allp, min(8, len(allp)))]
            cases.append((n, H, probes, [dqe_steps(n, H, s) for s in range(0, 12 - n, 3)]))
    ref = RefStatevector(1)
    refK = [[[hyq.dqe_eval_round(c, n, P, ref)["energy"] for P in probes] for c in circs] for n, H, probes, circs in cases]
    for name, m in _engines():
        with NoiselessSim(m, 0, 7) as be:
            ea, ja = _hist(mk_a(), be)
            eb, jb = _hist(mk_b(), be)
            da = max(abs(x - y) for x, y in zip(ea + ja, refA + refAJ))
            db = max(abs(x - y) for x, y in zip(eb + jb, refB + refBJ))
            dk = 0.0
            for (n, H, probes, circs), rk in zip(cases, refK):
                for c, rr in zip(circs, rk):
                    for P, r0 in zip(probes, rr):
                        dk = max(dk, abs(hyq.dqe_eval_round(c, n, P, be)["energy"] - r0))
        check(len(ea) == len(refA) and da <= 1e-11, "%s Mode A parity %.2e" % (name, da))
        check(len(eb) == len(refB) and db <= 1e-11, "%s Mode B parity %.2e" % (name, db))
        check(dk <= 1e-11, "%s Mode B random-H Pauli expectations %.2e" % (name, dk))
        note("G5 %-11s Mode A (N 8, 7 ckpts, E + jump) %.1e | Mode B %.1e | random-H Pauli probes %.1e" % (name, da, db, dk))
    if not hyq.gpu_available():
        note("no CUDA device: GPU parity skipped on this host")
        return
    for name, m in _engines()[:3]:
        with NoiselessSim(m, 0, 7) as cpu, hyq.GpuNoiselessSim(m, 0, 7) as gpu:
            ea, ja = _hist(mk_a(), gpu)
            ca, cja = _hist(mk_a(), cpu)
            eb, jb = _hist(mk_b(), gpu)
            cb, cjb = _hist(mk_b(), cpu)
        d = max(abs(x - y) for x, y in zip(ea + ja + eb + jb, ca + cja + cb + cjb))
        check(d <= 1e-11, "GPU %s parity %.2e" % (name, d))
        note("G5 GPU %-11s == CPU: max %.1e (Mode A + Mode B, energies and jump rates)" % (name, d))


def dqe_steps(n, H, s):
    return hyq.dqe_local_circuit(n, H, s, init_circuit=bits(n, (1 << n) - 1), max_steps=12 - n, strength=0.8,
                                 cooling_decay=0.3)


def gate_wide_modeb():
    F4 = Observable([(0, 3, -1.0), (0, 6, -1.0), (0, 12, -1.0)] + [(0, 1 << q, -0.5) for q in range(4)])
    with NoiselessSim(_abi.HYQ_SIM_NATIVE_SV, 0, 3) as sv:
        t0 = time.time()
        a = hyq.DQELocal(3, TRI, max_steps=20)
        hyq.run(a, sv)
        h = a.history()
        pre = (h[0][1] - h[-1][1]) / (h[0][1] + 1.6)
        check(abs(h[0][1] - 1.8) < 1e-9 and pre >= 0.70 and h[-1][0] == 20, "triangle precool %.4f" % pre)
        note("G3 Mode B triangle (defaults, S 20, N 23): %s -> precool %.1f%% (%.1f s)"
             % (" -> ".join("%.4f" % x[1] for x in h), 100 * pre, time.time() - t0))
        b = hyq.DQELocal(4, F4, init_circuit=bits(4, 0x5), strength=1.0, max_steps=14)
        E = hyq.run(b, sv).values[0]
        check(abs(E + 5.0) <= 1e-3, "ferro 4Q E %.9f" % E)
        note("G3 Mode B ferro 4Q (strength 1, S 14, N 18) from |1010>: E %.12f (E0 -5)" % E)


def gate_noisy():
    if not OURENSE.exists():
        check(False, "Ourense calibration missing at %s" % OURENSE)
        return
    hw = hyq.Hardware.from_json(OURENSE)
    w, prep = g2_prep()

    def mk(**kw):
        return hyq.DQELindblad(2, G2_H, couplings=G2_POOL, rounds=3, **kw)

    En = hyq.run(mk(), RefStatevector(1)).values[0]
    with hyq.Compiler(hw) as comp:
        with hyq.NoisySim(hw, comp, seed=9, method=_abi.HYQ_SIM_SUPEROP_2N, cp_policy=_abi.HYQ_CP_CLIP_AER) as dm:
            a = mk()
            Edm = hyq.run(a, dm).values[0]
            E0 = a.history()[0][1]
            check(Edm < E0 - 0.5 and Edm > -1.764907 and Edm > En, "noisy cooling %.4f -> %.4f (noiseless %.4f)" % (E0, Edm, En))
            note("G5 Ourense SUPEROP_2N (G2 pool, R 3, N 5): %s (noiseless final %.4f, E0 -1.7649)"
                 % (" -> ".join("%.4f" % h[1] for h in a.history()), En))
            with hyq.NoisySim(hw, comp, seed=9, method=_abi.HYQ_SIM_TRAJECTORIES, cp_policy=_abi.HYQ_CP_CLIP_AER) as tj:
                r = hyq.run(mk(shots_per_group=4000), tj)
                check(abs(r.values[0] - Edm) <= 4 * r.error and not (r.flags & _abi.HYQ_FLAG_EXACT),
                      "trajectories %.4f +- %.4f vs %.4f" % (r.values[0], r.error, Edm))
                note("G5 Ourense TRAJECTORIES 4000 shots: %.4f +- %.4f vs exact noisy %.4f (%.2f sigma)"
                     % (r.values[0], r.error, Edm, abs(r.values[0] - Edm) / r.error))
            with hyq.ZNE(dm, (1, 3, 5)) as z:
                r = hyq.run(mk(), z)
                check(bool(r.flags & _abi.HYQ_FLAG_MITIGATED) and math.isfinite(r.values[0]), "ZNE run")
                note("G5 Ourense ZNE(1,3,5) Richardson: %.4f (raw %.4f, noiseless %.4f)" % (r.values[0], Edm, En))
            ro_u, ro_d = list(hw.struct.ro_u[:2]), list(hw.struct.ro_d[:2])
            with hyq.ReadoutFix(dm, ro_u, ro_d, 2) as fx:
                r = hyq.run(mk(shots_per_group=20000), fx)
                check(bool(r.flags & _abi.HYQ_FLAG_MITIGATED) and abs(r.values[0] - Edm) <= 4 * r.error,
                      "ReadoutFix(n_sys) %.4f +- %.4f" % (r.values[0], r.error))
                note("G5 Ourense ReadoutFix(n_sys = 2), 20000 shots: %.4f +- %.4f" % (r.values[0], r.error))
                e = raises(HyqError, hyq.run, mk(shots_per_group=1000, measure_ancilla_jumps=True), fx)
                check(isinstance(e, HyqError), "ReadoutFix(n_sys) refuses the bath-bit jump observable (got %r)" % (e,))
                note("ReadoutFix(n_sys) + measure_ancilla_jumps -> HyqError rc %d (dqe.h: default 0 is the ReadoutFix(n_sys)-safe setting)" % rc_of(e))
            if hyq.gpu_available():
                with hyq.GpuNoisySim(hw, comp, seed=9, method=_abi.HYQ_SIM_SUPEROP_2N, cp_policy=_abi.HYQ_CP_CLIP_AER) as g:
                    b = mk()
                    hyq.run(b, g)
                    d = max(abs(x[1] - y[1]) for x, y in zip(a.history(), b.history()))
                    check(d <= 1e-11, "GPU noisy SUPEROP parity %.2e" % d)
                    note("G5 GPU noisy SUPEROP_2N == CPU: %.1e" % d)


def gate_tools():
    with RefStatevector(2) as ref:
        tap = hyq.CircuitTap(ref, max_circuits=8)
        a = hyq.DQELocal(3, TRI, max_steps=12)
        r = hyq.run(a, tap)
        snaps = tap.circuits
        widths = sorted({s.nqubits for s in snaps})
        check(len(snaps) >= 2 and widths == [3, 15], "CircuitTap widths %s" % widths)
        c1 = hyq.dqe_local_circuit(3, TRI, 1)
        txt = c1.draw("text")
        svg = c1.draw("svg")
        check(isinstance(txt, str) and "q3" in txt and isinstance(svg, str) and svg.lstrip().startswith("<"),
              "hyq.draw text / svg of a 1-step DQELocal")
        print("  1-step DQELocal on the triangle (RY; PAULI_ROT(Y_a x P_b); kick):")
        print("\n".join("    " + ln for ln in txt.splitlines()))
        # QSE on the cooled (system + bath) circuit with the identity excitation returns E_final
        c = a.circuit(-1)
        q = hyq.run(hyq.QSE(c, TRI, [Observable([(0, 0, 1.0)])], n_states=1), ref)
        check(abs(q.values[0] - min(h[1] for h in a.history())) <= 1e-10, "QSE(identity) on the cooled circuit")
        tap.close()
    # py/hyq/providers: the offline mock cloud adapter (QWC planner + counts -> moments) runs DQE unchanged
    import hyq.providers as hp
    g = hp.get_provider("mock", sim_backend=RefStatevector(3), mitigation_owner="hyq", sleep_fn=lambda s: None)
    worst = 0.0
    for mk in (lambda **k: hyq.DQELindblad(2, G2_H, couplings=G2_POOL, rounds=2, measure_ancilla_jumps=True, **k),
               lambda **k: hyq.DQELocal(2, G2_H, max_steps=3, measure_ancilla_jumps=True, **k)):
        ex, sh = mk(), mk(shots_per_group=4000)
        hyq.run(ex, RefStatevector(1))
        r = hyq.run(sh, g)
        ok = len(ex.history()) == len(sh.history()) and not (r.flags & _abi.HYQ_FLAG_EXACT)
        for (_, E, _, J), (_, Es, Vs, Js) in zip(ex.history(), sh.history()):
            worst = max(worst, abs(Es - E) / math.sqrt(Vs))
            if J >= 0:
                worst = max(worst, abs(Js - J) / math.sqrt(max(J * (1 - J), 1e-12) / 4000))
        check(ok, "mock provider run shape / flags")
    check(worst <= 4.5, "mock provider within 4.5 sigma (worst %.2f)" % worst)
    note("providers mock cloud (Mode A R 2 + Mode B S 3, 4000 shots, jumps on): worst %.2f sigma vs exact" % worst)
    g.close()


def gate_validation():
    H = G2_H
    for bad, exc in ((dict(rounds=True), ValueError), (dict(rounds=2.0), ValueError), (dict(coherent_drift=2), ValueError),
                     (dict(tau=float("nan")), ValueError), (dict(seed=-1), ValueError), (dict(bogus=1), ValueError),
                     (dict(filter_kind=2), ValueError), (dict(reserved=0), ValueError), (dict(filter="box"), ValueError),
                     (dict(filter=True), TypeError), (dict(split=1.0), TypeError), (dict(eval_schedule="all"), ValueError)):
        e = raises(exc, hyq.DQELindblad, 2, H, **bad)
        check(isinstance(e, exc), "DQELindblad %s -> %s (got %r)" % (bad, exc.__name__, e))
    for bad, exc in ((dict(kick="middle"), ValueError), (dict(sweeps=False), ValueError), (dict(strength="0.5"), ValueError),
                     (dict(weight_proportional=0.0), ValueError)):
        e = raises(exc, hyq.DQELocal, 2, H, **bad)
        check(isinstance(e, exc), "DQELocal %s -> %s (got %r)" % (bad, exc.__name__, e))
    check(isinstance(raises(TypeError, hyq.DQELindblad, 2, [(0, 1, 1.0)]), TypeError), "H must be an Observable")
    check(isinstance(raises(ValueError, hyq.DQELindblad, 63, H), ValueError), "nqubits > 62")
    check(isinstance(raises(ValueError, hyq.DQELindblad, 2, H, init_theta=[0.1]), ValueError), "theta without init")
    # C-side rejections surface as HyqError(HYQ_E_ARG)
    for bad in (dict(rounds=0), dict(rounds=61), dict(fold=2), dict(quad_order=513), dict(filter_sigma=1e-4)):
        e = raises(HyqError, hyq.DQELindblad, 2, H, **bad)
        check(rc_of(e) == _abi.HYQ_E_ARG, "C rejects %s (got %r)" % (bad, e))
    e = raises(HyqError, hyq.DQELindblad, 2, Observable([(0, 0, 1.0)]))
    check(rc_of(e) == _abi.HYQ_E_ARG, "identity-only H rejected (Trap #30)")
    e = raises(HyqError, hyq.DQELocal, 2, H, strength=0.0)
    check(rc_of(e) == _abi.HYQ_E_ARG, "strength 0 rejected")
    # Trap #48: a bound init angle that overflows -> HYQ_E_NUMERIC from C
    c = hyq.Circuit(2, 1)
    c.ry(0, hyq.param(0, 1e308))
    e = raises(HyqError, hyq.dqe_lindblad_circuit, 2, H, 0, init_circuit=c, init_theta=[1e10])
    check(rc_of(e) == _abi.HYQ_E_NUMERIC, "overflowing bound init angle -> HYQ_E_NUMERIC (got %r)" % (e,))
    e = raises(ValueError, hyq.dqe_lindblad_circuit, 2, H, 0, init_circuit=c, init_theta=[float("inf")])
    check(isinstance(e, ValueError), "non-finite init_theta refused in Python")
    e = raises(HyqError, hyq.dqe_lindblad_circuit, 2, H, 5)
    check(rc_of(e) == _abi.HYQ_E_ARG, "round_upto > rounds")
    # budget: interim history and report stay valid
    a = hyq.DQELindblad(2, H, couplings=G2_POOL, rounds=4)
    e = raises(HyqError, hyq.run, a, RefStatevector(1), {"max_circuits": 2})
    check(rc_of(e) == _abi.HYQ_E_BUDGET and len(a.history()) == 2 and a.report().quantum_size == 8,
          "budget stop keeps the interim history (got %r)" % (e,))
    # energy_tol early stop
    a = hyq.DQELindblad(2, H, couplings=G2_POOL, rounds=4, energy_tol=10.0, stall_rounds=2)
    r = hyq.run(a, RefStatevector(1))
    check(r.converged == 1 and len(a.history()) == 3, "energy_tol early stop")
    # checkpoint range and closed handles
    check(rc_of(raises(HyqError, a.circuit, 9)) == _abi.HYQ_E_ARG, "checkpoint out of range")
    check(isinstance(raises(ValueError, a.circuit, -2), ValueError), "checkpoint -2 refused in Python")
    a.close()
    check(isinstance(raises(ValueError, a.history), ValueError) and isinstance(raises(ValueError, a.circuit), ValueError),
          "closed handle guarded")
    oc = hyq.dqe_local_circuit(2, H, 1)
    e = raises(ValueError, hyq.dqe_eval_round, oc, 2, H, RefStatevector(1), fold=2)
    check(isinstance(e, ValueError), "eval_round even fold refused")
    e = raises(TypeError, hyq.dqe_eval_round, oc, 2, H, object())
    check(isinstance(e, TypeError), "eval_round backend type")
    e = raises(ValueError, hyq.dqe_eval_round, oc, 2, H, RefStatevector(1), measure_last_ancilla=2)
    check(isinstance(e, ValueError), "eval_round switch 2 refused")


def main() -> int:
    t0 = time.time()
    for g in (gate_layout, gate_parity, gate_engines, gate_wide_modeb, gate_noisy, gate_tools, gate_validation):
        t = time.time()
        g()
        print("[%s] %.1f s" % (g.__name__, time.time() - t))
    print("test_dqe.py: %d checks, %d failures (%.2f s)" % (CHECKS, FAILS, time.time() - t0))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
