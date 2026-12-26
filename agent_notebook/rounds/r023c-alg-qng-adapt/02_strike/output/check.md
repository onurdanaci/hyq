pass: r023c Re-Strike #1 (code `69ed62c`) fixes all 3 BLOCKER findings, MEDIUM-01 and both NB notes of Carbon FAIL `b990bf1`. All four kill gates hold on Air, laptop-01 and laptop-02.

- **Regressions:** `test_restrike1` in C. Old code gives 13 failures and a UBSan NULL+0 abort.
- **Mutation score:** 24/24 killed.
- **laptop-01:** C 264/0 ×3 (plain, UBSan, ASan+UBSan+LSan); GPU parity 4.27e-15; py 90/0; py on an ASan libhyq 88/0.
- **laptop-02:** C 264/0 ×3 (plain, UBSan, ASan+UBSan); py 88/0; py on an ASan libhyq 88/0 (on `7b3ec3e`).
- **Air:** C 264/0 including Guard Malloc; py 88/0 ×3; ctest 21/21; links clean.
- **Details:** strike-report §8.
