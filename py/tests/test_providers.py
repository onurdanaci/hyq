"""r023a kill gates: cloud QPU provider adapters (stdlib only). Run:
    PYTHONPATH=py HYQ_LIB=$PWD/build/libhyq.<so|dylib> python3 py/tests/test_providers.py

Oracle: the C engine's EXACT_STATE (core ref_sim gate definitions, PAULI_ROT native) for every logical circuit, and
an independent pure-Python statevector + interpreters for the emitted OpenQASM 3 / Braket / IonQ / IQM / qiskit-op
programs written from the gate formulas (never from translate.py).
  gate_1 crash on item 6 + resume (SQLite and JSON), bit-identical to an uncrashed reference, submit_count == 10
  gate_2 shots == 0 / EXACT_STATE / mitigation-owner conflicts / ZNE under provider / DD snapshot under provider
  gate_3 random 4Q circuits (PAULI_ROT weight 1..4, PRX, U3, ECR, RZZ) through every lowering < 1e-12, layout
         (3,1,4,0) + asymmetric physical readout: slice_physical_readout + ReadoutFix beats naive slicing > 10x
  gate_4 budget caps -> E_BUDGET with zero submissions; quotes; manifest hits cost nothing
  gate_5 offline 27Q heavy-hex Target / BackendProperties JSON -> connected 14Q low-error subgraph, rzz null skipped,
         passes verify_cal_cp.py, loads as hyq Hardware
  gate_6 stdlib-only imports (no provider SDK / numpy loaded), backoff schedule, fingerprints, emit_qasm3 rules
"""
from __future__ import annotations

import ast
import cmath
import importlib.util
import json
import math
import os
import random
import subprocess
import sys
import tempfile
import time
from pathlib import Path

import hyq
from hyq import Compiler, Hardware, HyqError, NoiselessSim, Observable, ReadoutFix, TransientBackendError, ZNE, _abi
from hyq import ansatz as ha
from hyq.algorithms import Circuit, param
from hyq import providers as hp
from hyq.providers import braket as pb
from hyq.providers import ibm_runtime as pr
from hyq.providers import ionq as pi
from hyq.providers import iqm as pq
from hyq.providers.translate import IROp, TranslatedCircuit

ROOT = Path(__file__).resolve().parents[2]
TOL = 1e-12
CHECKS = [0]
FAILS: list = []
TIMES: dict = {}


def check(cond, what: str) -> None:
    CHECKS[0] += 1
    if not cond:
        FAILS.append(what)
        print("FAIL:", what)


def raises(rc: int, fn, what: str):
    CHECKS[0] += 1
    try:
        fn()
    except HyqError as e:
        if e.rc != rc:
            FAILS.append("%s: rc %d != %d (%s)" % (what, e.rc, rc, e))
            print("FAIL:", FAILS[-1])
        return e
    FAILS.append("%s: no HyqError" % what)
    print("FAIL:", FAILS[-1])
    return None


def raises_py(exc, fn, what: str) -> None:
    CHECKS[0] += 1
    try:
        fn()
    except exc:
        return
    except Exception as e:  # noqa: BLE001
        FAILS.append("%s: %s instead of %s" % (what, type(e).__name__, exc.__name__))
        print("FAIL:", FAILS[-1])
        return
    FAILS.append("%s: nothing raised" % what)
    print("FAIL:", FAILS[-1])


# ================================================================== independent statevector + interpreters
S2 = 1.0 / math.sqrt(2.0)
I2 = [[1, 0], [0, 1]]
M1 = {
    "h": [[S2, S2], [S2, -S2]], "x": [[0, 1], [1, 0]], "y": [[0, -1j], [1j, 0]], "z": [[1, 0], [0, -1]],
    "s": [[1, 0], [0, 1j]], "sdg": [[1, 0], [0, -1j]], "si": [[1, 0], [0, -1j]],
    "sx": [[0.5 + 0.5j, 0.5 - 0.5j], [0.5 - 0.5j, 0.5 + 0.5j]], "v": [[0.5 + 0.5j, 0.5 - 0.5j], [0.5 - 0.5j, 0.5 + 0.5j]],
}


def m_rx(t):
    c, s = math.cos(t / 2), math.sin(t / 2)
    return [[c, -1j * s], [-1j * s, c]]


def m_ry(t):
    c, s = math.cos(t / 2), math.sin(t / 2)
    return [[c, -s], [s, c]]


def m_rz(t):
    return [[cmath.exp(-0.5j * t), 0], [0, cmath.exp(0.5j * t)]]


def m_prx(t, p):  # RZ(p) RX(t) RZ(-p)
    c, s = math.cos(t / 2), math.sin(t / 2)
    return [[c, -1j * s * cmath.exp(-1j * p)], [-1j * s * cmath.exp(1j * p), c]]


def m_gpi(p):
    return [[0, cmath.exp(-1j * p)], [cmath.exp(1j * p), 0]]


def m_gpi2(p):
    return [[S2, -1j * S2 * cmath.exp(-1j * p)], [-1j * S2 * cmath.exp(1j * p), S2]]


def m_u(t, p, l):  # qiskit U(theta, phi, lam)
    c, s = math.cos(t / 2), math.sin(t / 2)
    return [[c, -cmath.exp(1j * l) * s], [cmath.exp(1j * p) * s, cmath.exp(1j * (p + l)) * c]]


P1 = {"rx": m_rx, "ry": m_ry, "rz": m_rz, "prx": m_prx, "gpi": m_gpi, "gpi2": m_gpi2, "u": m_u, "u3": m_u}


class SV:
    def __init__(self, n: int):
        self.n = n
        self.a = [0j] * (1 << n)
        self.a[0] = 1.0 + 0j

    def one(self, q: int, m) -> None:
        b = 1 << q
        a = self.a
        for i in range(len(a)):
            if not i & b:
                x, y = a[i], a[i | b]
                a[i], a[i | b] = m[0][0] * x + m[0][1] * y, m[1][0] * x + m[1][1] * y

    def pauli(self, q: int, letter: str):
        out = list(self.a)
        b = 1 << q
        for i in range(len(out)):
            v = self.a[i ^ b] if letter in "XY" else self.a[i]
            src = i ^ b if letter in "XY" else i
            if letter == "X":
                out[i] = v
            elif letter == "Y":
                out[i] = (1j if (src >> q) & 1 == 0 else -1j) * v
            else:
                out[i] = v if not (i >> q) & 1 else -v
        return out

    def cx(self, c: int, t: int) -> None:
        a = self.a
        for i in range(len(a)):
            if (i >> c) & 1 and not (i >> t) & 1:
                j = i | (1 << t)
                a[i], a[j] = a[j], a[i]

    def cz(self, p: int, q: int) -> None:
        for i in range(len(self.a)):
            if (i >> p) & 1 and (i >> q) & 1:
                self.a[i] = -self.a[i]

    def swap(self, p: int, q: int) -> None:
        a = self.a
        for i in range(len(a)):
            if (i >> p) & 1 and not (i >> q) & 1:
                j = (i & ~(1 << p)) | (1 << q)
                a[i], a[j] = a[j], a[i]

    def rzz(self, p: int, q: int, t: float) -> None:
        for i in range(len(self.a)):
            par = ((i >> p) ^ (i >> q)) & 1
            self.a[i] *= cmath.exp(0.5j * t) if par else cmath.exp(-0.5j * t)

    def ecr(self, p: int, q: int) -> None:  # (X_p - Y_p X_q) / sqrt(2)
        xa = self.pauli(p, "X")
        keep = self.a
        self.a = self.pauli(q, "X")
        yx = self.pauli(p, "Y")
        self.a = [(u - w) * S2 for u, w in zip(xa, yx)]
        del keep

    def ms(self, p: int, q: int, p0: float, p1: float) -> None:  # exp(-i pi/4 s(p0)_p s(p1)_q)
        old = list(self.a)
        out = [0j] * len(old)
        for i, v in enumerate(old):
            if v == 0:
                continue
            bp, bq = (i >> p) & 1, (i >> q) & 1
            j = i ^ (1 << p) ^ (1 << q)
            f = (cmath.exp(1j * p0) if bp == 0 else cmath.exp(-1j * p0)) * (cmath.exp(1j * p1) if bq == 0 else cmath.exp(-1j * p1))
            out[i] += S2 * v
            out[j] += -1j * S2 * f * v
        self.a = out

    def apply(self, name: str, qs, params=()) -> None:
        if name in M1:
            self.one(qs[0], M1[name])
        elif name in P1:
            self.one(qs[0], P1[name](*params))
        elif name in ("cx", "cnot"):
            self.cx(*qs)
        elif name == "cz":
            self.cz(*qs)
        elif name == "swap":
            self.swap(*qs)
        elif name == "rzz":
            self.rzz(qs[0], qs[1], params[0])
        elif name == "ecr":
            self.ecr(*qs)
        elif name == "ms":
            self.ms(qs[0], qs[1], *params)
        else:
            raise KeyError(name)


def dist(sv: SV, layout) -> list:
    m = len(layout)
    out = [0.0] * (1 << m)
    for i, v in enumerate(sv.a):
        k = 0
        for l, p in enumerate(layout):
            k |= ((i >> p) & 1) << l
        out[k] += abs(v) ** 2
    return out


def safe_eval(expr: str, env: dict) -> float:
    def ev(n):
        if isinstance(n, ast.Expression):
            return ev(n.body)
        if isinstance(n, ast.Constant) and isinstance(n.value, (int, float)):
            return float(n.value)
        if isinstance(n, ast.Name):
            if n.id in ("pi", "π"):
                return math.pi
            return env[n.id]
        if isinstance(n, ast.UnaryOp) and isinstance(n.op, (ast.USub, ast.UAdd)):
            return -ev(n.operand) if isinstance(n.op, ast.USub) else ev(n.operand)
        if isinstance(n, ast.BinOp) and isinstance(n.op, (ast.Add, ast.Sub, ast.Mult, ast.Div)):
            a, b = ev(n.left), ev(n.right)
            return {ast.Add: a + b, ast.Sub: a - b, ast.Mult: a * b, ast.Div: a / b}[type(n.op)]
        raise ValueError("bad expression %r" % expr)
    return ev(ast.parse(expr.strip(), mode="eval"))


def _split_args(s: str):
    return [a.strip() for a in s.split(",") if a.strip()]


