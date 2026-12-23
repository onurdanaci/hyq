# Run Summary — `20261223T173411Z-laptop-01-strike-test-asan-gcc`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r002-compile-qiskit-spike` · **Commit:** `a12842d`
- **Exit Code:** `2` · **Walltime:** `1.156s`
- **Command:** `make -C compile clean >/dev/null; CC=gcc make -C compile test && CC=gcc make -C compile test-asan`

## Output Tail (<= 45 lines)

```text
make: Entering directory '/home/odanaci/hyq_work/qiskit_scaluq_c/compile'
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include  -c src/hyq_compile.c -o ../build/hyq_compile.o
make: Leaving directory '/home/odanaci/hyq_work/qiskit_scaluq_c/compile'

--- STDERR ---
src/hyq_compile.c: In function ‘emit_native’:
src/hyq_compile.c:928:9: error: this ‘if’ clause does not guard... [-Werror=misleading-indentation]
  928 |         if (grow((void **)&c->o_gate, &cap, need, sizeof(int32_t)) < 0) return HYQ_E_MEMORY; cap = c->cap_ops;
      |         ^~
src/hyq_compile.c:928:94: note: ...this statement, but the latter is misleadingly indented as if it were guarded by the ‘if’
  928 |         if (grow((void **)&c->o_gate, &cap, need, sizeof(int32_t)) < 0) return HYQ_E_MEMORY; cap = c->cap_ops;
      |                                                                                              ^~~
src/hyq_compile.c:929:9: error: this ‘if’ clause does not guard... [-Werror=misleading-indentation]
  929 |         if (grow((void **)&c->o_q0, &cap, need, sizeof(int32_t)) < 0) return HYQ_E_MEMORY; cap = c->cap_ops;
      |         ^~
src/hyq_compile.c:929:92: note: ...this statement, but the latter is misleadingly indented as if it were guarded by the ‘if’
  929 |         if (grow((void **)&c->o_q0, &cap, need, sizeof(int32_t)) < 0) return HYQ_E_MEMORY; cap = c->cap_ops;
      |                                                                                            ^~~
src/hyq_compile.c:930:9: error: this ‘if’ clause does not guard... [-Werror=misleading-indentation]
  930 |         if (grow((void **)&c->o_q1, &cap, need, sizeof(int32_t)) < 0) return HYQ_E_MEMORY; cap = c->cap_ops;
      |         ^~
src/hyq_compile.c:930:92: note: ...this statement, but the latter is misleadingly indented as if it were guarded by the ‘if’
  930 |         if (grow((void **)&c->o_q1, &cap, need, sizeof(int32_t)) < 0) return HYQ_E_MEMORY; cap = c->cap_ops;
      |                                                                                            ^~~
src/hyq_compile.c:931:9: error: this ‘if’ clause does not guard... [-Werror=misleading-indentation]
  931 |         if (grow((void **)&c->o_ab, &cap, need, sizeof(int32_t)) < 0) return HYQ_E_MEMORY; cap = c->cap_ops;
      |         ^~
src/hyq_compile.c:931:92: note: ...this statement, but the latter is misleadingly indented as if it were guarded by the ‘if’
  931 |         if (grow((void **)&c->o_ab, &cap, need, sizeof(int32_t)) < 0) return HYQ_E_MEMORY; cap = c->cap_ops;
      |                                                                                            ^~~
src/hyq_compile.c:932:9: error: this ‘if’ clause does not guard... [-Werror=misleading-indentation]
  932 |         if (grow((void **)&c->o_flags, &cap, need, sizeof(uint32_t)) < 0) return HYQ_E_MEMORY; cap = c->cap_ops;
      |         ^~
src/hyq_compile.c:932:96: note: ...this statement, but the latter is misleadingly indented as if it were guarded by the ‘if’
  932 |         if (grow((void **)&c->o_flags, &cap, need, sizeof(uint32_t)) < 0) return HYQ_E_MEMORY; cap = c->cap_ops;
      |                                                                                                ^~~
cc1: all warnings being treated as errors
make: *** [Makefile:29: ../build/hyq_compile.o] Error 1
```
