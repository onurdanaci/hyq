"""r022a: Hadamard-test and SWAP-test primitives from Python (stdlib only). Run: make test-primitives.

Oracle: a pure-Python statevector (_pysv.PySV) fed by the SAME builder functions as the hyq circuits.
  * import-time layout checks; OwnedCircuit inspection / to_circuit / draw / Compiler.to_qasm3; content-hashed ids;
  * Hadamard tests (unitary, Pauli, Pauli-rotation) REAL / IMAG on RefStatevector: |err| < 1e-13 vs the oracle;
  * overlap CTRL_BOTH / UDAG_U with Im<a|b> != 0, matrix element of a 5-term Pauli sum, ancilla SWAP,
    destructive SWAP (AVERAGES exact + COUNTS shots within 5 sigma), multi-copy SWAP (n_c = 2), Helstrom (n_c = 1, 2);
  * 18-qubit Helstrom (n = 8, n_c = 1) run on NoiselessSim against the product-state formula;
  * noisy ibmq-ourense SUPEROP_2N destructive SWAP: the COUNTS parity routine applied to the exact noisy output
    distribution equals the AVERAGES-mode value to < 1e-13; SUPEROP_2N == PTM_PAULI to < 1e-13; shots within 5 sigma;
  * argument validation (ValueError before C, HyqError(E_ARG / E_NUMERIC) from C);
  * CUDA build only: GpuNoiselessSim / GpuNoisySim values == CPU (< 1e-13), shot results bitwise identical.
"""
from __future__ import annotations

import math
import sys
import time
from pathlib import Path

import hyq
from hyq import Compiler, Hardware, HyqError, NoiselessSim, NoisySim, Observable, RefStatevector, param
from hyq import _abi
from hyq import primitives as hp

sys.path.insert(0, str(Path(__file__).resolve().parent))
from _pysv import PySV, expect, inner, label_xz, pauli_apply  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
OURENSE = ROOT / "hardware_configs" / "ibmq-ourense-2019-09-29"
CHECKS = FAILS = 0
TOL = 1e-13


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


# ------------------------------------------------------------------ shared builders (hyq Circuit and PySV)
TH_A = [0.37, -1.21, 0.83, 2.05, -0.44, 1.37]
TH_B = [-0.91, 0.52, 1.74, -0.28, 0.66, -1.9]
TH_U = [0.71, -0.33, 1.12]


def prep(c, A):
    """3-qubit entangled, complex (non-real) state."""
    c.ry(0, A[0]); c.rx(1, A[1]); c.h(2)
    c.cx(0, 1); c.rz(1, A[2]); c.s(2)
    c.rzz(1, 2, A[3]); c.u3(0, A[4], A[5], 0.3)
    c.cz(0, 2); c.sx(1)
    return c


def unitary_clean(c, A):
    c.h(0); c.cx(0, 2); c.rx(1, A[0]); c.sdg(1); c.swap(1, 2); c.ry(2, A[1]); c.rzz(0, 1, A[2]); c.y(0); c.z(2)
    return c


def hy(builder, n, k):
    return builder(hyq.Circuit(n, k), [param(i) for i in range(k)])


def sv(builder, n, vals):
    return builder(PySV(n), vals).a


def zanc(backend, oc, theta, anc_mask, extra_z=0):
    m, _, _, _ = backend.eval_averages(oc, [Observable([(0, anc_mask | extra_z, 1.0)])], theta=theta)
    return m[0]


