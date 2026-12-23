# Run Summary — `20261223T220504Z-laptop-02-strike-hhl-root-ctest`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r008-alg-hhl` · **Commit:** `615694f`
- **Exit Code:** `0` · **Walltime:** `37.578s`
- **Command:** `export PATH=/opt/homebrew/bin:/opt/homebrew/opt/llvm/bin:$PATH && cd ~/hyq_work/qiskit_scaluq_c && cmake -S . -B build/ct -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ >/dev/null && cmake --build build/ct -j8 2>&1 | grep -E "error|warning: "; cd build/ct && ctest --output-on-failure -j4 -E icm_links_check 2>&1 | grep -E "tests passed|Failed|\*\*\*|hhl|Test #"`

## Output Tail (<= 45 lines)

```text
Start 10: alg_hhl_kill_gate
 8/10 Test #10: alg_hhl_kill_gate ................   Passed    0.85 sec
100% tests passed out of 10
```
