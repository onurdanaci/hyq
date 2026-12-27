"""r025c: Python bindings for opt_ext.h (r025a) and grad.h (r025b), stdlib only. Run: make test-optimizers.

Oracle (independent of opt/src and alg/src): dense real Hamiltonians built here from the Pauli bitmasks (no Y terms)
and diagonalized by a cyclic Jacobi sweep written here.
  * gate_abi (kill gate 1): every new options struct matches the C struct_size written by its *_options_init(),
    the vtable / info / spectrum structs match their LP64 sizes; borrow-counted close() (deferred C destroy, no
    use-after-free) for FDGradOpt, PSROpt, GradVQE, QNSPSA and the VQE built on them; strict rejection of bool as
    int, switch values other than bool / 0 / 1, negative or > 2^64 - 1 unsigned values, NaN / Inf, mismatched
    array lengths, unknown or ownership options (Trap #38 / #47); Trap #52 (incommensurate parameters) rejected by
    PSROpt STRICT and RotosolveOpt, accepted by PSROpt fallback_fd.
  * gate_loops (kill gate 2): hyq.run(...) and hyq.run_python_loop(...) give bitwise-identical reports (values,
    converged, flags, error, sizes, circuits, shots) for Adam, LBFGS, SPSA2, Powell, NelderMead, PSROpt,
    RotosolveOpt, QNSPSA and GradVQE, with exact and with sampled (seeded) backends.
  * gate_matrix (kill gate 3): VQE, QAOA, VQD, SSVQE, ShadowAdapt, GradVQE and QNSPSA driven by the new optimizers on
    RefStatevector / NoiselessSim (== exact eigenvalues) and NoisySim (Ourense, exact density matrix: energies are
    >= E_0 and finite); with a CUDA build, GpuNoiselessSim / GpuNoisySim reports == the CPU simulators'.
  * gate_enums: adaptive / excited inner-optimizer constants 5..9 / 5..8 and their names.
"""
from __future__ import annotations

import math
import random
import struct
import sys
import time
from pathlib import Path

import hyq
from hyq import Compiler, Hardware, HyqError, NoiselessSim, NoisySim, Observable, RefStatevector, param
from hyq import _abi
from hyq import adaptive as ha
from hyq import excited as hx
from hyq import optimizers as ho

ROOT = Path(__file__).resolve().parents[2]
OURENSE = ROOT / "hardware_configs" / "ibmq-ourense-2019-09-29"
CHECKS = FAILS = 0
RNG = random.Random(0x025C)


def check(ok: bool, msg: str) -> None:
    global CHECKS, FAILS
    CHECKS += 1
    if not ok:
        FAILS += 1
        print("FAIL: " + msg)


def raises(exc, fn, *a, **kw) -> bool:
    try:
        fn(*a, **kw)
    except exc:
        return True
    except Exception as e:  # wrong exception type
        print("   (raised %s: %s)" % (type(e).__name__, e))
        return False
    return False


# ------------------------------------------------------------------ oracle
def dense(H: Observable, n: int):
    """Real matrix of a Pauli sum without Y: X^x Z^z |i> = (-1)^{|i & z|} |i ^ x>."""
    d = 1 << n
    M = [[0.0] * d for _ in range(d)]
    for x, z, c in H.terms:
        if x & z:
            raise ValueError("oracle: no Y terms")
        for i in range(d):
            M[i ^ x][i] += c * (-1.0 if bin(i & z).count("1") & 1 else 1.0)
    return M


def eigvals(M):
    """Cyclic Jacobi (real symmetric), sorted ascending."""
    n = len(M)
    A = [row[:] for row in M]
    for _ in range(100):
        off = sum(A[i][j] ** 2 for i in range(n) for j in range(n) if i != j)
        if off < 1e-30:
            break
        for p in range(n - 1):
            for q in range(p + 1, n):
                if abs(A[p][q]) < 1e-300:
                    continue
                th = (A[q][q] - A[p][p]) / (2.0 * A[p][q])
                t = (1.0 if th >= 0 else -1.0) / (abs(th) + math.sqrt(th * th + 1.0))
                c = 1.0 / math.sqrt(t * t + 1.0)
                s = t * c
                for k in range(n):
                    akp, akq = A[k][p], A[k][q]
                    A[k][p], A[k][q] = c * akp - s * akq, s * akp + c * akq
                for k in range(n):
                    apk, aqk = A[p][k], A[q][k]
                    A[p][k], A[q][k] = c * apk - s * aqk, s * apk + c * aqk
    return sorted(A[i][i] for i in range(n))


