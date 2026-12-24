"""Fault-tolerant VQE against a flaky remote QPU: PythonQpuBackend + retries + budget + Record/Replay resume + promote_log.

The "QPU" is a Python executor (forward_to a noisy Ourense simulator stands in for the remote device) that drops every
fifth call with a TransientBackendError; PythonQpuBackend retries it (max_retries=2). The session is cut off by a
shot allocation (hyq budget max_shots) partway through, exactly like a queue allocation running out. The resumed
session wraps the live device in Record(Replay(log, fallback=qpu), log + ".part"): every request already paid for is
served from the log, only the remainder is executed live, and promote_log atomically adopts the longer log.
The resumed result is checked bitwise against an uninterrupted run, and no shot is paid twice.
A permanent executor failure surfaces as HYQ_E_BACKEND with the executor's message.
Stdlib only (Python >= 3.9). Run from the repo root:  PYTHONPATH=py python3 examples/py_fault_tolerant_vqe.py
"""
import os
import sys
import tempfile
from pathlib import Path

from hyq import (SPSA, VQE, Circuit, Compiler, Hardware, HyqError, NoisySim, Observable, PythonQpuBackend, Record,
                 Replay, TransientBackendError, _abi, forward_to, param, promote_log, run)

CFG = Path(__file__).resolve().parent.parent / "hardware_configs" / "ibmq-ourense-2019-09-29"
N = 4
H = Observable([(0, 0b0011, 1.0), (0, 0b0110, 1.0), (0, 0b1100, 1.0)] + [(1 << q, 0, 0.7) for q in range(N)])


def vqe() -> VQE:
    c = Circuit(N, 2 * N)
    for layer in range(2):
        for q in range(N):
            c.ry(q, param(layer * N + q))
        for q in range(N - 1):
            c.cx(q, q + 1)
    return VQE(c, H, SPSA([0.1] * (2 * N), max_evals=80, seed=2), shots_per_group=1000, group_commuting=1, seed=7)


class Device:
    """A remote QPU stand-in: a noisy simulator behind an executor that drops every `drop_every`-th call."""

    def __init__(self, hw: Hardware, comp: Compiler, drop_every: int = 5, broken: bool = False):
        self.sim = NoisySim(hw, comp, method=_abi.HYQ_SIM_PTM_PAULI, cp_policy=_abi.HYQ_CP_CLIP_AER, seed=21)
        self.forward = forward_to(self.sim)
        self.drop_every, self.broken, self.calls, self.dropped, self.shots_paid = drop_every, broken, 0, 0, 0

    def __call__(self, request):
        self.calls += 1
        if self.broken:
            raise RuntimeError("device offline for maintenance")
        if self.drop_every and self.calls % self.drop_every == 0:
            self.dropped += 1
            raise TransientBackendError("connection reset by peer")
        results, cost = self.forward(request)
        self.shots_paid += cost.shots
        return results, cost


def main() -> int:
    hw = Hardware.from_json(CFG)
    comp = Compiler(hw, pauli_twirl_2q=1)
    ref_dev = Device(hw, comp, drop_every=0)
    reference = run(vqe(), PythonQpuBackend(ref_dev, name="reference-qpu"))

    with tempfile.TemporaryDirectory() as td:
        log = os.path.join(td, "vqe-session.log")
        # session 1: flaky device, allocation of 40 % of the shots the full run needs
        dev1 = Device(hw, comp)
        qpu1 = PythonQpuBackend(dev1, max_retries=2, name="flaky-qpu")
        rec = Record(qpu1, log)
        rc = _abi.HYQ_OK
        try:
            run(vqe(), rec, budget={"max_shots": int(0.4 * reference.cost.shots)})
        except HyqError as e:
            rc, cut = e.rc, e.cost
        rec.close()
        # session 2: resume from the log, the rest live
        dev2 = Device(hw, comp)
        qpu2 = PythonQpuBackend(dev2, max_retries=2, name="flaky-qpu")
        rec2 = Record(Replay(log, fallback=qpu2), log + ".part")
        resumed = run(vqe(), rec2)
        rec2.close()
        promoted = promote_log(log + ".part", log)
        replayed = run(vqe(), Replay(log))  # no fallback: the promoted log alone reproduces the whole run
        # a permanent failure is reported, not retried forever
        try:
            run(vqe(), PythonQpuBackend(Device(hw, comp, broken=True), max_retries=2, name="offline-qpu"))
            perm = "no error"
        except HyqError as e:
            perm = "%s: %s" % (_abi.STATUS_NAMES.get(e.rc, e.rc), e.message)

    bitwise = resumed.values == reference.values and replayed.values == reference.values
    paid = dev1.shots_paid + dev2.shots_paid
    print("| session | outcome | device calls | transient drops (retried) | shots paid |")
    print("| uninterrupted reference | E = %.6f | %d | 0 | %d |" % (reference.values[0], ref_dev.calls, ref_dev.shots_paid))
    print("| 1: flaky device, 40%% shot allocation | %s after %d shots | %d | %d | %d |" % (
        _abi.STATUS_NAMES.get(rc, rc), cut.shots if rc else 0, dev1.calls, dev1.dropped, dev1.shots_paid))
    print("| 2: resume Record(Replay(log, fallback=qpu)) | E = %.6f | %d | %d | %d |" % (
        resumed.values[0], dev2.calls, dev2.dropped, dev2.shots_paid))
    print("resumed == uninterrupted bitwise: %s; promote_log: %s; total shots paid %d vs %d uninterrupted" % (
        bitwise, promoted, paid, ref_dev.shots_paid))
    print("report: circuits %d, shots %d, 2q gates %d, flags %s, qpu_equivalent %s" % (
        resumed.cost.circuits, resumed.cost.shots, resumed.cost.two_qubit_gates, "|".join(resumed.flag_names) or "-",
        resumed.qpu_equivalent))
    print("permanent failure -> %s" % perm)
    ok = (rc == _abi.HYQ_E_BUDGET and bitwise and promoted and paid == ref_dev.shots_paid and dev1.dropped > 0
          and resumed.qpu_equivalent and perm.startswith("HYQ_E_BACKEND") and "offline" in perm)
    print("PASS py_fault_tolerant_vqe" if ok else "FAIL py_fault_tolerant_vqe")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
