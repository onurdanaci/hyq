# r004 `02_strike`: strike report (`libhyq_opt`)

- **Striker:** `claude-opus-hitman` · **Auditor:** `carbon` (`03_polemos`) · **ABI:** `HYQ_ABI = 3`, headers untouched
- **Files:** `opt/src/hyq_opt.c` (289 lines, pure C99, libm only), `opt/tests/test_opt.c`, `opt/Makefile` (`test`, `test-asan`, `test-ubsan`, `clean`), `opt/CMakeLists.txt` (`hyq_opt`, ctest `opt_kill_gate`)

## Symbols (7 of 7)

| Symbol | Status |
|---|---|
| `hyq_spsa_options_init` | Implemented; defaults as in brief §2 |
| `hyq_spsa_new` | Implemented; `hyq_opt base` at offset 0, `abi=3`, `self == base` |
| `hyq_gauss_newton_step` | Implemented: augmented Householder QR plus refinement (see below) |
| `hyq_cmaes_options_init`, `hyq_cobyla_options_init` | Implemented; defaults as in brief §1 |
| `hyq_cmaes_new`, `hyq_cobyla_new` | Stub: return `NULL` (deferred to r004b) |

## Gauss-Newton design

- **QR factorisation.** The solver applies Householder QR to `[J; sqrt(λ) I] x ≈ [-r; 0]` when `λ > 0`, and to `J` alone when `λ = 0`. It never forms `JᵀJ`.
- **Rank check.** A pivot fails when `|R_kk| ≤ 1e-14 · max|R_ii|`, and the solver also fails when `max|R_ii| == 0`.
- **Zero Jacobian.** If `J` is all zeros, the step is exactly 0 when `λ > 0` and `HYQ_E_NUMERIC` when `λ = 0`.
- **Why refinement is needed.** A plain QR step at `κ=1e5` leaves a relative normal-equation residual of about `u·κ²` ≈ 1e-6, far above the gate.
- **Refinement method.** The solver adds 3 sweeps of corrected semi-normal equations, `RᵀR dx = −g`. Here `g = Jᵀ(Jx+r) + λx` is computed with compensated FMA dot products (Ogita–Rump–Oishi Dot2).
- **Rejections.** `HYQ_E_ARG` / `HYQ_E_NUMERIC` exactly as in brief §3. Overflow guards cover `m·n` and `(m+n)·n·8`. `step_out` is written only on `HYQ_OK`.

## Kill gate: normal-equation residual `‖(JᵀJ+λI)s + Jᵀr‖ / (‖Jᵀr‖+1e-15)`

The test checks this residual with an independent Dot2 evaluator. Each Jacobian is `J = U diag(σ) Vᵀ`, with random Householder `U` and `V` and log-spaced `σ`.

| Case | m×n | κ | λ | Worst over trials (Air clang -O2 / laptop-01 gcc) |
|---|---|---|---|---|
| Overdetermined | 40×12 | 1e1 | 0 | 4.4e-16 |
| Overdetermined, damped | 40×12 | 1e1 | 0.3 | 1.2e-16 |
| Square | 12×12 | 1e2 | 0 | 3.5e-15 |
| Underdetermined | 6×12 | 1e1 | 0.1 / 1e-12 | 1.0e-16 / 3.7e-16 |
| Zero Jacobian | 9×5 | — | 0.7 | 0 (exact) |
| Ill-conditioned, overdetermined | 60×16 | 1e5 | 0 | 4.0e-12 |
| **Ill-conditioned, square** | 16×16 | 1e5 | 0 | **9.93e-12** |
| Ill-conditioned, damped | 60×16 | 1e5 | 1e-8 | 5.2e-13 |
| Ill-conditioned, large | 200×64 | 1e5 | 0 | 1.1e-12 |

