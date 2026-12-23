pass

Re-audit #2 against cb37d4b: R1 (post-run budget guard) and R2 (HYQ_ABI = 3) verified. All H1-H3, C1-C13 and R1-R2 closed.
33 hold / 0 broken on 4 machines: MacBook Air clang 15 (UBSan + Guard Malloc), Linux laptop gcc 11.4 ASan, MacBook Pro clang 21 ASan, alice3 GCC 14.3 ASan. Strike suite (make test / test-asan) passes on all 4.
Recommendation: freeze include/hyq/*.h at HYQ_ABI = 3 (owner confirmation required at 04_aufhebung). Non-blocking advisories A1-A3 in audit.md.
