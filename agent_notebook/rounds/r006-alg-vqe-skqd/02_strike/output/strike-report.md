# r006 02_strike report: `hyq_vqe` + `hyq_skqd` (Claude Opus Hitman)

`hyq_vqe` (`alg/src/vqe.c`) and `hyq_skqd` (`alg/src/skqd.c`) are implemented against the frozen `HYQ_ABI = 3` headers.

The kill gate in `alg/tests/test_vqe_skqd.c` gives **68 checks / 0 failures** in every configuration:

- the Air with clang UBSan + libgmalloc/MallocScribble (Air ASan is broken);
- laptop-01 with gcc, normal and ASan+UBSan;
- laptop-02 with clang, normal and ASan+UBSan.

The numbers are identical across hosts up to the last digits of the 1e-14 residuals. Root `ctest` on laptop-02 passes 8/8, including `alg_vqe_skqd_kill_gate` and `alg_vqls_kill_gate`. `check_boundaries.py` and `links.py` are clean, and no banned words appear in `alg/`.

## Implementation summary

### `hyq_vqe`
- **Optimizer.** The optimizer is borrowed and never destroyed. The test calls `opt->best` after `vqe->destroy` (borrow check).
- **Input handling.** Caller inputs are deep-copied. Duplicate `(x, z)` terms are merged with a sort. Identity terms are moved into `E_const`.
- **Three request modes, all `HYQ_AVERAGES` with `fold = 1`:**
  - exact mode: 1 item per point, `obs = H_non_id`;
  - greedy QWC cliques: `C` contiguous items per point, with a `SDG`-then-`H` tail for Y and `H` for X, and rotated terms `{0, x|z, c}`;
  - per-term mode.
- **Identity-only H.** This returns `E_const` without issuing any request.
- **Final evaluation.** When `ask` returns `HYQ_DONE`, the algorithm calls `opt->best` and evaluates that point once more. The report carries that energy and theta. `converged = opt_done`.

### `hyq_skqd`
- **Request.** One `HYQ_COUNTS` request of `K` items. Item `k` is `ref_prep` followed by `k * trotter_steps` first-order Trotter slices of `HYQ_PAULI_ROT`, with `shift = 2 tau c_t` and identities skipped. The `K` circuits are prefixes of one op array.
- **Subspace `S`.** Bitstrings are filtered by the symmetry rules. The reference determinant is added when `ref_prep` is only X/Z/RZ. The result is sorted and deduplicated. An empty `S` gives `HYQ_E_NUMERIC`.
- **Projected `H_S`.** Elements use `P|b> = i^{nY} (-1)^{popc(z&b)} |b^x>` with a binary search in `S`.
  - When `|S| <= 64`: cyclic Jacobi, either real or the real block `[[A, -B], [B, A]]` when an odd-Y term exists.
  - When `|S| > 64`: seeded complex Lanczos, `m = min(|S|, 80)`, 2-pass full reorthogonalization, and Jacobi on the tridiagonal matrix.
- **Report.** `{E, |S|}`, with `error = ||(H - E) psi_S||_2` computed over the full space by sort-aggregation (no `2^n` allocation).

## Kill-gate results (identical on all hosts)

