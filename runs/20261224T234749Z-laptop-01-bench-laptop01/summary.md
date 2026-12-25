# Run Summary — `20261224T234749Z-laptop-01-bench-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r021a-sim-gpu-cuda-py` · **Commit:** `1e45488`
- **Exit Code:** `0` · **Walltime:** `290.338s`
- **Command:** `sh ~/hyq_work/r021a_gates.sh bench`

## Output Tail (<= 45 lines)

```text
Python 3.10.12
Cuda compilation tools, release 12.4, V12.4.99
NVIDIA GeForce RTX 3050 Ti Laptop GPU, 550.144.03, 4096 MiB
bench_gpu: NVIDIA GeForce RTX 3050 Ti Laptop GPU (sm_86, 3895 MiB), hot medians of 5 after 1 warm-up
  NATIVE_SV      6  GPU    0.0001 s   CPU    0.0000 s   speedup    0.48x  
  NATIVE_SV     14  GPU    0.0006 s   CPU    0.0248 s   speedup   44.02x  
  NATIVE_SV     22  GPU    0.2841 s   CPU    7.6961 s   speedup   27.09x  
  NATIVE_SV     26  GPU    2.3623 s   CPU         -     speedup       -   
  PTM clean     12  GPU    0.1140 s   CPU    0.4618 s   speedup    4.05x  
  PTM clean     13  GPU    0.5917 s   CPU    2.0740 s   speedup    3.51x  
  PTM noisy     12  GPU    0.1624 s   CPU    0.6006 s   speedup    3.70x  
  PTM noisy     13  GPU    1.4944 s   CPU    2.2887 s   speedup    1.53x  
  SUPEROP noisy 11  GPU    0.1586 s   CPU    0.2756 s   speedup    1.74x  DENSITY_MAT 43.253 s (272.7x)
  SUPEROP noisy 12  GPU    0.2883 s   CPU    0.9369 s   speedup    3.25x  
  SUPEROP noisy 12  GPU fold 5 0.3025 s / fold 1 0.2923 s = 1.035
  TRAJ 128      18  GPU    0.0331 s   CPU    0.2158 s   speedup    6.52x  
  TRAJ 1024     18  GPU    0.3084 s   CPU    0.7368 s   speedup    2.39x  
G5 gates:
  GATE PASS: NATIVE_SV 22Q speedup 27.09x >= 8.0x
  GATE PASS: NATIVE_SV 26Q GPU 2.362 s < 2.5 s
  GATE PASS: PTM_PAULI 12Q noisy twirled speedup 3.70x >= 1.8x
  GATE PASS: PTM_PAULI 13Q clean speedup 3.51x >= 1.8x
  GATE PASS: SUPEROP_2N 12Q noisy twirled speedup 3.25x >= 1.8x
  GATE PASS: SUPEROP_2N GPU vs DENSITY_MAT at 11Q (largest DM size) 272.7x >= 15x
  GATE PASS: SUPEROP_2N 12Q GPU t(fold 5) / t(fold 1) = 1.035 <= 1.60
  GATE PASS: TRAJECTORIES 18Q 1024 shots speedup 2.39x >= 1.8x
  GATE PASS: TRAJECTORIES 18Q 128 shots GPU 0.033 s < 0.50 s
R021A G5 BENCH: PASS
exit=0
```
