# Run Summary — `20261226T125453Z-laptop-02-adaptive-rs1-pyasan-laptop02`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r023c-alg-qng-adapt` · **Commit:** `7b3ec3e`
- **Exit Code:** `0` · **Walltime:** `20.764s`
- **Command:** `PYASAN_PYTHON=$HOME/.local/share/uv/python/cpython-3.12.16-macos-aarch64-none/bin/python3 sh ~/hyq_work/r023c_pyasan.sh`

## Output Tail (<= 45 lines)

```text
asan-instrumented libhyq: /Users/danac001/hyq_work/r023c_asan/build/libhyq.dylib (Python 3.12.16)
  identity: worst theta_1 |diff| 1.55e-15
  VarQITE: max |E - E_exact| 2.472e-03 (dtau 0.01), 1.234e-03 (0.005)
  ADAPT: exact <= 4 ops; shadow seeds 1-3 pass; readout-inverse run flags 7
test_adaptive.py: 88 checks, 0 failures (7.61 s)
exit=0
```
