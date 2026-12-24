"""r015 Python gate for hyq.cal (stdlib only). Run: PYTHONPATH=py HYQ_LIB=build/libhyq.<ext> python3 py/tests/test_cal.py

Covers the CalBundle wrapper (4 formats, CP policies, tables, cache round trip, corruption), the compile hand-off
that cal/ itself may not test (hyq_compiler_new on the bundle hardware), an end-to-end DIRECT_PTM plug-in run, and
Trap #38 borrow counting (closing a bundle while a NoisySim / Compiler pins its hardware view).
"""
import gc
import math
import os
import sys
import tempfile
import time
from pathlib import Path

import hyq
from hyq import _abi
from hyq.algorithms import Circuit, QKernel, param, run
from hyq.backends import Compiler, NoisySim
from hyq.cal import CalBundle, CalHardware
from hyq.hardware import Hardware
from hyq.report import HyqError

ROOT = Path(__file__).resolve().parents[2]
CFG = ROOT / "hardware_configs"
FIX = ROOT / "cal" / "tests" / "fixtures"
CONFIGS = ("ibmq-ourense-2019-09-29", "synthetic-eagle-14q", "synthetic-heron-14q")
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


def swap_alg():
    fm = Circuit(1, 2).ry(0, param(0)).rz(0, param(1))
    xs = [[0.3, 0.0], [2.6, 0.4], [0.5, 0.2], [2.4, -0.3], [0.1, -0.4], [2.9, 0.6]]
    return QKernel(fm, xs, [1.0, -1.0, 0.0, 0.0, 0.0, 0.0], n_train=2, kernel_kind=_abi.HYQ_KERNEL_SWAP_CLASSIFIER,
                   task_kind=_abi.HYQ_KERNEL_TASK_HELSTROM, shots_per_entry=0)


def gate_formats() -> None:
    check(hasattr(hyq, "CalBundle") and hyq.CalBundle is CalBundle and "CalBundle" in hyq.__all__, "hyq exports CalBundle")
    e = raises(HyqError, CalBundle.from_file, CFG / CONFIGS[0])
    check(e is not None and e.rc == _abi.HYQ_E_CALIBRATION and "Q1 eps1" in e.message and "Q4 eps1" in e.message,
          "ourense STRICT -> HYQ_E_CALIBRATION naming Q1/Q4 (%s)" % e)
    for cp in (_abi.HYQ_CP_CLIP_AER, _abi.HYQ_CP_RESCALE_TIME):
        with CalBundle.from_file(CFG / CONFIGS[0], cp_policy=cp) as b:
            check(b.cp_clipped_count == 2, "ourense cp %d clipped %d" % (cp, b.cp_clipped_count))
            hw = b.hardware
            check(isinstance(hw, CalHardware) and hw.nqubits == 5 and hw.npairs == 8, "ourense view %r" % hw)
            with Compiler(hw) as comp:  # the compile hand-off (cal/ never includes compile.h)
                check(comp.handle is not None, "hyq_compiler_new(hyq_cal_hardware) ourense cp %d" % cp)
            hw.release()
    for name in CONFIGS[1:]:
        with CalBundle.from_file(CFG / name) as b:
            check(b.cp_clipped_count == 0 and b.folds == (1, 3, 5) and b.nfolds == 3, "%s defaults" % name)
            hw = b.hardware
            with Compiler(hw) as comp:
                check(comp.handle is not None, "%s compile hand-off" % name)
            del hw
    ref = None
    for f in ("canonical_3q.json", "ibm_backend_properties_3q.json", "qiskit_target_3q.json", "fixture_ecr_3q.csv"):
        with CalBundle.from_file(FIX / f) as b:
            hw = b.hardware
            t1, t2 = hw.table("T1"), hw.table("t2")
            if ref is None:
                ref = (t1, t2)
            check(all(abs(a - c) <= 1e-12 * c for a, c in zip(t1, ref[0])) and len(t2) == 3, "%s T1 %r" % (f, t1))
            check(b.find_pair(1, 2) >= 0 and b.find_pair(2, 1) >= 0 and b.find_pair(1, 0) == -1, "%s directed pairs" % f)
            g = b.gate2_ptm(_abi.HYQ_ECR, b.find_pair(0, 1), 1, 5)
            check(len(g) == 256 and abs(g[0] - 1.0) < 1e-14 and g[1:16] == (0.0,) * 15, "%s ECR fold-5 twirled PTM (R00 %r)" % (f, g[0]))
            check(raises(ValueError, b.gate2_ptm, _abi.HYQ_CZ, 0) is not None, "%s CZ not native" % f)
            hw.release()


