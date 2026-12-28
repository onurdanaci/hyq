# r026b strike report: Python DQE bindings, demo and CPU / GPU parity (claude-opus)

- **Code commit:** see `git log -- py/hyq/dqe.py` (`r026b(strike)`). It is committed together with the r026a re-strike 1 that answers Polemos `5461261`; that re-strike changes only `alg/src/dqe.c`, `alg/tests/test_dqe.c` and one `Makefile` token, with no header change. The final fleet below ran on exactly that tree.
- **ABI:** `HYQ_ABI = 3` untouched. `include/hyq/*` and `py/hyq/_abi.py` have an empty diff.
- **Scope:** only the brief's writable files changed. `examples/Makefile` and `examples/CONTEXT.md` were left alone; wiring the demo into them is r026c Wave 2 (noted by Neon).

## What was built

| File | Contents |
|---|---|
| `py/hyq/dqe.py` (new, 356 lines, stdlib `ctypes` only, no numpy) | `HAVE_DQE_SYMBOLS`; `_layout_check()` asserts the C `sizeof`, `ctypes.sizeof` and the header size agree (128 B / 88 B) at import; `HyqDqeLindbladOptions`, `HyqDqeLocalOptions`, `HyqDqeRoundValue`; `DQELindblad`, `DQELocal` (with `.history()` and `.circuit(checkpoint=-1)`); `dqe_lindblad_circuit`, `dqe_local_circuit`, `dqe_eval_round`; the enum and constant names. |
| `py/hyq/__init__.py` | Re-exports `dqe`, `DQELindblad`, `DQELocal`, `dqe_eval_round`, `dqe_lindblad_circuit`, `dqe_local_circuit` (+5 / −1). |
| `py/tests/test_dqe.py` (new, 457 lines) | 7 gates: 190 checks on CPU-only hosts, 194 with CUDA. This is also the committed engine tier (G5) of the r026a kill gates, because the `alg/` boundary forbids `sim.h` in C tests. |
| `examples/dqe_cooling_demo.py` (new, 285 lines) | The six brief showcases, with built-in sanity checks (exit 1 if any fails). `HYQ_USE_GPU=0` forces CPU, `=1` requires CUDA, unset means auto. |

**Binding rules.**
- **Trap #38:** every borrowed input (init circuit, θ array, H, coupling array, options struct) is pinned on the algorithm, and the `Handle` borrow count defers the C destroy.
- **Trap #47:** integer options go through `check_int` without any `int(x)` pre-coercion, so `bool` and `float` are refused. Switches accept only `bool` or 0 / 1. Enum arguments take only their names or an `int`, so `bool` and `float` are a `TypeError`. The hidden fields (`struct_size`, `reserved`, `filter_kind`, `split_order`, `eval_schedule`, `kick_kind`) can't be set as options.
- **Trap #48:** `init_theta` must be finite and match the circuit's `nparams` exactly. An overflowing bound angle comes back from C as `HYQ_E_NUMERIC`.

## Gates (`py/tests/test_dqe.py`)