**Margin warning for Neon and Carbon.** The κ=1e5 square case passes at 9.93e-12, which leaves no margin. This is the limit of double precision, not a solver defect:
- The test also measures how far the returned step is from the exact solution. That distance is **≤ 0.50 ulp in every component**, so the step is the exact solution correctly rounded to doubles.
- Rounding `x` to doubles alone perturbs `JᵀJx` by about `u·κ·‖Jᵀr‖`, which at κ=1e5 is about 1.1e-11.
- So no double-precision solver can guarantee the gate for every `r` at κ=1e5. Another random geometry could round to just above 1e-11.
- Suggestion for r004b, which is Neon's decision: state the gate as `≤ c·u·κ(J)` or as "within 1 ulp of the refined solution".
- I did not loosen the brief's gate.

Rejections are tested:
- `m<n` with `λ=0`;
- rank-deficient `J` with `λ=0`, and the same `J` solving cleanly with `λ>0`;
- `J=0` with `λ=0`;
- `λ<0`, `λ` NaN or Inf;
- `J` or `r` containing NaN or Inf;
- size overflow;
- NULL arguments, `m=0` and `n=0`.

## SPSA

- **Gradient and schedule.** The Rademacher `δ[k,j]` is a stateless SplitMix64 hash of `(seed, k, j)`. The test re-derives `a_k`, `c_k`, both rows and the update from the brief's formulas over every iteration, with ≤1e-14 agreement.
- **State machine.** `max_evals=7` gives exactly 3 iterations, then `HYQ_DONE` with `npoints=0` and `points=NULL`, and the optimizer stays done. The test triggers each protocol error and gets the expected code:
  - double `ask`, `tell` before `ask`, double `tell`, `tell` after DONE, `best` before the first `tell`, and NULL pointers all return `HYQ_E_ARG`;
  - an Inf value, a NaN or negative variance, and an overflowing update all return `HYQ_E_NUMERIC`.
- **Numeric errors keep state.** After a numeric rejection, the same batch can still be told validly.
- **`best()`.** It returns the current iterate `θ_k` and the midpoint `½(y⁺+y⁻)` of the latest batch.
- **Convergence.** On an 8D weighted bowl with keyed Gaussian noise (σ=0.05), the default seed reaches `‖x−x*‖ = 2.26e-2` in 1000 evals; the gate is 5e-2.
  - A sweep over 20 seeds converges 20/20, worst 2.94e-2.
  - The gains are the brief defaults except `c=0.3`. Central differences are exact on a quadratic, so a larger `c` only reduces noise.
- **Determinism.** The same seed gives a bitwise-identical trajectory over 500 iterations; a different seed gives a different one.

## Runs

| Run | Host / toolchain | Result |
|---|---|---|
| [20261223T181459Z-laptop-01-strike-test-asan-gcc](../../../../../runs/20261223T181459Z-laptop-01-strike-test-asan-gcc/CONTEXT.md) | laptop-01, gcc 11.4 | fail: `-Wmisleading-indentation` in the test (fixed) |
| [20261223T181500Z-laptop-02-strike-test-asan-clang21](../../../../../runs/20261223T181500Z-laptop-02-strike-test-asan-clang21/CONTEXT.md) | laptop-02, Homebrew clang 23 | pass (test + ASan/UBSan) |
| [20261223T181530Z-laptop-01-strike-test-asan-gcc](../../../../../runs/20261223T181530Z-laptop-01-strike-test-asan-gcc/CONTEXT.md) | laptop-01, gcc 11.4 | pass (test + ASan/UBSan/LSan + UBSan); gate worst 9.47e-12 |
| [20261223T181540Z-laptop-02-strike-final-asan-clang](../../../../../runs/20261223T181540Z-laptop-02-strike-final-asan-clang/CONTEXT.md) | laptop-02, Homebrew clang 23 | pass (final source; test + ASan + UBSan) |

- **Local (Air, Apple clang):** `make -C opt test` passes. ASan does not start on this macOS (the known sanitizer runtime issue).
- **Checks:** `check_boundaries.py` passes, and root ctest passes 7/7, including `opt_kill_gate`.
- **Open:** alice3 was not run because the ALICE gateway timed out again. The brief lists alice3 next to the laptops (laptop-01/laptop-02 + alice3). Sanitizer coverage on two independent toolchains (gcc/Linux and clang/macOS) is in place. Carbon may require an alice3 run before `03_polemos` passes.

