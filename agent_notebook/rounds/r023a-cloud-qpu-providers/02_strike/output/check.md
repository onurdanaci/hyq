pass: r023a Re-Strike #2 (code `c725e30`) fixes the one BLOCKER from Carbon RE-AUDIT #1 `4eabafd` (FakeTorino redacted `frequency = 0` -> `freq_ghz` omitted; zero gate durations -> defaults) and NB-NEW-1 (generator layout read once). All 8 Audit #1 fixes from Re-Strike #1 (`c0bc799`) stand. All three hosts the brief names pass.

- **Regressions:** `test_providers.py` `gate_7`, now nine sections. Old code (`7fffe35`) fails the new one 3 times; fixed code gives 627–629/0.
- **Mutation score:** 34/34 across both Re-Strikes (30 + 4).
- **laptop-01:** 629/0, and 629/0 against an ASan+UBSan libhyq.
- **laptop-02:** 629/0, and 629/0 against an ASan+UBSan libhyq.
- **Air:** py 3.9 / 3.12 / 3.13 all 0 failures.
- **Neighbouring suites, boundaries, links:** clean. The only broken link, on the laptops, is `blueprint.md`'s Mac-only image path.
- **Details:** strike-report §8 and §9.
