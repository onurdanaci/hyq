"""r021a G6: the CUDA GPU backends from Python (stdlib only). Run: make test-gpu (or PYTHONPATH=py HYQ_LIB=... python3).

CPU-only build (macOS / HYQ_CUDA=0): checks the stub contract (gpu_available() False, gpu_info reports no device,
constructors raise HYQ_E_UNSUPPORTED, bad arguments raise before any C call) and exits 0.
CUDA build: every GPU backend is checked against the same CPU engine with the same seed —
  * the 7 algorithms (VQE, VQLS, SKQD, RTQKLS, HHL, QKernel, QAOA) on GpuNoiselessSim NATIVE_SV / PTM_PAULI / SUPEROP_2N.
    Shot-mode runs must give bitwise-identical reports. Exact-mode optimiser loops are checked in LOCKSTEP: every request
    goes to both engines, each reply is compared (<= 1e-12), and the CPU reply drives the optimiser. A free-running
    exact-mode optimiser can branch differently on 1e-14 differences, so only its final values are printed, for info;
  * noisy QKernel on ibmq-ourense (CP_CLIP_AER) through GpuNoisySim PTM_PAULI / SUPEROP_2N (analytic and shots),
    ZNE(1,3,5), ReadoutFix, CircuitTap, Record -> Replay (no fallback), TRAJECTORIES (deterministic, within 3.5 sigma
    of the exact PTM answer);
  * a CalBundle hardware view (DIRECT_PTM plug-in) and Trap #38 deferred destroys while a GpuNoisySim pins them;
  * HYQ_E_MEMORY through the VRAM test hook surfaces as HyqError(-6) and the backend recovers.
Parity: analytic values |GPU - CPU| <= 1e-12; shot-mode reports bitwise identical (same counts, same keyed sampler).
"""
from __future__ import annotations

import ctypes
import gc
import math
import os
import struct
import sys
import tempfile
from pathlib import Path

import hyq
from hyq import (COBYLA, HHL, QAOA, RTQKLS, SKQD, SPSA, VQE, VQLS, ZNE, CalBundle, Circuit, CircuitTap, Compiler, Csr,
                 GpuNoiselessSim, GpuNoisySim, Hardware, HyqError, NoiselessSim, NoisySim, Observable,
                 PythonQpuBackend, QKernel, ReadoutFix, Record, Replay, Report, forward_to, param, run)
from hyq import _abi
from hyq import gpu as hgpu

ROOT = Path(__file__).resolve().parents[2]
OURENSE = ROOT / "hardware_configs" / "ibmq-ourense-2019-09-29"
CHECKS = FAILS = 0
TOL = 1e-12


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


def bits(x: float) -> str:
    return struct.pack("<d", x).hex()


def fingerprint(r: Report) -> tuple:
    return (tuple(bits(v) for v in r.values), bits(r.error), r.flags, r.converged, r.problem_size, r.quantum_size,
            r.cost.circuits, r.cost.shots, r.cost.two_qubit_gates)


def vdiff(a: Report, b: Report) -> float:
    if len(a.values) != len(b.values):
        return math.inf
    return max([abs(x - y) for x, y in zip(a.values, b.values)] + [abs(a.error - b.error)])


# ------------------------------------------------------------------ problems (fresh objects per call)
FM = lambda: Circuit(1, 2).ry(0, param(0)).rz(0, param(1))  # noqa: E731
X6 = [[0.1, 0.2], [-0.4, 0.5], [0.7, -0.3], [0.2, 0.9], [-0.6, 0.1], [1.1, -0.8]]
Y6 = [1.0, -1.0, 1.0, -1.0, 1.0, -1.0]
A_PAULI = [("II", 1.5), ("ZI", 0.3), ("IX", 0.2)]
XS = [[0.3, 0.0], [2.6, 0.4], [0.5, 0.2], [2.4, -0.3], [0.1, -0.4], [2.9, 0.6]]
YS = [1.0, -1.0, 0.0, 0.0, 0.0, 0.0]


def m8() -> Observable:
    ring = [(0, (1 << i) | (1 << ((i + 1) % 8)), 1.0) for i in range(8)]
    diag = [(0, (1 << i) | (1 << (i + 4)), 1.4) for i in range(4)]
    return Observable(ring + diag)


def mk_vqe(shots: int = 500):
    c = Circuit(2, 2).ry(0, param(0)).ry(1, param(1)).cx(0, 1)
    H = Observable([("ZZ", 1.0), ("XI", 0.5), ("IZ", -0.3)])
    return VQE(c, H, SPSA([0.1, 0.2], max_evals=40, seed=3), shots_per_group=shots, seed=5)


