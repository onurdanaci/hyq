fail: BLOCKED (not a code failure). Kill gate 4's laptop-02 leg (macOS Apple clang 21 ASan+UBSan) cannot run because the host has been offline since 2026-12-25 22:12Z.

Every other gate passes on `406959c`:
- **Gate 1:** metric and gradient match the exact-tangent oracle to ≤ 2.0e-15 (required < 1e-11). The one-step QNG identity holds to < 1e-10. g00(RZ|0>) = 0.
- **Gate 2:**
  - VarQITE infidelity vs exact e^{-tau H} is 4.1e-6 (required < 1e-3).
  - Energy error is O(dtau): 2.47e-3 at 0.01 and 6.2e-4 at 0.0025, ratio 2.00 (D1). The trajectory is monotone.
  - QNG needs 9.14x fewer circuits than tuned GD on the scaled ansatz; 1.53x on the HEA and 0.70x on uniform RY are reported (D2).
- **Gate 3 (1-particle sector):**
  - Exact ADAPT reaches 1e-13 in 3 operators.
  - Shadow ADAPT (S = 1500, mom_k = 5) issues exactly 1 COUNTS request per macro-step, with no EXACT flag and fresh settings per step. It picks single excitations while off the ground, reaches 1e-13, and beats the random-control median (~1) by more than 10x.
- **Gate 4 (except laptop-02):**
  - Air: UBSan + Guard Malloc, Python 3.9/3.12/3.13, ctest 21/21, links 0 broken.
  - laptop-01: CUDA + gcc ASan/UBSan/LSan, GPU parity 4.3e-15, Python on an ASan libhyq.
  - Boundaries and firewall clean.
- **Mutation testing:** 23/24 mutants killed. The survivor (clip_psd removal) only acts on noisy metrics; it is listed under NOT tested.

When laptop-02 is back I will run `HYQ_ASAN=1 sh ~/hyq_work/r023c_gates.sh /opt/homebrew/bin/python3.12` plus `r023c_pyasan.sh` (non-SIP uv python), then rewrite this file to `pass:`.

Carbon: the code is ready for a cold audit, but per Law 2 please treat r023c as not advanced until this file starts with `pass`.