def gate_tables() -> None:
    with CalBundle.from_file(CFG / CONFIGS[2], folds=(1, 3, 7), two_q_noise_model=_abi.HYQ_2Q_LOCAL_DEPOL,
                             noise_order=_abi.HYQ_NOISE_THERMAL_FIRST, overrot_axis=_abi.HYQ_OVERROT_XY,
                             overrot_angle_rad=0.01) as b:
        check(b.folds == (1, 3, 7), "folds (1, 3, 7)")
        n1, s1 = b.noise1_ptm(0), b.noise1_superop(0)
        check(len(n1) == 16 and len(s1) == 16 and isinstance(s1[0], complex), "1Q table shapes")
        # vec(rho) superop of a PTM: trace preservation <=> sum over diagonal outputs of S[(r + 2r), s] = delta(s diag)
        for s_in in range(4):
            tr = s1[0 * 4 + s_in] + s1[3 * 4 + s_in]
            check(abs(tr - (1.0 if s_in in (0, 3) else 0.0)) < 1e-15, "noise1 superop trace-preserving column %d" % s_in)
        e = b.find_pair(0, 1)
        nt = b.noise2_ptm(e, twirled=1)
        nu = b.noise2_ptm(e)
        check(all(nt[i * 16 + j] == (nu[i * 17] if i == j else 0.0) for i in range(16) for j in range(16)),
              "twirled noise2 = diag(diag(N_e))")
        check(len(b.gate2_superop(_abi.HYQ_CZ, e, 0, 7)) == 256, "gate2 superop shape")
        check(raises(ValueError, b.gate1_ptm, _abi.HYQ_SX, 0, 5) is not None, "fold 5 not built")
        check(raises(ValueError, b.gate1_ptm, _abi.HYQ_SX, 99) is not None, "qubit out of range")
        check(raises(ValueError, b.find_pair, True, 0) is not None, "bool rejected")
        # re-strike #1 MEDIUM-03: twirled goes through check_int unconverted (no int() pre-coercion)
        for tw in (True, 1.9, "1"):
            check(isinstance(raises(Exception, b.noise2_ptm, e, twirled=tw), ValueError), "noise2_ptm twirled=%r rejected" % (tw,))
            check(isinstance(raises(Exception, b.gate2_ptm, _abi.HYQ_CZ, e, tw, 7), ValueError), "gate2_ptm twirled=%r rejected" % (tw,))
            check(isinstance(raises(Exception, b.gate2_superop, _abi.HYQ_CZ, e, twirled=tw), ValueError), "gate2_superop twirled=%r rejected" % (tw,))
    # re-strike #1 MEDIUM-01: fold cap lifted to INT32_MAX, O(log f) tables
    t0 = time.perf_counter()
    with CalBundle.from_file(CFG / CONFIGS[1], folds=(1, 2147483647)) as b:
        dt = time.perf_counter() - t0
        g = b.gate1_ptm(_abi.HYQ_SX, 0, 2147483647)
        check(b.folds == (1, 2147483647) and len(g) == 16 and all(math.isfinite(x) for x in g) and dt < 5.0,
              "fold 2147483647 built in %.3f s" % dt)
    check(isinstance(raises(Exception, CalBundle.from_file, CFG / CONFIGS[1], folds=(1, 2147483649)), ValueError), "fold > INT32_MAX rejected")
    for bad, want in ((dict(folds=(1, 2)), HyqError), (dict(folds=(1, 1)), HyqError), (dict(folds=()), ValueError),
                      (dict(cp_policy=9), HyqError), (dict(overrot_angle_rad=float("nan")), HyqError),
                      (dict(bogus=1), TypeError), (dict(nfolds=1), TypeError), (dict(nfolds=3), TypeError)):
        e = raises(Exception, CalBundle.from_file, CFG / CONFIGS[1], **bad)
        check(isinstance(e, want), "options %r -> %s (got %r)" % (bad, want.__name__, e))
    e = raises(HyqError, CalBundle.from_file, ROOT / "no_such_dir" / "x.json")
    check(e is not None and e.rc == _abi.HYQ_E_ARG and "cannot open" in e.message, "missing file")


