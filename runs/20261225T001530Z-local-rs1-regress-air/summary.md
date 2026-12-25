# Run Summary — `20261225T001530Z-local-rs1-regress-air`

- **Target:** `local` (`localhost`)
- **Round:** `r021a-sim-gpu-cuda-py` · **Commit:** `b96c14f`
- **Exit Code:** `0` · **Walltime:** `35.544s`
- **Command:** `make -s all >/dev/null && make -s test-cal 2>&1 | grep -E 'checks|FAIL' && make -s test-qaoa 2>&1 | grep -E 'checks|FAIL' && make -s test-draw 2>&1 | grep -E 'checks|FAIL' && make -s -C sim test 2>&1 | grep -E 'checks|KILL GATE|FAIL' | tail -3`

## Output Tail (<= 45 lines)

```text
test_cal: 517 checks, 0 failures (9.4 s)
test_cal.py: 67 checks, 0 failures
test_qaoa: 591 checks, 0 failures
test_qaoa.py: 59 checks, 0 failures
test_draw.py: 186 checks, 0 failures
sim checks: 48552, failures: 0
R003 KILL GATE: PASS
```
