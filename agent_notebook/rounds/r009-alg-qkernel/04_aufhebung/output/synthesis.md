# r009 · `04_aufhebung` Synthesis — `hyq_qkernel` Accepted (Phase 3 Complete)

**Date:** 2026-12-23 · **Owner:** Orchestrator (Neon) + Carbon (High) · **Commits:** `9b84be1` -> `1790448` -> `c7539e2` (Claude Opus Hitman `02_strike`) · `03_polemos` **`pass`**

## Thesis / Antithesis / Synthesis
- **Thesis (`02_strike`):** Implemented `hyq_qkernel` (`alg/src/qkernel.c`) strictly against frozen `include/hyq/{core,opt,alg}.h` (`HYQ_ABI = 3`): `HYQ_KERNEL_FIDELITY` (exact reverse-order adjoints across all 18 gates including `SX -> [X, SX]`, `PRX(-t, +p)`, 3-param `U3(-t, -l, -p)`, `ECR`, `RZZ`, `PAULI_ROT`), `HYQ_KERNEL_PROJECTED` (3-tail RBF), Blank et al. `HYQ_KERNEL_SWAP_CLASSIFIER` + `HELSTROM` (tree-multiplexed `UCR_Y`, Gray-code `UCR`, 6-CX Toffoli `T = RZ(+pi/4)`, single `Z_anc Z_label`, exact contrast `a = 1.0`), PSD clip, KRR, and dual SMO SVM. Achieved `<= 1.7e-15` Helstrom error, `>= 0.9867` SVM test acc, `0.0050` KRR RMSE vs classical RBF/linear baselines.
- **Antithesis (`03_polemos`, Carbon):**
  - Cold audit (`e2e1bc0`, real UBSan crash on all 3 hosts; non-abort Air `33/13`): caught `B1` uninitialized `s->K[0]` at `N = 1`, `B2` signed `int32_t` overflow UB in `qk_adjoint` (`2147483647 + 2`), `B3` Trap #30 unscaled `KRR` RMSE & `alpha * vk`, `B4` SMO `C = 1/(2*lam)` overflow/underflow & `qc <= 0` stall returning `converged = 1`, `B5` `qk_ridge` `1 + lam == 1` rounding loss & rank blowup, `M1` Trap #32 `fmax(NaN)` swallow, `M2` `HELSTROM` masking corrupt `r->var[0]`, and `M3` `hyq_circuit.id` reuse collision.
  - `RE-AUDIT #1` (`df68b0c`, `1790448`): all 8 fixed (`46/0`, `209/0`), caught 1 new Honesty Rule #1 regression `[BLOCKER-R1]` (unconditional `xi == xj -> p0 = 1.0` on noisy/sampled backends) + 2 tiny nits.
- **Synthesis (`RE-AUDIT #2`, `c7539e2`):** `[BLOCKER-R1]` strictly gated on `!s->use_counts && s->o.shots_per_entry == 0 && (r->flags & (HYQ_FLAG_EXACT | HYQ_FLAG_NOISELESS)) == (HYQ_FLAG_EXACT | HYQ_FLAG_NOISELESS)`, both nits cleaned, 4 new regression checks added: `test-qkernel` **`213/0`** and `alg/tests/test_polemos_qkernel.c` **`46 hold, 0 broken`** identically on Air (clang 15 UBSan), `laptop-01` (GCC 11.4 ASan+UBSan+LSan), and `laptop-02` (Clang ASan+UBSan). **Phase 3 (`r007`, `r008`, `r009`) and all 6 algorithm families in `libhyq_alg` are now `done`.**

## Lessons Promoted to `_shared/traps.md`
- **Trap #34:** Kernel Gram `1.0 + reg_lambda` rounding loss, SMO `qc <= 0` step-cap stall, & noisy duplicate-row shortcut.
- **Trap #35:** Zero-item `N = 1` short-circuit, unused `hyq_op.a[]` adjoint overflow, & heap-reuse `hyq_circuit.id` collisions.

## Deferred / Open (Non-Blocking)
- `alice3` SSH gateway timed out during Phase 3; include when reachable.
- `alg/tests/test_polemos_qkernel.c` retained in `alg/tests/` as permanent regression guard (`46/0`).
