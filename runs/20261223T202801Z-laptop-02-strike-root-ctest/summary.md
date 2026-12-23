# Run Summary — `20261223T202801Z-laptop-02-strike-root-ctest`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r005-alg-vqls` · **Commit:** `21da162`
- **Exit Code:** `0` · **Walltime:** `8.001s`
- **Command:** `export PATH=/opt/homebrew/bin:/opt/homebrew/opt/llvm/bin:$PATH && cd ~/hyq_work/qiskit_scaluq_c && cmake -S . -B build/cmk005 -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ >/dev/null && cmake --build build/cmk005 -j8 2>&1 | grep -E "error|warning: " ; cd build/cmk005 && ctest --output-on-failure -j4 2>&1 | tail -20`

## Output Tail (<= 45 lines)

```text
runs/CONTEXT.md: _index.md
7 files, 25 links and inputs checked, 1 broken

    Start 5: compile_kill_gate
2/7 Test #3: boundary_firewall ................   Passed    0.09 sec
    Start 6: sim_kill_gate
3/7 Test #1: core_c99_suite ...................   Passed    0.14 sec
    Start 7: opt_kill_gate
4/7 Test #2: core_ctypes_parity ...............   Passed    0.18 sec
5/7 Test #7: opt_kill_gate ....................   Passed    0.14 sec
6/7 Test #6: sim_kill_gate ....................   Passed    0.37 sec
7/7 Test #5: compile_kill_gate ................   Passed    2.03 sec

86% tests passed, 1 tests failed out of 7

Total Test time (real) =   2.12 sec

The following tests FAILED:
	  4 - icm_links_check (Failed)
Errors while running CTest
```