ALGS = {  # name -> (factory, shot-mode?)
    "VQE": (lambda: mk_vqe(500), True),
    "VQE-exact": (lambda: mk_vqe(0), False),
    "VQLS": (lambda: VQLS(Csr.from_dense([[2.0, 0.5], [0.5, 1.0]]), [1.0, 0.0], max_iters=10), False),
    "SKQD": (lambda: SKQD(Observable([("ZZ", 1.0), ("XI", 0.4), ("IX", 0.4)]), Circuit(2, 0).x(0), krylov_dim=3,
                          shots_per_step=500, seed=2), True),
    "RTQKLS": (lambda: RTQKLS(Observable(A_PAULI), Circuit(2, 0).h(0), shots_per_circuit=1000, seed=4), True),
    "HHL": (lambda: HHL(Observable(A_PAULI), Circuit(2, 0).h(0), shots=2000, seed=4), True),
    "QKernel": (lambda: QKernel(FM(), X6, Y6, n_train=4, task_kind=_abi.HYQ_KERNEL_TASK_SVM, shots_per_entry=300), True),
    "QAOA": (lambda: QAOA(8, m8(), COBYLA([0.2, 0.4, 0.4, 0.2], max_evals=60), depth_p=2, shots_per_eval=1024,
                          final_sample_shots=256, seed=3), True),
    "QAOA-exact": (lambda: QAOA(8, m8(), COBYLA([0.2, 0.4, 0.4, 0.2], max_evals=60), depth_p=2), False),
}


def swap_alg(shots: int = 0):
    return QKernel(FM(), XS, YS, n_train=2, kernel_kind=_abi.HYQ_KERNEL_SWAP_CLASSIFIER,
                   task_kind=_abi.HYQ_KERNEL_TASK_HELSTROM, shots_per_entry=shots)


def run_on(mk, be) -> Report:
    alg = mk()
    try:
        return run(alg, be)
    finally:
        alg.close()


# ------------------------------------------------------------------ CPU-only build
def gate_stub() -> None:
    inf = hyq.gpu_info()
    check(not hyq.gpu_available() and not inf.available and inf.device_count == 0, "stub: no device (%s)" % inf)
    check(raises(HyqError, hyq.gpu_info, 1) is not None, "stub: gpu_info(1) -> HyqError(E_ARG)")
    check(raises(ValueError, hyq.gpu_info, -1) is not None and raises(ValueError, hyq.gpu_info, True) is not None,
          "gpu_info rejects negative / bool device ids")
    e = raises(HyqError, GpuNoiselessSim)
    check(e is not None and e.rc == _abi.HYQ_E_UNSUPPORTED, "stub: GpuNoiselessSim -> HYQ_E_UNSUPPORTED (%s)" % e)
    # polemos NON-BLOCKING-01: argument errors are reported before the device check, on any build
    check(raises(ValueError, GpuNoiselessSim, _abi.HYQ_SIM_NATIVE_SV, -1) is not None, "bad device_id -> ValueError first")
    check(raises(ValueError, GpuNoiselessSim, _abi.HYQ_SIM_NATIVE_SV, 0, -5) is not None, "bad seed -> ValueError first")
    check(raises(ValueError, GpuNoiselessSim, True) is not None, "bool method -> ValueError first")
    hw0 = Hardware.from_json(OURENSE)
    check(raises(TypeError, GpuNoisySim, hw0, None, no_such_option=1) is not None, "unknown sim option -> TypeError first")
    check(raises(ValueError, GpuNoisySim, hw0, None, device_id=True) is not None, "bool device_id -> ValueError first")
    hw = Hardware.from_json(OURENSE)
    e = raises(HyqError, GpuNoisySim, hw, None, method=_abi.HYQ_SIM_PTM_PAULI)
    check(e is not None and e.rc == _abi.HYQ_E_UNSUPPORTED, "stub: GpuNoisySim -> HYQ_E_UNSUPPORTED (%s)" % e)
    if hgpu.HAVE_GPU_SYMBOLS:
        check(not _abi.lib.hyq_sim_gpu_noiseless_new(_abi.HYQ_SIM_NATIVE_SV, 0, 1), "stub: C constructor returns NULL")
        inf = hgpu.HyqGpuInfo()
        inf.struct_size = 8
        check(_abi.lib.hyq_gpu_query(0, ctypes.byref(inf)) == _abi.HYQ_E_ARG, "stub: bad struct_size -> E_ARG")
    print("CPU-only build: GPU stub contract holds (%s); CUDA parity gates skipped" % hyq.gpu_info())