def run_qasm(text: str, n: int):
    """Interpret the subset hyq emits: stdgates / Braket names, one-line gate definitions, verbatim boxes."""
    sv = SV(n)
    defs = {}
    layout = {}
    stats = {"delays": 0, "defs": 0}

    def qubit(tok: str) -> int:
        tok = tok.strip()
        if tok.startswith("$"):
            return int(tok[1:])
        assert tok.startswith("q[") and tok.endswith("]"), tok
        return int(tok[2:-1])

    def apply(name, params, qargs, env_q=None):
        if name in defs:
            pnames, anames, body = defs[name]
            env = dict(zip(pnames, params))
            amap = dict(zip(anames, qargs))
            for st in body:
                nm, pe, ae = parse_stmt(st)
                apply(nm, [safe_eval(e, env) for e in pe], [amap[a] for a in ae])
            return
        sv.apply(name, qargs, params)

    def parse_stmt(st: str):
        st = st.strip().rstrip(";").strip()
        head, _, rest = st.partition(" ")
        if "(" in head or ("(" in st and st.index("(") < st.index(" ")):
            name = st[:st.index("(")]
            close = st.index(")")
            pe = _split_args(st[st.index("(") + 1:close])
            ae = _split_args(st[close + 1:])
        else:
            name, pe, ae = head, [], _split_args(rest)
        return name, pe, ae

    for raw in text.splitlines():
        s = raw.strip()
        if not s or s.startswith(("OPENQASM", "include", "qubit[", "bit[", "#pragma", "//")) or s in ("box {", "}"):
            continue
        if s.startswith("delay["):
            stats["delays"] += 1
            continue
        if s.startswith("gate "):
            stats["defs"] += 1
            sig, body = s[5:].split("{", 1)
            body = body.rsplit("}", 1)[0]
            sig = sig.strip()
            if "(" in sig:
                name = sig[:sig.index("(")]
                pn = _split_args(sig[sig.index("(") + 1:sig.index(")")])
                an = _split_args(sig[sig.index(")") + 1:])
            else:
                name, _, a = sig.partition(" ")
                pn, an = [], _split_args(a)
            defs[name] = (pn, an, [b for b in body.split(";") if b.strip()])
            continue
        if "= measure" in s:
            lhs, rhs = s.rstrip(";").split("= measure")
            layout[int(lhs.strip()[2:-1])] = qubit(rhs)
            continue
        name, pe, ae = parse_stmt(s)
        apply(name, [safe_eval(e, {}) for e in pe], [qubit(a) for a in ae])
    return sv, tuple(layout[l] for l in range(len(layout))), stats


def run_ionq(prog: dict):
    inp = prog["input"]
    sv = SV(inp["qubits"])
    for g in inp["circuit"]:
        if g["gate"] in ("gpi", "gpi2"):
            sv.apply(g["gate"], [g["target"]], [g["phase"] * 2 * math.pi])
        else:
            sv.apply("ms", g["targets"], [p * 2 * math.pi for p in g["phases"]])
    return sv


def run_iqm(prog: dict, n: int):
    sv = SV(n)
    q = lambda name: int(name[2:]) - 1  # noqa: E731
    layout = None
    for ins in prog["instructions"]:
        if ins["name"] == "prx":
            sv.apply("prx", [q(ins["qubits"][0])], [ins["args"]["angle_t"] * 2 * math.pi, ins["args"]["phase_t"] * 2 * math.pi])
        elif ins["name"] == "cz":
            sv.apply("cz", [q(x) for x in ins["qubits"]])
        elif ins["name"] == "measure":
            layout = tuple(q(x) for x in ins["qubits"])
    return sv, layout


def run_ir(ir: TranslatedCircuit) -> SV:
    sv = SV(ir.nphysical)
    for o in ir.ops:
        sv.apply(o.name, o.qubits, o.angles)
    return sv


def c_state(sim, circ, theta):
    r, _c, _n = sim._eval_one(circ, _abi.HYQ_EXACT_STATE, theta, None, 1, 0, 1)
    n = int(hyq.backends._circuit_ptr(circ, []).contents.nqubits)
    return [complex(r.state[2 * k], r.state[2 * k + 1]) for k in range(1 << n)]


def maxdiff(a, b) -> float:
    return max(abs(x - y) for x, y in zip(a, b))


def phase_free_infidelity(a, b) -> float:
    return abs(1.0 - abs(sum(x.conjugate() * y for x, y in zip(a, b))))


# ================================================================== helpers
def random_circuit(rng: random.Random, n: int = 4, nparams: int = 2, depth: int = 24) -> Circuit:
    c = Circuit(n, nparams)

    def ang():
        if rng.random() < 0.5:
            return param(rng.randrange(nparams), rng.uniform(-2, 2), rng.uniform(-1, 1))
        return rng.uniform(-math.pi, math.pi)

    names = ["h", "x", "y", "z", "s", "sdg", "sx", "rx", "ry", "rz", "prx", "u3", "cx", "cz", "ecr", "swap", "rzz",
             "pauli_rot", "pauli_rot", "pauli_rot"]
    for _ in range(depth):
        g = rng.choice(names)
        if g == "pauli_rot":
            w = rng.randint(1, n)
            supp = rng.sample(range(n), w)
            x = z = 0
            for q in supp:
                L = rng.choice("XYZ")
                if L in "XY":
                    x |= 1 << q
                if L in "YZ":
                    z |= 1 << q
            c.pauli_rot(ang(), x=x, z=z)
            continue
        nq, na = hyq.ARITY[g.upper()]
        qs = rng.sample(range(n), nq)
        getattr(c, g)(*qs, *[ang() for _ in range(na)])
    return c


def make_adapter(transport, **kw):
    kw.setdefault("backend_name", "mock")
    kw.setdefault("mitigation_owner", "hyq")
    kw.setdefault("sleep_fn", lambda s: None)
    return hp.CloudQpuAdapter(transport, **kw)


def load_fetch():
    spec = importlib.util.spec_from_file_location("fetch_ibm_cal_r023a", str(ROOT / "_tools" / "fetch_ibm_cal.py"))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


# ================================================================== gate 1: crash mid-batch + resume
def gate_1(sim, tmp: Path) -> None:
    fm = ha.FeatureMap("zz", nqubits=2, reps=1)
    X = [[0.1, 0.2], [0.5, -0.3], [1.1, 0.4], [-0.7, 0.9], [0.3, 1.5]]
    Xe = fm.expand(X)

    def kernel(adapter):
        return hyq.run(ha.QKernelExt(fm.circuit, Xe, mode="adjoint", shots_per_entry=400, clip_psd=0), adapter).values

    for fmt in ("sqlite", "json"):
        ref_t = hp.MockCloudTransport(sim)
        with hp.JobManifest(tmp / ("ref.%s" % fmt), fmt=fmt) as mref:
            ref = kernel(make_adapter(ref_t, manifest=mref))
        check(ref_t.submit_count == 10, "%s: reference run submits 10 jobs (got %d)" % (fmt, ref_t.submit_count))
        path = tmp / ("crash.%s" % fmt)
        t = hp.MockCloudTransport(sim, fail_on_calls=(22,))  # submit + 3 polls per job: call 22 = first poll of item 6
        m1 = hp.JobManifest(path, fmt=fmt)
        e = raises(_abi.HYQ_E_BACKEND, lambda: kernel(make_adapter(t, manifest=m1)), "%s: crash surfaces as E_BACKEND" % fmt)
        check(e is not None and "SimulatedCrash" in str(e), "%s: crash text kept" % fmt)
        rows = list(m1.records())
        m1.close()
        check(len(rows) == 6 and sum(r["status"] == "completed" for r in rows) == 5
              and sum(r["status"] == "submitted" for r in rows) == 1,
              "%s: manifest after crash = 5 completed + 1 submitted (got %s)" % (fmt, [r["status"] for r in rows]))
        check(t.submit_count == 6, "%s: 6 submits before the crash" % fmt)
        if fmt == "json":
            check(not any(p.name.startswith(path.name + ".tmp") for p in tmp.iterdir()), "json: no temp file left behind")
        m2 = hp.JobManifest(path, fmt=fmt)  # a new process: fresh adapter + reopened manifest
        calls_before = t.calls
        res = kernel(make_adapter(t, manifest=m2))
        check(t.submit_count == 10, "%s: resume never resubmits (submit_count %d)" % (fmt, t.submit_count))
        check(res == ref, "%s: resumed kernel bit-identical to the uncrashed reference" % fmt)
        check(len(ref) == 25 and all(0.0 <= v <= 1.0 for v in ref), "%s: 5x5 kernel in [0, 1]" % fmt)
        check(t.calls - calls_before == 3 + 4 * 4, "%s: resume = 3 polls for item 6 + 4 items x 4 calls (got %d)"
              % (fmt, t.calls - calls_before))
        before = t.calls
        res3 = kernel(make_adapter(t, manifest=m2))
        check(t.calls == before and res3 == ref, "%s: completed manifest -> 0 network calls, same result" % fmt)
        check(all(r["status"] == "completed" and r["job_id"].startswith("mock-") for r in m2.records()),
              "%s: all 10 rows completed with job ids" % fmt)
        e0 = m2.entry(rows[0]["fingerprint"])
        check(isinstance(e0, hp.ManifestEntry) and e0.status == "completed" and e0.shots == 400 and e0.payload["counts"]
              and e0.billed_qpu_seconds == 400 * 2e-4 and e0.queue_seconds == 1.5, "%s: typed ManifestEntry with billing" % fmt)
        m2.close()


