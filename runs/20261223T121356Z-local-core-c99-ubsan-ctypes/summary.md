# Run Summary — `20261223T121356Z-local-core-c99-ubsan-ctypes`

- **Target:** `local` (`localhost`)
- **Round:** `r001-phase0-polemos-freeze` · **Commit:** `untracked`
- **Exit Code:** `0` · **Walltime:** `2.054s`
- **Command:** `make test`

## Output Tail (<= 45 lines)

```text
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -Iinclude core/src/hyq_run.c core/src/ref_sim.c core/src/wrappers.c core/tests/test_core.c -lm -o build/test_core
cc -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=undefined -Iinclude core/src/hyq_run.c core/src/ref_sim.c core/src/wrappers.c core/tests/test_core.c -lm -o build/test_core_ubsan
./build/test_core
libhyq_core: ALL PHASE-0 C99 ACCEPTANCE TESTS PASSED.
./build/test_core_ubsan
libhyq_core: ALL PHASE-0 C99 ACCEPTANCE TESTS PASSED.
python3 core/tests/test_ctypes_parity.py build/libhyq_core.dylib
ctypes parity: BITWISE EQUAL across all 8 steps (2048 shots/step).
python3 _tools/check_boundaries.py
pass

All library #include boundaries and domain-word firewalls verified clean.
```
