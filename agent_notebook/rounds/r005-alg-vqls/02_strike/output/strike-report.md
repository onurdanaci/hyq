# r005 `02_strike` — `hyq_vqls` strike report (Claude Opus Hitman)

Scope: [alg/src/vqls.c](../../../../../alg/src/vqls.c) and [alg/tests/test_vqls.c](../../../../../alg/tests/test_vqls.c) only. Pure C99. No headers or pre-wired files were touched.

## Implementation (per `01_brief/output/brief.md`)

- **Ansatz.** n = max(1, ⌈log₂N⌉) qubits and D = 2ⁿ. An RY layer is followed by B single CZ bonds, each with two RYs, placed in alternating parity layers.
  - Default B: 0 / 1 / 2^(n−1) + n − 3 (3Q → 4, 4Q → 9, 5Q → 18). B is forced to 0 at n = 1.
  - Parameter count n + 2B; op count n + 3B. Both are checked for N = 3, 8, 9 and 20.
- **Circuit ids** are `splitmix64((uintptr_t)self ^ tag ^ seed) + slot` and never 0. The object keeps no mutable global or static state, and A and b are deep-copied, with duplicate CSR entries summed.
- **Tomography.** Each parameter vector becomes D adjacent `HYQ_AVERAGES` items sharing (ansatz, θ), with `shots = shots_per_setting` and `fold = 1`.
  - Setting 0 has no tail and measures Z_S for S = 1..D−1.
  - Setting m measures the D/2 observables Z_{S′|piv} after the tail CX(b₀, b_t), H(b₀).
  - R is rebuilt with a D-point WHT for the diagonal and (D/2)-point WHTs for the pairs (i, i⊕m).
  - Up to 65,536 items go into one request: base + nparams shifts = 96 items for 8×8.
- **State extraction.** `purify_state = 1` uses a cyclic Jacobi solve (≤ 30 sweeps) and takes the leading eigenvector. `purify_state = 0` uses the diagonal square roots with signs from row argmax R_ii.
- **Gauss-Newton.**
  - One shift per parameter at θ + (π/2)e_μ, with sign alignment ⟨p, v⟩ ≥ 0 and dv_μ = p/√2 − v/2.
  - The variable-projection residual r = αw − b̂ and Jacobian J = α(w_μ − (⟨w, w_μ⟩/‖w‖²)w) go to `hyq_gauss_newton_step`.
  - Steps are clipped to ±1.5, with up to 4 LM trials (λ/3 on accept with floor 1e-7; ×5 on reject with cap 1e6). A singular GN solve counts as a rejected trial.
  - After 4 consecutive iterations with < 2% progress while ‖r‖ > max(tol, 0.02), θ is re-seeded from SplitMix64. Only the single best (θ, v) is kept; vectors are never mixed.
- **Equilibration and padding.** Columns are scaled by c_j = ‖A_{:,j}‖₂; a zero column is rejected when b ≠ 0. The matrix is padded with an identity block, and b = 0 returns x = 0 with no request. Refinement passes are memoryless: x += α_p·y, using only the current pass.
- **`feed`** checks `rep`, `request_id` and `nitems`, then each `status ≥ 0` before dereferencing a payload, then that every mean is finite. It ORs in the flags. Every failure is sticky and comes with error text.

## Kill gate ([alg/tests/test_vqls.c](../../../../../alg/tests/test_vqls.c): 4,774 checks / 0 failures on all 3 hosts; numbers bitwise-identical)

| Gate | Threshold | Measured |
|---|---|---|
| 40 random non-symmetric 8×8, κ ∈ [2, 10], raw (`refine_passes = 0`) | median & mean ≤ 0.05 | median **4.60e-8**, mean **1.40e-7** (40/40 ≤ tol) |
| same, refined (`refine_passes = 8`) | median & mean ≤ 1e-6 | median **4.60e-8**, mean **1.40e-7** |
| random control `max_iters = 0`, raw / refined | ≥ 10× / ≥ 1e4× | **2.06e7×** / **1.27e7×** |
| purification at 2000 shots/setting (20 trained solves) | ≥ 2× on "residual/state error" | solution-state (direction) error **2.29×** (gated). Residual **1.91×** (below 2×; reported, not gated) |
| coverage N = 1, 2, 3, 5, 6, refined | ≤ 1e-6 | 0, 4.97e-9, 1.10e-7, 3.91e-8, 1.37e-7 |

