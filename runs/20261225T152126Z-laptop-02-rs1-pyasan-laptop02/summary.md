# Run Summary — `20261225T152126Z-laptop-02-rs1-pyasan-laptop02`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r022b-ansatz-kernel-library` · **Commit:** `509bccd`
- **Exit Code:** `0` · **Walltime:** `32.6s`
- **Command:** `PYASAN_PYTHON=$HOME/.local/share/uv/python/cpython-3.12.16-macos-aarch64-none/bin/python3 sh ~/hyq_work/r022b_pyasan.sh`

## Output Tail (<= 45 lines)

```text
asan-instrumented libhyq: /Users/danac001/hyq_work/r022b_asan/build/libhyq.dylib (Python 3.12.16)
test_ansatz.py: 105 checks, 0 failures (0.46 s)
  noisy ourense: SUPEROP_2N ZZ 0.9304 (exact 0.9234) XX 0.8381 (exact 0.9181) mitigated ZZ 1.0012 | fold 3 ZZ 0.9495 (exact 0.9161) | TRAJ ZZ 0.8550
test_shadows.py: 151 checks, 0 failures (18.44 s)
  18Q Helstrom on NoiselessSim: 5.905e-02 vs 5.905e-02 (|d| 7.0e-15), 0.625 s, 213 ops
  noisy ourense SUPEROP_2N destructive SWAP: exact 0.731868 | parity(exact dist) |d| 0.0e+00 | COUNTS 20k 0.73190 (0.01 sigma) | AVERAGES 20k 0.01 sigma
test_primitives.py: 141 checks, 0 failures (0.64 s)
py_bindings checks: 149, failures: 0
exit=0
```
