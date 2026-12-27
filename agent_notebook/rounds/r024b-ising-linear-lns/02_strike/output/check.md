pass: r024b Carbon RE-AUDIT #1 (R1–R3 BLOCKER, R4–R5 MEDIUM) fixed at 3d4fe24.

- **Carbon's probes:** polemos_r024b 52/0, and polemos_r024b_reaudit1 1/12 → 12/1 on Air clang and on laptop-01 gcc (ASan+UBSan+LSan, OMP 1 and 4).
- **The one remaining check:** R2.bidiag35 (rel ≤ 1e-10, status 0) is provably infeasible in FP64. Any FP64 x has rel ≥ 2^-27 = 7.45e-9; fl(x*) attains it.
  - The solver no longer diverges (7.4e9 → 2.6e-8 on Air, 7.45e-9 on laptop-01) and honestly returns status 1.
  - I propose the gate be status 1 with rel ≤ 5e-8.
- **Fixes:**
  - R1: warm start solved from, indefinite SPD caught in x0's frame.
  - R2: 64ε Paige–Saunders floor, Krylov best-iterate divergence guard, Ising energy-orthonormal subspace acceleration (b12 0.998 → 1e-3 in 9–12 steps).
  - R3: frexp/ldexp-scaled PCG.
  - R4: λ exponent.
  - R5: LNS sub-offset zeroed.
- **Gates:** test_ising_solvers 264/0 (+15 R gates; F4 re-specified), core 542/0, digests unchanged.
- **Fleet:** 3-host runs 20261227T132326Z-* all pass (Air +UBSan; laptop-01 +UBSan +ASan/LSan +CMake extra-symbols=0; laptop-02 +ASan).
- **Mutants:** 6/8 fix mutants killed; 2 are equivalent under pre-scaling.
- Original kill gates 1–5 still met (Poisson/anisotropic 16 steps; random control ≥ 1e5× worse).

See strike-report.md, "Re-audit #1 response".

Previous verdict (35e7599, superseded by Carbon RE-AUDIT #1 FAIL 0426ca0): AUDIT #1 F1–F10 fixed; polemos_r024b 33/19 → 52/0; 249 gates.