def tfim3() -> Observable:
    return Observable([("IZZ", 1.0), ("ZZI", 1.0), ("IIX", 0.7), ("IXI", 0.7), ("XII", 0.7)])


def ring4() -> Observable:  # diagonal MaxCut cost on a 4-ring (min -4)
    return Observable([("IIZZ", 1.0), ("IZZI", 1.0), ("ZZII", 1.0), ("ZIIZ", 1.0)])


def h2q() -> Observable:  # 2-qubit real Hamiltonian for ADAPT (no Y)
    return Observable([("IZ", 1.0), ("ZI", 0.5), ("XX", 0.6), ("IX", 0.3)])


def pool2q():
    return [Observable([(t, 1.0)]) for t in ("IY", "YI", "XY", "YX")]


def x0_for(P: int, seed: int = 1, s: float = 0.5):
    r = random.Random(seed)
    return [r.uniform(-s, s) for _ in range(P)]


E3 = eigvals(dense(tfim3(), 3))
E2Q = eigvals(dense(h2q(), 2))


def bits(v: float) -> str:
    return struct.pack("<d", v).hex()


def same_report(a, b) -> bool:
    return (a.converged == b.converged and a.flags == b.flags and bits(a.error) == bits(b.error)
            and a.problem_size == b.problem_size and a.quantum_size == b.quantum_size
            and [bits(v) for v in a.values] == [bits(v) for v in b.values]
            and a.cost.circuits == b.cost.circuits and a.cost.shots == b.cost.shots)


