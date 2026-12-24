pass: r020a re-strike #1 (code 423cfcd) answers the 03_polemos FAIL on e74f761.

- **BLOCKER-01:** CircuitTap borrows (inner, compiler), refuses a closed compiler, and compiles captured items eagerly, so .native survives closing the compiler and the tap.
- **BLOCKER-02:** finite theta (E_ARG) plus a bound-angle overflow guard (E_NUMERIC, Trap #48) on eval_* / compile_snapshot / to_qasm3.
- **MEDIUM-01:** PythonQpuBackend and the tap keep a HyqError's own status.
- **MEDIUM-02:** native 1Q decoding by gate type, plus CSR guards.
- **MEDIUM-03:** hyq.draw is the callable submodule.
- **NON-BLOCKING-01..03:** done.
- **Tests:** test_draw 186/0 on the Air, 184/0 on laptop-01 and laptop-02 (no matplotlib there). The old code fails 20 of the new checks, at least one per finding. test-py 149/0, test-cal 517/0 + 67/0, test-qaoa 591/0 + 59/0, boundaries clean on all three hosts.
- **Runs and links:** runs/20261224T195228Z-*-restrike1-*. links.py: 0 broken on the Air; on the laptops only the out-of-scope blueprint.md link (D-10).
- **Details:** strike-report.md section 5.

Original strike verdict (e74f761), kept for the record:

r020a Python circuit draw / tap / eval strike (code e74f761). Kill gates K1–K7 hold. Pure Python, zero C/C++ or frozen HYQ_ABI = 3 edits, standard library only at import.

- **K1:** all 18 gates render in text, SVG and mpl.
- **K2:** text, SVG, the tap and compile work with matplotlib blocked.
- **K3:** NativeSnapshot is unchanged across 24 recompiles and Compiler close.
- **K4:** two-pass QASM3 export plus the theta checks.
- **K5:** CircuitTap is transparent on VQE, QAOA, SKQD, HHL and QKernel × 3 sample modes × hyq_run and the Python loop, inside and outside ZNE; peek_circuits works.
- **K6:** eval_* agree < 1e-13 in exact mode and replay position-0 items at 0.0 in shot mode.
- **K7:** test_draw 150/0 on the Air (148/0 on the laptops, which have no matplotlib), test-py 149/0, test-cal 517/0 + 67/0, test-qaoa 591/0 + 59/0, boundaries clean, on the Air, laptop-01 and laptop-02.
  - Run records: runs/20261224T192740Z-local-strike-air and runs/20261224T192903Z-laptop-0{1,2}-*-r2.
  - links.py: 0 broken on the Air. On the laptops the only broken link is blueprint.md's Air-only absolute path, which is outside this round's scope (D-10).

Report: [strike-report.md](strike-report.md)