# ------------------------------------------------------------------ gates
def gate_layout_and_owned() -> None:
    import ctypes
    check(hp.HAVE_PRIM_SYMBOLS, "libhyq exports the hyq_prim_* symbols")
    o = hp.HyqPrimEvalOptions()
    _abi.lib.hyq_prim_eval_options_init(ctypes.byref(o))
    check(o.struct_size == ctypes.sizeof(hp.HyqPrimEvalOptions) and o.fold == 1 and o.use_averages == 1,
          "eval options init (struct_size %d)" % o.struct_size)
    check(ctypes.sizeof(hp.HyqPrimValue) == 72, "hyq_prim_value is 72 bytes")
    P, U = hy(prep, 3, 6), hy(unitary_clean, 3, 3)
    oc = hyq.hadamard_unitary(P, U, "imag")
    check(oc.nqubits == 4 and oc.nparams == 9 and oc.nops > P.nops + U.nops, "hadamard_unitary shape %r" % oc)
    oc2 = hyq.hadamard_unitary(hy(prep, 3, 6), hy(unitary_clean, 3, 3), "imag")
    check(oc.id == oc2.id and oc.id != hyq.hadamard_unitary(P, U, "real").id and 1 <= oc.id <= (1 << 64) - 4,
          "content-hashed ids: deterministic, part-sensitive, clamped")
    c = oc.to_circuit()
    check(c.nqubits == 4 and c.nops == oc.nops and len(oc.ops) == oc.nops, "to_circuit copies the op list")
    txt = oc.draw("text", theta=TH_A + TH_U)
    check(isinstance(txt, str) and txt.count("\n") >= 4, "OwnedCircuit.draw('text') renders")
    for op in oc.ops:
        nang = _abi_nangles(op.gate)
        check(all(op.a[k].param == -1 for k in range(nang, 3)), "unused angle slots scrubbed (gate %d)" % op.gate)
    hw = Hardware.from_json(OURENSE)
    with Compiler(hw) as comp:
        q = comp.to_qasm3(hyq.swap_test(hy(prep2, 2, 2), hy(prep2, 2, 2)), theta=[0.1, 0.2, 0.3, 0.4])
    check(q.startswith("OPENQASM 3"), "Compiler.to_qasm3(OwnedCircuit) on ourense")
    a = hyq.adjoint(U)
    check(a.nops >= U.nops and a.nparams == 3, "adjoint shape")
    v = hyq.controlled(U)
    check(v.nqubits == 4, "controlled adds qubit n as control")
    oc.close()
    check(raises(ValueError, lambda: oc.ptr) is not None and "closed" in repr(oc), "closed OwnedCircuit refuses .ptr")


def _abi_nangles(g: int) -> int:
    from hyq.algorithms import ARITY
    return ARITY[_abi.GATES[g]][1]


def prep2(c, A):
    c.ry(0, A[0]); c.rz(1, A[1]); c.h(1); c.cx(1, 0)
    return c


def gate_hadamard() -> None:
    rb = RefStatevector(5)
    P, U = hy(prep, 3, 6), hy(unitary_clean, 3, 3)
    psi = sv(prep, 3, TH_A)
    Upsi = unitary_clean(_sv_from(psi, 3), TH_U).a
    want = inner(psi, Upsi)
    worst = 0.0
    for part, w in (("real", want.real), ("imag", want.imag)):
        got = zanc(rb, hyq.hadamard_unitary(P, U, part), TH_A + TH_U, 1 << 3)
        worst = max(worst, abs(got - w))
    check(worst < TOL and abs(want.imag) > 1e-2, "hadamard_unitary Re/Im vs oracle |err| %.2e (<psi|U|psi> = %s)"
          % (worst, want))
    v = hyq.eval_hadamard_unitary(P, U, rb, theta=TH_A + TH_U)
    check(abs(v.value - want) < TOL and v.flags & _abi.HYQ_FLAG_EXACT and v.cost.circuits >= 1,
          "eval_hadamard_unitary %s vs %s" % (v.value, want))
    # Pauli and Pauli-rotation tests
    for lab in ("XYZ", "ZIY", "YYX", "IXI"):
        x, z = label_xz(lab)
        w = inner(psi, pauli_apply(psi, x, z))
        g = complex(zanc(rb, hyq.hadamard_pauli(P, lab, "real"), TH_A, 8),
                    zanc(rb, hyq.hadamard_pauli(P, lab, "imag"), TH_A, 8))
        check(abs(g - w) < TOL, "hadamard_pauli %s %s vs %s" % (lab, g, w))
        t = 0.77
        Pp = pauli_apply(psi, x, z)
        rot = [math.cos(t / 2) * a - 1j * math.sin(t / 2) * b for a, b in zip(psi, Pp)]
        w = inner(psi, rot)
        g = complex(zanc(rb, hyq.hadamard_pauli_rot(P, lab, t, "real"), TH_A, 8),
                    zanc(rb, hyq.hadamard_pauli_rot(P, lab, t, "imag"), TH_A, 8))
        check(abs(g - w) < TOL, "hadamard_pauli_rot %s %s vs %s" % (lab, g, w))
    # a parametric rotation angle: param(6, 2.0, -0.1) -> nparams grows to 7
    oc = hyq.hadamard_pauli_rot(P, "XZY", param(6, 2.0, -0.1), "imag")
    check(oc.nparams == 7, "pauli_rot param extends nparams")
    x, z = label_xz("XZY")
    t = 2.0 * 0.4 - 0.1
    Pp = pauli_apply(psi, x, z)
    w = inner(psi, [math.cos(t / 2) * a - 1j * math.sin(t / 2) * b for a, b in zip(psi, Pp)])
    check(abs(zanc(rb, oc, TH_A + [0.4], 8) - w.imag) < TOL, "parametric pauli_rot Im")
    body = hyq.hadamard_unitary(P, U, "body")
    check(body.nqubits == 4 and body.nops < hyq.hadamard_unitary(P, U, "real").nops, "body-only has no H / SDG tail")


