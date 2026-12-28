# r027a run trail — 2026-12-28 (claude-opus-hitman)

Final runs, all on the same overlay (md5-verified on every host before dispatch), `alg/tests/test_cut.c` revision with **859** checks:

| Run | Host / toolchain | Build | Result |
|---|---|---|---|
| `20261228T161113Z-laptop-01-cut-gcc-asan-lsan-final2` | laptop-01, gcc 11.4.0 (x86-64) | `-O2 -Werror` then ASan+UBSan (`detect_leaks=1`, LSan) | 859/859, 859/859, 0 sanitizer reports |
| `20261228T161113Z-laptop-02-cut-clang-asan-final2` | laptop-02, Apple clang 21.0.0 | ASan+UBSan | 859/859 |
| `20261228T161113Z-local-cut-ubsan-gmalloc-final2` | Air, Apple clang 15.0.0 | UBSan + `libgmalloc` (Scribble, GuardEdges) | 859/859 |
| `20261228T160300Z-local-alg-full-regression` | Air | `make -C alg test` (every alg kill gate, cut/forge now linked into ALG_SRC) | all PASS, test_cut 857/857 (library sources identical to final; the later revision only adds 2 test cases) |

Superseded runs (kept for traceability):

- `20261228T155501Z-laptop-01-cut-gcc-asan-lsan` (fail): gcc `-O2 -Werror=alloc-size-larger-than` rejected `calloc(hyq__cu_mul(...))` because the saturating product can reach `SIZE_MAX`. Fixed with the checked `hyq__cu_calloc2`. Two sites that used `hyq__cu_mul(...) + 1` would have wrapped to `calloc(0)` on saturation. Those were a real latent defect, also fixed. Before this run, two earlier records whose `make ... | tail` pipelines masked gcc's `-Wmisleading-indentation` failure as "pass" were deleted as false; every later command runs under `set -o pipefail`.
- `20261228T155645Z-laptop-01-cut-gcc-asan-lsan-v2` (fail, 848/850): the first G5 benchmark (RY / CZ / CZ / RY on qubits 1..6) has a SIGN outcome that depends on rounding. Apple clang stopped at -0.935, gcc ran on to -0.99998. A per-sweep trace showed the two runs within 1e-12 at sweep 0, about 1e-9 at sweep 5, then splitting at a sign-discontinuity stuck point. Resolved by re-selecting the benchmark (see strike report §G5).
- `..._155501Z-laptop-02`, `..._155645Z-laptop-02-v2`, `..._160210Z-*-v3`, `..._160300Z-local-cut-ubsan-gmalloc`: passing runs on earlier test revisions (850 / 851 checks); `20261228T160902Z-*-final` (3 runs): passing on the 857-check revision, before the ROTOSOLVE / compass inner-optimizer cases were added.