| Gate | Threshold | Result |
|---|---|---|
| VQE 4Q dimerized chain, exact mode | beats the equal-budget random control by at least 4x; `E >= E0` | E0 -5.784556, trained -5.751208 (err 3.34e-2) after 1201 circuits; the random control's best of 1201 gives -3.994402 (err 1.79). That is **53x** lower error. |
| VQE QWC vs per-term at 2000 shots/group | strictly fewer circuits and shots | 603 circuits / 1.206e6 shots vs 2613 / 5.226e6: **3 cliques vs 13 merged terms** per point. E -5.7355 ± 0.0177 vs -5.7181 ± 0.0256. Neither run sets SYNTHETIC. |
| VQE through `hyq_zne_new(hyq_readout_fix_new(...))` | `HYQ_FLAG_MITIGATED` | pass |
| VQE identity-only H (1.7 + 0.3) | E = 2 with no circuits | pass, both exact and with shots |
| SKQD 8Q spinful dimerized chain, 2 up + 2 down, sector 36 | <= 1e-4 Ha | err -9.5e-15, resid 1.1e-14 (K = 8, dt = 1.0, 1000 shots/step) |
| SKQD 12Q spinless dimerized t-V chain at half filling, sector **924**, V = 10 | <= 1e-3 Ha, and at least 10x below the equal-\|S\| sector-matched random control | **err 1.85e-4 Ha with \|S\| = 438 < 924.** The control's mean err is 1.89 Ha, so SKQD is **10200x** better. |
| Odd-Y chiral `X0Y1 - Y0X1` | -2 within 1e-12 | -2.000000000000000 |
| Complex Peierls chain, 6Q, sector 9 (dense path) | variational; exact on the full sector | exact, resid 3.9e-15 |
| Complex Peierls chain, 10Q, sector 100 (**Lanczos path**, \|S\| > 64) | exercises Lanczos; exact on the full sector | \|S\| = 100, exact to 1e-12, resid 5.9e-14 |
| Errors | empty S, `shots_per_step = 0`, item status < 0, mismatched request id, all validation | pass. Status < 0 gives `HYQ_E_BACKEND` with no payload dereference (the fault backend sends NULL payloads); a mismatched id gives `HYQ_E_ARG`. |

The 12Q settings are `krylov_dim = 10`, `dt = 1.5`, `trotter_steps = 4`, `shots_per_step = 3000`, `seed = 4`, with a CDW reference (X on the odd sites) and one rule (`0xFFF`, popcount 6).

## Disclosures

1. **8Q is not a subspace test.** With these settings the samples cover the whole 36-state sector, so the 8Q result is effectively exact diagonalization. The real subspace test is the 12Q case, which uses 438 of 924 states.
   - The brief's defaults (K = 6, dt = 0.25) reached only 34/36 states with err 1.0e-2. That fails 0.1 mHa, so K and dt were raised.
2. **The 12Q benchmark changed.** A first attempt used a spinful Hubbard chain with L = 6 and 3 up + 3 down (sector 400). It needed about 370+ of 400 states to reach 1 mHa, so an equal-\|S\| control would have been nearly the full sector. I considered that gate dishonest and dropped it.
   - The spinless t-V chain (sector 924, inside the brief's 225–924 range) was chosen with a parameter sweep over V ∈ {6, 10}, K ∈ {8, 10, 12}, dt ∈ {0.5, 1.0, 1.5} and shots ∈ {3000, 10000, 30000}.
   - The chosen point is not the best in the sweep. K = 8 with 10000 shots gives \|S\| 524 and err 6.6e-5. I picked the point that keeps \|S\| at about half the sector.
3. **12Q residual.** The full-space residual for 12Q is 7.2e-2. That is expected, because the subspace ground state is not an eigenstate of the full H. It is reported as `error` without being hidden.
4. **VQE energy error.** The VQE trained-energy error is 3.3e-2 Ha with SPSA. The brief asks only that VQE beat the equal-budget random control, which it does by 53x. It does not reach chemical accuracy at this budget.
5. **VQE mismatch test needs a fresh optimizer.** After the status-fault test, the borrowed SPSA is left mid-ask, and a second `ask` is an SPSA error. The mismatch test therefore uses a fresh optimizer. This is a caller-side property of borrowing: a faulted VQE leaves its optimizer in whatever state the last ask/tell left it.

## Runs

- [laptop-01 gcc, normal + ASan+UBSan](../../../../../runs/20261223T204804Z-laptop-01-strike-asan-gcc/summary.md)
- [laptop-02 clang, normal + ASan+UBSan](../../../../../runs/20261223T204824Z-laptop-02-strike-asan-clang/summary.md)
- [laptop-02 root ctest 8/8](../../../../../runs/20261223T204834Z-laptop-02-strike-root-ctest/summary.md)
- Air: clang UBSan + libgmalloc, 68/0, run locally.