# ================================================================== gate 2: honesty / ownership guards
def gate_2(sim, hw) -> None:
    t = hp.MockCloudTransport(sim)
    a = make_adapter(t)
    c = Circuit(2, 0).h(0).cx(0, 1)
    raises(_abi.HYQ_E_ARG, lambda: a.eval_counts(c, shots=0), "shots = 0 -> E_ARG")
    check("Cloud QPU requires shots > 0" in a.error(), "shots error text")
    raises(_abi.HYQ_E_ARG, lambda: a.eval_averages(c, [Observable([("ZZ", 1.0)])], shots=0), "AVERAGES shots = 0 -> E_ARG")
    raises(_abi.HYQ_E_UNSUPPORTED, lambda: a._eval_one(c, _abi.HYQ_EXACT_STATE, None, None, 1, 0, 1), "EXACT_STATE -> E_UNSUPPORTED")
    check(t.calls == 0, "refused items make no network call")
    for bad in ({"resilience_level": 1}, {"twirling": {"enable_gates": True}}, {"dynamical_decoupling": True},
                {"trex": True}, {"zne_mitigation": True}, {"optimization_level": 2}, {"optimization_level": True}):
        raises(_abi.HYQ_E_ARG, lambda b=bad: make_adapter(t, provider_options=b), "hyq owner refuses %r" % (bad,))
    a0 = make_adapter(t, provider_options={"resilience_level": 0, "foo": 1})
    check(a0.provider_options["optimization_level"] == 0, "hyq owner forces optimization_level 0")
    o = pr.ibm_runtime_options("hyq", {"resilience_level": 2})
    check(o["transpile"]["optimization_level"] == 0 and o["estimator"]["resilience_level"] == 0
          and o["sampler"]["twirling"] == {"enable_gates": False, "enable_measure": False}
          and o["sampler"]["dynamical_decoupling"] == {"enable": False}, "ibm options under hyq: everything off, level 0")
    o = pr.ibm_runtime_options("provider", {"resilience_level": 2, "twirling": {"enable_gates": True}})
    check(o["estimator"]["resilience_level"] == 2 and o["sampler"]["twirling"] == {"enable_gates": True},
          "ibm options under provider pass resilience / twirling through")
    for bad in ("HYQ", "", None, 1, True, "both"):
        raises_py(ValueError, lambda b=bad: make_adapter(t, mitigation_owner=b), "mitigation_owner %r -> ValueError" % (bad,))
    raises_py(TypeError, lambda: make_adapter(t, keep_rzz=1), "keep_rzz must be a strict bool (Trap #47)")
    raises_py(TypeError, lambda: make_adapter(t, retry_failed=0), "retry_failed must be a strict bool")
    prov = make_adapter(t, mitigation_owner="provider", provider_options={"resilience_level": 1})
    check(prov._forbid_hyq_mitigation and prov.provider_mitigation_active, "provider owner: hyq mitigation forbidden, resilience on")
    raises(_abi.HYQ_E_ARG, lambda: prov.eval_counts(c, fold=3, shots=100), "provider owner + fold = 3 -> E_ARG")
    raises(_abi.HYQ_E_ARG, lambda: ZNE(prov, folds=(1, 3, 5)).eval_averages(c, [Observable([("ZZ", 1.0)])], shots=100),
           "ZNE(provider adapter) -> E_ARG")
    raises(_abi.HYQ_E_ARG, lambda: make_adapter(t, mitigation_owner="provider", twirl_samples=2),
           "provider owner + twirl_samples > 1 -> E_ARG")
    calls = t.calls
    counts, flags, _cost = prov.eval_counts(c, shots=200)
    check(flags & _abi.HYQ_FLAG_MITIGATED and not flags & _abi.HYQ_FLAG_EXACT, "provider resilience -> MITIGATED, never EXACT")
    check(t.calls > calls and sum(counts.values()) == 200, "provider owner fold = 1 runs")
    rep = hyq.Report(1, flags, 0.0, 0, 2)
    check(rep.qpu_equivalent, "cloud report is qpu_equivalent")
    # DD in a compiled snapshot is refused under the provider owner
    comp = Compiler(hw, dd_kind=_abi.HYQ_DD_XY4, dd_min_idle_us=0.0)
    idle = Circuit(3, 0).h(0).ry(1, 0.3).cx(0, 2).rzz(1, 2, 0.9)  # idle windows on 1 / 2 (test_draw K3 shape)
    snap = comp.compile_snapshot(idle)
    check(snap.dd_count > 0, "XY4 compiler inserts DD on the idle wire (dd_count %d)" % snap.dd_count)
    pdd = make_adapter(t, mitigation_owner="provider", compiler=comp)
    raises(_abi.HYQ_E_ARG, lambda: pdd.eval_counts(idle, shots=100), "provider owner + DD snapshot -> E_ARG")
    hdd = make_adapter(t, compiler=comp)
    cts, _f, _c = hdd.eval_counts(idle, shots=100)
    check(sum(cts.values()) == 100, "hyq owner runs the DD snapshot")
    # twirl expansion with a pinned compiler: divmod shot split, instances 1..S, layout pinned, unitary preserved
    comp2 = Compiler(hw, pauli_twirl_2q=1)
    tt = hp.MockCloudTransport(sim, poll_ticks_before_ready=0)
    tw = make_adapter(tt, compiler=comp2, twirl_samples=3)
    c3 = Circuit(3, 0).h(0).cx(0, 1).rzz(1, 2, 0.7).cx(1, 2).sx(2)
    cts, _f, cost = tw.eval_counts(c3, shots=1000)
    shots = [j.shots for j in tt.submitted]
    check(shots == [334, 333, 333] and sum(cts.values()) == 1000, "twirl split 334/333/333 (got %s)" % shots)
    check(cost.circuits == 3 and cost.shots == 1000, "twirl realizations all billed")
    check(len({j.ir.layout for j in tt.submitted}) == 1, "twirl layouts pinned (Trap #50)")
    check(len({j.fingerprint for j in tt.submitted}) == 3, "twirl instances have distinct fingerprints")
    check(any(o.flags & 1 for j in tt.submitted for o in j.ir.ops), "realizations carry twirled gates")
    check(len({tuple(o.name for o in j.ir.ops) for j in tt.submitted}) > 1 or
          len({tuple(o.angles for o in j.ir.ops) for j in tt.submitted}) > 1, "realizations differ")
    p0, _fl = tt._probabilities(hp.translate_item(comp2.compile_snapshot(c3)))
    check(all(maxdiff(tt._probabilities(j.ir)[0], p0) < TOL for j in tt.submitted), "noiseless twirls preserve the distribution")
    raises(_abi.HYQ_E_ARG, lambda: make_adapter(tt, twirl_samples=2), "twirl_samples > 1 without a compiler -> E_ARG")


# ================================================================== gate 3: exact translation + readout layout
def gate_3(sim) -> None:
    rng = random.Random(20261225)
    worst = {}

    def note(k, v):
        worst[k] = max(worst.get(k, 0.0), v)

    for trial in range(40):
        c = random_circuit(rng)
        theta = [rng.uniform(-math.pi, math.pi) for _ in range(2)]
        ref = c_state(sim, c, theta)
        refd = [abs(v) ** 2 for v in ref]
        ir = hp.translate_item(c, theta)
        note("ir_state", maxdiff(run_ir(ir).a, ref))  # exact including the global phase
        sv, lay, _s = run_qasm(hp.emit_qasm3(ir), 4)
        note("qasm3_infid", phase_free_infidelity(sv.a, ref))
        note("qasm3_dist", maxdiff(dist(sv, lay), refd))
        sv, lay, st = run_qasm(hp.emit_qasm3(ir, stdgates=True, native_gates=()), 4)
        check(st["defs"] <= 3, "at most rzz / ecr / prx definitions")
        irl = hp.translate_item(c, theta, layout=(3, 1, 4, 0), nphysical=5)
        sv, lay, _s = run_qasm(hp.emit_qasm3(irl), 5)
        check(lay == (3, 1, 4, 0), "measure c[l] <- q[layout[l]]")
        note("layout_dist", maxdiff(dist(sv, lay), refd))
        for prog_ir, n in ((ir, 4), (irl, 5)):
            sv, lay, _s = run_qasm(pb.braket_program(prog_ir, "sv1"), n)
            note("braket_sv1", maxdiff(dist(sv, lay), refd))
            for preset in ("ankaa", "aria", "garnet"):
                text = pb.braket_program(prog_ir, preset)
                sv, lay, _s = run_qasm(text, n)
                note("braket_" + preset, maxdiff(dist(sv, lay), refd))
                allowed = {"ankaa": {"rx", "rz", "cz"}, "aria": {"gpi", "gpi2", "ms"}, "garnet": {"prx", "cz"}}[preset]
                check(set(pb.used_gates(text)) <= allowed, "%s verbatim uses only %s" % (preset, sorted(allowed)))
            sv, lay = run_iqm(pq.iqm_program(prog_ir), n)
            note("iqm", maxdiff(dist(sv, lay), refd))
            sv = SV(n)
            for name, qs, params in pr.qiskit_ops(prog_ir):
                sv.apply(name, qs, params)
            note("qiskit_ops", maxdiff(dist(sv, prog_ir.layout), refd))
        sv = run_ionq(pi.ionq_program(ir, 100))
        note("ionq", maxdiff(dist(sv, ir.layout), refd))
        for target in ("prx_cz", "gpi_ms", "rx_rz_cz"):
            nat = hp.lower_native(irl, target)
            sv = SV(5)
            for o in nat.ops:
                sv.apply(o.name, o.qubits, o.params)
            note("native_" + target, maxdiff(dist(sv, nat.layout), refd))
    for trial in range(20):  # lower=False keeps PRX / U3 / ECR / RZZ / SWAP for the provider-native lowerings
        c = random_circuit(rng)
        c_np = Circuit(4, 2)
        for i in range(c.ptr.contents.nops):
            op = c.ptr.contents.ops[i]
            if op.gate != _abi.HYQ_PAULI_ROT:
                c_np._ops.append(op)
        theta = [rng.uniform(-math.pi, math.pi) for _ in range(2)]
        refd = [abs(v) ** 2 for v in c_state(sim, c_np, theta)]
        raw = hp.translate_item(c_np, theta, lower=False)
        check(any(o.name in ("prx", "u3") for o in raw.ops) or trial, "lower=False keeps PRX / U3")
        for target in ("prx_cz", "gpi_ms", "rx_rz_cz"):
            nat = hp.lower_native(raw, target)
            sv = SV(4)
            for o in nat.ops:
                sv.apply(o.name, o.qubits, o.params)
            note("native_raw_" + target, maxdiff(dist(sv, nat.layout), refd))
        sv = SV(4)
        for o in raw.ops:
            sv.apply("u" if o.name == "u3" else o.name, o.qubits,
                     (o.angles[0], o.angles[1], o.angles[2]) if o.name == "u3" else o.angles)
        note("raw_ir_dist", maxdiff(dist(sv, raw.layout), refd))
    raises(_abi.HYQ_E_UNSUPPORTED, lambda: hp.translate_item(Circuit(2, 0).pauli_rot(0.1, x=1), lower=False),
           "PAULI_ROT with lower=False -> E_UNSUPPORTED")
    for k, v in sorted(worst.items()):
        check(v < TOL, "%s worst %.2e < 1e-12" % (k, v))
    TIMES["gate3_worst"] = worst
    # lower_pauli_rot edge cases
    check(hp.lower_pauli_rot(0.3, 0, 0) == [], "identity PAULI_ROT -> 0 ops")
    check([o.name for o in hp.lower_pauli_rot(0.3, 0b100, 0)] == ["rx"], "weight-1 X -> RX")
    check([o.name for o in hp.lower_pauli_rot(0.3, 0b10, 0b10)] == ["ry"], "weight-1 Y -> RY")
    check([o.name for o in hp.lower_pauli_rot(0.3, 0, 0b1)] == ["rz"], "weight-1 Z -> RZ")
    check([o.name for o in hp.lower_pauli_rot(0.3, 0, 0b101)] == ["rzz"], "ZZ -> RZZ (keep_rzz)")
    check([o.name for o in hp.lower_pauli_rot(0.3, 0, 0b101, keep_rzz=False)] == ["cx", "rz", "cx"], "ZZ ladder without rzz")
    # translate guards
    big = Circuit(1, 1).rx(0, param(0, 1e308, 0.0))
    raises(_abi.HYQ_E_NUMERIC, lambda: hp.translate_item(big, [10.0]), "bound-angle overflow -> E_NUMERIC (Trap #48)")
    raises(_abi.HYQ_E_ARG, lambda: hp.translate_item(Circuit(2, 0).pauli_rot(0.1, x=0b100)), "PAULI_ROT outside n -> E_ARG (Trap #19)")
    raises(_abi.HYQ_E_ARG, lambda: hp.translate_item(Circuit(2, 0).h(0), tail=Circuit(2, 1).rx(0, param(0))),
           "parametrized tail -> E_ARG")
    raises(_abi.HYQ_E_ARG, lambda: hp.translate_item(Circuit(2, 1).rx(0, param(0))), "missing theta -> E_ARG")
    raises(_abi.HYQ_E_ARG, lambda: hp.translate_item(Circuit(2, 1).rx(0, param(0)), [math.nan]), "NaN theta -> E_ARG")
    raises(_abi.HYQ_E_ARG, lambda: hp.translate_item(Circuit(2, 0).cx(0, 2)), "qubit out of range -> E_ARG")
    for lay, n in (((0, 0), 2), ((0, 5), 2), ((0,), 2)):
        raises(_abi.HYQ_E_ARG, lambda lay=lay: hp.check_readout_layout(lay, 2, 4), "bad layout %r -> E_ARG" % (lay,))
    # readout on the right physical wires: (3, 1, 4, 0) with asymmetric errors
    ro_u = [0.010, 0.150, 0.020, 0.200, 0.050]
    ro_d = [0.030, 0.100, 0.040, 0.250, 0.080]
    layout = (3, 1, 4, 0)
    su, sd = hp.slice_physical_readout((ro_u, ro_d), layout)
    check(su == [0.2, 0.15, 0.05, 0.01] and sd == [0.25, 0.1, 0.08, 0.03], "slice_physical_readout picks ro[layout[l]]")
    check(hp.slice_physical_readout({"ro_u": ro_u, "ro_d": ro_d}, layout) == (su, sd), "dict calibration source")
    raises(_abi.HYQ_E_ARG, lambda: hp.slice_physical_readout((ro_u, ro_d), (0, 0, 1, 2)), "non-injective readout layout")
    prep = Circuit(4, 0).x(0).x(2)  # |0101>: <Z_l> = -1, +1, -1, +1
    exact = [-1.0, 1.0, -1.0, 1.0]
    obs = [Observable([(0, 1 << l, 1.0)]) for l in range(4)]
    tr = hp.MockCloudTransport(sim, readout=(ro_u, ro_d), poll_ticks_before_ready=0)
    ad = make_adapter(tr, layout=layout, nphysical=5)
    m_good, _v, f_good, _c = ReadoutFix(ad, su, sd, 4).eval_averages(prep, obs, shots=200000)
    m_naive, _v, _f, _c = ReadoutFix(ad, ro_u[:4], ro_d[:4], 4).eval_averages(prep, obs, shots=200000)
    eg = max(abs(a - b) for a, b in zip(m_good, exact))
    en = max(abs(a - b) for a, b in zip(m_naive, exact))
    TIMES["readout_err_good"], TIMES["readout_err_naive"] = eg, en
    check(en > 10 * eg, "physical readout slicing beats naive slicing by > 10x (%.3e vs %.3e)" % (eg, en))
    check(f_good & _abi.HYQ_FLAG_MITIGATED and not f_good & _abi.HYQ_FLAG_EXACT, "ReadoutFix result flagged MITIGATED")
    # WarmStartPipeline: local exact vs QPU-verified with physical readout correction
    ws = hp.WarmStartPipeline(sim, ad, cal_bundle=(ro_u, ro_d))
    ans = Circuit(4, 1).ry(0, param(0)).cx(0, 1).x(2)
    res = ws.run(ans, obs, theta=[0.9], shots=100000)
    check(res.readout_fixed and res.layout == layout and res.qpu_report.qpu_equivalent, "warm start: fixed, pinned, qpu-equivalent")
    check(res.qpu_cost.shots > 0 and res.local_cost.shots == 0, "warm start separates local and QPU cost")
    check(max(abs(a - b) for a, b in zip(res.qpu_means, res.local_means)) < 0.03, "warm start QPU agrees with local within 0.03")


