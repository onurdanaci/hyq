"""r010 03_polemos adversarial probe for py/hyq (stdlib only, Python >= 3.9)."""
from __future__ import annotations

import copy
import ctypes
import gc
import json
import math
import os
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path
from typing import Dict, Optional

_HERE = Path(__file__).resolve()
ROOT = next((p for p in (_HERE.parent, *_HERE.parents) if (p / "include" / "hyq" / "core.h").is_file()),
            Path.cwd().resolve())
PY_DIR = ROOT / "py"
if PY_DIR.is_dir() and str(PY_DIR) not in sys.path:
    sys.path.insert(0, str(PY_DIR))

import hyq
from hyq import (CMAES, COBYLA, HHL, RTQKLS, SKQD, SPSA, VQE, VQLS, ZNE, Circuit, Compiler, Cost, Csr, Hardware,
                 HyqError, ItemResult, NoiselessSim, NoisySim, Observable, PythonQpuBackend, QKernel, ReadoutFix,
                 Record, RefStatevector, Replay, Report, TransientBackendError, copy_reply, forward_to, param, run,
                 run_python_loop)
from hyq import _abi, hardware as hw_mod

CFG = ROOT / "hardware_configs"
HOLD = BROKEN = 0


def probe(cond: bool, msg: str) -> None:
    global HOLD, BROKEN
    if cond:
        HOLD += 1
    else:
        BROKEN += 1
        print("BROKEN: " + msg)


def bits(x: float) -> str:
    return struct.pack("<d", x).hex()


def fingerprint(r: Report) -> tuple:
    return (tuple(bits(v) for v in r.values), bits(r.error), r.flags, r.converged, r.problem_size, r.quantum_size,
            r.cost.circuits, r.cost.shots, r.cost.two_qubit_gates)


def raises(exc, fn, *a, **kw):
    try:
        fn(*a, **kw)
    except exc as e:
        return e
    return None


def isolated_py(snippet: str, extra_env: Optional[Dict[str, str]] = None) -> subprocess.CompletedProcess:
    env = dict(os.environ, PYTHONDONTWRITEBYTECODE="1")
    env["PYTHONPATH"] = str(PY_DIR) + (os.pathsep + env["PYTHONPATH"] if env.get("PYTHONPATH") else "")
    if extra_env:
        env.update(extra_env)
    return subprocess.run([sys.executable, "-B", "-c", snippet], env=env, capture_output=True, text=True, timeout=30)


def mk_vqe(opt_cls=SPSA, evals: int = 16):
    c = Circuit(2, 2).ry(0, param(0)).ry(1, param(1)).cx(0, 1)
    H = Observable([("ZZ", 1.0), ("XI", 0.5), ("IZ", -0.3)])
    kw = {"max_evals": evals} if opt_cls is COBYLA else {"max_evals": evals, "seed": 3}
    return VQE(c, H, opt_cls([0.1, 0.2], **kw), shots_per_group=200, seed=5)


def mk_hhl(shots: int = 2000):
    return HHL(Observable([("II", 1.5), ("ZI", 0.3), ("IX", 0.2)]), Circuit(2, 0).h(0), shots=shots, seed=4)


