> **SUPERSEDED** by the `strike2-*` records of r015 (same day). Reason: GCC 11 -Werror rejected two test-only warnings in cal/tests/test_cal.c (always-false `body->id < 0`; `*` in boolean context inside the SAME macro). Fixed; the cal sources compiled clean.

# Run Summary — `20261224T131112Z-laptop-01-strike-gcc-omp-asan-lsan`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r015-cal-parser-noisy-gates` · **Commit:** `4f22c0f`
- **Exit Code:** `2` · **Walltime:** `9.32s`
- **Command:** `cd ~/hyq_work/qiskit_scaluq_c && gcc --version | head -1 && make -s all && make -s -C cal test && make -s -C cal test-asan && make -s -C cal test-ubsan && PYTHONPATH=py HYQ_LIB=$PWD/build/libhyq.so python3 py/tests/test_cal.py && make -s test && make -s -C sim test && make -s test-py && python3 _tools/check_boundaries.py`

## Output Tail (<= 45 lines)

```text
gcc (Ubuntu 11.4.0-1ubuntu1~22.04.5) 11.4.0

--- STDERR ---
tests/test_cal.c: In function ‘ns_cb’:
tests/test_cal.c:372:27: error: comparison of unsigned expression in ‘< 0’ is always false [-Werror=type-limits]
  372 |     if (!body || body->id < 0 || body->id >= (uint64_t)s->n) return HYQ_E_ARG;
      |                           ^
tests/test_cal.c: In function ‘same_bundle’:
tests/test_cal.c:792:88: error: ‘*’ in boolean context, suggest ‘&&’ instead [-Werror=int-in-bool-context]
  792 |     SAME(x->ro_u, y->ro_u, nq); SAME(x->ro_d, y->ro_d, nq); SAME(x->pairs, y->pairs, 2 * np); SAME(x->t2, y->t2, np);
      |                                                                                        ^
tests/test_cal.c:790:28: note: in definition of macro ‘SAME’
  790 | #define SAME(p, q, n) if ((n) && ((p) == NULL || (q) == NULL || memcmp((p), (q), (n) * sizeof(*(p))))) return 0
      |                            ^
tests/test_cal.c:793:39: error: ‘*’ in boolean context, suggest ‘&&’ instead [-Werror=int-in-bool-context]
  793 |     SAME(x->gst_ptm1, y->gst_ptm1, 16 * nq); SAME(x->gst_ptm2, y->gst_ptm2, 256 * np);
      |                                       ^
tests/test_cal.c:790:28: note: in definition of macro ‘SAME’
  790 | #define SAME(p, q, n) if ((n) && ((p) == NULL || (q) == NULL || memcmp((p), (q), (n) * sizeof(*(p))))) return 0
      |                            ^
tests/test_cal.c:793:81: error: ‘*’ in boolean context, suggest ‘&&’ instead [-Werror=int-in-bool-context]
  793 |     SAME(x->gst_ptm1, y->gst_ptm1, 16 * nq); SAME(x->gst_ptm2, y->gst_ptm2, 256 * np);
      |                                                                                 ^
tests/test_cal.c:790:28: note: in definition of macro ‘SAME’
  790 | #define SAME(p, q, n) if ((n) && ((p) == NULL || (q) == NULL || memcmp((p), (q), (n) * sizeof(*(p))))) return 0
      |                            ^
cc1: all warnings being treated as errors
make: *** [Makefile:35: ../build/cal/rel/test_cal] Error 1
```
