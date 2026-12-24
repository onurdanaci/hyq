"""r016 Python gate for hyq.QAOA (stdlib only). Run: PYTHONPATH=py HYQ_LIB=build/libhyq.<ext> python3 py/tests/test_qaoa.py

Covers the QAOA / qaoa_eval_cost wrappers: argument validation (bool / float / str ints, negative and overflowing
uint64, C-side rejections), the weighted Moebius-ladder M_8 Max-Cut gate (ratio >= 0.88, optimal cut decoded),
exact cover under MIXER_XY_RING, report unpacking, deterministic replay, and Trap #38 borrow counting (closing the
optimizer while a QAOA still borrows it).
"""
from __future__ import annotations

import math
import sys

import hyq
from hyq import COBYLA, HYQ_QAOA_MIXER_X, HYQ_QAOA_MIXER_XY_RING, QAOA, Observable, RefStatevector, qaoa_eval_cost, run
from hyq.report import HyqError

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


def m8() -> Observable:
    ring = [(0, (1 << i) | (1 << ((i + 1) % 8)), 1.0) for i in range(8)]
    diag = [(0, (1 << i) | (1 << (i + 4)), 1.4) for i in range(4)]
    return Observable(ring + diag)


EC = ((0, 4, 7), (1, 2, 4), (1, 5, 7), (0, 2, 4), (3, 5, 7), (2, 6, 7), (3, 4, 7), (1, 2, 5), (0, 5, 7), (3, 4, 5))


def exact_cover() -> Observable:
    terms = []
    for c in EC:  # (x_a + x_b + x_c - 1)^2 with x = (1 - Z) / 2
        lin = [(0, 0.5)] + [(1 << q, -0.5) for q in c]
        terms += [(0, m1 ^ m2, v1 * v2) for m1, v1 in lin for m2, v2 in lin]
    return Observable(terms)


def solve(nq, H, starts, **kw):
    best = None
    p = kw.get("depth_p", 2)
    for s in range(starts):
        if s == 0:
            x0 = [0.4 * (i + 1) / p for i in range(p)] + [0.4 * (p - i) / p for i in range(p)]
        else:
            x0 = [((s * 7919 + i * 104729) % 1000) / 1000.0 * 1.6 for i in range(2 * p)]
        with COBYLA(x0, max_evals=600, rhobeg=0.3, rhoend=1e-6) as opt, RefStatevector(7) as be:
            q = QAOA(nq, H, opt, **kw)
            rep = run(q, be)
            d = q.unpack(rep)
            q.close()
        if best is None or d["best_expected_cost"] < best[0]["best_expected_cost"]:
            best = (d, rep)
    return best


def gate_validation() -> None:
    H = Observable([(0, 3, 1.0), (0, 1, 0.5), (0, 0, 2.0)])
    check(qaoa_eval_cost(2, H, 0) == 3.5 and qaoa_eval_cost(2, H, 3) == 2.5, "eval_cost values")
    for bad in (dict(nqubits=True), dict(nqubits=2.0), dict(nqubits="2"), dict(nqubits=0), dict(nqubits=63),
                dict(bitstring=4), dict(bitstring=-1), dict(bitstring=True)):
        kw = dict(nqubits=2, cost_H=H, bitstring=1)
        kw.update(bad)
        check(isinstance(raises(Exception, qaoa_eval_cost, **kw), ValueError), "eval_cost %r -> ValueError" % bad)
    check(isinstance(raises(Exception, qaoa_eval_cost, 2, [(0, 1, 1.0)], 0), TypeError), "eval_cost non-Observable")
    check(isinstance(raises(Exception, qaoa_eval_cost, 2, Observable([("XZ", 1.0)]), 0), ValueError), "eval_cost non-diagonal")
    check(isinstance(raises(Exception, qaoa_eval_cost, 2, Observable([(0, 4, 1.0)]), 0), ValueError), "eval_cost bit >= nqubits")
    with COBYLA([0.1, 0.2]) as opt:
        for bad, want in ((dict(depth_p=True), ValueError), (dict(depth_p=1.0), ValueError), (dict(depth_p="1"), ValueError),
                          (dict(depth_p=0), ValueError), (dict(depth_p=65537), ValueError), (dict(mixer_kind=3), ValueError),
                          (dict(init_bitstring=-1), ValueError), (dict(init_bitstring=1 << 64), ValueError),
                          (dict(shots_per_eval=True), ValueError), (dict(final_sample_shots=-5), ValueError),
                          (dict(seed=1 << 64), ValueError), (dict(seed=1.5), ValueError), (dict(bogus=1), TypeError)):
            kw = dict(depth_p=1)
            kw.update(bad)
            e = raises(Exception, QAOA, 2, H, opt, **kw)
            check(isinstance(e, want), "QAOA %r -> %s (got %r)" % (bad, want.__name__, e))
        check(isinstance(raises(Exception, QAOA, 2, "Z0", opt), TypeError), "QAOA non-Observable cost")
        e = raises(Exception, QAOA, 2, H, opt, depth_p=2)
        check(isinstance(e, ValueError) and "2 * depth_p = 4" in str(e), "optimizer dimension mismatch rejected (%r)" % (e,))
        check(isinstance(raises(Exception, QAOA, 2, H, object()), TypeError), "QAOA non-optimizer")
        for args, kw, what in ((2, dict(), "non-diagonal"), (1, dict(mixer_kind=HYQ_QAOA_MIXER_XY_RING, init_bitstring=1), "XY on 1 qubit"),
                               (2, dict(mixer_kind=HYQ_QAOA_MIXER_XY_RING, init_bitstring=4), "XY init out of range")):
            Hx = Observable([("XZ", 1.0)]) if what == "non-diagonal" else Observable([(0, 1, 1.0)])
            e = raises(Exception, QAOA, args, Hx, opt, depth_p=1, **kw)
            check(isinstance(e, HyqError) and e.rc == hyq._abi.HYQ_E_ARG, "C rejects %s (got %r)" % (what, e))


