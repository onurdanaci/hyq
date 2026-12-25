# Run Summary — `20261225T002921Z-laptop-01-rs1-regress-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r021a-sim-gpu-cuda-py` · **Commit:** `00e3803`
- **Exit Code:** `0` · **Walltime:** `756.102s`
- **Command:** `export PATH=/usr/local/cuda/bin:$PATH CC=gcc CXX=g++; make -s all >/dev/null && make -s test-cal 2>&1 | grep -E 'checks|FAIL' && make -s test-qaoa 2>&1 | grep -E 'checks|FAIL' && make -s test-draw 2>&1 | grep -E 'checks|FAIL' && make -s -C sim test-asan 2>&1 | grep -E 'KILL GATE|FAIL|ERROR|checks' | tail -3`

## Output Tail (<= 45 lines)

```text
test_cal: 517 checks, 0 failures (547.5 s)
test_cal.py: 67 checks, 0 failures
test_qaoa: 591 checks, 0 failures
test_qaoa.py: 59 checks, 0 failures
test_draw.py: 184 checks, 0 failures
sim checks: 48552, failures: 0
R003 KILL GATE: PASS
```