# ------------------------------------------------------------------ CUDA build
def gate_info() -> None:
    inf = hyq.gpu_info(0)
    check(inf.available and inf.device_count >= 1 and inf.total_vram_bytes > inf.free_vram_bytes > 0 and inf.name,
          "gpu_info(0): %s" % inf)
    e = raises(HyqError, GpuNoiselessSim, _abi.HYQ_SIM_NATIVE_SV, inf.device_count)
    check(e is not None and e.rc == _abi.HYQ_E_ARG, "device_id == device_count -> HYQ_E_ARG")
    e = raises(HyqError, GpuNoiselessSim, _abi.HYQ_SIM_DENSITY_MAT)
    check(e is not None and e.rc == _abi.HYQ_E_UNSUPPORTED, "GpuNoiselessSim(DENSITY_MAT) -> HYQ_E_UNSUPPORTED")
    hw = Hardware.from_json(OURENSE)
    e = raises(HyqError, GpuNoisySim, hw, None, method=_abi.HYQ_SIM_DENSITY_MAT)
    check(e is not None and e.rc == _abi.HYQ_E_UNSUPPORTED, "GpuNoisySim(DENSITY_MAT) -> HYQ_E_UNSUPPORTED")
    check(raises(TypeError, GpuNoisySim, hw, None, no_such_option=1) is not None, "unknown sim option -> TypeError")
    print("info: %s" % inf)


class Lockstep:
    """Executor sending every request to a CPU and a GPU backend: compares each reply item by item, returns the CPU one."""

    def __init__(self, bc, bg):
        self.fc, self.fg = forward_to(bc), forward_to(bg)
        self.worst, self.items, self.mismatch = 0.0, 0, 0

    def __call__(self, req):
        (ic, cost), (ig, _) = self.fc(req), self.fg(req)
        for a, b in zip(ic, ig):
            self.items += 1
            if a.status != b.status or a.flags != b.flags or a.keys != b.keys or a.counts != b.counts:
                self.mismatch += 1
            for xs, ys in ((a.mean, b.mean), (a.var, b.var), (a.state, b.state)):
                if xs is not None or ys is not None:
                    if xs is None or ys is None or len(xs) != len(ys):
                        self.mismatch += 1
                    else:
                        self.worst = max([self.worst] + [abs(x - y) for x, y in zip(xs, ys)])
        if len(ic) != len(ig):
            self.mismatch += 1
        return ic, cost


def gate_algorithms() -> None:
    print("algorithms: CPU NoiselessSim vs GpuNoiselessSim, same seed")
    for method, mname in ((_abi.HYQ_SIM_NATIVE_SV, "NATIVE_SV"), (_abi.HYQ_SIM_PTM_PAULI, "PTM_PAULI"),
                          (_abi.HYQ_SIM_SUPEROP_2N, "SUPEROP_2N")):
        for name, (mk, shots) in ALGS.items():
            with NoiselessSim(method, 0, 11) as bc, GpuNoiselessSim(method, 0, 11) as bg:
                rc, rg = run_on(mk, bc), run_on(mk, bg)
                d = vdiff(rc, rg)
                same = fingerprint(rc) == fingerprint(rg)
                check(rg.flags & _abi.HYQ_FLAG_NOISELESS and rg.flags == rc.flags, "%s %s: flags %d" % (mname, name, rg.flags))
                if shots:
                    check(same, "%s %s: shot-mode report bitwise identical (max |d| %.2e)" % (mname, name, d))
                    print("  %-10s %-10s nvalues %3d circuits %4d shots %7d  max |d| %.2e  %s" % (
                        mname, name, len(rg.values), rg.cost.circuits, rg.cost.shots, d, "BITWISE" if same else "DIFFER"))
                    continue
                ls = Lockstep(bc, bg)
                with PythonQpuBackend(ls) as both:
                    rl = run_on(mk, both)
                check(ls.mismatch == 0 and ls.worst <= TOL and ls.items == rl.cost.circuits > 0,
                      "%s %s: lockstep %d items, worst per-request |d| %.2e <= 1e-12 (%d mismatches)"
                      % (mname, name, ls.items, ls.worst, ls.mismatch))
                print("  %-10s %-10s nvalues %3d circuits %4d (exact) lockstep: %4d requests compared, worst |d| %.2e"
                      "  | free-running final |d| %.2e (circuits %d vs %d)" % (
                          mname, name, len(rl.values), rl.cost.circuits, ls.items, ls.worst, d, rc.cost.circuits,
                          rg.cost.circuits))