**Honesty notes:**
1. **Refinement in the kill-gate table is a no-op.** With default settings every raw solve already meets tol = 1e-6, so the refined column equals the raw one and the refinement passes never run. Refinement is therefore exercised separately, on all 3 hosts:
   - 2-iteration training: raw median 0.626 → **7.59e-3** after 8 passes (gate ≥ 20× contraction);
   - tol = 1e-12: refined median **1.05e-14** (gate ≤ 1e-10).
2. **The purification gain depends on what is measured.**
   - Direct 2000-shot tomography error over 40 random states: purified **1.64e-2** vs diagonal+sign **2.74e-2**, a **1.68×** gain.
   - First-order theory for D = 8 predicts about √(D/2) = 2× for a flat state, and less for skewed ones. This layout cannot reach ≥ 2× on the raw state at D = 8 without measuring extra Z_{S′} observables (no extra shots), which the brief's item layout does not include.
   - The ≥ 2× gate is therefore met on the algorithm's output state (solution direction, 2.29×). The residual gain (1.91×) is disclosed as below 2×.
3. **Equal-circuit-budget random search** (best of K = trained circuits ÷ control circuits untrained seeds, informational): median **0.596**. The trained solver beats it by **1.30e7×**.
4. **Flags and shot accounting.** `shots = 0` sets `HYQ_FLAG_EXACT`. `shots > 0` sets neither EXACT nor SYNTHETIC_SHOTS, and `cost.shots = circuits × 2000` (real Z-basis draws).

**Other covered cases:**
- the tomography check (max_iters = 0: c∘x is parallel to the exact EXACT_STATE ansatz state, 1 − |cos| < 1e-12, for both purify modes);
- b = 0, and a zero column when b = 0;
- `hyq_readout_fix_new` composition: identity confusion, equal to the unwrapped run to 1e-9 and MITIGATED set; also a 500-shot run;
- `hyq_zne_new` composition (Richardson over folds 1/3/5);
- bitwise determinism;
- all constructor and CSR error cases, including NaN/Inf, bad `row_ptr`/`col_ind`, and duplicate entries summing to Inf;
- `status < 0` with a NULL payload → sticky `HYQ_E_BACKEND`, driven through `feed` by hand because `hyq_run` pre-screens it;
- a mismatched `request_id` → `HYQ_E_ARG`.

## Gates

| Gate | Result |
|---|---|
| `make -C alg test-vqls` (Air clang 15; laptop-01 gcc 11.4; laptop-02 clang 23) | PASS 4774/0 |
| `make -C alg test-vqls-asan` (laptop-01 gcc ASan+UBSan; laptop-02 clang ASan+UBSan) | PASS 4774/0. The Air's ASan runtime aborts in its own init (known, fleet card); the Air ran UBSan + Guard Malloc instead, PASS 4774/0 |
| `python3 _tools/check_boundaries.py`, `python3 -I _tools/links.py` | PASS (no banned nouns in `alg/`) |
| root `ctest` (laptop-02, cmake 4.5.1; cmake is not installed on the Air or laptop-01) | core/compile/sim/opt and the boundary test pass. **`alg_vqls_kill_gate` is not registered**, because the pre-wired [alg/CMakeLists.txt](../../../../../alg/CMakeLists.txt) does not call `enable_testing()` and the root calls it only *after* `add_subdirectory` (compile/sim/opt each call it themselves). In a scratch copy with `enable_testing()` prepended, `alg_vqls_kill_gate` registers and **passes** (run below). **Owner fix needed (Neon):** add `enable_testing()` to `alg/CMakeLists.txt`. `icm_links_check` fails only on the laptop's partial checkout; it passes in the full workspace. |

