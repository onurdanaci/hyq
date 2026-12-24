"""r020a gate for hyq.draw / hyq.tap and the Compiler / Backend inspection helpers (stdlib only; matplotlib optional).

Run: PYTHONPATH=py HYQ_LIB=build/libhyq.<ext> python3 py/tests/test_draw.py

K1 all 18 gate types render in text, SVG (parsed by ElementTree) and matplotlib (when installed); K2 no matplotlib
import anywhere but draw_mpl; K3 NativeSnapshot deep-copy immunity across 24 recompiles and Compiler close; K4
Compiler.to_qasm3 two-pass export and theta checks; K5 CircuitTap on VQE / QAOA / SKQD / HHL / QKernel (three
sample modes, inside and outside ZNE, hyq_run and the Python loop, peek_circuits, lifecycle); K6 eval_averages /
eval_counts agree with the algorithms' own items (< 1e-13 exact, 0.0 for same seed + request id + item position).
"""
from __future__ import annotations

import ctypes
import dataclasses
import io
import math
import os
import random
import subprocess
import sys
import types
import xml.etree.ElementTree as ET
from pathlib import Path

import hyq
from hyq import (COBYLA, HHL, QAOA, SKQD, VQE, ZNE, AngleExpr, Circuit, CircuitSnapshot, CircuitTap, Compiler,
                 Hardware, HyqError, NativeSnapshot, NoiselessSim, Observable, QKernel, RefStatevector, draw,
                 draw_svg, draw_text, param, peek_circuits, run, run_python_loop)
from hyq import _abi
from hyq.backends import PythonQpuBackend, forward_to
from hyq.draw import NANGLES, TWO_QUBIT_GATES, AffineAngle, SvgDrawing, _Grid, draw_mpl

ROOT = Path(__file__).resolve().parents[2]
HW = ROOT / "hardware_configs" / "ibmq-ourense-2019-09-29"
CHECKS = FAILS = 0


def check(ok: bool, msg: str) -> None:
    global CHECKS, FAILS
    CHECKS += 1
    if not ok:
        FAILS += 1
        print("FAIL: " + msg)


def raises(exc, fn, *a, **k):
    try:
        fn(*a, **k)
    except exc as e:  # noqa: PERF203
        return e
    return None


def all_gates() -> Circuit:
    c = Circuit(4, 3)
    c.h(0).x(1).y(2).z(3).s(0).sdg(1).sx(2)
    c.rx(0, param(0)).ry(1, 0.25).rz(2, param(1, 0.5, math.pi / 4)).prx(3, math.pi, param(2)).u3(0, 0.1, param(1), -math.pi / 2)
    c.cx(0, 2).cz(1, 3).ecr(2, 0).swap(1, 2).rzz(0, 3, param(2, 2.0, 0.0)).pauli_rot(param(0), x=0b1001, z=0b0011)
    return c


