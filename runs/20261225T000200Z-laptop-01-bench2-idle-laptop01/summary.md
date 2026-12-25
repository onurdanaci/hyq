# Run Summary — `20261225T000200Z-laptop-01-bench2-idle-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r021a-sim-gpu-cuda-py` · **Commit:** `188a1ff`
- **Exit Code:** `0` · **Walltime:** `226.25s`
- **Command:** `uptime; sh ~/hyq_work/r021a_gates.sh bench; cp /tmp/r021a_bench.log /tmp/r021a_bench2.log`

## Output Tail (<= 45 lines)

```text
01:02:00 up 1 day, 14:30,  1 user,  load average: 1,90, 7,43, 6,99
Python 3.10.12
Cuda compilation tools, release 12.4, V12.4.99
NVIDIA GeForce RTX 3050 Ti Laptop GPU, 550.144.03, 4096 MiB
bench_gpu: NVIDIA GeForce RTX 3050 Ti Laptop GPU (sm_86, 3895 MiB), hot medians of 5 after 1 warm-up
  NATIVE_SV      6  GPU    0.0001 s   CPU    0.0000 s   speedup    0.27x  
  NATIVE_SV     14  GPU    0.0007 s   CPU    0.0148 s   speedup   21.37x  
  NATIVE_SV     22  GPU    0.1260 s   CPU    6.5226 s   speedup   51.76x  
  NATIVE_SV     26  GPU    2.2912 s   CPU         -     speedup       -   
  PTM clean     12  GPU    0.1133 s   CPU    0.3759 s   speedup    3.32x  
  PTM clean     13  GPU    0.5883 s   CPU    1.6710 s   speedup    2.84x  
  PTM noisy     12  GPU    0.1619 s   CPU    0.4233 s   speedup    2.61x  
  PTM noisy     13  GPU    0.6882 s   CPU    1.8317 s   speedup    2.66x  
  SUPEROP noisy 11  GPU    0.0726 s   CPU    0.2080 s   speedup    2.87x  DENSITY_MAT 26.480 s (364.9x)
  SUPEROP noisy 12  GPU    0.2848 s   CPU    0.7834 s   speedup    2.75x  
  SUPEROP noisy 12  GPU fold 5 0.2919 s / fold 1 0.2873 s = 1.016
  TRAJ 128      18  GPU    0.0331 s   CPU    0.1944 s   speedup    5.88x  
  TRAJ 1024     18  GPU    0.3079 s   CPU    0.7107 s   speedup    2.31x  
G5 gates:
  GATE PASS: NATIVE_SV 22Q speedup 51.76x >= 8.0x
  GATE PASS: NATIVE_SV 26Q GPU 2.291 s < 2.5 s
  GATE PASS: PTM_PAULI 12Q noisy twirled speedup 2.61x >= 1.8x
  GATE PASS: PTM_PAULI 13Q clean speedup 2.84x >= 1.8x
  GATE PASS: SUPEROP_2N 12Q noisy twirled speedup 2.75x >= 1.8x
  GATE PASS: SUPEROP_2N GPU vs DENSITY_MAT at 11Q (largest DM size) 364.9x >= 15x
  GATE PASS: SUPEROP_2N 12Q GPU t(fold 5) / t(fold 1) = 1.016 <= 1.60
  GATE PASS: TRAJECTORIES 18Q 1024 shots speedup 2.31x >= 1.8x
  GATE PASS: TRAJECTORIES 18Q 128 shots GPU 0.033 s < 0.50 s
R021A G5 BENCH: PASS
exit=0
```
