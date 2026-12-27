pass: r024d minor embedding + EXT_PHYSICAL_QPU pipeline + stdlib-only py/qising + D-Wave providers (code f397a2e, harness fixes 07e6eb1).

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
