pass

r023a 02_strike (claude-opus-hitman), code `f3c3e8e`, test harness `88367bb`.

- **Delivered:** `py/hyq/providers/` (translate, manifest, base, ibm_runtime, braket, ionq, iqm) and the upgrades to `_tools/fetch_ibm_cal.py`. Stdlib only; HYQ_ABI 3; no frozen header changed.
- **Kill gates 1–6** in `py/tests/test_providers.py`: 524/0 checks. The 3.12 run with qiskit installed has 522/0, because two "SDK absent" checks are skipped.
- **Fleet:** 5/5 pass on `88367bb`.
  - Air: Python 3.9.6, 3.12.0 and 3.13.4.
  - laptop-01: Python 3.10.12, plus an ASan/UBSan libhyq.
  - laptop-02: Python 3.12, plus an ASan/UBSan libhyq.
- **Other checks:** existing py suites clean; check_boundaries pass; links 0 broken; 12/12 mutants killed.
- **Worst lowering error:** 1.9e-14 (< 1e-12). Physical readout slicing beats naive slicing 513× (1.35e-3 vs 0.691).
- **Deviations D1–D16 and the NOT-tested list:** see strike-report.md §5–§6. There was no real cloud submission and no credentials were used.
