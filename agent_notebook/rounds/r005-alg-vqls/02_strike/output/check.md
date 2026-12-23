pass

Re-strike 1 (2026-12-23): BUG1 + BUG2 fixed in `alg/src/vqls.c`. `test_polemos_vqls.c` 37/0, `test_vqls` 4778/0 (ASan+UBSan on laptop-01 gcc / laptop-02 clang; UBSan+Guard Malloc on the Air). See strike-report.md "Re-strike 1".

`hyq_vqls` is implemented in `alg/src/vqls.c` and passes its kill gate on the Air, laptop-01 (gcc ASan+UBSan) and laptop-02 (clang ASan+UBSan): 4774 checks / 0 failures, bitwise-identical numbers.

- Brief gates:
  - 40× 8×8 raw median 4.60e-8 and mean 1.40e-7 (≤ 0.05); refined ≤ 1e-6.
  - Random control beaten by 2.06e7× raw and 1.27e7× refined.
  - Purification gain 2.29× on the solution-state error at 2000 shots.
  - N = 1, 2, 3, 5, 6 all ≤ 1e-6.
  - Boundaries and links clean.
- Disclosed in `strike-report.md`:
  - Refinement is a no-op in the kill gate (raw already ≤ tol); it is exercised separately (2-iteration training: 0.626 → 7.6e-3; tol 1e-12 → 1.05e-14).
  - The purification gain on the residual (1.91×) and on direct tomography (1.68×) is below 2×.
- Root `ctest` does not register `alg_vqls_kill_gate`, because the pre-wired `alg/CMakeLists.txt` (not mine to edit) lacks `enable_testing()`. With that one line in a scratch copy it registers and passes.
- Open: alice3 unreachable.
