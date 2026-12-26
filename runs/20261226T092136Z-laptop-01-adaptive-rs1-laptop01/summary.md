# Run Summary — `20261226T092136Z-laptop-01-adaptive-rs1-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r023c-alg-qng-adapt` · **Commit:** `69ed62c`
- **Exit Code:** `0` · **Walltime:** `138.267s`
- **Command:** `export PATH=/usr/local/cuda/bin:$PATH; HYQ_ASAN=1 CMAKE=$HOME/hyq_work/cmkvenv/bin CMAKE_TARGETS='hyq_shared test_adaptive' CTEST_ARGS='-R adaptive' sh ~/hyq_work/r023c_gates.sh python3`

## Output Tail (<= 45 lines)

```text
py_bindings checks: 149, failures: 0
PASS: 264 checks, 0 failures
PASS: 264 checks, 0 failures
PASS: 264 checks, 0 failures
  identity: worst theta_1 |diff| 1.44e-15
  VarQITE: max |E - E_exact| 2.472e-03 (dtau 0.01), 1.234e-03 (0.005)
  QNG vs GD: iterations {'gd': 90, 'qng': 8}, circuit ratio 9.14
  ADAPT: exact <= 4 ops; shadow seeds 1-3 pass; readout-inverse run flags 7
  GPU: QNG / VarQITE / ADAPT parity worst |d| 4.27e-15
test_adaptive.py: 90 checks, 0 failures (8.48 s)
test_excited.py: 154 checks, 0 failures (10.46 s)
test_shadows.py: 157 checks, 0 failures (13.43 s)
test_primitives.py: 146 checks, 0 failures (0.43 s)
    Start 20: alg_adaptive_kill_gate
1/1 Test #20: alg_adaptive_kill_gate ...........   Passed    7.25 sec
100% tests passed out of 1
All library #include boundaries and domain-word firewalls verified clean.
2189 files, 2526 links and inputs checked, 1 broken
links: only Air-absolute targets unresolved on this host:
blueprint.md: /Users/odanaci/.gemini/antigravity/brain/6e9004ab-4024-4fd7-9100-a5b01e384916/architecture_loop.png
r023c gates rc=0
```