# ================================================================== gate 1: ABI, lifetimes, strict parsing
def gate_abi() -> None:
    check(ho.HAVE_OPTIMIZER_SYMBOLS, "libhyq exports the r025a / r025b symbols")
    nchk = 0
    import ctypes
    for kind, T in ho._OPTS.items():
        buf = (ctypes.c_ubyte * 512)()
        getattr(ho.lib, "hyq_%s_options_init" % kind)(ctypes.cast(buf, ctypes.POINTER(T)))
        sz = ctypes.c_size_t.from_buffer(buf).value
        check(sz == ctypes.sizeof(T), "%s: C struct_size %d == ctypes %d" % (T.__name__, sz, ctypes.sizeof(T)))
        nchk += 1
    for T, n in ho._FIXED_SIZES.items():
        check(ctypes.sizeof(T) == n, "%s LP64 size %d" % (T.__name__, n))
        nchk += 1
    print("  gate_abi: %d struct layouts checked (12 options structs via *_options_init, 3 fixed)" % nchk)

    A = hyq.ry_cz(3)
    H = tfim3()
    P = A.nparams
    x0 = x0_for(P)
    nan, inf = float("nan"), float("inf")
    # ---- strict parsing (Trap #38 / #47)
    check(raises(ValueError, ho.Adam, x0, max_iters=True), "bool refused for an integer field (max_iters=True)")
    check(raises(ValueError, ho.Adam, x0, amsgrad=2), "switch accepts bool / 0 / 1 only (amsgrad=2)")
    check(raises(ValueError, ho.Adam, x0, amsgrad=1.0), "switch refuses float 1.0")
    ok = ho.Adam(x0, amsgrad=True)
    check(not ok.closed, "switch accepts True")
    ok.close()
    check(raises(ValueError, ho.SPSA2, x0, seed=-1), "negative uint64 refused (seed=-1, no modulo 2^64)")
    check(raises(ValueError, ho.SPSA2, x0, seed=1 << 64), "uint64 > 2^64 - 1 refused")
    check(raises(ValueError, ho.Powell, x0, max_evals=-5), "negative size_t refused")
    check(raises(ValueError, ho.Adam, x0, lr=nan), "NaN option refused")
    check(raises(ValueError, ho.Adam, x0, lr=inf), "Inf option refused")
    check(raises(ValueError, ho.QNSPSA, A, H, x0, reg_lambda=nan), "NaN QN-SPSA option refused")
    check(raises(ValueError, ho.Adam, x0[:-1] + [nan]), "NaN in x0 refused")
    check(raises(ValueError, ho.NelderMead, [inf, 0.0]), "Inf in x0 refused")
    check(raises(ValueError, ho.SGD, [True, 0.0]), "bool in x0 refused")
    check(raises(ValueError, ho.Adam, []), "empty x0 refused")
    check(raises(ValueError, ho.RotosolveOpt, A, x0[:-1]), "RotosolveOpt x0 length != nparams refused")
    check(raises(ValueError, ho.QNSPSA, A, H, x0 + [0.1]), "QNSPSA theta0 length != nparams refused")
    check(raises(ValueError, ho.LBFGS, x0, lower=[0.0] * (P - 1)), "LBFGS lower length != nparams refused")
    check(raises(ValueError, ho.LBFGS, x0, upper=[nan] * P), "LBFGS NaN bound refused")
    lb = ho.LBFGS(x0, lower=[-inf] * P, upper=[inf] * P)
    check(not lb.closed, "LBFGS -inf / +inf bounds accepted")
    lb.close()
    check(raises(ValueError, ho.eval_psr_gradient, A, H, x0[:-1], RefStatevector(1)), "eval_psr_gradient theta length refused")
    check(raises(ValueError, ho.eval_fubini_study, A, x0, RefStatevector(1), metric="none"), "eval_fubini_study metric none refused")
    check(raises(TypeError, ho.Adam, x0, bogus=1), "unknown option -> TypeError")
    g = ho.LBFGS(x0)
    check(raises(TypeError, ho.PSROpt, A, g, owns_inner=1), "owns_inner not settable from Python")
    check(raises(TypeError, ho.GradVQE, A, H, g, owns_grad_opt=1), "owns_grad_opt not settable from Python")
    check(raises(TypeError, ho.LBFGS, x0, lower_ptr=1), "LBFGS unknown option")
    check(raises(ValueError, ho.GradVQE, A, H, g, metric="bogus"), "unknown metric name refused")
    check(raises(ValueError, ho.GradVQE, A, H, g, metric=True), "bool metric refused")
    check(raises(ValueError, ho.LBFGS, x0, line_search="newton"), "unknown line search refused")
    check(raises(ValueError, ho.PSROpt, A, ho.Adam(x0[:-1])), "PSROpt inner nparams mismatch refused")
    check(raises(TypeError, ho.PSROpt, A, ho.SPSA2(x0)), "PSROpt inner must be a GradOpt")
    check(raises(TypeError, ho.FDGradOpt, ho.Powell(x0)), "FDGradOpt inner must be a GradOpt")
    check(raises(ValueError, g.tell, 1.0, 0.0, [0.0] * P), "GradOpt.tell without a pending ask")
    rc, x, nv, ng = g.ask()
    check(rc == _abi.HYQ_NEED_DATA and len(x) == P and nv and ng, "GradOpt.ask -> (NEED_DATA, x, True, True)")
    check(raises(ValueError, g.tell, 1.0, 0.0, [0.0] * (P - 1)), "GradOpt.tell grad length != nparams refused")
    check(raises(ValueError, g.tell, None, 0.0, [0.0] * P), "GradOpt.tell missing a requested value")
    try:
        g.tell(nan, 0.0, [0.0] * P)
        check(False, "NaN value told")
    except HyqError as e:
        check(e.rc == _abi.HYQ_E_NUMERIC, "NaN told value -> HYQ_E_NUMERIC (request stays outstanding)")
    check(g.tell(1.0, 0.0, [0.0] * P) == _abi.HYQ_OK, "the corrected tell is accepted")
    g.close()
    # ---- Trap #52: incommensurate parameter
    ci = hyq.Circuit(1, 1)
    ci.rx(0, param(0, 1.0))
    ci.rz(0, param(0, math.sqrt(2.0)))
    sp = ho.inspect_param_spectrum(ci)
    check(len(sp) == 1 and sp[0].n_occurrences == 2 and not sp[0].is_commensurate,
          "inspect_param_spectrum: scales {1, sqrt 2} -> incommensurate (%s)" % (sp,))
    sp2 = ho.inspect_param_spectrum(hyq.np_fabric(4, "givens", 1, 0x5))
    check(all(s.is_commensurate for s in sp2) and max(s.fourier_degree for s in sp2) == 2,
          "Givens fabric: commensurate, R = 2 (%s)" % [s.fourier_degree for s in sp2])
    gi = ho.LBFGS([0.3])
    check(raises(HyqError, ho.PSROpt, ci, gi), "PSROpt STRICT rejects an incommensurate parameter (Trap #52)")
    check(raises(HyqError, ho.RotosolveOpt, ci, [0.3]), "RotosolveOpt rejects an incommensurate parameter (Trap #52)")
    pf = ho.PSROpt(ci, gi, policy="fallback_fd")
    check(not pf.closed and pf.n == 1, "PSROpt fallback_fd accepts it")
    pf.close()
    check(not gi.closed, "a rejected / closed bridge leaves its GradOpt alive")
    gi.close()

    # ---- borrow-counted close(): deferred destroy, no use-after-free
    B = RefStatevector(3)
    for name, mk in (("FDGradOpt", lambda gg: ho.FDGradOpt(gg)), ("PSROpt", lambda gg: ho.PSROpt(A, gg))):
        gg = ho.LBFGS(x0)
        br = mk(gg)
        v = hyq.VQE(A, H, br)
        rep = hyq.run(v, B)
        check(abs(rep.values[0] - E3[0]) < 1e-6, "%s: VQE on the bridge reaches E0 (E - E0 = %.1e)" % (name, rep.values[0] - E3[0]))
        gg.close()
        br.close()
        check(gg.closed and gg._raw is not None and br.closed and br._raw is not None,
              "%s: close() of a borrowed GradOpt / bridge defers the C destroy while the VQE lives" % name)
        check(raises(ValueError, gg.ask), "%s: a closed GradOpt refuses Python use" % name)
        check(raises(ValueError, hyq.run, v, B), "%s: the VQE refuses to run on a closed dependency (no use-after-free)" % name)
        v.close()
        check(br._raw is None and gg._raw is None, "%s: closing the VQE destroys the bridge, then the GradOpt" % name)
    ga = ho.Adam(x0, lr=0.05, max_iters=50)
    gv = ho.GradVQE(A, H, ga)
    hyq.run(gv, B)
    check(len(gv.trajectory()) == 50, "GradVQE: 50 Adam steps recorded")
    ga.close()
    check(ga._raw is not None, "GradVQE: the borrowed GradOpt survives close() (deferred)")
    check(raises(ValueError, hyq.run, gv, B), "GradVQE: refuses to run on a closed GradOpt")
    gv.close()
    check(ga._raw is None, "GradVQE: closing it releases the GradOpt")
    check(raises(ValueError, gv.trajectory), "GradVQE: trajectory() after close refused")
    Aq = hyq.ry_cz(3)
    q = ho.QNSPSA(Aq, H, x0, max_steps=20)
    Aq.close()  # the C side copied the ansatz: no use-after-free
    r = hyq.run(q, B)
    check(len(q.trajectory()) == 20 and math.isfinite(r.values[0]), "QNSPSA runs after its ansatz handle is closed (copied)")
    q.close()
    check(raises(ValueError, q.trajectory), "QNSPSA: trajectory() after close refused")
    B.close()


