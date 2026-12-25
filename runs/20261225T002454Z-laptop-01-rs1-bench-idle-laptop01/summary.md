# Run Summary — `20261225T002454Z-laptop-01-rs1-bench-idle-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r021a-sim-gpu-cuda-py` · **Commit:** `00e3803`
- **Exit Code:** `0` · **Walltime:** `266.592s`
- **Command:** `uptime; sh ~/hyq_work/r021a_gates.sh bench; cp /tmp/r021a_bench.log /tmp/r021a_rs1_bench.log`

## Output Tail (<= 45 lines)

```text
01:24:54 up 1 day, 14:52,  1 user,  load average: 1,96, 3,44, 4,14
Python 3.10.12
Cuda compilation tools, release 12.4, V12.4.99
NVIDIA GeForce RTX 3050 Ti Laptop GPU, 550.144.03, 4096 MiB
bench_gpu: NVIDIA GeForce RTX 3050 Ti Laptop GPU (sm_86, 3895 MiB), hot medians of 5 after 1 warm-up
  NATIVE_SV      6  GPU    0.0001 s   CPU    0.0000 s   speedup    0.27x  
  NATIVE_SV     14  GPU    0.0007 s   CPU    0.0149 s   speedup   21.58x  
  NATIVE_SV     22  GPU    0.1254 s   CPU    7.1869 s   speedup   57.32x  
  NATIVE_SV     26  GPU    2.6172 s   CPU         -     speedup       -   
  PTM clean     12  GPU    0.1276 s   CPU    0.4656 s   speedup    3.65x  
  PTM clean     13  GPU    0.6631 s   CPU    2.1551 s   speedup    3.25x  
  PTM noisy     12  GPU    0.1830 s   CPU    0.5703 s   speedup    3.12x  
  PTM noisy     13  GPU    0.7780 s   CPU    2.2281 s   speedup    2.86x  
  SUPEROP noisy 11  GPU    0.1144 s   CPU    0.2425 s   speedup    2.12x  DENSITY_MAT 29.644 s (259.2x)
  SUPEROP noisy 12  GPU    0.3726 s   CPU    0.8826 s   speedup    2.37x  
  SUPEROP noisy 12  GPU fold 5 0.3017 s / fold 1 0.3243 s = 0.930
  TRAJ 128      18  GPU    0.0473 s   CPU    0.2080 s   speedup    4.40x  
  TRAJ 1024     18  GPU    0.4854 s   CPU    0.7051 s   speedup    1.45x  
G5 gates:
  GATE PASS: NATIVE_SV 22Q speedup 57.32x >= 8.0x
  GATE FAIL: NATIVE_SV 26Q GPU 2.617 s < 2.5 s
  GATE PASS: PTM_PAULI 12Q noisy twirled speedup 3.12x >= 1.8x
  GATE PASS: PTM_PAULI 13Q clean speedup 3.25x >= 1.8x
  GATE PASS: SUPEROP_2N 12Q noisy twirled speedup 2.37x >= 1.8x
  GATE PASS: SUPEROP_2N GPU vs DENSITY_MAT at 11Q (largest DM size) 259.2x >= 15x
  GATE PASS: SUPEROP_2N 12Q GPU t(fold 5) / t(fold 1) = 0.930 <= 1.60
  GATE FAIL: TRAJECTORIES 18Q 1024 shots speedup 1.45x >= 1.8x
  GATE PASS: TRAJECTORIES 18Q 128 shots GPU 0.047 s < 0.50 s
R021A G5 BENCH: FAIL (2 gate(s))
make[1]: *** [Makefile:153: bench-gpu] Error 1
make: *** [Makefile:105: bench-gpu] Error 2
exit=2
```
