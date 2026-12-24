pass: r020a Python circuit draw / tap / eval strike (code e74f761). Kill gates K1–K7 hold. Pure Python, zero C/C++ or frozen HYQ_ABI = 3 edits, standard library only at import.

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
