# `r024b-ising-linear-lns` — `01_brief` (Assigned to Claude Opus Hitman)

- **Strike order:** Execute immediately after pushing `r024a` (while Carbon audits `r024a`), commit & push when `pass:`, then proceed directly to `r024c`.
- **Sibling Track Firewall:** Zero edits to `include/hyq/*`, `libhyq`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`, `cal/`, `py/hyq/`. `include/qising/solvers.h` includes `"qising/core.h"` ONLY. Zero banned words (`epanet|wntr|pump|molecule|orbital`). Never stage the 6 dirty `.gitkeep`s; never touch `snellius`.
- **Owned Deliverables:**
  - `include/qising/solvers.h`
  - `ising/src/krylov_ref.cpp`, `ising/src/linsolver.cpp`, `ising/src/discrete_ls.cpp`, `ising/src/lns.cpp`
  - `ising/tests/test_ising_solvers.c`
  - Build registrations in `ising/Makefile`, `ising/CMakeLists.txt`, root `Makefile`, root `CMakeLists.txt` (`libqising.{dylib,so}`).
- **Inputs (<= 4):** `include/qising/core.h`, `ising/Makefile`, `_tools/check_boundaries.py`, `_shared/traps.md` (`#2/#30/#32`).

## 1. Exact C99 ABI (`include/qising/solvers.h`)
- Opaque handle `qising_linsolver_t` with Phase 1 `qising_linsolver_analyze_csr(solver, n_rows, n_cols, row_ptr, col_ind)` (caches symbolic structure + embedding hook) and Phase 2 `qising_linsolver_solve_csr(solver, values, b, x_inout, use_initial_guess, stats_out)` (never mutates `const` inputs!).
- Enums: `QISING_MATRIX_{GENERAL=0, SPD=1}`, `QISING_PRECOND_{NONE=0, JACOBI=1, IC0=2}`, `QISING_ENC_{BALANCED_BINARY=0, EQUAL_WEIGHT=1}`.
- `qising_linsolve_options_t` (`struct_size`, LP64 aligned, `*_init()` defaults): `inner_sample_opts`, `matrix_type`, `precond`, `encoding`, `bits_per_var` (`BALANCED_BINARY`: **`2 <= B <= 53`**, reject `B < 2` or `B > 53` with `QISING_E_ARG`!; `EQUAL_WEIGHT`: `B >= 1`), `max_outer_iters` (default `20`), `rel_tol` (default `1e-10`), `atol` (default `0.0`), `use_line_search` (default **`0`**, discrete trust-region acceptance; opt-in `1` stamps `QISING_FLAG_LINE_SEARCH` for Trap `#2` honesty!), `factored_cuda_sb` (default `0`, wired in `r024c`).
- `qising_linsolve_stats_t`: `status` (`0`=converged, `1`=max_iters, `<0`=error), `outer_iters`, `flags`, `rel_residual`, `final_box_delta`, `min_ising_energy`, `mean_accept_rate`, `wall_time_sec`, `num_logical_spins`, `num_couplers`.
- Additional entry points: `qising_solve_binary_least_squares_csr(ctx, n_rows, n_cols, row_ptr, col_ind, values, b, l0_penalty, opts, x_binary_out, residual_norm_out, samples_out)` and `qising_solve_bqm_lns(ctx, full_bqm, subproblem_size, max_lns_iters, sub_opts, best_out)`.

