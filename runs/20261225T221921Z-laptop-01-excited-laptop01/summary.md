# Run Summary — `20261225T221921Z-laptop-01-excited-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r023b-alg-qse-vqd` · **Commit:** `a84380e`
- **Exit Code:** `1` · **Walltime:** `68.763s`
- **Command:** `export PATH=/usr/local/cuda/bin:$PATH; HYQ_ASAN=1 CMAKE=$HOME/hyq_work/cmkvenv/bin CMAKE_TARGETS='hyq_shared test_excited' CTEST_ARGS='-R excited' sh ~/hyq_work/r023b_gates.sh python3`

## Output Tail (<= 45 lines)

```text
py_bindings checks: 149, failures: 0
PASS: 105 checks, 0 failures
PASS: 105 checks, 0 failures
PASS: 105 checks, 0 failures
  VQD adjoint          worst err 2.1e-09, overlap 1.8e-11 over 4 seeds (0.76 s)
  VQD destructive_swap worst err 2.1e-09, overlap 1.8e-11 over 4 seeds (3.53 s)
  VQD swap_test        worst err 2.1e-09, overlap 1.8e-11 over 4 seeds (2.05 s)
  SSVQE w=[3,2,1] worst err 5.3e-15 over 3 seeds (1.25 s)
  GPU: QSE / NO-QKD / VQD parity worst |d| 8.20e-12
test_excited.py: 154 checks, 0 failures (11.65 s)
test_primitives.py: 146 checks, 0 failures (0.48 s)
test_ansatz.py: 109 checks, 0 failures (0.46 s)
    Start 19: alg_excited_kill_gate
1/1 Test #19: alg_excited_kill_gate ............   Passed    2.05 sec
100% tests passed out of 1
All library #include boundaries and domain-word firewalls verified clean.
2134 files, 2479 links and inputs checked, 1 broken
STEP FAILED (rc 1): python3 -I _tools/links.py
blueprint.md: /Users/odanaci/.gemini/antigravity/brain/6e9004ab-4024-4fd7-9100-a5b01e384916/architecture_loop.png
2134 files, 2479 links and inputs checked, 1 broken
r023b gates rc=1
```