def _sv_from(a, n):
    s = PySV(n)
    s.a = list(a)
    return s


def gate_overlap_matrix_swap() -> None:
    rb = RefStatevector(5)
    A, B = hy(prep, 3, 6), hy(prep, 3, 6)
    pa, pb = sv(prep, 3, TH_A), sv(prep, 3, TH_B)
    want = inner(pa, pb)
    for mode in ("ctrl_both", "udag_u"):
        v = hyq.eval_overlap(A, B, rb, mode=mode, theta=TH_A + TH_B)
        check(abs(v.value - want) < TOL and abs(want.imag) > 1e-2, "overlap %s %s vs %s" % (mode, v.value, want))
    O = Observable([("XYZ", 0.7), ("ZZI", -0.4), ("IIY", 1.3), ("III", 0.25), ("YXI", -0.9)])
    w = sum(cf * inner(pa, pauli_apply(pb, x, z)) for x, z, cf in O.terms)
    v = hyq.eval_matrix_element(A, B, O, rb, theta=TH_A + TH_B)
    check(abs(v.value - w) < TOL, "matrix element 5 terms %s vs %s" % (v.value, w))
    x, z = label_xz("XYZ")
    supp = x | z
    w1 = inner(pa, pauli_apply(pb, x, z))
    g = complex(zanc(rb, hyq.matrix_element_pauli(A, B, "XYZ", "real"), TH_A + TH_B, 8, supp),
                zanc(rb, hyq.matrix_element_pauli(A, B, "XYZ", "imag"), TH_A + TH_B, 8, supp))
    check(abs(g - w1) < TOL, "matrix_element_pauli builder %s vs %s" % (g, w1))
    F = abs(want) ** 2
    v = hyq.eval_swap_test(A, B, rb, theta=TH_A + TH_B)
    check(abs(v.value.real - F) < TOL, "ancilla SWAP %.15f vs %.15f" % (v.value.real, F))
    v = hyq.eval_destructive_swap(A, B, rb, theta=TH_A + TH_B)
    check(abs(v.value.real - F) < TOL and v.flags & _abi.HYQ_FLAG_EXACT, "destructive SWAP AVERAGES exact")
    ns = NoiselessSim(seed=11)
    v = hyq.eval_destructive_swap(A, B, ns, theta=TH_A + TH_B, shots=40000, use_averages=False)
    z = abs(v.value.real - F) / math.sqrt(v.var_re)
    check(z <= 5 and not v.flags & _abi.HYQ_FLAG_EXACT, "destructive SWAP COUNTS 40000 shots %.5f vs %.5f (%.2f sigma)"
          % (v.value.real, F, z))
    v2 = hyq.eval_destructive_swap(A, B, ns, theta=TH_A + TH_B, shots=40000, use_averages=False)
    check(v2.value == v.value, "destructive SWAP COUNTS deterministic per seed")
    v = hyq.eval_multicopy_swap(A, B, rb, n_copies=2, theta=TH_A + TH_B)
    check(abs(v.value.real - F ** 2) < TOL, "multi-copy SWAP n_c = 2 %.15f vs %.15f" % (v.value.real, F ** 2))
    # Helstrom on 1-qubit-per-copy states (2 n_c n + 2 <= 16 for the ref simulator)
    def p1(c, A):
        c.ry(0, A[0]); c.rz(0, A[1])
        return c
    th = [0.4, 0.2, 2.1, -0.6, 0.9, 0.3]
    sp, sm, st = sv(p1, 1, th[0:2]), sv(p1, 1, th[2:4]), sv(p1, 1, th[4:6])
    Fp, Fm = abs(inner(sp, st)) ** 2, abs(inner(sm, st)) ** 2
    for nc in (1, 2):
        for w in (0.5, 0.3):
            v = hyq.eval_helstrom(hy(p1, 1, 2), hy(p1, 1, 2), hy(p1, 1, 2), rb, n_copies=nc, weight_plus=w, theta=th)
            want_h = w * Fp ** nc - (1 - w) * Fm ** nc
            check(abs(v.value.real - want_h) < TOL, "Helstrom n_c=%d w=%.1f %.15f vs %.15f" % (nc, w, v.value.real, want_h))
    m, var = hyq.destructive_swap_parity(1, {0b00: 3, 0b11: 1, 0b01: 4})
    check(abs(m - (3 - 1 + 4) / 8) <= 1e-15 and var > 0, "destructive_swap_parity (%r, %r)" % (m, var))