# ------------------------------------------------------------------ 1. _abi.py
def audit_abi() -> None:
    probe(hyq.HYQ_ABI == 3 == _abi.LIB_ABI, "HYQ_ABI == 3 == LIB_ABI")
    probe(len(_abi.SIZEOF) == 30 and all(ctypes.sizeof(t) == n for t, n in _abi.SIZEOF.items()),
          "all 30 LP64 struct sizeof checks pass")
    probe(_abi.HyqOp.a.offset == 16 and _abi.HyqOp.a.size == 72 and _abi.HyqOp.x.offset == 88
          and _abi.HyqOp.z.offset == 96, "hyq_op field offsets (16, 88, 96)")
    probe(_abi.HyqSimOptions.overrot_axis.offset == 40 and _abi.HyqSimOptions.overrot_angle_rad.offset == 48
          and _abi.HyqSimOptions.nthreads.offset == 56 and ctypes.sizeof(_abi.HyqSimOptions) == 64,
          "hyq_sim_options 4B pre-double + 4B tail padding")
    probe(dict(_abi.HyqCsr._fields_)["row_ptr"] == ctypes.POINTER(ctypes.c_size_t)
          and dict(_abi.HyqCsr._fields_)["col_ind"] == ctypes.POINTER(ctypes.c_int32)
          and dict(_abi.HyqHardware._fields_)["pairs"] == ctypes.POINTER(ctypes.c_int32)
          and dict(_abi.HyqNative._fields_)["op_flags"] == ctypes.POINTER(ctypes.c_uint32)
          and _abi.lib.hyq_zne_new.argtypes[1] == ctypes.POINTER(ctypes.c_int32)
          and _abi.REPORT_FN._argtypes_[1] == ctypes.POINTER(_abi.HyqReport)
          and _abi.ERR_FN._restype_ == ctypes.c_void_p,
          "mixed-width pointer types and REPORT_FN / ERR_FN signatures")
    probe(not any(m in sys.modules for m in ("numpy", "scipy", "matplotlib", "qiskit")),
          "zero mandatory third-party imports loaded")
    p = isolated_py("import hyq", {"HYQ_LIB": "/nonexistent/libhyq_polemos_missing.so"})
    probe(p.returncode != 0 and "RuntimeError" in p.stderr, "missing HYQ_LIB raises RuntimeError")
    abi_src = (PY_DIR / "hyq" / "_abi.py").read_text(encoding="utf-8")
    i_chk = abi_src.find("LIB_ABI != HYQ_ABI")
    i_dst = abi_src.find("_probe.contents.destroy")
    probe(0 <= i_chk < i_dst, "_abi.py verifies LIB_ABI == HYQ_ABI before calling vtable destroy()")


