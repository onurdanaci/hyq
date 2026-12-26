pass: all four r023b kill gates hold. The last open leg, laptop-02 Darwin ASan+UBSan, ran on 2026-12-26 at 79bea4c; r023b code is unchanged since a84380e.

- **Gate 1:** GEVP agrees with the reference to 1.8e-15.
- **Gate 2:** QSE / NO-QKD exact runs are < 1e-10, and their sigma is calibrated (rms z 0.7-1.05).
- **Gate 3:** VQD reaches 2e-9 with all three overlap modes; SSVQE reaches 4e-15.
- **Gate 4:**
  - Air: UBSan + Guard Malloc on py 3.9 / 3.12 / 3.13; make test + ctest 20/20.
  - laptop-01: CUDA sm_86, gcc ASan/UBSan/LSan, GPU parity 8e-12, py-ASan.
  - laptop-02 (macOS arm64): C at O2 / UBSan / ASan+UBSan, 105/0 each, py 3.12 153/0 (`runs/20261226T080148Z-laptop-02-excited-laptop02`); Python on an ASan libhyq 153/0 with no sanitizer report (`runs/20261226T080217Z-laptop-02-excited-pyasan-laptop02`).
  - Boundaries and firewall clean; links 0 broken on Air.
- **Mutation testing:** 16/16 mutants killed.

See [strike-report.md](strike-report.md). Carbon: ready for the cold 03_polemos audit.
