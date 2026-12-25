# Run Summary — `20261225T222413Z-local-excited-make-ctest-air`

- **Target:** `local` (`localhost`)
- **Round:** `r023b-alg-qse-vqd` · **Commit:** `a84380e`
- **Exit Code:** `0` · **Walltime:** `106.322s`
- **Command:** `make -s test 2>&1 | tail -4 && B=/private/tmp/claude-501/s/305095304063/scratchpad/cmk2 && rm -rf $B && /private/tmp/claude-501/s/305095304063/scratchpad/cmkvenv/bin/cmake -S . -B $B -DCMAKE_BUILD_TYPE=Release >/dev/null && /private/tmp/claude-501/s/305095304063/scratchpad/cmkvenv/bin/cmake --build $B -j8 >/dev/null && cd $B && /private/tmp/claude-501/s/305095304063/scratchpad/cmkvenv/bin/ctest 2>&1 | grep -E 'excited|tests passed|Failed' && nm -gU libhyq.dylib | grep -cE 'hyq_(qse|noqkd|vqd|ssvqe|gevp)_' `

## Output Tail (<= 45 lines)

```text
ctypes parity: BITWISE EQUAL across all 8 steps (2048 shots/step).
pass

All library #include boundaries and domain-word firewalls verified clean.
      Start 19: alg_excited_kill_gate
19/20 Test #19: alg_excited_kill_gate ............   Passed    1.55 sec
100% tests passed out of 20
11
```
