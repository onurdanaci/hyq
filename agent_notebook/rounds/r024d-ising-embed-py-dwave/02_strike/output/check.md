pass: r024d Carbon RE-AUDIT #1 (RA1-1–RA1-3 MEDIUM, RA1-NB1 NB) fixed at bf8af88; RA-6 was already fixed at b5b2fd9.

- **Fixes:**
  - Exact (mantissa, exponent) autoscale factor: no +Inf on 1e308-wide ranges, and an exact-identity factor is not flagged.
  - Per-spin tie-break exponent window.
  - scipy.sparse index and data buffers are range-checked before any cast, and bool dtypes are rejected.
  - indptr monotonicity is checked without int64 overflow.
  - Schedule points are converted strictly.
- **Carbon's probes:** polemos_r024d.c 19/19, polemos_r024d.py 20/20, ra1_extra.c 1/1.
  - ra1_extra.py is 6/6 on laptop-01 (ASan+UBSan+LSan, scipy 1.10).
  - On Air (+UBSan, scipy 1.14) it is 5/6. RA1-1b2 fails there because scipy ≥ 1.13 itself casts the assigned `coo.col` to int32 before qising is called. strike-report.md shows this reproduced without qising.
  - The in-suite duck-typed int64-COO gate covers the qising check on every host.
- **Gates:** embed 61/0 (+5); test_qising 99/0 with numpy and 78/0 without (+9 / +4); core 542/0, solvers 266/0, cuda 11/0 stub.
- **Fleet:** 20261227T154258Z-laptop-01-qising-embed-py-laptop01, 20261227T154300Z-laptop-02-qising-embed-py-laptop02 and 20261227T154302Z-local-qising-embed-py-air all pass.

See strike-report.md, "Re-audit #1 response".

Previous verdict (Audit #1 response; superseded by Carbon RE-AUDIT #1 FAIL 7adcb61):
pass: r024d Carbon AUDIT #1 (RA-1..RA-3 BLOCKER, RA-4..RA-5 MEDIUM, RA-6 NB) fixed: RA-1..RA-5 at f819a6b, RA-6 at b5b2fd9.

- **Carbon's probes:** polemos_r024d.c 10/9 → 19/19, and polemos_r024d.py 2/18 → 20/20.
  - Air: +UBSan; py jaxqml 3.12.0.
  - laptop-01: ASan+UBSan+LSan at OMP 1 and 4; py scqt_again 3.10.14 with ASan+UBSan preloaded.
- **Fixes:**
  - Validated CSR buffers, a full analysed-pattern check and a CSR-tuple gate.
  - Power-of-two pre-normalized autoscale, with a scaled UTC 2-norm, range clamp and windowed tie-break field.
  - Strict int/float/spin conversion: no wrap, no bool/float coercion.
  - Shape-preserving COO and single-pass iterables.
  - A shared hardware-graph validator; the EXT callback is checked before presolve; LNS options are validated up front.
  - Non-negative provider qubit IDs; set_physical_qpu is refused during a running call; BaseException is re-raised as itself.
  - The registered graph is indexed once.
- **Gates:** embed 56/0 (+9); test_qising 74/0 without numpy and 90/0 with it (+29 / +35); core 542/0, solvers 266/0, cuda 11/0 stub and 53/0 sm_86. The new Python gates fail on 84a72de.
- **Fleet:** 20261227T153032Z-laptop-01-qising-embed-py-laptop01, 20261227T153034Z-laptop-02-qising-embed-py-laptop02 and 20261227T153036Z-local-qising-embed-py-air all pass.

See strike-report.md, "Audit #1 response".

Previous verdict (84a72de, superseded by Carbon AUDIT #1 FAIL 7d98ed9): r024d minor embedding + EXT_PHYSICAL_QPU pipeline + stdlib-only py/qising + D-Wave providers (code f397a2e, harness fixes 07e6eb1).

- **Kill gates 1–5 met on Air, laptop-01 and laptop-02:**
  - CMR on Zephyr(3) with 2% defects: K12 uses 31 qubits (max chain 6); 3-regular N=24 uses 28 (max chain 2). Results are deterministic and identical on all three hosts.
  - Embedding cache: embed_calls 1 over a 15-step Ax=b (15 hits) and 20 LNS rounds (19 hits).
  - E_EMBED on infeasible inputs, with weights saturated at 1e150 and no NaN.
  - Mock pipeline on Zephyr [-2, 1]: minimum energy equals the exact logical ground state; forced chain_break_fraction > 0.2 with exact energies.
  - Callback exceptions surface as QisingCallbackError, never QISING_OK. GIL is released: max watchdog gap 0.6–0.8 ms during a 0.4–0.7 s C call.
  - numpy/scipy zero-copy path matches the fallback bitwise. The stdlib-only probe passes with non-stdlib packages blocked, and all 4 lazy SDK hints are verified.
- **Suites:** core 542/0, solvers 266/0, embed 47/0, cuda 7/0 (stub) and 39/0 (sm_86).
  - Python: py3.9 44/0, py3.12 and 3.13 45/0 (no numpy, 1 skip), Air numpy venv 55/0, laptop-01 py3.10 55/0.
  - py-ASan: laptop-01 55/0, laptop-02 45/0.
  - Sanitizers: UBSan, ASan+LSan and compute-sanitizer memcheck all clean.
  - Static checks: 43 exports, all qising_*; header-check clean; check_boundaries pass; links 0 broken.
- **Fleet:** 20261227T142904Z-local-qising-embed-py-air, 20261227T142902Z-laptop-02-qising-embed-py-laptop02 and 20261227T143533Z-laptop-01-qising-embed-py-laptop01 pass.
  - Earlier failed records (140058Z, 140100Z, 142900Z) were test-harness or dispatch-script issues. They are fixed and explained in strike-report.md.
- **Not tested:** real D-Wave/Leap hardware; a Zephyr cross-check against dwave-networkx; dwave-cloud-client; a CPU_SQA_PIMC mock backend. See strike-report.md.