# ------------------------------------------------------------------ K1
def k1_render() -> None:
    c = all_gates()
    s = c.snapshot()
    check(c._frozen is None and s.circuit_id == c._content_id(), "snapshot does not freeze; id is the content hash")
    check(len({op.gate for op in s.ops}) == 18 and s.gate_counts()["PAULI_ROT"] == 1, "all 18 gate types present")
    txt = s.draw_text(fold_width=None)
    for name in ("[H]", "[X]", "[Y]", "[Z]", "[S]", "[SDG]", "[SX]", "[RX(θ[0])]", "[RY(0.25)]", "[RZ(0.5*θ[1]+π/4)]",
                 "[PRX(π,θ[2])]", "[U3(0.1,θ[1],-π/2)]", "(+)", "*", "[ECR]", "x", "[RZZ(2*θ[2])]", "[Y:P(θ[0])]", "[Z]"):
        check(name in txt, "text shows %s" % name)
    bound = c.draw("text", theta=[0.1, 0.2, 0.3], fold_width=None)
    check("[RX(0.1)]" in bound and "[RZZ(0.6)]" in bound and "θ" not in bound, "bound theta renders numbers")
    check("[RX]" in s.draw_text(show_params=False), "show_params=False drops angles")
    lines = draw_text(s, fold_width=60, show_params=False).split("\n")
    check(max(len(l) for l in lines) <= 60 and "" in lines, "fold_width=60 wraps into blocks within 60 columns")
    svg = s.draw_svg()
    root = ET.fromstring(svg)
    check(root.tag.endswith("svg") and len(root) > 40, "SVG parses (%d elements)" % len(root))
    for col in ("#4C72B0", "#8172B3", "#C44E52", "#55A868", "#222222", "#DD8452"):
        check(col in svg, "palette colour %s used" % col)
    evil = '<a&"b\'>'
    t = ET.fromstring(draw_svg(s, title=evil))
    check(any(e.text == evil for e in t.iter() if e.tag.endswith("text")), "title XML-escaped and recovered")
    trunc = ET.fromstring(draw_svg(s, max_cols=3))
    check(any((e.text or "").startswith("… +") for e in trunc.iter()), "max_cols truncation marker")
    check(s._repr_svg_() == svg and c._repr_svg_() == svg, "_repr_svg_ on snapshot and Circuit")
    check(isinstance(draw(s), str) and draw(s) == s.draw_text(), "auto outside IPython -> text")
    fake = types.ModuleType("IPython")
    fake.get_ipython = lambda: object()
    sys.modules["IPython"] = fake
    try:
        d = draw(s, max_cols=4, fold_width=40)
        check(isinstance(d, SvgDrawing) and d._repr_svg_().startswith("<svg") and repr(d) == s.draw_text(fold_width=40),
              "auto inside IPython -> SvgDrawing (svg + text repr)")
    finally:
        del sys.modules["IPython"]
    check(isinstance(raises(ValueError, draw, s, "png"), ValueError), "unknown output rejected")
    check(isinstance(raises(TypeError, draw, s, "auto", bogus=1), TypeError), "unknown auto option rejected")
    check(isinstance(raises(ValueError, draw_text, s, fold_width=0), ValueError), "fold_width 0 rejected")
    check(isinstance(raises(ValueError, draw_svg, s, max_cols=0), ValueError), "max_cols 0 rejected")
    check(isinstance(raises(TypeError, draw_text, s, show_params=1), TypeError), "show_params must be bool")
    check(isinstance(raises(ValueError, c.snapshot, [0.1]), ValueError), "theta length checked")
    check(isinstance(raises(ValueError, Circuit(1, 0).h(0).snapshot, [0.1]), ValueError), "theta on a parameter-free circuit rejected")
    check(isinstance(raises(dataclasses.FrozenInstanceError, setattr, s, "nqubits", 9), Exception), "snapshot is frozen")
    # tail: drawn after a dashed barrier, counted in metrics
    tail = Circuit(4, 0).h(0).sdg(1).h(1)
    st = c.snapshot(tail=tail)
    check(st.tail is not None and st.tail.circuit_id == tail._content_id() and "stroke-dasharray" in st.draw_svg()
          and ":" in st.draw_text() and st.gate_counts()["H"] == 3, "tail barrier + metrics")
    # angles
    check(str(AngleExpr(2, 0.5, math.pi / 4)) == "0.5*θ[2]+π/4" and str(AngleExpr(0)) == "θ[0]"
          and str(AngleExpr(-1, 0.0, math.pi / 2)) == "π/2" and str(AngleExpr(1, -1.0, -math.pi)) == "-θ[1]-π",
          "AngleExpr symbolic strings")
    check(AngleExpr(2, 0.5, 0.3).eval([0, 0, 0.7]) == 0.5 * 0.7 + 0.3 and AngleExpr(-1, 0.0, 1.5).eval() == 1.5
          and AngleExpr(1).eval() == "θ[1]", "AngleExpr.eval numeric / symbolic")
    check(isinstance(raises(ValueError, AngleExpr(3).eval, [0.1]), ValueError), "AngleExpr.eval index checked")
    aa = AffineAngle(((0, 0.5), (2, -1.0)), 0.25)
    check(aa.eval([0.2, 9.0, 0.1]) == 0.25 + 0.5 * 0.2 + -1.0 * 0.1 and str(aa) == "0.5*θ[0]-θ[2]+0.25", "AffineAngle")
    pr = [op for op in s.ops if op.gate == _abi.HYQ_PAULI_ROT][0]
    check(pr.qubits == (0, 1, 3) and pr.pauli == "YZX", "PAULI_ROT mask decode (x=1001, z=0011 -> Y Z . X)")
    # spans never cross: random circuits, every column's [lo, hi] spans are disjoint
    rng = random.Random(7)
    ok = True
    for _ in range(20):
        r = Circuit(6, 1)
        for _ in range(60):
            g = rng.randrange(18)
            a, b = rng.sample(range(6), 2)
            if g == _abi.HYQ_PAULI_ROT:
                r.pauli_rot(param(0), x=rng.randrange(1, 64), z=rng.randrange(64))
            elif g in TWO_QUBIT_GATES:
                r.add(g, a, b, [0.3] * NANGLES[g])
            else:
                r.add(g, a, -1, [0.3] * NANGLES[g])
        grid = _Grid(r.snapshot(), True, False)
        cols = {}
        for p in grid.placed:
            cols.setdefault(p.col, []).append((p.lo, p.hi))
        for spans in cols.values():
            spans.sort()
            ok &= all(spans[i][1] < spans[i + 1][0] for i in range(len(spans) - 1))
        ET.fromstring(draw_svg(r.snapshot()))
    check(ok, "column scheduler: multi-qubit spans never overlap (20 random 60-op circuits)")
    d3 = Circuit(3).h(0).h(0).cx(0, 1).h(2).cx(0, 2).snapshot()
    check(d3.depth == 4 and d3.two_qubit_count == 2 and Circuit(3).h(0).h(2).snapshot().depth == 1,
          "depth over acted-on qubits (spans do not inflate it)")
    # round trip through a C hyq_circuit keeps id and ops
    rt = CircuitSnapshot.from_hyq_circuit_ptr(s.to_c().ptr)
    check(rt == s, "to_c / from_hyq_circuit_ptr round trip")
    check(CircuitSnapshot.from_circuit(c.ptr) == c.snapshot(), "pointer and Circuit snapshots agree")
    # matplotlib tier (optional)
    try:
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
    except ImportError:
        print("  matplotlib not installed: mpl tier skipped")
        return
    fig, ax = s.draw_mpl(title="all gates")
    buf = io.BytesIO()
    fig.savefig(buf, format="png")
    check(len(ax.patches) > 20 and buf.tell() > 1000, "draw_mpl renders (%d patches)" % len(ax.patches))
    fig2, ax2 = plt.subplots()
    check(draw_mpl(st, ax=ax2) is ax2, "draw_mpl(ax=...) returns ax")
    plt.close(fig)
    plt.close(fig2)