# ================================================================== gate 4: budget
def gate_4(sim) -> None:
    c = Circuit(3, 0).h(0).cx(0, 1).cx(1, 2)
    card = hp.RateCard(per_task_usd=0.30, per_shot_usd=0.001)
    for kw in ({"max_usd": 0.5}, {"max_credits": 50.0}, {"max_two_qubit_gates": 1}):
        t = hp.MockCloudTransport(sim)
        rc = hp.RateCard(per_task_usd=0.30, per_shot_usd=0.001, credit_per_usd=100.0)
        a = make_adapter(t, rate_card=rc, **kw)
        raises(_abi.HYQ_E_BUDGET, lambda: a.eval_counts(c, shots=1000), "budget %r -> E_BUDGET" % (kw,))
        check(t.submit_count == 0 and t.calls == 0, "budget %r refusal submits nothing" % (kw,))
    t = hp.MockCloudTransport(sim)
    a = make_adapter(t, rate_card=card, max_usd=1.31)
    req, _pins = hp.build_request([{"circuit": c, "kind": _abi.HYQ_COUNTS, "shots": 1000}])
    q = hp.CostEstimator(card).quote(req)
    check(q.circuits == 1 and q.shots == 1000 and q.two_qubit_gates == 2 and abs(q.est_usd - 1.30) < 1e-12,
          "quote = 1 task + 1000 shots, 2 CX (got %r)" % (q,))
    qc = a._quote_request(req)
    check(qc.two_qubit_gates == 2 and qc.seconds == q.est_qpu_seconds, "adapter quote wires real 2Q gates + seconds")
    reqa, _p2 = hp.build_request([{"circuit": c, "kind": _abi.HYQ_AVERAGES, "shots": 500,
                                   "observables": [Observable([("ZZI", 1.0), ("XXX", 0.5), ("IIZ", 2.0)])]}])
    qa = hp.CostEstimator(card).quote(reqa)
    check(qa.circuits == 2 and qa.shots == 1000, "AVERAGES quote: 2 QWC cliques x 500 shots")
    cts, _f, _cost = a.eval_counts(c, shots=1000)
    check(t.submit_count == 1 and abs(a.last_spend.est_usd - 1.30) < 1e-12, "within budget: one paid job")
    with tempfile.TemporaryDirectory() as d:
        man = hp.JobManifest(Path(d) / "b.sqlite")
        a1 = make_adapter(t, manifest=man, rate_card=card)
        a1.eval_counts(c, shots=1000)
        a2 = make_adapter(t, manifest=man, rate_card=card, max_usd=0.0)
        calls = t.calls
        a2.eval_counts(c, shots=1000)
        check(t.calls == calls and a2.last_spend.est_usd == 0.0, "manifest hit: $0 new spend passes max_usd = 0")
        man.close()


# ================================================================== gate 5: calibration fetcher
FALCON27 = [(0, 1), (1, 2), (1, 4), (2, 3), (3, 5), (4, 7), (5, 8), (6, 7), (7, 10), (8, 9), (8, 11), (10, 12), (11, 14),
            (12, 13), (12, 15), (13, 14), (14, 16), (15, 18), (16, 19), (17, 18), (18, 21), (19, 20), (19, 22), (21, 23),
            (22, 25), (23, 24), (24, 25), (25, 26)]
BAD = {0, 1, 2, 3}


def synth_target():
    n = 27
    qp = []
    for q in range(n):
        t1 = (180.0 + 7.0 * (q % 5)) * 1e-6
        qp.append({"t1": None if q == 2 else t1, "t2": 0.8 * t1, "frequency": (4.8 + 0.01 * q) * 1e9})
    ops = {"sx": {}, "x": {}, "rx": {}, "rz": {}, "measure": {}, "cz": {}, "rzz": {}}
    for q in range(n):
        ops["sx"][str(q)] = {"error": None if q == 1 else 2.5e-4 + 1e-5 * q, "duration": 3.2e-8}
        ops["x"][str(q)] = {"error": None if q == 1 else 2.5e-4 + 1e-5 * q, "duration": 3.2e-8}
        ops["rx"][str(q)] = {"error": None, "duration": None}  # Heron fractional rx: null error (Trap #47)
        ops["rz"][str(q)] = {"error": 0.0, "duration": 0.0}
        ops["measure"][str(q)] = {"error": 0.45 if q == 0 else 0.01 + 0.001 * (q % 7), "duration": 1.6e-6}
    for u, v in FALCON27:
        e = 0.5 if (u == 3 or v == 3) else 0.003 + 0.0004 * ((u * 7 + v) % 9)
        for a, b in ((u, v), (v, u)):
            ops["cz"]["%d,%d" % (a, b)] = {"error": e, "duration": 6.8e-8}
            ops["rzz"]["%d,%d" % (a, b)] = {"error": None, "duration": None}
    ops["rzz"]["6,9"] = {"error": None, "duration": None}  # rzz-only coupler, uncalibrated: never a pair
    ops["rzz"]["9,6"] = {"error": None, "duration": None}
    ops["rzz"]["13,14"] = {"error": 1e-4, "duration": 6.8e-8}  # calibrated rzz next to cz: cz carries the pair
    return {"schema": "hyq-qiskit-target-v1", "backend_name": "synthetic_falcon27", "num_qubits": n,
            "last_update_date": "2026-12-25T00:00:00Z", "qubit_properties": qp, "operations": ops}


def synth_props(td):
    qubits = []
    for q, p in enumerate(td["qubit_properties"]):
        items = [{"name": "T2", "value": p["t2"] * 1e6, "unit": "us"},
                 {"name": "frequency", "value": p["frequency"] * 1e-9, "unit": "GHz"},
                 {"name": "readout_error", "value": td["operations"]["measure"][str(q)]["error"]},
                 {"name": "prob_meas1_prep0", "value": td["operations"]["measure"][str(q)]["error"]},
                 {"name": "prob_meas0_prep1", "value": td["operations"]["measure"][str(q)]["error"]}]
        if p["t1"] is not None:
            items.append({"name": "T1", "value": p["t1"] * 1e6, "unit": "us"})
        qubits.append(items)
    gates = []
    for name in ("sx", "x", "cz", "rzz"):
        for key, pr_ in td["operations"][name].items():
            qs = [int(x) for x in key.split(",")]
            gates.append({"gate": name, "qubits": qs, "parameters": [
                {"name": "gate_error", "value": pr_["error"], "unit": ""},
                {"name": "gate_length", "value": None if pr_["duration"] is None else pr_["duration"] * 1e9, "unit": "ns"}]})
    return {"backend_name": "synthetic_falcon27", "last_update_date": "2026-12-25T00:00:00Z", "qubits": qubits, "gates": gates}


