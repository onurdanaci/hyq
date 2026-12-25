# Run Summary — `20261225T221304Z-laptop-01-excited-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r023b-alg-qse-vqd` · **Commit:** `893169f`
- **Exit Code:** `1` · **Walltime:** `82.092s`
- **Command:** `export PATH=/usr/local/cuda/bin:$PATH; HYQ_ASAN=1 CMAKE=$HOME/hyq_work/cmkvenv/bin sh ~/hyq_work/r023b_gates.sh python3`

## Output Tail (<= 45 lines)

```text
py_bindings checks: 149, failures: 0
PASS: 105 checks, 0 failures
PASS: 105 checks, 0 failures
PASS: 105 checks, 0 failures
  VQD adjoint          worst err 2.1e-09, overlap 1.8e-11 over 4 seeds (0.77 s)
  VQD destructive_swap worst err 2.1e-09, overlap 1.8e-11 over 4 seeds (3.56 s)
  VQD swap_test        worst err 2.1e-09, overlap 1.8e-11 over 4 seeds (2.07 s)
FAIL: SSVQE w=[3,2,1]: E0 < E1 < E2 within 2.48e-03 < 2e-3 ([-3.355472380865731, -1.9405943431465165, -0.267482921376185])
  SSVQE w=[3,2,1] err 2.5e-03 (0.24 s)
FAIL: GpuNoiselessSim QSE / NO-QKD / VQD == CPU (worst 1.02e+00)
  GPU: QSE / NO-QKD / VQD parity worst |d| 1.02e+00
test_excited.py: 151 checks, 2 failures (10.85 s)
test_primitives.py: 146 checks, 0 failures (0.45 s)
test_ansatz.py: 109 checks, 0 failures (0.45 s)
gmake[1]: *** Waiting for unfinished jobs....
[ 79%] Linking C executable test_qaoa
[ 79%] Built target test_hhl
[ 79%] Built target test_qaoa
[ 80%] Linking C executable test_vqe_skqd
[ 80%] Built target test_vqe_skqd
[ 82%] Linking C executable test_rtqkls
[ 82%] Built target test_rtqkls
[ 83%] Linking C executable test_qkernel
[ 83%] Built target test_qkernel
[ 84%] Linking CXX shared library libhyq.so
[ 84%] Built target hyq_shared
[ 85%] Linking CXX static library libhyq_sim.a
[ 85%] Built target hyq_sim
gmake: *** [Makefile:101: all] Error 2
All library #include boundaries and domain-word firewalls verified clean.
2134 files, 2479 links and inputs checked, 1 broken
r023b gates rc=1
```
