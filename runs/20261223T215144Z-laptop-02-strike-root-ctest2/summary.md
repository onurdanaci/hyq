# Run Summary — `20261223T215144Z-laptop-02-strike-root-ctest2`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r007-alg-rtqkls` · **Commit:** `2878fed`
- **Exit Code:** `0` · **Walltime:** `38.074s`
- **Command:** `export PATH=/opt/homebrew/bin:/opt/homebrew/opt/llvm/bin:$PATH && cd ~/hyq_work/qiskit_scaluq_c && cmake -S . -B build/ct -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ >/dev/null && cmake --build build/ct -j8 2>&1 | grep -E "error|warning: "; cd build/ct && ctest --output-on-failure -j4 -E icm_links_check 2>&1 | grep -E "tests passed|Failed|\*\*\*|rtqkls"`

## Output Tail (<= 45 lines)

```text
Start 9: alg_rtqkls_kill_gate
9/9 Test #9: alg_rtqkls_kill_gate .............   Passed   35.90 sec
100% tests passed out of 9
```
