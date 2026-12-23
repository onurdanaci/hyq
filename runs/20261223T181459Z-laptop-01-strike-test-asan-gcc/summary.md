# Run Summary — `20261223T181459Z-laptop-01-strike-test-asan-gcc`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r004-opt-spsa-gn` · **Commit:** `f103022`
- **Exit Code:** `2` · **Walltime:** `0.631s`
- **Command:** `cd ~/hyq_work/qiskit_scaluq_c && gcc --version | head -1 && make -C opt clean && CC=gcc make -C opt test && CC=gcc make -C opt test-asan && CC=gcc make -C opt test-ubsan`

## Output Tail (<= 45 lines)

```text
gcc (Ubuntu 11.4.0-1ubuntu1~22.04.3) 11.4.0
make: Entering directory '/home/odanaci/hyq_work/qiskit_scaluq_c/opt'
rm -rf build
make: Leaving directory '/home/odanaci/hyq_work/qiskit_scaluq_c/opt'
make: Entering directory '/home/odanaci/hyq_work/qiskit_scaluq_c/opt'
gcc -O2 -std=c99 -pedantic -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes -I../include -c src/hyq_opt.c -o build/hyq_opt.o
ar rcs build/libhyq_opt.a build/hyq_opt.o
gcc -O2 -std=c99 -pedantic -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes -I../include tests/test_opt.c build/libhyq_opt.a -lm -o build/test_opt
make: Leaving directory '/home/odanaci/hyq_work/qiskit_scaluq_c/opt'

--- STDERR ---
tests/test_opt.c: In function ‘gn_case’:
tests/test_opt.c:106:21: error: this ‘for’ clause does not guard... [-Werror=misleading-indentation]
  106 |                     for (k2 = 0; k2 < n; ++k2) acc_add_prod(&a, J[i * n + k2], s[k2]); e[i] = acc_val(&a); }
      |                     ^~~
tests/test_opt.c:106:88: note: ...this statement, but the latter is misleadingly indented as if it were guarded by the ‘for’
  106 |                     for (k2 = 0; k2 < n; ++k2) acc_add_prod(&a, J[i * n + k2], s[k2]); e[i] = acc_val(&a); }
      |                                                                                        ^
cc1: all warnings being treated as errors
make: *** [Makefile:28: build/test_opt] Error 1
```
