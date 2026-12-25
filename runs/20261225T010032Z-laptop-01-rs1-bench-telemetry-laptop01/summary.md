# Run Summary — `20261225T010032Z-laptop-01-rs1-bench-telemetry-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r021a-sim-gpu-cuda-py` · **Commit:** `aa3bd45`
- **Exit Code:** `0` · **Walltime:** `228.648s`
- **Command:** `sh ~/hyq_work/bench_mon.sh`

## Output Tail (<= 45 lines)

```text
02:00:32 up 1 day, 15:28,  1 user,  load average: 1,70, 2,19, 4,85
Python 3.10.12
Cuda compilation tools, release 12.4, V12.4.99
NVIDIA GeForce RTX 3050 Ti Laptop GPU, 550.144.03, 4096 MiB
bench_gpu: NVIDIA GeForce RTX 3050 Ti Laptop GPU (sm_86, 3895 MiB), hot medians of 5 after 1 warm-up
  NATIVE_SV      6  GPU    0.0001 s   CPU    0.0000 s   speedup    0.28x  
  NATIVE_SV     14  GPU    0.0007 s   CPU    0.0163 s   speedup   23.37x  
  NATIVE_SV     22  GPU    0.1260 s   CPU    6.8396 s   speedup   54.27x  
  NATIVE_SV     26  GPU    2.3064 s   CPU         -     speedup       -   
  PTM clean     12  GPU    0.1136 s   CPU    0.3747 s   speedup    3.30x  
  PTM clean     13  GPU    0.5898 s   CPU    1.7084 s   speedup    2.90x  
  PTM noisy     12  GPU    0.1620 s   CPU    0.4322 s   speedup    2.67x  
  PTM noisy     13  GPU    0.6902 s   CPU    1.8517 s   speedup    2.68x  
  SUPEROP noisy 11  GPU    0.0729 s   CPU    0.2049 s   speedup    2.81x  DENSITY_MAT 27.126 s (372.2x)
  SUPEROP noisy 12  GPU    0.2845 s   CPU    0.7811 s   speedup    2.75x  
  SUPEROP noisy 12  GPU fold 5 0.2919 s / fold 1 0.2863 s = 1.020
  TRAJ 128      18  GPU    0.0330 s   CPU    0.1940 s   speedup    5.88x  
  TRAJ 1024     18  GPU    0.3074 s   CPU    0.6930 s   speedup    2.25x  
G5 gates:
  GATE PASS: NATIVE_SV 22Q speedup 54.27x >= 8.0x
  GATE PASS: NATIVE_SV 26Q GPU 2.306 s < 2.5 s
  GATE PASS: PTM_PAULI 12Q noisy twirled speedup 2.67x >= 1.8x
  GATE PASS: PTM_PAULI 13Q clean speedup 2.90x >= 1.8x
  GATE PASS: SUPEROP_2N 12Q noisy twirled speedup 2.75x >= 1.8x
  GATE PASS: SUPEROP_2N GPU vs DENSITY_MAT at 11Q (largest DM size) 372.2x >= 15x
  GATE PASS: SUPEROP_2N 12Q GPU t(fold 5) / t(fold 1) = 1.020 <= 1.60
  GATE PASS: TRAJECTORIES 18Q 1024 shots speedup 2.25x >= 1.8x
  GATE PASS: TRAJECTORIES 18Q 128 shots GPU 0.033 s < 0.50 s
R021A G5 BENCH: PASS
exit=0
 02:04:21 up 1 day, 15:32,  1 user,  load average: 5,25, 3,85, 4,91
telemetry: 115 samples, GPU temp 62-84 C, SM clock 210-1920 MHz
telemetry: foreign GPU processes seen:
```