# ================================================================== gate 2: C loop == Python loop
def gate_loops() -> None:
    A = hyq.ry_cz(3)
    H = tfim3()
    P = A.nparams
    x0 = x0_for(P, 7)
    Hc = ring4()
    Aq = hyq.qaoa_ansatz(4, Hc, depth_p=1)
    cases = [
        ("Adam (PSROpt)", lambda: hyq.VQE(A, H, ho.PSROpt(A, ho.Adam(x0, lr=0.05, max_iters=120))), 0),
        ("LBFGS (PSROpt)", lambda: hyq.VQE(A, H, ho.PSROpt(A, ho.LBFGS(x0))), 0),
        ("LBFGS (FDGradOpt)", lambda: hyq.VQE(A, H, ho.FDGradOpt(ho.LBFGS(x0))), 0),
        ("SPSA2", lambda: hyq.VQE(A, H, ho.SPSA2(x0, max_evals=800, seed=5)), 0),
        ("SPSA2 sampled", lambda: hyq.VQE(A, H, ho.SPSA2(x0, max_evals=400, seed=5), shots_per_group=1024), 1),
        ("Powell", lambda: hyq.VQE(A, H, ho.Powell(x0, max_evals=1500)), 0),
        ("NelderMead", lambda: hyq.VQE(A, H, ho.NelderMead(x0, max_evals=1500)), 0),
        ("RotosolveOpt", lambda: hyq.VQE(A, H, ho.RotosolveOpt(A, x0)), 0),
        ("RotosolveOpt QAOA", lambda: hyq.QAOA(4, Hc, ho.RotosolveOpt(Aq, [0.3, 0.2]), depth_p=1), 0),
        ("PSROpt sampled", lambda: hyq.VQE(A, H, ho.PSROpt(A, ho.Adam(x0, lr=0.05, max_iters=40)), shots_per_group=512), 1),
        ("QNSPSA", lambda: ho.QNSPSA(A, H, x0, max_steps=60), 0),
        ("QNSPSA sampled + blocking", lambda: ho.QNSPSA(A, H, x0, max_steps=30, shots_per_group=1024, overlap_shots=1024,
                                                        blocking=True), 1),
        ("GradVQE Adam", lambda: ho.GradVQE(A, H, ho.Adam(x0, lr=0.05, max_iters=80)), 0),
        ("GradVQE LBFGS natural", lambda: ho.GradVQE(A, H, ho.LBFGS(x0), metric="block_diag"), 0),
        ("GradVQE sampled", lambda: ho.GradVQE(A, H, ho.Adam(x0, lr=0.05, max_iters=30), shots_per_group=512), 1),
    ]
    for name, mk, sampled in cases:
        a1, a2 = mk(), mk()
        r1 = hyq.run(a1, RefStatevector(11))
        r2 = hyq.run_python_loop(a2, RefStatevector(11))
        check(same_report(r1, r2), "%s: hyq.run == hyq.run_python_loop bitwise" % name)
        print("  gate_loops %-26s E = %+.12f  circuits %6d  shots %9d  %s" % (name, r1.values[0], r1.cost.circuits,
                                                                            r1.cost.shots, "bitwise" if same_report(r1, r2) else "DIFFER"))
        if sampled:
            check(r1.cost.shots > 0, "%s: sampled run spends shots" % name)
        a1.close()
        a2.close()