# ------------------------------------------------------------------ K2
NO_MPL = r"""
import sys
sys.modules["matplotlib"] = None
from pathlib import Path
import hyq
from hyq import Circuit, Compiler, Hardware, VQE, COBYLA, Observable, RefStatevector, CircuitTap, param, run
c = Circuit(2, 1).ry(0, param(0)).cx(0, 1)
assert "(+)" in c.draw("text") and c.draw("svg").startswith("<svg")
with COBYLA([0.2], max_evals=5) as o, RefStatevector(1) as be, CircuitTap(be) as tap:
    run(VQE(c, Observable([("ZZ", 1.0)]), o), tap)
    assert tap.circuits and tap.circuits[0].draw_svg()
with Compiler(Hardware.from_json(Path(sys.argv[1]))) as comp:
    ns = comp.compile_snapshot(c, theta=[0.3], include_qasm3=True)
    assert ns.draw_svg().startswith("<svg") and ns.qasm3.startswith("OPENQASM 3")
try:
    c.draw("mpl")
    print("NO-IMPORTERROR")
except ImportError as e:
    print("OK" if "requires matplotlib" in str(e) else "BAD-MESSAGE " + str(e))
"""
PLAIN = "import sys, hyq\nhyq.Circuit(1).h(0).draw('svg')\nprint('matplotlib' in sys.modules)\n"


def k2_no_matplotlib() -> None:
    env = dict(os.environ)
    p = subprocess.run([sys.executable, "-c", NO_MPL, str(HW)], capture_output=True, text=True, env=env, timeout=300)
    check(p.returncode == 0 and p.stdout.strip() == "OK", "blocked matplotlib: text/svg/tap/compile work, mpl raises "
          "a clean ImportError (%r %r)" % (p.stdout.strip(), p.stderr.strip()[-300:]))
    p = subprocess.run([sys.executable, "-c", PLAIN], capture_output=True, text=True, env=env, timeout=120)
    check(p.stdout.strip() == "False", "import hyq + SVG never imports matplotlib (%r)" % p.stdout.strip())


# ------------------------------------------------------------------ K3
def variant(k: int) -> Circuit:
    c = Circuit(3, 2)
    for i in range(k % 4 + 1):
        c.ry(i % 3, param(i % 2, 1.0 + 0.1 * k, 0.01 * i)).cx(i % 3, (i + 1) % 3)
    return c.rzz(0, 2, param(1)).h(k % 3)


def k3_native_immunity() -> None:
    hw = Hardware.from_json(HW)
    base = Circuit(3, 2).h(0).ry(1, param(0)).cx(0, 2).rzz(1, 2, param(1, 2.0, 0.1)).pauli_rot(param(0), x=0b101, z=0b100)
    opts = dict(pauli_twirl_2q=1, dd_kind=_abi.HYQ_DD_XY4, dd_min_idle_us=0.0)
    comp = Compiler(hw, **opts)
    ns0 = comp.compile_snapshot(base, theta=[0.3, 0.4], fold=3, include_qasm3=True)
    sym = comp.compile_snapshot(base, fold=3)
    before = repr(ns0)
    check(ns0.total_idle_us > 0 and ns0.dd_count > 0 and ns0.folded_count > 0 and ns0.twirled_count > 0,
          "baseline exercises idle / DD / fold / twirl (%g us, %d DD, %d folded, %d twirled)"
          % (ns0.total_idle_us, ns0.dd_count, ns0.folded_count, ns0.twirled_count))
    check(ns0.body_id == base.id and ns0.layout and len(ns0.layout) == 3 and ns0.nlogical == 3, "body id + layout")
    check(any(isinstance(a, AffineAngle) and not a.is_constant for op in sym.ops for a in op.angles),
          "unbound native angles stay affine in theta")
    check(all(isinstance(a.eval(ns0.theta), float) for op in ns0.ops for a in op.angles), "bound theta evaluates")
    for k in range(24):
        comp.compile_snapshot(variant(k), fold=1 + 2 * (k % 3), twirl_instance=k, theta=[0.1 * k, -0.2 * k],
                              include_qasm3=bool(k % 2))
    comp.close()
    check(repr(ns0) == before, "NativeSnapshot unchanged after 24 recompiles + Compiler close (ops, layout, idle, qasm3)")
    with Compiler(hw, **opts) as fresh:
        check(fresh.compile_snapshot(base, theta=[0.3, 0.4], fold=3, include_qasm3=True) == ns0,
              "snapshot equals a fresh deterministic compile (no garbage copied)")
    txt = ns0.draw_text(show_idle=True, fold_width=None)
    check("q0 -> P" in txt and "{DD}" in txt and "{F}" in txt and "{T}" in txt and "us>" in txt,
          "native text: layout labels, DD / F / T badges, idle")
    svg = ns0.draw_svg(show_idle=True)
    ET.fromstring(svg)
    check("#CCB974" in svg and "#64B5CD" in svg and ">T<" in svg and "µs" in svg, "native SVG badges + idle")
    # a hand-built hyq_native with NULL idle_before / op_flags reads as zeros
    g = (ctypes.c_int32 * 2)(_abi.HYQ_RZ, _abi.HYQ_CX)
    q0, q1 = (ctypes.c_int32 * 2)(1, 1), (ctypes.c_int32 * 2)(-1, 0)
    ab, ptr = (ctypes.c_int32 * 2)(0, -1), (ctypes.c_int32 * 2)(0, 2)
    idx, coef, off = (ctypes.c_int32 * 2)(0, 1), (ctypes.c_double * 2)(0.5, -1.0), (ctypes.c_double * 1)(0.25)
    lay = (ctypes.c_int32 * 2)(1, 0)
    P = ctypes.POINTER
    nat = _abi.HyqNative(2, 2, 2, 1, 2, ctypes.cast(g, P(ctypes.c_int32)), ctypes.cast(q0, P(ctypes.c_int32)),
                         ctypes.cast(q1, P(ctypes.c_int32)), ctypes.cast(ab, P(ctypes.c_int32)), None, None,
                         ctypes.cast(ptr, P(ctypes.c_int32)), ctypes.cast(idx, P(ctypes.c_int32)),
                         ctypes.cast(coef, P(ctypes.c_double)), ctypes.cast(off, P(ctypes.c_double)),
                         ctypes.cast(lay, P(ctypes.c_int32)))
    hn = NativeSnapshot.from_native_ptr(ctypes.pointer(nat))
    check(hn.ops[0].idle_before == (0.0, 0.0) and hn.ops[1].op_flags == 0 and hn.total_idle_us == 0.0
          and hn.ops[0].angles == (AffineAngle(((0, 0.5), (1, -1.0)), 0.25),) and hn.ops[1].qubits == (1, 0)
          and hn.layout == (1, 0) and hn.two_qubit_count == 1, "NULL idle_before / op_flags -> 0; CSR angles copied")
    nat.nangles = 0
    check(isinstance(raises(ValueError, NativeSnapshot.from_native_ptr, ctypes.pointer(nat)), ValueError),
          "angle index beyond nangles rejected")