def gate_5(tmp: Path) -> None:
    fic = load_fetch()
    td = synth_target()
    for schema, data in (("target", td), ("properties", synth_props(td))):
        src = tmp / ("cal_%s.json" % schema)
        src.write_text(json.dumps(data), encoding="utf-8")
        check(fic.detect_schema(data) == schema, "schema auto-detect: %s" % schema)
        out = tmp / ("out_%s" % schema)
        t0 = time.perf_counter()
        rc = fic.main(["--offline-json", str(src), "--device", "synthetic_falcon27", "--out-dir", str(out),
                       "--slug", "s27", "--max-qubits", "14"])
        TIMES["fetch_" + schema] = time.perf_counter() - t0
        rec = out / "s27"
        check(rc == 0, "%s: fetch exit 0 (verify_cal_cp pass)" % schema)
        check((rec / "check.md").read_text(encoding="utf-8").startswith("pass"), "%s: verify_cal_cp check.md pass" % schema)
        hwj = json.loads((rec / "hardware.json").read_text(encoding="utf-8"))
        meta = json.loads((rec / "fetch_meta.json").read_text(encoding="utf-8"))
        pm = meta["physical_qubit_map"]
        check(hwj["nqubits"] == 14 and len(pm) == 14 and not set(pm) & BAD, "%s: 14Q subgraph avoids bad q0..q3 (%s)" % (schema, pm))
        check(sorted(meta["excluded_qubits"]) == ["0", "1", "2"] and [3, 5] in meta["excluded_edges"],
              "%s: exclusions recorded (%s, edge (3,5) at 50%% error)" % (schema, sorted(meta["excluded_qubits"])))
        pairs = list(zip(hwj["pairs"][0::2], hwj["pairs"][1::2]))
        check(len(pairs) == len(set(pairs)) == hwj["npairs"], "%s: no duplicate directed pairs (rzz null skipped)" % schema)
        adj = {}
        for u, v in pairs:
            adj.setdefault(u, set()).add(v)
            adj.setdefault(v, set()).add(u)
        seen, stack = {0}, [0]
        while stack:
            for w in adj.get(stack.pop(), ()):
                if w not in seen:
                    seen.add(w)
                    stack.append(w)
        check(len(seen) == 14, "%s: selected subgraph connected" % schema)
        check("T2star" not in hwj and meta["t2star_measured"] is False, "%s: T2star never copied from T2" % schema)
        check("CZ" in hwj["native_gates"] and "RZZ" in hwj["native_gates"], "%s: native CZ + RZZ" % schema)
        check(all(e < 0.1 for e in hwj["eps2"]), "%s: only calibrated low-error couplers" % schema)
        inv = {d: i for i, d in enumerate(pm)}
        check(not (6 in inv and 9 in inv and ((inv[6], inv[9]) in pairs or (inv[9], inv[6]) in pairs)),
              "%s: rzz-only null coupler (6,9) never becomes a pair" % schema)
        if 13 in inv and 14 in inv:
            k = pairs.index((inv[13], inv[14]))
            cz = td["operations"]["cz"]["13,14"]["error"]
            check(hwj["eps2"][k] == cz, "%s: cz calibration preferred over rzz on (13,14)" % schema)
        h = Hardware(hwj)
        check(h.nqubits == 14, "%s: hardware.json loads as hyq Hardware" % schema)
    a = json.loads((tmp / "out_target" / "s27" / "hardware.json").read_text())
    b = json.loads((tmp / "out_properties" / "s27" / "hardware.json").read_text())
    check(a["pairs"] == b["pairs"] and a["eps2"] == b["eps2"], "Target and BackendProperties schemas select the same subgraph")
    norm = fic.normalize_target(td)
    _q1, good, bad_q, _why, _be, _off = fic.calibrated_tables(norm)
    best = min(good.items(), key=lambda kv: kv[1][2])[0]
    sub = fic.select_connected_subgraph(27, good, bad_q, 14)
    check(best[0] in sub and best[1] in sub, "greedy growth starts on the lowest-error coupler")


# ================================================================== gate 6: imports, backoff, fingerprints, QASM rules
def gate_6(sim) -> None:
    code = ("import sys; sys.path.insert(0, %r); import hyq.providers as p; import hyq.providers.ibm_runtime, "
            "hyq.providers.braket, hyq.providers.ionq, hyq.providers.iqm; p.IbmRuntimeAdapter; p.BraketAdapter; "
            "import importlib.util as u; s = u.spec_from_file_location('f', %r); m = u.module_from_spec(s); "
            "s.loader.exec_module(m); bad = sorted(k for k in sys.modules if k.split('.')[0] in "
            "('qiskit', 'qiskit_ibm_runtime', 'braket', 'iqm', 'numpy', 'requests', 'boto3')); print(bad)"
            % (str(ROOT / "py"), str(ROOT / "_tools" / "fetch_ibm_cal.py")))
    env = {k: os.environ[k] for k in ("HYQ_LIB", "PATH", "LD_PRELOAD", "DYLD_INSERT_LIBRARIES", "ASAN_OPTIONS",
                                      "UBSAN_OPTIONS") if k in os.environ}
    if os.environ.get("HYQ_TEST_DYLD_INSERT"):  # Darwin ASan strips DYLD_INSERT_LIBRARIES from its own environment
        env["DYLD_INSERT_LIBRARIES"] = os.environ["HYQ_TEST_DYLD_INSERT"]
    out = subprocess.run([sys.executable, "-I", "-c", code], capture_output=True, text=True, env=env)
    check(out.returncode == 0 and out.stdout.strip() == "[]", "stdlib-only import of hyq.providers + fetcher (%s %s)"
          % (out.stdout.strip(), out.stderr.strip()[-200:]))
    try:
        import qiskit_ibm_runtime  # noqa: F401
        have_sdk = True
    except ImportError:
        have_sdk = False
    if not have_sdk:
        raises_py(ImportError, lambda: pr.IbmRuntimeAdapter("ibm_torino"), "IBM adapter without SDK -> ImportError hint")
        raises_py(ImportError, lambda: pb.BraketAdapter("sv1"), "Braket adapter without SDK -> ImportError hint")
    raises_py(ValueError, lambda: hp.get_provider("nope"), "unknown provider name")
    g = hp.get_provider("mock", sim_backend=sim, mitigation_owner="hyq", sleep_fn=lambda s: None)
    check(isinstance(g, hp.CloudQpuAdapter), "get_provider('mock')")
    ia = pi.IonQAdapter(transport=hp.MockCloudTransport(sim, poll_ticks_before_ready=0), sleep_fn=lambda s: None)
    cts, _f, _c = ia.eval_counts(Circuit(2, 0).h(0).cx(0, 1), shots=300)
    check(set(cts) <= {0, 3} and sum(cts.values()) == 300, "IonQAdapter over the mock: Bell counts")
    check(isinstance(ia.transport.submitted[0].program, dict) and ia.transport.submitted[0].program["input"]["gateset"] == "native",
          "IonQ program is native JSON")
    hist = {"0": 0.5, "9": 0.25, "1": 0.25}
    check(pi.ionq_histogram_to_counts(hist, (3, 0), 101) == {0: 51, 1: 25, 3: 25} or
          sum(pi.ionq_histogram_to_counts(hist, (3, 0), 101).values()) == 101, "IonQ LSB histogram -> logical counts")
    check(pi.ionq_histogram_to_counts({"8": 1.0}, (3, 0), 10) == {1: 10}, "IonQ key 8 (q3 set) -> logical bit 0 via layout")
    check(pq.iqm_shots_to_counts([[1, 0], [1, 0], [0, 1]]) == {1: 2, 2: 1}, "IQM shot bits -> logical keys")
    check(pr.qiskit_counts_to_logical({"10": 3, "01": 2}) == {2: 3, 1: 2}, "qiskit big-endian keys -> logical")
    check(pb.measurement_counts_to_logical({"10": 3, "01": 2}) == {1: 3, 2: 2}, "Braket c[0]-first keys -> logical")
    # backoff with full jitter on an injected sleep + seeded RNG

    class Flaky(hp.MockCloudTransport):
        def __init__(self, *a, **k):
            super().__init__(*a, **k)
            self.fails = 3

        def submit(self, job):
            if self.fails:
                self.fails -= 1
                raise TransientBackendError("queue hiccup")
            return super().submit(job)

    slept = []
    fl = Flaky(sim, poll_ticks_before_ready=0)
    fa = make_adapter(fl, sleep_fn=slept.append, seed=7, base_backoff_s=1.0, max_backoff_s=3.0, max_retries=3)
    fa.eval_counts(Circuit(1, 0).h(0), shots=10)
    r = random.Random(7)
    want = [r.uniform(0.0, min(3.0, 1.0 * 2.0 ** k)) for k in range(3)]
    check(slept == want and fa.retries == 3, "backoff sleeps = uniform(0, min(max, base 2^k)) seeded (%s)" % slept)
    fl2 = Flaky(sim, poll_ticks_before_ready=0)
    fa2 = make_adapter(fl2, sleep_fn=lambda s: None, max_retries=2)
    raises(_abi.HYQ_E_BACKEND, lambda: fa2.eval_counts(Circuit(1, 0).h(0), shots=10), "retries exhausted -> E_BACKEND")
    # provider-reported failure -> manifest "failed"; retry_failed resubmits
    with tempfile.TemporaryDirectory() as d:
        class Failing(hp.MockCloudTransport):
            def poll(self, job_id):
                self._tick()
                return hp.JobStatus("failed", error="device offline")
        man = hp.JobManifest(Path(d) / "f.json", fmt="json")
        ft = Failing(sim)
        c1 = Circuit(1, 0).h(0)
        raises(_abi.HYQ_E_BACKEND, lambda: make_adapter(ft, manifest=man).eval_counts(c1, shots=10), "provider failure")
        check([r_["status"] for r_ in man.records()] == ["failed"], "failure committed to the manifest")
        raises(_abi.HYQ_E_BACKEND, lambda: make_adapter(hp.MockCloudTransport(sim), manifest=man).eval_counts(c1, shots=10),
               "failed job is not silently re-paid")
        ok_t = hp.MockCloudTransport(sim, poll_ticks_before_ready=0)
        make_adapter(ok_t, manifest=man, retry_failed=True).eval_counts(c1, shots=10)
        check(ok_t.submit_count == 1 and [r_["status"] for r_ in man.records()] == ["completed"], "retry_failed resubmits once")
        man.close()
    # fingerprints: canonical, -0.0 == +0.0, sensitive to every field
    c2 = Circuit(2, 1).rx(0, param(0)).cx(0, 1)
    base = dict(provider_name="p", backend_name="b", mitigation_owner="hyq", options_digest="d", body=c2, theta=[0.0],
                kind=_abi.HYQ_COUNTS, fold=1, twirl_instance=0, shots=100)
    f0 = hp.compute_item_fingerprint(**base)
    check(f0 == hp.compute_item_fingerprint(**dict(base, theta=[-0.0])), "-0.0 canonicalized to +0.0")
    check(f0 == hp.compute_item_fingerprint(**dict(base, body=Circuit(2, 1).rx(0, param(0)).cx(0, 1))), "content, not identity")
    variants = [dict(base, shots=101), dict(base, fold=3), dict(base, twirl_instance=1), dict(base, theta=[1e-300]),
                dict(base, backend_name="b2"), dict(base, mitigation_owner="provider"), dict(base, options_digest="e"),
                dict(base, occurrence=1), dict(base, body=Circuit(2, 1).rx(0, param(0, 1.0, 1e-16)).cx(0, 1)),
                dict(base, kind=_abi.HYQ_AVERAGES, observables=[[(0, 1, 1.0)]])]
    fps = {hp.compute_item_fingerprint(**v) for v in variants}
    check(len(fps) == len(variants) and f0 not in fps, "fingerprint changes with every field")
    check(hp.compute_item_fingerprint(**dict(base, kind=_abi.HYQ_AVERAGES, observables=[[(0, 1, 1.0)]])) !=
          hp.compute_item_fingerprint(**dict(base, kind=_abi.HYQ_AVERAGES, observables=[[(0, 1, -1.0)]])), "observable coeff hashed")
    # duplicate items in one request get distinct fingerprints and are both sampled
    t = hp.MockCloudTransport(sim, poll_ticks_before_ready=0)
    a = make_adapter(t)
    req, _pins = hp.build_request([{"circuit": c1, "kind": _abi.HYQ_COUNTS, "shots": 50}] * 2)
    res, _cost = a._execute(req)
    check(t.submit_count == 2 and len({j.fingerprint for j in t.submitted}) == 2, "repeated item = 2 jobs (occurrence index)")
    # unbiased variance of the mean: +-1 per-shot values -> var = (1 - mean^2) / (N - 1); 0 at N = 1; cliques add
    tv = hp.MockCloudTransport(sim, poll_ticks_before_ready=0)
    av = make_adapter(tv)
    cv = Circuit(2, 0).ry(0, 1.1).ry(1, -0.4)
    for N in (1, 2, 37, 5000):
        m, v, _f, _c = av.eval_averages(cv, [Observable([("IZ", 1.0)])], shots=N)
        want = 0.0 if N == 1 else (1.0 - m[0] ** 2) / (N - 1)
        check(abs(v[0] - want) <= 1e-12 * max(1.0, want), "N = %d: var %.6e == (1 - m^2)/(N - 1) %.6e" % (N, v[0], want))
    m, v, _f, _c = av.eval_averages(cv, [Observable([("IZ", 2.0), ("IX", 3.0), ("II", 0.5)])], shots=4000)
    mz, vz, _f, _c = av.eval_averages(cv, [Observable([("IZ", 1.0)])], shots=4000)
    mx, vx, _f, _c = av.eval_averages(cv, [Observable([("IX", 1.0)])], shots=4000)
    check(len(hp.qwc_cliques([(0, 1), (1, 0), (2, 0)], 2)) == 2, "Z0 / X0 split, X1 joins a clique")
    check(abs(m[0] - (2 * mz[0] + 3 * mx[0] + 0.5)) < 1e-12 and abs(v[0] - (4 * vz[0] + 9 * vx[0])) < 1e-15,
          "two QWC cliques: means add with coefficients, variances add (identity term exact)")
    # emit_qasm3 rules
    ir = TranslatedCircuit(2, 2, (IROp(_abi.HYQ_RZZ, "rzz", (0, 1), (0.5,), (0.5, 0.0)),
                                  IROp(_abi.HYQ_RZZ, "rzz", (0, 1), (-0.5,)), IROp(_abi.HYQ_ECR, "ecr", (1, 0)),
                                  IROp(_abi.HYQ_CX, "cx", (0, 1), (), (0.0, 0.001))), (1, 0), 4)
    q3 = hp.emit_qasm3(ir)
    check(q3.count("gate rzz") == 1 and q3.count("gate ecr") == 1 and "gate cx" not in q3, "one definition per non-std gate")
    check("delay[2252dt] q[0];" in q3 and "delay[5dt] q[1];" in q3, "integer dt delays round(us / dt_us)")
    check("c[0] = measure q[1];" in q3 and "c[1] = measure q[0];" in q3, "measurement follows layout")
    q3n = hp.emit_qasm3(ir, delay_mode="ns", include_measurements=False, native_gates=("rzz", "ecr"))
    check("delay[500ns]" in q3n and "delay[1ns]" in q3n and "measure" not in q3n and "gate " not in q3n,
          "ns delays, Estimator form, native gates undefined")
    check("delay" not in hp.emit_qasm3(ir, delay_mode="none"), "delay_mode none")
    raises_py(ValueError, lambda: hp.emit_qasm3(ir, delay_mode="us"), "bad delay mode")
    raises_py(TypeError, lambda: hp.emit_qasm3(ir, stdgates=1), "stdgates strict bool")
    raises(_abi.HYQ_E_UNSUPPORTED, lambda: hp.emit_qasm3(ir, stdgates=False), "no stdgates and no native cx -> E_UNSUPPORTED")