# ------------------------------------------------------------------ 2. hardware.py
def audit_hardware() -> None:
    probe(len(hw_mod.KEYS) == 21, "exact 21-key hardware.json whitelist")
    base = {
        "device_name": "polemos_2q",
        "calibration_timestamp": "2026-12-23T00:00:00Z",
        "native_gates": ["RZ", "SX", "X", "CX"],
        "native_mask": (1 << 9) | (1 << 6) | (1 << 1) | (1 << 12),
        "nqubits": 2,
        "npairs": 1,
        "virtual_rz": 1,
        "temperature_k": 0.015,
        "freq_ghz": [5.0, 5.1],
        "T1": [100.0, 110.0],
        "T2": [80.0, 90.0],
        "T2star": [40.0, 45.0],
        "eps1": [0.001, 0.001],
        "t1": [0.035, 0.035],
        "ro_u": [0.01, 0.015],
        "ro_d": [0.02, 0.025],
        "pairs": [0, 1],
        "eps2": [0.01],
        "t2": [0.30],
        "gst_ptm1": [0.0] * 32,
        "gst_ptm2": [0.0] * 256,
    }
    d_mut = copy.deepcopy(base)
    hw = Hardware(d_mut)
    d_mut["T1"][0] = 999999.0
    d_mut["pairs"][0] = 99
    d_mut.clear()
    gc.collect()
    probe(hw.struct.T1[0] == 100.0 and hw.struct.pairs[0] == 0, "Hardware pins arrays & isolates caller mutation")

    def must_reject(mut, label: str) -> None:
        d = copy.deepcopy(base)
        mut(d)
        probe(raises(ValueError, Hardware, d) is not None, "Hardware rejects " + label)

    must_reject(lambda d: d.update(secret_key="tok"), "unknown key")
    for k in ("nqubits", "npairs", "native_mask", "virtual_rz", "temperature_k"):
        must_reject(lambda d, k=k: d.__setitem__(k, True), "bool scalar " + k)
    for k in ("freq_ghz", "T1", "T2", "T2star", "eps1", "t1", "ro_u", "ro_d", "pairs", "eps2", "t2",
              "gst_ptm1", "gst_ptm2"):
        must_reject(lambda d, k=k: d[k].__setitem__(0, True), "bool element in " + k)
    for bad_v, tag in ((float("nan"), "NaN"), (float("inf"), "+Inf"), (float("-inf"), "-Inf")):
        must_reject(lambda d, v=bad_v: d.__setitem__("temperature_k", v), tag + " temperature_k")
        must_reject(lambda d, v=bad_v: d["T1"].__setitem__(0, v), tag + " T1[0]")
    d_t0 = copy.deepcopy(base)
    d_t0["temperature_k"] = -1.0
    probe(raises(ValueError, Hardware, d_t0) is None, "Hardware allows temperature_k <= 0.0 (T=0 per device.h)")
    for k in ("freq_ghz", "T1", "T2", "T2star", "eps1", "t1", "ro_u", "ro_d", "eps2", "t2"):
        must_reject(lambda d, k=k: d[k].__setitem__(0, -0.5), "negative physical value in " + k)
    d_null = copy.deepcopy(base)
    for k in ("freq_ghz", "T2star", "gst_ptm1", "gst_ptm2"):
        d_null[k] = None
    probe(raises(ValueError, Hardware, d_null) is None, "Hardware accepts JSON null for optional pointer arrays")
    must_reject(lambda d: d.__setitem__("native_mask", d["native_mask"] ^ 1), "native_mask mismatch")
    must_reject(lambda d: (d.pop("native_gates"), d.__setitem__("native_mask", 1 << 17)), "native_mask bit 17")
    must_reject(lambda d: (d.pop("native_gates"), d.__setitem__("native_mask", 1 << 18)), "native_mask bit 18")
    d63 = copy.deepcopy(base)
    d63["device_name"] = "a" * 63
    d63["calibration_timestamp"] = "2" * 31
    probe(raises(ValueError, Hardware, d63) is None, "Hardware accepts exact 63B name and 31B timestamp")
    must_reject(lambda d: d.__setitem__("device_name", "ab\x00cd"), "embedded NUL in device_name")
    must_reject(lambda d: d.__setitem__("calibration_timestamp", "2026\x00Z"), "embedded NUL in timestamp")


