"""Minimal beginner starter for hyq: 2-qubit VQE on NoiselessSim and NoisySim (synthetic-heron-14q).

Run from the repo root:
    HYQ_LIB=build/libhyq.dylib PYTHONPATH=py python3 examples/py_quickstart.py
"""
from pathlib import Path
import hyq
from hyq import _abi

HW_DIR = Path(__file__).resolve().parent.parent / "hardware_configs" / "synthetic-heron-14q"
BIT_NAMES = {bit: name for bit, name in (
    (_abi.HYQ_FLAG_EXACT, "EXACT"), (_abi.HYQ_FLAG_NOISELESS, "NOISELESS"),
    (_abi.HYQ_FLAG_MITIGATED, "MITIGATED"), (_abi.HYQ_FLAG_SYNTHETIC_SHOTS, "SYNTHETIC_SHOTS"),
    (_abi.HYQ_FLAG_ZNE_FALLBACK, "ZNE_FALLBACK"),
)}


def fmt_flags(flags: int) -> str:
    return "|".join(name for bit, name in BIT_NAMES.items() if flags & bit) or "NONE"


def make_vqe() -> hyq.VQE:
    circ = hyq.Circuit(2, 2).ry(0, hyq.param(0)).cx(0, 1).ry(1, hyq.param(1))
    H = hyq.Observable([("IZ", -0.5), ("ZI", -0.5), ("ZZ", 0.3)])  # -0.5 Z_0 - 0.5 Z_1 + 0.3 Z_0 Z_1
    opt = hyq.SPSA([0.2, 0.2], max_evals=80, seed=1)
    return hyq.VQE(circ, H, opt, shots_per_group=0)


def main() -> int:
    hw = hyq.Hardware.from_json(HW_DIR)
    for label, backend in (
        ("NoiselessSim", hyq.NoiselessSim(seed=1)),
        ("NoisySim (synthetic-heron-14q)", hyq.NoisySim(hw, hyq.Compiler(hw), method=_abi.HYQ_SIM_PTM_PAULI, seed=1)),
    ):
        r = hyq.run(make_vqe(), backend)
        print(f"{label:32s} | E = {r.values[0]:+.6f} | flags = {fmt_flags(r.flags)} | cost = {r.cost}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
