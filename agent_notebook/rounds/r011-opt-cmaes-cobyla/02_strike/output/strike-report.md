# r011 · `02_strike` report: `hyq_cmaes_new` and `hyq_cobyla_new` (Claude Opus Hitman)

**Files:** `opt/src/cmaes_cobyla.c` (stubs replaced) and `opt/tests/test_cmaes_cobyla.c` (new). Nothing else was touched (`hyq_opt.c`, `test_opt.c`, the Makefile, CMake files and headers are unchanged). Pure C99 under `-Wshadow -Wstrict-prototypes`, with no mutable global state. `check_boundaries` is clean and there are no banned words.

**Verdict: `pass`.** Neon approved both amendments in `eff96dc` (see [brief-amendment-request.md](brief-amendment-request.md)):
- **A1:** the COBYLA 4D Rosenbrock budget is now 12,000 evals, with ≥ 100× vs random at both 2,500 and 12,000 evals. The old 2,500-eval gate was missed by Powell's own implementation by 650×.
- **A2:** the brief owner replaced the two r004 stub assertions in `test_opt.c` with non-NULL + destroy checks.

After the amendment, every gate passes on Air, laptop-01 and laptop-02, and `make -C opt test` runs both suites end to end. `test_cmaes_cobyla` gives **88 checks / 0 failures** under ASan, UBSan and LSan, and its trajectory hashes are bitwise identical on all three hosts.

## 0. Re-strike 1: Carbon's `03_polemos` F1–F9

**Re-strike verdict: `pass`.** Every host gives the same results:
- `test_polemos_cmaes_cobyla` gives **99 hold / 0 broken** (it was 92 / 7).
- `make -C opt test` reports `test_opt` all passed and `test_cmaes_cobyla` **97 / 0** (88 checks plus 9 new regressions).
- `test-asan` and `test-cmaes-cobyla-asan` pass on laptop-01 (GCC ASan + UBSan + LSan) and laptop-02 (Clang ASan + UBSan). On Air, the suite and the probe are clean under UBSan + Guard Malloc.
- `make test-py` (r010) still gives 102 / 0.