# ------------------------------------------------------------------ K4
def k4_qasm3() -> None:
    hw = Hardware.from_json(HW)
    big = Circuit(3, 2)
    for i in range(200):
        big.ry(i % 3, param(i % 2, 1.0, 0.001 * i)).cx(i % 3, (i + 1) % 3)
    with Compiler(hw) as comp:
        q = comp.to_qasm3(big, theta=[0.3, -0.7])
        check(q.startswith("OPENQASM 3") and len(q) > 16384 and "\0" not in q, "to_qasm3: header, %d bytes (two-pass)" % len(q))
        check(q == comp.compile_snapshot(big, theta=[0.3, -0.7], include_qasm3=True).qasm3, "to_qasm3 == compile_snapshot qasm3")
        check(q != comp.to_qasm3(big, theta=[0.31, -0.7]), "theta is bound into the export")
        e = raises(ValueError, comp.to_qasm3, big)
        check(e is not None and "theta is required" in str(e), "missing theta rejected before compiling")
        check(isinstance(raises(ValueError, comp.to_qasm3, big, theta=[0.1]), ValueError), "short theta rejected")
        check(isinstance(raises(ValueError, comp.compile_snapshot, big, include_qasm3=True), ValueError),
              "include_qasm3 without theta rejected")
        e = raises(HyqError, comp.to_qasm3, big, theta=[float("nan"), 0.0])
        check(e is not None and e.rc == _abi.HYQ_E_ARG, "non-finite theta -> HYQ_E_ARG from C (%s)" % e)
        free = Circuit(2, 0).h(0).cx(0, 1)
        check(comp.to_qasm3(free).startswith("OPENQASM 3") and comp.layout(free) == list(comp.compile_snapshot(free).layout),
              "parameter-free export needs no theta; layout()")
        check(isinstance(raises(ValueError, comp.to_qasm3, free, theta=[0.1]), ValueError), "theta on parameter-free rejected")
        check(isinstance(raises(ValueError, comp.compile_snapshot, free, fold=0), ValueError), "fold 0 rejected")
        d = comp.draw(free, output="text")
        check("q0 -> P" in d, "Compiler.draw text")
    check(isinstance(raises(ValueError, comp.to_qasm3, free), ValueError), "closed Compiler refuses")


# ------------------------------------------------------------------ K5 + K6
H2 = Observable([("ZZ", 1.0), ("XI", 0.5), ("IZ", -0.3)])
ANS = lambda: Circuit(2, 2).ry(0, param(0)).ry(1, param(1)).cx(0, 1)  # noqa: E731
A_PAULI = [("II", 1.5), ("ZI", 0.3), ("IX", 0.2)]
FM = lambda: Circuit(1, 2).ry(0, param(0)).rz(0, param(1))  # noqa: E731
X6 = [[0.1, 0.2], [-0.4, 0.5], [0.7, -0.3], [0.2, 0.9], [-0.6, 0.1], [1.1, -0.8]]
Y6 = [1.0, -1.0, 1.0, -1.0, 1.0, -1.0]
M4 = Observable([(0, 0b0011, 1.0), (0, 0b0110, 1.0), (0, 0b1100, 1.0), (0, 0b1001, 1.0), (0, 0b0101, 0.7)])


def mk(name, shots=True):
    if name == "VQE":
        return VQE(ANS(), H2, COBYLA([0.1, 0.2], max_evals=25), shots_per_group=500 if shots else 0, seed=5)
    if name == "QAOA":
        return QAOA(4, M4, COBYLA([0.3, 0.3], max_evals=25), depth_p=1, shots_per_eval=256 if shots else 0,
                    final_sample_shots=128, seed=3)
    if name == "SKQD":
        return SKQD(Observable([("ZZ", 1.0), ("XI", 0.4), ("IX", 0.4)]), Circuit(2, 0).x(0), krylov_dim=3,
                    shots_per_step=500, seed=2)
    if name == "HHL":
        return HHL(Observable(A_PAULI), Circuit(2, 0).h(0), shots=2000, seed=4)
    return QKernel(FM(), X6, Y6, n_train=4, task_kind=_abi.HYQ_KERNEL_TASK_SVM, shots_per_entry=300 if shots else 0)


def run_with(name, backend_fn, wrap=None, loop=run, shots=True):
    with backend_fn() as be:
        outer = wrap(be) if wrap else be
        a = mk(name, shots)
        try:
            rep = loop(a, outer)
        finally:
            a.close()
        return rep, outer


def ctr(c):
    """Cost counters (seconds is wall time and differs run to run)."""
    return c.circuits, c.shots, c.two_qubit_gates