| Gate | What is checked | Result (Air / laptop-01) |
|---|---|---|
| `gate_layout` | Symbols present; 128 / 88 B; every header default read back through ctypes; re-exports. | pass |
| `gate_parity` (C == Py) | 32 configurations. Mode A: ERF / GAUSSIAN × FIRST / STRANG × PROGRESSIVE / BATCH_ALL / FINAL_ONLY × jumps off / on. Mode B: CYCLE_SUPPORT / FIRST_QUBIT × `weight_proportional` × `cooling_decay`. Each is checked three ways: C `hyq_run` vs the Python `run_python_loop` mirror (history, values, error and flags bitwise); every checkpoint circuit's content id vs the standalone builder; `dqe_eval_round` of every checkpoint vs the history (bitwise, jump rate included). | pass, bitwise. G2 E6 −1.608957 and J1–J2 E6 −2.507686 reproduce the r026a C values. |
| `gate_engines` (G5) | NATIVE_SV / PTM_PAULI / SUPEROP_2N / DENSITY_MAT vs `RefStatevector`: Mode A (G2 pool, N 8, 7 checkpoints, energies and jump rates), Mode B, and step-resolved expectations of random Pauli probes on 6 random Hamiltonians (n = 1–3). CUDA SV / PTM / SO vs CPU. | worst CPU engine 5.9e-13 (DENSITY_MAT, Mode A); GPU vs CPU ≤ 2.2e-13 (SV), 1.5e-15 (PTM), 4.4e-15 (SO). Bound 1e-11. |
| `gate_wide_modeb` (G3 beyond the 16-qubit oracle) | NATIVE_SV: frustrated triangle precool at S 20 (N 23); frustration-free 4Q ferro Ising from \|1010⟩ (strength 1, S 14, N 18). | 72.3 % precool; E = −5.000000000000 (E0 −5) |
| `gate_noisy` (G5) | Ourense calibration through the real `Compiler`. SUPEROP_2N cools well below E_init and stays above E0. TRAJECTORIES within 4σ of the exact noisy result. `ZNE(1,3,5)` and `ReadoutFix(n_sys)` set `FLAG_MITIGATED`, and ReadoutFix is within 4σ. `ReadoutFix(n_sys)` + `measure_ancilla_jumps` is refused. GPU noisy SUPEROP == CPU. | 1.1221 → 0.1621 (noiseless −1.2357); trajectories 0.88σ; ZNE 0.1135; ReadoutFix 0.1625 ± 0.0106; refused with `HyqError` −1; GPU noisy 3.3e-16 |
| `gate_tools` | `CircuitTap` captures the DQE requests (widths 3 and 15); `hyq.draw` text and SVG of a 1-step `DQELocal`; `QSE` (identity excitation) on the cooled circuit returns E_final; the `py/hyq/providers` offline mock cloud adapter (QWC planner, counts → moments) runs Mode A and Mode B with jumps on. | pass; mock provider worst 1.18σ (Air, laptop-02) / 1.68σ (laptop-01), bound 4.5σ |
| `gate_validation` | Python-side refusals: 12 `DQELindblad` and 4 `DQELocal` option cases (bool, float, str, NaN, negative seed, unknown and hidden options, bad enum names and types), plus wrong `H` type, `nqubits > 62`, θ without a circuit, non-finite θ, even `fold`, bad backend type, switch value 2 and checkpoint −2. C-side: `HYQ_E_ARG` (5 out-of-range option values, identity-only H, strength 0, `round_upto > rounds`, checkpoint out of range), `HYQ_E_NUMERIC` (overflowing bound angle), `HYQ_E_BUDGET` (interim history and report stay valid), `energy_tol` early stop, closed-handle guard. | pass |

## Demo (`examples/dqe_cooling_demo.py`)

Measured values, the same on CPU and on laptop-01 with `HYQ_USE_GPU=1`:

1. **Zero-overlap 2Q TFIM.** `H = −Z0Z1 − 0.8(X0 + X1)`, from \|+−⟩, which is exactly orthogonal to the ground state (opposite X0X1 parity). Defaults, R 10: fidelity 0 → **0.956** (E −1.8298, E0 −1.8868). Equal-budget unfiltered control: fidelity **0.272**, E −0.08. Jump witness: the mean ancilla jump rate falls 0.228 (rounds 1–5) → 0.054 (rounds 6–10).
2. **Frustrated 3Q XXZ triangle** from \|000⟩ (zero overlap, E +1.8). Pool {X_j, Y_j}, `gap_est` 0.4, τ 2, R 6: fidelity **0.969** (E −1.5642, E0 −1.6). Unfiltered control: E +1.526, fidelity 0.004.
3. **Mode A vs Mode B.**
   - On a frustration-free 3Q ferro Ising chain (with a Z field), both reach the ground state: Mode A fidelity 0.998, Mode B exact.
   - On the triangle, Mode B only precools: fidelity 0.405, with 63 % of the gap closed at S 12. Mode A reaches 0.969.
4. **ASCII drawing** (`hyq.draw` text) of one `DQELocal` step: RY on the ancilla, then `PAULI_ROT(Y_a ⊗ P_b)`, then the kick.
5. **Noisy resilience** on Ourense (G2 problem, R 3, N 5):
   - PTM_PAULI and SUPEROP_2N both go 1.12 → 0.16 and agree with each other.
   - TRAJECTORIES (4000 shots) gives 0.142 ± 0.023.
   - The noiseless run reaches −1.24, so noise sets a floor well above E0.
6. **CPU vs GPU** (laptop-01): SV 1.4e-12, PTM 5.8e-15, SO 2.6e-13.

## Deviations and decisions

1. **`hyq.draw(..., fmt="ascii")`.** The existing drawing API is `draw(output="text" | "svg" | "mpl" | "auto")`; there is no `fmt` and no `"ascii"`. The tests and demo use `"text"`, which is the ASCII renderer.
2. **`HYQ_USE_GPU`.** The library has no such variable, so the demo reads it itself: `0` → CPU, `1` → CUDA required (exit 1 without it, checked on Air), unset → auto. The tests pick GPU columns with `hyq.gpu_available()`.
3. **DENSITY_MAT has an 11-qubit cap.** The random-H step-resolved probes keep N ≤ 11 (steps 0, 3, 6, 9 for n = 1, 2; 0, 3, 6 for n = 3), and the probes are a seeded random 8 of the 4^n − 1 Paulis. This halves the gate's run time; full coverage is not needed for a parity check.
4. **Demo parameters.**
   - The TFIM uses the library defaults at R 10 (at R 6 fidelity is only 0.80).
   - The triangle uses the r026a G3 tuned settings (approved Deviation 1 of r026a).
   - The ferro chain's Mode A arm uses the {X_j, Y_j} pool with τ 2, because the default pool at R 6 never reaches qubit 2 (it cycles Z0 X0 Y0 Z1 X1 Y1).