def gate_m8() -> None:
    H = m8()
    costs = [qaoa_eval_cost(8, H, z) for z in range(256)]
    cmin, cmax = min(costs), max(costs)
    d, rep = solve(8, H, 10, depth_p=2, final_sample_shots=1024, seed=11)
    ratio = (cmax - d["best_expected_cost"]) / (cmax - cmin)
    check(ratio >= 0.88, "M_8 p=2 ratio %.4f" % ratio)
    check(d["best_bitstring"] is not None and d["best_sampled_cost"] == cmin == qaoa_eval_cost(8, H, d["best_bitstring"]),
          "M_8 decoded optimal cut %r" % d)
    check(len(d["gamma"]) == 2 and len(d["beta"]) == 2 and rep.converged == 1 and rep.error == 0.0 and
          rep.flags & 1 and rep.problem_size == rep.quantum_size == 256, "M_8 report fields")
    print("  M_8 p=2: <H_C> = %.6f, ratio %.4f, decoded z=%d (cost %g = C_min)" % (d["best_expected_cost"], ratio,
                                                                                  d["best_bitstring"], d["best_sampled_cost"]))


def gate_exact_cover() -> None:
    H = exact_cover()
    check(qaoa_eval_cost(8, H, 75) == 0.0 and sum(qaoa_eval_cost(8, H, z) == 0.0 for z in range(256)) == 1, "unique z* = 75")
    d, _ = solve(8, H, 3, depth_p=3, mixer_kind=HYQ_QAOA_MIXER_XY_RING, init_bitstring=0x55, final_sample_shots=1024, seed=5)
    check(d["best_bitstring"] == 75 and d["best_sampled_cost"] == 0.0, "exact cover XY_RING decode %r" % d)
    print("  exact cover p=3 XY_RING: <H_C> = %.4f, decoded z=%r C = %r" % (d["best_expected_cost"], d["best_bitstring"],
                                                                         d["best_sampled_cost"]))


def gate_replay_and_borrow() -> None:
    H = m8()
    outs = []
    for _ in range(2):
        with COBYLA([0.2, 0.4, 0.4, 0.2], max_evals=80) as opt, RefStatevector(99) as be:
            q = QAOA(8, H, opt, depth_p=2, shots_per_eval=1024, final_sample_shots=256, seed=3)
            rep = run(q, be)
            outs.append((rep.values, rep.error, rep.flags))
            q.close()
    check(outs[0] == outs[1] and outs[0][1] > 0.0 and math.isfinite(outs[0][1]) and not (outs[0][2] & 1),
          "deterministic replay + shot-mode error (%r)" % (outs[0][1],))
    # Trap #38: closing the optimizer while a QAOA borrows it marks both unusable (no raw pointer reaches C) and
    # defers the optimizer's C destroy until the QAOA, its last borrower, is closed
    opt = COBYLA([0.3, 0.3], max_evals=40)
    q = QAOA(8, H, opt, depth_p=1, final_sample_shots=64)
    with RefStatevector(5) as be:
        rep = run(q, be)
    d = q.unpack(rep)
    check(d["best_bitstring"] is not None and math.isfinite(d["best_expected_cost"]), "QAOA run before close")
    opt.close()
    check(opt.closed and opt._raw is not None, "closed optimizer kept alive while borrowed")
    with RefStatevector(5) as be:
        check(isinstance(raises(Exception, run, q, be), ValueError), "QAOA refuses to run once its optimizer is closed")
    q.close()
    check(opt._raw is None, "optimizer destroyed once the last borrower closed")
    check(isinstance(raises(Exception, QAOA, 8, H, opt, depth_p=1), ValueError), "closed optimizer refused for a new QAOA")
    check(isinstance(raises(Exception, q.unpack, rep.__class__(1, 0, 0.0, 1, 1, [0.0], rep.cost)), ValueError), "unpack length check")


def main() -> int:
    gate_validation()
    gate_m8()
    gate_exact_cover()
    gate_replay_and_borrow()
    print("test_qaoa.py: %d checks, %d failures" % (CHECKS, FAILS))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