def gate_cache() -> None:
    with tempfile.TemporaryDirectory() as td, CalBundle.from_hardware(Hardware.from_json(CFG / CONFIGS[1]),
                                                                       folds=(1, 3, 5, 9)) as b:
        b.save_cache(td)
        with CalBundle.load_cache(td) as c:
            hb, hc = b.hardware, c.hardware
            same = all(hb.table(k) == hc.table(k) for k in ("T1", "T2", "T2star", "pairs", "gst_ptm1", "gst_ptm2"))
            for e in range(hb.npairs):
                for tw in (0, 1):
                    for f in (1, 3, 5, 9):
                        same = same and b.gate2_superop(_abi.HYQ_ECR, e, tw, f) == c.gate2_superop(_abi.HYQ_ECR, e, tw, f)
            for q in range(hb.nqubits):
                same = same and b.gate1_ptm(_abi.HYQ_SX, q, 9) == c.gate1_ptm(_abi.HYQ_SX, q, 9)
            check(same and c.folds == (1, 3, 5, 9) and c.cp_clipped_count == b.cp_clipped_count, "cache round trip exact")
            hb.release(); hc.release()
        binp = Path(td) / "gates.hyqcal"
        raw = bytearray(binp.read_bytes())
        raw[len(raw) // 2] ^= 0x10
        binp.write_bytes(bytes(raw))
        e = raises(HyqError, CalBundle.load_cache, td)
        check(e is not None and "checksum" in e.message, "flipped payload rejected (%s)" % e)
        e = raises(HyqError, CalBundle.load_cache, Path(td) / "missing")
        check(e is not None, "missing cache dir rejected")


def gate_plugin_and_borrow() -> None:
    hw_raw = Hardware.from_json(CFG / CONFIGS[0])
    b = CalBundle.from_file(CFG / CONFIGS[0], cp_policy=_abi.HYQ_CP_CLIP_AER)
    view = b.hardware
    with Compiler(hw_raw) as c_raw, Compiler(view) as c_cal:
        with NoisySim(hw_raw, c_raw, method=_abi.HYQ_SIM_PTM_PAULI, cp_policy=_abi.HYQ_CP_CLIP_AER) as s_raw:
            r_raw = run(swap_alg(), s_raw)
        sim = NoisySim(view, c_cal, method=_abi.HYQ_SIM_PTM_PAULI, noise_order=_abi.HYQ_NOISE_DIRECT_PTM)
        del view
        b.close()  # Trap #38: the NoisySim pins the view, so the C bundle must outlive this close()
        check(b.closed and b._raw is not None, "bundle destroy deferred while a NoisySim pins its hardware view")
        check(raises(ValueError, lambda: b.hardware) is not None, "closed bundle refuses new views")
        r_cal = run(swap_alg(), sim)
        diff = max(abs(x - y) for x, y in zip(r_raw.values, r_cal.values))
        check(len(r_raw.values) == len(r_cal.values) and diff <= 1e-14,
              "DIRECT_PTM plug-in QKernel matches raw-hardware simulation (max |diff| %.3e)" % diff)
        sim.close()
        del sim
        check(b._raw is not None, "Compiler still pins the view: bundle alive")
    del c_cal, c_raw
    gc.collect()
    check(b._raw is None, "bundle destroyed once the last borrower is gone")
    print("  plug-in: ourense CLIP_AER swap-classifier QKernel raw vs DIRECT_PTM max |diff| = %.3e" % diff)


def main() -> int:
    gate_formats()
    gate_tables()
    gate_cache()
    gate_plugin_and_borrow()
    print("test_cal.py: %d checks, %d failures" % (CHECKS, FAILS))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