def k5_tap() -> None:
    be_fn = lambda: RefStatevector(11)  # noqa: E731
    for name in ("VQE", "QAOA", "SKQD", "HHL", "QKernel"):
        plain, _ = run_with(name, be_fn)
        for samp in ("unique", "first", "random"):
            for loop in (run, run_python_loop):
                holder = {}

                def wrap(be):
                    holder["tap"] = CircuitTap(be, sample=samp, max_circuits=5, seed=9)
                    return holder["tap"]

                rep, _ = run_with(name, be_fn, wrap, loop)
                tap = holder["tap"]
                caps = tap.circuits
                sm = tap.summary()
                ok = rep.values == plain.values and ctr(rep.cost) == ctr(plain.cost) and 0 < len(caps) <= 5
                ok &= sm["seen_items"] >= len(caps) and sm["seen_requests"] >= 1 and sm["captured"] == len(caps)
                if samp == "unique":
                    keys = [(s.circuit_id, s.tail.circuit_id if s.tail else None, s.fold) for s in caps]
                    ok &= len(set(keys)) == len(keys) and len(caps) == min(5, sm["unique_keys"])
                if samp == "first":
                    ok &= [(s.alg_step, s.item_idx) for s in caps] == sorted((s.alg_step, s.item_idx) for s in caps)
                    ok &= len(caps) == min(5, sm["seen_items"])
                ok &= all((s.theta is None) == (s.nparams == 0) for s in caps)
                ok &= all(r is not None and r.status >= 0 for r in tap.results)
                check(ok, "%s %s %s: transparent (identical report + cost), %d captured of %d"
                      % (name, samp, loop.__name__, len(caps), sm["seen_items"]))
                tap.close()
        if name in ("SKQD", "HHL"):
            check(all(s.nparams == 0 and s.theta is None for s in caps), "%s parameter-free: theta never read" % name)
    # random sampling is seed-deterministic
    sel = []
    for seed in (9, 9, 10):
        holder = {}
        run_with("VQE", be_fn, lambda be: holder.setdefault("t", CircuitTap(be, sample="random", max_circuits=4, seed=seed)))
        sel.append([(s.req_id, s.item_idx) for s in holder["t"].circuits])
        holder["t"].close()
    check(sel[0] == sel[1] and sel[0] != sel[2], "random reservoir: same seed same picks, new seed differs (%r)" % sel)
    # inside ZNE the tap sees every fold; outside it sees the algorithm's fold 1 only
    for loop in (run, run_python_loop):
        with RefStatevector(11) as be, CircuitTap(be, max_circuits=16) as tin, ZNE(tin, (1, 3), _abi.HYQ_ZNE_LINEAR) as z:
            a = mk("VQE")
            r_in = loop(a, z)
            a.close()
            folds_in = {s.fold for s in tin.circuits}
        with RefStatevector(11) as be, ZNE(be, (1, 3), _abi.HYQ_ZNE_LINEAR) as z, CircuitTap(z, max_circuits=16) as tout:
            a = mk("VQE")
            r_out = loop(a, tout)
            a.close()
            folds_out = {s.fold for s in tout.circuits}
        with RefStatevector(11) as be, ZNE(be, (1, 3), _abi.HYQ_ZNE_LINEAR) as z:
            a = mk("VQE")
            r_ref = loop(a, z)
            a.close()
        check(folds_in == {1, 3} and folds_out == {1} and r_in.values == r_out.values == r_ref.values,
              "%s: tap inside ZNE sees folds {1,3}, outside {1}; reports identical" % loop.__name__)
    # compiler: only captured items are compiled, lazily
    hw = Hardware.from_json(HW)
    with Compiler(hw) as comp, RefStatevector(11) as be, CircuitTap(be, compiler=comp, max_circuits=3, sample="first",
                                                                     include_qasm3=True) as tap:
        a = mk("VQE")
        run(a, tap)
        a.close()
        nat = tap.native
        check(len(nat) == len(tap.circuits) == 3 and all(n.body_id == s.circuit_id and n.qasm3.startswith("OPENQASM 3")
                                                         for n, s in zip(nat, tap.circuits)), "tap.native: captured items compiled")
        check(tap.native == nat and len(tap.show("text")) == 3 and all("q0 -> P" in t for t in tap.show("text", native=True)),
              "native cache + show()")
    # peek_circuits
    a = mk("QKernel")
    snaps = peek_circuits(a, max_circuits=3)
    check(len(snaps) == 3 and all(s.kind == _abi.HYQ_AVERAGES and s.theta is not None for s in snaps), "peek_circuits")
    a.close()
    with Compiler(hw) as comp:
        a = mk("SKQD")
        pairs = peek_circuits(a, compiler=comp, max_circuits=2, include_qasm3=True)
        a.close()
        check(len(pairs) >= 1 and all(isinstance(n, NativeSnapshot) and n.body_id == s.circuit_id for s, n in pairs),
              "peek_circuits with compiler -> (snapshot, native) pairs")
    a = mk("VQE")
    with RefStatevector(1) as be:
        run(a, be)
    check(peek_circuits(a) == [], "peek on a finished algorithm -> []")
    a.close()
    # lifecycle: the tap borrows inner; closing inner first defers its destroy and disables the tap
    be = RefStatevector(3)
    tap = CircuitTap(be)
    be.close()
    check(be._raw is not None and isinstance(raises(ValueError, lambda: tap.ptr), ValueError),
          "closing inner while tapped: destroy deferred, tap unusable")
    tap.close()
    check(be._raw is None, "inner destroyed once the tap closes")
    check(isinstance(raises(ValueError, CircuitTap, be), ValueError), "closed inner refused")
    check(isinstance(raises(ValueError, CircuitTap, RefStatevector(1), sample="all"), ValueError), "bad sample rejected")
    check(isinstance(raises(ValueError, CircuitTap, RefStatevector(1), max_circuits=0), ValueError), "max_circuits >= 1")


