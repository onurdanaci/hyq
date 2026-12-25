# `r022b-ansatz-kernel-library` — `01_brief` (Assigned to Claude Opus Hitman, After `r022a`)

- **Design Authority:** Carbon-High (`5ee5a481`) §0 & §3. **Depends on `r022a`** (`shadows.h`, `primitives.h`, `hyq_owned_circuit`). **Zero edits** to frozen `include/hyq/{core,device,opt,compile,sim,alg,cal,qaoa,gpu}.h` or `py/hyq/_abi.py`.
- **Owned Deliverables:**
  - `include/hyq/ansatz.h` (`#include "core.h"`, `"alg.h"`, `"shadows.h"`, `"primitives.h"` ONLY; add to `Makefile` `header_check.stamp`)
  - `alg/src/ansatz.c`, `alg/src/qkernel_ext.c` (append to `UNIFIED_C_SRCS` in root `Makefile` and `alg/Makefile`; reuse `qk_ridge`/`qk_smo`/`qk_psd` from `alg/src/qkernel.c` via a small private header if needed — do NOT break existing `qkernel` tests)
  - `py/hyq/ansatz.py`, re-exports in `py/hyq/__init__.py`
  - C99 tests (`alg/tests/test_ansatz.c`) and Python tests (`py/tests/test_ansatz.py`)
- **CRITICAL DOMAIN-WORD FIREWALL (`_tools/check_boundaries.py:39`):** NEVER write `epanet`, `wntr`, `pump`, `molecule`, or `orbital` ANYWHERE in `.h/.c/.cpp/.py` (including comments & docstrings!). Use `n_modes`, `n_spatial_modes`, `spin_mode`, `fermion_mode`, `n_alpha`, `n_beta`, `hf_bitstring`.

## 1. VQE Ansätze (`hyq_owned_circuit *` + Python `hyq.Circuit`)