def gate_noisy() -> None:
    hw = Hardware.from_json(OURENSE)
    clip = dict(cp_policy=_abi.HYQ_CP_CLIP_AER)
    print("noisy: ibmq-ourense CP_CLIP_AER, QKernel SWAP_CLASSIFIER (5Q)")
    with Compiler(hw) as comp:
        exact = None
        for method, mname in ((_abi.HYQ_SIM_PTM_PAULI, "PTM_PAULI"), (_abi.HYQ_SIM_SUPEROP_2N, "SUPEROP_2N")):
            with NoisySim(hw, comp, seed=3, method=method, **clip) as nc, \
                    GpuNoisySim(hw, comp, seed=3, method=method, **clip) as ng:
                ra, rg = run_on(swap_alg, nc), run_on(swap_alg, ng)
                d = vdiff(ra, rg)
                check(d <= TOL and ra.flags == rg.flags, "%s analytic |d| %.2e" % (mname, d))
                sa, sg = run_on(lambda: swap_alg(2000), nc), run_on(lambda: swap_alg(2000), ng)
                check(fingerprint(sa) == fingerprint(sg), "%s 2000 shots/entry bitwise identical" % mname)
                with ZNE(nc, (1, 3, 5), _abi.HYQ_ZNE_RICHARDSON) as zc, ZNE(ng, (1, 3, 5), _abi.HYQ_ZNE_RICHARDSON) as zg:
                    za, zgr = run_on(swap_alg, zc), run_on(swap_alg, zg)
                dz = vdiff(za, zgr)
                check(dz <= TOL and zgr.flags & _abi.HYQ_FLAG_MITIGATED, "%s ZNE(1,3,5) |d| %.2e" % (mname, dz))
                u, dd = list(hw.struct.ro_u[:5]), list(hw.struct.ro_d[:5])
                with ReadoutFix(nc, u, dd, 5) as fc, ReadoutFix(ng, u, dd, 5) as fg:
                    fa, fgr = run_on(lambda: swap_alg(2000), fc), run_on(lambda: swap_alg(2000), fg)
                check(fingerprint(fa) == fingerprint(fgr), "%s ReadoutFix shots bitwise identical" % mname)
                print("  %-10s analytic |d| %.2e | shots bitwise %s | ZNE |d| %.2e | ReadoutFix bitwise %s | values %s"
                      % (mname, d, fingerprint(sa) == fingerprint(sg), dz, fingerprint(fa) == fingerprint(fgr),
                         ["%.4f" % v for v in rg.values]))
                if method == _abi.HYQ_SIM_PTM_PAULI:
                    exact = ra
        # CircuitTap + Record -> Replay on a GPU backend
        with GpuNoisySim(hw, comp, seed=3, method=_abi.HYQ_SIM_PTM_PAULI, **clip) as ng:
            with CircuitTap(ng, max_circuits=6, seed=9) as tap:
                rt = run_on(lambda: swap_alg(500), tap)
                caps = list(tap.circuits)
            rd = run_on(lambda: swap_alg(500), ng)
            check(fingerprint(rt) == fingerprint(rd) and 0 < len(caps) <= 6 and caps[0].draw_text(),
                  "CircuitTap over GpuNoisySim is transparent (%d circuits captured)" % len(caps))
            with tempfile.TemporaryDirectory() as td:
                log = os.path.join(td, "gpu.log")
                with Record(ng, log) as rec:
                    r1 = run_on(lambda: swap_alg(500), rec)
                with Replay(log, fallback=None) as rp:
                    r2 = run_on(lambda: swap_alg(500), rp)
            check(fingerprint(r1) == fingerprint(r2), "Record(GpuNoisySim) -> Replay(no fallback) bitwise identical")
        # TRAJECTORIES: deterministic per seed, statistically consistent with the exact PTM answer
        tr = []
        for _ in range(2):
            with GpuNoisySim(hw, comp, seed=17, method=_abi.HYQ_SIM_TRAJECTORIES, **clip) as nt:
                tr.append(run_on(lambda: swap_alg(4096), nt))
        check(fingerprint(tr[0]) == fingerprint(tr[1]), "TRAJECTORIES: identical reports for the same seed")
        z = max(abs(a - b) for a, b in zip(tr[0].values, exact.values)) / max(tr[0].error, 1e-9)
        check(z <= 3.5 and not (tr[0].flags & _abi.HYQ_FLAG_EXACT), "TRAJECTORIES 4096 shots within 3.5 sigma of PTM "
              "(worst %.2f sigma, flags %d)" % (z, tr[0].flags))
        print("  CircuitTap %d circuits | Record->Replay bitwise | TRAJ 4096: worst %.2f sigma vs exact PTM, error %.4f"
              % (len(caps), z, tr[0].error))