def k6_eval() -> None:
    # exact paths: < 1e-13 against the algorithm's own numbers, at every item position
    for be_fn in (lambda: RefStatevector(11), lambda: NoiselessSim(seed=11)):
        with be_fn() as be:
            a = mk("VQE", shots=False)
            rep = run(a, be)
            a.close()
            m, v, fl, cost = be.eval_averages(ANS(), [H2], theta=rep.values[1:])
            check(abs(m[0] - rep.values[0]) < 1e-13 and v == [0.0] and fl & _abi.HYQ_FLAG_EXACT,
                  "VQE exact: eval_averages(best theta) == E_best (%.3e)" % abs(m[0] - rep.values[0]))
        for name in ("QAOA", "QKernel"):
            holder = {}
            rep, _ = run_with(name, be_fn, lambda b: holder.setdefault("t", CircuitTap(b, sample="first", max_circuits=8)),
                              shots=False)
            tap = holder["t"]
            worst, n = 0.0, 0
            with be_fn() as be2:
                for s, obs, res in zip(tap.circuits, tap.observables, tap.results):
                    if s.kind == _abi.HYQ_AVERAGES:
                        mm, _, _, _ = be2.eval_averages(s, [Observable(t) for t in obs], theta=s.theta, tail=s.tail,
                                                        fold=s.fold, shots=0)
                        worst = max([worst] + [abs(x - y) for x, y in zip(mm, res.mean)])
                        n += 1
            check(n > 0 and worst < 1e-13, "%s exact: %d captured items re-evaluated, worst |diff| %.2e" % (name, n, worst))
            tap.close()
        with be_fn() as be:
            a = mk("QAOA", shots=False)
            rep = run(a, be)
            d = a.unpack(rep)
            a.close()
            ns = QAOA(4, M4, COBYLA([0.3, 0.3], max_evals=4), depth_p=1)
            snap = peek_circuits(ns, max_circuits=1)[0]
            ns.close()
            m, _, _, _ = be.eval_averages(snap, [M4], theta=d["gamma"] + d["beta"])
            check(abs(m[0] - d["best_expected_cost"]) < 1e-13, "QAOA exact: <H_C>(best gamma, beta) == E_best (%.2e)"
                  % abs(m[0] - d["best_expected_cost"]))
    # shot paths: same seed + request id + item position (eval sends position 0) -> identical numbers
    for be_fn in (lambda: RefStatevector(11), lambda: NoiselessSim(seed=11)):
        for name in ("VQE", "QAOA", "SKQD", "HHL", "QKernel"):
            holder = {}
            run_with(name, be_fn, lambda b: holder.setdefault("t", CircuitTap(b, sample="first", max_circuits=64)))
            tap = holder["t"]
            same, n = True, 0
            with be_fn() as be2:
                for s, obs, res in zip(tap.circuits, tap.observables, tap.results):
                    if s.item_idx != 0:
                        continue
                    n += 1
                    if s.kind == _abi.HYQ_AVERAGES:
                        mm, vv, _, _ = be2.eval_averages(s, [Observable(t) for t in obs], theta=s.theta, tail=s.tail,
                                                         fold=s.fold, shots=s.shots, req_id=s.req_id)
                        same &= mm == res.mean and vv == res.var
                    elif s.kind == _abi.HYQ_COUNTS:
                        dd, _, _ = be2.eval_counts(s, theta=s.theta, tail=s.tail, fold=s.fold, shots=s.shots,
                                                   req_id=s.req_id)
                        same &= dd == dict(zip(res.keys, res.counts))
            check(n > 0 and same, "%s shots: %d position-0 items replayed bit-identically (same seed / req_id)" % (name, n))
            tap.close()
    # argument checks (Trap #20: a failed item raises, its payload is never read)
    with RefStatevector(1) as be:
        c = ANS()
        check(isinstance(raises(ValueError, be.eval_averages, c, [H2]), ValueError), "eval: missing theta rejected")
        check(isinstance(raises(ValueError, be.eval_averages, c, [H2], theta=[0.1]), ValueError), "eval: short theta")
        check(isinstance(raises(ValueError, be.eval_averages, c, [], theta=[0.1, 0.2]), ValueError), "eval: no observable")
        check(isinstance(raises(TypeError, be.eval_averages, c, [[(0, 1, 1.0)]], theta=[0.1, 0.2]), TypeError),
              "eval: observables must be Observable")
        e = raises(HyqError, be.eval_averages, c, [Observable([(0, 1 << 5, 1.0)])], theta=[0.1, 0.2])
        check(e is not None and e.rc < 0, "eval: out-of-range observable -> HyqError (%s)" % e)
        dd, fl, cost = be.eval_counts(Circuit(2, 0).h(0).cx(0, 1), shots=200, req_id=7)
        check(set(dd) <= {0, 3} and sum(dd.values()) == 200 and cost.shots == 200, "eval_counts Bell histogram")
        check(isinstance(raises(TypeError, be.eval_counts, "not a circuit"), TypeError), "eval: bad circuit type")


