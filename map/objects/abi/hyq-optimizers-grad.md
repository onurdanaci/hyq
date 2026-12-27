---
title: "Gradient, Derivative-Free & Circuit-Aware Optimizers"
description: "Layer A (opt_ext.h) hyq_grad_opt/dfree optimizers and Layer B (grad.h) PSR, Rotosolve, QN-SPSA, and GradVQE"
type: object
cluster: abi
universe: live
status: verified
entity: include/hyq/opt_ext.h
---

# Gradient, Derivative-Free & Circuit-Aware Optimizers (`opt_ext.h`, `grad.h`)

Two strictly layered additive headers on frozen `HYQ_ABI = 3` (`r025a` + `r025b` + `r025c`): Layer A (`include/hyq/opt_ext.h` in `opt/`) holds pure classical optimizers with zero circuit coupling; Layer B (`include/hyq/grad.h` in `alg/`) holds circuit-aware parameter-shift, Fourier Rotosolve, `QN-SPSA`, and `GradVQE`.

## Why this shape
Separating `opt_ext.h` (includes only `core.h`, `opt.h`) from `grad.h` (includes `core.h`, `opt.h`, `opt_ext.h`, `primitives.h`) preserves the library firewall and blocks circuit-blind scalar shifts (Trap #52). The `hyq_grad_opt` ask/tell vtable exposes `need_value_out` / `need_grad_out` so `L-BFGS-B` reuses Strong Wolfe `(1, 1)` trials and Armijo `(1, 0)` backtracks with zero wasted evaluations. In `opt/src/grad_opt.c`, power-of-two internal gradient scaling keeps `L-BFGS` / `L-BFGS-B` scale-invariant (Trap #30). In `alg/src/qnspsa_rotosolve.c`, Rotosolve keeps noise and fatal `HYQ_E_NUMERIC` flags sticky (Trap #48/#52) and `QN-SPSA` uses a pre-normalized Jacobi PSD floor with fixed metric perturbation `metric_c`.

## Shape
- Layer A vtable & enums (`include/hyq/opt_ext.h`): `hyq_grad_opt` (`56` B LP64), `hyq_lr_schedule` (`HYQ_LR_{CONSTANT,COSINE,INV_SQRT}`), `hyq_line_search` (`HYQ_LS_{STRONG_WOLFE,ARMIJO}`), `hyq_fd_mode` (`HYQ_FD_{CENTRAL,FORWARD}`).
- Layer A constructors: `hyq_adam_new`, `hyq_sgd_new`, `hyq_lbfgs_new`, `hyq_fd_grad_opt_new`, `hyq_spsa2_new`, `hyq_powell_new`, `hyq_nelder_mead_new` (each with `hyq_*_options_init`).
- Layer B evaluators & adapters (`include/hyq/grad.h`): `HYQ_GRAD_MAX_DEGREE = 64`, `hyq_param_spectrum` (`32` B LP64), `hyq_grad_eval_info` (`64` B LP64), `hyq_inspect_param_spectrum`, `hyq_eval_psr_gradient`, `hyq_eval_fubini_study`, `hyq_psr_opt_new` (`HYQ_PSR_{STRICT,FALLBACK_FD}`), `hyq_rotosolve_opt_new`, `hyq_qnspsa_new` + `hyq_qnspsa_trajectory`, `hyq_grad_vqe_new` + `hyq_grad_vqe_trajectory`.
- Backward-compatible inner-optimizer enum extensions: `HYQ_ADAPT_INNER_{LBFGS_PSR,ADAM_PSR,ROTOSOLVE,SPSA2,QNSPSA}` (`5..9`), `HYQ_VQD_OPT_{LBFGS_PSR,ADAM_PSR,ROTOSOLVE,SPSA2}` (`5..8`).
- Python wrapper (`py/hyq/optimizers.py`): import-time `_layout_check()` over 15 structs, Trap `#38` borrow counting (`owns_*` locked in `_HIDDEN`), Trap `#47` strict parsing (`str`/`bytes`/`bytearray`/`memoryview` refused), `GradOpt`/`Adam`/`AMSGrad`/`SGD`/`LBFGS`/`FDGradOpt`/`SPSA2`/`Powell`/`NelderMead`/`PSROpt`/`RotosolveOpt`/`QNSPSA`/`GradVQE`, plus `inspect_param_spectrum`, `eval_psr_gradient`, `eval_fubini_study`.

Citations: `include/hyq/opt_ext.h:37`, `include/hyq/opt_ext.h:51`, `include/hyq/opt_ext.h:61`, `include/hyq/opt_ext.h:81`, `include/hyq/opt_ext.h:96`, `include/hyq/opt_ext.h:120`, `include/hyq/opt_ext.h:140`, `include/hyq/opt_ext.h:141`, `include/hyq/opt_ext.h:142`, `include/hyq/opt_ext.h:159`, `include/hyq/opt_ext.h:170`, `include/hyq/opt_ext.h:181`, `include/hyq/opt_ext.h:201`, `include/hyq/opt_ext.h:216`, `include/hyq/opt_ext.h:229`, `include/hyq/opt_ext.h:230`, `include/hyq/opt_ext.h:231`, `include/hyq/grad.h:52`, `include/hyq/grad.h:66`, `include/hyq/grad.h:75`, `include/hyq/grad.h:78`, `include/hyq/grad.h:89`, `include/hyq/grad.h:101`, `include/hyq/grad.h:105`, `include/hyq/grad.h:109`, `include/hyq/grad.h:129`, `include/hyq/grad.h:160`, `include/hyq/grad.h:198`, `include/hyq/grad.h:202`, `include/hyq/grad.h:230`, `include/hyq/grad.h:233`, `include/hyq/grad.h:237`, `include/hyq/grad.h:245`, `opt/src/grad_opt.c:310`, `opt/src/grad_opt.c:333`, `opt/src/grad_opt.c:993`, `opt/src/grad_opt.c:1197`, `opt/src/dfree_opt.c:269`, `opt/src/dfree_opt.c:592`, `opt/src/dfree_opt.c:816`, `alg/src/psr_grad.c:227`, `alg/src/psr_grad.c:803`, `alg/src/psr_grad.c:810`, `alg/src/psr_grad.c:971`, `alg/src/psr_grad.c:1192`, `alg/src/psr_grad.c:1233`, `alg/src/qnspsa_rotosolve.c:239`, `alg/src/qnspsa_rotosolve.c:519`, `alg/src/qnspsa_rotosolve.c:565`, `py/hyq/optimizers.py:193`, `py/hyq/optimizers.py:301`, `py/hyq/optimizers.py:396`, `py/hyq/optimizers.py:403`, `py/hyq/optimizers.py:412`, `py/hyq/optimizers.py:418`, `py/hyq/optimizers.py:466`, `py/hyq/optimizers.py:472`, `py/hyq/optimizers.py:477`, `py/hyq/optimizers.py:482`, `py/hyq/optimizers.py:496`, `py/hyq/optimizers.py:517`, `py/hyq/optimizers.py:542`, `py/hyq/optimizers.py:568`, `py/hyq/optimizers.py:626`, `py/hyq/optimizers.py:655`, `py/hyq/optimizers.py:676`

## Connected to
- **joins:** [hyq-core-vtables](hyq-core-vtables.md) (`hyq_opt`, `hyq_alg`, `HYQ_ABI`), [hyq-primitives](hyq-primitives.md) (`hyq_owned_circuit`), [hyq-adaptive](hyq-adaptive.md) (`ShadowAdapt` inner kinds `5..9`), [hyq-excited](hyq-excited.md) (`VQD` opt kinds `5..8`)
- **looks-like-but-is-not:** `hyq_qng_new` in `include/hyq/adaptive.h` (exact `DIAG`/`BLOCK_DIAG`/`FULL` Fubini-Study QNG vs `QN-SPSA` `O(1)` 4-overlap estimator)

## If you change this
- **Hits:** `opt/src/grad_opt.c`, `opt/src/dfree_opt.c`, `alg/src/psr_grad.c`, `alg/src/qnspsa_rotosolve.c`, `alg/src/vqd.c`, `alg/src/shadow_adapt.c`, `py/hyq/optimizers.py`, `py/hyq/{adaptive,excited,__init__}.py`, `opt/Makefile`, `opt/CMakeLists.txt`, `alg/Makefile`, `alg/CMakeLists.txt`, root `Makefile`/`CMakeLists.txt`.
- **Does not hit:** `core/`, `compile/`, `sim/`, `cal/`, `include/qising/`, `ising/`, `py/qising/`.

## Surfaces
| Surface | Role |
|---|---|
| `opt/src/grad_opt.c` | `Adam`/`AMSGrad`/`AdamW`, `SGD`/Nesterov, `L-BFGS`/`L-BFGS-B`, `hyq_fd_grad_opt_new` |
| `opt/src/dfree_opt.c` | `2-SPSA`, `Powell` + Brent, Gao-Han `Nelder-Mead` |
| `alg/src/psr_grad.c` | Lowering, spectrum inspection, `eval_psr_gradient`, `eval_fubini_study`, `hyq_psr_opt_new`, `hyq_grad_vqe_new` |
| `alg/src/qnspsa_rotosolve.c` | 3-point & generalized DFT `Rotosolve`, `QN-SPSA` |
| `py/hyq/optimizers.py` | Stdlib `ctypes` bindings, 15-struct `_layout_check()`, Trap `#38`/`#47` guards |

## See
- Source: `include/hyq/opt_ext.h`, `include/hyq/grad.h`, `py/hyq/optimizers.py`
