# Run Summary — `20261223T204834Z-laptop-02-strike-root-ctest`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r006-alg-vqe-skqd` · **Commit:** `5cc1627`
- **Exit Code:** `0` · **Walltime:** `10.787s`
- **Command:** `export PATH=/opt/homebrew/bin:/opt/homebrew/opt/llvm/bin:$PATH && cd ~/hyq_work/qiskit_scaluq_c && cmake -S . -B build/ct -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ >/dev/null && cmake --build build/ct -j8 2>&1 | grep -E "error|warning: "; cd build/ct && ctest --output-on-failure -j4 -E icm_links_check 2>&1 | grep -E "Test #|tests passed|checks|KILL"`

## Output Tail (<= 45 lines)

```text
1/8 Test #3: boundary_firewall ................   Passed    0.08 sec
2/8 Test #2: core_ctypes_parity ...............   Passed    0.16 sec
3/8 Test #1: core_c99_suite ...................   Passed    0.17 sec
4/8 Test #6: opt_kill_gate ....................   Passed    0.19 sec
5/8 Test #5: sim_kill_gate ....................   Passed    0.41 sec
6/8 Test #4: compile_kill_gate ................   Passed    2.18 sec
7/8 Test #8: alg_vqe_skqd_kill_gate ...........   Passed    2.17 sec
8/8 Test #7: alg_vqls_kill_gate ...............   Passed    6.31 sec
100% tests passed out of 8
```