# ================================================================== gate 3: cross-algorithm x backend matrix
def algorithms():
    """(name, builder(backend) -> energies list, exact reference list) for the 7 algorithms."""
    A = hyq.ry_cz(3)
    H = tfim3()
    P = A.nparams
    x0 = x0_for(P, 3)
    Hc = ring4()
    Aq = hyq.qaoa_ansatz(4, Hc, depth_p=1)
    Ec = eigvals(dense(Hc, 4))
    ref = hyq.Circuit(2, 0)

    def vqe(be):
        return [hyq.run(hyq.VQE(A, H, ho.PSROpt(A, ho.LBFGS(x0))), be).values[0]]

    def qaoa(be):
        q = hyq.QAOA(4, Hc, ho.RotosolveOpt(Aq, [0.3, 0.2]), depth_p=1)
        return [q.unpack(hyq.run(q, be))["best_expected_cost"]]

    def vqd(be):
        return hyq.run(hx.VQD(A, H, n_states=2, default_opt_kind="lbfgs_psr", max_evals_per_state=3000, seed=4), be).values[:2]

    As = hyq.ry_cz(3, 6)  # 6 bonds: one ansatz must carry |000> -> psi_0 and |001> -> psi_1 (the default 11-parameter
    xs = x0_for(As.nparams, 3)  # RY-CZ stalls at 1.4e-2; measured in development)

    def ssvqe(be):
        return hyq.run(hx.SSVQE(As, H, ho.PSROpt(As, ho.LBFGS(xs, max_iters=3000, max_evals=30000)), weights=[2.0, 1.0],
                                n_states=2), be).values[:2]

    def adapt(be):
        return [hyq.run(ha.ShadowAdapt(ref, h2q(), pool2q(), inner="lbfgs_psr", use_exact_gradients=True, max_ops=6), be).values[0]]

    def gradvqe(be):
        return [hyq.run(ho.GradVQE(A, H, ho.LBFGS(x0), metric="block_diag"), be).values[0]]

    def qnspsa(be):
        return [hyq.run(ho.QNSPSA(A, H, x0, max_steps=2000, a=0.4, reg_lambda=0.3, seed=2), be).values[0]]

    # (name, fn, exact reference, tolerance on noiseless backends, minimum allowed value on noisy backends)
    return [("VQE+PSROpt(LBFGS)", vqe, E3[:1], 1e-6, E3[0]),
            ("QAOA+RotosolveOpt", qaoa, [-2.0], 1e-6, Ec[0]),  # p = 1 ring-4 MaxCut optimum <ZZ sum> = -2
            ("VQD lbfgs_psr", vqd, E3[:2], 1e-6, E3[0]),
            ("SSVQE+PSROpt(LBFGS)", ssvqe, E3[:2], 1e-6, E3[0]),
            ("ShadowAdapt lbfgs_psr", adapt, E2Q[:1], 1e-6, E2Q[0]),
            ("GradVQE LBFGS natural", gradvqe, E3[:1], 1e-6, E3[0]),
            ("QNSPSA", qnspsa, E3[:1], 1e-3, E3[0])]  # stochastic first-order method: 2000 steps, 1e-3


