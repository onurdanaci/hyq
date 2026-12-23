# Run Summary — `20261223T222819Z-laptop-02-strike-qkernel-root-ctest`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r009-alg-qkernel` · **Commit:** `4a49bbf`
- **Exit Code:** `0` · **Walltime:** `41.73s`
- **Command:** `export PATH=/opt/homebrew/bin:/opt/homebrew/opt/llvm/bin:$PATH && cd ~/hyq_work/qiskit_scaluq_c && make -C alg test-qkernel-asan CC=clang 2>&1 | grep -E "ERROR|runtime|leak|FAIL|checks|GATE"; cmake -S . -B build/ct -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ >/dev/null && cmake --build build/ct -j8 2>&1 | grep -E "error|warning: "; cd build/ct && ctest --output-on-failure -j4 -E icm_links_check 2>&1 | grep -E "tests passed|Failed|\*\*\*|Test #"`

## Output Tail (<= 45 lines)

```text
qkernel checks: 161, failures: 0
R009 KILL GATE: PASS
 8/11 Test #10: alg_hhl_kill_gate ................   Passed    0.87 sec
 9/11 Test #11: alg_qkernel_kill_gate ............   Passed    0.34 sec
100% tests passed out of 11
```
