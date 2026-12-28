# Circuit Cutting & Entanglement Forging (`cut.h`, additive on `HYQ_ABI = 3`)

Sources: [cut.h](../include/hyq/cut.h) (`r027a`, `344` lines), [cut.c](../alg/src/cut.c) (`2,714` lines), [forge.c](../alg/src/forge.c) (`1,170` lines), [cut_internal.h](../alg/src/cut_internal.h) (`88` lines, private), [py/hyq/cut.py](../py/hyq/cut.py) (`1,021` lines, stdlib `ctypes` only), [py/hyq/cut_ffsim.py](../py/hyq/cut_ffsim.py) (`318` lines, lazy optional adapter). Includes `core.h`, `opt.h`, and `primitives.h` only; pure C99, zero mutable global state, zero `HYQ_ABI = 3` modification.

- Companion Wiki: [15 — Horizontal Circuit Cutting & Entanglement Forging](../wiki/15-circuit-cutting-and-entanglement-forging.md)
- Companion ABI Map Card: [hyq-cut.md](../map/objects/abi/hyq-cut.md)
- Demo Workflows: [examples/cut_forge_workflows.py](../examples/cut_forge_workflows.py)

## Constants & Enums (`include/hyq/cut.h`)

| Group | Name | Value | Meaning |
|---|---|---:|---|
| Limits | `HYQ_CUT_MAX_QUBITS` | `62` | Max global circuit width `n` |
| Limits | `HYQ_CUT_MAX_BLOCKS` | `32` | Max horizontal blocks `K` (`2 <= K <= min(n, 32)`) |
| Limits | `HYQ_CUT_MAX_SCHMIDT_K` | `64` | Max Schmidt rank `k` for Track (a) forging |
| Limits | `HYQ_CUT_DEFAULT_MAX_TERMS` | `1024` | Default cap on `\|tilde I\|` (`> cap` returns `HYQ_E_BUDGET`) |
| Flag | `HYQ_FORGE_FLAG_NOISY_JACOBI_BIAS` | `1u << 16` | Set when `shots_per_group > 0 && lambda_mode == JACOBI && k > 1` (concave winner's-curse bias disclosure) |
| `picture` | `HYQ_FORGE_PICTURE_SCHRODINGER` | `1` | Eddins Eqs. 2–3: `N`-qubit `HYQ_AVERAGES`, `ZNE` + `ReadoutFix(N)` safe (default) |
| `picture` | `HYQ_FORGE_PICTURE_HEISENBERG` | `2` | Eddins SM.2: `N`-qubit `U^dag W U` Born transitions (real `U`, `V == U` only) |
| `prep_kind` | `HYQ_FORGE_PREP_ENTANGLING` | `1` | SM.3 ladder-`CX` prep of `\|phi^p_{bn,bm}>` (`d - 1` `CX`s, `<= 4` phases, default) |
| `prep_kind` | `HYQ_FORGE_PREP_PRODUCT` | `2` | SM.3 Eqs. 22–26 zero-`CX` 1Q product prep (`4^d` circuits per sector) |
| `lambda_mode` | `HYQ_FORGE_LAMBDA_JACOBI` | `1` | SM.10 Eq. 32 exact scale-normalized `k x k` Jacobi eigensolver (default) |
| `lambda_mode` | `HYQ_FORGE_LAMBDA_FIXED` | `2` | Use caller-supplied `fixed_lambdas[0..k-1]` (L2-normalized in C) |
| `hop_variant` | `HYQ_FORGE_HOP_EDDINS_CZ` | `1` | Eddins Eq. 5 `Givens(phi) * CZ` (`-1` on `\|11>`, full `SO(C(N, Ne))`, default) |
| `hop_variant` | `HYQ_FORGE_HOP_GIVENS` | `2` | Pure 1-body Givens rotation (`+1` on `\|11>`, free-fermion subgroup) |
| `model` | `HYQ_CUT_MODEL_CPM` | `1` | Full Circuit Partition Model `I = [T] x [T]` (exact `uncut == cut`, default) |
| `model` | `HYQ_CUT_MODEL_SPM_DIAG` | `2` | Diagonal subset `{(i, i)}`: PSD principal union, `0` ancillas, `>= E_0` |
| `model` | `HYQ_CUT_MODEL_SPM_CROSS` | `3` | Cross subset `{(i, j): i != j}`: `Tr(M) == 0`, indefinite counterexample |
| `model` | `HYQ_CUT_MODEL_SPM_CUSTOM` | `4` | Caller-supplied pairs `(custom_pair_i[m], custom_pair_j[m])` |
| `norm_mode` | `HYQ_CUT_NORM_NONE` | `0` | Unnormalized `Tr(M^{tilde I} O)` (exact for `CPM`; default) |
| `norm_mode` | `HYQ_CUT_NORM_TRACE` | `1` | `Tr(M^{tilde I} O) / Tr(M^{tilde I})`; `HYQ_E_NUMERIC` if `\|Tr\| <= 1e-15` |
| `surrogate_kind` | `HYQ_CUT_SURROGATE_SUB` | `1` | Murris Eq. 4.2 Sub-Cost (`t == 1` fixed) |
| `surrogate_kind` | `HYQ_CUT_SURROGATE_SIGN` | `2` | Murris Eq. 4.3 Sign-Cost (`t == 0` fixed; `phi* != Theta*` when `T > 1`) |
| `surrogate_kind` | `HYQ_CUT_SURROGATE_HOMOTOPY` | `3` | Murris Eq. 4.4 Homotopy Cost (warmup at `t_start`, ramp to `t_end`, default) |
| `inner_opt_kind` | `HYQ_CUT_INNER_OPT_ROTOSOLVE` | `1` | Coordinate 3-pt / DFT Rotosolve on block `alpha` (commensurate params) |
| `inner_opt_kind` | `HYQ_CUT_INNER_OPT_PSR_GD` | `2` | Exact untied PSR gradient descent on cached block surrogate (default) |
| `inner_opt_kind` | `HYQ_CUT_INNER_OPT_COBYLA` | `3` | Batched `(2*np + 1)`-pt coordinate compass trust-region search (not Powell's simplex COBYLA) |
| `mux_policy` | `HYQ_CUT_MUX_BODY_ROUND_ROBIN` | `1` | Route whole `(circuit, theta, fold)` body groups round-robin (default) |
| `mux_policy` | `HYQ_CUT_MUX_BODY_TIGHTEST_FIT` | `2` | Route whole body groups to tightest width-eligible backend, RR ties |

## LP64 Structs (`7` Structs, Zero Implicit Padding)

| Struct | LP64 Size | Key Fields & Offsets |
|---|---:|---|
| `hyq_forge_options` | `72` B | `struct_size` (`0`), `picture` (`8`), `prep_kind` (`12`), `lambda_mode` (`16`), `spin_symmetric` (`20`), `skip_pauli_symmetries` (`24`), `group_commuting` (`28`), `fold` (`32`), `max_product_hamming` (`36`), `shots_per_group` (`40`), `copysamples` (`48`), `seed` (`56`), `fixed_lambdas` (`64`) |
| `hyq_forge_eval_result` | `80` B | `energy` (`0`), `energy_var` (`8`), `lambda_l1_norm` (`16`), `sampling_l1_overhead` (`24`), `unique_subcircuits` (`32`), `flags` (`40`), `reserved` (`44`), `cost` (`48`, `32` B) |
| `hyq_cut_plan_info` | `48` B | `nqubits` (`0`), `nblocks` (`4`), `max_block_qubits` (`8`), `max_exec_qubits` (`12`), `ncut_ops` (`16`), `total_branches` (`24`), `full_cpm_terms` (`32`), `deduplicated_subcircuits` (`40`) |
| `hyq_cut_options` | `80` B | `struct_size` (`0`), `model` (`8`), `norm_mode` (`12`), `group_commuting` (`16`), `fold` (`20`), `deduplicate_local` (`24`), `reserved` (`28`), `max_cut_terms` (`32`), `shots_per_group` (`40`), `seed` (`48`), `ncustom_pairs` (`56`), `custom_pair_i` (`64`), `custom_pair_j` (`72`) |
| `hyq_cut_eval_result` | `88` B | `value` (`0`), `value_im` (`8`), `variance` (`16`), `trace_m` (`24`), `terms_evaluated` (`32`), `subcircuits_run` (`40`), `flags` (`48`), `variational_safe` (`52`), `cost` (`56`, `32` B) |
| `hyq_cut_psd_report` | `104` B | `min_eigval` (`0`), `max_eigval` (`8`), `trace_m` (`16`), `neg_mass` (`24`), `gram_min_eigval` (`32`), `gram_max_eigval` (`40`), `is_psd` (`48`), `algebraic_psd` (`52`), `gram_clipped` (`56`), `reserved` (`60`), `gram_dim` (`64`), `cost` (`72`, `32` B) |
| `hyq_cut_block_opt_options` | `72` B | `struct_size` (`0`), `surrogate_kind` (`8`), `inner_opt_kind` (`12`), `max_sweeps` (`16`), `inner_steps` (`20`), `homotopy_warmup_sweeps` (`24`), `polish_true_cost` (`28`), `homotopy_t_start` (`32`), `homotopy_t_end` (`40`), `inner_lr` (`48`), `sign_zero_tol` (`56`), `ftol` (`64`) |

## All `22` C Exports (`include/hyq/cut.h`)

- **Option initializers (`3`):** `hyq_forge_options_init`, `hyq_cut_options_init`, `hyq_cut_block_opt_options_init`.
- **Track (a) Entanglement Forging (`7`):** `hyq_forge_hop_ansatz_nparams`, `hyq_forge_hop_ansatz_new`, `hyq_forge_prep_phi_circuit_new`, `hyq_forge_solve_lambdas_jacobi`, `hyq_forge_eval_energy`, `hyq_forge_vqe_new`, `hyq_forge_vqe_lambdas`.
- **Track (b) Leiden Multi-Block Gate Cutting (`11`):** `hyq_cut_auto_partition`, `hyq_cut_plan_new`, `hyq_cut_plan_destroy`, `hyq_cut_plan_inspect`, `hyq_cut_plan_subcircuit_new`, `hyq_cut_eval_observable`, `hyq_cut_eval_matrix_element`, `hyq_cut_check_trace_psd`, `hyq_cut_vqe_new`, `hyq_cut_block_vqe_new`, `hyq_cut_block_vqe_trajectory`.
- **Multi-backend mux (`1`):** `hyq_cut_mux_backend_new` (routes whole contiguous `(circuit, theta, fold)` body groups; deep-copies inner replies into `mux_t` arenas; `UINT64_MAX`-overflow-checked summed `quote()`; `HYQ_E_UNSUPPORTED` on over-width items).

## Pinned Key Contracts (`H1`–`H8`, Verified `r027a`–`r027c`)

- **`H1`/`H2` (`MuxBackend`):** `mux_t` owns growable `dbuf`/`ubuf`/`off` arenas so aliased or shared-inner slots never clobber or trigger UAF (`BLOCKER-01` closed). `quote()` rejects negative/non-finite `seconds` (`HYQ_E_BACKEND`) and `UINT64_MAX` overflow (`HYQ_E_ARG`). Over-width items return `HYQ_E_UNSUPPORTED` with `0` inner runs.
- **`H3`/`H8` (Forging sectors):** `bitstrings_B_optional` is allowed only with `spin_symmetric == 0` in `SCHRODINGER` mode; duplicates within `A` or `B` return `HYQ_E_ARG`.
- **`H4` (PSD detector):** `hyq_cut_check_trace_psd` returns unclipped `gram_min_eigval`/`gram_max_eigval` and `gram_clipped`. Exact mode checks relative `-1e-13 * gram_max_eigval`. Shot mode floors `sig >= 1e-12 * mx` so Jacobi roundoff on `ker(Atil)` (e.g., rank-1 multi-cut `CPM`) reads as `is_psd = -1`, never false `0`.
- **`H5`/`H6` (Branch-0 order & `CTRL_BOTH`):** `HYQ_CX` uses corrected coefficients `(1-i)/2 (S x SX) + (1+i)/2 (SDG x SX;X)`. Intra-circuit `hyq_cut_plan_subcircuit_new` uses `0`-Toffoli cut-local Hadamard tests (`App. A`). Cross-circuit `hyq_cut_eval_matrix_element` lowers distinct block circuits via `HYQ_OVERLAP_CTRL_BOTH` (`n_k + 1` qubits, controlled internal 2Q gates; controlled `RZZ` costs `2` multi-qubit rotations).
- **`H7` & `copysamples`:** When `shots_per_group > 0`, no `HYQ_AVERAGES` or `HYQ_COUNTS` item is emitted with `shots == 0`. In `HEISENBERG` mode, `copysamples == 0` uses deterministic largest-remainder proportional stratified allocation (`n_i >= 1` for every `lambda_i != 0`). `copysamples >= 1` in `HEISENBERG` re-draws `SM.6` strata per VQE step (`(seed, step, 0x534d36, d)`). `SCHRODINGER` with `copysamples > 0` returns `HYQ_E_UNSUPPORTED`.
- **Trap `#48` overflow guard:** `hyq__cu_angles_ok` and sticky `bvqe_t.nonfinite` reject `scale * theta + shift` overflows with `HYQ_E_NUMERIC` across `forge.c` and `cut.c`.

## Python Modules (`py/hyq/cut.py` & `py/hyq/cut_ffsim.py`)

- **`py/hyq/cut.py` (stdlib-only `ctypes`):** `HAVE_CUT_SYMBOLS`, `STRUCT_SIZES`, `_layout_check()`, `CutPlan`, `PlanInfo`, `CutEvalResult`, `PsdReport`, `ForgeEvalResult`, `cut_auto_partition`, `cut_eval_observable`, `cut_eval_matrix_element`, `cut_check_trace_psd`, `CutVQE`, `CutBlockVQE`, `forge_hop_ansatz_nparams`, `forge_hop_ansatz`, `forge_prep_phi_circuit`, `forge_solve_lambdas`, `forge_eval_energy`, `ForgedVQE`, `MuxBackend`, `ParallelMultiQpuBackend`.
  - **`ParallelMultiQpuBackend`:** `_bound_lanes` propagates calling-thread-bound status (e.g., SQLite `JobManifest`-backed `CloudQpuAdapter`s) across each entire shared-state lane (and lane `0` under `serialize=True`), re-deriving per request. `max_workers` counts the calling thread (`slots = self._workers - (1 if here else 0)`), avoiding idle pools when only bound lanes run.
- **`py/hyq/cut_ffsim.py` (lazy optional adapter):** `blocked_jw_from_fermion_tensors`, `hop_circuit`, `from_ffsim_hop_operator`, `occupations_to_bitstrings`, `xor_offset`, `ForgedSubcircuit`, `compile_forged_subcircuits`. Pure stdlib when `ffsim` is absent; duck-types `ffsim 0.0.80`/`0.0.87` when installed.