1. **`HEA` (`hyq_ansatz_hea_new`):** `nqubits (1..62)`, `layers >= 1`, `rot_kind` (`HYQ_ROT_RY=1`, `HYQ_ROT_RY_RZ=2`, `HYQ_ROT_RX_RZ=3`, `HYQ_ROT_U3=4`), `entangler_gate` (`HYQ_CX`, `HYQ_CZ`, `HYQ_ECR`), `topology` (`LINEAR`, `RING`, `BRICK`, `FULL`, `CUSTOM`), `final_rot_layer` (`0|1`). Exact `nparams = (final ? L+1 : L) * n * arity`. Document Trap #1 for `RY+CZ` simultaneous layers.
2. **`RY-CZ` Single-Bond (`hyq_ansatz_ry_cz_new`, Trap #1):** optional `init_bitstring`, initial `RY` layer, `nbonds` (`0` => default `n==1?0:n==2?1:(1<<(n-1))+n-3`) alternating single-bond `CZ(q,q+1)` each followed immediately by `RY(q), RY(q+1)`. `nparams = n + 2 * nbonds`.
3. **`NP-Fabric` (`arXiv:2104.05695`, `hyq_ansatz_np_fabric_new`):**
   - `HYQ_NP_QUBIT_GIVENS = 1` ($n \ge 2$): brick-wall 2Q Givens `exp(-i*(theta/4)*(XY-YX))` as 2 commuting `HYQ_PAULI_ROT` ops (`scale = +-0.5`), `nparams = layers * (n - 1)`.
   - `HYQ_NP_SPIN_ADAPTED_QNP = 2` (even $n = 2 M_s \ge 4$, interleaved $(\alpha_0,\beta_0,\dots)$): 4-wire brick $(2m,2m+1,2m+2,2m+3)$ with 2 params $(\phi_k,\theta_k)$:
     - Pair-exchange $Q_{\text{PX}}(\phi_k)$: 8 commuting 4-wire `HYQ_PAULI_ROT` ops (`scale = +-0.125`).
     - Spin-equal JW hopping $G_{\text{JW}}(\theta_k)_{2m,2m+2} G_{\text{JW}}(\theta_k)_{2m+1,2m+3}$ (**MUST include interior JW $Z_{2m+1}$ / $Z_{2m+2}$ parity bits!**): 4 commuting 3-wire `HYQ_PAULI_ROT` ops (`scale = +-0.5`).
     - Exact `nparams = layers * (n - 2)`.
4. **`UCCSD` (`hyq_ansatz_uccsd_new` + `hyq_ansatz_uccsd_nparams`):**
   - Even `n_modes` $\in [4, 62]$, `n_alpha` ($O_\alpha$), `n_beta` ($O_\beta$), `spin_order` (`INTERLEAVED=1`, `BLOCKED=2`), `variant` (`SPIN_CONSERVING=1`, `SINGLET=2` requiring $O_\alpha == O_\beta$), `trotter_steps >= 1`, `hf_override` (`0` => canonical lowest modes filled).
   - **Exact algebraic JW lowering:** multiply the 2 or 4 two-term JW factors $\frac{1}{2}(X_m \mp i Y_m) Z_{<m}$ in C99 so anti-commutation signs across `INTERLEAVED` and `BLOCKED` match exactly without hand-coded sign tables!

## 2. Feature Maps & Extended Kernel Runner (`hyq_qkernel_ext_new`)

1. **5 Feature Maps:** `AngleEmbedding`, `DataReuploading` (fixed or trainable weights), `ZZFeatureMap` (`2*(pi-x_j)*(pi-x_k)`), `IQPFeatureMap` (`2*x_j*x_k`), `PauliFeatureMap`.
   - **Bilinear Angle Expander:** `hyq_fmap_expand_features(spec, X_raw, N, d, X_exp_out)` expands raw `d`-dim rows into `(d + npairs)` params so affine `hyq_angle` supports exact bilinear `ZZ`/`IQP`/`Pauli` maps with zero ABI changes!
2. **`hyq_alg *hyq_qkernel_ext_new(...)` (6 Kernel Modes, Reusing Hardened KRR/SMO/PSD):**
   - `HYQ_QKERNEL_EXT_ADJOINT = 1` ($n$-qubit $U^\dagger(x_i) U(x_j)$; `HYQ_AVERAGES` / `HYQ_COUNTS` / `HYQ_EXACT_STATE` for $n > 10, \text{shots}=0$).
   - `HYQ_QKERNEL_EXT_DESTRUCTIVE_SWAP = 2` ($2n$-qubit $\mathrm{Tr}(\rho_i\rho_j)$, optional `normalize_diagonal = 1` -> $K_{ij} = \mathrm{Tr}(\rho_i\rho_j) / \sqrt{P_i P_j}$).
   - `HYQ_QKERNEL_EXT_SWAP_TEST = 3` ($(2n+1)$-qubit ancilla SWAP test via `<Z_{2n}>`).
   - `HYQ_QKERNEL_EXT_PQK_EXACT = 4` ($3N$ exact 1-RDM PQK).
   - `HYQ_QKERNEL_EXT_PQK_SHADOW = 5` (Classical-Shadow `1-RDM` / `2-RDM` PQK via `shadows.h`, MoM `mom_k` groups, adjacent tails per sample).
   - `HYQ_QKERNEL_EXT_HELSTROM = 6` (generalized Blank et al. swap-test Helstrom classifier).

## 3. Reusable C99 Helpers for Existing Algorithms (Zero Bloat)
- **State prep:** `hyq_prep_bitstring_new(nq, mask)` and `hyq_prep_amplitudes_new(nq, vec, is_complex)` (Gray-code `UCR_Y` + `UCR_Z` tree).
- **Trotter:** `hyq_trotter_circuit_new(nq, H, dt, steps, order /* 1 or 2 */)`.
- **QAOA ansatz:** `hyq_ansatz_qaoa_new(nq, cost_H, p, mixer_kind /* X, XY_RING, XY_CUSTOM, WARM_START */, custom_pairs, warm_c_star)` (plugs directly into `hyq_vqe_new`).
- **VQLS custom ansatz:** `hyq_vqls_ansatz_new(A, b, custom_ansatz, opts)` (allows `HEA` or routed custom ansatz instead of hardcoded `RY-CZ`).

## 4. Kill Gates
1. `HEA` / `RY-CZ` parameter counts & Trap #1 reachability note; `NP-Fabric` `QUBIT_GIVENS` conserves particle number `N` (`< 1e-13`) and `QNP` conserves `(N_alpha, N_beta, S^2)` (`< 1e-13` across arbitrary random parameters & occupied intermediate wires!).
2. `UCCSD` matches exact `nparams` formula for `(4,1,1)`, `(6,1,1)`, `(6,2,1)`, `(8,2,2)` in BOTH `INTERLEAVED`/`BLOCKED` and `SPIN_CONSERVING`/`SINGLET`; conserves `(N_alpha, N_beta)` (`< 1e-13`) and matches explicit matrix exponential `expm(sum theta_k (T_k - T_k^\dagger))` to `< 1e-12` at `n_modes=4` (`trotter_steps=1` exact or Trotter error decreasing $O(1/r^2)$).
3. All 5 feature maps + `hyq_fmap_expand_features` verified vs exact statevector (`< 1e-13`); all 6 `qkernel_ext` modes match exact Gram matrix (`< 1e-12` noiseless; `DESTRUCTIVE_SWAP` `normalize_diagonal=1` gives `K_ii = 1.0` under noise; `PQK_SHADOW` converges to `PQK_EXACT` as `S` grows).
4. `hyq_prep_amplitudes_new` reproduces random complex 3Q/4Q target state (`|1 - F| < 1e-13`); `Trotter` 2nd-order error scales as $O(dt^2)$; Warm-Start `QAOA` initializes exactly at `warm_c_star` (`beta=0, gamma=0`); `hyq_vqls_ansatz_new` solves 3Q system with custom `HEA` ansatz.
5. Full 3-host + `laptop-01` CUDA verification + ASan/UBSan + `_tools/check_boundaries.py` `pass` (ZERO banned words!) + `_tools/links.py` `0 broken`.
