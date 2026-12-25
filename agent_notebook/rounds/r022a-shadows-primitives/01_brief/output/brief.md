# `r022a-shadows-primitives` — `01_brief` (Assigned to Claude Opus Hitman)

- **Design Authority:** Carbon-High (`5ee5a481`) §0–§2. **Zero edits** to frozen `include/hyq/{core,device,opt,compile,sim,alg,cal,qaoa,gpu}.h` or `py/hyq/_abi.py`. `HYQ_ABI` stays `3`.
- **Owned Deliverables:**
  - `include/hyq/shadows.h`, `include/hyq/primitives.h` (`#include "core.h"` ONLY; add both to `Makefile` `build/header_check.stamp` prerequisites)
  - `alg/src/shadows.c`, `alg/src/primitives.c` (append to `UNIFIED_C_SRCS` in root `Makefile` and `alg/Makefile`)
  - `py/hyq/shadows.py`, `py/hyq/primitives.py`, re-exports in `py/hyq/__init__.py` (import-time `struct_size == ctypes.sizeof(...)` checks mirroring `py/hyq/gpu.py:39-40`)
  - C99 tests (`alg/tests/test_shadows.c`, `alg/tests/test_primitives.c`) and Python tests (`py/tests/test_shadows.py`, `py/tests/test_primitives.py`)
- **Domain-Word Firewall (`_tools/check_boundaries.py:39`):** ZERO occurrences of `epanet|wntr|pump|molecule|orbital` anywhere in `.h/.c/.cpp/.py` (including comments & docstrings). Use `nqubits`, `n_modes`, `subsys_mask`.

## 1. `include/hyq/shadows.h` — Local Clifford Classical Shadows (TensorCircuit Skeleton)

1. **Encoding & Unbiased Keyed PRNG (`1 <= nqubits <= 62`):**
   - `uint8_t bases[S * nqubits]` row-major: `HYQ_SHADOW_X = 1` (tail `H`), `HYQ_SHADOW_Y = 2` (tail `SDG; H`), `HYQ_SHADOW_Z = 3` (tail `I`). Reject any value outside `{1, 2, 3}` with `HYQ_E_ARG` (never `% 3` or `0 -> Z`).
   - `int hyq_shadow_sample_bases(int32_t nqubits, size_t n_snapshots, uint64_t seed, uint8_t *bases_out);` — stateless `SplitMix64` keyed per `(seed, s, q)` with rejection sampling for `u == UINT64_MAX` (exact zero mod-3 bias), then `1 + (uint8_t)(u % 3ULL)`.