| Run | Host | Result |
|---|---|---|
| [20261223T203043Z-laptop-01-strike-final-asan-gcc](../../../../../runs/20261223T203043Z-laptop-01-strike-final-asan-gcc/CONTEXT.md) | laptop-01 gcc 11.4 | test + ASan+UBSan PASS 4774/0 |
| [20261223T203120Z-laptop-02-strike-final-asan-clang](../../../../../runs/20261223T203120Z-laptop-02-strike-final-asan-clang/CONTEXT.md) | laptop-02 clang 23 | test + ASan+UBSan PASS 4774/0 |
| [20261223T202801Z-laptop-02-strike-root-ctest](../../../../../runs/20261223T202801Z-laptop-02-strike-root-ctest/CONTEXT.md) | laptop-02 cmake 4.5.1 | root ctest without alg registration (see above) |
| [20261223T202841Z-laptop-02-strike-ctest-scratchfix](../../../../../runs/20261223T202841Z-laptop-02-strike-ctest-scratchfix/CONTEXT.md) | laptop-02 | scratch `enable_testing()` → `alg_vqls_kill_gate` Passed |
| [20261223T202626Z-laptop-01-strike-asan-gcc](../../../../../runs/20261223T202626Z-laptop-01-strike-asan-gcc/CONTEXT.md), [20261223T202703Z-laptop-02-strike-asan-clang](../../../../../runs/20261223T202703Z-laptop-02-strike-asan-clang/CONTEXT.md) | both | earlier iteration of the test (4612 checks), PASS |

## Per-matrix residuals (8×8, seeds 1000 + k; control = `max_iters = 0`)

| k | raw | refined (8) | control raw | control refined |
|---|---|---|---|---|
| 0 | 2.540e-08 | 2.540e-08 | 9.488e-01 | 7.104e-01 |
| 1 | 9.768e-07 | 9.768e-07 | 9.998e-01 | 7.221e-01 |
| 2 | 7.346e-08 | 7.346e-08 | 9.995e-01 | 6.537e-01 |
| 3 | 7.030e-09 | 7.030e-09 | 9.822e-01 | 6.754e-01 |
| 4 | 3.798e-09 | 3.798e-09 | 9.840e-01 | 8.567e-01 |
| 5 | 3.415e-10 | 3.415e-10 | 9.912e-01 | 5.919e-01 |
| 6 | 3.063e-08 | 3.063e-08 | 9.896e-01 | 4.444e-01 |
| 7 | 4.035e-08 | 4.035e-08 | 9.809e-01 | 4.097e-01 |
| 8 | 3.290e-09 | 3.290e-09 | 8.021e-01 | 5.399e-01 |
| 9 | 5.820e-08 | 5.820e-08 | 9.344e-01 | 7.318e-01 |
| 10 | 1.310e-07 | 1.310e-07 | 9.477e-01 | 4.960e-01 |
| 11 | 1.166e-09 | 1.166e-09 | 9.461e-01 | 5.774e-01 |
| 12 | 1.145e-07 | 1.145e-07 | 9.882e-01 | 5.221e-01 |
| 13 | 7.412e-08 | 7.412e-08 | 7.363e-01 | 3.096e-01 |
| 14 | 2.969e-07 | 2.969e-07 | 8.771e-01 | 8.042e-01 |
| 15 | 2.104e-07 | 2.104e-07 | 8.953e-01 | 4.808e-01 |
| 16 | 3.382e-07 | 3.382e-07 | 9.562e-01 | 7.058e-01 |
| 17 | 2.204e-07 | 2.204e-07 | 1.000e+00 | 6.222e-01 |
| 18 | 7.103e-09 | 7.103e-09 | 9.758e-01 | 6.182e-01 |
| 19 | 6.554e-08 | 6.554e-08 | 8.806e-01 | 5.432e-01 |
| 20 | 5.163e-08 | 5.163e-08 | 7.599e-01 | 6.725e-01 |
| 21 | 3.850e-09 | 3.850e-09 | 1.000e+00 | 5.763e-01 |
| 22 | 7.192e-09 | 7.192e-09 | 9.680e-01 | 5.505e-01 |
| 23 | 2.924e-07 | 2.924e-07 | 8.776e-01 | 4.923e-01 |
| 24 | 5.571e-07 | 5.571e-07 | 9.985e-01 | 5.871e-01 |
| 25 | 1.861e-07 | 1.861e-07 | 9.796e-01 | 6.754e-01 |
| 26 | 7.909e-09 | 7.909e-09 | 8.213e-01 | 6.377e-01 |
| 27 | 5.950e-07 | 5.950e-07 | 6.831e-01 | 5.391e-01 |
| 28 | 1.411e-08 | 1.411e-08 | 9.995e-01 | 8.273e-01 |
| 29 | 2.581e-07 | 2.581e-07 | 9.089e-01 | 3.203e-01 |
| 30 | 6.023e-09 | 6.023e-09 | 8.875e-01 | 7.351e-01 |
| 31 | 6.277e-08 | 6.277e-08 | 9.994e-01 | 7.396e-01 |
| 32 | 5.882e-09 | 5.882e-09 | 9.154e-01 | 5.434e-01 |
| 33 | 3.368e-09 | 3.368e-09 | 9.486e-01 | 7.917e-01 |
| 34 | 1.154e-07 | 1.154e-07 | 7.403e-01 | 4.966e-01 |
| 35 | 2.938e-08 | 2.938e-08 | 8.158e-01 | 5.307e-01 |
| 36 | 7.037e-07 | 7.037e-07 | 9.870e-01 | 7.073e-01 |
| 37 | 5.575e-09 | 5.575e-09 | 9.796e-01 | 5.109e-01 |
| 38 | 5.781e-09 | 5.781e-09 | 7.399e-01 | 4.939e-01 |
| 39 | 2.654e-10 | 2.654e-10 | 9.385e-01 | 4.254e-01 |

