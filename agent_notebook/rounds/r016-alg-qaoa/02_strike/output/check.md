pass: r016 QAOA re-strike #1 (code 55b23b2) answers the 03_polemos FAIL on 6abb182. BLOCKER-01: every emitted gate angle is checked finite (2c at construction; 2c·γ and 2β on every asked point and on opt->best → HYQ_E_NUMERIC). MEDIUM-01: the circuit id is content + seed, with no heap address. Regressions: C 591/0 (+8), Py 59/0 (+16), covering coeff 1e308, β = 9e307 on RefStatevector and NoiselessSim, and multi-handle plus cross-process Pauli-twirled NoisySim bitwise replay. The old code fails 5 C and 8 Py of these checks. All gates pass on laptop-01 (GCC ASan+UBSan+LSan), laptop-02 (clang 21 ASan+UBSan) and Air (UBSan): runs/20261224T154848Z-*-restrike1-*. Re-strike details: strike-report.md §5.

Original strike verdict (6abb182), kept for the record:

r016 QAOA strike. Every §4 kill gate holds on laptop-01 (GCC 11.4 ASan+UBSan+LSan), laptop-02 (Apple clang 21 ASan+UBSan) and the Air (UBSan). Run records: runs/20261224T150803Z-{laptop-01,laptop-02,local}-strike-*.

- **§4.1:** the M₈ approximation ratio is 0.9473 at p = 2 and 0.9859 at p = 3 (≥ 0.88 required; the p = 0 / uniform baseline is 0.5862). The optimal cut (C = −9.6) is decoded from 1024 shots.
- **§4.2:** exact cover at p = 3 decodes z* = 75 with C(z*) == 0.0 under both MIXER_X and MIXER_XY_RING. The XY run starts from the Néel state 0x55 (deviation D-6).
- **§4.3:**
  - XY_RING Hamming leakage ≤ 2.5e-32 for n = 2, 3, 4 and 8.
  - 1Q..4Q statevector parity: amplitudes ≤ 1.2e-15, energy ≤ 4.2e-15.
  - Validation and malformed-reply cases (Traps #19, #20, #31, #35) are rejected with the right codes.
  - Replay is bitwise deterministic.
- **§4.4:**
  - test_qaoa 583/0 and test_qaoa.py 43/0.
  - All existing alg suites pass, plain and sanitized.
  - `make test`, sim 48552/0, cal 517/0 and test-py 149/0 pass.
  - CMake ctest 16/16; boundaries check passes; links.py 0 broken.
  - Zero diff to frozen headers, `_abi.py` and the existing core/compile/sim/opt/cal sources.
- **Deviations D-1..D-7 (strike-report §3):**
  - D-1: depth cap of 65536, documented in `qaoa.h`.
  - D-2: the XY bond uses the PAULI_ROT XX·YY pair.
  - D-3: fixed a pre-existing typo in the `alg/Makefile` `test` target, which never ran rtqkls, hhl or qkernel.
  - D-4: COUNTS keys must be strictly ascending.
  - D-5: `values[1]` is exact only for nqubits ≤ 53.
  - D-6: the XY run starts from the Néel state 0x55.
  - D-7: Python seed defaults to 1, C to 0.

Report: [strike-report.md](strike-report.md)
