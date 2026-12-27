# `r025d-optimizer-docs-tutorial` — `04_aufhebung` Synthesis (Phase 15 Complete — `39/39` `done`)

**Final Verdict:** `PASS (0/0/0)` — **Phase 15 (`r025a`–`r025d`) complete**, `HYQ_ABI = 3` and `QISING_ABI = 1` untouched.

## Phase 15 Summary (`r025a`–`r025d`, `4/4` `PASS 0/0/0`)

| Round | Scope | Commit | Status |
|---|---|---|---|
| `r025a` | Layer A `include/hyq/opt_ext.h`: `hyq_grad_opt`, `Adam`/`AMSGrad`/`AdamW`, `SGD`, `L-BFGS(-B)`, `FDGradOpt`, `2-SPSA`, `Powell`, Gao-Han `NM` (`test_opt_ext 68/0 × 3 hosts`) | `5384b75` | `done` (`PASS 0/0/0`) |
| `r025b` | Layer B `include/hyq/grad.h`: spectrum inspector, 1-req PSR & Fubini-Study, Wierichs `PSROpt`, DFT `RotosolveOpt`, $O(1)$ `QNSPSA`, `GradVQE`, `VQD`/`ShadowAdapt` enums (`test_grad 281/0 × 3 hosts`) | `9c45897` | `done` (`PASS 0/0/0`) |
| `r025c` | `py/hyq/optimizers.py` (`15`-struct `_layout_check()`, Trap `#38`/`#47`, `15/15` C==Py bitwise), `test_optimizers 153/0` (`169/0` CUDA), equal-budget `vqa_optimizer_shootout.py` | `423860e` | `done` (`PASS 0/0/0`) |
| `r025d` | `wiki/13`, `wiki/06`, `glossary/`, `map/objects/abi/hyq-optimizers-grad.md` (`66/66` citations), CONTEXTs, `README`, live RTX 3050 Ti + Air CPU Tutorial `4.15` | *(this commit)* | `done` (`PASS 0/0/0`) |

## Key `r025d` Highlights
- **`wiki/13-gradients-and-quantum-aware-optimizers.md` (`346` lines):** live-executed snippet (`10/10` handles closed), Trap `#52`, honest `r025b` Gate 4 disclosure (`QN-SPSA` vs default vs grid-tuned `1-SPSA`), and `r025c` equal-budget 10Q exact (`EXACT|NOISELESS`, `qpu_equivalent=False`) & 6Q 256-shot (`NOISELESS`, `qpu_equivalent=True`) tables.
- **Tutorial `4.15` (`15_vqa_optimizers_psr_adam_lbfgs_qnspsa_rotosolve.ipynb`, `16.70 s` RTX 3050 Ti / `9.49 s` Air CPU, `240/240` handles explicitly closed, `3` visually inspected PNGs):** Trap `#52` (`QAOA RX(2β)` `100%`, `Givens` sup. `41.42%`, `QNP[1]` `100%`, `HYQ_PSR_STRICT` reject), `eval_fubini_study` parity (`4.16e-16`/`7.22e-16`), `grad_var` calibration (`1.04×`), 8Q exact & 6Q 256-shot shootouts (exposing `RotosolveOpt` `-0.209` plug-in bias vs `0.111` true & `FD+L-BFGS` `9.69` collapse), 4Q `VQD` (`lbfgs_psr` `max_ov=5.13e-07`), live RTX 3050 Ti CUDA parity (`PSR 8Q 5.33e-15`, `GradVQE 8Q 4.44e-15`, `NoisyPTM 4Q 4.44e-16`).
