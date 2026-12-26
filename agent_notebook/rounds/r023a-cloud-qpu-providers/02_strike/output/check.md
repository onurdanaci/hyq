blocked: r023a Re-Strike #1 (code `c0bc799`) fixes all 5 BLOCKER and 3 MEDIUM findings of Carbon FAIL `4d64c26`. Every gate passes on Air and laptop-01; only the brief's third host, laptop-02, is still to run (unreachable since about 09:25 UTC on 2026-12-26).

- **Regressions:** `test_providers.py` `gate_7`, one section per finding. Old code gives 64 failures; fixed code gives 616–618/0.
- **Mutation score:** 30/30 killed.
- **laptop-01:** 618/0, and 618/0 against an ASan+UBSan libhyq.
- **Air:** py 3.9 / 3.12 / 3.13 all 0 failures; neighbouring suites, boundaries and links clean.
- **Details:** strike-report §8.
- **Next:** this file flips to `pass` when the laptop-02 gates + pyasan legs pass on `c0bc799` or later.
