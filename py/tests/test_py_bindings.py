"""r010 kill gate for the hyq Python bindings (stdlib only). Run: make test-py (PYTHONPATH=py HYQ_LIB=...)."""
from __future__ import annotations

import ctypes
import gc
import json
import math
import os
import re
import struct
import sys
import tempfile
from pathlib import Path

import hyq
from hyq import (CMAES, COBYLA, HHL, RTQKLS, SKQD, SPSA, VQE, VQLS, ZNE, Circuit, Compiler, Csr, Hardware, HyqError,
                 NoiselessSim, NoisySim, Observable, PythonQpuBackend, QKernel, ReadoutFix, Record, RefStatevector,
                 Replay, Report, TransientBackendError, forward_to, param, promote_log, run, run_python_loop)
from hyq.backends import ItemResult
from hyq.report import Cost
from hyq import _abi

ROOT = Path(__file__).resolve().parents[2]
CFG = ROOT / "hardware_configs"
CONFIGS = ("ibmq-ourense-2019-09-29", "synthetic-heron-14q", "synthetic-eagle-14q")
CHECKS = FAILS = 0
U64 = (1 << 64) - 1


def check(ok: bool, msg: str) -> None:
    global CHECKS, FAILS
    CHECKS += 1
    if not ok:
        FAILS += 1
        print("FAIL: " + msg)


def bits(x: float) -> str:
    return struct.pack("<d", x).hex()


def fingerprint(r: Report) -> tuple:
    """Everything the parity gates compare bitwise (cost.seconds is a wall timer and is excluded)."""
    return (tuple(bits(v) for v in r.values), bits(r.error), r.flags, r.converged, r.problem_size, r.quantum_size,
            r.cost.circuits, r.cost.shots, r.cost.two_qubit_gates)


def raises(exc, fn, *a, **kw):
    try:
        fn(*a, **kw)
    except exc as e:
        return e
    return None


# ------------------------------------------------------------------ problems (fresh objects per call)
FM = lambda: Circuit(1, 2).ry(0, param(0)).rz(0, param(1))  # noqa: E731
X6 = [[0.1, 0.2], [-0.4, 0.5], [0.7, -0.3], [0.2, 0.9], [-0.6, 0.1], [1.1, -0.8]]
Y6 = [1.0, -1.0, 1.0, -1.0, 1.0, -1.0]


def mk_vqe(opt_cls=SPSA, **okw):
    c = Circuit(2, 2).ry(0, param(0)).ry(1, param(1)).cx(0, 1)
    H = Observable([("ZZ", 1.0), ("XI", 0.5), ("IZ", -0.3)])
    opt = opt_cls([0.1, 0.2], **(okw or {"max_evals": 40, "seed": 3}))
    return VQE(c, H, opt, shots_per_group=500, seed=5)


A_PAULI = [("II", 1.5), ("ZI", 0.3), ("IX", 0.2)]
ALGS = {
    "VQE": mk_vqe,
    "VQLS": lambda: VQLS(Csr.from_dense([[2.0, 0.5], [0.5, 1.0]]), [1.0, 0.0], max_iters=10),
    "SKQD": lambda: SKQD(Observable([("ZZ", 1.0), ("XI", 0.4), ("IX", 0.4)]), Circuit(2, 0).x(0), krylov_dim=3,
                         shots_per_step=500, seed=2),
    "RTQKLS": lambda: RTQKLS(Observable(A_PAULI), Circuit(2, 0).h(0), shots_per_circuit=1000, seed=4),
    "HHL": lambda: HHL(Observable(A_PAULI), Circuit(2, 0).h(0), shots=2000, seed=4),
    "QKernel": lambda: QKernel(FM(), X6, Y6, n_train=4, task_kind=_abi.HYQ_KERNEL_TASK_SVM, shots_per_entry=300),
}


