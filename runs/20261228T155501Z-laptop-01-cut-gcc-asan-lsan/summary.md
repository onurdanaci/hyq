# Run Summary — `20261228T155501Z-laptop-01-cut-gcc-asan-lsan`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r027a-alg-cut-forge` · **Commit:** `73dbd4b`
- **Exit Code:** `1` · **Walltime:** `9.153s`
- **Command:** `set -o pipefail; cd ~/hyq_work/qiskit_scaluq_c && gcc --version | head -1 && make -C alg test-cut CC=gcc 2>&1 | grep -E '^(G|test_cut|FAIL|  note)' && ASAN_OPTIONS=detect_leaks=1:abort_on_error=1 make -C alg test-cut-asan CC=gcc 2>&1 | grep -E '^(test_cut|FAIL)|Sanitizer|leak|runtime error'`

## Output Tail (<= 45 lines)

```text
gcc (Ubuntu 11.4.0-1ubuntu1~22.04.5) 11.4.0
```