2. **Opaque `hyq_shadow_data` (Sparse CSR + Prepacked `uint64_t bx, bz` Masks):**
   - Stores `nqubits`, `S >= 1`, `reps >= 1` (`reps <= UINT64_MAX / S`), `uint8_t *bases`, `uint64_t *bx, *bz`, `uint32_t flags`, CSR `(row_ptr, keys, counts)` with row sum `== reps` (zero bloat when `reps == 1`).
   - Direct ingestion: `hyq_shadow_from_bitstrings(...)` (`(b >> n) == 0`, Trap #19/#31) and `hyq_shadow_from_counts(...)` (strict ascending `keys`, overflow-safe `counts` sum `== reps`). Free via `hyq_shadow_data_destroy`.
3. **Universal `hyq_backend` Collector via `hyq_item.tail`:**
   - `hyq_alg *hyq_shadow_collector_new(const hyq_circuit *circuit, const double *theta, const uint8_t *bases_optional, const hyq_shadow_collect_options *opts);` + `hyq_shadow_collector_data` / `hyq_shadow_collector_take` + convenience wrapper `hyq_shadow_collect(...)`.
   - `hyq_shadow_collect_options`: `{ struct_size, n_snapshots, reps, fold, seed, max_items_per_request }` + `hyq_shadow_collect_options_init()`.
   - Emit adjacent `HYQ_COUNTS` items sharing `(circuit, theta, fold)`. All-`Z` setting passes `tail = NULL`.
   - **Traps:**
     - **Trap #35/#49:** `tail.id = hash64(0x5AD7A11ULL, nqubits, row_bases)` clamped to `[1, UINT64_MAX - 3]`, **zero `(uintptr_t)self`** mixed in (hits plan/compile caches & keeps twirl RNG ASLR-invariant).
     - **Trap #48:** validate all bound `scale * theta[param] + shift` finite (`HYQ_E_NUMERIC`) before issuing `next()`.
     - **Trap #20/#31:** check `r->status < 0` first; validate `nkeys`, non-NULL arrays, strictly ascending `keys`, `(keys[j] >> n) == 0`, overflow-safe `sum == reps`.
4. **Path (a) Bare-Bitstring Estimators (`1 <= n <= 62`, Zero $2^n \times 2^n$ Memory):**
   - `hyq_shadow_est_options`: `{ struct_size, mom_k, alpha, const double *ro_u, const double *ro_d }` + `init()`.
   - **Local readout inverse (overcomes Trap #42 on `HYQ_COUNTS`):** when `ro_u, ro_d != NULL` (validate `0 <= r <= 1`, `ro_u[q] + ro_d[q] < 1`), replace `(-1)^b_q` by `((-1)^b_q - (ro_d[q] - ro_u[q])) / (1 - ro_u[q] - ro_d[q])` and OR `HYQ_FLAG_MITIGATED` into output flags.
   - `hyq_shadow_estimate_pauli` / `hyq_shadow_estimate_observable`: exact `3^w` weight; **Median-of-Means (MoM)** MUST be taken over the **per-snapshot linear sum $\hat{O}_s = c_0 + \sum_t c_t \hat{o}_s(P_t)$** across `K` balanced contiguous blocks (`1 <= K <= S`), **never** by summing term-wise medians! Returns `hyq_shadow_estimate { mean, var_mean, ci_low, ci_high, hits }`.
   - `hyq_shadow_1rdm(..., double *bloch_xyz_out /* [3*n] */, double *rho1_out_opt /* [n*8] */)` — single $O(S \cdot n)$ pass feeding Huang-Preskill PQK.
   - `hyq_shadow_krdm(..., const int32_t *qubits, int32_t k /* 1..4 */, int32_t project_cptp, opts, double *rho_out /* [2 * 4^k] */)`.
5. **Path (b) Factored `2x2` Snapshots, $O(1)$-Bitwise U-Statistics & Dense Reconstruction (`<= 10Q`):**
   - `hyq_shadow_snapshot_factors(d, snap_idx, rep_idx, double *factors_2x2_out /* [n*8] */)` ($\hat{\mu} = 3 U^\dagger |b\rangle\langle b| U - I$).
   - **Bitwise Trace Inner Product:** `same = A_mask & ~(bx[s]^bx[t]) & ~(bz[s]^bz[t])`, `n_diff = popcount(A_mask^same)`, `n_eq = popcount(same & ~(b^b'))`, `n_neq = popcount(same & (b^b'))` -> `ldexp(POW5[n_eq] * POW_M4[n_neq], -n_diff)` (`5^62 = 2.17e43`).
   - **Mandatory U-statistic guards:** (1) In `purity` / `renyi2`, pair **strictly distinct basis settings `s < t`** within each block (`S >= 2 * K`, else `HYQ_E_ARG`) — **NEVER** pair two shots `r != r'` from the same basis setting `s`! (2) In `hyq_shadow_overlap(d_rho, d_sigma, subsys_mask, mom_k, shared_bases_policy, &out)`, auto-detect identical bases (`HYQ_SHADOW_BASES_AUTO = 0`) and omit `s == t` when shared!
   - `hyq_shadow_purity`, `hyq_shadow_renyi2` (`clamp_physical` 0|1, returns `s2_bits`, `purity_raw`, `was_clamped`), `hyq_shadow_overlap`.
   - `hyq_shadow_reconstruct_dense(d, subsys_qubits, n_subsys /* 1..10 */, project_cptp, double *rho_out /* [2 * 4^m] */)` via $O(S \cdot 2^m)$ Pauli moment accumulation + $O(m \cdot 4^m)$ fast transform.

## 2. `include/hyq/primitives.h` — Hadamard Test & Copy-Based (`2n`/`2n+1`) Primitives

1. **Owned Circuit Handle:** `hyq_owned_circuit` (`get`, `destroy`) so C & Python callers can inspect, draw, compile to QASM3, or run every generated circuit; content-hash `id` without heap addresses (Trap #49) and scrub unused `op.a[k].param = -1` (Trap #35/#39).
2. **Exact Controlled-Gate Lowering (All 18 `core.h` gates, ZERO relative-phase error on `anc`):**
   - `X -> CX`, `Z -> CZ`, `Y -> SDG;CX;S`, `H -> RY(-pi/4);CZ;RY(+pi/4)`, `S/SDG -> CP(+-pi/2)`, `SX -> C(RX(pi/2));RZ(anc,+pi/4)`, `RX/RY/RZ -> halving sandwich`, `PRX -> C(RZ(-a1));C(RX(a0));C(RZ(+a1))`, `U3 -> C(RZ(a2));C(RY(a0));C(RZ(a1))`, `RZZ/PAULI_ROT -> +-0.5*a0 split`, `CX -> CCX`, `CZ -> H;CCX;H`, `SWAP -> CSWAP`, `ECR -> C(PAULI_ROT(+pi/2; x=1<<q1, z=1<<q0)); CX(anc, q0)`.
3. **Six Reusable Builders + High-Level Evaluators:**
   - **Standard Hadamard Test (`n+1` qubits, `anc=n`):** `hyq_prim_hadamard_pauli_new`, `hyq_prim_hadamard_pauli_rot_new`, `hyq_prim_hadamard_unitary_new` (`imag_part` in `{-1 BODY_ONLY, 0 Re, 1 Im}`), `hyq_prim_eval_hadamard_unitary` (1 request, 2 tails sharing body).
   - **Overlap Hadamard Test (`n+1` qubits):** `HYQ_OVERLAP_CTRL_BOTH` (`H;X;C(U_a);X;C(U_b)`) & `HYQ_OVERLAP_CTRL_UDAG_U` (`H;C(U_b);C(U_a^\dagger)` — note time order!), returning $+\langle\psi_a|\psi_b\rangle$ (not conjugate!).
   - **Matrix-Element Hadamard Test (`n+1` qubits):** `hyq_prim_matrix_element_pauli_new` + `hyq_prim_eval_matrix_element` (for `hyq_observable`, QWC-groups $O$ into $2C$ tails `<X_anc \otimes O>`, `<Y_anc \otimes O>` — zero controlled-$O$ in body!).
   - **Ancilla SWAP Test (`2n+1` qubits, `anc=2n`):** `hyq_prim_swap_test_new` + `hyq_prim_eval_swap_test` (`<Z_{2n}> = Tr(rho sigma)`).
   - **Destructive SWAP Test (`2n` qubits, NO ancilla, depth-2 Bell):** `CX(q, n+q); H(q)` (`n <= 31`); exact singlet parity `E[(-1)^popcount(a & b)]`. Dual-mode evaluator `hyq_prim_eval_destructive_swap`: `HYQ_COUNTS` when `shots > 0 && (n > 6 || !use_averages)`, else exact/avg $4^n$-term diagonal `hyq_observable` (`n <= 6` => `2n <= 12`).
   - **Multi-Copy Controlled-SWAP & Generalized Helstrom:** `hyq_prim_multicopy_swap_new` (`2*n_copies*n + 1 <= 62`) and `hyq_prim_helstrom_classifier_new` (lifts `qkernel.c`'s 16Q cap up to 62Q).

## 3. Kill Gates
1. **Shadows Accuracy & Bias Checks:**
   - Unbiased mod-3 basis test ($\chi^2$, $p > 10^{-3}$ across 30,000 draws); invalid basis `{0, 4}` rejected with `HYQ_E_ARG`.
   - Bare-bitstring Pauli MoM & `1-RDM`/`k-RDM` vs exact expectation (GHZ, Bell, random 4Q/6Q Haar) within expected SE; multi-term observable MoM verified NOT to collapse to `0.0` for weight-3 strings; readout-mitigated estimator (`ro_u, ro_d`) cancels synthetic readout bias & sets `HYQ_FLAG_MITIGATED`.
   - **U-statistic `reps > 1` unbiasedness:** Bell & maximally mixed 2Q/4Q purity (`1.0`, `0.25`, `0.0625`), `S_2` of Bell reduced 1Q state (`1.0` bit), and shared-basis `overlap` vs exact `Tr(rho sigma)` within statistical tolerance (zero diagonal bias!).
   - Dense reconstruction (`m = 1..6` and `m = 10` speed check) matches explicit sum $\frac{1}{S}\sum_s \bigotimes_q \hat{\mu}_{s,q}$ to `< 1e-13`.
   - Collector tested on `NoiselessSim`, `NoisySim(SUPEROP_2N)`, `NoisySim(TRAJECTORIES)`, and **`GpuNoiselessSim` / `GpuNoisySim`** on `laptop-01` (RTX 3050 Ti) — identical counts at equal seed!
2. **Primitives Phase & Parity Checks:**
   - **Every single one of the 18 `core.h` gates** checked in `hyq_prim_hadamard_unitary_new` against exact complex matrix element $\langle\psi|G|\psi\rangle$ (`|err| < 1e-13` for both Re and Im, proving zero relative-phase errors!).
   - Overlap Hadamard signs verified on complex non-symmetric state pair (`Im<psi_a|psi_b> != 0`), checking BOTH `CTRL_BOTH` and `CTRL_UDAG_U` match exact `<psi_a|psi_b>` (`< 1e-13`).
   - Matrix-element Hadamard (`Re`/`Im <psi_a|O|psi_b>`), Ancilla SWAP (`2n+1`), Destructive SWAP (`2n`, both `HYQ_COUNTS` and `HYQ_AVERAGES` modes + noisy `SUPEROP_2N` `Tr(rho sigma)` parity `< 1e-13`), Multi-copy SWAP (`n_c = 2`), and Helstrom (`2n+2` and `>16Q` builder smoke check).
3. **Host, Sanitizer & Firewall Hygiene:**
   - Zero edits to frozen `HYQ_ABI = 3` headers or `py/hyq/_abi.py`.
   - `make all test test-py check-icm` + `test_shadows` + `test_primitives` (C + Py, plain + ASan/UBSan on `laptop-01` & `laptop-02`, UBSan on `Air`, GPU parity on `laptop-01`).
   - `_tools/check_boundaries.py` `pass` (zero banned words!) and `_tools/links.py` `0 broken` (Air).
