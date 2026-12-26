# Run Summary — `20261226T093854Z-laptop-01-excited-rs1-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r023b-alg-qse-vqd` · **Commit:** `c53d8c1`
- **Exit Code:** `0` · **Walltime:** `89.405s`
- **Command:** `export PATH=/usr/local/cuda/bin:$PATH; HYQ_ASAN=1 CMAKE=$HOME/hyq_work/cmkvenv/bin CMAKE_TARGETS='hyq_shared test_excited' CTEST_ARGS='-R excited' sh ~/hyq_work/r023b_gates.sh python3`

## Output Tail (<= 45 lines)

```text
py_bindings checks: 149, failures: 0
PASS: 144 checks, 0 failures
PASS: 144 checks, 0 failures
PASS: 144 checks, 0 failures
  VQD adjoint          worst err 2.1e-09, overlap 1.8e-11 over 4 seeds (0.76 s)
  VQD destructive_swap worst err 2.1e-09, overlap 1.8e-11 over 4 seeds (3.44 s)
  VQD swap_test        worst err 2.1e-09, overlap 1.8e-11 over 4 seeds (2.04 s)
  SSVQE w=[3,2,1] worst err 5.3e-15 over 3 seeds (1.25 s)
  GPU: QSE / NO-QKD / VQD parity worst |d| 8.20e-12
test_excited.py: 156 checks, 0 failures (11.53 s)
test_primitives.py: 146 checks, 0 failures (0.43 s)
test_ansatz.py: 109 checks, 0 failures (0.45 s)
    Start 19: alg_excited_kill_gate
1/1 Test #19: alg_excited_kill_gate ............   Passed    2.07 sec
100% tests passed out of 1
All library #include boundaries and domain-word firewalls verified clean.
2189 files, 2526 links and inputs checked, 1 broken
links: only Air-absolute targets unresolved on this host:
blueprint.md: /Users/odanaci/.gemini/antigravity/brain/6e9004ab-4024-4fd7-9100-a5b01e384916/architecture_loop.png
r023b gates rc=0
```
