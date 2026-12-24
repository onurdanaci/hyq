"""Blank et al. (arXiv:1909.02611) 5-qubit swap-test classifier on the ibmq_ourense 2019-09-29 calibration, via hyq.

Two training points (one per class) and eight test points on the Bloch sphere (feature map RY(x0) RZ(x1)), weights 1/2.
The classifier reads sign(<Z_ancilla Z_label>) with no post-selection (HYQ_KERNEL_SWAP_CLASSIFIER + TASK_HELSTROM):
ancilla + index + training copy + test copy + label = 5 qubits.

Arms (each prints cost, flags and qpu_equivalent; analytic arms are EXACT, never QPU-equivalent):
  exact statevector | Ourense noisy (PTM_PAULI, CP_CLIP_AER: Ourense fails CP_STRICT) | twirled ZNE EXPONENTIAL (1,3,5)
  | 8192 shots per entry (QPU-equivalent) | classical 1-NN control on the same split.
Contrast a = <noisy, exact> / <exact, exact> measures how much of the ideal signal survives the device noise.
Stdlib only (Python >= 3.9). Run from the repo root:  PYTHONPATH=py python3 examples/py_ourense_qkernel.py
"""
import sys
from pathlib import Path

from hyq import Circuit, Compiler, Hardware, HyqError, NoisySim, QKernel, RefStatevector, ZNE, _abi, param, run

CFG = Path(__file__).resolve().parent.parent / "hardware_configs" / "ibmq-ourense-2019-09-29"
X = [[0.3, 0.0], [2.6, 0.4],                                     # training rows: class +1, class -1
     [0.5, 0.2], [2.4, -0.3], [0.1, -0.4], [2.9, 0.6], [0.7, 0.5], [2.2, 0.1], [0.4, 0.9], [2.7, -0.7]]
Y = [1.0, -1.0] + [0.0] * 8                                      # len(y) == len(X); C reads y[:n_train]
TRUTH = [1.0, -1.0] * 4                                          # test rows sit in the training clusters by construction


def classifier(shots: int = 0) -> QKernel:
    fm = Circuit(1, 2).ry(0, param(0)).rz(0, param(1))
    return QKernel(fm, X, Y, n_train=2, kernel_kind=_abi.HYQ_KERNEL_SWAP_CLASSIFIER,
                   task_kind=_abi.HYQ_KERNEL_TASK_HELSTROM, shots_per_entry=shots, seed=9)


def accuracy(z) -> float:
    return sum((v > 0) == (t > 0) for v, t in zip(z, TRUTH)) / len(TRUTH)


def contrast(z, ref) -> float:
    return sum(a * b for a, b in zip(z, ref)) / sum(b * b for b in ref)


def main() -> int:
    hw = Hardware.from_json(CFG)
    exact = run(classifier(), RefStatevector(1))
    try:
        with Compiler(hw) as c0, NoisySim(hw, c0, method=_abi.HYQ_SIM_PTM_PAULI, cp_policy=_abi.HYQ_CP_STRICT) as strict:
            run(classifier(), strict)
        strict_rc = _abi.HYQ_OK
    except HyqError as e:
        strict_rc = e.rc
    with Compiler(hw, pauli_twirl_2q=1) as comp, \
            NoisySim(hw, comp, method=_abi.HYQ_SIM_PTM_PAULI, cp_policy=_abi.HYQ_CP_CLIP_AER) as ns:
        noisy = run(classifier(), ns)
        with ZNE(ns, (1, 3, 5), _abi.HYQ_ZNE_EXPONENTIAL) as zne:
            mit = run(classifier(), zne)
        shots = run(classifier(8192), ns)
    nn = [Y[min((0, 1), key=lambda m: sum((a - b) ** 2 for a, b in zip(X[m], x)))] for x in X[2:]]
    print("%s: %d qubits, CP_STRICT -> %s, so CP_CLIP_AER is used" % (hw.name, hw.nqubits,
                                                                       _abi.STATUS_NAMES.get(strict_rc, strict_rc)))
    print("| arm | <Z_a Z_l> (first 4 test rows) | contrast a | accuracy (8 rows) | circuits | shots | 2q gates | flags |"
          " qpu_equivalent |")
    for name, r in (("exact statevector", exact), ("Ourense noisy, analytic", noisy), ("ZNE EXP (1,3,5), analytic", mit),
                    ("Ourense noisy, 8192 shots/entry", shots)):
        print("| %s | %s | %.4f | %.2f | %d | %d | %d | %s | %s |" % (
            name, " ".join("%+.3f" % v for v in r.values[:4]), contrast(r.values, exact.values), accuracy(r.values),
            r.cost.circuits, r.cost.shots, r.cost.two_qubit_gates, "|".join(r.flag_names) or "-", r.qpu_equivalent))
    print("| classical 1-NN control | - | - | %.2f | 0 | 0 | 0 | - | - |" % accuracy(nn))
    print("8192-shot std-error of <Z_a Z_l>: %.4f" % shots.error)
    ok = (strict_rc == _abi.HYQ_E_CALIBRATION and accuracy(exact.values) == 1.0 and shots.qpu_equivalent
          and not noisy.qpu_equivalent and abs(contrast(mit.values, exact.values) - 1) < abs(contrast(noisy.values,
                                                                                                     exact.values) - 1))
    print("PASS py_ourense_qkernel" if ok else "FAIL py_ourense_qkernel")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
