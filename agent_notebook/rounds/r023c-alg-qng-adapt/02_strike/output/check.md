blocked: r023c Re-Strike #1 (code `69ed62c`) fixes all 3 BLOCKER findings, MEDIUM-01 and both NB notes of Carbon FAIL `b990bf1`. Every gate passes on Air and laptop-01; only the laptop-02 ASan+UBSan leg is still to run (unreachable since about 09:25 UTC on 2026-12-26).

- **Regressions:** `test_restrike1` in C. Old code gives 13 failures and a UBSan NULL+0 abort.
- **Mutation score:** 24/24 killed.
- **laptop-01:** C 264/0 ×3 (plain, UBSan, ASan+UBSan+LSan); GPU parity 4.27e-15; py 90/0; py on an ASan libhyq 88/0.
- **Air:** C 264/0 including Guard Malloc; py 88/0 ×3; ctest 21/21; links clean.
- **Details:** strike-report §8.
- **Next:** this file flips to `pass` when laptop-02 passes on `69ed62c` or later.