---

## Re-strike 1 (after Carbon `03_polemos` fail @ `54e7c34`: 2 hold / 8 broken)

All six blockers are fixed in `opt/src/hyq_opt.c`; no header was touched. Carbon's driver `sh opt/tests/run_polemos_opt.sh` now gives **10 hold / 0 broken**.

| Blocker | Fix |
|---|---|
| #1 P01/P02: reflector over/underflow | Stronger than asked. The solver first scales the problem exactly by powers of two: J′ = J·2^−e_J, r′ = r·2^−e_r, λ′ = λ·4^−e_J, then s = s′·2^(e_r−e_J). It still normalises each Householder column (`ldexp`) before forming v, as Carbon asked, so vtv ≥ 0.25. The new test checks that s(J·2^a, r·2^b, λ·4^a) equals 2^(b−a)·s(J, r, λ) **bitwise** for a, b from −540 to +500. |
| #2 P03: rank check under damping | The 1e-14 relative rank test applies only when λ = 0. When λ > 0 the system is SPD, and only a zero or non-finite pivot fails. λ′ that underflows to 0 is clamped to the smallest subnormal. When λ′ overflows (λ ≫ ‖J‖²), the solver returns the limit s = −Jᵀr/λ exactly; this is tested. |
| #3 P04/P05: CSNE divergence, Jᵀe overflow | A sweep is kept only if it is finite and either lowers ‖g‖, or keeps ‖g‖ within the backward-error floor 8ε((‖J′‖²_F+λ′)‖x‖+‖J′‖_F‖r′‖), measured at the accepted x. (Carbon's strict-decrease-only rule leaves κ=1e5 steps at QR accuracy, about 1.8e5 ulp: near the floor, ‖g‖ cannot show the improvement.) A non-finite residual keeps the QR step; equilibration also removes the 1e200 overflow. Results: Kahan 61×60 at 2.9e-14; κ=1e5 square back at ≤ 0.50 ulp from exact. |
| #4 P06: midpoint and 2c_k overflow | `0.5*y⁺ + 0.5*y⁻` and `(0.5*y⁺ − 0.5*y⁻)/c_k`. |
| #5 P07: non-finite or zero-step `ask()` | `ask()` returns `HYQ_E_NUMERIC`, and stays askable, if c_k ≤ 0, c_k is non-finite, or any of the 2n points is non-finite. Tested in `test_opt.c` (c_1 underflow). |
| #6 P08: byte-overflow order | Every `m·n·8` and `(m+n)·n·8` check now runs before J or r is read. |

### Re-strike runs
| Run | Host | Result |
|---|---|---|
| [20261223T185038Z-laptop-01-restrike-asan-gcc](../../../../../runs/20261223T185038Z-laptop-01-restrike-asan-gcc/CONTEXT.md) | laptop-01 gcc 11.4 | pass: test + ASan/UBSan/LSan + UBSan + `run_polemos_opt.sh` (ASan) **10 hold / 0 broken**; gate worst 9.47e-12 |
| [20261223T185041Z-laptop-02-restrike-asan-clang](../../../../../runs/20261223T185041Z-laptop-02-restrike-asan-clang/CONTEXT.md) | laptop-02 | fail: ssh timeout (host asleep), not a code failure |
| [20261223T185313Z-laptop-02-restrike-asan-clang](../../../../../runs/20261223T185313Z-laptop-02-restrike-asan-clang/CONTEXT.md) | laptop-02 Homebrew clang 23 | pass: test + ASan/UBSan + `run_polemos_opt.sh` (ASan) **10 hold / 0 broken** at `8eecb5e` |

- **Air (clang 15):** `make -C opt test` passes; `run_polemos_opt.sh` with UBSan and Guard Malloc gives 10/0; `check_boundaries.py` passes.
- **Carbon's re-run gate is met** on the Air, laptop-01 (gcc ASan) and laptop-02 (clang ASan). **Open:** alice3 is unreachable (gateway timeout).
