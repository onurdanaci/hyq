# Run Summary — `20261223T154552Z-laptop-01-reaudit2-test-asan-ubuntu-gcc11`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r001-phase0-polemos-freeze` · **Commit:** `cb37d4b`
- **Exit Code:** `0` · **Walltime:** `3.486s`
- **Command:** `make clean && make CC=gcc CXX=g++ test-asan`

## Output Tail (<= 45 lines)

```text
rm -rf build
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -Iinclude -fPIC -c core/src/hyq_run.c -o build/hyq_run.o
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -Iinclude -fPIC -c core/src/ref_sim.c -o build/ref_sim.o
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -Iinclude -fPIC -c core/src/wrappers.c -o build/wrappers.o
ar rcs build/libhyq_core.a build/hyq_run.o build/ref_sim.o build/wrappers.o
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -Iinclude -fPIC -shared -fPIC core/src/hyq_run.c core/src/ref_sim.c core/src/wrappers.c -lm -o build/libhyq_core.so
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -Iinclude core/src/hyq_run.c core/src/ref_sim.c core/src/wrappers.c core/tests/test_core.c -lm -o build/test_core_asan
MallocNanoZone=0 ./build/test_core_asan
libhyq_core: ALL PHASE-0 C99 ACCEPTANCE TESTS PASSED.
python3 core/tests/test_ctypes_parity.py build/libhyq_core.so
ctypes parity: BITWISE EQUAL across all 8 steps (2048 shots/step).
python3 _tools/check_boundaries.py
pass

All library #include boundaries and domain-word firewalls verified clean.
```
