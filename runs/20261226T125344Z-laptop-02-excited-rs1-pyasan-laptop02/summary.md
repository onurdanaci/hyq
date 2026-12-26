# Run Summary — `20261226T125344Z-laptop-02-excited-rs1-pyasan-laptop02`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r023b-alg-qse-vqd` · **Commit:** `7b3ec3e`
- **Exit Code:** `0` · **Walltime:** `21.705s`
- **Command:** `PYASAN_PYTHON=$HOME/.local/share/uv/python/cpython-3.12.16-macos-aarch64-none/bin/python3 sh ~/hyq_work/r023b_pyasan.sh`

## Output Tail (<= 45 lines)

```text
asan-instrumented libhyq: /Users/danac001/hyq_work/r023b_asan/build/libhyq.dylib (Python 3.12.16)
  VQD adjoint          worst err 4.6e-10, overlap 5.3e-12 over 4 seeds (0.76 s)
  VQD destructive_swap worst err 4.6e-10, overlap 5.3e-12 over 4 seeds (2.88 s)
  VQD swap_test        worst err 4.6e-10, overlap 5.3e-12 over 4 seeds (1.86 s)
  SSVQE w=[3,2,1] worst err 4.3e-15 over 3 seeds (1.15 s)
test_excited.py: 155 checks, 0 failures (8.65 s)
exit=0
```
