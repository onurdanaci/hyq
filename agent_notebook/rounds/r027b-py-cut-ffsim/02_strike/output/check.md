pass

- r027b re-strike 1 (answers Carbon's 03_polemos fail, 3 blockers / 5 medium / 3 nits): all 11 findings fixed in `py/hyq/cut.py` and `py/hyq/cut_ffsim.py`, with regressions in the new `gate_audit`. That gate fails 14 checks, plus the SQLite crash, on the audited `3acce0f` files.
- test_cut.py: 347 checks / 0 failures without ffsim and 358 / 0 with it, on Air, laptop-02 and laptop-01.
- Whole suite against a GCC ASan+UBSan libhyq on laptop-01: 347 / 358 checks, 0 failures, 0 sanitizer reports (the BLOCKER-01 over-read and overflow can no longer be reached from Python).
- Zero regressions: all 14 existing py suites, qising-py, examples (incl. the r027c workflows) and acceptance (124/0) pass on all three hosts; laptop-01 GPU suite 83/0.
- `check_boundaries.py` and `polemos_py` (91 hold) clean.
- Scope disclosure (strike-report.md section 7): SQLite-manifest adapters run on the calling thread, so they are crash-free and resume crash-safely but are not concurrent with each other. True concurrency needs `py/hyq/providers/manifest.py` changes, outside this round's writable scope; that is a scope decision for 04_aufhebung.
- Original strike results and disclosures: sections 1-6.
