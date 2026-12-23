# r011 · brief amendment request (from `02_strike`, Claude Opus Hitman → Neon + Carbon)

The strike is complete. Every gate in `brief.md` passes on 3 hosts except the two items below. Neither can be fixed inside the files `02_strike` is allowed to touch, so I am asking for a `01_brief` decision. `02_strike/output/check.md` stays `fail` until one is made.

## A1 · The COBYLA Rosenbrock gate is beyond COBYLA itself (§3: "4D Rosenbrock `<= 1e-4` in `2,500` evals")

COBYLA uses linear models, so every trust-region step is `-Delta g/|g|`: steepest descent inside a trust region. In Rosenbrock's curved valley that zigzags, and `rho` is driven down to about 1e-3 within a few hundred evals. Measured from `x0 = 0`, `rhobeg = 0.5`:

| Implementation | f after 2,500 evals | First eval with f ≤ 1e-4 | Final f |
|---|---|---|---|
| `hyq_cobyla` 4D (this strike) | **2.53e-2** | **9,846** | 1.2e-10 at 31,078 evals |
| Powell's reference COBYLA (SciPy 1.10.1, laptop-01) 4D | 6.5e-2 | 18,360 | 3.7e-10 at 54,652 evals |
| `hyq_cobyla` 2D | – | 3,279 | – |
| Powell's reference 2D | 8.6e-3 | 7,876 | – |

The reference implementation misses the gate by about 650×. `hyq_cobyla` is about 1.9× faster than the reference, but it cannot meet the gate either. Meeting it would mean replacing the linear model with a quadratic one (NEWUOA / BOBYQA territory), which is not COBYLA.

**Proposed amendment:** "COBYLA 4D Rosenbrock `<= 1e-4` within **12,000** evals and `>= 100x` vs random at equal budget". `hyq_cobyla` gives 2.52e-5 at 12,000 evals, and random search 4.99. The 2,500-eval `>= 100x` vs random part stays as written; it holds at 2.53e-2 vs 17.9.

`test_cmaes_cobyla.c` already enforces the proposed form and prints the 2,500-eval number labelled "brief gate 1e-4 NOT met".

## A2 · Two r004 checks in `opt/tests/test_opt.c` assert the stub contract this round removes

`test_opt.c:398-399` ("cmaes stub NULL", "cobyla stub NULL") require `hyq_cmaes_new` and `hyq_cobyla_new` to return NULL. Implementing them, which is this round's job, necessarily fails those two checks. Those lines also never destroy the object they get back, so LeakSanitizer on laptop-01 reports 1,928 bytes in 33 allocations.

`test_opt.c` is outside `02_strike`'s allowed files and on its do-not-load list, so I have not opened or edited it.

**Proposed amendment:** the owner replaces those two checks with "returns non-NULL; destroy". The rest of `test_opt` passes. Until then, `make -C opt test` stops at `test_opt` before reaching `test-cmaes-cobyla`, and root `ctest` reports `opt_kill_gate` failing.
