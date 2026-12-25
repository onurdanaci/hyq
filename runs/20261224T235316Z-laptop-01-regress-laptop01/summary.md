# Run Summary — `20261224T235316Z-laptop-01-regress-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r021a-sim-gpu-cuda-py` · **Commit:** `1e45488`
- **Exit Code:** `0` · **Walltime:** `271.358s`
- **Command:** `export PATH=/usr/local/cuda/bin:$PATH CC=gcc CXX=g++; make -s all >/dev/null && make -s test-cal 2>&1 | grep -E 'checks|PASS|FAIL' ; make -s test-qaoa 2>&1 | grep -E 'checks|PASS|FAIL'; make -s test-draw 2>&1 | grep -E 'checks|PASS|FAIL'; make -s -C sim test-asan 2>&1 | grep -E 'PASS|FAIL|ERROR|checks' | tail -4; echo done`

## Output Tail (<= 45 lines)

```text
test_cal: 517 checks, 0 failures (52.0 s)
test_cal.py: 67 checks, 0 failures
test_qaoa: 591 checks, 0 failures
test_qaoa.py: 59 checks, 0 failures
test_draw.py: 184 checks, 0 failures
sim checks: 48552, failures: 0
R003 KILL GATE: PASS
done
```