# ------------------------------------------------------------------ 3. backends.py
def audit_backends(tmp: Path) -> None:
    probe(isinstance(_abi.COMPILER_RUN_ADDR, ctypes.c_void_p) and bool(_abi.COMPILER_RUN_ADDR.value),
          "NoisySim uses raw C hyq_compiler_run function address (zero trampoline)")
    hw = Hardware.from_json(CFG / "ibmq-ourense-2019-09-29")
    comp = Compiler(hw)
    ns = NoisySim(hw, comp, method=_abi.HYQ_SIM_PTM_PAULI, cp_policy=_abi.HYQ_CP_CLIP_AER)
    zne = ZNE(ns, (1, 3), _abi.HYQ_ZNE_LINEAR)
    ro = ReadoutFix(zne, list(hw.struct.ro_u[:5]), list(hw.struct.ro_d[:5]), 5)
    log_gc = tmp / "gc.log"
    rec = Record(ro, str(log_gc))
    del hw, comp, ns, zne, ro
    gc.collect()
    r_gc = run(mk_vqe(evals=4), rec)
    rec.close()
    rp = Replay(str(log_gc), fallback=RefStatevector(1))
    gc.collect()
    r_rp = run(mk_vqe(evals=4), rp)
    rp.close()
    vqe_gc = VQE(Circuit(2, 2).ry(0, param(0)).ry(1, param(1)).cx(0, 1), Observable([("ZZ", 1.0)]),
                 SPSA([0.1, 0.2], max_evals=4, seed=1), shots_per_group=50, seed=1)
    gc.collect()
    with RefStatevector(1) as be:
        r_vgc = run(vqe_gc, be)
    vqe_gc.close()
    probe(fingerprint(r_gc) == fingerprint(r_rp) and len(r_vgc.values) == 3,
          "GC survival when caller drops inner handles (Hardware, Compiler, NoisySim, ZNE, ReadoutFix, Replay, SPSA)")

    sim_b = RefStatevector(1)
    qpu_b = PythonQpuBackend(forward_to(sim_b))
    zne_b = ZNE(qpu_b)
    err_close = raises((ValueError, RuntimeError), qpu_b.close)
    if err_close is None:
        err_use = raises((ValueError, RuntimeError, HyqError), run, mk_vqe(evals=4), zne_b)
        probe(err_use is not None, "closing PythonQpuBackend while borrowed rejects subsequent outer ZNE run()")
    else:
        probe(True, "closing PythonQpuBackend while borrowed raises immediately")
    zne_b.close()
    qpu_b.close()
    sim_b.close()

    for label, sub in (
        ("Backend borrowed by ZNE",
         "from hyq import RefStatevector, ZNE, Circuit, Observable, SPSA, VQE, param, run, HyqError\n"
         "i = RefStatevector(1); z = ZNE(i)\n"
         "v = VQE(Circuit(2,1).ry(0,param(0)), Observable([('ZZ',1.0)]), SPSA([0.1], max_evals=2), shots_per_group=50)\n"
         "try:\n i.close()\nexcept (ValueError, RuntimeError):\n z.close(); i.close(); raise SystemExit(0)\n"
         "try:\n run(v, z)\nexcept (ValueError, RuntimeError, HyqError):\n z.close(); raise SystemExit(0)\n"
         "raise SystemExit(2)\n"),
        ("Compiler borrowed by NoisySim",
         "from pathlib import Path\n"
         "from hyq import Hardware, Compiler, NoisySim, Circuit, Observable, SPSA, VQE, param, run, HyqError, _abi\n"
         "hw = Hardware.from_json(Path(%r) / 'ibmq-ourense-2019-09-29')\n"
         "c = Compiler(hw); ns = NoisySim(hw, c, cp_policy=_abi.HYQ_CP_CLIP_AER)\n"
         "v = VQE(Circuit(2,1).ry(0,param(0)), Observable([('ZZ',1.0)]), SPSA([0.1], max_evals=2), shots_per_group=50)\n"
         "try:\n c.close()\nexcept (ValueError, RuntimeError):\n ns.close(); c.close(); raise SystemExit(0)\n"
         "try:\n run(v, ns)\nexcept (ValueError, RuntimeError, HyqError):\n ns.close(); raise SystemExit(0)\n"
         "raise SystemExit(2)\n" % str(CFG)),
        ("HyqOpt borrowed by VQE",
         "from hyq import RefStatevector, Circuit, Observable, SPSA, VQE, param, run, HyqError\n"
         "o = SPSA([0.1], max_evals=2)\n"
         "v = VQE(Circuit(2,1).ry(0,param(0)), Observable([('ZZ',1.0)]), o, shots_per_group=50)\n"
         "try:\n o.close()\nexcept (ValueError, RuntimeError):\n v.close(); o.close(); raise SystemExit(0)\n"
         "with RefStatevector(1) as b:\n"
         " try:\n  run(v, b)\n except (ValueError, RuntimeError, HyqError):\n  v.close(); raise SystemExit(0)\n"
         "raise SystemExit(2)\n"),
    ):
        p = isolated_py(sub)
        probe(p.returncode == 0, "close() while borrowed prevents C Use-After-Free: " + label)

    long_msg = "\u00e9" * 400
    faulty = PythonQpuBackend(lambda req: (_ for _ in ()).throw(RuntimeError(long_msg)), name="utf8_qpu")
    e_u = raises(HyqError, run, mk_vqe(evals=4), faulty)
    gc.collect()
    raw_err = ctypes.string_at(ctypes.addressof(faulty._err_buf), 512)
    probe(e_u is not None and e_u.rc == _abi.HYQ_E_BACKEND and raw_err[-1:] == b"\x00" and len(faulty.error()) > 100,
          "PythonQpuBackend >512B UTF-8 error stays NUL-terminated & survives GC")
    faulty.close()
    faulty.close()
    probe(faulty.closed, "PythonQpuBackend close() is idempotent")

    step = {"n": 0}
    sim_ok = RefStatevector(3)

    def fail_once_then_ok(req):
        step["n"] += 1
        if step["n"] == 1:
            raise RuntimeError("FIRST_CALL_MARKER")
        return forward_to(sim_ok)(req)

    reused = PythonQpuBackend(fail_once_then_ok, name="reused_qpu")
    raises(HyqError, run, mk_vqe(evals=4), reused)
    e_b = raises(HyqError, run, mk_vqe(evals=8), reused, {"max_circuits": 3})
    reused.close()
    sim_ok.close()
    probe(e_b is not None and e_b.rc == _abi.HYQ_E_BUDGET and "FIRST_CALL_MARKER" not in e_b.message,
          "PythonQpuBackend clears stale _err_buf after subsequent successful run()")

    # HYQ_COUNTS, HYQ_EXACT_STATE, status < 0 (Trap #20), and payload OOB checks
    sim_c = RefStatevector(9)
    with PythonQpuBackend(forward_to(sim_c)) as qpu_c:
        r_hhl = run(mk_hhl(2000), qpu_c)
        bell = Circuit(2, 0).h(0).cx(0, 1)
        it_s = _abi.HyqItem(circuit=bell.ptr, theta=None, tail=None, kind=_abi.HYQ_EXACT_STATE, fold=1, shots=0,
                            nobs=0, obs=None)
        req_s = _abi.HyqRequest(id=77, nitems=1, items=ctypes.pointer(it_s))
        rc_s, rep_s = qpu_c.run_raw(ctypes.pointer(req_s))
        st_s = list(rep_s.contents.results[0].state[:8]) if rc_s == 0 else []
    sim_c.close()
    probe(len(r_hhl.values) == 9 and r_hhl.cost.shots == 18000, "PythonQpuBackend round-trips HYQ_COUNTS payloads")
    probe(rc_s == 0 and abs(st_s[0] - st_s[6]) < 1e-12 and abs(st_s[0] - math.sqrt(0.5)) < 1e-12,
          "PythonQpuBackend round-trips HYQ_EXACT_STATE payloads")

    with PythonQpuBackend(lambda req: ([ItemResult(state=[1.0, 0.0])], Cost(1, 0, 0, 0.0))) as qpu_bad_st:
        rc_bs, _ = qpu_bad_st.run_raw(ctypes.pointer(req_s))
        probe(rc_bs == _abi.HYQ_E_BACKEND and "ValueError" in qpu_bad_st.error(),
              "PythonQpuBackend._publish rejects short HYQ_EXACT_STATE state (< 2 * 2^n) before C OOB read")

    with PythonQpuBackend(lambda req: ([ItemResult(status=_abi.HYQ_E_BACKEND) for _ in range(req.nitems)],
                                       Cost(req.nitems, req.total_shots(), 0, 0.0))) as qpu_neg:
        e_neg = raises(HyqError, run, mk_vqe(evals=4), qpu_neg)
    probe(e_neg is not None and e_neg.rc < 0, "PythonQpuBackend status < 0 with NULL payload pointers handled safely")

    p_ro = isolated_py(
        "from hyq import RefStatevector, ReadoutFix\n"
        "with RefStatevector(1) as b:\n"
        " try:\n  ReadoutFix(b, [0.01], [0.02], 5)\n except ValueError:\n  raise SystemExit(0)\n"
        "raise SystemExit(2)\n"
    )
    probe(p_ro.returncode == 0, "ReadoutFix rejects len(ro_u) < nqubits with ValueError before C OOB read")

    with PythonQpuBackend(lambda req: ([ItemResult(mean=[0.1], var=[0.01])], Cost(1, 0, 0, 0.0))) as qpu_short:
        c_3obs = Circuit(2, 0).h(0)
        obs3 = (Observable([("ZI", 1.0)]), Observable([("IZ", 1.0)]), Observable([("ZZ", 1.0)]))
        obs_arr = (_abi.HyqObservable * 3)(*[o._obs for o in obs3])
        it_3 = _abi.HyqItem(circuit=c_3obs.ptr, theta=None, tail=None, kind=_abi.HYQ_AVERAGES, fold=1, shots=0,
                            nobs=3, obs=ctypes.cast(obs_arr, ctypes.POINTER(_abi.HyqObservable)))
        req_3 = _abi.HyqRequest(id=78, nitems=1, items=ctypes.pointer(it_3))
        rc_sm, _ = qpu_short.run_raw(ctypes.pointer(req_3))
        probe(rc_sm == _abi.HYQ_E_BACKEND and "ValueError" in qpu_short.error(),
              "PythonQpuBackend._publish rejects len(mean) < nobs before C OOB read")

    with PythonQpuBackend(lambda req: ([ItemResult(keys=[-1], counts=[200]) for _ in range(req.nitems)],
                                       Cost(req.nitems, req.total_shots(), 0, 0.0))) as qpu_negk:
        e_nk = raises(HyqError, run, mk_hhl(200), qpu_negk)
        probe(e_nk is not None and "ValueError" in qpu_negk.error(),
              "PythonQpuBackend._publish rejects negative uint64 keys/counts instead of wrapping modulo 2^64")

    ref_sim = RefStatevector(17)
    ref_ids = []

    def ref_exec(req):
        ref_ids.append(req.id)
        return forward_to(ref_sim)(req)

    with PythonQpuBackend(ref_exec) as q0:
        r_ref = run(mk_vqe(evals=20), q0)
    ref_sim.close()

    live_sim = RefStatevector(17)
    live_ids = []
    calls = {"n": 0}

    def multi_crash_exec(req):
        calls["n"] += 1
        if calls["n"] in (5, 10):
            raise TimeoutError("crash #%d" % calls["n"])
        live_ids.append(req.id)
        return forward_to(live_sim)(req)

    mlog = tmp / "multi.log"
    mpart = tmp / "multi.log.part"
    with PythonQpuBackend(multi_crash_exec) as mq:
        with Record(mq, str(mlog)) as rec1:
            e1 = raises(HyqError, run, mk_vqe(evals=20), rec1)
        rp2 = Replay(str(mlog), fallback=mq)
        rec2 = Record(rp2, str(mpart))
        e2 = raises(HyqError, run, mk_vqe(evals=20), rec2)
        rec2.close()
        rp2.close()
        if mpart.is_file() and mpart.stat().st_size > mlog.stat().st_size:
            os.replace(mpart, mlog)
        rp3 = Replay(str(mlog), fallback=mq)
        rec3 = Record(rp3, str(mpart))
        r_m = run(mk_vqe(evals=20), rec3)
        rec3.close()
        rp3.close()
        os.replace(mpart, mlog)
    live_sim.close()
    probe(e1 is not None and e2 is not None and live_ids == ref_ids and fingerprint(r_m) == fingerprint(r_ref),
          "multi-crash Record/Replay resume executes each request once and matches bitwise")