5. **Unfiltered control.** It is hand-built as `PAULI_ROT(2√τ · A_r ⊗ X_a)` per round, with the same pool, rounds, ancillas, √τ and evaluation. "Equal budget" here means the same ancillas, rounds and evaluation requests. The control has far fewer gates, because it has no filter and no time evolution under H.
6. **Jump witness.** Single-round jump rates depend on which pool operator a round uses, so they are not monotone. The demo compares averages over the first and second halves.
7. **Mock-provider σ differs by host.** It is 1.68 on laptop-01 and 1.18 on laptop-02 and Air. This is sampling noise; all are under the 4.5σ bound.
8. **`ReadoutFix(n_sys)` with jumps.** The C library refuses it (`HYQ_E_ARG`) because the jump observable sits on ancilla N−1, outside the n_sys qubits ReadoutFix corrects. That is why `dqe.h` makes `measure_ancilla_jumps = 0` the default. (An earlier draft cited Trap #42 for this; that trap is about COUNTS histograms, and the text is corrected.)

## What was NOT tested here

- No real QPU or paid cloud provider: only the offline mock adapter.
- There is no GPU DENSITY_MAT engine, and the noiseless TRAJECTORIES constructor returns NULL, so trajectories are noisy-only. GPU noisy was checked on SUPEROP_2N only, and the demo's GPU noisy rows only on PTM and SO.
- The wide Mode B gates run on CPU NATIVE_SV only.
- No timings are claimed. laptop-01's GPU is shared, and `nvidia-smi` sampled 100 % utilisation at the start of the GPU demo step.
- Python 3.9.6 (laptop-02), 3.10.12 (laptop-01) and 3.12.0 (Air) only.

## Fleet

Final tree: HEAD `5461261` plus the r026a re-strike 1 and r026b files, checksum-verified identical on all three hosts. Each run runs:
- the build and `check_boundaries.py`;
- every existing `py/tests` suite (`py_bindings`, `cal`, `qaoa`, `shadows`, `primitives`, `ansatz`, `excited`, `adaptive`, `optimizers`, `draw`, `providers`, `polemos_py`, `gpu`);
- `make test-qising-py`, `make test-examples` and `make test-acceptance`;
- `test_dqe.py` and the demo with `HYQ_USE_GPU=0`, plus `=1` on laptop-01.

| Run | Host | Result |
|---|---|---|
| [20261228T115805Z-laptop-01-pydqe2-laptop01](../../../../../runs/20261228T115805Z-laptop-01-pydqe2-laptop01/CONTEXT.md) | laptop-01 (Ubuntu, Python 3.10.12, RTX 3050 Ti) | **pass**. `test_dqe.py` 194/0, all GPU columns live. Demo CPU and GPU pass. Every regression suite passes, including `test_gpu` (83/0), `test-examples` (its GPU example reports every GPU vs CPU check within 1e-12), acceptance 124/0 and qising py 99/0. |
| [20261228T115453Z-laptop-02-pydqe2-laptop02](../../../../../runs/20261228T115453Z-laptop-02-pydqe2-laptop02/CONTEXT.md) | laptop-02 (Apple Silicon, Python 3.9.6) | **pass**. `test_dqe.py` 190/0. Demo passes. All regression suites pass (the 2 qising skips predate this round). |
| [20261228T115528Z-local-pydqe2-air](../../../../../runs/20261228T115528Z-local-pydqe2-air/CONTEXT.md) | Air (Apple Silicon, Python 3.12.0) | **pass**. `test_dqe.py` 190/0. Demo passes. All regression suites pass. |
| [20261228T112339Z-laptop-01-pydqe1-laptop01](../../../../../runs/20261228T112339Z-laptop-01-pydqe1-laptop01/CONTEXT.md), [laptop-02](../../../../../runs/20261228T112341Z-laptop-02-pydqe1-laptop02/CONTEXT.md), [Air](../../../../../runs/20261228T112343Z-local-pydqe1-air/CONTEXT.md) | all three | **pass**, superseded. These ran on the pre-Polemos `dqe.c` (`00aabc3`) with the first 187-check test; their unfiltered step logs were overwritten before copying (each `step-logs.md` says so). Kept as the record. |

Each `pydqe2` run folder has a `step-logs.md` with the unfiltered output of every step.