def gate_helstrom_18q() -> None:
    n = 8

    def pn(c, A):
        for q in range(n):
            c.ry(q, A[q])
        return c
    th = [0.1 * (q + 1) for q in range(n)] + [0.12 * (q + 1) - 0.3 for q in range(n)] + [0.11 * (q + 1) for q in range(n)]
    oc = hyq.helstrom_classifier(hy(pn, n, n), hy(pn, n, n), hy(pn, n, n), 1, 0.5)
    check(oc.nqubits == 18 and oc.nparams == 3 * n, "18Q Helstrom builder %r" % oc)

    def ov(a, b):
        return math.prod(math.cos((x - y) / 2) ** 2 for x, y in zip(a, b))
    Fp, Fm = ov(th[0:n], th[2 * n:]), ov(th[n:2 * n], th[2 * n:])
    t0 = time.perf_counter()
    v = hyq.eval_helstrom(hy(pn, n, n), hy(pn, n, n), hy(pn, n, n), NoiselessSim(), theta=th)
    dt = time.perf_counter() - t0
    want = 0.5 * Fp - 0.5 * Fm
    check(abs(v.value.real - want) <= 1e-11, "18Q Helstrom NoiselessSim %.15f vs %.15f" % (v.value.real, want))
    print("  18Q Helstrom on NoiselessSim: %.3e vs %.3e (|d| %.1e), %.3f s, %d ops"
          % (v.value.real, want, abs(v.value.real - want), dt, oc.nops))
    big = hyq.Circuit(31)
    big.h(0)
    e = raises(HyqError, hyq.helstrom_classifier, big, big, big, 1, 0.5)
    check(e is not None and e.rc == _abi.HYQ_E_ARG, "64Q Helstrom refused with HYQ_E_ARG")


def gate_noisy_destructive() -> None:
    hw = Hardware.from_json(OURENSE)
    A, B = hy(prep2, 2, 2), hy(prep2, 2, 2)
    th = [0.4, -0.7, 1.1, 0.25]
    oc = hyq.destructive_swap(A, B)
    with Compiler(hw) as comp:
        vals = {}
        for method, mname in ((_abi.HYQ_SIM_SUPEROP_2N, "SUPEROP_2N"), (_abi.HYQ_SIM_PTM_PAULI, "PTM_PAULI")):
            with NoisySim(hw, comp, seed=5, method=method, cp_policy=_abi.HYQ_CP_CLIP_AER) as ns:
                v = hyq.eval_destructive_swap(A, B, ns, theta=th)
                vals[mname] = v.value.real
                if method == _abi.HYQ_SIM_SUPEROP_2N:
                    # exact noisy output distribution from the 16 Z-string averages, then the COUNTS parity routine
                    obs = [Observable([(0, s, 1.0)]) for s in range(16)]
                    m, _, _, _ = ns.eval_averages(oc, obs, theta=th)
                    p = [sum(m[s] * (-1 if bin(s & b).count("1") & 1 else 1) for s in range(16)) / 16 for b in range(16)]
                    scale = 1 << 50
                    counts = {b: int(round(max(pb, 0.0) * scale)) for b, pb in enumerate(p) if round(max(pb, 0.0) * scale)}
                    par, _ = hyq.destructive_swap_parity(2, counts)
                    check(abs(par - v.value.real) < 1e-13 and min(p) > -1e-14,
                          "noisy SUPEROP_2N: COUNTS parity of the exact distribution %.15f == AVERAGES %.15f (|d| %.1e)"
                          % (par, v.value.real, abs(par - v.value.real)))
                    s = hyq.eval_destructive_swap(A, B, ns, theta=th, shots=20000, use_averages=False)
                    zs = abs(s.value.real - v.value.real) / math.sqrt(s.var_re)
                    check(zs <= 5, "noisy SUPEROP_2N COUNTS 20000 shots %.5f vs exact %.5f (%.2f sigma)"
                          % (s.value.real, v.value.real, zs))
                    s2 = hyq.eval_destructive_swap(A, B, ns, theta=th, shots=20000, use_averages=True)
                    za = abs(s2.value.real - v.value.real) / math.sqrt(max(s2.var_re, 1e-300))
                    check(za <= 5, "noisy SUPEROP_2N AVERAGES 20000 shots (%.2f sigma)" % za)
                    print("  noisy ourense SUPEROP_2N destructive SWAP: exact %.6f | parity(exact dist) |d| %.1e | "
                          "COUNTS 20k %.5f (%.2f sigma) | AVERAGES 20k %.2f sigma"
                          % (v.value.real, abs(par - v.value.real), s.value.real, zs, za))
        d = abs(vals["SUPEROP_2N"] - vals["PTM_PAULI"])
        pa, pb = sv(prep2, 2, th[:2]), sv(prep2, 2, th[2:])
        F = abs(inner(pa, pb)) ** 2
        check(d < 1e-13, "noisy SUPEROP_2N == PTM_PAULI |d| %.1e" % d)
        check(abs(vals["SUPEROP_2N"] - F) > 1e-6 and abs(vals["SUPEROP_2N"] - F) < 0.3,
              "noise visibly moves Tr(rho sigma): noisy %.5f vs ideal %.5f" % (vals["SUPEROP_2N"], F))


