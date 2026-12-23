# Run Summary — `20261223T202841Z-laptop-02-strike-ctest-scratchfix`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r005-alg-vqls` · **Commit:** `21da162`
- **Exit Code:** `0` · **Walltime:** `10.588s`
- **Command:** `export PATH=/opt/homebrew/bin:/opt/homebrew/opt/llvm/bin:$PATH && rm -rf ~/hyq_work/ctfix && mkdir -p ~/hyq_work/ctfix && cd ~/hyq_work/qiskit_scaluq_c && tar cf - CMakeLists.txt include core compile sim opt alg | tar xf - -C ~/hyq_work/ctfix && cd ~/hyq_work/ctfix && printf "enable_testing()\n" | cat - alg/CMakeLists.txt > alg/CMakeLists.fix && mv alg/CMakeLists.fix alg/CMakeLists.txt && echo "scratch copy: enable_testing() prepended to alg/CMakeLists.txt" && cmake -S . -B b -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ >/dev/null && cmake --build b -j8 2>&1 | grep -E "error|warning: "; cd b && ctest --output-on-failure -j4 -E icm_links_check 2>&1 | grep -E "Test #|tests passed|vqls checks|KILL"`

## Output Tail (<= 45 lines)

```text
scratch copy: enable_testing() prepended to alg/CMakeLists.txt
1/7 Test #3: boundary_firewall ................***Failed    0.02 sec
2/7 Test #2: core_ctypes_parity ...............   Passed    0.06 sec
3/7 Test #1: core_c99_suite ...................   Passed    0.16 sec
4/7 Test #6: opt_kill_gate ....................   Passed    0.14 sec
5/7 Test #5: sim_kill_gate ....................   Passed    0.39 sec
6/7 Test #4: compile_kill_gate ................   Passed    2.09 sec
7/7 Test #7: alg_vqls_kill_gate ...............   Passed    6.17 sec
86% tests passed, 1 tests failed out of 7
```
