"""r027b: circuit cutting & entanglement forging (r027a include/hyq/cut.h) from Python, stdlib only.
Run: PYTHONPATH=py HYQ_LIB=build/libhyq.<so|dylib> python3 py/tests/test_cut.py
     (an interpreter with ffsim + numpy additionally runs gate_ffsim_real; without them it is skipped with a note)

  * gate_layout: HAVE_CUT_SYMBOLS, the 22 cut.h exports == the ctypes prototype table, all 7 struct sizes and every
    "offset N:" comment of cut.h == ctypes offsetof, header defaults read back through the init functions.
  * gate_track_b (multi-cut, K = 2, 3, 4 x k_cuts = 1, 2, 3, CZ / CX / RZZ / ECR / SWAP / cross-block PAULI_ROT cuts,
    shuffled non-contiguous partitions): CPM value == uncut RefStatevector <= 1e-12, and == an independent Python
    recombination over plan.subcircuit() bodies (REAL / IMAG Hadamard circuits measured as Z_anc (x) P) <= 1e-12;
    PlanInfo (ncut_ops, total_branches, max_exec_qubits) == the Python cut census; SPM_DIAG / SPM_CROSS / SPM_CUSTOM
    + NORM_TRACE; matrix elements vs dense; trace-PSD report; auto partition.
  * gate_track_a (forging, 8Q active space): blocked_jw_from_fermion_tensors == the r027a 185-term H8 table <= 1e-12;
    forged E(theta*) and its h matrix == an independent 2N-qubit superposition mirror <= 1e-12; Schrodinger ==
    Heisenberg == product prep; asymmetric U != V with bitstrings_B; occupations / XOR-offset helpers.
  * gate_bitwise (C == Py): C hyq_run == the Python hyq_run mirror (run_python_loop) bitwise for CutVQE (SPSA),
    CutBlockVQE (HOMOTOPY / PSR_GD) and ForgedVQE (COBYLA); cut / forged values bitwise equal through RefStatevector,
    PythonQpuBackend(forward_to), MuxBackend (round-robin + tightest fit), ParallelMultiQpuBackend and CircuitTap.
  * gate_mux: atomic budget (summed quote refuses before any inner backend runs), C MuxBackend and Python
    ParallelMultiQpuBackend partial-spend errors, concurrent execution, routing width checks.
  * gate_tools: CircuitTap widths <= max_exec_qubits; hyq.draw text / svg of plan.subcircuit(); ReadoutFix(
    max_exec_qubits) and ZNE(1, 3, 5) on the Ourense calibration; the offline mock cloud provider (and two of them
    behind ParallelMultiQpuBackend) within 4.5 sigma.
  * gate_ffsim_mock / gate_ffsim_real: the duck-typed adapter without ffsim (stdlib firewall subprocess: import hyq,
    hyq.cut, hyq.cut_ffsim never import numpy / scipy / qiskit / ffsim); with ffsim: every hop pair and orientation,
    symmetric / open-shell / U != V multireference_state_prod energies == hyq forged energies <= 1e-12.
  * gate_validation: Trap #47 / #38 / #48 option, enum, range, NaN parsing; C-side E_ARG / E_BUDGET; closed handles.
"""
from __future__ import annotations

import dataclasses
import importlib.util
import json
import math
import os
import random
import re
import subprocess
import sys
import threading
import time
import types
from pathlib import Path

import hyq
from hyq import HyqError, Observable, RefStatevector
from hyq import _abi
from hyq import cut
from hyq import cut_ffsim as cf
from hyq.algorithms import COBYLA, SPSA, Circuit, param, run_python_loop
from hyq.backends import PythonQpuBackend, forward_to

ROOT = Path(__file__).resolve().parents[2]
CUT_H = ROOT / "include" / "hyq" / "cut.h"
C_TEST = ROOT / "alg" / "tests" / "test_cut.c"
OURENSE = ROOT / "hardware_configs" / "ibmq-ourense-2019-09-29"
CHECKS = FAILS = 0
RNG = random.Random(0x027B)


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


def exact(backend, circ, terms, theta):
    """<P> for each (x, z) of terms on circ (exact backend)."""
    if not terms:
        return []
    m, _, _, _ = backend.eval_averages(circ, [Observable([(x, z, 1.0)]) for x, z in terms], theta=theta)
    return list(m)


def obs_value(backend, circ, O_terms, theta):
    return sum(c * v for (x, z, c), v in zip(O_terms, exact(backend, circ, [(x, z) for x, z, _ in O_terms], theta)))


# ------------------------------------------------------------------ the 8Q active-space benchmark (p027 sec. 3 / 5)
# 4 spatial modes, chemist's g with 8-fold symmetry: upper triangle of h and the 55 unique (pq|rs), pq >= rs.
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
E_FCI = -74.99542977
REFS = [0b0011, 0b0101, 0b1010]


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


def c_tables():
    """The r027a kill-gate H185 table and THETA_STAR from alg/tests/test_cut.c (read-only)."""
    src = C_TEST.read_text()
    blk = src[src.index("H185[185] = {"):]
    blk = blk[:blk.index("};")]
    num = lambda a: int(a, 16) if a.lower().startswith("0x") else int(a)
    rx = r"\{\s*(0x[0-9a-fA-F]+|\d+)[uUlL]*\s*,\s*(0x[0-9a-fA-F]+|\d+)[uUlL]*\s*,\s*([-+0-9.eE]+)\s*\}"
    H185 = {(num(a), num(b)): float(c) for a, b, c in re.findall(rx, blk)}
    seg = src[src.index("THETA_STAR[9] = {"):]
    seg = seg[seg.index("{") + 1:seg.index("};")]
    return H185, [float(v) for v in seg.replace("\n", " ").split(",")]


# ------------------------------------------------------------------ Track (b) helpers
_2Q = {_abi.GATES.index(g) for g in ("CX", "CZ", "ECR", "SWAP", "RZZ")}
G_SWAP, G_PR, G_RZZ = _abi.GATES.index("SWAP"), _abi.GATES.index("PAULI_ROT"), _abi.GATES.index("RZZ")
G_CZ, G_CX, G_ECR = _abi.GATES.index("CZ"), _abi.GATES.index("CX"), _abi.GATES.index("ECR")


def _angle(a, theta):
    return a.scale * theta[a.param] + a.shift if a.param >= 0 else a.shift


def bind(c, theta):
    """A parameter-free copy of c with every angle bound to theta."""
    out = Circuit(c.nqubits, 0)
    for op in c._ops:
        o = _abi.HyqOp.from_buffer_copy(op)
        for t in range(3):
            if o.a[t].param >= 0:
                o.a[t].shift, o.a[t].scale, o.a[t].param = _angle(o.a[t], theta), 0.0, -1
        out._ops.append(o)
    return out


def cut_census(ops, qb, theta):
    """[(S_g, [c_r])] of every cut op in op order (cut.h H5 table)."""
    out = []
    for o in ops:
        if o.gate in _2Q:
            if qb[o.q[0]] == qb[o.q[1]]:
                continue
        elif o.gate == G_PR:
            m = o.x | o.z
            if len({qb[q] for q in range(len(qb)) if m >> q & 1}) < 2:
                continue
        else:
            continue
        if o.gate in (G_CZ, G_CX):
            out.append((2, [complex(0.5, -0.5), complex(0.5, 0.5)]))
        elif o.gate in (G_RZZ, G_PR):
            t = _angle(o.a[0], theta)
            out.append((2, [complex(math.cos(0.5 * t), 0.0), complex(0.0, -math.sin(0.5 * t))]))
        elif o.gate == G_ECR:
            out.append((2, [complex(1 / math.sqrt(2), 0), complex(-1 / math.sqrt(2), 0)]))
        else:
            out.append((4, [complex(0.5, 0)] * 4))
    return out


