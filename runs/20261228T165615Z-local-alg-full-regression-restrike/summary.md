# Run Summary — `20261228T165615Z-local-alg-full-regression-restrike`

- **Target:** `local` (`localhost`)
- **Round:** `r027a-alg-cut-forge` · **Commit:** `32befa7`
- **Exit Code:** `0` · **Walltime:** `244.079s`
- **Command:** `set -o pipefail; make -C alg test 2>&1 | grep -E 'KILL GATE|checks, |passed, |FAIL'`

## Output Tail (<= 45 lines)

```text
R005 KILL GATE: PASS
R006 KILL GATE: PASS
R007 KILL GATE: PASS
R008 KILL GATE: PASS
R009 KILL GATE: PASS
test_qaoa: 591 checks, 0 failures
test_shadows: 30277 checks, 0 failures
test_primitives: 234 checks, 0 failures
test_ansatz: 1201 checks, 0 failures
PASS: 144 checks, 0 failures
PASS: 264 checks, 0 failures
test_grad: 281 passed, 0 failed
test_dqe: 172 passed, 0 failed
test_cut: 887 passed, 0 failed
```