# ------------------------------------------------------------------ gate 1
def gate1_abi() -> None:
    hdr = (ROOT / "include" / "hyq" / "core.h").read_text()
    m = re.search(r"#define\s+HYQ_ABI\s+(\d+)", hdr)
    check(m is not None and int(m.group(1)) == 3 == hyq.HYQ_ABI == _abi.LIB_ABI, "HYQ_ABI == 3 (header, bindings, lib)")
    check(len(_abi.SIZEOF) == 30, "30 ABI structs")
    for t, n in _abi.SIZEOF.items():
        check(ctypes.sizeof(t) == n, "sizeof(%s) == %d" % (_abi.C_NAMES[t], n))
    # mixed-width pointer fields that silently corrupt memory when mistyped
    check(dict(_abi.HyqCsr._fields_)["row_ptr"] == ctypes.POINTER(ctypes.c_size_t)
          and dict(_abi.HyqCsr._fields_)["col_ind"] == ctypes.POINTER(ctypes.c_int32), "csr row_ptr size_t*, col_ind int32_t*")
    check(dict(_abi.HyqHardware._fields_)["pairs"] == ctypes.POINTER(ctypes.c_int32), "hardware.pairs int32_t*")
    check(dict(_abi.HyqNative._fields_)["op_flags"] == ctypes.POINTER(ctypes.c_uint32), "native.op_flags uint32_t*")
    check(_abi.REPORT_FN._argtypes_[1] == ctypes.POINTER(_abi.HyqReport), "REPORT_FN arg 2 is hyq_report*")
    check(_abi.ERR_FN._restype_ == ctypes.c_void_p, "ERR_FN returns an address (c_void_p)")
    check(_abi.lib.hyq_zne_new.argtypes[1] == ctypes.POINTER(ctypes.c_int32), "zne folds int32_t*")
    check(_abi.lib.hyq_sim_noisy_new.argtypes[2] == ctypes.c_void_p and _abi.COMPILER_RUN_ADDR.value,
          "compile_cb typed c_void_p, fed the C symbol address")
    print("gate 1: HYQ_ABI %d, 30/30 struct sizes match (LP64)" % _abi.LIB_ABI)


# ------------------------------------------------------------------ gate 2
def gate2_parity() -> None:
    print("gate 2: C hyq_run vs Python run_python_loop (bitwise; cost.seconds excluded)")
    for name, mk in ALGS.items():
        fp = []
        for loop in (run, run_python_loop):
            with RefStatevector(7) as be:
                alg = mk()
                r = loop(alg, be)
                alg.close()
            fp.append(fingerprint(r))
            if loop is run:
                rep = r
        same = fp[0] == fp[1]
        check(same, "%s: C and Python loops bitwise identical" % name)
        check(len(rep.values) > 0 and rep.cost.circuits > 0, "%s: non-trivial report" % name)
        print("  %-8s nvalues %3d  circuits %4d  shots %6d  2q %5d  flags %2d  converged %d  error %-11s values[0] %-22r %s"
              % (name, len(rep.values), rep.cost.circuits, rep.cost.shots, rep.cost.two_qubit_gates, rep.flags, rep.converged,
                 "%.3e" % rep.error, rep.values[0], "IDENTICAL" if same else "DIFFER"))
    for cls, kw in ((CMAES, {"max_evals": 48, "seed": 9}), (COBYLA, {"max_evals": 40})):
        fp = []
        for loop in (run, run_python_loop):
            with RefStatevector(7) as be:
                fp.append(fingerprint(loop(mk_vqe(cls, **kw), be)))
        check(fp[0] == fp[1], "VQE + %s: C and Python loops bitwise identical" % cls.__name__)
    # budget: both loops stop BEFORE the request that would exceed it, with identical cost
    errs = []
    for loop in (run, run_python_loop):
        with RefStatevector(7) as be:
            errs.append(raises(HyqError, loop, mk_vqe(), be, {"max_circuits": 9}))
    check(all(e is not None and e.rc == _abi.HYQ_E_BUDGET for e in errs), "budget: HYQ_E_BUDGET from both loops")
    if all(errs):
        check(errs[0].cost.circuits == errs[1].cost.circuits <= 9 and errs[0].cost.shots == errs[1].cost.shots,
              "budget: identical cost at stop, <= max_circuits (%d)" % errs[0].cost.circuits)
    # optimizer handles usable directly from Python
    with CMAES([0.5, -0.5], max_evals=200, seed=1) as o:
        while True:
            st, pts = o.ask()
            if st == _abi.HYQ_DONE or not pts:
                break
            o.tell([sum(v * v for v in p) for p in pts])
        x, f = o.best()
        check(f < 1e-6, "CMAES ask/tell from Python minimizes a sphere (f = %.2e)" % f)


# ------------------------------------------------------------------ gate 3
class Live:
    """Counting stand-in for a remote QPU: forwards to a seeded simulator, can time out once on call `crash_at`."""

    def __init__(self, seed: int, crash_at: int = 0, token: str = ""):
        self.sim = RefStatevector(seed)
        self.fwd = forward_to(self.sim)
        self.ids, self.calls, self.crash_at = [], 0, crash_at
        self._token = token  # a credential the backend holds; must never be logged or serialized

    def __call__(self, req):
        self.calls += 1
        if self.calls == self.crash_at:
            raise TimeoutError("simulated QPU timeout on request %d" % req.id)
        self.ids.append(req.id)
        return self.fwd(req)


