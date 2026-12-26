pass: r023b Re-Strike #1 (code `c53d8c1`) fixes all 4 BLOCKER and 3 MEDIUM findings of Carbon FAIL `f668370` (NB-01 declined with reason, NB-02 deferred). All four kill gates hold on Air, laptop-01 and laptop-02.

- **Regressions:** `test_restrike1` in C, plus Python checks. Old code gives 22 failures and a UBSan NULL+0 report.
- **Mutation score:** 16/16 killed.
- **laptop-01:** C 144/0 ×3 (plain, UBSan, ASan+UBSan+LSan); GPU parity 8.20e-12; py 156/0; py on an ASan libhyq 155/0.
- **laptop-02:** C 144/0 ×3 (plain, UBSan, ASan+UBSan); py 155/0; py on an ASan libhyq 155/0 (on `7b3ec3e`).
- **Air:** C 144/0, py 155/0 ×3, ctest 21/21, links clean.
- **Details:** strike-report "Re-Strike #1".
