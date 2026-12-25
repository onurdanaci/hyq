# Run Summary — `20261225T151727Z-laptop-01-rs1-plain-cuda-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r022b-ansatz-kernel-library` · **Commit:** `509bccd`
- **Exit Code:** `0` · **Walltime:** `146.848s`
- **Command:** `sh ~/hyq_work/r022b_gates.sh plain`

## Output Tail (<= 45 lines)

```text
Python 3.10.12
Cuda compilation tools, release 12.4, V12.4.99
NVIDIA GeForce RTX 3050 Ti Laptop GPU, 550.144.03, 4096 MiB
All library #include boundaries and domain-word firewalls verified clean.
py_bindings checks: 149, failures: 0
2023 files, 2210 links and inputs checked, 1 broken
links: the only broken link is blueprint.md's absolute /Users/odanaci/.gemini path (Air-only; outside r022b scope)
All library #include boundaries and domain-word firewalls verified clean.
test_ansatz: 1201 checks, 0 failures
  GPU: exact worst |d| 2.50e-16; shadow Gram bitwise identical; noisy |d| 1.1e-16
test_ansatz.py: 109 checks, 0 failures (1.53 s)
test_shadows: 30277 checks, 0 failures
  GPU: GpuNoiselessSim (3 methods) + GpuNoisySim (3 methods) shadow counts compared to CPU
test_shadows.py: 157 checks, 0 failures (12.63 s)
test_primitives: 234 checks, 0 failures
  GPU: exact worst |d| 3.24e-16; shot results bitwise identical
test_primitives.py: 146 checks, 0 failures (0.44 s)
qkernel checks: 213, failures: 0
R009 KILL GATE: PASS
vqls checks: 4778, failures: 0
R005 KILL GATE: PASS
test_qaoa: 591 checks, 0 failures
test_qaoa.py: 59 checks, 0 failures
G0 device 0: NVIDIA GeForce RTX 3050 Ti Laptop GPU, sm_86, 3895 MiB total, 3803 MiB free, 1 device(s)
G4 live 26Q GHZ on the GPU: <Z0 Z25> = 1.000000000000 in 0.592 s (cold)
G4 live: 3 resident 26Q states (1 GiB each), the next one -> -6: GPU: HYQ_E_MEMORY: NATIVE_SV state needs 1024.0 MiB, device has 711.4 MiB free (128 MiB reserve)
test_gpu: 29092 checks, 0 failures (35.3 s)
info: GpuInfo(NVIDIA GeForce RTX 3050 Ti Laptop GPU, sm_86, 3895 MiB total, 3803 MiB free, device 0 of 1)
vram: HYQ_E_MEMORY surfaces as HyqError(-6); backend recovers
exit=0
```
