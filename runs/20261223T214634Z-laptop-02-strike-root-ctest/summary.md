# Run Summary — `20261223T214634Z-laptop-02-strike-root-ctest`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r007-alg-rtqkls` · **Commit:** `2878fed`
- **Exit Code:** `0` · **Walltime:** `39.088s`
- **Command:** `export PATH=/opt/homebrew/bin:/opt/homebrew/opt/llvm/bin:$PATH && cd ~/hyq_work/qiskit_scaluq_c && cmake -S . -B build/ct -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ >/dev/null && cmake --build build/ct -j8 2>&1 | grep -E "error|warning: "; cd build/ct && ctest --output-on-failure -j4 -E icm_links_check 2>&1 | grep -E "Test #|tests passed|Failed|\*\*\*"`

## Output Tail (<= 45 lines)

```text
1/9 Test #5: sim_kill_gate ....................   Passed    0.25 sec
2/9 Test #2: core_ctypes_parity ...............   Passed    0.08 sec
3/9 Test #6: opt_kill_gate ....................   Passed    0.01 sec
4/9 Test #3: boundary_firewall ................   Passed    0.17 sec
5/9 Test #1: core_c99_suite ...................   Passed    0.01 sec
6/9 Test #4: compile_kill_gate ................   Passed    2.03 sec
7/9 Test #8: alg_vqe_skqd_kill_gate ...........   Passed    2.27 sec
8/9 Test #7: alg_vqls_kill_gate ...............   Passed    6.51 sec
9/9 Test #9: alg_rtqkls_kill_gate .............   Passed   35.93 sec
100% tests passed out of 9
```
