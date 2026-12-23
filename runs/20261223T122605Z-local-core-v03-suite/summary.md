# Run Summary — `20261223T122605Z-local-core-v03-suite`

- **Target:** `local` (`localhost`)
- **Round:** `r001-phase0-polemos-freeze` · **Commit:** `untracked`
- **Exit Code:** `0` · **Walltime:** `2.764s`
- **Command:** `make clean && make test`

## Output Tail (<= 45 lines)

```text
rm -rf build
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -Iinclude -c core/src/hyq_run.c -o build/hyq_run.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -Iinclude -c core/src/ref_sim.c -o build/ref_sim.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -Iinclude -c core/src/wrappers.c -o build/wrappers.o
ar rcs build/libhyq_core.a build/hyq_run.o build/ref_sim.o build/wrappers.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -Iinclude -dynamiclib core/src/hyq_run.c core/src/ref_sim.c core/src/wrappers.c -lm -o build/libhyq_core.dylib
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
