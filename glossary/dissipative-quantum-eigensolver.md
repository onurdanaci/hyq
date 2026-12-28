# Dissipative Quantum Eigensolver (`dqe.h`, additive on `HYQ_ABI = 3`)

Sources: [dqe.h](../include/hyq/dqe.h) (`r026a`, `154` lines), [dqe.c](../alg/src/dqe.c) (`940` lines), [py/hyq/dqe.py](../py/hyq/dqe.py) (`356` lines, stdlib `ctypes` only). Includes `core.h` and `primitives.h` only; pure C99, zero mutable global state, zero `HYQ_ABI = 3` modification.

- Companion Wiki: [14 — Dissipative Quantum Eigensolver](../wiki/14-dissipative-quantum-eigensolver.md)
- Companion ABI Map Card: [hyq-dqe.md](../map/objects/abi/hyq-dqe.md)
- Demo Script: [examples/dqe_cooling_demo.py](../examples/dqe_cooling_demo.py)

## Constants & Enums (`include/hyq/dqe.h`)

| Group | Name | Value | Meaning |
|---|---|---:|---|
| Limits | `HYQ_DQE_MAX_QUBITS` | `62` | Max total width `n + ancillas` |
| Limits | `HYQ_DQE_MAX_QUAD_ORDER` | `512` | Max quadrature order `N_q` (auto Nyquist rejects `> 512`) |
| `filter_kind` | `HYQ_DQE_FILTER_ERF` | `1` | Soft-box erf difference on `[-a, -b]` smoothed by `sigma` (default) |
| `filter_kind` | `HYQ_DQE_FILTER_GAUSSIAN` | `2` | Gaussian bandpass `exp(-(omega + omega_0)^2 / (2 sigma^2))` |
| `split_order` | `HYQ_DQE_SPLIT_FIRST` | `1` | 1st-order forward time-walk (`O(tau)` Lamb-shift error) |
| `split_order` | `HYQ_DQE_SPLIT_STRANG` | `2` | 2nd-order symmetric Strang walk (`O(tau^2)` reduced error, default) |
| `eval_schedule` | `HYQ_DQE_EVAL_PROGRESSIVE` | `1` | One request per checkpoint `0..K` (budget + `energy_tol` early stop, default) |
| `eval_schedule` | `HYQ_DQE_EVAL_BATCH_ALL` | `2` | Single batched request over all checkpoints `0..K` |
| `eval_schedule` | `HYQ_DQE_EVAL_FINAL_ONLY` | `3` | Single request over final cooled circuit `r = K` |
| `kick_kind` | `HYQ_DQE_KICK_CYCLE_SUPPORT` | `1` | Deterministically cycle `q` across `supp(P_b)` per sweep (default) |
| `kick_kind` | `HYQ_DQE_KICK_FIRST_QUBIT` | `2` | Always kick lowest-index qubit `q = ctz(x_b | z_b)` |

## LP64 Structs

### `hyq_dqe_lindblad_options` (`128` bytes LP64, zero implicit padding)

| Offset | Field | Type | Default (`hyq_dqe_lindblad_options_init`) |
|---:|---|---|---|
| `0` | `struct_size` | `size_t` | `128` (`sizeof(hyq_dqe_lindblad_options)`) |
| `8` | `rounds` | `int32_t` | `4` (`R >= 1`, `n + R <= 62`) |
| `12` | `filter_kind` | `int32_t` | `HYQ_DQE_FILTER_ERF` (`1`) |
| `16` | `quad_order` | `int32_t` | `0` (`0` => auto Nyquist `>= 4`, explicit `1..512`) |
| `20` | `split_order` | `int32_t` | `HYQ_DQE_SPLIT_STRANG` (`2`) |
| `24` | `trotter_order` | `int32_t` | `2` (`1 | 2` for coherent `H` steps) |
| `28` | `trotter_steps_ds` | `int32_t` | `1` (`>= 1` sub-steps per `delta_s`) |
| `32` | `dilation_substeps` | `int32_t` | `1` (`m_G >= 1`, substep `eta = sqrt(tau) / m_G`) |
| `36` | `coherent_drift` | `int32_t` | `1` (`0 | 1` append `exp(-i H tau)` per round) |
| `40` | `eval_schedule` | `int32_t` | `HYQ_DQE_EVAL_PROGRESSIVE` (`1`) |
| `44` | `group_commuting` | `int32_t` | `1` (`0 | 1` QWC cliques when `shots_per_group > 0`) |
| `48` | `fold` | `int32_t` | `1` (odd `>= 1` gate-folding factor) |
| `52` | `stall_rounds` | `int32_t` | `2` (`>= 1` consecutive tol hits) |
| `56` | `measure_ancilla_jumps` | `int32_t` | `0` (`0` `ReadoutFix(n_sys)`-safe; `1` reads `Z_{N-1}`) |
| `60` | `reserved` | `int32_t` | `0` (explicit pad, must be `0`) |
| `64` | `tau` | `double` | `1.0` (`> 0`) |
| `72` | `gap_est` | `double` | `0.0` (`0.0` => auto `max(0.1, 0.25 * ||H_nid||_1)`) |
| `80` | `spec_bound` | `double` | `0.0` (ERF `a`: auto `max(2*||H_nid||_1, 1.5*Delta)`; GAUSS `omega_0`) |
| `88` | `filter_sigma` | `double` | `0.0` (auto `0.22 * Delta` ERF, `0.35 * Delta` GAUSS) |
| `96` | `quad_s_max` | `double` | `0.0` (auto `3.0 / sigma`) |
| `104` | `energy_tol` | `double` | `0.0` (relative plateau tol; `0.0` = disabled) |
| `112` | `shots_per_group` | `uint64_t` | `0` (`0` => exact `HYQ_AVERAGES`; `> 0` => QWC shots) |
| `120` | `seed` | `uint64_t` | `1` (SplitMix64 `request_id` seed) |

