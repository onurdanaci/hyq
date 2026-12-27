pass: r025a RE-STRIKE #2 for Carbon RE-AUDIT #1 (`bae1e42`, FAIL 1 / 0 / 2), at `00ddf3f`. RA1-B1, RA1-N1 and RA1-N2 are fixed. `HYQ_ABI = 3` and all layouts are unchanged; the only header change is a comment in `opt_ext.h`.

- **RA1-B1:** L-BFGS-B without memory now uses B0 = θI with θ = min(σ, 1) in σ-scaled units, floored so the step clears 8 ulp(max|x|).
  - θ = σ is the classic raw −g step; θ = 1 is the scale-invariant unit-scale step. The code takes the longer.
  - Carbon's repro (0.5x², x0 = 1e20) converges in 1 iteration.
  - This fixes a regression I had misreported: at 94f34a1 the box-Rosenbrock gate took 60 iterations, not the 29 my RE-STRIKE #1 report stated (read from a stale build). It is now back to the pre-audit 29 / 41. The report row is corrected in place.
- **RA1-N1:** θ = yᵀy / sᵀy is formed only after sᵀy > 0, and the subspace update uses `(dot / θ) / θ`.
- **RA1-N2:** strike-report.md has a new "RE-STRIKE #2" section; the run records are committed.
- **Tests:** `test_opt_ext` 68/0, with 4 new regressions in `regress2()`. Against the 94f34a1 library, 3 of the 4 fail; RA1-N1 fails only at −O0, because clang −O2 deletes the dead 0/0. All other original gates are unchanged.
- **Fleet:** pass on all three hosts.
  - laptop-01: gcc ASan+UBSan+LSan.
  - laptop-02: clang ASan+UBSan.
  - Air: UBSan.
  - Also: root `make test`, `make -C alg test`, ctest 3/3, bounds, links.
- **Runs:**
  - `20261227T210733Z-laptop-01-opt-ext2-laptop01`
  - `20261227T210735Z-laptop-02-opt-ext2-laptop02`
  - `20261227T210737Z-local-opt-ext2-air`

Ready for RE-AUDIT #2.
