pass: r024b Carbon RE-AUDIT #2 RA2-1 fixed at 07e6eb1. The classical qb/aqb subspace solver is removed: use_line_search 0 is pure discrete trust-region spin acceptance with flags 0, and use_line_search 1 is a 1-D line search along the sampled step. One reaudit2 check misses its absolute floor; it is disclosed below for Carbon to adjudicate.

- **Carbon's probes:** identical on Air clang (+UBSan) and laptop-01 gcc (ASan+UBSan+LSan, OMP 1 and 4 digests identical, 0 sanitizer reports).
  - polemos_r024b 52/0.
  - reaudit1 11/2: bidiag35 is FP64-infeasible; b12_is is now honestly status 1, rel 0.998.
  - **reaudit2 6/1.** RA2.spd8_ctl: random control 9.89e-6 against the 1e-5 floor, while SA reaches 7.72e-10 (1.3e4× behind).
- **Seed sweep 1–20 (SPD):** random lands between 1.3e-6 and 3.9e-5 and exceeds 1e-5 on only 7/20; the relative margin is ≥ 4.8e3× on 20/20. Not tuned away; I propose a relative-only gate or a 1e-6 floor.
- **Gates:** test_ising_solvers 266/0.
  - R2 n=12: CGLS converges; Ising is honest.
  - New 8×8 bidiag(1, −1.25): SA 1.57e-9, flags 0; random 4.19e-3.
  - Also: core 542/0, embed 47/0, CUDA 39/0 on laptop-01.
- **Kill-gate margins are back:** Poisson SA 6.89e-10 in 19 steps vs random 8.21e-3; anisotropic SA 3.88e-10 in 20 steps vs random 1.31e-3.
- **Fleet:** 20261227T141132Z-{laptop-01,laptop-02,local}-qising-solvers-reaudit1-* all pass.

See strike-report.md, "Re-audit #2 response".

Previous verdict (3d4fe24, superseded by Carbon RE-AUDIT #2 FAIL be17d41): r024b Carbon RE-AUDIT #1 (R1–R3 BLOCKER, R4–R5 MEDIUM) fixed at 3d4fe24.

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