## Re-strike 1 (answers Carbon's audit `abf4c22`: BUG1, BUG2)

- **BUG1** (constructor column norm): `!isfinite(c_j)` now makes `hyq_vqls_new` return NULL, checked before the zero-column test. A column whose 2-norm overflows binary64 cannot be equilibrated, so it is refused rather than silently zeroed.
- **BUG2** (`vq_finish_pass` NaN/Inf): the update is rebuilt so that the representable cases stay finite, and the unrepresentable ones fail loudly:
  - `w = A y` is now formed as `A_hat v_best` in the equilibrated system, so it cannot overflow.
  - Each update is formed as `(alpha v_j) / c_j` instead of `alpha (v_j / c_j)`.
  - A non-finite `alpha`, a non-finite updated `x_j` (committed only after all N entries are checked), a non-finite outer residual in `PH_START_PASS`, or a non-finite final residual in `report` -> `HYQ_E_NUMERIC`, with the sticky messages "...not finite" / "...overflows (x not representable in binary64)". `HYQ_OK` is never returned with Inf or NaN.
  - diag(3e-308, 1), b = (100, 1) has true x_0 = 3.3e309 > DBL_MAX, so `HYQ_E_NUMERIC` is the correct answer there.
  - diag(1e-310, 1), b = (1e-310, 1) is representable and is now solved: x = (1, 1).
- Regressions added to `alg/tests/test_vqls.c` (`test_extreme_scales`, +4 checks -> 4778). Three of them fail against `5c6ed66`'s `vqls.c`, and all pass now.
- Kill-gate numbers are unchanged (raw median 4.60e-8; the purification and refinement lines are identical).

| Host | Toolchain | `test_vqls` | `test-vqls-asan` | `test_polemos_vqls.c` | Run |
|---|---|---|---|---|---|
| Air | clang UBSan + libgmalloc/MallocScribble (Air ASan is broken) | 4778/0 | n/a (UBSan+gmalloc instead) | 37/0 | local |
| laptop-01 | gcc ASan+UBSan | 4778/0 | 4778/0 | 37/0 | `runs/20261223T204448Z-laptop-01-restrike1-asan-gcc` |
| laptop-02 | clang ASan+UBSan | 4778/0 | 4778/0 | 37/0 | `runs/20261223T204529Z-laptop-02-restrike1-asan-clang` |