### `hyq_dqe_local_options` (`88` bytes LP64, zero implicit padding)

| Offset | Field | Type | Default (`hyq_dqe_local_options_init`) |
|---:|---|---|---|
| `0` | `struct_size` | `size_t` | `88` (`sizeof(hyq_dqe_local_options)`) |
| `8` | `sweeps` | `int32_t` | `2` (`>= 1` passes over `B` terms if `max_steps == 0`) |
| `12` | `max_steps` | `int32_t` | `0` (`0` => `sweeps * B`; `> 0` => exact `S` ancillas) |
| `16` | `kick_kind` | `int32_t` | `HYQ_DQE_KICK_CYCLE_SUPPORT` (`1`) |
| `20` | `weight_proportional` | `int32_t` | `1` (`0 | 1` `eps_b = strength * |c_b| / max|c|`) |
| `24` | `sort_by_weight` | `int32_t` | `1` (`0 | 1` descending `|c_b|` order) |
| `28` | `eval_schedule` | `int32_t` | `HYQ_DQE_EVAL_PROGRESSIVE` (`1`) |
| `32` | `group_commuting` | `int32_t` | `1` (`0 | 1` QWC cliques when `shots_per_group > 0`) |
| `36` | `fold` | `int32_t` | `1` (odd `>= 1`) |
| `40` | `stall_rounds` | `int32_t` | `2` (`>= 1`) |
| `44` | `measure_ancilla_jumps` | `int32_t` | `0` (`0` `ReadoutFix(n_sys)`-safe; `1` reads `Z_{N-1}`) |
| `48` | `strength` | `double` | `0.5` (click probability in `(0, 1]`) |
| `56` | `cooling_decay` | `double` | `0.0` (`>= 0` per-sweep decay) |
| `64` | `energy_tol` | `double` | `0.0` (`>= 0` relative plateau tol) |
| `72` | `shots_per_group` | `uint64_t` | `0` |
| `80` | `seed` | `uint64_t` | `1` |

### `hyq_dqe_round_value`

Fields: `double energy`, `double energy_var`, `double anc_jump_rate` (`[0, 1]` if measured, else `-1.0`), `int32_t total_qubits`, `uint32_t flags`, `hyq_cost cost`.

## All 9 C Exports (`include/hyq/dqe.h`)

- `hyq_dqe_lindblad_options_init(opts)` / `hyq_dqe_local_options_init(opts)`
- `hyq_dqe_lindblad_circuit_new(nqubits, init_circuit, init_theta, H, couplings, n_couplings, opts, round_upto, out)` — returns parameter-free (`nparams == 0`) content-hashed `hyq_owned_circuit`.
- `hyq_dqe_local_circuit_new(nqubits, init_circuit, init_theta, H, opts, steps_upto, out)` — returns parameter-free `hyq_owned_circuit` with `3` `hyq_op`s per step.
- `hyq_dqe_eval_round(cooled_circuit, n_sys, H, backend, shots_per_group, group_commuting, fold, measure_last_ancilla, request_id, out)` — single-request evaluator; validates `backend->abi == HYQ_ABI`, `cooled_circuit` ops/angles (`HYQ_E_ARG`/`HYQ_E_NUMERIC`), and finite `cost.seconds >= 0.0` (`HYQ_E_BACKEND`).
- `hyq_dqe_lindblad_new(...)` / `hyq_dqe_local_new(...)` — return `hyq_alg *` (`values = [E_final]`, `problem_size = 2^n`, `quantum_size = 2^(n + max_ancillas_evaluated)`).
- `hyq_dqe_history(alg, npoints_out, ancillas_out, energies_out, variances_out, jump_rates_out)` — borrowed trajectory arrays valid until next `feed()` or `destroy()`.
- `hyq_dqe_circuit(alg, checkpoint_index, out)` — owned copy of checkpoint `k` (`-1` => lowest-energy evaluated checkpoint, or final target before `feed()`).

## Safety Notes

- **`ReadoutFix(n_sys)` compatibility:** `measure_ancilla_jumps=True` (`1`) is refused (`HYQ_E_ARG`) by `ReadoutFix(n_sys)` because the jump observable reads bath ancilla wire `N - 1 >= n_sys`, outside the `n_sys` system qubits that `ReadoutFix` corrects.
- **Dimensionless quadrature weights:** `dq_wval` in `alg/src/dqe.c` uses dimensionless `z = sigma * s` and `u = 0.5 * (a - b) * s` (`|u| < 1e-8` Taylor guard), preserving energy-scale invariance over `1e-300 .. 1e300` when `coherent_drift = 0` and explicit `gap_est`/`spec_bound`/`filter_sigma`/`quad_s_max`/`tau` are scaled with `H`; under auto defaults, invariance holds only for `||H_nid||_1 >= 0.4` because auto `gap_est = max(0.1, 0.25 * ||H_nid||_1)` has an absolute `0.1` floor.
- **Python wrapper (`py/hyq/dqe.py`):** exports `DQELindblad`, `DQELocal`, `dqe_lindblad_circuit`, `dqe_local_circuit`, `dqe_eval_round`, `HAVE_DQE_SYMBOLS`, and enforces Trap `#38`/`#47`/`#48` guards with import-time `128 B` / `88 B` `_layout_check()`.
