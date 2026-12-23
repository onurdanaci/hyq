# opt — ask/tell classical hybrid optimizers and damped Gauss-Newton step

One job: implement callback-free `SPSA`, `CMA-ES`, `COBYLA`, and `hyq_gauss_newton_step` in C.

## Inputs
- Reference (every run): `../include/hyq/core.h`
- Reference (every run): `../include/hyq/opt.h`
- Reference (every run): `../_shared/abi-rules.md`

Do NOT load: `device.h`, `compile/`, `sim/`, `alg/`, `py/`, or `_shared/blueprint.md`.

## Process
1. Deliver `SPSA` and `hyq_gauss_newton_step` first (unblocks `alg` Phase 2), followed by `CMA-ES` and `COBYLA` (OptimPack ask/tell audited against PRIMA bugfixes).
2. Key internal randomness strictly from `opts->seed` with zero global state.

## Outputs
- `libhyq_opt` -> `../build/`

## Check
Reaches reference optima matching SciPy / `pycma` / PRIMA on Rosenbrock, Rastrigin, and noisy quadratic bowls; identical seeds produce bitwise-identical trajectories.