def mirror_cut(plan, ops, qb, O_terms, theta, ref, pairs=None):
    """Independent Python CPM / SPM recombination: V = sum_(i,j) a_i conj(a_j) sum_m w_m prod_k z_k(i, j, P_m|k), with
    z from the public plan.subcircuit() REAL / IMAG Hadamard circuits measured as Z_anc (x) P|_k."""
    cen = cut_census(ops, qb, theta)
    T = 1
    for S, _ in cen:
        T *= S

    def amp(i):
        a, st = complex(1, 0), 1
        for S, c in cen:
            a *= c[(i // st) % S]
            st *= S
        return a

    K = plan.info.nblocks
    L = [[q for q in range(len(qb)) if qb[q] == k] for k in range(K)]

    def loc(k, m):
        return sum(((m >> q) & 1) << t for t, q in enumerate(L[k]))

    cache = {}

    def z_block(k, i, j):
        key = (k, i, j)
        if key in cache:
            return cache[key]
        nk = len(L[k])
        terms = sorted({(loc(k, x), loc(k, zz)) for x, zz, _ in O_terms})
        sub = plan.subcircuit(k, i, j, "real")
        if sub.nqubits == nk:  # equal local branches: unitary body
            vals = exact(ref, sub, [t for t in terms if t != (0, 0)], theta)
            it = iter(vals)
            res = {t: (complex(1, 0) if t == (0, 0) else complex(next(it), 0)) for t in terms}
        else:
            a = 1 << nk
            subi = plan.subcircuit(k, i, j, "imag")
            re_ = exact(ref, sub, [(x, zz | a) for x, zz in terms], theta)
            im_ = exact(ref, subi, [(x, zz | a) for x, zz in terms], theta)
            res = {t: complex(r, m) for t, r, m in zip(terms, re_, im_)}
        cache[key] = res
        return res

    V = complex(0, 0)
    for i, j in (pairs if pairs is not None else [(i, j) for i in range(T) for j in range(T)]):
        zs = [z_block(k, i, j) for k in range(K)]
        S = complex(0, 0)
        for x, zz, w in O_terms:
            pr = complex(w, 0)
            for k in range(K):
                pr *= zs[k][(loc(k, x), loc(k, zz))]
            S += pr
        V += amp(i) * amp(j).conjugate() * S
    return V, T, len(cen)


def rand_case(rng, K, kcuts, allow_swap=False):
    """(circuit, qubit_block, observable terms, theta) with exactly kcuts cut ops on a shuffled K-block partition."""
    sizes = [rng.choice((1, 2)) for _ in range(K)]
    qb = [k for k, s in enumerate(sizes) for _ in range(s)]
    rng.shuffle(qb)
    n = len(qb)
    if len(set(qb)) < 2:
        return rand_case(rng, K, kcuts, allow_swap)
    L = [[q for q in range(n) if qb[q] == k] for k in range(K)]
    P = 0
    c = Circuit(n, 3 * n + kcuts + 2)

    def layer():
        nonlocal P
        for q in range(n):
            g = rng.choice(("ry", "rz", "rx", "h", "sx"))
            if g in ("h", "sx"):
                getattr(c, g)(q)
            else:
                getattr(c, g)(q, param(P, rng.uniform(0.5, 1.5), rng.uniform(-0.3, 0.3)))
                P += 1
        for k in range(K):
            if len(L[k]) == 2 and rng.random() < 0.6:
                c.cx(L[k][0], L[k][1])

    for q in range(n):
        c.ry(q, param(P, 1.0, 0.2))
        P += 1
    kinds = ["cz", "cx", "rzz", "ecr", "pauli_rot"] + (["swap"] if allow_swap else [])
    for _ in range(kcuts):
        layer()
        a, b = rng.sample(range(K), 2)
        qa, qb_ = rng.choice(L[a]), rng.choice(L[b])
        kd = rng.choice(kinds)
        if kd == "rzz":
            c.rzz(qa, qb_, param(P, 1.0, 0.1))
            P += 1
        elif kd == "pauli_rot":
            sup = {qa, qb_} | ({rng.randrange(n)} if rng.random() < 0.5 else set())
            x = z = 0
            for q in sup:
                p_ = rng.choice("XYZ")
                if p_ in "XY":
                    x |= 1 << q
                if p_ in "YZ":
                    z |= 1 << q
            c.pauli_rot(param(P, 0.9, 0.05), x=x, z=z)
            P += 1
        else:
            getattr(c, kd)(qa, qb_)
    layer()
    c.nparams = P
    terms = [(0, 0, 0.3)]
    for _ in range(4):
        x = rng.getrandbits(n)
        z = rng.getrandbits(n)
        if x | z:
            terms.append((x, z, rng.uniform(-1, 1)))
    theta = [rng.uniform(-math.pi, math.pi) for _ in range(P)]
    return c, qb, terms, theta


# ================================================================== gates
def gate_layout():
    check(cut.HAVE_CUT_SYMBOLS, "HAVE_CUT_SYMBOLS (libhyq built with alg/src/cut.c + forge.c)")
    src = CUT_H.read_text()
    body = re.sub(r"/\*.*?\*/", "", src, flags=re.S)
    exports = set(re.findall(r"\b(hyq_(?:cut|forge)_\w+)\s*\(", body))
    check(len(exports) == 22 and exports == set(cut._SIGS), "22 cut.h exports == ctypes table (%d; diff %s)"
          % (len(exports), sorted(exports ^ set(cut._SIGS))))
    cls = {"hyq_forge_options": cut.HyqForgeOptions, "hyq_forge_eval_result": cut.HyqForgeEvalResult,
           "hyq_cut_plan_info": cut.HyqCutPlanInfo, "hyq_cut_options": cut.HyqCutOptions,
           "hyq_cut_eval_result": cut.HyqCutEvalResult, "hyq_cut_psd_report": cut.HyqCutPsdReport,
           "hyq_cut_block_opt_options": cut.HyqCutBlockOptOptions}
    nfield = 0
    for m in re.finditer(r"LP64 layout:[^\n]*?=\s*(\d+)\s*bytes.*?typedef struct\s*\{(.*?)\}\s*(hyq_\w+)\s*;", src, re.S):
        size, fields, name = int(m.group(1)), m.group(2), m.group(3)
        T = cls.get(name)
        check(T is not None and __import__("ctypes").sizeof(T) == size == cut.STRUCT_SIZES[T],
              "%s: header %d B == ctypes sizeof" % (name, size))
        for fm in re.finditer(r"(\w+)\s*(?:\[[^\]]*\])?\s*;\s*/\*\s*offset\s+(\d+)\s*:", fields):
            fname, off = fm.group(1), int(fm.group(2))
            got = getattr(T, fname, None)
            check(got is not None and got.offset == off, "%s.%s offset %d (ctypes %s)" % (name, fname, off,
                                                                                           got.offset if got else None))
            nfield += 1
    check(nfield >= 50, "parsed %d header offset comments" % nfield)
    note("layout: 22 exports, 7 structs, %d offsetof comments == ctypes" % nfield)
    cut._layout_check()
    o = cut.HyqCutOptions()
    _abi.lib.hyq_cut_options_init(__import__("ctypes").byref(o))
    check((o.struct_size, o.model, o.norm_mode, o.group_commuting, o.fold, o.deduplicate_local, o.seed)
          == (80, 1, 0, 1, 1, 1, 1), "hyq_cut_options_init defaults")
    f = cut.HyqForgeOptions()
    _abi.lib.hyq_forge_options_init(__import__("ctypes").byref(f))
    check(f.struct_size == 72 and f.picture == 1 and f.prep_kind == 1 and f.lambda_mode == 1 and f.spin_symmetric == 1,
          "hyq_forge_options_init defaults")


def gate_track_b():
    ref = RefStatevector(1)
    worst_u = worst_m = 0.0
    ncase = 0
    for K in (2, 3, 4):
        for kc in (1, 2, 3):
            for rep in range(3):
                c, qb, terms, th = rand_case(RNG, K, kc, allow_swap=(kc == 1 and rep == 2))
                O = Observable(terms)
                plan = cut.CutPlan(c, K, qb)
                ops = list(c._ops)
                r = cut.cut_eval_observable(plan, O, th, ref)
                u = obs_value(ref, c, terms, th)
                V, T, ncut = mirror_cut(plan, ops, qb, terms, th, ref)
                du, dm = abs(r.value - u), abs(r.value - V.real)
                worst_u, worst_m = max(worst_u, du), max(worst_m, dm, abs(V.imag))
                check(du <= 1e-12 and dm <= 1e-12 and abs(V.imag) <= 1e-12,
                      "K %d k_cuts %d: cut %.15f uncut %.15f mirror %s" % (K, kc, r.value, u, V))
                check(plan.info.ncut_ops == ncut == kc and plan.info.total_branches == T,
                      "census K %d: ncut %d/%d T %d/%d" % (K, plan.info.ncut_ops, ncut, plan.info.total_branches, T))
                wmax = max(plan.block_qubits) + (1 if kc else 0)
                check(plan.max_exec_qubits == wmax and r.terms_evaluated == T * T,
                      "max_exec_qubits %d (expect %d), terms %d" % (plan.max_exec_qubits, wmax, r.terms_evaluated))
                ncase += 1
                plan.close()
    note("Track (b) multi-cut: %d cases (K 2/3/4 x k_cuts 1/2/3): |cut - uncut| <= %.1e, |C - Py mirror| <= %.1e"
         % (ncase, worst_u, worst_m))
    # SPM models, trace normalization, custom pair sets, matrix elements, PSD report on one K = 3 case
    c, qb, terms, th = rand_case(random.Random(7), 3, 2)
    O = Observable(terms)
    plan = cut.CutPlan(c, 3, qb)
    ops = list(c._ops)
    T = plan.info.total_branches
    for model, prs in (("spm_diag", [(i, i) for i in range(T)]), ("spm_cross", [(i, j) for i in range(T) for j in range(T) if i != j]),
                       ("spm_custom", [(0, 0), (1, 2), (2, 1), (3, 3)])):
        kw = {"custom_pairs": prs} if model == "spm_custom" else {}
        r = cut.cut_eval_observable(plan, O, th, ref, model=model, **kw)
        V, _, _ = mirror_cut(plan, ops, qb, terms, th, ref, prs)
        check(abs(r.value - V.real) <= 1e-12 and r.terms_evaluated == len(prs), "%s value %.15f mirror %.15f" % (model, r.value, V.real))
        Vt, _, _ = mirror_cut(plan, ops, qb, [(0, 0, 1.0)], th, ref, prs)
        if abs(Vt.real) <= 1e-13:  # e.g. SPM_CROSS: the off-diagonal identity weights can cancel exactly
            e = raises(HyqError, cut.cut_eval_observable, plan, O, th, ref, model=model, norm="trace", **kw)
            check(rc_of(e) == _abi.HYQ_E_NUMERIC, "%s NORM_TRACE with Tr M = %.1e -> E_NUMERIC" % (model, Vt.real))
            note("%s: mirror Tr M = %.1e, NORM_TRACE refused with HYQ_E_NUMERIC as cut.h specifies" % (model, Vt.real))
            continue
        rt = cut.cut_eval_observable(plan, O, th, ref, model=model, norm="trace", **kw)
        check(abs(rt.trace_m - Vt.real) <= 1e-12 and abs(rt.value - V.real / Vt.real) <= 1e-11,
              "%s trace %.15f / %.15f" % (model, rt.trace_m, Vt.real))
    psd = cut.cut_check_trace_psd(plan, th, ref)
    check(psd.trace_m > 0 and psd.min_eigval <= psd.max_eigval and psd.gram_dim >= 1, "trace PSD report %s" % (psd,))
    # matrix element <0|U_a^dag O U_b|0> between two parameter points vs the dense statevector of the uncut circuit
    th2 = [t + 0.3 for t in th]
    me = cut.cut_eval_matrix_element(plan, th, plan, th2, ref, O)
    ov = cut.cut_eval_matrix_element(plan, th, plan, th2, ref)
    ua, ub = bind(c, th), bind(c, th2)
    dense = hyq.eval_overlap(ua, ub, ref).value  # the uncut r022a primitive (a different C code path)
    check(abs(complex(ov.value, ov.value_im) - dense) <= 1e-12, "overlap %s vs uncut %s" % (complex(ov.value, ov.value_im), dense))
    dme = hyq.eval_matrix_element(ua, ub, O, ref).value
    check(abs(complex(me.value, me.value_im) - dme) <= 1e-12, "matrix element %s vs uncut %s" % (complex(me.value, me.value_im), dme))
    note("SPM_DIAG / CROSS / CUSTOM (+ NORM_TRACE) == Python mirror; cut overlap / <a|O|b> == uncut primitives: %.1e / %.1e"
         % (abs(complex(ov.value, ov.value_im) - dense), abs(complex(me.value, me.value_im) - dme)))
    plan.close()
    # auto partition vs a brute-force minimum of the integer sum log2 S_g cost
    for _ in range(4):
        c, qb, terms, th = rand_case(RNG, 3, 3)
        n = c.nqubits
        ops = list(c._ops)
        qb_a, ncut = cut.cut_auto_partition(c, 3, 2)
        import itertools
        best = None
        for asg in itertools.product(range(3), repeat=n):
            if max(asg.count(k) for k in range(3)) > 2 or min(asg.count(k) for k in range(3)) == 0:
                continue  # hyq_cut_plan_new needs every block non-empty
            cost = sum(1 if S == 2 else 2 for S, _ in cut_census(ops, asg, [0.0] * max(1, c.nparams)))
            best = cost if best is None or cost < best else best
        got = sum(1 if S == 2 else 2 for S, _ in cut_census(ops, qb_a, [0.0] * max(1, c.nparams)))
        check(got == best and ncut == len(cut_census(ops, qb_a, [0.0] * max(1, c.nparams))) and max(qb_a.count(k) for k in range(3)) <= 2,
              "auto partition cost %d (brute force %d)" % (got, best))
    p = cut.CutPlan(c, 3, max_block_qubits=2)
    check(max(p.block_qubits) <= 2, "CutPlan auto partition")
    p.close()
    ref.close()


def forge_mirror(UA, thA, bitsA, H_terms, ref, UB=None, thB=None, bitsB=None):
    """Independent 2N-qubit mirror: h_nm from (|s_n> + |s_m>)/sqrt2 superpositions under U (x) V, then min eig."""
    N = UA.nqubits
    UB = UA if UB is None else UB
    thB = thA if thB is None else thB
    bitsB = bitsA if bitsB is None else bitsB
    PA = UA.nparams
    s = [a | (b << N) for a, b in zip(bitsA, bitsB)]
    k = len(s)
    ops_a = UA.ops if hasattr(UA, "ops") and not isinstance(UA, Circuit) else list(UA._ops)
    ops_b = UB.ops if hasattr(UB, "ops") and not isinstance(UB, Circuit) else list(UB._ops)

    def shifted(op, off, poff):
        o = _abi.HyqOp.from_buffer_copy(op)
        for t in range(2):
            if o.q[t] >= 0:
                o.q[t] += off
        o.x, o.z = o.x << off, o.z << off
        for t in range(3):
            if o.a[t].param >= 0:
                o.a[t].param += poff
        return o

    def energy(prep):
        c = Circuit(2 * N, PA + UB.nparams)
        prep(c)
        c._ops += [shifted(o, 0, 0) for o in ops_a] + [shifted(o, N, PA) for o in ops_b]
        return obs_value(ref, c, H_terms, list(thA) + list(thB))

    def basis(sn):
        def prep(c):
            for q in range(2 * N):
                if sn >> q & 1:
                    c.x(q)
        return prep

    def sup(sn, sm):
        d = next(q for q in range(2 * N) if not (sn >> q & 1) and (sm >> q & 1))

        def prep(c):
            for q in range(2 * N):
                if sn >> q & 1:
                    c.x(q)
            c.h(d)
            for q in range(2 * N):
                if q != d and ((sn ^ sm) >> q & 1):
                    c.cx(d, q)
        return prep

    h = [[0.0] * k for _ in range(k)]
    for n in range(k):
        h[n][n] = energy(basis(s[n]))
    for n in range(k):
        for m in range(n + 1, k):
            h[n][m] = h[m][n] = energy(sup(s[n], s[m])) - 0.5 * (h[n][n] + h[m][m])
    return jacobi_min(h), h


def jacobi_min(h):
    a = [row[:] for row in h]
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
    return min(a[i][i] for i in range(k))


def gate_track_a():
    H185, theta_star = c_tables()
    h1, g2 = tensors()
    t0 = time.time()
    H8 = cf.blocked_jw_from_fermion_tensors(h1, g2, E_CORE)
    dt = time.time() - t0
    got = {(x, z): c for x, z, c in H8.terms}
    keys = set(got) | set(H185)
    d = max(abs(got.get(k_, 0.0) - H185.get(k_, 0.0)) for k_ in keys)
    check(len(got) == 185 == len(H185) and d <= 1e-12, "blocked JW %d terms vs H185, max |diff| %.1e" % (len(got), d))
    note("blocked_jw_from_fermion_tensors: 185 terms == r027a H185 table, max |diff| %.1e (%.3f s, pure Python)" % (d, dt))
    ref = RefStatevector(1)
    U = cut.forge_hop_ansatz(4, 3)
    f = cut.forge_eval_energy(U, theta_star, REFS, H8, ref)
    Em, hm = forge_mirror(U, theta_star, REFS, H8.terms, ref)
    dh = max(abs(f.h_matrix[i][j] - hm[i][j]) for i in range(3) for j in range(3))
    check(abs(f.energy - Em) <= 1e-12 and dh <= 1e-12, "forged E(theta*) %.13f mirror %.13f (h diff %.1e)" % (f.energy, Em, dh))
    check(abs((f.energy - E_FCI) * 1e3 - 1.3112) <= 2e-4, "E(theta*) - E_FCI = %.4f mHa (r027a 1.3112)" % ((f.energy - E_FCI) * 1e3))
    note("G3.2 8Q active space: forged E(theta*) %.12f == 2N-qubit mirror %.12f (|dE| %.1e, |dh| %.1e); %.4f mHa above FCI"
         % (f.energy, Em, abs(f.energy - Em), dh, (f.energy - E_FCI) * 1e3))
    for kw in ({"picture": "heisenberg"}, {"prep": "product"}, {"group_commuting": False},
               {"skip_pauli_symmetries": False}):
        g = cut.forge_eval_energy(U, theta_star, REFS, H8, ref, **kw)
        check(abs(g.energy - f.energy) <= 1e-12, "%s %.13f vs %.13f" % (kw, g.energy, f.energy))
    # FIXED lambdas == lambda^T h lambda; forge_solve_lambdas == JACOBI
    lam = [0.9, -0.3, 0.1]
    nrm = math.sqrt(sum(v * v for v in lam))
    g = cut.forge_eval_energy(U, theta_star, REFS, H8, ref, lambdas=lam)
    q = sum(lam[i] * f.h_matrix[i][j] * lam[j] for i in range(3) for j in range(3)) / (nrm * nrm)
    check(abs(g.energy - q) <= 1e-11, "FIXED lambdas %.13f vs lambda^T h lambda %.13f" % (g.energy, q))
    E0, l0 = cut.forge_solve_lambdas(f.h_matrix)
    check(abs(E0 - f.energy) <= 1e-12 and abs(sum(v * v for v in l0) - 1) <= 1e-12, "forge_solve_lambdas")
    # asymmetric sectors: U != V, open-shell bitstrings_B (spin_symmetric = 0)
    rng = random.Random(11)
    UA, phA = cf.from_ffsim_hop_operator(types.SimpleNamespace(norb=4, interaction_pairs=[(0, 1), (1, 3), (0, 2)],
                                                               thetas=[rng.uniform(-3, 3) for _ in range(6)]))
    UB, phB = cf.from_ffsim_hop_operator(types.SimpleNamespace(norb=4, interaction_pairs=[(2, 3), (0, 3), (1, 2)],
                                                               thetas=[rng.uniform(-3, 3) for _ in range(5)]))
    bA, bB = cf.occupations_to_bitstrings([([0, 1], [0, 1]), ([0, 2], [1, 2]), ([1, 3], [0, 3])], 4)
    check(bA == [3, 5, 10] and bB == [3, 6, 9], "occupations_to_bitstrings %s %s" % (bA, bB))
    check(cf.xor_offset(bA, bB) is None and cf.xor_offset([3, 5], [6, 0]) == 5, "xor_offset (H3 caveat)")
    fa = cut.forge_eval_energy(UA, phA, bA, H8, ref, circuit_B=UB, theta_B=phB, bitstrings_B=bB, spin_symmetric=0)
    Ea, ha = forge_mirror(UA, phA, bA, H8.terms, ref, UB, phB, bB)
    dh = max(abs(fa.h_matrix[i][j] - ha[i][j]) for i in range(3) for j in range(3))
    check(abs(fa.energy - Ea) <= 1e-12 and dh <= 1e-12, "asym forged %.13f mirror %.13f (h %.1e)" % (fa.energy, Ea, dh))
    fp = cut.forge_eval_energy(UA, phA, bA, H8, ref, circuit_B=UB, theta_B=phB, bitstrings_B=bB, spin_symmetric=0,
                               prep="product")
    check(abs(fp.energy - fa.energy) <= 1e-12, "asym product prep %.13f vs %.13f" % (fp.energy, fa.energy))
    e = raises(HyqError, cut.forge_eval_energy, UA, phA, bA, H8, ref, circuit_B=UB, theta_B=phB, bitstrings_B=bB,
               spin_symmetric=0, picture="heisenberg")
    check(rc_of(e) == _abi.HYQ_E_ARG, "Heisenberg with U != V refused (cut.h H3: real U, V == U only)")
    note("U != V open-shell (bitstrings_B, spin_symmetric 0): forged %.12f == mirror (|dE| %.1e); product prep |dE| %.1e;"
         " Heisenberg refused (E_ARG, V == U only)" % (fa.energy, abs(fa.energy - Ea), abs(fp.energy - fa.energy)))
    # adapter round trip: the C EDDINS_CZ ansatz == from_ffsim_hop_operator with theta = -phi / 2 on (01)(23)(12)
    c2, ph2 = cf.from_ffsim_hop_operator(types.SimpleNamespace(norb=4, interaction_pairs=[(0, 1), (2, 3), (1, 2)],
                                                               thetas=[-t / 2 for t in theta_star]))
    f2 = cut.forge_eval_energy(c2, ph2, REFS, H8, ref)
    check(abs(f2.energy - f.energy) <= 1e-12, "adapter == C EDDINS_CZ at theta = -phi/2: %.13f vs %.13f" % (f2.energy, f.energy))
    gv, _ = cf.from_ffsim_hop_operator(types.SimpleNamespace(norb=4, interaction_pairs=[(0, 1)], thetas=[0.1, 0.2]),
                                       hop_variant="givens")
    check(gv.nops == 4 and c2.nops == 27, "givens variant drops CZ (%d ops), hop keeps it (%d)" % (gv.nops, c2.nops))
    # compile_forged_subcircuits: circuits only, and through the hyq compiler on the Ourense calibration
    subs = cf.compile_forged_subcircuits(U, REFS)
    check(len(subs) == 3 + 3 * 4 and all(s.circuit.nqubits == 4 and s.snapshot is None for s in subs),
          "compile_forged_subcircuits: %d sector circuits" % len(subs))
    if OURENSE.exists():
        hw = hyq.Hardware.from_json(OURENSE)
        subs = cf.compile_forged_subcircuits(U, REFS[:2], hw, phases=(0, 1), theta=theta_star, include_qasm3=True)
        ok = len(subs) == 4 and all(s.snapshot is not None and "OPENQASM 3" in (s.snapshot.qasm3 or "") for s in subs)
        check(ok, "compile_forged_subcircuits through hyq.Compiler(Ourense) + QASM 3")
        note("compile_forged_subcircuits: 4 Ourense snapshots (Compiler default backend_kind QISKIT_C -> built-in pass "
             "unless USE_QISKIT_C=1), 2Q counts %s" % [s.snapshot.two_qubit_count for s in subs])
    ref.close()


def _spsa(th):
    return SPSA(th, max_evals=60, seed=5)


def gate_bitwise():
    ref = RefStatevector(1)
    c, qb, terms, th = rand_case(random.Random(3), 3, 2)
    O = Observable(terms)
    plan = cut.CutPlan(c, 3, qb)
    a1, a2 = cut.CutVQE(plan, O, _spsa(th)), cut.CutVQE(plan, O, _spsa(th))
    r1, r2 = hyq.run(a1, ref), run_python_loop(a2, ref)
    cnt = lambda r: (r.cost.circuits, r.cost.shots, r.cost.two_qubit_gates)
    check(r1.values == r2.values and cnt(r1) == cnt(r2), "CutVQE: C hyq_run == Python loop bitwise (%s vs %s)" % (r1.values[0], r2.values[0]))
    e = cut.cut_eval_observable(plan, O, r1.values[1:], ref)
    check(e.value == r1.values[0] or e.value <= r1.values[0] + 1e-12, "CutVQE best value re-evaluates (%.17g vs %.17g)" % (e.value, r1.values[0]))
    b1 = cut.CutBlockVQE(plan, O, th, surrogate="homotopy", inner_opt="psr_gd", max_sweeps=3)
    b2 = cut.CutBlockVQE(plan, O, th, surrogate="homotopy", inner_opt="psr_gd", max_sweeps=3)
    s1, s2 = hyq.run(b1, ref), run_python_loop(b2, ref)
    check(s1.values == s2.values and cnt(s1) == cnt(s2) and b1.trajectory() == b2.trajectory(), "CutBlockVQE: C == Python loop bitwise")
    H185, theta_star = c_tables()
    H8 = cf.blocked_jw_from_fermion_tensors(*tensors(), core_energy=E_CORE)
    U = cut.forge_hop_ansatz(4, 3)
    t0 = [t + 0.05 for t in theta_star]
    f1 = cut.ForgedVQE(U, REFS, H8, COBYLA(t0, max_evals=40))
    f2 = cut.ForgedVQE(U, REFS, H8, COBYLA(t0, max_evals=40))
    q1, q2 = hyq.run(f1, ref), run_python_loop(f2, ref)
    check(q1.values == q2.values and cnt(q1) == cnt(q2) and f1.lambdas() == f2.lambdas(), "ForgedVQE: C == Python loop bitwise")
    note("C hyq_run == run_python_loop bitwise: CutVQE (SPSA 60) E %.12f, CutBlockVQE (HOMOTOPY 3 sweeps) E %.12f, "
         "ForgedVQE (COBYLA 40) E %.10f" % (r1.values[0], s1.values[0], q1.values[0]))
    # one evaluation through every routing layer: identical item results => identical recombination bits
    r0 = cut.cut_eval_observable(plan, O, th, ref)
    f0 = cut.forge_eval_energy(U, theta_star, REFS, H8, ref)
    w = plan.max_exec_qubits
    inner = [RefStatevector(1), RefStatevector(2)]
    layers = {"PythonQpuBackend(forward_to)": PythonQpuBackend(forward_to(ref)),
              "MuxBackend round-robin": cut.MuxBackend(inner),
              "MuxBackend tightest-fit": cut.MuxBackend(inner, max_qubits=[w - 1, 8], policy="tightest_fit"),
              "ParallelMultiQpuBackend": cut.ParallelMultiQpuBackend([RefStatevector(1), RefStatevector(2)]),
              "ParallelMultiQpuBackend tightest-fit": cut.ParallelMultiQpuBackend([RefStatevector(1), RefStatevector(2)],
                                                                                 max_qubits=[w - 1, 8], policy="tightest_fit"),
              "CircuitTap": hyq.CircuitTap(ref, max_circuits=4)}
    for name, be in layers.items():
        r = cut.cut_eval_observable(plan, O, th, be)
        g = cut.forge_eval_energy(U, theta_star, REFS, H8, be)
        check(r.value == r0.value and r.value_im == r0.value_im and g.energy == f0.energy and g.h_matrix == f0.h_matrix,
              "%s bitwise (%.17g vs %.17g; %.17g vs %.17g)" % (name, r.value, r0.value, g.energy, f0.energy))
        be.close()
    note("cut value and forged energy bitwise identical through %s" % ", ".join(layers))
    plan.close()


class Counting:
    """PythonQpuBackend over a C backend that counts items (and can fail / sleep)."""

    def __init__(self, inner, fail=False, sleep=0.0):
        self.items = self.calls = 0
        self.spans = []
        self.inner, self.fail, self.sleep = inner, fail, sleep
        fw = forward_to(inner)

        def ex(req):
            self.calls += 1
            t = time.time()
            if self.sleep:
                time.sleep(self.sleep)
            if self.fail:
                raise HyqError(_abi.HYQ_E_BACKEND, "injected device failure")
            self.items += req.nitems
            out = fw(req)
            self.spans.append((t, time.time(), threading.get_ident()))
            return out
        self.be = PythonQpuBackend(ex, max_retries=0)


def gate_mux():
    c, qb, terms, th = rand_case(random.Random(5), 2, 2)
    O = Observable(terms)
    plan = cut.CutPlan(c, 2, qb)
    for kind in ("MuxBackend", "ParallelMultiQpuBackend"):
        mk = cut.MuxBackend if kind == "MuxBackend" else cut.ParallelMultiQpuBackend
        # atomic budget: hyq_run quotes the whole request first and refuses before any inner backend runs
        a, b = Counting(RefStatevector(1)), Counting(RefStatevector(2))
        mux = mk([a.be, b.be])
        alg = cut.CutVQE(plan, O, _spsa(th))
        e = raises(HyqError, hyq.run, alg, mux, {"max_circuits": 3})
        check(rc_of(e) == _abi.HYQ_E_BUDGET and a.calls == b.calls == 0, "%s atomic budget (rc %d, inner calls %d/%d)"
              % (kind, rc_of(e), a.calls, b.calls))
        r = hyq.run(cut.CutVQE(plan, O, _spsa(th)), mux)
        check(a.items > 0 and b.items > 0 and r.cost.circuits > 0, "%s splits bodies over both backends (%d / %d items)"
              % (kind, a.items, b.items))
        mux.close()
        # partial spend: backend 1 fails after backend 0 ran
        a, b = Counting(RefStatevector(1)), Counting(RefStatevector(2), fail=True)
        mux = mk([a.be, b.be])
        e = raises(HyqError, cut.cut_eval_observable, plan, O, th, mux)
        msg = str(e)
        m = re.search(r"partial spend circuits=(\d+)", msg)
        check(isinstance(e, HyqError) and m is not None and int(m.group(1)) == a.items and a.items > 0,
              "%s partial spend reported (%s)" % (kind, msg[:300]))
        note("%s partial spend: %s" % (kind, msg[msg.find("inner backend"):][:150]))
        mux.close()
    # concurrency: two sleeping inner devices overlap in ParallelMultiQpuBackend, serialize in MuxBackend
    for kind, mk in (("Mux", cut.MuxBackend), ("Parallel", cut.ParallelMultiQpuBackend)):
        a, b = Counting(RefStatevector(1), sleep=0.25), Counting(RefStatevector(2), sleep=0.25)
        mux = mk([a.be, b.be])
        t = time.time()
        cut.cut_eval_observable(plan, O, th, mux)
        wall = time.time() - t
        (s0, e0, t0), (s1, e1, t1) = a.spans[0], b.spans[0]
        overlap = min(e0, e1) - max(s0, s1)
        if kind == "Parallel":
            check(overlap > 0.1 and t0 != t1, "ParallelMultiQpuBackend runs inner devices concurrently (overlap %.2f s)" % overlap)
        else:
            check(overlap <= 0.0, "MuxBackend runs inner backends in order (overlap %.2f s)" % overlap)
        note("%s over two 0.25 s devices: wall %.2f s (overlap %.2f s)" % (kind, wall, overlap))
        mux.close()
    # routing: no inner backend wide enough
    narrow = cut.ParallelMultiQpuBackend([RefStatevector(1)], max_qubits=[1])
    e = raises(HyqError, cut.cut_eval_observable, plan, O, th, narrow)
    check(isinstance(e, HyqError), "ParallelMultiQpuBackend width refusal")
    nm = cut.MuxBackend([RefStatevector(1)], max_qubits=[1])
    e = raises(HyqError, cut.cut_eval_observable, plan, O, th, nm)
    check(isinstance(e, HyqError), "MuxBackend width refusal")
    # shared-state lanes (Python analogue of r027a BLOCKER-01): aliased / wrapped backends never run concurrently
    ref = RefStatevector(3)
    v0 = cut.cut_eval_observable(plan, O, th, ref).value
    z = hyq.ZNE(ref, (1, 3))
    for label, bs in (("aliased [sim, sim]", [ref, ref]), ("ZNE(sim) + sim", [z, ref])):
        pm = cut.ParallelMultiQpuBackend(bs)
        check(pm.lanes[0] == pm.lanes[1], "%s share one lane %r" % (label, pm.lanes))
        v = cut.cut_eval_observable(plan, O, th, pm).value
        check(abs(v - v0) <= 1e-12, "%s value == single backend (%.2e)" % (label, abs(v - v0)))
        pm.close()
    indep = cut.ParallelMultiQpuBackend([RefStatevector(1), RefStatevector(2)])
    check(indep.lanes[0] != indep.lanes[1], "independent backends get separate lanes %r" % indep.lanes)
    indep.close()
    a, b = Counting(RefStatevector(1), sleep=0.25), Counting(RefStatevector(2), sleep=0.25)
    pm = cut.ParallelMultiQpuBackend([a.be, b.be], serialize=True)
    cut.cut_eval_observable(plan, O, th, pm)
    (s0, e0, _), (s1, e1, _) = a.spans[0], b.spans[0]
    check(min(e0, e1) - max(s0, s1) <= 0.0 and pm.lanes == [0, 0], "serialize=True runs inner backends in order")
    pm.close()
    check(isinstance(raises(TypeError, cut.ParallelMultiQpuBackend, [ref], serialize=1), TypeError), "serialize type")
    z.close()
    ref.close()
    narrow.close()
    nm.close()
    plan.close()


def gate_tools():
    ref = RefStatevector(1)
    c, qb, terms, th = rand_case(random.Random(9), 3, 2)
    O = Observable(terms)
    plan = cut.CutPlan(c, 3, qb)
    tap = hyq.CircuitTap(ref, max_circuits=256)
    cut.cut_eval_observable(plan, O, th, tap)
    widths = sorted({s.nqubits for s in tap.circuits})
    check(widths and max(widths) <= plan.max_exec_qubits, "CircuitTap widths %s <= max_exec_qubits %d" % (widths, plan.max_exec_qubits))
    sub = plan.subcircuit(0, 0, 1, "real")
    txt, svg = sub.draw("text"), hyq.draw(sub.to_circuit().snapshot(), "svg")
    svg2 = hyq.draw(tap.circuits[0], "svg")
    check(isinstance(txt, str) and "q0" in txt and svg.lstrip().startswith("<") and svg2.lstrip().startswith("<"),
          "sub.draw('text'), hyq.draw(sub.to_circuit().snapshot(), 'svg') and hyq.draw(tap snapshot)")
    print("  block 0 sub-circuit, branch pair (0, 1), REAL part:")
    print("\n".join("    " + ln for ln in txt.splitlines()))
    tap.close()
    # ZNE on a noiseless backend is the identity; ReadoutFix(max_exec_qubits) and ZNE(1,3,5) on Ourense
    z = hyq.ZNE(ref, (1, 3, 5))
    r0, rz = cut.cut_eval_observable(plan, O, th, ref), cut.cut_eval_observable(plan, O, th, z)
    check(abs(rz.value - r0.value) <= 1e-10, "noiseless ZNE == raw (%.2e)" % abs(rz.value - r0.value))
    z.close()
    if OURENSE.exists() and plan.max_exec_qubits <= 5:
        hw = hyq.Hardware.from_json(OURENSE)
        with hyq.Compiler(hw) as comp:
            with hyq.NoisySim(hw, comp, seed=9, method=_abi.HYQ_SIM_SUPEROP_2N, cp_policy=_abi.HYQ_CP_CLIP_AER) as dm:
                En = cut.cut_eval_observable(plan, O, th, dm).value
                m = plan.max_exec_qubits
                ro_u, ro_d = list(hw.struct.ro_u[:m]), list(hw.struct.ro_d[:m])
                # the target of ReadoutFix is the same noisy channel with ro_u = ro_d = 0 (same compiler => same layout)
                d0 = json.loads(Path(OURENSE / "hardware.json").read_text())
                d0["ro_u"], d0["ro_d"] = [0.0] * len(d0["ro_u"]), [0.0] * len(d0["ro_d"])
                with hyq.NoisySim(hyq.Hardware(d0, "ourense-ro0"), comp, seed=9, method=_abi.HYQ_SIM_SUPEROP_2N,
                                  cp_policy=_abi.HYQ_CP_CLIP_AER) as dm0:
                    E0 = cut.cut_eval_observable(plan, O, th, dm0).value
                with hyq.ReadoutFix(dm, ro_u, ro_d, m) as fx:
                    r = cut.cut_eval_observable(plan, O, th, fx, shots_per_group=20000)
                    sd = math.sqrt(max(r.variance, 0.0))
                    check(bool(r.flags & _abi.HYQ_FLAG_MITIGATED) and abs(r.value - E0) <= 4 * sd,
                          "ReadoutFix(max_exec_qubits = %d) %.4f +- %.4f vs readout-free noisy %.4f" % (m, r.value, sd, E0))
                    note("Ourense SUPEROP_2N cut value %.4f (readout-free %.4f, noiseless %.4f); ReadoutFix(%d), 20000 "
                         "shots: %.4f +- %.4f = %.2f sigma from readout-free (narrower %d-qubit bodies included)"
                         % (En, E0, r0.value, m, r.value, sd, abs(r.value - E0) / sd, min(widths)))
                with hyq.ZNE(dm, (1, 3, 5)) as zn:
                    r = cut.cut_eval_observable(plan, O, th, zn)
                    check(bool(r.flags & _abi.HYQ_FLAG_MITIGATED) and math.isfinite(r.value), "ZNE(1,3,5) cut eval")
                    note("Ourense ZNE(1,3,5) cut value %.4f (raw %.4f, noiseless %.4f)" % (r.value, En, r0.value))
                f = cut.forge_eval_energy(cut.forge_hop_ansatz(2, 1), [0.3] * cut.forge_hop_ansatz_nparams(2, 1), [1, 2],
                                          Observable([(0, 5, 1.0), (3, 0, 0.5), (12, 0, 0.5), (0, 0, -0.1)]), dm)
                check(math.isfinite(f.energy) and (f.flags & cut.HYQ_FORGE_FLAG_NOISY_JACOBI_BIAS) == 0, "noisy exact forging")
    # the offline mock cloud provider; two of them behind ParallelMultiQpuBackend
    import hyq.providers as hp
    exact_v = cut.cut_eval_observable(plan, O, th, ref).value
    g = hp.get_provider("mock", sim_backend=RefStatevector(3), mitigation_owner="hyq", sleep_fn=lambda s: None)
    r = cut.cut_eval_observable(plan, O, th, g, shots_per_group=4000)
    sig = abs(r.value - exact_v) / math.sqrt(r.variance)
    check(sig <= 4.5 and not (r.flags & _abi.HYQ_FLAG_EXACT), "mock provider %.2f sigma" % sig)
    g2 = hp.get_provider("mock", sim_backend=RefStatevector(4), mitigation_owner="hyq", sleep_fn=lambda s: None)
    par = cut.ParallelMultiQpuBackend([g, g2])
    r2 = cut.cut_eval_observable(plan, O, th, par, shots_per_group=4000)
    sig2 = abs(r2.value - exact_v) / math.sqrt(r2.variance)
    check(sig2 <= 4.5, "two mock providers behind ParallelMultiQpuBackend %.2f sigma" % sig2)
    note("mock cloud (4000 shots/group): %.4f +- %.4f (%.2f sigma); 2 mock QPUs in parallel %.4f +- %.4f (%.2f sigma); exact %.4f"
         % (r.value, math.sqrt(r.variance), sig, r2.value, math.sqrt(r2.variance), sig2, exact_v))
    par.close()
    g.close()
    g2.close()
    plan.close()
    ref.close()


FIREWALL = r"""
import sys
BLOCK = ("numpy", "scipy", "qiskit", "ffsim")
class Firewall:
    def find_spec(self, name, path=None, target=None):
        if name.split(".")[0] in BLOCK:
            raise ImportError("firewall: " + name)
        return None
sys.meta_path.insert(0, Firewall())
import types
import hyq
assert "hyq.cut" in sys.modules and "hyq.cut_ffsim" not in sys.modules, "cut eager, cut_ffsim lazy"
from hyq import cut, cut_ffsim
H = cut_ffsim.blocked_jw_from_fermion_tensors([[1.0, 0.1], [0.1, 0.5]], [[[[0.2] * 2] * 2] * 2] * 2, 0.0)
U, phi = cut_ffsim.from_ffsim_hop_operator(types.SimpleNamespace(norb=2, interaction_pairs=[(0, 1)], thetas=[0.3]))
f = cut.forge_eval_energy(U, phi, [1, 2], H, hyq.RefStatevector(1))
bad = [m for m in sys.modules if m.split(".")[0] in BLOCK]
assert not bad, bad
print("FIREWALL-OK %d terms %.12f" % (len(H.terms), f.energy))
"""


def gate_ffsim_mock():
    env = dict(os.environ)
    env["PYTHONPATH"] = str(ROOT / "py")
    p = subprocess.run([sys.executable, "-c", FIREWALL], env=env, capture_output=True, text=True, timeout=120)
    check(p.returncode == 0 and "FIREWALL-OK" in p.stdout, "meta_path firewall subprocess: %s %s" % (p.stdout.strip(), p.stderr.strip()[-400:]))
    note("stdlib firewall (numpy / scipy / qiskit / ffsim blocked): import hyq + hyq.cut + hyq.cut_ffsim, blocked JW, "
         "adapter and forging run: %s" % p.stdout.strip())
    NS = types.SimpleNamespace
    check(isinstance(raises(NotImplementedError, cf.from_ffsim_hop_operator,
                            NS(norb=3, interaction_pairs=[(0, 1)], thetas=[0.1], final_rotation=[[1]])),
                     NotImplementedError), "extra operator field (final basis rotation) refused")
    check(cf.from_ffsim_hop_operator(NS(norb=3, interaction_pairs=[(0, 1)], thetas=[0.1], final_rotation=None))[1] == [0.2],
          "extra operator field left None is accepted")
    for bad in (NS(norb=3, interaction_pairs=[(0, 0)], thetas=[0.1]), NS(norb=3, interaction_pairs=[(0, 3)], thetas=[0.1]),
                NS(norb=3, interaction_pairs=[], thetas=[0.1]), NS(norb=1, interaction_pairs=[(0, 1)], thetas=[0.1])):
        check(isinstance(raises((ValueError, TypeError), cf.from_ffsim_hop_operator, bad), (ValueError, TypeError)),
              "bad hop operator %r refused" % (bad,))
    check(isinstance(raises(TypeError, cf.from_ffsim_hop_operator, object()), TypeError), "non-operator refused")
    for t in (float("nan"), float("inf"), 1e308):
        e = raises((HyqError, ValueError), cf.from_ffsim_hop_operator, NS(norb=3, interaction_pairs=[(0, 1)], thetas=[t]))
        check(isinstance(e, (HyqError, ValueError)), "hop theta %r refused (Trap #48; %r)" % (t, e))
    check(isinstance(raises(ValueError, cf.blocked_jw_from_fermion_tensors, [[1.0, 0.0], [0.0]], [[[[0.0]]]]), ValueError),
          "ragged tensors refused")
    check(isinstance(raises(ValueError, cf.blocked_jw_from_fermion_tensors, [[True]], [[[[0.0]]]]), ValueError), "bool entries refused")
    check(isinstance(raises((ValueError, TypeError), cf.blocked_jw_from_fermion_tensors, [[0.0, 1j], [-1j, 0.0]],
                            [[[[0.0] * 2] * 2] * 2] * 2), (ValueError, TypeError)), "complex input refused")
    check(isinstance(raises(ValueError, cf.blocked_jw_from_fermion_tensors, [[0.0, 1.0], [0.0, 0.0]],
                            [[[[0.0] * 2] * 2] * 2] * 2), ValueError), "non-Hermitian h refused (imaginary Pauli weight)")
    check(isinstance(raises(ValueError, cf.occupations_to_bitstrings, [[0, 0]], 3), ValueError), "duplicate occupation refused")
    check(isinstance(raises(ValueError, cf.occupations_to_bitstrings, [[0, 3]], 3), ValueError), "occupation range")
    # two-mode sanity: blocked JW of a single hopping term against the hand result
    H = cf.blocked_jw_from_fermion_tensors([[0.0, 0.5], [0.5, 0.0]], [[[[0.0] * 2] * 2] * 2] * 2, 0.0)
    want = {(3, 0): 0.25, (3, 3): 0.25, (12, 0): 0.25, (12, 12): 0.25}
    got = {(x, z): c for x, z, c in H.terms}
    check(got == want, "h_01 hopping == 1/4 (XX + YY) per sector: %s" % got)


def gate_ffsim_real():
    if importlib.util.find_spec("ffsim") is None or importlib.util.find_spec("numpy") is None:
        note("ffsim / numpy not importable in %s: gate_ffsim_real skipped (run with an ffsim venv)" % sys.executable)
        return
    import itertools
    import numpy as np
    import ffsim
    from ffsim.variational.multireference import apply_unitary, slater_determinant
    try:
        from importlib.metadata import version as _ver
        fv = _ver("ffsim")
    except Exception:
        fv = getattr(ffsim, "__version__", "?")
    note("ffsim %s, numpy %s" % (fv, np.__version__))
    ref = RefStatevector(1)
    h1, g2 = (np.array(t) for t in tensors())
    H8 = cf.blocked_jw_from_fermion_tensors(h1, g2, E_CORE)  # numpy arrays, duck-typed
    mh = ffsim.MolecularHamiltonian(one_body_tensor=h1, two_body_tensor=g2, constant=E_CORE)
    lin = ffsim.linear_operator(mh, norb=4, nelec=(2, 2))
    worst = 0.0
    for occ in ([0, 1], [0, 2], [1, 3]):
        b = sum(1 << p for p in occ)
        for p, q in itertools.permutations(range(4), 2):
            op = ffsim.HopGateAnsatzOperator(norb=4, interaction_pairs=[(p, q)], thetas=[0.7])
            a = apply_unitary(slater_determinant(4, occ), op, norb=4, nelec=2)
            v = np.kron(a, a)
            e_ff = float(np.vdot(v, lin @ v).real)
            c, phi = cf.from_ffsim_hop_operator(op)
            e = cut.forge_eval_energy(c, phi, [b], H8, ref, lambdas=[1.0]).energy
            worst = max(worst, abs(e - e_ff))
    check(worst <= 1e-12, "single hop gates, all 12 orientations x 3 references: %.1e" % worst)
    note("hop gate (p, q) / (q, p), 3 references: |hyq - ffsim| <= %.1e" % worst)
    op = ffsim.HopGateAnsatzOperator(norb=4, interaction_pairs=[(0, 1)], thetas=[0.7])
    extra = [f.name for f in dataclasses.fields(op) if f.name not in ("norb", "interaction_pairs", "thetas")]
    if extra:  # ffsim's optional final basis rotation: refused, never silently dropped
        rot = dataclasses.replace(op, **{extra[0]: np.eye(4, dtype=complex)})
        check(isinstance(raises(NotImplementedError, cf.from_ffsim_hop_operator, rot), NotImplementedError),
              "real ffsim operator with %s set is refused" % extra[0])
    rng = np.random.default_rng(0x027B)
    cases = [("adjacent, closed shell", [(0, 1), (2, 3), (1, 2)], 9, None, [([0, 1], [0, 1]), ([0, 2], [0, 2]), ([1, 3], [1, 3])]),
             ("non-adjacent, closed shell", [(0, 2), (1, 3), (0, 3), (2, 1)], 8, None,
              [([0, 1], [0, 1]), ([0, 2], [0, 2]), ([2, 3], [2, 3]), ([1, 2], [1, 2])]),
             ("U != V, open shell", [(0, 1), (1, 3), (0, 2)], 6, 7, [([0, 1], [0, 1]), ([0, 2], [1, 2]), ([1, 3], [0, 3])]),
             ("U == V, open shell", [(0, 3), (1, 2), (0, 1)], 6, None, [([0, 1], [0, 1]), ([0, 2], [1, 3])])]
    for name, pairs, na, nb, occ in cases:
        tha = rng.uniform(-np.pi, np.pi, na)
        thb = tha if nb is None else rng.uniform(-np.pi, np.pi, nb)
        opa = ffsim.HopGateAnsatzOperator(norb=4, interaction_pairs=pairs, thetas=tha)
        opb = ffsim.HopGateAnsatzOperator(norb=4, interaction_pairs=pairs, thetas=thb)
        e_ff, _ = ffsim.multireference_state_prod(mh, (opa, opb), occ, norb=4, nelec=(2, 2))
        ca, pa = cf.from_ffsim_hop_operator(opa)
        cb, pb = cf.from_ffsim_hop_operator(opb)
        bA, bB = cf.occupations_to_bitstrings(occ, 4)
        if nb is None and bB is None:
            f = cut.forge_eval_energy(ca, pa, bA, H8, ref)
        else:
            f = cut.forge_eval_energy(ca, pa, bA, H8, ref, circuit_B=cb, theta_B=pb, bitstrings_B=bB, spin_symmetric=0)
        d = abs(f.energy - e_ff)
        check(d <= 1e-12, "%s: hyq %.13f ffsim %.13f" % (name, f.energy, e_ff))
        note("multireference_state_prod %-27s E %.12f, |hyq - ffsim| %.1e" % (name + ":", e_ff, d))
    # theta* of the r027a kill gate through ffsim: C EDDINS_CZ phi == ffsim theta = -phi / 2
    _, theta_star = c_tables()
    op = ffsim.HopGateAnsatzOperator(norb=4, interaction_pairs=[(0, 1), (2, 3), (1, 2)], thetas=-np.array(theta_star) / 2)
    e_ff, _ = ffsim.multireference_state_prod(mh, (op, op), [([0, 1], [0, 1]), ([0, 2], [0, 2]), ([1, 3], [1, 3])], norb=4, nelec=(2, 2))
    f = cut.forge_eval_energy(cut.forge_hop_ansatz(4, 3), theta_star, REFS, H8, ref)
    check(abs(f.energy - e_ff) <= 1e-12, "theta* through ffsim %.13f vs C forging %.13f" % (e_ff, f.energy))
    note("G3.2 theta* through ffsim.multireference_state_prod: %.12f (|d| %.1e vs C forging)" % (e_ff, abs(f.energy - e_ff)))
    # random 8-fold-symmetric tensors at N = 3 and 5 (nelec (1,2) / (2,2)) against ffsim's FCI-space operator
    for N, nel in ((3, (1, 1)), (5, (2, 2))):
        A = rng.normal(size=(N, N))
        h = (A + A.T) / 2
        Ls = [(B + B.T) / 2 for B in rng.normal(size=(N, N, N))]  # G = sum_k L_k (x) L_k: 8-fold symmetric and PSD,
        G = sum(np.einsum("pq,rs->pqrs", L_, L_) for L_ in Ls)      # as ffsim's single factorization assumes
        Hn = cf.blocked_jw_from_fermion_tensors(h, G, 0.25)
        mhn = ffsim.MolecularHamiltonian(one_body_tensor=h, two_body_tensor=G, constant=0.25)
        pairs = [(p, p + 1) for p in range(N - 1)] + [(0, N - 1)]
        op = ffsim.HopGateAnsatzOperator(norb=N, interaction_pairs=pairs, thetas=rng.uniform(-2, 2, 2 * len(pairs)))
        refs = [(list(o), list(o)) for o in list(itertools.combinations(range(N), nel[0]))[:3]]
        e_ff, _ = ffsim.multireference_state_prod(mhn, (op, op), refs, norb=N, nelec=nel)
        c, phi = cf.from_ffsim_hop_operator(op)
        bA, _ = cf.occupations_to_bitstrings(refs, N)
        f = cut.forge_eval_energy(c, phi, bA, Hn, ref)
        check(abs(f.energy - e_ff) <= 1e-11, "random N %d: hyq %.13f ffsim %.13f" % (N, f.energy, e_ff))
        # and one reference against ffsim's unfactorized FCI-space operator
        linn = ffsim.linear_operator(mhn, norb=N, nelec=nel)
        a_ = apply_unitary(slater_determinant(N, refs[0][0]), op, norb=N, nelec=nel[0])
        v = np.kron(a_, a_)
        e1 = float(np.vdot(v, linn @ v).real)
        f1 = cut.forge_eval_energy(c, phi, bA[:1], Hn, ref, lambdas=[1.0])
        check(abs(f1.energy - e1) <= 1e-11, "random N %d single reference: hyq %.13f ffsim %.13f" % (N, f1.energy, e1))
        note("random PSD N = %d tensors, %d terms: |hyq - multireference_state_prod| %.1e, |hyq - linear_operator| %.1e"
             % (N, len(Hn.terms), abs(f.energy - e_ff), abs(f1.energy - e1)))
    ref.close()


def gate_validation():
    ref = RefStatevector(1)
    c, qb, terms, th = rand_case(random.Random(2), 2, 1)
    O = Observable(terms)
    check(isinstance(raises((TypeError, ValueError), cut.CutPlan, c, True, qb), (TypeError, ValueError)), "nblocks bool")
    check(isinstance(raises(ValueError, cut.CutPlan, c, 1, qb), ValueError), "nblocks 1")
    check(isinstance(raises(ValueError, cut.CutPlan, c, 33, qb), ValueError), "nblocks 33")
    check(isinstance(raises((TypeError, ValueError), cut.CutPlan, c, 2, [True] + qb[1:]), (TypeError, ValueError)), "qubit_block bool")
    check(isinstance(raises(ValueError, cut.CutPlan, c, 2, qb[:-1]), ValueError), "qubit_block length")
    check(isinstance(raises(ValueError, cut.CutPlan, c, 2, [5] * len(qb)), ValueError), "qubit_block range")
    e = raises(HyqError, cut.CutPlan, c, 2, [0] * len(qb))
    check(rc_of(e) == _abi.HYQ_E_ARG, "empty block -> C E_ARG (%r)" % (e,))
    plan = cut.CutPlan(c, 2, qb)
    bad = list(th)
    bad[0] = float("nan")
    check(rc_of(raises(HyqError, cut.cut_eval_observable, plan, O, bad, ref)) == _abi.HYQ_E_NUMERIC, "NaN theta (Trap #48)")
    ov = Circuit(2, 1)
    ov.ry(0, param(0, 2.0, 0.0))
    ov.cz(0, 1)
    ovp = cut.CutPlan(ov, 2, [0, 1])
    for kw in ({}, {"shots_per_group": 64}):
        e = raises(HyqError, cut.cut_eval_observable, ovp, Observable([(0, 3, 1.0)]), [9e307], ref, **kw)
        check(rc_of(e) == _abi.HYQ_E_NUMERIC, "bound angle 2 * 9e307 overflows -> E_NUMERIC %s (Trap #48, r027a v2)" % kw)
    ovp.close()
    check(isinstance(raises(ValueError, cut.cut_eval_observable, plan, O, th[:-1], ref), ValueError), "theta length")
    check(isinstance(raises(ValueError, cut.cut_eval_observable, plan, O, th, ref, model="bogus"), ValueError), "model name")
    check(isinstance(raises(TypeError, cut.cut_eval_observable, plan, O, th, ref, model=True), TypeError), "model bool (Trap #47)")
    check(isinstance(raises(ValueError, cut.cut_eval_observable, plan, O, th, ref, group_commuting=2), ValueError), "switch 2")
    check(isinstance(raises((TypeError, ValueError), cut.cut_eval_observable, plan, O, th, ref, fold=True), (TypeError, ValueError)), "fold bool")
    check(isinstance(raises(ValueError, cut.cut_eval_observable, plan, O, th, ref, shots_per_group=-1), ValueError), "shots < 0 (Trap #38)")
    check(isinstance(raises(TypeError, cut.cut_eval_observable, plan, O, th, ref, model_kind=1), TypeError), "unknown option")
    check(isinstance(raises(TypeError, cut.cut_eval_observable, plan, O, th, ref, custom_pair_i=None), TypeError), "pointer field hidden")
    e = raises(HyqError, cut.cut_eval_observable, plan, O, th, ref, max_cut_terms=1)
    check(rc_of(e) == _abi.HYQ_E_BUDGET, "max_cut_terms 1 -> E_BUDGET (%r)" % (e,))
    e = raises(HyqError, cut.cut_eval_observable, plan, O, th, ref, model="spm_custom", custom_pairs=[(0, 0), (0, 0)])
    check(rc_of(e) == _abi.HYQ_E_ARG, "duplicate custom pairs -> E_ARG")
    check(isinstance(raises(ValueError, plan.subcircuit, 0, 0, plan.info.total_branches), ValueError), "branch range")
    check(rc_of(raises(HyqError, plan.subcircuit, 0, 0, 0, "imag")) == _abi.HYQ_E_ARG, "IMAG on equal branches -> E_ARG")
    check(isinstance(raises(TypeError, cut.cut_eval_observable, plan, terms, th, ref), TypeError), "observable type")
    check(isinstance(raises(TypeError, cut.cut_eval_observable, plan, O, th, object()), TypeError), "backend type")
    U = cut.forge_hop_ansatz(2, 1)
    tu = [0.1] * U.nparams
    Hs = Observable([(0, 5, 1.0)])
    check(isinstance(raises(ValueError, cut.forge_eval_energy, U, tu, [1, 4], Hs, ref), ValueError), "bitstring range")
    check(isinstance(raises(ValueError, cut.forge_eval_energy, U, tu, [1, 2], Hs, ref, lambdas=[1.0]), ValueError), "fixed lambda count")
    check(isinstance(raises(ValueError, cut.forge_eval_energy, U, tu, [1, 2], Hs, ref, spin_symmetric=2), ValueError), "spin_symmetric 2")
    check(isinstance(raises(TypeError, cut.forge_eval_energy, U, tu, [1, 2], Hs, ref, picture=True), TypeError), "picture bool")
    check(rc_of(raises(HyqError, cut.forge_eval_energy, U, [float("inf")] * U.nparams, [1, 2], Hs, ref)) == _abi.HYQ_E_NUMERIC, "inf theta")
    e = raises(HyqError, cut.forge_eval_energy, U, tu, [1, 2], Hs, ref, bitstrings_B=[1, 2])
    check(rc_of(e) == _abi.HYQ_E_ARG, "bitstrings_B with spin_symmetric 1 -> E_ARG (%r)" % (e,))
    check(rc_of(raises(HyqError, cut.forge_solve_lambdas, [[1.0, float("nan")], [0.0, 1.0]])) == _abi.HYQ_E_NUMERIC, "NaN h")
    check(isinstance(raises(ValueError, cut.forge_prep_phi_circuit, 2, 1, 2, 4), ValueError), "phase_p range")
    check(isinstance(raises(ValueError, cut.MuxBackend, []), ValueError), "empty mux")
    check(isinstance(raises(ValueError, cut.MuxBackend, [ref], max_qubits=[2, 3]), ValueError), "mux widths count")
    check(isinstance(raises(TypeError, cut.MuxBackend, [ref], policy=True), TypeError), "mux policy bool")
    # handles: closing the plan refuses further use; algorithms keep a borrowed plan alive (Trap #38 borrow counting)
    a = cut.CutVQE(plan, O, _spsa(th))
    plan.close()
    check(isinstance(raises(ValueError, plan.subcircuit, 0, 0, 0), ValueError), "closed plan guarded")
    r = hyq.run(a, ref)
    check(math.isfinite(r.values[0]), "CutVQE runs after its plan handle is closed (C deep copy)")
    with cut.CutPlan(c, 2, qb) as p2:
        check(not p2.closed, "with CutPlan")
    check(p2.closed, "CutPlan closed on exit")
    ref.close()


def reaudit_lanes(td, plan, O, th, exact_v):
    """r027b re-audit 1 NEW-BLOCKER-01 / NEW-NIT-01: a lane is thread-bound as a whole (never split between the calling
    thread and a worker), serialize=True is one thread, max_workers counts the calling thread, no idle pool."""
    import concurrent.futures as cfu
    import hyq.providers as hp
    me = threading.get_ident()
    k = [0]

    def sq(sim, name, **kw):
        m = hp.JobManifest(os.path.join(td, "%s-%d.sqlite" % (name, k[0])))
        k[0] += 1
        return m, hp.get_provider("mock", sim_backend=sim, mitigation_owner="hyq", manifest=m, sleep_fn=lambda s_: None, **kw)

    def sane(pm, label, runs=4):
        worst, err = 0.0, None
        for sd in range(runs):
            try:
                r = cut.cut_eval_observable(plan, O, th, pm, shots_per_group=4000, seed=11 + sd)
            except HyqError as e:  # a raced shared Compiler corrupts native circuits: the reply fails validation
                err = str(e)[:160]
                break
            worst = max(worst, abs(r.value - exact_v) / math.sqrt(r.variance))
        check(err is None and worst <= 4.5, "%s: %d shot runs within %.2f sigma of exact (no shared-state race)%s"
              % (label, runs, worst, "" if err is None else "; raised " + err))
    # repro 1: SQLite adapter over sim + sim itself -> one lane, both members thread-bound, values stay physical
    sim = RefStatevector(21)
    m, a = sq(sim, "shared")
    pm = cut.ParallelMultiQpuBackend([a, sim])
    check(pm.lanes[0] == pm.lanes[1] and pm._bound == [True, True],
          "[SQLite adapter(sim), sim]: one lane %r, bound %r (whole lane on the calling thread)" % (pm.lanes, pm._bound))
    sane(pm, "[SQLite adapter(sim), sim]")
    pm.close()
    for x in (a, m, sim):
        x.close()
    # repro 2: two adapters sharing one Compiler, only one with an SQLite manifest, serialize=True and not
    hw = hyq.Hardware.from_json(OURENSE) if OURENSE.exists() else None
    if hw is not None:
        with hyq.Compiler(hw) as comp:
            m, c1 = sq(RefStatevector(22), "comp", compiler=comp)
            c2 = hp.get_provider("mock", sim_backend=RefStatevector(23), mitigation_owner="hyq", compiler=comp,
                                 sleep_fn=lambda s_: None)
            for ser in (False, True):
                pm = cut.ParallelMultiQpuBackend([c1, c2], serialize=ser)
                check(pm.lanes == [0, 0] and pm._bound == [True, True],
                      "shared Compiler [SQLite, no manifest] serialize=%s: lanes %r bound %r" % (ser, pm.lanes, pm._bound))
                sane(pm, "shared Compiler serialize=%s" % ser, runs=2)
                pm.close()
            for x in (c1, c2, m):
                x.close()
    # repro 3: serialize=True with a Python-closure device runs on the calling thread, never beside the SQLite lane
    m, a = sq(RefStatevector(24), "ser")
    dev = Counting(RefStatevector(25), sleep=0.05)
    pm = cut.ParallelMultiQpuBackend([a, dev.be], serialize=True)
    cut.cut_eval_observable(plan, O, th, pm, shots_per_group=500, seed=1)
    check(pm._bound == [True, True] and dev.spans and all(t == me for _, _, t in dev.spans),
          "serialize=True + SQLite lane: the closure device ran on the calling thread only (%d calls)" % len(dev.spans))
    pm.close()
    # NEW-NIT-01: max_workers=1 never adds a worker beside the calling thread; the default still overlaps
    for mw, want in ((1, True), (None, False)):
        dev = Counting(RefStatevector(26), sleep=0.05)
        pm = cut.ParallelMultiQpuBackend([a, dev.be], max_workers=mw)
        cut.cut_eval_observable(plan, O, th, pm, shots_per_group=500, seed=2)
        on_caller = all(t == me for _, _, t in dev.spans)
        check(pm.lanes[0] != pm.lanes[1] and pm._bound == [True, False] and on_caller == want,
              "independent device beside an SQLite lane, max_workers=%s: %s" % (mw, "calling thread only" if want else
                                                                                "worker thread (concurrency kept)"))
        pm.close()
    made = []
    orig = cfu.ThreadPoolExecutor

    class Spy(orig):
        def __init__(self, *a_, **k_):
            made.append(1)
            super().__init__(*a_, **k_)
    cfu.ThreadPoolExecutor = Spy
    try:
        pm = cut.ParallelMultiQpuBackend([a], serialize=True)
        cut.cut_eval_observable(plan, O, th, pm, shots_per_group=500, seed=3)
        pm.close()
        n_idle = len(made)
        dev = Counting(RefStatevector(27))
        pm = cut.ParallelMultiQpuBackend([a, dev.be])
        cut.cut_eval_observable(plan, O, th, pm, shots_per_group=500, seed=4)
        pm.close()
    finally:
        cfu.ThreadPoolExecutor = orig
    check(n_idle == 0 and len(made) > 0, "no ThreadPoolExecutor when only the calling-thread lane has work (%d pools; "
          "%d with a worker lane)" % (n_idle, len(made) - n_idle))
    for x in (a, m):
        x.close()


def gate_audit():
    """Regressions for the r027b 03_polemos findings (BLOCKER-01..03, MEDIUM-01..05, NIT-01..03)."""
    import tempfile
    import hyq.providers as hp
    from hyq.optimizers import Adam
    ref = RefStatevector(1)
    c, qb, terms, th = rand_case(random.Random(5), 2, 2)
    O = Observable(terms)
    plan = cut.CutPlan(c, 2, qb)
    n = plan.nparams
    # BLOCKER-01: the optimizer dimension must equal the parameter count (C cannot see it)
    for bad in (n - 1, n + 7):
        check(isinstance(raises(ValueError, cut.CutVQE, plan, O, COBYLA([0.1] * bad)), ValueError),
              "CutVQE opt.n %d != nparams %d refused" % (bad, n))
    check(isinstance(raises(TypeError, cut.CutVQE, plan, O, Adam([0.1] * n)), TypeError), "CutVQE GradOpt -> TypeError")
    r = hyq.run(cut.CutVQE(plan, O, COBYLA(list(th), max_evals=20)), ref)
    check(math.isfinite(r.values[0]) and len(r.values) == 1 + n, "CutVQE with opt.n == nparams runs")
    U = cut.forge_hop_ansatz(4, 3)
    H8 = cf.blocked_jw_from_fermion_tensors(*tensors(), E_CORE)
    for kw, need in (({}, 9), ({"spin_symmetric": 0}, 18), ({"circuit_B": cut.forge_hop_ansatz(4, 1), "spin_symmetric": 0}, 12)):
        for bad in (need - 9 if need > 9 else 8, need + 5):
            check(isinstance(raises(ValueError, cut.ForgedVQE, U, REFS, H8, COBYLA([0.1] * bad), **kw), ValueError),
                  "ForgedVQE %s opt.n %d != %d refused" % (sorted(kw), bad, need))
        a = cut.ForgedVQE(U, REFS, H8, COBYLA([0.1] * need, max_evals=5), **kw)
        check(math.isfinite(hyq.run(a, ref).values[0]), "ForgedVQE %s opt.n %d runs" % (sorted(kw), need))
    # BLOCKER-02: retain rollback, inner close propagates, shared cloud state shares a lane
    live, dead = RefStatevector(2), RefStatevector(3)
    dead.close()
    check(isinstance(raises(ValueError, cut.ParallelMultiQpuBackend, [live, dead]), ValueError) and live._borrowers == 0,
          "[live, closed] init fails and releases live (borrowers %d)" % live._borrowers)
    live.close()
    check(live._raw is None, "live backend actually destroyed after the failed init")
    b0, b1 = RefStatevector(2), RefStatevector(3)
    pm = cut.ParallelMultiQpuBackend([b0, b1], max_qubits=[2, 6])
    b0.close()
    e = raises(ValueError, cut.cut_eval_observable, plan, O, th, pm)
    check(isinstance(e, ValueError) and "closed" in str(e), "closing an inner backend makes the parallel mux unusable")
    pm.close()
    check(b0._raw is None, "closed inner backend destroyed once the parallel mux is closed")
    b1.close()
    sim = RefStatevector(4)
    g1 = hp.get_provider("mock", sim_backend=sim, mitigation_owner="hyq", sleep_fn=lambda s_: None)
    g2 = hp.get_provider("mock", sim_backend=sim, mitigation_owner="hyq", sleep_fn=lambda s_: None)
    g3 = hp.get_provider("mock", sim_backend=RefStatevector(5), mitigation_owner="hyq", sleep_fn=lambda s_: None)
    pm = cut.ParallelMultiQpuBackend([g1, g2, g3])
    check(pm.lanes[0] == pm.lanes[1] != pm.lanes[2], "adapters sharing a transport simulator share a lane %r" % pm.lanes)
    pm.close()
    hw = hyq.Hardware.from_json(OURENSE) if OURENSE.exists() else None
    if hw is not None:
        with hyq.Compiler(hw) as comp:
            k1 = hp.get_provider("mock", sim_backend=RefStatevector(6), mitigation_owner="hyq", compiler=comp,
                                 sleep_fn=lambda s_: None)
            k2 = hp.get_provider("mock", sim_backend=RefStatevector(7), mitigation_owner="hyq", compiler=comp,
                                 sleep_fn=lambda s_: None)
            pm = cut.ParallelMultiQpuBackend([k1, k2])
            check(pm.lanes[0] == pm.lanes[1], "adapters sharing a Compiler share a lane %r" % pm.lanes)
            pm.close()
            k1.close()
            k2.close()
    # BLOCKER-03: SQLite WAL JobManifest-backed adapters (thread-bound connections) and crash-safe resume
    exact_v = cut.cut_eval_observable(plan, O, th, ref).value
    with tempfile.TemporaryDirectory() as td:
        def adapters():
            m1, m2 = hp.JobManifest(os.path.join(td, "q1.sqlite")), hp.JobManifest(os.path.join(td, "q2.sqlite"))
            a1 = hp.get_provider("mock", sim_backend=RefStatevector(8), mitigation_owner="hyq", manifest=m1,
                                 sleep_fn=lambda s_: None)
            a2 = hp.get_provider("mock", sim_backend=RefStatevector(9), mitigation_owner="hyq", manifest=m2,
                                 sleep_fn=lambda s_: None)
            return m1, m2, a1, a2
        m1, m2, a1, a2 = adapters()
        free = RefStatevector(10)
        pm = cut.ParallelMultiQpuBackend([a1, a2, free])
        r1 = cut.cut_eval_observable(plan, O, th, pm, shots_per_group=4000, seed=3)
        sig = abs(r1.value - exact_v) / math.sqrt(r1.variance)
        n1, n2 = len(m1), len(m2)
        check(sig <= 4.5 and n1 > 0 and n2 > 0, "ParallelMultiQpuBackend over 2 SQLite-manifest adapters: %.2f sigma, "
              "%d + %d jobs recorded" % (sig, n1, n2))
        pm.close()
        for x in (a1, a2, m1, m2):
            x.close()
        m1, m2, a1, a2 = adapters()  # a restarted process: same manifests, same request -> stored payloads
        pm = cut.ParallelMultiQpuBackend([a1, a2, free])
        r2 = cut.cut_eval_observable(plan, O, th, pm, shots_per_group=4000, seed=3)
        check(r2.value == r1.value and (len(m1), len(m2)) == (n1, n2),
              "resume from the SQLite manifests: identical value, 0 new jobs (%d + %d)" % (len(m1), len(m2)))
        pm.close()
        for x in (a1, a2, m1, m2, free):
            x.close()
        reaudit_lanes(td, plan, O, th, exact_v)
    # MEDIUM-01: cut_ffsim Trap #47 / #48 validation
    NS = types.SimpleNamespace
    bad_ops = [NS(norb=3, interaction_pairs=[(False, True)], thetas=[0.1]), NS(norb=3, interaction_pairs=[(0, 1)], thetas=[True]),
               NS(norb=2.9, interaction_pairs=[(0, 1)], thetas=[0.1]), NS(norb=3, interaction_pairs=[(0, 1.9)], thetas=[0.1]),
               NS(norb=3, interaction_pairs=[(0, 1)], thetas=["0.25"])]
    for op in bad_ops:
        check(isinstance(raises((TypeError, ValueError), cf.from_ffsim_hop_operator, op), (TypeError, ValueError)),
              "hop operator %r refused" % (op,))
    for args, kw in ((([[False, True]], 3), {}), (([[0.9, 1.9]], 3), {})):
        check(isinstance(raises((TypeError, ValueError), cf.occupations_to_bitstrings, *args, **kw), (TypeError, ValueError)),
              "occupations %r refused" % (args,))
    for args, kw in (((3, [(0, 0)], 1), {"cz": False}), ((3, [(False, True)], 1), {}), ((3, [], 1), {}),
                     ((3, [(0, 1)], 1), {"cz": 1})):
        check(isinstance(raises((TypeError, ValueError), cf.hop_circuit, *args, **kw), (TypeError, ValueError)),
              "hop_circuit %r %r refused" % (args, kw))
    for A, B in (([1], [3, 999]), ([False], [True]), ([], []), ([-1], [1])):
        check(isinstance(raises((TypeError, ValueError), cf.xor_offset, A, B), (TypeError, ValueError)),
              "xor_offset %r %r refused" % (A, B))
    h1, g2 = tensors()
    for kw in ({"core_energy": float("nan")}, {"core_energy": float("inf")}, {"tol": float("nan")}, {"tol": -1.0},
               {"core_energy": True}):
        check(isinstance(raises((TypeError, ValueError), cf.blocked_jw_from_fermion_tensors, h1, g2, **kw),
                         (TypeError, ValueError)), "blocked JW %r refused" % kw)
    # MEDIUM-02..04
    for v in (False, True, 0, 1):
        a = cut.CutBlockVQE(plan, O, list(th), polish_true_cost=v, max_sweeps=1)
        check(math.isfinite(hyq.run(a, ref).values[0]), "CutBlockVQE polish_true_cost=%r" % (v,))
    check(isinstance(raises(ValueError, cut.CutBlockVQE, plan, O, list(th), polish_true_cost=2), ValueError),
          "polish_true_cost=2 refused")
    check(isinstance(raises(ValueError, cut.cut_eval_observable, plan, O, th, ref, custom_pairs=[(0, 0)]), ValueError),
          "custom_pairs without model='spm_custom' refused")
    check(isinstance(raises(ValueError, cut.cut_eval_observable, plan, O, th, ref, model="spm_custom"), ValueError),
          "model='spm_custom' without custom_pairs refused")
    for pol in (999, -5, 0):
        check(isinstance(raises(ValueError, cut.ParallelMultiQpuBackend, [ref], policy=pol), ValueError),
              "ParallelMultiQpuBackend policy %d refused" % pol)
        check(isinstance(raises(ValueError, cut.MuxBackend, [ref], policy=pol), ValueError), "MuxBackend policy %d refused" % pol)
    # NIT-03: partial spend precedes a long inner error text
    class Loud:
        def __init__(self):
            def ex(req):
                raise HyqError(_abi.HYQ_E_BACKEND, "x" * 700)
            self.be = PythonQpuBackend(ex, max_retries=0)
    ok_be, loud = RefStatevector(11), Loud()
    pm = cut.ParallelMultiQpuBackend([ok_be, loud.be])
    e = raises(HyqError, cut.cut_eval_observable, plan, O, th, pm)
    msg = str(e)
    check(isinstance(e, HyqError) and msg.find("partial spend") >= 0 and msg.find("partial spend") < msg.find("xxx"),
          "partial spend reported before the inner error text")
    pm.close()
    ok_be.close()
    loud.be.close()
    plan.close()
    ref.close()


def main() -> int:
    t0 = time.time()
    for g in (gate_layout, gate_track_b, gate_track_a, gate_bitwise, gate_mux, gate_tools, gate_ffsim_mock,
              gate_ffsim_real, gate_validation, gate_audit):
        t = time.time()
        g()
        print("[%s] %.1f s" % (g.__name__, time.time() - t))
    print("test_cut.py: %d checks, %d failures (%.2f s)" % (CHECKS, FAILS, time.time() - t0))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