def gate_calbundle_trap38() -> None:
    b = CalBundle.from_file(OURENSE, cp_policy=_abi.HYQ_CP_CLIP_AER)
    view = b.hardware
    c_cal = Compiler(view)
    with NoisySim(view, c_cal, method=_abi.HYQ_SIM_PTM_PAULI, noise_order=_abi.HYQ_NOISE_DIRECT_PTM) as sc:
        ref = run_on(swap_alg, sc)
    del sc  # a closed NoisySim object still references (pins) the view until it is gone
    sim = GpuNoisySim(view, c_cal, method=_abi.HYQ_SIM_PTM_PAULI, noise_order=_abi.HYQ_NOISE_DIRECT_PTM)
    del view
    b.close()  # Trap #38: the GpuNoisySim (and the compiler) pin the hardware view -> the C bundle outlives this close
    check(b.closed and b._raw is not None, "bundle destroy deferred while a GpuNoisySim pins its hardware view")
    check(raises(ValueError, lambda: b.hardware) is not None, "closed bundle refuses new views")
    r = run_on(swap_alg, sim)
    d = vdiff(ref, r)
    check(d <= TOL, "CalBundle DIRECT_PTM view on the GPU matches the CPU (|d| %.2e)" % d)
    c_cal.close()  # borrowed by the GpuNoisySim: C destroy deferred, and the borrower becomes unusable (no raw pointer to C)
    check(c_cal.closed and c_cal._raw is not None, "compiler C destroy deferred while a GpuNoisySim borrows it")
    check(raises(ValueError, lambda: c_cal.handle) is not None, "closed compiler refuses new borrowers")
    check(raises(ValueError, run_on, swap_alg, sim) is not None, "GpuNoisySim refuses to run once its compiler is closed")
    sim.close()
    del sim
    gc.collect()
    check(c_cal._raw is None, "compiler destroyed once the GpuNoisySim is gone")
    del c_cal
    gc.collect()
    check(b._raw is None, "bundle destroyed once its last borrower is gone")
    print("calbundle: DIRECT_PTM plug-in on the GPU |d| %.2e; Trap #38 deferred destroys hold" % d)


def gate_vram() -> None:
    hook = _abi.lib.hyq_gpu__set_vram_limit_for_test
    hook.restype, hook.argtypes = ctypes.c_int, [ctypes.POINTER(_abi.HyqBackend), ctypes.c_uint64]
    c = Circuit(20, 0).h(0)
    for q in range(19):
        c.cx(q, q + 1)
    zz = [Observable([("Z" + "I" * 18 + "Z", 1.0)])]
    with GpuNoiselessSim(_abi.HYQ_SIM_NATIVE_SV) as bg:
        check(hook(bg.ptr, 1 << 20) == _abi.HYQ_OK, "VRAM hook accepted")
        e = raises(HyqError, bg.eval_averages, c, zz)
        check(e is not None and e.rc == _abi.HYQ_E_MEMORY, "20Q state over a 1 MiB limit -> HyqError(HYQ_E_MEMORY) (%s)" % e)
        hook(bg.ptr, 0)
        m = bg.eval_averages(c, zz)[0]
        check(abs(m[0] - 1.0) <= TOL, "recovers after the limit is lifted: <Z0 Z19> = %.15f" % m[0])
    with NoiselessSim(_abi.HYQ_SIM_NATIVE_SV) as bc:
        check(hook(bc.ptr, 1) == _abi.HYQ_E_UNSUPPORTED, "VRAM hook on a CPU backend -> HYQ_E_UNSUPPORTED")
    print("vram: HYQ_E_MEMORY surfaces as HyqError(-6); backend recovers")


def main() -> int:
    print("r021a G6: hyq.gpu from Python")
    if not hyq.gpu_available():
        gate_stub()
    else:
        gate_info()
        gate_algorithms()
        gate_noisy()
        gate_calbundle_trap38()
        gate_vram()
    print("R021A G6 PY: %s (%d checks, %d failures)" % ("PASS" if FAILS == 0 else "FAIL", CHECKS, FAILS))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