def gate3_resume(tmp: Path) -> None:
    ref_live = Live(11)
    with PythonQpuBackend(ref_live) as qpu:
        r0 = run(mk_vqe(), qpu)
    total = len(ref_live.ids)
    check(total > 20, "reference run issues many requests (%d)" % total)
    crash_at = total // 2

    # (A) crash mid-run under Record, resume through Replay(log, fallback=live)
    log = tmp / "qpu.log"
    live = Live(11, crash_at, token="s3cr3t-token")
    qpu = PythonQpuBackend(live, name="live_qpu")
    rec = Record(qpu, str(log))
    e = raises(HyqError, run, mk_vqe(), rec)
    check(e is not None and e.rc == _abi.HYQ_E_BACKEND and e.rc < 0, "crash: hyq_run returns HYQ_E_BACKEND")
    check(e is not None and "simulated QPU timeout" in e.message, "crash: exception text reaches the caller")
    done = list(live.ids)
    check(len(done) == crash_at - 1, "crash: %d requests completed before the timeout" % len(done))
    rec.close()  # wrapper first, the inner live backend stays open for the resume
    with Replay(str(log), fallback=qpu) as rp:
        r1 = run(mk_vqe(), rp)
    resumed = live.ids[len(done):]
    check(not set(done) & set(resumed), "resume: no completed request re-executed on live_qpu")
    check(live.ids == ref_live.ids, "resume: each request executed exactly once overall (%d + %d = %d)"
          % (len(done), len(resumed), total))
    check(fingerprint(r1) == fingerprint(r0), "resume via Replay: Report + cost bitwise equal to uninterrupted run")
    check("s3cr3t" not in r1.to_json() and "s3cr3t" not in repr(qpu) and "s3cr3t" not in log.read_text(),
          "credential absent from report JSON, backend repr, and log")
    qpu.close()

    # (B) resume while re-recording to log.part, then atomically replace the log
    log2 = tmp / "qpu2.log"
    live2 = Live(11, crash_at)
    qpu2 = PythonQpuBackend(live2)
    rec2 = Record(qpu2, str(log2))
    check(raises(HyqError, run, mk_vqe(), rec2) is not None, "crash (B)")
    # simulate an unclean stop: replay the log while the crashed Record is still open (completed requests flushed)
    part = str(log2) + ".part"
    rp2 = Replay(str(log2), fallback=qpu2)
    rec3 = Record(rp2, part)
    r2 = run(mk_vqe(), rec3)
    rec3.close(); rp2.close(); rec2.close()
    check(promote_log(part, str(log2)), "promote_log: re-recorded part (longer) replaces the log")
    n_live = live2.calls
    with Replay(str(log2)) as only:  # no fallback: the full log must cover the whole run
        r3 = run(mk_vqe(), only)
    check(fingerprint(r2) == fingerprint(r0) and fingerprint(r3) == fingerprint(r0),
          "Record(Replay(log, live), part) + promote_log: bitwise equal, and the merged log replays alone")
    check(live2.calls == n_live and live2.ids == ref_live.ids, "(B): live calls = %d, no re-execution" % len(live2.ids))
    qpu2.close()
    print("gate 3: %d requests; crash at request %d; resume served %d from the log and %d live; bitwise equal"
          % (total, crash_at, len(done), len(resumed)))

    # Python exceptions inside callbacks never cross into C, and error() text persists
    def boom(req):
        raise ValueError("boom in executor for request %d" % req.id)

    bad = PythonQpuBackend(boom, name="faulty")
    e = raises(HyqError, run, mk_vqe(), bad)
    gc.collect()
    check(e is not None and e.rc < 0 and "ValueError: boom" in e.message, "executor exception -> rc < 0 with its text")
    check(all("boom in executor" in bad.error() for _ in range(3)), "error() text persists after gc")
    e2 = raises(HyqError, run_python_loop, mk_vqe(), bad)
    check(e2 is not None and e2.rc == _abi.HYQ_E_BACKEND, "same through the Python loop")
    badq = PythonQpuBackend(forward_to(RefStatevector(1)), quote=lambda req: 1 // 0)
    e3 = raises(HyqError, run, mk_vqe(), badq, {"max_shots": 10 ** 9})
    check(e3 is not None and e3.rc < 0 and "ZeroDivisionError" in badq.error(), "quote exception -> rc < 0 with text")
    bad.close(); badq.close()
    check(bad.error().endswith("is closed") and bad.closed, "closed handle: error() safe, close idempotent")
    bad.close()
    # transient errors are retried inside the adapter, invisibly to the algorithm
    flaky_live, state = Live(11), {"n": 0}

    def flaky(req):
        state["n"] += 1
        if state["n"] % 7 == 3:
            raise TransientBackendError("queue hiccup")
        return flaky_live(req)

    with PythonQpuBackend(flaky, max_retries=2) as fq:
        rf = run(mk_vqe(), fq)
        check(fq.retries > 0 and fingerprint(rf) == fingerprint(r0), "transient retry: %d retries, bitwise equal"
              % fq.retries)
    with PythonQpuBackend(lambda req: (_ for _ in ()).throw(TransientBackendError("down")), max_retries=1) as dq:
        e4 = raises(HyqError, run, mk_vqe(), dq)
        check(e4 is not None and e4.rc == _abi.HYQ_E_BACKEND and dq.calls == 2, "retries exhausted -> HYQ_E_BACKEND")
    js = r0.to_json()
    back = Report.from_json(js)
    check(fingerprint(back) == fingerprint(r0) and back.cost.seconds == r0.cost.seconds, "Report JSON round trip bitwise")
    check(set(json.loads(js)) == {"converged", "flags", "flag_names", "error", "problem_size", "quantum_size", "values",
                                  "cost"}, "Report JSON keys")


# ------------------------------------------------------------------ gate 4
def gate4_hardware() -> None:
    masks = {}
    for name in CONFIGS:
        hw = Hardware.from_json(CFG / name)
        masks[name] = hw.native_mask
        s = hw.struct
        check(s.nqubits == hw.nqubits and s.T1[hw.nqubits - 1] > 0 and s.pairs[2 * hw.npairs - 1] >= 0,
              "%s loads (%d qubits, %d pairs)" % (name, hw.nqubits, hw.npairs))
    check(masks == {"ibmq-ourense-2019-09-29": 6722, "synthetic-heron-14q": 74306, "synthetic-eagle-14q": 16962},
          "native masks %s" % masks)
    base = json.loads((CFG / CONFIGS[0] / "hardware.json").read_text())

    def bad(mut, what):
        d = json.loads(json.dumps(base))
        mut(d)
        e = raises(ValueError, Hardware, d)
        check(e is not None, "%s -> ValueError" % what)

    bad(lambda d: d.update(api_token="x"), "unknown key")
    bad(lambda d: d.update(nqubits=True), "bool nqubits")
    bad(lambda d: d.update(virtual_rz=True), "bool virtual_rz")
    bad(lambda d: d["T1"].__setitem__(0, True), "bool array element")
    bad(lambda d: d.update(native_mask=6722 ^ 1), "native_mask / native_gates mismatch")
    bad(lambda d: d.update(native_gates=d["native_gates"] + ["PAULI_ROT"]), "PAULI_ROT as a native gate")
    bad(lambda d: (d.pop("native_gates", None), d.update(native_mask=1 << 18)), "native_mask bit 18")
    bad(lambda d: d.update(device_name="q" * 64), "64-byte device_name")
    bad(lambda d: d.update(device_name="\u00e9" * 32), "device_name 64 UTF-8 bytes (32 chars)")
    bad(lambda d: d.update(calibration_timestamp="2" * 32), "32-byte timestamp")
    bad(lambda d: d["T1"].pop(), "short T1")
    bad(lambda d: d["pairs"].append(0), "odd pairs length")
    bad(lambda d: d.pop("T1"), "missing T1")
    bad(lambda d: d["eps1"].__setitem__(0, float("nan")), "NaN eps1")
    ok = json.loads(json.dumps(base))
    ok["device_name"] = "\u00e9" * 31  # 62 bytes
    check(raises(ValueError, Hardware, ok) is None, "62-byte UTF-8 device_name accepted")
    hw = Hardware.from_json(CFG / CONFIGS[0])
    with Compiler(hw) as comp:
        for cp, want in ((_abi.HYQ_CP_STRICT, _abi.HYQ_E_CALIBRATION), (_abi.HYQ_CP_CLIP_AER, _abi.HYQ_OK)):
            with NoisySim(hw, comp, method=_abi.HYQ_SIM_PTM_PAULI, cp_policy=cp) as ns:
                e = raises(HyqError, run, swap_alg(), ns)
                rc = e.rc if e else _abi.HYQ_OK
                check(rc == want, "ourense cp_policy %d -> %s (got %s%s)" % (cp, _abi.STATUS_NAMES[want],
                                                                          _abi.STATUS_NAMES.get(rc, rc),
                                                                          ": " + e.message if e else ""))
    print("gate 4: 3 configs load; 15 malformed tables rejected; ourense CP_STRICT -> HYQ_E_CALIBRATION, "
          "CP_CLIP_AER -> HYQ_OK")


# ------------------------------------------------------------------ gate 5
XS = [[0.3, 0.0], [2.6, 0.4], [0.5, 0.2], [2.4, -0.3], [0.1, -0.4], [2.9, 0.6]]
YS = [1.0, -1.0, 0.0, 0.0, 0.0, 0.0]


def swap_alg(shots: int = 0):
    return QKernel(FM(), XS, YS, n_train=2, kernel_kind=_abi.HYQ_KERNEL_SWAP_CLASSIFIER,
                   task_kind=_abi.HYQ_KERNEL_TASK_HELSTROM, shots_per_entry=shots)


def contrast(z, ref) -> float:
    return sum(a * b for a, b in zip(z, ref)) / sum(b * b for b in ref)


TRUTH = [1.0, -1.0, 1.0, -1.0]  # test rows XS[2:] lie in the clusters of train rows 0 (+1) and 1 (-1) by construction


def cost_str(r: Report) -> str:
    return "circuits %d, shots %d, 2q %d, flags %s, qpu_equivalent %s" % (
        r.cost.circuits, r.cost.shots, r.cost.two_qubit_gates, "|".join(r.flag_names) or "-", r.qpu_equivalent)


def accuracy(z) -> float:
    return sum((v > 0) == (t > 0) for v, t in zip(z, TRUTH)) / len(TRUTH)


def gate5_full_stack() -> None:
    with RefStatevector(1) as be:
        exact = run(swap_alg(), be)
    with NoiselessSim(_abi.HYQ_SIM_NATIVE_SV) as be:
        nl = run(swap_alg(), be)
    hw = Hardware.from_json(CFG / "ibmq-ourense-2019-09-29")
    with Compiler(hw) as comp, NoisySim(hw, comp, method=_abi.HYQ_SIM_PTM_PAULI,
                                        cp_policy=_abi.HYQ_CP_CLIP_AER) as ns:
        noisy = run(swap_alg(), ns)
        with ZNE(ns, (1, 3, 5), _abi.HYQ_ZNE_RICHARDSON) as zne:
            mit = run(swap_alg(), zne)
            # equal-shot-budget comparison: 3600 shots per entry unmitigated vs 3 folds x 1200 shots under ZNE
            sh_raw = run(swap_alg(3600), ns)
            sh_zne = run(swap_alg(1200), zne)
        ro = ReadoutFix(ns, list(hw.struct.ro_u[:5]), list(hw.struct.ro_d[:5]), 5)
        ro.close()
    a_nl, a_noisy, a_zne = contrast(nl.values, exact.values), contrast(noisy.values, exact.values), \
        contrast(mit.values, exact.values)
    check(exact.quantum_size > 0 and len(exact.values) == 4 and max(abs(v) for v in exact.values) > 0.3,  # uniform w: |<Z_a Z_l>| <= 1/2
          "SWAP classifier: 4 test outputs with a strong exact signal")
    check(abs(a_nl - 1.0) <= 1e-12, "noiseless contrast a = %.15f == 1" % a_nl)
    check(0.5 < a_noisy < 0.95, "ourense noisy contrast 0.5 < a = %.4f < 0.95" % a_noisy)
    check(all((n > 0) == (x > 0) for n, x in zip(noisy.values, exact.values)), "noisy signs still classify correctly")
    check(mit.flags & _abi.HYQ_FLAG_MITIGATED and abs(a_zne - 1.0) < abs(a_noisy - 1.0),
          "ZNE(1,3,5) restores contrast: a = %.4f" % a_zne)
    check(not noisy.qpu_equivalent and not mit.qpu_equivalent, "analytic noisy arms are flagged EXACT (not QPU-equivalent)")
    check(sh_raw.cost.shots == sh_zne.cost.shots and sh_raw.error > 0.0 and sh_zne.error > 2.0 * sh_raw.error,
          "equal shot budget: ZNE std-error %.4f > 2x unmitigated %.4f (Richardson variance penalty)"
          % (sh_zne.error, sh_raw.error))
    # classical control on the same split: nearest training point (Euclidean) labels each test row
    nn = [YS[min((0, 1), key=lambda m: sum((a - b) ** 2 for a, b in zip(XS[m], XS[t])))] for t in range(2, 6)]
    print("gate 5: py -> Compiler -> NoisySim(PTM_PAULI, CP_CLIP_AER, ibmq-ourense) -> QKernel SWAP_CLASSIFIER (5Q)")
    print("  exact <Z_a Z_l> %s" % ["%.4f" % v for v in exact.values])
    print("  noisy <Z_a Z_l> %s" % ["%.4f" % v for v in noisy.values])
    print("  contrast a: noiseless %.15f | noisy %.4f | ZNE(1,3,5) %.4f" % (a_nl, a_noisy, a_zne))
    print("  accuracy vs cluster truth (4 test rows): exact %.2f | noisy %.2f | ZNE %.2f | classical 1-NN control %.2f"
          % (accuracy(exact.values), accuracy(noisy.values), accuracy(mit.values), accuracy(nn)))
    print("  cost noisy analytic : %s" % cost_str(noisy))
    print("  cost ZNE analytic   : %s" % cost_str(mit))
    print("  equal shots 3600/entry: unmitigated a = %.4f +- %.4f (%s)" % (contrast(sh_raw.values, exact.values),
                                                                       sh_raw.error, cost_str(sh_raw)))
    print("                          ZNE 3x1200   a = %.4f +- %.4f (%s)" % (contrast(sh_zne.values, exact.values),
                                                                         sh_zne.error, cost_str(sh_zne)))


# ------------------------------------------------------------------ re-strike 1 regressions (03_polemos findings)
def restrike1() -> None:
    # BLOCKER-1: close() while borrowed defers the C destroy; use through the wrapper raises; no UAF in any order
    inner = RefStatevector(1)
    z = ZNE(inner)
    inner.close()
    check(inner.closed and inner._raw is not None, "borrowed close(): logically closed, C destroy deferred")
    check(raises(ValueError, run, mk_vqe(), z) is not None, "wrapper over a closed inner refuses to run")
    z.close()
    check(inner._raw is None, "last borrower closed -> deferred destroy ran")
    hw = Hardware.from_json(CFG / CONFIGS[0])
    comp = Compiler(hw)
    ns = NoisySim(hw, comp, cp_policy=_abi.HYQ_CP_CLIP_AER)
    comp.close()
    check(raises(ValueError, run, swap_alg(), ns) is not None and comp._raw is not None,
          "NoisySim refuses to run after its Compiler was closed (compiler kept alive)")
    ns.close()
    check(comp._raw is None, "Compiler destroyed after NoisySim")
    opt = SPSA([0.1, 0.2], max_evals=8)
    c = Circuit(2, 2).ry(0, param(0)).ry(1, param(1))
    v = VQE(c, Observable([("ZZ", 1.0)]), opt, shots_per_group=50)
    opt.close()
    with RefStatevector(1) as be:
        check(raises(ValueError, run, v, be) is not None, "VQE refuses to run after its optimizer was closed")
    v.close()
    q = PythonQpuBackend(forward_to(RefStatevector(1)))
    zq = ZNE(q)
    q.close()
    rq = []
    for _ in range(2):  # through C directly as well: the adapter itself refuses when closed
        out = ctypes.POINTER(_abi.HyqReply)()
        rq.append(q._vt.run(None, None, ctypes.byref(out)))
    check(rq == [_abi.HYQ_E_BACKEND] * 2 and "closed" in q._err_buf.value.decode(), "closed adapter refuses C calls")
    zq.close()
    # BLOCKER-2: lengths validated before any pointer reaches C
    with RefStatevector(1) as be:
        check(raises(ValueError, ReadoutFix, be, [0.01], [0.02], 5) is not None, "ReadoutFix length check")
    bell = Circuit(2, 0).h(0).cx(0, 1)
    obs3 = [Observable([("ZI", 1.0)]), Observable([("IZ", 1.0)]), Observable([("ZZ", 1.0)])]
    oarr = (_abi.HyqObservable * 3)(*[o._obs for o in obs3])
    it3 = _abi.HyqItem(circuit=bell.ptr, theta=None, tail=None, kind=_abi.HYQ_AVERAGES, fold=1, shots=0, nobs=3,
                       obs=ctypes.cast(oarr, ctypes.POINTER(_abi.HyqObservable)))
    req3 = _abi.HyqRequest(id=5, nitems=1, items=ctypes.pointer(it3))
    for res, what in (([ItemResult(mean=[0.1], var=[0.01])], "short mean for nobs = 3"),
                      ([ItemResult(mean=[0.1] * 3)], "missing var"),
                      ([ItemResult(mean=[0.1] * 3, var=[0.0] * 3, counts=[1])], "counts without keys"),
                      ([ItemResult(mean=[0.1] * 3, var=[0.0] * 3, keys=[-1], counts=[1])], "negative key")):
        with PythonQpuBackend(lambda req, res=res: (res, Cost(1, 0, 0, 0.0))) as qb:
            rc, _ = qb.run_raw(ctypes.pointer(req3))
            check(rc == _abi.HYQ_E_BACKEND and "ValueError" in qb.error(), "_publish rejects " + what)
    with PythonQpuBackend(lambda req: ([ItemResult(mean=[0.1] * 3, var=[0.0] * 3)], Cost(1, 0, 0, 0.0))) as qb:
        rc, rep = qb.run_raw(ctypes.pointer(req3))
        check(rc == 0 and rep.contents.results[0].mean[2] == 0.1, "_publish accepts exact nobs = 3 payload")
    with PythonQpuBackend(lambda req: ([ItemResult(mean=[0.1] * 3, var=[0.0] * 3)], Cost(-1, 0, 0, 0.0))) as qb:
        rc, _ = qb.run_raw(ctypes.pointer(req3))
        check(rc == _abi.HYQ_E_BACKEND, "_publish rejects negative cost counters")
    check(raises(ValueError, VQLS, Csr.from_dense([[2.0, 0.0], [0.0, 1.0]]), [1.0]) is not None, "VQLS len(b)")
    check(raises(ValueError, QKernel, FM(), X6, Y6[:3]) is not None, "QKernel len(y)")
    check(raises(ValueError, QKernel, FM(), X6, Y6, [0.5, 0.5], n_train=4) is not None, "QKernel len(sample_weights)")
    with CMAES([0.1, 0.2], pop_size=6, max_evals=24) as o:
        check(raises(ValueError, o.tell, [1.0]) is not None, "tell before ask rejected")
        o.ask()
        check(raises(ValueError, o.tell, [1.0]) is not None, "tell length must match the ask batch")
    check(raises(ValueError, Csr, 2, 2, [0, 3, 2], [0, 1], [1.0, 2.0]) is not None
          and raises(ValueError, Csr, 1, -1, [0, 1], [0], [1.0]) is not None
          and raises(ValueError, Csr, 1, 2, [0, 1], [2], [1.0]) is not None, "Csr structure validation")
    check(raises(ValueError, SPSA, [0.1], max_evals=-1) is not None
          and raises(TypeError, SPSA, [0.1], bogus=1) is not None, "options: negative unsigned / unknown key rejected")
    # BLOCKER-3: gate arity dispatch and unused angle slots
    with RefStatevector(1) as be:
        ri = run(VQE(Circuit(2, 1).ry(0, 1).ry(1, param(0)), Observable([("IZ", 1.0)]), SPSA([0.0], max_evals=2),
                     shots_per_group=0), be)
    check(abs(ri.values[0] - math.cos(1.0)) < 1e-12, "ry(0, 1): integer 1 is an angle (<Z> = cos 1)")
    cu = Circuit(2, 0).u3(0, 0.5, 1, 0.2).h(1).pauli_rot(0.5, x=3, z=0).rzz(0, 1, 2)
    check([op.gate for op in cu._ops] == [_abi.HYQ_U3, _abi.HYQ_H, _abi.HYQ_PAULI_ROT, _abi.HYQ_RZZ]
          and [cu._ops[0].a[k].shift for k in range(3)] == [0.5, 1.0, 0.2] and cu._ops[3].a[0].shift == 2.0
          and all(cu._ops[1].a[k].param == -1 for k in range(3)), "u3 / h / pauli_rot / rzz arity")
    check(raises(TypeError, Circuit(1).h) is not None and raises(TypeError, Circuit(2).cx, 0) is not None,
          "wrong operand count raises")
    # BLOCKER-4: budget parsing and error-path parity (status codes and cost)
    with RefStatevector(1) as be:
        check(raises(ValueError, run, mk_vqe(), be, {"max_circuit": 2}) is not None, "unknown budget key")
        check(raises(ValueError, run, mk_vqe(), be, {"max_circuits": -1}) is not None, "negative budget")
        check(raises(ValueError, run, mk_vqe(), be, {"max_seconds": float("nan")}) is not None, "NaN max_seconds")

    def both(make_be, budget=None, alg=mk_vqe):
        out = []
        for loop in (run, run_python_loop):
            be = make_be()
            e = raises(HyqError, loop, alg(), be, budget)
            out.append((e.rc, e.cost.circuits, e.cost.shots, e.cost.two_qubit_gates) if e else (0,))
            be.close()
        return out

    sims = []

    def qpu_with(quote=None, cost_fn=None):
        def mk():
            s = RefStatevector(1)
            sims.append(s)

            def ex(req):
                res, c = forward_to(s)(req)
                return res, (cost_fn(c) if cost_fn else c)
            return PythonQpuBackend(ex, quote=quote)
        return mk

    cases = [
        ("max_seconds = -1 (raw HyqBudget)", RefStatevector, _abi.HyqBudget(0, 0, -1.0)),
        ("quote seconds NaN, no budget", qpu_with(lambda r: Cost(r.nitems, r.total_shots(), 0, float("nan"))), None),
        ("quote seconds -5", qpu_with(lambda r: Cost(r.nitems, r.total_shots(), 0, -5.0)), {"max_seconds": 10.0}),
        ("quote seconds +Inf", qpu_with(lambda r: Cost(r.nitems, r.total_shots(), 0, float("inf"))),
         {"max_seconds": 10.0}),
        ("quote raises, no budget", qpu_with(lambda r: 1 // 0), None),
        ("post-run seconds over budget", qpu_with(cost_fn=lambda c: Cost(c.circuits, c.shots, c.two_qubit_gates, 5.0)),
         {"max_seconds": 1.0}),
        ("under-quoted circuits", qpu_with(cost_fn=lambda c: Cost(c.circuits + 1, c.shots, c.two_qubit_gates, 0.0)),
         {"max_circuits": 5}),
        ("uint64 cost overflow", qpu_with(cost_fn=lambda c: Cost(U64 - 1, 0, 0, 0.0)), None),
    ]
    for label, mkb, bud in cases:
        out = both(mkb, bud)
        check(out[0][0] < 0 and out[0] == out[1], "error-path parity (rc, cost): %s -> %s" % (label, out))
    be = RefStatevector(1)
    rcs = []
    for loop in (run, run_python_loop):
        be.ptr.contents.abi = 99
        e = raises(HyqError, loop, mk_vqe(), be)
        rcs.append(e.rc if e else 0)
    be.ptr.contents.abi = _abi.HYQ_ABI
    be.close()
    check(rcs == [_abi.HYQ_E_ARG] * 2, "abi mismatch -> HYQ_E_ARG from both loops")
    for s_ in sims:
        s_.close()
    # MEDIUM-2: physical ranges, nulls; NB-1: error text reset; NB-2: JSON constants
    base = json.loads((CFG / CONFIGS[0] / "hardware.json").read_text())
    for key, val in (("T1", 0.0), ("eps1", 1.5), ("ro_u", -0.1), ("t2", -1.0)):
        d = json.loads(json.dumps(base))
        d[key][0] = val
        check(raises(ValueError, Hardware, d) is not None, "%s[0] = %r rejected" % (key, val))
    d = json.loads(json.dumps(base))
    d.update(freq_ghz=None, T2star=None)
    check(raises(ValueError, Hardware, d) is None, "JSON null accepted for optional arrays")
    d = json.loads(json.dumps(base))
    d["T1"] = None
    check(raises(ValueError, Hardware, d) is not None, "JSON null rejected for required arrays")
    st = {"n": 0}
    sim = RefStatevector(3)

    def once(req):
        st["n"] += 1
        if st["n"] == 1:
            raise RuntimeError("FIRST")
        return forward_to(sim)(req)

    with PythonQpuBackend(once) as qb:
        raises(HyqError, run, mk_vqe(), qb)
        run(mk_vqe(), qb)
        check(qb.error() == "no error", "error text reset after a successful run")
    sim.close()
    check(raises(ValueError, Report.from_json, '{"converged":1,"flags":0,"error":NaN,"problem_size":1,'
                 '"quantum_size":1,"values":[],"cost":{"circuits":0,"shots":0,"two_qubit_gates":0,"seconds":0}}')
          is not None, "Report.from_json rejects NaN")
    print("re-strike 1: borrow-counted close, length/range validation, gate arity, budget + error-path parity")


def main() -> int:
    gate1_abi()
    gate2_parity()
    with tempfile.TemporaryDirectory(prefix="hyq_py_") as tmp:
        gate3_resume(Path(tmp))
    gate4_hardware()
    gate5_full_stack()
    restrike1()
    gc.collect()
    print("py_bindings checks: %d, failures: %d" % (CHECKS, FAILS))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