def gate_errors() -> None:
    rb = RefStatevector(1)
    P, U = hy(prep, 3, 6), hy(unitary_clean, 3, 3)
    check(raises(ValueError, hyq.eval_hadamard_unitary, P, U, rb, theta=TH_A) is not None, "short theta -> ValueError")
    check(raises(ValueError, hyq.hadamard_unitary, P, U, "both") is not None, "bad imag_part -> ValueError")
    check(raises(ValueError, hyq.eval_overlap, P, P, rb, mode="x", theta=TH_A + TH_A) is not None, "bad mode")
    check(raises(ValueError, hyq.eval_swap_test, P, P, rb, theta=TH_A + TH_A, fold=2) is not None, "even fold")
    check(raises(TypeError, hyq.eval_swap_test, P, P, object(), theta=TH_A + TH_A) is not None, "non-Backend")
    big = hyq.Circuit(1, 1)
    big.ry(0, param(0, 4.0))  # 4 * 1e308 overflows to inf inside C
    e = raises(HyqError, hyq.eval_swap_test, big, big, rb, theta=[1e308, 0.1])
    check(e is not None and e.rc == _abi.HYQ_E_NUMERIC, "Trap #48: non-finite bound angle -> HYQ_E_NUMERIC")
    check(raises(ValueError, hyq.eval_swap_test, P, P, rb, theta=[float("nan")] * 12) is not None, "NaN theta -> ValueError")
    # r022a Re-Strike #1, BLOCKER-01 (Trap #47): enums / flags never coerce bool, float or strings
    for bad in (True, False, 0.0, 1.0):
        check(raises(TypeError, hyq.hadamard_unitary, P, U, bad) is not None, "imag_part=%r -> TypeError" % (bad,))
        check(raises(TypeError, hyq.eval_overlap, P, P, rb, mode=bad, theta=TH_A + TH_A) is not None, "mode=%r -> TypeError" % (bad,))
    check(hyq.hadamard_unitary(P, U, hp.HYQ_PRIM_IMAG).nqubits == 4, "integer imag_part constant still accepted")
    for bad in ("false", 1, None):
        check(raises(TypeError, hyq.eval_destructive_swap, P, P, rb, theta=TH_A + TH_A, shots=100, use_averages=bad) is not None,
              "use_averages=%r -> TypeError" % (bad,))
    # NON-BLOCKING-01: OwnedCircuit is a Handle (closed / context manager)
    with hyq.swap_test(P, P) as oc:
        check(not oc.closed and oc.nqubits == 7, "OwnedCircuit usable inside with")
    check(oc.closed and raises(ValueError, lambda: oc.ptr) is not None and repr(oc) == "OwnedCircuit(closed)", "OwnedCircuit closed after with")
    two = hyq.Circuit(2)
    two.h(0)
    three = hyq.Circuit(3)
    e = raises(HyqError, hyq.swap_test, two, three)
    check(e is not None and e.rc == _abi.HYQ_E_ARG, "mismatched widths -> HYQ_E_ARG")
    c62 = hyq.Circuit(62)
    c62.h(61)
    e = raises(HyqError, hyq.controlled, c62)
    check(e is not None and e.rc == _abi.HYQ_E_ARG, "controlled 62Q -> HYQ_E_ARG (63 > 62)")
    e = raises(HyqError, hyq.hadamard_pauli, P, (0, 0), "real")
    check(e is None or e.rc == _abi.HYQ_E_ARG, "identity Pauli test handled")
    check(raises(ValueError, hyq.hadamard_pauli_rot, P, "III", 0.3) is not None, "identity rotation -> ValueError")
    check(raises(ValueError, hyq.hadamard_pauli, P, "XXXX") is not None, "label longer than n -> ValueError")
    check(raises(ValueError, hyq.destructive_swap_parity, 2, {}) is not None, "empty parity histogram")
    check(raises(ValueError, hyq.destructive_swap_parity, 2, {16: 1}) is not None, "parity key >= 4^n")
    check(raises(ValueError, hyq.eval_destructive_swap, hyq.Circuit(7), hyq.Circuit(7), rb) is not None,
          "destructive SWAP shots = 0 with n > 6 -> ValueError")
    check(raises(ValueError, hyq.helstrom_classifier, P, P, P, 1, 1.5) is not None, "weight_plus > 1")


