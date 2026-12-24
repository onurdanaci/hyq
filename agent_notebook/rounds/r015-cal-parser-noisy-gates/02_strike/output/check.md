pass: r015 re-strike #1. All 3 BLOCKERs and 3 MEDIUMs from [03_polemos on 060e6e5](../../03_polemos/output/audit.md) are fixed, and NON-BLOCKING-01 is partly adopted. Every gate holds on laptop-01 (GCC 11.4 ASan+UBSan+LSan), laptop-02 (Apple clang 21 ASan+UBSan) and the Air (UBSan + gmalloc). Run records: runs/20261224T141738Z-laptop-0{1,2}-restrike1-* and runs/20261224T141742Z-local-restrike1-air-ubsan-gmalloc.

- **Fixes:**
  - BLOCKER-01: `jint` is limited to |x| ≤ 2^53 and casts only after that check.
  - BLOCKER-02: `ferror` and `fclose` are sequenced.
  - BLOCKER-03: eps must be in [0, 1), matching compile and load.
  - MEDIUM-01: O(log f) folds, cap raised to INT32_MAX.
  - MEDIUM-02: Heron rzz/rx/0Q/3Q entries and the CSV ': ' / Hz / kHz / ms / s / µs cases.
  - MEDIUM-03: Python `twirled` is passed unconverted to check_int; `nfolds=` raises TypeError.
  - NON-BLOCKING-01: has_eps is checked on load. The CPTP-at-load check was measured and declined, with the reasons in strike-report §6.
- **Regression tests:** 43 new checks in test_cal.c (now 517) and 13 in test_cal.py (now 67). Compiled against the 060e6e5 sources they fail 10 checks, and UBSan reproduces the BLOCKER-01 cast at cal_parse.c:285.
- **Gates:**
  - test_cal: 517/0 in every build.
  - test_cal.py: 67/0.
  - sim 48552/0, test-py 149/0, and `make test` passes.
  - Table parity 5.33e-15; DIRECT_PTM plug-in 8.55e-15.
  - Large-fold G^f vs plain product: 8.9e-15 or less.
  - 133Q load: 14.2–21.4 ms against the 50 ms budget.
  - Boundaries check passes.
- **Frozen surfaces:** zero diff to frozen headers and to the existing core/compile/sim/opt/alg sources.
- **links.py:** 0 broken.
- **Still open:** F-1, a pre-existing sim pair_index defect (sim is frozen for r015), and D-1, the metadata block. Both are unchanged.

Report: [strike-report.md](strike-report.md) §6
