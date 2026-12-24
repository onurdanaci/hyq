> **SUPERSEDED** by the `strike2-*` records of r015 (same day). Reason: passed, but on the pre-fix test file with the 1/3-subsampled 2Q prep set, and the 45-line tail cut off the cal gate lines.

# Run Summary — `20261224T131120Z-local-strike-air-ubsan-gmalloc`

- **Target:** `local` (`localhost`)
- **Round:** `r015-cal-parser-noisy-gates` · **Commit:** `4f22c0f`
- **Exit Code:** `0` · **Walltime:** `134.437s`
- **Command:** `clang --version | head -1 && make -s all && make -s -C cal test && make -s -C cal test-ubsan && DYLD_INSERT_LIBRARIES=/usr/lib/libgmalloc.dylib MallocScribble=1 MallocGuardEdges=1 ./build/cal/ubsan/test_cal $PWD $PWD/build/cal/tmp && make -s test-cal && make -s test && make -s -C sim test && make -s test-py && python3 _tools/check_boundaries.py`

## Output Tail (<= 45 lines)

```text
  noisy <Z_a Z_l> ['0.3078', '-0.2305', '0.3604', '-0.3103']
  contrast a: noiseless 1.000000000000000 | noisy 0.7428 | ZNE(1,3,5) 0.8922
  accuracy vs cluster truth (4 test rows): exact 1.00 | noisy 1.00 | ZNE 1.00 | classical 1-NN control 1.00
  cost noisy analytic : circuits 4, shots 0, 2q 88, flags EXACT, qpu_equivalent False
  cost ZNE analytic   : circuits 12, shots 0, 2q 792, flags EXACT|MITIGATED, qpu_equivalent False
  equal shots 3600/entry: unmitigated a = 0.7458 +- 0.0163 (circuits 4, shots 14400, 2q 88, flags -, qpu_equivalent True)
                          ZNE 3x1200   a = 0.7621 +- 0.0647 (circuits 12, shots 14400, 2q 792, flags MITIGATED, qpu_equivalent True)
re-strike 1: borrow-counted close, length/range validation, gate arity, budget + error-path parity
py_bindings checks: 149, failures: 0
pass

All library #include boundaries and domain-word firewalls verified clean.

--- STDERR ---
GuardMalloc[test_cal-15482]: Allocations will be placed on 16 byte boundaries.
GuardMalloc[test_cal-15482]:  - Some buffer overruns may not be noticed.
GuardMalloc[test_cal-15482]:  - Applications using vector instructions (e.g., SSE) should work.
GuardMalloc[test_cal-15482]: version 064578.81.1
GuardMalloc[test_cal-15482]: Attempting excessively large memory allocation:  134217729 bytes
GuardMalloc[test_cal-15482]: If you really wanted to allocate so much memory, launch your executable with the environment variable MALLOC_ALLOW_LARGE_REQUESTS set to any value to circumvent this check.
GuardMalloc[test_cal-15482]: If you run under the debugger, it will automatically break here.

GuardMalloc[test_cal-15482]: 
GuardMalloc[test_cal-15482]: malloc_size is returning a suspiciously large value:  134217744 bytes
GuardMalloc[test_cal-15482]: If this is expected behavior, launch your executable with the environment variable MALLOC_ALLOW_LARGE_REQUESTS set to any value to circumvent this check.
GuardMalloc[test_cal-15482]: If you run under the debugger, it will automatically break here.

GuardMalloc[test_cal-15482]: 
GuardMalloc[test_cal-15482]: malloc_size is returning a suspiciously large value:  134217744 bytes
GuardMalloc[test_cal-15482]: If this is expected behavior, launch your executable with the environment variable MALLOC_ALLOW_LARGE_REQUESTS set to any value to circumvent this check.
GuardMalloc[test_cal-15482]: If you run under the debugger, it will automatically break here.

GuardMalloc[test_cal-15482]: 
GuardMalloc[test_cal-15482]: malloc_size is returning a suspiciously large value:  134217744 bytes
GuardMalloc[test_cal-15482]: If this is expected behavior, launch your executable with the environment variable MALLOC_ALLOW_LARGE_REQUESTS set to any value to circumvent this check.
GuardMalloc[test_cal-15482]: If you run under the debugger, it will automatically break here.

GuardMalloc[test_cal-15482]: Attempting excessively large memory allocation:  134217730 bytes
GuardMalloc[test_cal-15482]: If you really wanted to allocate so much memory, launch your executable with the environment variable MALLOC_ALLOW_LARGE_REQUESTS set to any value to circumvent this check.
GuardMalloc[test_cal-15482]: If you run under the debugger, it will automatically break here.

GuardMalloc[test_cal-15482]: 
GuardMalloc[test_cal-15482]: malloc_size is returning a suspiciously large value:  134217744 bytes
GuardMalloc[test_cal-15482]: If this is expected behavior, launch your executable with the environment variable MALLOC_ALLOW_LARGE_REQUESTS set to any value to circumvent this check.
GuardMalloc[test_cal-15482]: If you run under the debugger, it will automatically break here.
```
