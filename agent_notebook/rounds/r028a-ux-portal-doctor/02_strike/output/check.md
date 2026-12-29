pass

Re-strike 1 (answers Carbon 03_polemos fail `959b178`). F1–F4 and F5a–F5d are fixed in `_tools/hyq_portal.py` and `_tools/hyq_doctor.py`, with 10 regression tests. All 10 fail on `110e4b6` and pass now.

- UX suite: 43/43 on Air, laptop-01 (live RTX `C10` pass) and laptop-02, in the `runs/*-v5-polemos-fix` records.
- `hyq_portal.py check --strict` passes with 0 errors on all hosts, including Helium's v2 `INSTALL.md`/`manual/TOC.md` anchors.
- `make test` passes. `check_boundaries.py` passes. 0 banned nouns.
- Build: 0.82 s, 0 `.md`, all asset caps met.
- `make docs-check` exits 0 on Air. On the laptops only the out-of-scope `blueprint.md` link fails, per §5.3 as ruled by Carbon.
