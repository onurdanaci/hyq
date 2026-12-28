pass

- r027b re-strike 2 (answers Carbon's re-audit 1 fail, 1 blocker / 1 nit), strike-report.md section 8:
  - NEW-BLOCKER-01: `ParallelMultiQpuBackend` now marks a lane thread-bound as a whole (`_bound_lanes`, re-derived for every request), so a shared-state lane or `serialize=True` never splits between the calling thread and a worker thread.
  - NEW-NIT-01: `max_workers` counts the calling thread, and no pool is created when only the calling thread has work.
  - Regressions: `reaudit_lanes` adds 10 checks. 8 of them fail on the `cd6c7be` `cut.py`, where the shared-Compiler race raises `HYQ_E_BACKEND`.
  - Carbon's reproducers on the fix: `repro_lane_split_race2.py` 10/10 trials clean; `probe_reaudit_r027b.py` 244/0.
- test_cut.py: 357 / 0 without ffsim and 368 / 0 with it, on Air, laptop-02 and laptop-01 (CUDA).
- GCC ASan+UBSan libhyq on laptop-01: 357 / 368 checks, 0 failures, 0 sanitizer reports.
- Zero regressions: all 16 py suites, qising-py, examples (incl. the re-struck r027c workflows) and acceptance (124/0) pass; laptop-01 22/22 steps.
- `check_boundaries.py` and `polemos_py` (91 hold) clean.

Earlier re-strike (re-strike 1, section 7):
- r027b re-strike 1 (answers Carbon's 03_polemos fail, 3 blockers / 5 medium / 3 nits): all 11 findings fixed in `py/hyq/cut.py` and `py/hyq/cut_ffsim.py`, with regressions in the new `gate_audit`. That gate fails 14 checks, plus the SQLite crash, on the audited `3acce0f` files.
- test_cut.py: 347 checks / 0 failures without ffsim and 358 / 0 with it, on Air, laptop-02 and laptop-01.
- Whole suite against a GCC ASan+UBSan libhyq on laptop-01: 347 / 358 checks, 0 failures, 0 sanitizer reports (the BLOCKER-01 over-read and overflow can no longer be reached from Python).
- Zero regressions: all 14 existing py suites, qising-py, examples (incl. the r027c workflows) and acceptance (124/0) pass on all three hosts; laptop-01 GPU suite 83/0.
- `check_boundaries.py` and `polemos_py` (91 hold) clean.
- Scope disclosure (strike-report.md section 7): SQLite-manifest adapters run on the calling thread, so they are crash-free and resume crash-safely but are not concurrent with each other. True concurrency needs `py/hyq/providers/manifest.py` changes, outside this round's writable scope; that is a scope decision for 04_aufhebung.
- Original strike results and disclosures: sections 1-6.
