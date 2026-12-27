# opt — ask/tell classical hybrid, gradient, and derivative-free optimizers

One job: implement callback-free `SPSA`, `CMA-ES`, `COBYLA`, `hyq_gauss_newton_step` (`opt.h`), plus Layer A additive optimizers (`opt_ext.h`: `Adam`/`AMSGrad`/`AdamW`, `SGD`/Nesterov, `L-BFGS`/`L-BFGS-B`, `hyq_fd_grad_opt_new`, `2-SPSA`, `Powell`, Gao-Han `Nelder-Mead`) in pure C99 with zero circuit coupling.

## Inputs
- Reference (every run): `../include/hyq/core.h`
- Reference (every run): `../include/hyq/opt.h`
- Reference (every run): `../include/hyq/opt_ext.h`
- Reference (every run): `../_shared/abi-rules.md`

Do NOT load: `device.h`, `compile/`, `sim/`, `alg/`, `py/`, or `_shared/blueprint.md`.

## Process
1. Deliver `SPSA` and `hyq_gauss_newton_step` first (unblocks `alg` Phase 2), followed by `CMA-ES` and `COBYLA` (OptimPack ask/tell audited against PRIMA bugfixes).
2. Phase 15 (`r025a`): `src/grad_opt.c` (`hyq_grad_opt` ask/tell vtable, `Adam`/`AMSGrad`/`AdamW`, `SGD`, `L-BFGS`/`L-BFGS-B` with power-of-two internal scaling, `hyq_fd_grad_opt_new`) and `src/dfree_opt.c` (`2-SPSA`, `Powell` + Brent, Gao-Han `Nelder-Mead`).
3. Key internal randomness strictly from `opts->seed` with zero global state.

## Docs & Glossary
- [Wiki 13 — Gradients & Quantum-Aware Optimizers](../wiki/13-gradients-and-quantum-aware-optimizers.md)
- [Glossary — Optimizers](../glossary/optimizers.md)

## Outputs
- `libhyq_opt` -> `../build/`

## Check
Reaches reference optima matching SciPy / `pycma` / PRIMA on Rosenbrock, Rastrigin, and noisy quadratic bowls; identical seeds produce bitwise-identical trajectories.