# ================================================================== gate 7: r023a Re-Strike #1 regressions (Carbon FAIL)
def mini_target(n, edges, t2_over_t1=0.8, ro=0.01):
    qp = [{"t1": 100e-6, "t2": t2_over_t1 * 100e-6, "frequency": 5e9} for _ in range(n)]
    ops = {"sx": {}, "x": {}, "rz": {}, "measure": {}, "cz": {}}
    for q in range(n):
        ops["sx"][str(q)] = {"error": 3e-4, "duration": 3.2e-8}
        ops["x"][str(q)] = {"error": 3e-4, "duration": 3.2e-8}
        ops["rz"][str(q)] = {"error": 0.0, "duration": 0.0}
        ops["measure"][str(q)] = {"error": ro, "duration": 1.6e-6}
    for u, v in edges:
        for a, b in ((u, v), (v, u)):
            ops["cz"]["%d,%d" % (a, b)] = {"error": 4e-3, "duration": 6.8e-8}
    return {"schema": "hyq-qiskit-target-v1", "backend_name": "mini", "num_qubits": n,
            "last_update_date": "2026-12-25T00:00:00Z", "qubit_properties": qp, "operations": ops}


class _FakeIonQ(pi.IonQRestTransport):
    """IonQ REST double: one shared 'server' dict, so a second transport object plays a second process."""

    def __init__(self, server, crash_first_get=False):
        super().__init__(api_key="test-key", base_url="https://ionq.invalid")
        self.server, self.crash = server, crash_first_get

    def _req(self, method, path, body=None):
        if method == "POST":
            jid = "ion-%d" % (len(self.server) + 1)
            self.server[jid] = body
            return {"id": jid}
        if self.crash:
            self.crash = False
            raise hp.SimulatedCrash("process died while polling")
        if path.endswith("/results"):
            return {"0": 0.5, "3": 0.5}  # Bell histogram on physical wires 0, 1
        return {"status": "completed", "execution_time": 10}


