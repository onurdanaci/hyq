"""Quickstart for the CUDA GPU backends (hyq.gpu_available, GpuNoiselessSim, GpuNoisySim).

Stdlib only (Python >= 3.9). On CPU-only builds (macOS / HYQ_CUDA=0), prints a clean skip message and exits 0.
Run from the repo root:  PYTHONPATH=py python3 examples/py_gpu_quickstart.py
"""
import sys
from pathlib import Path

import hyq
from hyq import Circuit, Compiler, GpuNoiselessSim, GpuNoisySim, Hardware, NoiselessSim, NoisySim, Observable, _abi

HW_DIR = Path(__file__).resolve().parent.parent / "hardware_configs" / "synthetic-heron-14q"
TOL = 1e-12


def bell_circuit() -> Circuit:
    return Circuit(2, 0).h(0).cx(0, 1)


def main() -> int:
    print("gpu_available:", hyq.gpu_available())
    print("gpu_info:     ", hyq.gpu_info())
    if not hyq.gpu_available():
        print("CPU-only build; GPU quickstart skipped cleanly.")
        return 0

    circ = bell_circuit()
    obs = [Observable([("ZZ", 1.0)])]

    # 1. Noiseless NATIVE_SV: exact <Z0 Z1> and seeded shot counts vs CPU
    with NoiselessSim(_abi.HYQ_SIM_NATIVE_SV, 0, 7) as cpu, GpuNoiselessSim(_abi.HYQ_SIM_NATIVE_SV, 0, 7) as gpu:
        mc = cpu.eval_averages(circ, obs)[0][0]
        mg = gpu.eval_averages(circ, obs)[0][0]
        cc = cpu.eval_counts(circ, shots=256)
        cg = gpu.eval_counts(circ, shots=256)
        diff = abs(mg - mc)
        counts_ok = (cc[0] == cg[0] and cc[1] == cg[1])
        print(f"Noiseless NATIVE_SV | <ZZ> CPU={mc:.6f} GPU={mg:.6f} |d|={diff:.2e} | counts_match={counts_ok}")
        if diff > TOL or not counts_ok:
            return 1

    # 2. Noisy synthetic-heron-14q across PTM_PAULI, SUPEROP_2N, and TRAJECTORIES
    hw = Hardware.from_json(HW_DIR)
    with Compiler(hw) as comp:
        for method, name in (
            (_abi.HYQ_SIM_PTM_PAULI, "PTM_PAULI"),
            (_abi.HYQ_SIM_SUPEROP_2N, "SUPEROP_2N"),
        ):
            with NoisySim(hw, comp, seed=3, method=method) as cpu, GpuNoisySim(hw, comp, seed=3, method=method) as gpu:
                mc = cpu.eval_averages(circ, obs)[0][0]
                mg = gpu.eval_averages(circ, obs)[0][0]
                diff = abs(mg - mc)
                print(f"Noisy {name:12s} | <ZZ> CPU={mc:.6f} GPU={mg:.6f} |d|={diff:.2e}")
                if diff > TOL:
                    return 1
        with GpuNoisySim(hw, comp, seed=17, method=_abi.HYQ_SIM_TRAJECTORIES) as traj:
            mt = traj.eval_averages(circ, obs, shots=1024)[0][0]
            print(f"Noisy TRAJECTORIES  | <ZZ> GPU={mt:.6f} (1024 shots)")

    print("Note: requests exceeding free VRAM minus the 128 MiB reserve raise HyqError(HYQ_E_MEMORY = -6); "
          "the backend stays usable afterwards.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