## 2. Exact Math & Numerical Hardening
- **SPD Ritz vs General LS:** Never form $A^T A$ on `QISING_MATRIX_SPD` ($\frac{1}{2}x^T A x - b^T x$ preserves $\kappa(A)$ and 1-hop CSR sparsity). General/rectangular uses $\frac{1}{2}\|Ax - b\|_2^2$.
- **Mandatory `QISING_BACKEND_REF_KRYLOV_FP64` (`krylov_ref.cpp`):** FP64 PCG (SPD) and CGLS (General) sharing the exact same Jacobi / `IC(0)` preconditioner & CSR workspace (stamps `QISING_FLAG_EXACT_REF`). On `IC(0)` pivot breakdown, retry with Manteuffel diagonal shift $A + \alpha\operatorname{diag}(A)$ (up to 6 doublings, stamp `QISING_FLAG_IC0_SHIFTED`) or Jacobi fallback; return **`QISING_E_NUMERIC`** immediately on any non-positive curvature $p^T A p \le 0$ ($p \neq 0$). Never form dense $L^{-1} A L^{-T}$ for QUBO; keep `IC(0)` for `REF_KRYLOV_FP64` / outer smoothing and use sparsity-preserving Jacobi equilibration on QUBO.
- **Exact Invariant-$J$, $h^{(k)}$, $E_0^{(k)}$ Encoding (`linsolver.cpp`):**
  - Parameterize $u_p = c + \sum_{a=0}^{B-1} w_a s_{p,a}$ ($\alpha(p,a) = pB + a$):
    - `BALANCED_BINARY` ($2 \le B \le 53$): $c = -2^{-B}, w_0 = -\frac{1}{2}, w_a = 2^{-(a+1)}$ ($a=1..B-1$; exact `0.0` at all-`-1`).
    - `EQUAL_WEIGHT` ($B \ge 1$): $c = 0.0, w_a = 1/B$ (unit coupler ratio; exact ternary `{-1,0,+1}` at `B=2`).
  - Assemble $J$ **once per solve** at $t = 0$ ($J_{\alpha(p,a),\alpha(p,b)} = A_{pp} w_a w_b$ for $a<b$, $J_{\alpha(p,a),\alpha(q,b)} = A_{pq} w_a w_b$ for $p<q$); update **only** $h^{(k)}$ and $E_0^{(k)}$ on $t \ge 1$ via `qising_bqm_update_linear_and_offset`:
    - $h_{\alpha(p,a)}^{(k)} = w_a \big(c \sum_q A_{pq} - r_p^{(k)}/\Delta_k\big)$
    - $E_0^{(k)} = \frac{1}{2} c^2 \sum_{p,q} A_{pq} + \frac{1}{2}(\sum_a w_a^2)\sum_p A_{pp} - c \sum_p r_p^{(k)}/\Delta_k$.
  - Zero-RHS check **before** division: $\|r^{(0)}\|_2 \le \text{atol} + \text{rtol}\|b\|_2 \implies$ `converged=1, outer_iters=0, rel_residual=0.0`.
  - Cauchy initial box $\Delta_0 = \max(\alpha_{\text{cauchy}}\|g_0\|_\infty, \text{rel\_tol}\|\hat{b}\|_\infty)$. Default discrete acceptance (`use_line_search = 0`): accept $x^{(k+1)} = x^{(k)} + \Delta_k u^{(k)}$ iff $\tilde{f}_k(u^{(k)}) < 0$ (recomputing $r = b - Ax$ directly); else reject and halve $\Delta_k$. Optional `use_line_search = 1` sets `QISING_FLAG_LINE_SEARCH`.
- **Binary/$L_0$ Least Squares (`discrete_ls.cpp`):** Exact QUBO/Ising assembly of $\frac{1}{2}\|Ax - b\|_2^2 + \lambda\|x\|_0$ with QPBO roof-duality presolve.
- **LNS Decomposer (`lns.cpp`):** Initialize incumbent $s_{\text{best}}$ locally, select $k \le \text{subproblem\_size}$ neighborhood via frustrated-spin / high-gain BFS, fold complement spins into $\tilde{h}$ and $\tilde{E}_0$, splice improved sub-solution, polish once when `OPTIMIZE`.

## 3. Kill Gates & 3-Host Verification (`ising/tests/test_ising_solvers.c`)
1. Exact algebraic identity $|E_{\text{Ising}}(s) - \tilde{f}_k(u(s))| < 10^{-12}$ on random $s$ for `BALANCED_BINARY` ($B \in \{2, 4, 6\}$, confirming $B=1 \to \texttt{QISING\_E\_ARG}$) and `EQUAL_WEIGHT` ($B \in \{1, 2, 4\}$).
2. SPD 2D Poisson / anisotropic CSR converges to `rel_residual <= 1e-8` (and monotonic non-increasing residual!), **beating equal-budget random-spin control (Trap `#2`)**; side-by-side benchmark table vs `REF_KRYLOV_FP64` on the identical preconditioner.
3. Zero-RHS short-circuits at `outer_iters == 0` with `rel_residual == 0.0`; indefinite/non-SPD $A$ returns `QISING_E_NUMERIC`; nonsymmetric general $A$ converges cleanly.
4. Planted binary/$L_0$-sparse compressed-sensing recovery succeeds (`exact` support match + QPBO vars fixed); LNS improves over random & single-shot truncated baseline on $N = 200$ sparse Ising with `subproblem_size = 40`.
5. Clean ASan/UBSan/LSan on Air, `laptop-01`, and `laptop-02`; `check_boundaries.py` `pass`; `links.py` `0 broken`.