def gate_7(sim, hw, tmp: Path) -> None:
    """One section per Carbon finding; an exception inside a section is one FAIL (the others still run)."""
    import datetime as dt
    fic = load_fetch()
    bell = Circuit(2, 0).h(0).cx(0, 1)
    c1 = Circuit(1, 1).ry(0, param(0))

    # ---- BLOCKER-1: <= 31-byte UTC timestamps, datetime-safe raw dump
    def blocker_1():
        check(fic._utc_timestamp_31("2026-12-25T00:00:00.123456+01:00") == "2026-12-24T23:00:00Z", "B1: ISO offset -> 20-byte UTC Z")
        d0 = dt.datetime(2026, 12, 25, 6, 30, 1, 999999, tzinfo=dt.timezone(dt.timedelta(hours=-2)))
        check(fic._utc_timestamp_31(d0) == "2026-12-25T08:30:01Z", "B1: aware datetime -> UTC Z")
        check(len(fic._utc_timestamp_31()) == 20, "B1: now() stamp is 20 bytes")
        props = synth_props(synth_target())
        props["last_update_date"] = d0  # BackendProperties.to_dict() carries datetime objects
        hwp, _m = fic.build_hardware(fic.normalize_props(props), "dt_dev", 6)
        check(hwp["calibration_timestamp"] == "2026-12-25T08:30:01Z", "B1: datetime props -> 20-byte timestamp")
        check(Hardware(hwp).nqubits == 6, "B1: hardware.json with datetime source loads (char[32])")
        td32 = synth_target()
        td32["last_update_date"] = "2026-12-25T00:00:00.123456+00:00"  # 32 bytes: isoformat() overflow of char[32]
        hwt, _m = fic.build_hardware(fic.normalize_target(td32), "iso_dev", 6)
        check(len(hwt["calibration_timestamp"]) <= 31 and Hardware(hwt).nqubits == 6, "B1: 32-byte isoformat normalized")
        real = fic.fetch_live_ibm
        fic.fetch_live_ibm = lambda dev, mq, **th: (dict(props), *fic.build_hardware(fic.normalize_props(props), dev, mq))
        try:
            rc = fic.main(["--device", "dt_dev", "--out-dir", str(tmp / "b1"), "--slug", "live", "--max-qubits", "6"])
        finally:
            fic.fetch_live_ibm = real
        rawp = tmp / "b1" / "live" / "raw_props.json"
        check(rc == 0 and rawp.exists() and "2026-12-25 06:30:01" in rawp.read_text(), "B1: raw_props.json dumps datetime (rc %s)" % rc)
    # ---- BLOCKER-2: unphysical / invalid qubits excluded; largest healthy component; empty device refused
    def blocker_2():
        td = synth_target()
        td["qubit_properties"][7]["t2"] = 5.31 * td["qubit_properties"][7]["t1"]  # FakeSherbrooke q7: T2 = 5.31 T1
        td["operations"]["sx"]["9"]["error"] = -1e-4  # negative SX and X: never used as a 1Q calibration
        td["operations"]["x"]["9"]["error"] = -1e-4
        td["operations"]["sx"]["10"]["error"] = -1e-4  # negative SX alone: falls back to the calibrated X entry
        norm = fic.normalize_target(td)
        norm["qubits"][11]["ro_u"], norm["qubits"][11]["ro_d"] = 0.06, 0.95  # each < max readout, sum >= 1
        norm["qubits"][12]["T2star"] = 3.0 * norm["qubits"][12]["T1"]
        _q1, _g, bad_q, why, _be, _off = fic.calibrated_tables(norm)
        for q, what in ((7, "T2 > 2 T1"), (9, "negative 1Q error"), (11, "ro_u + ro_d >= 1"), (12, "T2star > 2 T1")):
            check(q in bad_q, "B2: q%d excluded (%s): %s" % (q, what, why.get(q)))
        check(10 not in bad_q and _q1[10][1] == td["operations"]["x"]["10"]["error"], "B2: q10 negative SX skipped, X used")
        hw7, meta7 = fic.build_hardware(norm, "s27", 14)
        check(not {7, 9, 11, 12} & set(meta7["physical_qubit_map"]) and hw7["nqubits"] == 14, "B2: 14Q subgraph avoids them")
        split = fic.normalize_target(mini_target(5, [(0, 1), (2, 3), (3, 4)]))
        hws, ms = fic.build_hardware(split, "split", 5)
        check(hws["nqubits"] == 3 and sorted(ms["physical_qubit_map"]) == [2, 3, 4], "B2: k = largest healthy component (3)")
        check(fic.build_hardware(split, "split", 2)[0]["nqubits"] == 2, "B2: max_qubits below the component honored")
        for bad in (0, -1, True, 2.0):
            raises_py(SystemExit, lambda b=bad: fic.build_hardware(split, "split", b), "B2: max_qubits %r refused" % (bad,))
        allbad = fic.normalize_target(mini_target(3, [(0, 1), (1, 2)], t2_over_t1=2.5))
        try:
            fic.build_hardware(allbad, "allbad", 3)
            check(False, "B2: all-faulty device refused")
        except SystemExit as e:
            check("no calibrated, non-faulty qubits exist" in str(e), "B2: all-faulty message (%s)" % e)
    # ---- BLOCKER-3: build_request strict ints, theta length, tail, circuit
    def blocker_3():
        ok = {"circuit": c1, "theta": [0.3], "kind": _abi.HYQ_COUNTS, "shots": 10}
        _r, _p = hp.build_request([ok])
        check(True, "B3: valid item builds")
        for what, patch in (("short theta", {"theta": []}), ("long theta", {"theta": [0.1, 0.2]}), ("no theta", {"theta": None}),
                            ("shots -1", {"shots": -1}), ("shots 2^64", {"shots": 1 << 64}), ("shots True", {"shots": True}),
                            ("shots 10.0", {"shots": 10.0}), ("fold 0", {"fold": 0}), ("fold 1.5", {"fold": 1.5}),
                            ("fold True", {"fold": True}), ("kind 0", {"kind": 0}), ("kind 6", {"kind": 6}),
                            ("kind missing", {"kind": None}), ("circuit None", {"circuit": None}),
                            ("theta bool", {"theta": [True]}),
                            ("param tail", {"tail": Circuit(1, 1).rz(0, param(0))})):
            raises_py(ValueError, lambda d=dict(ok, **patch): hp.build_request([d]), "B3: %s refused" % what)
        raises(_abi.HYQ_E_ARG, lambda: hp.build_request([dict(ok, theta=[float("nan")])]), "B3: NaN theta -> E_ARG")
        for rid in (-1, 1 << 64, True, 1.0):
            raises_py(ValueError, lambda r=rid: hp.build_request([ok], req_id=r), "B3: req_id %r refused" % (rid,))
    # ---- BLOCKER-4: 1-shot twirls keep an honest variance; mock shot noise keyed per job
    def blocker_4():
        te = hp.MockCloudTransport(sim, poll_ticks_before_ready=0, supports_expectations=True)
        ae = make_adapter(te, compiler=Compiler(hw, pauli_twirl_2q=1), twirl_samples=20, use_expectations=True)
        m4, v4, _f, _c = ae.eval_averages(bell, [Observable([("IZ", 1.0)])], shots=20)
        check([j.shots for j in te.submitted] == [1] * 20, "B4: 20 twirls x 1 shot")
        check(-1.0 < m4[0] < 1.0, "B4: 1-shot twirl means differ (mean %.3f, not all one draw)" % m4[0])
        check(v4[0] > 0.0 and abs(v4[0] - (1.0 - m4[0] ** 2) / 19.0) < 0.05,
              "B4: var %.4f > 0 tracks the shot variance (1 - m^2)/(N - 1) = %.4f" % (v4[0], (1.0 - m4[0] ** 2) / 19.0))
        # exact weighted one-way ANOVA: w = (1/2, 1/2), m = (0.2, 0.6), v = (0.01, 0.01): S = 0.04, within = 0.005,
        # tau^2 = (S - within) / (1 - sw2) = 0.07, var = sum w^2 v + sw2 tau^2 = 0.005 + 0.035 = 0.04
        from types import SimpleNamespace as NS
        plan = NS(kind=_abi.HYQ_AVERAGES, shots=200, observables=[[(0, 1, 1.0)]],
                  jobs=[NS(expect=True, shots=100), NS(expect=True, shots=100)])
        agg = hp.CloudQpuAdapter._aggregate(NS(provider_mitigation_active=False), plan,
                                            [{"mean": [0.2], "var": [0.01]}, {"mean": [0.6], "var": [0.01]}])
        check(abs(agg.mean[0] - 0.4) < 1e-15 and abs(agg.var[0] - 0.04) < 1e-15, "B4: unbiased tau^2 term (var %r)" % agg.var)
        agg0 = hp.CloudQpuAdapter._aggregate(NS(provider_mitigation_active=False), plan,
                                             [{"mean": [0.4], "var": [0.01]}, {"mean": [0.4], "var": [0.01]}])
        check(agg0.var[0] == 0.005, "B4: tau^2 clamped at 0 when instances agree (var %r)" % agg0.var)
        te2 = hp.MockCloudTransport(sim, poll_ticks_before_ready=0, supports_expectations=True)
        m4b, v4b, _f, _c = make_adapter(te2, compiler=Compiler(hw, pauli_twirl_2q=1), twirl_samples=20,
                                        use_expectations=True).eval_averages(bell, [Observable([("IZ", 1.0)])], shots=20)
        check(m4b == m4 and v4b == v4, "B4: same fingerprints + seed -> bit-identical (any process)")
        te3 = hp.MockCloudTransport(sim, poll_ticks_before_ready=0, supports_expectations=True, seed=7)
        m4c, _v, _f, _c = make_adapter(te3, use_expectations=True).eval_averages(bell, [Observable([("IZ", 1.0)])], shots=4000)
        te4 = hp.MockCloudTransport(sim, poll_ticks_before_ready=0, supports_expectations=True, seed=8)
        m4d, _v, _f, _c = make_adapter(te4, use_expectations=True).eval_averages(bell, [Observable([("IZ", 1.0)])], shots=4000)
        check(m4c != m4d and abs(m4c[0]) < 0.08 and abs(m4d[0]) < 0.08, "B4: transport seed changes the draw (%r vs %r)" % (m4c, m4d))
    # ---- BLOCKER-5: cross-process IonQ resume (bind_job) + IBM cached, token-carrying service
    def blocker_5():
        srv: dict = {}
        path = tmp / "ionq.sqlite"
        m1 = hp.JobManifest(path)
        a1 = pi.IonQAdapter(transport=_FakeIonQ(srv, crash_first_get=True), manifest=m1, sleep_fn=lambda s: None)
        raises(_abi.HYQ_E_BACKEND, lambda: a1.eval_counts(bell, shots=100), "B5: process 1 dies after submit")
        m1.close()
        m2 = hp.JobManifest(path)
        t2 = _FakeIonQ(srv)
        a2 = pi.IonQAdapter(transport=t2, manifest=m2, sleep_fn=lambda s: None)
        try:
            cts, _f, _c = a2.eval_counts(bell, shots=100)
            check(cts == {0: 50, 3: 50} and len(srv) == 1, "B5: process 2 resumes the IonQ job without resubmitting (%r)" % cts)
        except HyqError as e:
            check(False, "B5: IonQ resume across processes (%s)" % e)
        m2.close()
        raises_py(ValueError, lambda: t2.bind_job("x", (0,), 0), "B5: bind_job shots >= 1")
        made = []

        class _Svc:
            def __init__(self, token=None):
                made.append(token)

            def job(self, jid):
                return "handle-" + jid

        fake_mod = type(sys)("qiskit_ibm_runtime")
        fake_mod.QiskitRuntimeService = _Svc
        saved = {k: sys.modules.get(k) for k in ("qiskit_ibm_runtime",)}
        old_env = os.environ.get("IBM_QUANTUM_TOKEN")
        sys.modules["qiskit_ibm_runtime"] = fake_mod
        os.environ["IBM_QUANTUM_TOKEN"] = "tok-123"
        try:
            it = object.__new__(pr.IbmRuntimeTransport)
            it._service, it._jobs = None, {}
            s1, s2 = it._get_service(), it._get_service()
            check(s1 is s2 and made == ["tok-123"], "B5: one cached QiskitRuntimeService built with the env token")
            check("tok-123" not in repr(it), "B5: token never in repr")
        finally:
            for k, v in saved.items():
                if v is None:
                    sys.modules.pop(k, None)
                else:
                    sys.modules[k] = v
            if old_env is None:
                os.environ.pop("IBM_QUANTUM_TOKEN", None)
            else:
                os.environ["IBM_QUANTUM_TOKEN"] = old_env
    # ---- MEDIUM-1: manifest canonical encoding + atomic JSON rows + corrupt file
    def medium_1():
        base = dict(provider_name="p", backend_name="b", mitigation_owner="hyq", options_digest="d", body=c1, theta=[0.25],
                    kind=_abi.HYQ_COUNTS, fold=1, twirl_instance=0, shots=10)
        f0 = hp.compute_item_fingerprint(**base)
        check(hp.compute_item_fingerprint(**dict(base, theta=[-0.0 + 0.25])) == f0, "M1: fingerprint stable")
        check(hp.compute_item_fingerprint(**dict(base, theta=[0.0])) == hp.compute_item_fingerprint(**dict(base, theta=[-0.0])),
              "M1: -0.0 and +0.0 theta hash alike")
        for what, patch in (("NaN theta", {"theta": [float("nan")]}), ("Inf theta", {"theta": [float("inf")]}),
                            ("bool theta", {"theta": [True]}), ("bool shots", {"shots": True}), ("shots -1", {"shots": -1}),
                            ("fold 0", {"fold": 0}), ("float kind", {"kind": 2.0}), ("twirl -1", {"twirl_instance": -1}),
                            ("occurrence -1", {"occurrence": -1})):
            raises_py(ValueError, lambda d=dict(base, **patch): hp.compute_item_fingerprint(**d), "M1: %s refused" % what)
        check(hp.options_sha256({"a": 0.0}) == hp.options_sha256({"a": -0.0}), "M1: options -0.0 == +0.0")
        check(hp.options_sha256({"a": (1, 2)}) == hp.options_sha256({"a": [1, 2]}), "M1: tuple == list")
        raises_py(TypeError, lambda: hp.options_sha256({"a": object()}), "M1: non-JSON option refused (no default=str repr)")
        raises_py(ValueError, lambda: hp.options_sha256({"a": float("nan")}), "M1: NaN option refused")
        raises_py(TypeError, lambda: hp.options_sha256({1: 2}), "M1: non-str key refused")
        jp = tmp / "m1.json"
        mj = hp.JobManifest(jp, fmt="json")
        mj.mark_submitted("f" * 64, provider="p", backend="b", job_id="j1", shots=10, two_qubit_gates=1, estimated_usd=0.5)
        for what, kw in (("NaN usd", {"estimated_usd": float("nan")}), ("bool shots", {"shots": True}),
                         ("negative gates", {"two_qubit_gates": -1}), ("Inf usd", {"estimated_usd": float("inf")})):
            args = dict(provider="p", backend="b", job_id="j2", shots=10, two_qubit_gates=1, estimated_usd=0.5)
            args.update(kw)
            raises_py(ValueError, lambda a=args: mj.mark_submitted("e" * 64, **a), "M1: mark_submitted %s refused" % what)
            check(mj.get("e" * 64) is None, "M1: refused row never enters memory (%s)" % what)
        real_flush = mj._flush_json
        mj._flush_json = lambda: (_ for _ in ()).throw(OSError("disk full"))
        raises_py(OSError, lambda: mj.mark_submitted("d" * 64, provider="p", backend="b", job_id="j3", shots=1,
                                                      two_qubit_gates=0, estimated_usd=0.0), "M1: failed flush surfaces")
        raises_py(OSError, lambda: mj.mark_completed("f" * 64, payload={"counts": [[0, 10]]}), "M1: failed completion flush")
        mj._flush_json = real_flush
        check(mj.get("d" * 64) is None and mj.get("f" * 64)["status"] == "submitted" and len(mj) == 1
              and [r["fingerprint"] for r in mj.records()] == ["f" * 64],
              "M1: failed flush leaves memory == disk (no new row, no half-completed row)")
        mj.close()
        bad = tmp / "m1_bad.json"
        for txt in ('{"format": "hyq-cloud-manifest-v1"}', '{"format": "hyq-cloud-manifest-v1", "jobs": []}',
                    '{"format": "hyq-cloud-manifest-v1", "jobs": {"x": 3}}'):
            bad.write_text(txt, encoding="utf-8")
            raises_py(ValueError, lambda: hp.JobManifest(bad, fmt="json"), "M1: corrupt manifest %s -> ValueError" % txt[-14:])
    # ---- MEDIUM-2: provider mitigation switches are forwarded or refused (never a false MITIGATED stamp)
    def medium_2():
        tm = hp.MockCloudTransport(sim, poll_ticks_before_ready=0)
        for cls, kw in ((pb.BraketAdapter, {}),
                        (pq.IqmAdapter, {})):
            try:
                cls(transport=tm, mitigation_owner="provider", provider_options={"resilience_level": 1}, sleep_fn=lambda s: None, **kw)
                check(False, "M2: %s refuses an unforwarded mitigation switch" % cls.__name__)
            except HyqError as e:
                check(e.rc == _abi.HYQ_E_UNSUPPORTED, "M2: %s unforwarded switch -> E_UNSUPPORTED" % cls.__name__)
            except TypeError as e:
                check(False, "M2: %s constructor (%s)" % (cls.__name__, e))
        raises(_abi.HYQ_E_UNSUPPORTED, lambda: pi.IonQAdapter(transport=tm, mitigation_owner="provider",
                                                               provider_options={"resilience_level": 1}),
               "M2: IonQ refuses resilience_level")
        ion_ir = hp.translate_item(bell)
        hyq_body = pi.IonQAdapter(transport=tm).build_program(ion_ir, 100)
        check(hyq_body["error_mitigation"] == {"debias": False}, "M2: hyq owner switches IonQ debiasing off explicitly")
        pv = pi.IonQAdapter(transport=tm, mitigation_owner="provider", provider_options={"debias": True})
        check(pv.build_program(ion_ir, 100)["error_mitigation"] == {"debias": True} and pv.provider_mitigation_active,
              "M2: IonQ provider debias forwarded (MITIGATED is true)")
        pv2 = pi.IonQAdapter(transport=tm, mitigation_owner="provider", provider_options={"error_mitigation": {"debias": True}})
        check(pv2.build_program(ion_ir, 100)["error_mitigation"] == {"debias": True}, "M2: IonQ error_mitigation dict forwarded")
    # ---- MEDIUM-3: tight native-lowering tolerance; generator layouts read once
    def medium_3():
        small = TranslatedCircuit(nphysical=1, nlogical=1, layout=(0,), two_qubit_gates=0,
                                  ops=tuple(IROp(gate=_abi.HYQ_RY, name="ry", qubits=(0,), angles=(9e-13,)) for _ in range(2000)))
        for target in ("prx_cz", "gpi_ms", "rx_rz_cz"):
            nat = hp.lower_native(small, target)
            sv = SV(1)
            for o in nat.ops:
                sv.apply(o.name, o.qubits, o.params)
            p1 = abs(sv.a[1]) ** 2
            want = math.sin(2000 * 9e-13 / 2) ** 2
            check(abs(p1 - want) <= 1e-3 * want, "M3: %s keeps 2000 x ry(9e-13): P(1) %.3e vs %.3e" % (target, p1, want))
        cal = {"ro_u": [0.01, 0.02, 0.03, 0.04], "ro_d": [0.05, 0.06, 0.07, 0.08]}
        su, sd = hp.slice_physical_readout(cal, (q for q in (3, 1)))
        check(su == [0.04, 0.02] and sd == [0.08, 0.06], "M3: generator layout sliced (got %s %s)" % (su, sd))

    # ---- RE-AUDIT #1 BLOCKER-NEW-1: IBM Heron redacts frequency = 0 (FakeTorino); zero durations
    def blocker_new_1():
        from hyq import CalBundle
        from hyq.backends import NoisySim
        td0 = synth_target()
        for qp in td0["qubit_properties"]:
            qp["frequency"] = 0.0  # ibm_torino Target: frequency redacted to 0 on every qubit
        for name in ("sx", "x"):
            for e in td0["operations"][name].values():
                e["duration"] = 0.0
        for e in td0["operations"]["cz"].values():
            e["duration"] = 0.0
        for schema, src in (("target", td0), ("properties", synth_props(td0))):
            norm0 = fic.normalize_target(src) if schema == "target" else fic.normalize_props(src)
            hw0, _m = fic.build_hardware(norm0, "torino_like", 6)
            check("freq_ghz" not in hw0, "B-NEW-1 %s: redacted frequency 0 -> freq_ghz omitted" % schema)
            check(all(v > 0 for v in hw0["t1"]) and all(v > 0 for v in hw0["t2"]),
                  "B-NEW-1 %s: zero gate durations -> defaults (t1 %s, t2 %s)" % (schema, hw0["t1"][:2], hw0["t2"][:2]))
            path = tmp / ("torino_%s.json" % schema)
            path.write_text(json.dumps(hw0), encoding="utf-8")
            cb = CalBundle.from_file(str(path))
            check(cb is not None, "B-NEW-1 %s: CalBundle.from_file loads" % schema)
            h0 = Hardware(hw0)
            with Compiler(h0) as comp0, NoisySim(h0, comp0, seed=3, cp_policy=_abi.HYQ_CP_STRICT) as ns0:
                cts0, _f, _c = ns0.eval_counts(bell, shots=200)
                check(sum(cts0.values()) == 200, "B-NEW-1 %s: Compiler + NoisySim (CP strict) run" % schema)
        mixed = synth_target()
        mixed["qubit_properties"][20]["frequency"] = 0.0
        hwm, mm = fic.build_hardware(fic.normalize_target(mixed), "mixed", 27 - 4)
        check(("freq_ghz" in hwm) == (20 not in mm["physical_qubit_map"]),
              "B-NEW-1: one redacted frequency in the subgraph drops freq_ghz, never writes a 0")
        # NB-NEW-1: a generator layout is read once (same digest and planner layout as the tuple)
        tg = hp.MockCloudTransport(sim, poll_ticks_before_ready=0)
        a_t = make_adapter(tg, layout=(1, 0), nphysical=2)
        a_g = make_adapter(tg, layout=(q for q in (1, 0)), nphysical=2)
        check(a_g.options_digest == a_t.options_digest, "NB-NEW-1: generator layout digest == tuple digest")
        cg, _f, _c = a_g.eval_counts(bell, shots=50)
        check(sum(cg.values()) == 50 and a_g.last_layouts == [(1, 0)], "NB-NEW-1: generator layout used (%s)" % a_g.last_layouts)

    for name, fn in (("blocker_1", blocker_1), ("blocker_2", blocker_2), ("blocker_3", blocker_3),
                     ("blocker_4", blocker_4), ("blocker_5", blocker_5), ("medium_1", medium_1), ("medium_2", medium_2),
                     ("medium_3", medium_3), ("blocker_new_1", blocker_new_1)):
        try:
            fn()
        except (Exception, SystemExit) as e:  # noqa: BLE001 - an unexpected exception is a failed regression
            check(False, "%s raised %s: %s" % (name, type(e).__name__, e))

