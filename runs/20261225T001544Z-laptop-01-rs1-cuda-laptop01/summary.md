# Run Summary — `20261225T001544Z-laptop-01-rs1-cuda-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r021a-sim-gpu-cuda-py` · **Commit:** `b96c14f`
- **Exit Code:** `0` · **Walltime:** `80.361s`
- **Command:** `sh ~/hyq_work/r021a_gates.sh cuda`

## Output Tail (<= 45 lines)

```text
Python 3.10.12
Cuda compilation tools, release 12.4, V12.4.99
NVIDIA GeForce RTX 3050 Ti Laptop GPU, 550.144.03, 4096 MiB
libhyq_core: ALL PHASE-0 C99 ACCEPTANCE TESTS PASSED.
libhyq_core: ALL PHASE-0 C99 ACCEPTANCE TESTS PASSED.
All library #include boundaries and domain-word firewalls verified clean.
  cost ZNE analytic   : circuits 12, shots 0, 2q 792, flags EXACT|MITIGATED, qpu_equivalent False
                          ZNE 3x1200   a = 0.7621 +- 0.0647 (circuits 12, shots 14400, 2q 792, flags MITIGATED, qpu_equivalent True)
py_bindings checks: 149, failures: 0
1824 files, 1846 links and inputs checked, 1 broken
links: the only broken link is blueprint.md's absolute /Users/odanaci/.gemini path (Air-only; outside r021a scope)
All library #include boundaries and domain-word firewalls verified clean.
G0 device 0: NVIDIA GeForce RTX 3050 Ti Laptop GPU, sm_86, 3895 MiB total, 3803 MiB free, 1 device(s)
G2 noiseless NATIVE_SV  GPU vs CPU: 21 circuits x 30 obs (+ tails, all 18 gates), worst |d| = 6.495e-15; G3 counts bitwise equal
G2 noiseless PTM_PAULI  GPU vs CPU: 21 circuits x 30 obs (+ tails, all 18 gates), worst |d| = 2.220e-16; G3 counts bitwise equal
G2 noiseless SUPEROP_2N GPU vs CPU: 21 circuits x 30 obs (+ tails, all 18 gates), worst |d| = 6.661e-16; G3 counts bitwise equal
G2 noisy PTM_PAULI + SUPEROP_2N GPU vs CPU: 324 configs x fold{1,3,5} x 30 obs, worst |d| = 6.661e-16 (48 sticky -7 matched); G3 276 noisy COUNTS runs bitwise equal
G2 noisy PTM_PAULI  12Q (DEPOL_FIRST, twirl_samples 0) GPU vs CPU fold{1,5}: worst |d| = 1.110e-16, 3 device passes
G2 noisy PTM_PAULI  12Q (DIRECT_PTM+OVERROT_Z, twirl_samples 2) GPU vs CPU fold{1,5}: worst |d| = 1.110e-16, 4 device passes
G2 noisy SUPEROP_2N 10Q (DEPOL_FIRST, twirl_samples 0) GPU vs CPU fold{1,5}: worst |d| = 5.551e-16, 2 device passes
G2 noisy SUPEROP_2N 10Q (DIRECT_PTM+OVERROT_Z, twirl_samples 2) GPU vs CPU fold{1,5}: worst |d| = 8.882e-16, 4 device passes
G3 TRAJECTORIES GPU (4096 shots) vs exact SUPEROP_2N: 258 comparisons, worst 2.75 sigma, 0 beyond 3.5 sigma; deterministic across backends/repeats: yes
G3 TRAJECTORIES 14Q x 600 shots: counts and non-QWC means bitwise identical with full batches and a few-slot VRAM budget
G4 test VRAM budget: NATIVE_SV / PTM_PAULI / SUPEROP_2N / TRAJECTORIES -> HYQ_E_MEMORY (-6), then clean recovery
G4 live 26Q GHZ on the GPU: <Z0 Z25> = 1.000000000000 in 0.599 s (cold)
G4 live: 3 resident 26Q states (1 GiB each), the next one -> -6: GPU: HYQ_E_MEMORY: NATIVE_SV state needs 1024.0 MiB, device has 711.4 MiB free (128 MiB reserve)
G4 live recovery: freed one state, the failed backend now runs: <Z0 Z25> = 1.000000000000
test_gpu: 29092 checks, 0 failures (35.2 s)
info: GpuInfo(NVIDIA GeForce RTX 3050 Ti Laptop GPU, sm_86, 3895 MiB total, 3803 MiB free, device 0 of 1)
vram: HYQ_E_MEMORY surfaces as HyqError(-6); backend recovers
R021A G6 PY: PASS (83 checks, 0 failures)
G0 device 0: NVIDIA GeForce RTX 3050 Ti Laptop GPU, sm_86, 3895 MiB total, 3759 MiB free, 1 device(s)
G2 noiseless NATIVE_SV  GPU vs CPU: 12 circuits x 30 obs (+ tails, all 18 gates), worst |d| = 2.665e-15; G3 counts bitwise equal
G2 noiseless PTM_PAULI  GPU vs CPU: 12 circuits x 30 obs (+ tails, all 18 gates), worst |d| = 2.220e-16; G3 counts bitwise equal
G2 noiseless SUPEROP_2N GPU vs CPU: 15 circuits x 30 obs (+ tails, all 18 gates), worst |d| = 4.441e-16; G3 counts bitwise equal
G2 noisy PTM_PAULI + SUPEROP_2N GPU vs CPU: 324 configs x fold{1,3,5} x 30 obs, worst |d| = 3.331e-16 (8 sticky -7 matched); G3 46 noisy COUNTS runs bitwise equal
G2 noisy PTM_PAULI   7Q (DEPOL_FIRST, twirl_samples 0) GPU vs CPU fold{1,5}: worst |d| = 2.220e-16, 2 device passes
G2 noisy PTM_PAULI   7Q (DIRECT_PTM+OVERROT_Z, twirl_samples 2) GPU vs CPU fold{1,5}: worst |d| = 1.110e-16, 2 device passes
G2 noisy SUPEROP_2N  6Q (DEPOL_FIRST, twirl_samples 0) GPU vs CPU fold{1,5}: worst |d| = 4.441e-16, 2 device passes
G2 noisy SUPEROP_2N  6Q (DIRECT_PTM+OVERROT_Z, twirl_samples 2) GPU vs CPU fold{1,5}: worst |d| = 2.220e-16, 2 device passes
G3 TRAJECTORIES GPU (256 shots) vs exact SUPEROP_2N: 138 comparisons, worst 2.50 sigma, 0 beyond 3.5 sigma; deterministic across backends/repeats: yes
G3 TRAJECTORIES 8Q x 64 shots: counts and non-QWC means bitwise identical with full batches and a few-slot VRAM budget
G4 test VRAM budget: NATIVE_SV / PTM_PAULI / SUPEROP_2N / TRAJECTORIES -> HYQ_E_MEMORY (-6), then clean recovery
========= ERROR SUMMARY: 0 errors
exit=0
```