def gate_gpu() -> None:
    if not hyq.gpu_available():
        print("  GPU: CPU-only build or no device -> GPU parity skipped")
        return
    from hyq import GpuNoiselessSim, GpuNoisySim
    A, B = hy(prep, 3, 6), hy(prep, 3, 6)
    th = TH_A + TH_B
    worst = 0.0
    for method in (_abi.HYQ_SIM_NATIVE_SV, _abi.HYQ_SIM_SUPEROP_2N):
        with NoiselessSim(method, 0, 13) as bc, GpuNoiselessSim(method, 0, 13) as bg:
            for fn, kw in ((hyq.eval_overlap, {}), (hyq.eval_swap_test, {}), (hyq.eval_destructive_swap, {}),
                           (hyq.eval_multicopy_swap, {"n_copies": 1})):
                a, g = fn(A, B, bc, theta=th, **kw), fn(A, B, bg, theta=th, **kw)
                worst = max(worst, abs(a.value - g.value))
            a = hyq.eval_destructive_swap(A, B, bc, theta=th, shots=5000, use_averages=False)
            g = hyq.eval_destructive_swap(A, B, bg, theta=th, shots=5000, use_averages=False)
            check(a.value == g.value and a.var_re == g.var_re, "GPU method %d destructive COUNTS bitwise identical" % method)
    check(worst < TOL, "GpuNoiselessSim exact values == CPU (worst %.2e)" % worst)
    hw = Hardware.from_json(OURENSE)
    A2, B2 = hy(prep2, 2, 2), hy(prep2, 2, 2)
    th2 = [0.4, -0.7, 1.1, 0.25]
    with Compiler(hw) as comp, NoisySim(hw, comp, seed=5, method=_abi.HYQ_SIM_SUPEROP_2N, cp_policy=_abi.HYQ_CP_CLIP_AER) as nc, \
            GpuNoisySim(hw, comp, seed=5, method=_abi.HYQ_SIM_SUPEROP_2N, cp_policy=_abi.HYQ_CP_CLIP_AER) as ng:
        a, g = hyq.eval_destructive_swap(A2, B2, nc, theta=th2), hyq.eval_destructive_swap(A2, B2, ng, theta=th2)
        check(abs(a.value - g.value) < TOL, "GpuNoisySim SUPEROP_2N destructive SWAP == CPU |d| %.1e" % abs(a.value - g.value))
        a = hyq.eval_destructive_swap(A2, B2, nc, theta=th2, shots=4000, use_averages=False)
        g = hyq.eval_destructive_swap(A2, B2, ng, theta=th2, shots=4000, use_averages=False)
        check(a.value == g.value, "GpuNoisySim SUPEROP_2N COUNTS bitwise identical")
    print("  GPU: exact worst |d| %.2e; shot results bitwise identical" % worst)


def main() -> int:
    t0 = time.perf_counter()
    print("hyq primitives (r022a) — lib %s" % _abi.lib._name)
    for g in (gate_layout_and_owned, gate_hadamard, gate_overlap_matrix_swap, gate_helstrom_18q, gate_noisy_destructive,
              gate_errors, gate_gpu):
        g()
    print("test_primitives.py: %d checks, %d failures (%.2f s)" % (CHECKS, FAILS, time.perf_counter() - t0))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
