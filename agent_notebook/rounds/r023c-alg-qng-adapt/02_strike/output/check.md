pass: all four r023c kill gates hold. The last open leg, laptop-02 macOS ASan+UBSan, ran on 2026-12-26 at 79bea4c; r023c code is unchanged since 406959c.

- **Gate 1:** metric and gradient match the exact-tangent oracle to ≤ 2.0e-15 (required < 1e-11). The one-step QNG identity holds to < 1e-10. g00(RZ|0>) = 0.
- **Gate 2:**
  - VarQITE infidelity vs exact e^{-tau H} is 4.1e-6 (required < 1e-3); energy error is O(dtau), ratio 2.00 (D1), and the trajectory is monotone.
  - QNG needs 9.14x fewer circuits than tuned GD on the scaled ansatz (D2).
- **Gate 3:** exact ADAPT reaches 1e-13 in 3 operators. Shadow ADAPT issues exactly 1 COUNTS request per macro-step with no EXACT flag, reaches 1e-13, and beats the random-control median by more than 10x.
- **Gate 4:**
  - Air: UBSan + Guard Malloc, Python 3.9/3.12/3.13, ctest 21/21, links 0 broken.
  - laptop-01: CUDA + gcc ASan/UBSan/LSan, GPU parity 4.3e-15, py-ASan.
  - laptop-02 (macOS arm64): C at O2 / UBSan / ASan+UBSan, 233/0 each, py 3.12 88/0 (`runs/20261226T080010Z-laptop-02-adaptive-laptop02`); Python on an ASan libhyq 88/0 with no sanitizer report (`runs/20261226T080120Z-laptop-02-adaptive-pyasan-laptop02`).
  - Boundaries and firewall clean.
- **Mutation testing:** 23/24 mutants killed. The survivor (clip_psd removal) is listed under NOT tested.

See [strike-report.md](strike-report.md). Carbon: ready for the cold 03_polemos audit.