def gate_matrix() -> None:
    hw = Hardware.from_json(OURENSE)
    algs = algorithms()
    results = {}
    with Compiler(hw) as comp:
        backends = [("RefStatevector", lambda: RefStatevector(5), False),
                    ("NoiselessSim", lambda: NoiselessSim(_abi.HYQ_SIM_NATIVE_SV, 0, 5), False),
                    ("NoisySim", lambda: NoisySim(hw, comp, seed=9, method=_abi.HYQ_SIM_SUPEROP_2N,
                                                  cp_policy=_abi.HYQ_CP_CLIP_AER), True)]
        if hyq.gpu_available():
            from hyq import GpuNoiselessSim, GpuNoisySim
            backends += [("GpuNoiselessSim", lambda: GpuNoiselessSim(_abi.HYQ_SIM_NATIVE_SV, 0, 5), False),
                         ("GpuNoisySim", lambda: GpuNoisySim(hw, comp, seed=9, method=_abi.HYQ_SIM_SUPEROP_2N,
                                                             cp_policy=_abi.HYQ_CP_CLIP_AER), True)]
        else:
            print("  gate_matrix: CPU-only build or no CUDA device -> GPU columns skipped")
        for bname, mkb, noisy in backends:
            for aname, fn, exact, tol, floor in algs:
                t0 = time.perf_counter()
                with mkb() as be:
                    E = fn(be)
                dt = time.perf_counter() - t0
                results[(bname, aname)] = E
                fin = all(math.isfinite(e) for e in E)
                if noisy:
                    check(fin and min(E) >= floor - 1e-9, "%s / %s: finite and >= E0 (%s, E0 %.6f)" % (bname, aname, E, floor))
                    tag = "E - E0 = %s" % ", ".join("%+.3e" % (e - floor) for e in E)
                else:
                    err = max(abs(e - x) for e, x in zip(E, exact))
                    check(fin and err < tol, "%s / %s: |E - exact| = %.2e < %.0e (%s vs %s)" % (bname, aname, err, tol, E, exact))
                    tag = "|E - exact| = %.2e" % err
                print("  gate_matrix %-15s %-22s %s  (%.2f s)" % (bname, aname, tag, dt))
    if hyq.gpu_available():
        for gname, cname in (("GpuNoiselessSim", "NoiselessSim"), ("GpuNoisySim", "NoisySim")):
            worst = max(abs(u - v) for a, _, _, _, _ in algs for u, v in zip(results[(gname, a)], results[(cname, a)]))
            check(worst < 1e-8, "%s == %s across the 7 algorithms (worst |d| %.2e)" % (gname, cname, worst))
            print("  gate_matrix %s vs %s: worst |d| %.2e" % (gname, cname, worst))


