# Run Summary — `20261225T092425Z-laptop-01-plain-cuda-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r022a-shadows-primitives` · **Commit:** `1668cc2`
- **Exit Code:** `0` · **Walltime:** `124.852s`
- **Command:** `sh ~/hyq_work/r022a_gates.sh plain`

## Output Tail (<= 45 lines)

```text
Python 3.10.12
Cuda compilation tools, release 12.4, V12.4.99
NVIDIA GeForce RTX 3050 Ti Laptop GPU, 550.144.03, 4096 MiB
All library #include boundaries and domain-word firewalls verified clean.
py_bindings checks: 149, failures: 0
1878 files, 2034 links and inputs checked, 1 broken
links: the only broken link is blueprint.md's absolute /Users/odanaci/.gemini path (Air-only; outside r022a scope)
All library #include boundaries and domain-word firewalls verified clean.
test_shadows: 30249 checks, 0 failures
  NoiselessSim 3Q, 6000 x 3: collect 0.013 s | 63 Paulis max |z| 2.72 rms 0.91 | 2-RDM err 0.0414 -> 0.0351 projected
  U-statistics: Bell purity 0.5012 / 1.0343, S2 1.0000 bits | overlap 0.9228 indep, 0.9161 shared, exact 0.9111
  noisy ourense: SUPEROP_2N ZZ 0.9304 (exact 0.9234) XX 0.8381 (exact 0.9181) mitigated ZZ 1.0012 | TRAJ ZZ 0.8550
  16Q GHZ, 600 x 8 on NoiselessSim: 9.843 s | Z0Z15 0.8250 | purity(q7) 0.5011
  GPU: GpuNoiselessSim (3 methods) + GpuNoisySim (3 methods) shadow counts compared to CPU
test_shadows.py: 133 checks, 0 failures (13.15 s)
  18 gates: worst |Hadamard - exact| = 5.551e-16, worst adjoint = 5.551e-16
  destructive SWAP COUNTS: 0.17615 vs exact 0.18121 (1.03 sigma)
  18Q Helstrom builder: 643 ops
test_primitives: 232 checks, 0 failures
  18Q Helstrom on NoiselessSim: 5.905e-02 vs 5.905e-02 (|d| 7.0e-15), 0.340 s, 213 ops
  noisy ourense SUPEROP_2N destructive SWAP: exact 0.731868 | parity(exact dist) |d| 0.0e+00 | COUNTS 20k 0.73190 (0.01 sigma) | AVERAGES 20k 0.01 sigma
  GPU: exact worst |d| 3.24e-16; shot results bitwise identical
test_primitives.py: 132 checks, 0 failures (0.43 s)
test_qaoa: 591 checks, 0 failures
test_qaoa.py: 59 checks, 0 failures
test_cal: 517 checks, 0 failures (17.7 s)
test_cal.py: 67 checks, 0 failures
test_draw.py: 184 checks, 0 failures
G0 device 0: NVIDIA GeForce RTX 3050 Ti Laptop GPU, sm_86, 3895 MiB total, 3803 MiB free, 1 device(s)
G2 noiseless NATIVE_SV  GPU vs CPU: 21 circuits x 30 obs (+ tails, all 18 gates), worst |d| = 6.495e-15; G3 counts bitwise equal
G2 noiseless PTM_PAULI  GPU vs CPU: 21 circuits x 30 obs (+ tails, all 18 gates), worst |d| = 2.220e-16; G3 counts bitwise equal
G2 noiseless SUPEROP_2N GPU vs CPU: 21 circuits x 30 obs (+ tails, all 18 gates), worst |d| = 6.661e-16; G3 counts bitwise equal
G4 live 26Q GHZ on the GPU: <Z0 Z25> = 1.000000000000 in 0.591 s (cold)
G4 live: 3 resident 26Q states (1 GiB each), the next one -> -6: GPU: HYQ_E_MEMORY: NATIVE_SV state needs 1024.0 MiB, device has 711.4 MiB free (128 MiB reserve)
test_gpu: 29092 checks, 0 failures (34.8 s)
info: GpuInfo(NVIDIA GeForce RTX 3050 Ti Laptop GPU, sm_86, 3895 MiB total, 3803 MiB free, device 0 of 1)
vram: HYQ_E_MEMORY surfaces as HyqError(-6); backend recovers
exit=0
```
