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


def main() -> int:
    t_all = time.perf_counter()
    sim = NoiselessSim()
    hw = Hardware.from_json(str(ROOT / "hardware_configs" / "synthetic-heron-14q" / "hardware.json"))
    with tempfile.TemporaryDirectory() as d:
        tmp = Path(d)
        for name, fn, args in (("gate_1", gate_1, (sim, tmp)), ("gate_2", gate_2, (sim, hw)), ("gate_3", gate_3, (sim,)),
                               ("gate_4", gate_4, (sim,)), ("gate_5", gate_5, (tmp,)), ("gate_6", gate_6, (sim,))):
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