# ------------------------------------------------------------------ re-strike #1 (03_polemos FAIL on e74f761)
def restrike1() -> None:
    hw = Hardware.from_json(HW)
    c = Circuit(2, 1).ry(0, param(0)).cx(0, 1)
    H = Observable([("ZZ", 1.0)])
    closed = Compiler(hw)
    closed.close()

    def b1():
        # BLOCKER-01: closed compiler refused; compiled captures survive closing compiler + tap (Carbon's reproducer)
        with RefStatevector(1) as be:
            check(isinstance(raises(ValueError, CircuitTap, be, compiler=closed), ValueError), "B1: closed Compiler refused")
        with Compiler(hw) as comp, RefStatevector(1) as be, CircuitTap(be, compiler=comp, sample="first", max_circuits=3) as tap:
            with COBYLA([0.2], max_evals=5) as opt:
                alg = VQE(c, H, opt)
                run(alg, tap)
                alg.close()
        nat = tap.native
        check(comp.closed and tap.closed and len(nat) == 3 and all(isinstance(n, NativeSnapshot) for n in nat)
              and [n.body_id for n in nat] == [s.circuit_id for s in tap.circuits] and len(tap.show("text", native=True)) == 3,
              "B1: tap.native / show(native=True) readable after the with-block closed compiler and tap")
        comp, be = Compiler(hw), RefStatevector(1)
        tap = CircuitTap(be, compiler=comp)
        comp.close()
        check(comp._raw is not None and isinstance(raises(ValueError, lambda: tap.ptr), ValueError),
              "B1: compiler borrowed (Trap #38): close defers its destroy and disables the tap")
        tap.close()
        check(comp._raw is None, "B1: compiler destroyed when the tap (last borrower) closes")
        be.close()
        for samp in ("random", "unique"):
            with Compiler(hw) as comp, RefStatevector(3) as be, CircuitTap(be, compiler=comp, sample=samp, max_circuits=3,
                                                                           seed=4) as tap:
                a = mk("VQE")
                run(a, tap)
                a.close()
                check(all(n is not None and n.body_id == s.circuit_id and n.fold == s.fold for n, s in zip(tap.native, tap.circuits))
                      and len(tap.native) == len(tap.circuits), "B1: %s captures compiled in step (aligned)" % samp)
        wide = Circuit(6, 1).ry(0, param(0)).cx(0, 5)
        with Compiler(hw) as comp, RefStatevector(3) as be, CircuitTap(be, compiler=comp) as tap:
            with COBYLA([0.2], max_evals=4) as opt:
                a = VQE(wide, Observable([(0, 0b100001, 1.0)]), opt)
                rep = run(a, tap)
                a.close()
            with RefStatevector(3) as be2, COBYLA([0.2], max_evals=4) as opt2:
                a = VQE(wide, Observable([(0, 0b100001, 1.0)]), opt2)
                ref = run(a, be2)
                a.close()
            check(rep.values == ref.values and tap.native == [None] and 0 in tap.compile_errors,
                  "B1: a failed compile (6 qubits on a 5-qubit device) never fails the run (%s)" % tap.compile_errors)

    def b2():
        # BLOCKER-02: non-finite theta and overflowing bound angles (Trap #48) are rejected, never sampled
        with RefStatevector(1) as be:
            for bad in (float("nan"), float("inf")):
                e1 = raises(HyqError, be.eval_counts, c, theta=[bad], shots=50)
                e2 = raises(HyqError, be.eval_averages, c, [H], theta=[bad], shots=100)
                check(e1 is not None and e2 is not None and e1.rc == e2.rc == _abi.HYQ_E_ARG, "B2: theta %r -> E_ARG" % bad)
        c_rx2 = Circuit(1, 1).h(0).rx(0, param(0, 2.0, 0.0))
        for mkb in (lambda: RefStatevector(7), lambda: NoiselessSim(seed=7)):
            with mkb() as be:
                e1 = raises(HyqError, be.eval_counts, c_rx2, theta=[9e307], shots=100)
                e2 = raises(HyqError, be.eval_averages, c_rx2, [Observable([("Z", 1.0)])], theta=[9e307])
                check(e1 is not None and e2 is not None and e1.rc == e2.rc == _abi.HYQ_E_NUMERIC and "overflows" in e1.message,
                      "B2: 2 * 9e307 bound angle -> E_NUMERIC, no |1> collapse (%s)" % e1)
                d, _, _ = be.eval_counts(c_rx2, theta=[4e307], shots=100)
                check(sum(d.values()) == 100, "B2: large finite bound angle still evaluates")
        with RefStatevector(1) as be:
            e = raises(HyqError, be.eval_counts, Circuit(1).rx(0, float("inf")), shots=10)
            check(e is not None and e.rc == _abi.HYQ_E_NUMERIC, "B2: non-finite constant angle -> E_NUMERIC")
            e = raises(ValueError, be.eval_counts, c, theta=[0.1], tail=Circuit(2, 1).ry(0, param(0)), shots=10)
            check(e is not None and "parameter-free" in str(e), "B2: parametrized tail rejected")
        with Compiler(hw) as comp:
            e = raises(HyqError, comp.compile_snapshot, c, theta=[float("nan")])
            check(e is not None and e.rc == _abi.HYQ_E_ARG, "B2: compile_snapshot NaN theta -> E_ARG (never stored)")
            e = raises(HyqError, comp.to_qasm3, c_rx2, theta=[9e307])
            check(e is not None and e.rc == _abi.HYQ_E_NUMERIC, "B2: to_qasm3 overflowing angle -> E_NUMERIC")
            check(comp.compile_snapshot(c).theta is None, "B2: symbolic compile still needs no theta")
        check(isinstance(raises(ValueError, c.snapshot, None, Circuit(2, 1).ry(0, param(0))), ValueError),
              "NB3: from_circuit rejects a parametrized tail")

    def m1():
        # MEDIUM-01: a HyqError keeps its status through PythonQpuBackend / CircuitTap (run and the Python loop)
        def failing(rc):
            def ex(req):
                raise HyqError(rc, "injected %d" % rc)
            return ex
        for rc, want in ((_abi.HYQ_E_CALIBRATION, -7), (_abi.HYQ_E_UNSUPPORTED, -2), (5, _abi.HYQ_E_BACKEND)):
            for loop in (run, run_python_loop):
                with PythonQpuBackend(failing(rc)) as inner, CircuitTap(inner) as tap, COBYLA([0.2], max_evals=3) as opt:
                    a = VQE(c, H, opt)
                    e = raises(HyqError, loop, a, tap)
                    a.close()
                    check(e is not None and e.rc == want and "injected" in tap.error(),
                          "M1: executor HyqError(%d) -> %d through the tap (%s, %s)" % (rc, want, loop.__name__, e))
        def bad_quote(req):
            raise HyqError(_abi.HYQ_E_CALIBRATION, "quote cal")
        with RefStatevector(1) as be2, PythonQpuBackend(forward_to(be2), quote=bad_quote) as inner, CircuitTap(inner) as tap, \
                COBYLA([0.2], max_evals=3) as opt:
            a = VQE(c, H, opt)
            e = raises(HyqError, run, a, tap)
            a.close()
            check(e is not None and e.rc == _abi.HYQ_E_CALIBRATION, "M1: quote HyqError(-7) passes through (%s)" % e)

    def m2():
        # MEDIUM-02: 1Q native gates with a non-negative q1 stay 1Q; malformed CSR rejected
        P = ctypes.POINTER
        I32, F64 = ctypes.c_int32, ctypes.c_double

        def native(gates, q0s, q1s, ab, ptr, idx, coef, off):
            arrs = [(I32 * len(gates))(*gates), (I32 * len(q0s))(*q0s), (I32 * len(q1s))(*q1s), (I32 * len(ab))(*ab),
                    (I32 * len(ptr))(*ptr)]
            ia = (I32 * max(1, len(idx)))(*idx) if idx is not None else None
            ca = (F64 * max(1, len(coef)))(*coef) if coef is not None else None
            oa = (F64 * len(off))(*off)
            lay = (I32 * 1)(0)
            n = _abi.HyqNative(3, 1, 1, len(off), len(gates), *[ctypes.cast(a, P(I32)) for a in arrs[:4]], None, None,
                               ctypes.cast(arrs[4], P(I32)), ctypes.cast(ia, P(I32)) if ia else None,
                               ctypes.cast(ca, P(F64)) if ca else None, ctypes.cast(oa, P(F64)), ctypes.cast(lay, P(I32)))
            return ctypes.pointer(n), (arrs, ia, ca, oa, lay)

        p, keep = native([_abi.HYQ_H, _abi.HYQ_RZ], [2, 2], [0, 1], [-1, 0], [0, 1], [0], [1.0], [0.0])
        hn = NativeSnapshot.from_native_ptr(p)
        check(hn.ops[0].qubits == (2,) and hn.ops[1].qubits == (2,) and hn.two_qubit_count == 0,
              "M2: H / RZ with q1 >= 0 decode as 1Q gates")
        p, keep = native([_abi.HYQ_RZ], [0], [-1], [0], [0, 1], None, None, [0.0])
        check(isinstance(raises(ValueError, NativeSnapshot.from_native_ptr, p), ValueError), "M2: NULL idx / coef with terms rejected")
        p, keep = native([_abi.HYQ_RZ], [0], [-1], [0], [1, 0], [0], [1.0], [0.0])
        check(isinstance(raises(ValueError, NativeSnapshot.from_native_ptr, p), ValueError), "M2: decreasing CSR range rejected")
        p, keep = native([_abi.HYQ_RZ], [0], [-1], [0], [-1, 0], [0], [1.0], [0.0])
        check(isinstance(raises(ValueError, NativeSnapshot.from_native_ptr, p), ValueError), "M2: negative CSR start rejected")

    def m3():
        # MEDIUM-03: hyq.draw is the submodule and callable
        import hyq.draw as hd
        s = c.snapshot()
        check(hd is hyq.draw and hd.CircuitSnapshot is CircuitSnapshot and hyq.draw(s, "text") == hd.draw(s, "text")
              and callable(hyq.draw) and hyq.AffineAngle is AffineAngle and "AffineAngle" in hyq.__all__,
              "M3: import hyq.draw as hd works; hyq.draw(snap) still draws; AffineAngle exported")

    def nb():
        # NON-BLOCKING-01 / 02: arguments validated before next() / compile
        with Compiler(hw) as comp:
            for bad in ({"include_qasm3": 1}, {"compiler": "x"}, {"compiler": closed}):
                a = mk("QKernel")
                e = raises(Exception, peek_circuits, a, **bad)
                first = peek_circuits(a, max_circuits=1)
                fresh = mk("QKernel")
                ref = peek_circuits(fresh, max_circuits=1)
                check(isinstance(e, (TypeError, ValueError)) and first[0].req_id == ref[0].req_id,
                      "NB1: peek_circuits(%s) rejected before advancing the algorithm" % list(bad))
                a.close()
                fresh.close()
            check(isinstance(raises(TypeError, peek_circuits, "alg"), TypeError), "NB1: non-algorithm rejected")
            check(isinstance(raises(TypeError, comp.compile_snapshot, c, theta=[0.1], include_qasm3=1), TypeError),
                  "NB2: include_qasm3 must be bool")

    for part in (b1, b2, m1, m2, m3, nb):  # an unexpected exception is one FAIL, not an abort
        try:
            part()
        except Exception as exc:  # noqa: BLE001
            check(False, "re-strike section %s raised %s: %s" % (part.__name__, type(exc).__name__, exc))

def main() -> int:
    k1_render()
    k2_no_matplotlib()
    k3_native_immunity()
    k4_qasm3()
    k5_tap()
    k6_eval()
    restrike1()
    print("test_draw.py: %d checks, %d failures" % (CHECKS, FAILS))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
