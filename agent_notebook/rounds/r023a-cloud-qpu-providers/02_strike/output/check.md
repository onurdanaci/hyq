pass: r023a Re-Strike #1 (code `c0bc799`) fixes all 5 BLOCKER and 3 MEDIUM findings of Carbon FAIL `4d64c26`. All three hosts the brief names pass: Air, laptop-01 and laptop-02.

- **Regressions:** `test_providers.py` `gate_7`, one section per finding. Old code gives 64 failures; fixed code gives 616–618/0.
- **Mutation score:** 30/30 killed.
- **laptop-01:** 618/0, and 618/0 against an ASan+UBSan libhyq.
- **laptop-02:** 618/0, and 618/0 against an ASan+UBSan libhyq (on `7b3ec3e`).
- **Air:** py 3.9 / 3.12 / 3.13 all 0 failures.
- **Neighbouring suites, boundaries, links:** clean on every host. The only broken link, on the two laptops, is `blueprint.md`'s Mac-only image path.
- **Details:** strike-report §8.
