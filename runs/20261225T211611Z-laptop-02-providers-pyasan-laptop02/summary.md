# Run Summary — `20261225T211611Z-laptop-02-providers-pyasan-laptop02`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r023a-cloud-qpu-providers` · **Commit:** `dcac46b`
- **Exit Code:** `1` · **Walltime:** `13.787s`
- **Command:** `PYASAN_PYTHON=$HOME/.local/share/uv/python/cpython-3.12.16-macos-aarch64-none/bin/python3 sh ~/hyq_work/r023a_pyasan.sh`

## Output Tail (<= 45 lines)

```text
asan-instrumented libhyq: /Users/danac001/hyq_work/r023a_asan/build/libhyq.dylib (Python 3.12.16)
FAIL: stdlib-only import of hyq.providers + fetcher ( a dlopen). Please launch the executable with:
readout: physical slice err 1.347e-03, naive slice err 6.908e-01
test_providers: 524 checks, 1 failures, 0.95 s (python 3.12.16)
exit=1
```