# ------------------------------------------------------------------ 4. algorithms.py & report.py
def audit_algorithms_and_report() -> None:
    c_i = Circuit(2, 1).ry(0, 1).ry(1, param(0))
    c_f = Circuit(2, 1).ry(0, 1.0).ry(1, param(0))
    with RefStatevector(1) as be:
        ri = run(VQE(c_i, Observable([("IZ", 1.0)]), SPSA([0.0], max_evals=2), shots_per_group=0), be)
        rf = run(VQE(c_f, Observable([("IZ", 1.0)]), SPSA([0.0], max_evals=2), shots_per_group=0), be)
    probe(abs(ri.values[0] - math.cos(1.0)) < 1e-12 and ri.values[0] == rf.values[0],
          "Circuit.ry(0, 1) treats integer angle 1 identically to 1.0 (not as q1=1, angle=0)")
    c_h = Circuit(1, 0).h(0)
    probe(all(c_h._ops[0].a[k].param == -1 for k in range(3)),
          "Circuit.add initializes unused op.a[0..2].param to -1 (not 0)")

    for label, sub in (
        ("VQLS rejects len(b) != A.nrows",
         "from hyq import Csr, VQLS\n"
         "A = Csr.from_dense([[2.,0.,0.,0.],[0.,2.,0.,0.],[0.,0.,2.,0.],[0.,0.,0.,2.]])\n"
         "try:\n VQLS(A, [1.0])\nexcept ValueError:\n raise SystemExit(0)\nraise SystemExit(2)\n"),
        ("QKernel rejects len(sample_weights) != n_train",
         "from hyq import Circuit, QKernel, param\n"
         "fm = Circuit(1, 1).ry(0, param(0))\n"
         "try:\n QKernel(fm, [[0.1],[0.2],[0.3],[0.4]], [1.,-1.,1.,-1.], sample_weights=[1.0], n_train=4)\n"
         "except ValueError:\n raise SystemExit(0)\nraise SystemExit(2)\n"),
        ("HyqOpt.tell rejects len(values) != last ask npoints",
         "from hyq import CMAES\n"
         "with CMAES([0.1, 0.2], pop_size=6, max_evals=24) as o:\n"
         " o.ask()\n"
         " try:\n  o.tell([1.0])\n except ValueError:\n  raise SystemExit(0)\nraise SystemExit(2)\n"),
        ("Csr rejects non-monotonic row_ptr and negative ncols",
         "from hyq import Csr\n"
         "ok1 = ok2 = False\n"
         "try:\n Csr(2, 2, [0, 99, 2], [0, 1], [1.0, 2.0])\nexcept ValueError:\n ok1 = True\n"
         "try:\n Csr(1, -1, [0, 1], [0], [1.0])\nexcept ValueError:\n ok2 = True\n"
         "raise SystemExit(0 if (ok1 and ok2) else 2)\n"),
    ):
        p = isolated_py(sub)
        probe(p.returncode == 0, label)

    with RefStatevector(1) as be:
        probe(raises((ValueError, TypeError), run, mk_vqe(evals=4), be, {"max_circuit": 2}) is not None,
              "_budget rejects unknown dict key 'max_circuit' instead of running unlimited")
        probe(raises(ValueError, run, mk_vqe(evals=4), be, {"max_circuits": -1}) is not None,
              "_budget rejects negative max_circuits instead of wrapping to UINT64_MAX")

    for bad_sec in (-1.0, float("nan")):
        rcs = []
        for loop in (run, run_python_loop):
            with RefStatevector(1) as be:
                e = raises((HyqError, ValueError), loop, mk_vqe(evals=4), be, _abi.HyqBudget(0, 0, bad_sec))
                rcs.append(getattr(e, "rc", -1) if e is not None else 0)
        probe(rcs[0] < 0 and rcs[0] == rcs[1],
              "run vs run_python_loop parity on budget.max_seconds = %r (got %s)" % (bad_sec, rcs))

    for qsec in (-5.0, float("nan"), float("inf")):
        rcs = []
        for loop in (run, run_python_loop):
            sim = RefStatevector(1)
            with PythonQpuBackend(forward_to(sim),
                                  quote=lambda req, s=qsec: Cost(req.nitems, req.total_shots(), 0, s)) as qpu:
                e = raises(HyqError, loop, mk_vqe(evals=4), qpu, {"max_seconds": 10.0})
                rcs.append(e.rc if e is not None else 0)
            sim.close()
        probe(rcs[0] == _abi.HYQ_E_BACKEND and rcs[0] == rcs[1],
              "run vs run_python_loop parity on quote.seconds = %r (got %s)" % (qsec, rcs))

    rcs = []
    for loop in (run, run_python_loop):
        sim = RefStatevector(1)

        def slow_exec(req, s=sim):
            res, c = forward_to(s)(req)
            return res, Cost(c.circuits, c.shots, c.two_qubit_gates, 5.0)

        with PythonQpuBackend(slow_exec) as qpu:
            e = raises(HyqError, loop, mk_hhl(2000), qpu, {"max_seconds": 1.0})
            rcs.append(e.rc if e is not None else 0)
        sim.close()
    probe(rcs == [_abi.HYQ_E_BUDGET, _abi.HYQ_E_BUDGET],
          "run vs run_python_loop parity on post-run max_seconds exceeded (got %s)" % rcs)

    rcs_abi = []
    for loop in (run, run_python_loop):
        be = RefStatevector(1)
        be.ptr.contents.abi = 99
        e = raises(HyqError, loop, mk_hhl(2000), be)
        rcs_abi.append(e.rc if e is not None else 0)
        be.ptr.contents.abi = _abi.HYQ_ABI
        be.close()
    probe(rcs_abi == [_abi.HYQ_E_ARG, _abi.HYQ_E_ARG],
          "run vs run_python_loop parity on vtable abi != HYQ_ABI (got %s)" % rcs_abi)

    u64 = (1 << 64) - 1
    rcs_ov = []
    for loop in (run, run_python_loop):
        sim = RefStatevector(1)
        with PythonQpuBackend(lambda req, s=sim: (forward_to(s)(req)[0], Cost(u64 - 1, 0, 0, 0.0))) as qpu:
            e = raises(HyqError, loop, mk_vqe(evals=4), qpu)
            rcs_ov.append(e.rc if e is not None else 0)
        sim.close()
    probe(rcs_ov == [_abi.HYQ_E_BACKEND, _abi.HYQ_E_BACKEND],
          "run vs run_python_loop parity on uint64 cost overflow (got %s)" % rcs_ov)

    rep_ok = Report(1, _abi.HYQ_FLAG_MITIGATED, 1e-3, 4, 4, [0.125, -0.5], Cost(3, 900, 12, 0.25))
    probe(rep_ok.qpu_equivalent and not Report(1, _abi.HYQ_FLAG_EXACT, 0.0, 2, 2).qpu_equivalent
          and not Report(1, _abi.HYQ_FLAG_SYNTHETIC_SHOTS, 0.0, 2, 2).qpu_equivalent,
          "Report.qpu_equivalent enforces Honesty Rule #1 flags")
    rt = Report.from_json(rep_ok.to_json())
    probe(fingerprint(rt) == fingerprint(rep_ok) and rt.cost.seconds == rep_ok.cost.seconds,
          "Report JSON round-trips bitwise")
    probe(raises(ValueError, Report(1, 0, float("nan"), 2, 2).to_json) is not None
          and raises(ValueError, Report(1, 0, 0.0, 2, 2, [float("inf")]).to_json) is not None,
          "Report.to_json rejects NaN and Inf (allow_nan=False)")
    bad_js = ('{"converged":1,"flags":0,"error":NaN,"problem_size":1,"quantum_size":1,'
              '"values":[0.0],"cost":{"circuits":1,"shots":1,"two_qubit_gates":0,"seconds":0.0}}')
    probe(raises(ValueError, Report.from_json, bad_js) is not None,
          "Report.from_json rejects non-standard NaN/Infinity tokens")


# ------------------------------------------------------------------ 5. boundaries
def audit_boundaries() -> None:
    banned = re.compile("(?i)(" + "|".join(("epa" + "net", "wn" + "tr", "pu" + "mp", "mole" + "cule", "orbi" + "tal"))
                        + ")")
    hits = [str(p.relative_to(ROOT)) for p in sorted(PY_DIR.rglob("*.py"))
            if banned.search(p.read_text(encoding="utf-8"))]
    probe(not hits, "zero banned domain nouns in py/ (%s)" % hits)


def main() -> int:
    audit_abi()
    audit_hardware()
    with tempfile.TemporaryDirectory(prefix="hyq_polemos_") as tmp:
        audit_backends(Path(tmp))
    audit_algorithms_and_report()
    audit_boundaries()
    gc.collect()
    print("polemos py: %d hold, %d broken" % (HOLD, BROKEN))
    return 0 if BROKEN == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
