pass

- r027a strike v2: fixes all of Carbon's 03_polemos findings (BLOCKER-01..03, MEDIUM-01..03, NIT-01..03); see strike-report.md section 8.
- `include/hyq/cut.h` unchanged (22 exports, 7 LP64 structs); `HYQ_ABI = 3` untouched.
- test_cut: 887/887 on laptop-01 gcc 11.4 -O2 + ASan/UBSan/LSan (0 leaks), laptop-02 Apple clang 21 ASan, and Air UBSan + GuardMalloc.
- The new audit regression block fails 17 checks on the audited 6e498d4 sources and 0 after the fixes.
- Full `make -C alg test` on Air: every suite 0 failures, kill gates R005–R009 PASS.
- Disclosed: the E_UNSUPPORTED behaviour changes, PSD shot-mode boundary (-1) on structural zeros, step-0 bits unchanged, huge-but-finite θ still legal.
