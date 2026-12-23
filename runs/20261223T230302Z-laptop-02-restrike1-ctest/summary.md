# Run Summary — `20261223T230302Z-laptop-02-restrike1-ctest`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r009-alg-qkernel` · **Commit:** `7d900ef`
- **Exit Code:** `0` · **Walltime:** `38.95s`
- **Command:** `export PATH=/opt/homebrew/opt/llvm/bin:/opt/homebrew/bin:$PATH && cd ~/hyq_work/qiskit_scaluq_c && cmake -S . -B build/ct -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ >/dev/null && cmake --build build/ct -j8 2>&1 | grep -E 'error|warning' ; cd build/ct && ctest --output-on-failure -j4 -E icm_links_check 2>&1 | tail -6`

## Output Tail (<= 45 lines)

```text
10/11 Test  #7: alg_vqls_kill_gate ...............   Passed    6.50 sec
11/11 Test  #9: alg_rtqkls_kill_gate .............   Passed   36.17 sec

100% tests passed out of 11

Total Test time (real) =  36.19 sec
```