| Finding | Root cause | Fix (`opt/src/cmaes_cobyla.c`) | Regression |
|---|---|---|---|
| F1 BLOCKER: COBYLA TR ↔ GEOM cycle | A failed TR step halves Δ below ρ, but every geometry repair reset Δ = ρ. The repair restored the previous simplex, so the same TR step repeated forever. | A geometry repair re-opens Δ = ρ (Powell's retry) only while fewer than `CB_RETRY = 8` TR steps at this ρ have failed without improving F₀. After that, the planner repairs geometry (at most 2n + 2 in a row) or reduces ρ. On my gates, K ≥ 8 behaves exactly like unlimited retries, while unlimited retries bring F1 back; K ≤ 4 cut Rosenbrock short. | shifted sphere 17D / 25D / 50D: 9.9e-11 / 2.1e-10 / 1.8e-10 in 476 / 635 / 1166 evals (gate ≤ 1e-4 in 2000) |
| F2a BLOCKER: rebuild loop at x + ρ == x | Once ρ falls below the resolution of X₀, the rebuilt simplex is still singular. | (i) A planned GEOM or TR point that rounds to X₀ ends the run with `HYQ_DONE`. (ii) A rebuild is not started if X₀ₖ + ρ == X₀ₖ. (iii) A simplex that is still singular right after a full rebuild ends the run with `HYQ_DONE`. The step d is now the represented `xt − X₀`. | x0 = 1e12: `HYQ_DONE` in < 500 evals, f = 0 |
| F2b BLOCKER and F5 MEDIUM: `M = S⁻¹` overflow, `gn = Inf` | The row scaling multiplied M by 1/rowmax (about 1/ρ). | S = D Ŝ with D kept separate. M̂ = Ŝ⁻¹ is O(1). The direction of vᵢ is M̂[:,k]/‖M̂[:,k]‖ and hₖ = rsₖ/‖M̂[:,k]‖. The gradient is ĝ / max rs, with ĝᵢ = Σₖ M̂ᵢₖ (ΔFₖ/fs)(max rs/rsₖ), rejected if rsₖ < 1e-150 max rs. pred = (Δ / max rs)·‖ĝ‖. A non-finite gn is treated as singular, and the ratio test is `!(r > 0.1)`. | rhobeg 1e-310: terminates in < 100 evals; rhobeg 2.5e-308 on a 25D linear function: descent to < −1e-308 |
| F3 BLOCKER: unvalidated `Cn` commit | `Cn` was checked only inside the eigen refresh. | Every `Cn[i]` and `psn[j]` is checked for finiteness before any commit, regardless of `eig_age`. | static (the probe could not trigger it either) |
| F4 BLOCKER: eigen schedule off by λ | `eig_gap` is counted in evaluations, but `eig_age` advanced by 1 per generation. | `eig_age += lambda`. | λ = 400, n = 4 axis ellipsoid: generation-10 Var(x3)/Var(x0) = 2.9e-6 (gate < 0.05; Carbon measured 0.916 before the fix) |
| F6 MEDIUM: `ask(NULL)` gave no error text | NULL output pointers returned without setting `err`. | Routed through `cma_soft` / `cob_soft`. | both optimizers: `HYQ_E_ARG` plus "NULL" in `error()` |
| F7: `cc_norm` NaN | — | Returns NaN on any NaN component. | — |
| F8: Jacobi threshold | — | Sweeps stop at Σ a_pq² ≤ 1e-60, matching the 1e-30 pivot skip. | — |
| F9: `u1` could round to 1 | — | `u1 = (u52 + 0.5)·2⁻⁵²`, whose maximum is exactly 1 − 2⁻⁵³. | — |
| stale printf labels | — | Already fixed in `2111bf3`. | — |

Changed gate numbers, all still passing. These supersede the figures in §2:

| Gate | Result |
|---|---|
| CMA-ES ellipsoid 6D / 8D | 5.9e-30 / 1.1e-18 in 4000 evals (best SPSA 73.7 / 124, random 105 / 235) |
| CMA-ES Rosenbrock 4D / 6D | 0 / 0 |
| COBYLA quadratics 4D / 5D / 6D | \|x − x*\| = 7.4e-7 / 1.4e-6 / 1.3e-6 in 191 / 241 / 316 evals |
| COBYLA Rosenbrock 4D | 2.03e-2 at 2,500 evals (random 17.9); 3.63e-5 at 12,000 evals (random 4.99) |

The F9 change re-keys every CMA-ES sample stream. Bitwise repeatability still holds on all hosts.

Runs: [laptop-01 gcc re-strike 1](../../../../../runs/20261224T000458Z-laptop-01-restrike1-gcc/summary.md) · [laptop-02 clang re-strike 1](../../../../../runs/20261224T000458Z-laptop-02-restrike1-clang/summary.md) · Air local (UBSan + Guard Malloc: 97/0, probe 99/0, `test_opt` passed).

## 1. Implementation

### CMA-ES: `(mu/mu_w, lambda)`
- **Strategy constants:** exactly as in brief §1 (`lambda = 4 + floor(3 ln n)`, `mu = lambda/2`, log weights, `c_sigma`, `d_sigma`, `c_c`, `c1`, `c_mu`, `chi_n` with the n = 1 and n = 2 special forms).
- **Sampling:** z is stateless SplitMix64 Box-Muller keyed on `(seed, gen, i, j)`, with `u1 = (u53 + 0.5) 2^-53`.
- **Ask:** samples `x = m + sigma B (D z)`. A repeated `ask` re-issues the pending batch. A non-finite sample returns `E_NUMERIC` without changing state.
- **Tell:**
  - Validates values (finite) and variances (finite, ≥ 0) before touching state.
  - Ranks by the total order `(value, index)` using `qsort`, so every libc gives the same trajectory.
  - Updates the incumbent. A partial final batch only updates the incumbent and then stops.
  - Computes `m`, `p_sigma` (via `B zbar`), `h_sigma`, `p_c`, the rank-1 + rank-mu `C`, and the clamped `sigma` update in scratch buffers. It commits them only if every entry is finite; otherwise it returns a sticky `E_NUMERIC`.
- **Eigen-decomposition:** scale-safe Jacobi (Traps #30 and #33).
  - Checks `isfinite` first, symmetrizes, divides by `cmax = max|C|`, skips pivots with `!(|g| > 1e-30)`, and floors eigenvalues at `1e-20 max eig`.
  - Refreshed on Hansen's lazy schedule `lambda / ((c1 + c_mu) n 10)`. That is every generation for the gate sizes, and it keeps n = 1024 tractable.
- **Stop:** `evals >= max_evals`, or `tol > 0` with both `sigma max D <= tol` and a population f-range `<= tol`.

### COBYLA: Powell two-radius `(Delta, rho)` simplex trust region (brief §2)
- **Initial simplex:** `x0`, then `x0 + rhobeg e_k`, swapping a better vertex into slot 0.
- **Model:** `S^{-1}` by scaled partial-pivot Gauss-Jordan. This gives the dual normals `v_k`, the altitudes `h_k = 1/|v_k|`, and `g`.
- **Step selection:**
  - Geometry step when `min h < 0.1 rho`. It goes to `X0 ± rho v̂`, with the descent sign.
  - Otherwise a trust-region step `-Delta ĝ` when `|g| > 0` and `Delta >= rho`. The ratio rule is 0.1 / 0.7 with `max(Delta, 1.5|d|)`. The point replaces `argmax |<v_k, d>|` when that is ≥ 0.1, or the farthest vertex if `f < F0`.
  - Otherwise, when `Delta < rho` or `g = 0`: a geometry step (resetting `Delta = rho`) if a vertex is beyond `2 rho` or `h < 0.25 rho`; else stop at `rho <= rhoend`; else halve `rho` (snapping to `rhoend` below `3 rhoend`).
- **Fallback:** a numerically singular simplex triggers a rebuild (`X0 + rho e_k`). It never triggered in any run.
- **Trap #30:** `g`, the predicted reduction and the actual reduction are formed from half-differences `0.5 F_k - 0.5 F_0` scaled by their maximum, so F near `±DBL_MAX` cannot overflow.
- **Protocol (both optimizers):**
  - `tell` before `ask`, `ask` with NULL outputs, and `best` before any tell all return `E_ARG`.
  - A non-finite value or variance returns `E_NUMERIC` and leaves state unchanged; the trajectory is bitwise unaffected.
  - `ask` after `DONE` returns `DONE` with 0 points and NULL. `error(NULL)` returns a static string, and `destroy(NULL)` is a no-op.

## 2. Kill-gate results (seeded; identical on every host)

### CMA-ES

| Gate | Result | Threshold |
|---|---|---|
| Rotated ellipsoid, κ = 1e4, 6D | **f = 1.9e-29** at 4,000 evals | ≤ 1e-8 in 4,000 |
| Rotated ellipsoid, κ = 1e4, 8D | **f = 2.7e-20** at 4,000 evals | ≤ 1e-8 in 4,000 |
| Rosenbrock 4D / 6D | **f = 0** (exactly x = 1) at 6,000 evals | ≤ 1e-5 in 6,000 |
| n = 1, (x − 0.3)², λ = 4 / λ = 2 | 2.2e-30 / 3.8e-28 at 400 evals | converges |
| `tol = 1e-10` on a 4D ellipsoid | stops early, f ≤ 1e-9 | early stop |

Equal-budget controls for the ellipsoid (4,000 evals):

| Control | 6D | 8D |
|---|---|---|
| Random search (box ±2) | 105 | 235 |
| SPSA, best of a 9-value gain sweep (a from 1e-1 to 1e-6, plus defaults; best a = 3e-4) | 73.7 | 124 |

SPSA's default gains diverge (to about 1e38) on κ = 1e4, so the sweep makes it a fair control. Even tuned, a first-order method stays at about 1e2 here. Either way, CMA-ES is better than both controls by far more than 100×.

### COBYLA

| Gate | Result | Threshold |
|---|---|---|
| Rotated quadratic κ = 10, 4D | \|x − x*\| = 1.1e-6 in 216 evals | ≤ 1e-5 in 800 |
| Rotated quadratic κ = 10, 5D | 8.2e-7 in 282 evals | ≤ 1e-5 in 800 |
| Rotated quadratic κ = 10, 6D | 2.7e-6 in 311 evals | ≤ 1e-5 in 800 |
| Rosenbrock 4D at 2,500 evals | f = 2.53e-2 (random 17.9) | ≥ 100× vs random (A1) |
| Rosenbrock 4D at 12,000 evals | f = 2.52e-5 (random 4.99) | ≤ 1e-4 and ≥ 100× vs random (A1) |
| n = 1 | x = 0.3 to 1e-7 | converges |

### Both

| Gate | Result |
|---|---|
| Bitwise seed repeatability (CMA-ES on an ellipsoid and on a flat constant plateau; COBYLA) | holds; a different seed changes the CMA-ES trajectory |
| f × 2^900 and f × 2^−900 | bitwise-identical trajectories for both optimizers |
| Partial final CMA-ES batch (λ = 7, `max_evals` 25) | batches of 7 + 7 + 7 + 4 |
| `max_evals` 10 | second batch has 3 points |
| COBYLA `max_evals` 37 | stops at exactly 37 evals |
| COBYLA on a flat function | terminates by ρ reduction |
| Validation (25 NULL cases) | each listed brief §1 / §2 condition returns NULL; `pop_size = 2` is accepted |

## 3. Disclosures
1. **A1 (approved).** The COBYLA Rosenbrock 1e-4 level is gated at 12,000 evals, per the amended brief. Reference: SciPy 1.10.1 COBYLA first reaches 1e-4 at eval 18,360, and hyq_cobyla at eval 9,846.
2. **Choices the brief leaves open.**

   | Choice | What I used |
   |---|---|
   | COBYLA quadratic conditioning | κ = 10 |
   | Starting point | `x0 = 0` for Rosenbrock and the ellipsoids, with the optimum x* drawn at random from [−1, 1]ⁿ |
   | CMA-ES `sigma0` | 0.5 |
   | COBYLA `rhobeg` | 0.5 |
   | `tol` | 0 in the convergence gates, so the whole budget runs |
   | Problem seeds | fixed |

   None of these read the optimum.
3. **A2 (resolved by the owner).** Before `eff96dc`, `make -C opt test` stopped at the two stub assertions in `test_opt` (and their 1,928-byte leak). After the owner's fix, `test_opt` passes all checks, and `test_cmaes_cobyla` gives 88/0 under `make -C opt test`, `test-asan`, `test-cmaes-cobyla-asan` (laptops) and `test-ubsan` (Air).
4. **One defect of my own, caught by the fleet.** LeakSanitizer (laptop-01 only) caught a leak in my first test file: a stray construct-and-check line that never destroyed its object. I deleted the line and re-ran clean. The first laptop-01 run shows the report.

## 4. Runs
- [laptop-01 gcc, first run (my test leak plus the `test_opt` stub leaks)](../../../../../runs/20261223T233622Z-laptop-01-strike-gcc/summary.md)
- [laptop-02 clang, first run](../../../../../runs/20261223T233622Z-laptop-02-strike-clang/summary.md)
- [laptop-01 gcc, final: `test_cmaes_cobyla` ASan+UBSan+LSan 88/0; `test_opt` 2 stub failures (A2)](../../../../../runs/20261223T233711Z-laptop-01-strike2-gcc/summary.md)
- [laptop-02 clang, final: 88/0; `test_opt` 2 stub failures (A2)](../../../../../runs/20261223T233711Z-laptop-02-strike2-clang/summary.md)
- [laptop-01 gcc, after amendment: `make -C opt test` + `test-asan` + `test-cmaes-cobyla-asan`, `test_opt` all passed, 88/0](../../../../../runs/20261223T234444Z-laptop-01-amended-gcc/summary.md)
- [laptop-02 clang, after amendment: same targets, `test_opt` all passed, 88/0](../../../../../runs/20261223T234444Z-laptop-02-amended-clang/summary.md)
- Air (no run record; local): `make -C opt test` and `test-ubsan test-cmaes-cobyla-ubsan`, `test_opt` all passed, 88/0.
- Air: `-O2` 88/0 and UBSan + libgmalloc 88/0, run locally. Reference COBYLA numbers: SciPy 1.10.1 on laptop-01 (script inline in the request).
