pass

- `alg/tests/test_cut.c` 859/859 on gcc 11.4 -O2 + ASan/UBSan/LSan (laptop-01), Apple clang 21 ASan/UBSan (laptop-02), Apple clang 15 UBSan + Guard Malloc (Air); 0 sanitizer reports, 0 leaks.
- Kill gates G1, G2, G2', G3.1-G3.3, G4.1-G4.3, G5, G8 meet the brief's tolerances (worst exact parity 6.7e-16 vs <= 1e-12; scale invariance 3.1e-15 vs <= 1e-11; G3.2 |dE| <= 8.5e-14 vs <= 1e-8).
- `python3 _tools/check_boundaries.py` pass; `python3 -I _tools/links.py` pass; 0 banned domain nouns; full `make -C alg test` regression green; `HYQ_ABI = 3` untouched; 22 exports verified in `libhyq`.
- Disclosed in strike-report.md section 3-4: the G5 "SIGN fixed-point bias" interpretation did not reproduce (the 10-sweep SIGN gap is a convergence lag); COBYLA inner kind = compass search; controlled-RZZ costs 2 rotations, not 1; private `alg/src/cut_internal.h` outside the listed scope.