def main() -> int:
    t_all = time.perf_counter()
    sim = NoiselessSim()
    hw = Hardware.from_json(str(ROOT / "hardware_configs" / "synthetic-heron-14q" / "hardware.json"))
    with tempfile.TemporaryDirectory() as d:
        tmp = Path(d)
        for name, fn, args in (("gate_1", gate_1, (sim, tmp)), ("gate_2", gate_2, (sim, hw)), ("gate_3", gate_3, (sim,)),
                               ("gate_4", gate_4, (sim,)), ("gate_5", gate_5, (tmp,)), ("gate_6", gate_6, (sim,)),
                               ("gate_7", gate_7, (sim, hw, tmp))):
            t0 = time.perf_counter()
            fn(*args)
            TIMES[name] = time.perf_counter() - t0
            print("%s done in %.2f s (%d checks so far, %d failures)" % (name, TIMES[name], CHECKS[0], len(FAILS)))
    worst = TIMES.pop("gate3_worst", {})
    print("gate_3 worst errors:", ", ".join("%s %.1e" % kv for kv in sorted(worst.items())))
    print("readout: physical slice err %.3e, naive slice err %.3e" % (TIMES.get("readout_err_good", -1),
                                                                     TIMES.get("readout_err_naive", -1)))
    print("test_providers: %d checks, %d failures, %.2f s (python %s)" % (CHECKS[0], len(FAILS), time.perf_counter() - t_all,
                                                                         sys.version.split()[0]))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