# ================================================================== enums
def gate_enums() -> None:
    check((ha.HYQ_ADAPT_INNER_LBFGS_PSR, ha.HYQ_ADAPT_INNER_ADAM_PSR, ha.HYQ_ADAPT_INNER_ROTOSOLVE, ha.HYQ_ADAPT_INNER_SPSA2,
           ha.HYQ_ADAPT_INNER_QNSPSA) == (5, 6, 7, 8, 9), "adaptive inner constants 5..9")
    check((hx.HYQ_VQD_OPT_LBFGS_PSR, hx.HYQ_VQD_OPT_ADAM_PSR, hx.HYQ_VQD_OPT_ROTOSOLVE, hx.HYQ_VQD_OPT_SPSA2) == (5, 6, 7, 8),
          "VQD optimizer constants 5..8")
    worst = 0.0
    with RefStatevector(2) as be:
        for k in ("lbfgs_psr", "adam_psr", "rotosolve", "spsa2", "qnspsa", 9):
            e = hyq.run(ha.ShadowAdapt(hyq.Circuit(2, 0), h2q(), pool2q(), inner=k, use_exact_gradients=True, max_ops=6,
                                       inner_max_evals=4000), be).values[0]
            worst = max(worst, abs(e - E2Q[0]))
            check(e >= E2Q[0] - 1e-9 and abs(e - E2Q[0]) < 1e-3, "ShadowAdapt inner=%r: E - E0 = %.2e" % (k, e - E2Q[0]))
        check(raises(ValueError, ha.ShadowAdapt, hyq.Circuit(2, 0), h2q(), pool2q(), inner="newton"), "unknown inner name refused")
        try:
            ha.ShadowAdapt(hyq.Circuit(2, 0), h2q(), pool2q(), inner=10)
            check(False, "inner 10 accepted")
        except HyqError:
            check(True, "inner kind 10 rejected by C")
        A = hyq.ry_cz(3)
        for k in ("lbfgs_psr", "adam_psr", "rotosolve", "spsa2"):
            v = hyq.run(hx.VQD(A, tfim3(), n_states=2, default_opt_kind=k, max_evals_per_state=4000, seed=4), be).values[:2]
            check(v[0] >= E3[0] - 1e-9 and abs(v[0] - E3[0]) < 5e-2, "VQD default_opt_kind=%r: E0 - exact = %.2e" % (k, v[0] - E3[0]))
        check(raises(HyqError, hx.VQD, A, tfim3(), n_states=2, default_opt_kind=4), "VQD kind 4 rejected by C")
    print("  gate_enums: ADAPT inner 5..9 worst |E - E0| %.2e" % worst)


def main() -> int:
    t0 = time.perf_counter()
    print("hyq optimizers (r025c) — lib %s" % _abi.lib._name)
    for g in (gate_abi, gate_loops, gate_matrix, gate_enums):
        t = time.perf_counter()
        g()
        print("  [%s %.1f s]" % (g.__name__, time.perf_counter() - t))
    print("test_optimizers.py: %d checks, %d failures (%.2f s)" % (CHECKS, FAILS, time.perf_counter() - t0))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
