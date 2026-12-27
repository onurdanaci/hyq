# r025c strike report: Python optimizer bindings and benchmarks (claude-opus)

- **Code commits:**
  - `d4c2b6f`: bindings, tests, example and wiring.
  - `d9e48c4`: fixes found by the first fleet attempt (see "First fleet attempt").
- **Libraries tested:**
  - Fleet runs at `d9e48c4`.
  - The laptop-01 GPU matrix and the Air `test_optimizers` were re-run at `00ddf3f`, the r025a RE-STRIKE #2 library. Results are unchanged.
- `HYQ_ABI = 3` untouched.
- Zero edits to the frozen headers, `opt/`, `alg/`, `include/qising/`, `ising/`, `py/qising/` or the 6 dirty `.gitkeep`s.

## What was built

| File | Contents |
|---|---|
| `py/hyq/optimizers.py` (new) | Stdlib `ctypes` bindings for `opt_ext.h` and `grad.h`. See "Bindings" below. |
| `py/hyq/adaptive.py` | `ShadowAdapt(inner=...)` gains kinds 5..9: `lbfgs_psr`, `adam_psr`, `rotosolve`, `spsa2`, `qnspsa`. |
| `py/hyq/excited.py` | VQD / SSVQE `optimizer=` gains kinds 5..8: `lbfgs_psr`, `adam_psr`, `rotosolve`, `spsa2`. |
| `py/hyq/__init__.py` | Re-exports the above. Importing `hyq` still needs only the stdlib. |
| `py/tests/test_optimizers.py` (new) | Gates 1–3 below. Stdlib-only oracle: a dense real Pauli matrix and Jacobi eigenvalues. |
| `examples/vqa_optimizer_shootout.py` (new) | 11 optimizers on the same n-qubit TFIM VQE, CPU vs GPU. numpy is optional (it only supplies the exact E0). |
| `Makefile`, `examples/Makefile` | Wiring only: `make test-optimizers`; the shootout added to `examples` `PYS`. |

**Bindings in `py/hyq/optimizers.py`:**
- **Classes:** `GradOpt` (with `Adam`, `AMSGrad`, `SGD`, `LBFGS` (+ bounds)), `FDGradOpt`, `SPSA2`, `Powell`, `NelderMead`, `PSROpt`, `RotosolveOpt`, `QNSPSA`, `GradVQE` (+ `.trajectory()`).
- **Functions:** `inspect_param_spectrum`, `eval_psr_gradient`, `eval_fubini_study`.

## Kill gates

**1. ABI and Trap #38 / #47 parity: pass.**
- **Layout check:** `_layout_check()` runs at import. It compares 15 structs with C: 12 options structs through `*_options_init` `struct_size`, plus 3 fixed-layout structs (the `hyq_grad_opt` vtable at 56 B, `hyq_param_spectrum` at 32 B, `hyq_grad_eval_info` at 64 B).
- **Strict parsing:** refused inputs:
  - a `bool` for an int;
  - a switch other than bool / 0 / 1, including the float 1.0;
  - negative or > 2⁶⁴ − 1 `uint64`;
  - negative `size_t`;
  - NaN / Inf options, x0 or bounds;
  - a `bool` in x0, and an empty x0;
  - array lengths that don't match nparams (x0, θ0, bounds, θ);
  - unknown options and enum names;
  - incommensurate parameters (Trap #52) under STRICT. `fallback_fd` accepts them.
- **Hidden fields:** `owns_inner` and `owns_grad_opt` cannot be set from Python. Every bridge borrows its `GradOpt` through `Handle` deps, so ownership never moves into C.
- **Borrow / UAF tests:**
  - **`FDGradOpt` and `PSROpt`:** a closed `GradOpt` refuses Python use, and a VQE whose dependency was closed raises `ValueError` instead of running (no use-after-free). Closing the VQE destroys the bridge first, then the `GradOpt`.
  - **`GradVQE`:** the borrowed `GradOpt` survives `close()` (the destroy is deferred), the VQE refuses to run on a closed `GradOpt`, and `trajectory()` after close is refused.
  - **`QNSPSA`:** runs after its ansatz handle is closed, because the C side copies the circuit.
  - A rejected tell (NaN value) returns `HYQ_E_NUMERIC` and keeps the request outstanding; the corrected tell is then accepted.

**2. C vs Python loop determinism: pass.**
- In all 15 cases, `hyq.run(...)` and `hyq.run_python_loop(...)` reports are bitwise identical: E, x, circuits and shots.
- The 15 cases cover the 9 named optimizers, plus 6 variants: FD-L-BFGS, sampled SPSA2 / PSR / GradVQE, QN-SPSA with blocking, and Rotosolve on QAOA.

| Case | E (Air) | Circuits | Shots |
|---|---|---|---|
| Adam (PSROpt) | −2.786560608895 | 2760 | 0 |
| LBFGS (PSROpt) / LBFGS (FDGradOpt) | −2.786586850674 | 667 | 0 |
| SPSA2 / sampled | −2.647716799529 / −2.5185546875 | 801 / 802 | 0 / 821248 |
| Powell / NelderMead | −2.786540473829 / −2.786586850621 | 1501 | 0 |
| RotosolveOpt / on QAOA | −2.786586850674 / −2.0 | 530 / 34 | 0 |
| PSROpt sampled | −2.717578125 | 1842 | 943104 |
| QNSPSA / sampled + blocking | −0.487268081648 / −2.644921875 | 361 / 362 | 0 / 370688 |
| GradVQE Adam / LBFGS natural / sampled | −2.780479195837 / −2.786586850674 / −2.769921875 | 1840 / 1092 / 1380 | 0 / 0 / 706560 |

- Exact E0 is −2.786586850674 (3-qubit TFIM).
- These runs are short on purpose: this gate tests determinism, not convergence. The plain QNSPSA case runs only 361 circuits and has not converged.

**3. Cross-algorithm and CUDA matrix: pass.**
- Seven algorithms × every backend: VQE + PSROpt (L-BFGS), QAOA + RotosolveOpt, VQD `lbfgs_psr` (2 states), SSVQE + PSROpt (2 states), ShadowAdapt `lbfgs_psr`, GradVQE L-BFGS (natural), and QNSPSA.
- Noiseless columns must match the exact eigenvalue to a tolerance.
- Noisy columns (Ourense calibration, `SUPEROP_2N`, `CLIP_AER`) must be finite and ≥ E0. That is the variational bound only, not an accuracy target.

| Algorithm | RefStatevector / NoiselessSim (Air) | GpuNoiselessSim (laptop-01) | NoisySim = GpuNoisySim: E − E0 | Tolerance |
|---|---|---|---|---|
| VQE + PSROpt(LBFGS) | 2.2e−15 | 2.2e−15 | +0.1732 | 1e−6 |
| QAOA + RotosolveOpt | 0 / 1.8e−15 | 2.7e−15 | +2.373 | 1e−6 |
| VQD lbfgs_psr | 8.9e−16 | 8.9e−16 | +0.181, +0.645 | 1e−6 |
| SSVQE + PSROpt(LBFGS) | 4.4e−16 | 8.9e−16 | +0.228, +0.659 | 1e−6 |
| ShadowAdapt lbfgs_psr | 2.1e−10 | 2.1e−10 | +0.1716 | 1e−6 |
| GradVQE LBFGS natural | 4.4e−16 | 1.8e−15 | +0.1732 | 1e−6 |
| QNSPSA (2000 steps) | 8.6e−5 | 8.6e−5 | +0.2366 | 1e−3 |

- **GPU vs CPU, worst \|ΔE\| over the 7 algorithms (gate < 1e−8):** GpuNoiselessSim vs NoiselessSim 2.49e−14; GpuNoisySim vs NoisySim 4.73e−09.
- The GPU columns run only on laptop-01 (RTX 3050 Ti, CUDA build, `cudart` linked). Air and laptop-02 are Apple Silicon, so their GPU columns are skipped.
- `test_optimizers`: 147/0 on laptop-01; 131/0 on Air and laptop-02, with the 16 GPU checks skipped.

**4. Regressions: pass.** All 13 Python suites pass on all three hosts.

| Suite | Air (py 3.12) | laptop-02 (py 3.9) | laptop-01 (py 3.10, CUDA) |
|---|---|---|---|
| py_bindings | 149/0 | 149/0 | 149/0 |
| adaptive | 88/0 | 88/0 | 90/0 |
| excited | 155/0 | 155/0 | 156/0 |
| primitives | 141/0 | 141/0 | 146/0 |
| ansatz | 105/0 | 105/0 | 109/0 |
| qaoa | 59/0 | 59/0 | 59/0 |
| shadows | 151/0 | 151/0 | 157/0 |
| draw | 186/0 | 184/0 | 184/0 |
| cal | 67/0 | 67/0 | 67/0 |
| polemos_py | rc 0 | rc 0 | rc 0 |
| providers | 627/0 | 629/0 | 629/0 |
| gpu | PASS 12 (skip mode) | PASS 12 (skip mode) | PASS 83 |
| optimizers | 131/0 | 131/0 | 147/0 |

- **Count differences:** the laptop-01 counts are higher because the GPU and CUDA checks run there. The draw and providers counts differ with each host's optional packages.
- **Bounds:** `check_boundaries.py` reports clean on all three hosts.
- **Links:** `links.py` reports 0 broken at HEAD on Air.
  - The laptops each report 1 broken link: `blueprint.md` points to an absolute path that exists only on Air. That file is not mine and I did not edit it.
  - The Air run itself printed 3 broken. They were transient: run directories still being written while the check ran. A re-run reports 0.
- **Banned words:** 0 in all new files.

## Shootout (`examples/vqa_optimizer_shootout.py --qubits 10 --budget 4000`)

TFIM n = 10 (J = 1, h = 0.7), RY-CZ with 2n = 20 bonds (P = 50), the same seeded x0, about 4000 circuits each, exact expectations. E0 = −10.5458443704.

| Optimizer | E − E0 (Air CPU) | E − E0 (laptop-01 CPU) | CPU s / GPU s (laptop-01) | \|ΔE\| GPU vs CPU |
|---|---|---|---|---|
| COBYLA | 2.87e−2 | 3.13e−2 | 2.41 / 1.91 | 1.9e−3 |
| SPSA (1st order) | 4.01e−2 | 4.01e−2 | 1.95 / 1.48 | 0 |
| SPSA2 (2nd order) | 7.54e−2 | 8.75e−2 | 3.37 / 2.99 | 0.92 |
| Powell | 4.29e−2 | 4.29e−2 | 1.95 / 1.48 | 2.5e−9 |
| Nelder-Mead | 3.52e−2 | 3.52e−2 | 1.97 / 1.48 | 1.8e−15 |
| Rotosolve | 2.49e−2 | 2.49e−2 | 1.97 / 1.46 | 7.1e−15 |
| **PSR + L-BFGS** | **2.27e−2** | **2.27e−2** | 1.93 / 1.43 | 9.2e−14 |
| PSR + Adam | 0.430 | 0.430 | 1.92 / 1.44 | 7.1e−15 |
| FD + L-BFGS | 2.27e−2 | 2.27e−2 | 1.93 / 1.45 | 1.5e−8 |
| GradVQE Adam (natural) | 2.61 | 2.61 | 1.03 / 0.80 | 8.9e−16 |
| QN-SPSA | 0.436 | 0.556 | 11.5 / 9.06 | 0.51 |

- **What wins:** at this budget, exact PSR + L-BFGS is best, then Rotosolve and COBYLA.
- **GradVQE Adam (natural) is far behind:** with P = 50 the budget buys only budget / (4P) = 20 natural-gradient Adam steps. It is under-budgeted, not broken: GradVQE with natural-gradient L-BFGS reaches 4e−16 on the 3-qubit gate-3 problem.
- **QN-SPSA and PSR + Adam are also behind.** This repeats the r025b disclosure that QN-SPSA does not beat tuned 1-SPSA.
- **SPSA2, QN-SPSA and COBYLA differ between GPU and CPU, and between Air (clang) and laptop-01 (gcc).**
  - The two backends' energies agree to 1e−14, but these optimizers branch on comparisons and on the random-perturbation history, so a 1e−15 difference grows into a different trajectory.
  - Every deterministic gradient method agrees to ≤ 1.5e−8.
  - This is a property of the optimizers; I did not hide it by seeding differently.
- **Speed:** at n = 10 the GPU is about 1.3× faster in wall time. The statevector is only 16 KiB, so this measures launch overhead more than throughput.
- **JSON output:** `/tmp/r25c_shootout.json` on each host (not committed).

## First fleet attempt (superseded, records deleted before commit)

The first 3-host run at `d4c2b6f` failed. Two defects in my code caused it, both fixed in `d9e48c4`:
1. **GPU parity crash:** `gate_matrix` unpacked the algorithm tuple in the wrong order, so the GPU-vs-CPU comparison raised `KeyError`. It could fail only on a CUDA host; Air and laptop-02 skip that block.
2. **Shootout COBYLA failure:** the shootout used `ry_cz(n)` with its default bond count, which grows exponentially in n (P = 76 / 274 / 1048 at n = 6 / 8 / 10). P = 1048 exceeds COBYLA's parameter cap (`hyq_cobyla_new` returns NULL; 1000 is accepted). The shootout now takes `--bonds` (default 2n).

- **laptop-01 environment:** `test_polemos_py` also failed there, on 16 macOS AppleDouble `._*.py` stubs that an early tar sync of mine had left. I deleted those stubs on laptop-01; tracked files were untouched.
- **Deleted records:** I deleted the three failed records (`…205631Z…`, `…205633Z…`, `…205635Z…`, all untracked) before re-dispatching. Their failure lines are quoted here instead.

## Fleet runs (all pass, at `d9e48c4`)

| Run | Host | Notes |
|---|---|---|
| `20261227T210215Z-laptop-01-py-opt2-laptop01` | laptop-01 Ubuntu, gcc, CUDA 3050 Ti | GPU idle (0 %) before the shootout. |
| `20261227T210217Z-laptop-02-py-opt2-laptop02` | laptop-02 Apple clang, py 3.9, no numpy | The shootout prints E only, since there is no numpy. |
| `20261227T210219Z-local-py-opt2-air` | Air Apple clang, py 3.12 | |

## Not tested / disclosures

- **GPU detail:** the per-algorithm GPU numbers in gate 3 come from re-running `test_optimizers` on laptop-01 at `00ddf3f`. The fleet's summary records only each suite's last line (147/0).
- **Hardware:** no real QPU or cloud provider runs. The matrix covers simulators only, and the brief asks for no more.
- **Noisy columns** check only the variational bound (finite, ≥ E0), not accuracy. QAOA + Rotosolve's +2.37 under Ourense noise is the QAOA ansatz at a fixed depth under noise, not an optimizer failure.
- **Tolerances:** QNSPSA uses 1e−3 (a stochastic first-order method run for 2000 steps); all others use 1e−6.
- **SSVQE ansatz:** uses `ry_cz(3, 6)`, because the default 3-qubit ansatz cannot represent both target states.
- **Library change after the fleet:** the r025a RE-STRIKE #2 (`00ddf3f`) changed L-BFGS-B's first step. After it, `test_optimizers` is 147/0 on laptop-01, rebuilt with `make all` at `00ddf3f`. My first Air figure here ran on a stale dylib, because `make lib` does not rebuild it. Air is 131/0 on a real rebuild at `c8c4c42`. None of these Python gates uses bounds, so their numbers are unchanged.
- **Future change:** the r025b re-strike (Carbon AUDIT #1, pending) will change Rotosolve with R ≥ 2 and `GradVQE`. I will re-run this round's Python suites with it.
- **Overflow guards:** the r025a M3 overflow guards are not reachable on a 64-bit `size_t`.

## RE-STRIKE for Carbon AUDIT #1 (FAIL 1 / 2 / 3 on `d9e48c4`), at `fd54587`

| Finding | Fix |
|---|---|
| B1 | The shootout's first arm is a **random control (untrained)**: one CMA-ES generation of u samples with σ0 = π around x0, keeping the best. It needs no update rule, so any trained arm must beat it to count. An **E(x0)** row gives the untrained start (`eval_psr_gradient(...).value`). Every row now prints units, circuits, shots, 2Q gates and the backend flags with `qpu_equivalent`; the JSON gains `circuits_per_energy`, `E_x0` and, per backend, `two_qubit_gates`, `flags`, `flag_names`, `qpu_equivalent`. |
| M1 | Equal budgets. Circuits per energy (`c_per_e`) is measured with VQE + Powell(max_evals = 1). Evaluation arms get `budget // c_per_e − 1` evaluations. Step arms get the largest step count whose circuit cost fits, from a linear model probed at 1 and 2 steps. Each arm's circuits are asserted ≤ budget. |
| M2 | New `gate_positive` in `test_optimizers.py` (22 checks). It covers `eval_psr_gradient` (exact vs central FD, max error 6.9e−11; 4096 shots within 6σ, worst 2.57σ), `eval_fubini_study` (diag / block_diag / full × adjoint / destructive_swap / swap_test, all within 3e−16 of FULL, symmetric, PSD, g₀₀ = 1/4), AMSGrad (convergence, and `amsgrad=` → TypeError), SGD with momentum and with Nesterov, L-BFGS-B on a box with the minimizer outside it (every asked point feasible, ends at the clipped point), and `_borrowers == 0` after failed `PSROpt` / `GradVQE` constructors. |
| Coupling | Two Python regressions for r025b: `GradVQE(Adam(track_value=False))` reports E = ⟨H⟩(best) with error 0 and an empty value trajectory (B1); `RotosolveOpt` on `np_fabric(4, "givens")` (R = 2) leaves no 64-point coordinate scan better than its result (B2). |
| N1 | Docstrings. `QNSPSA.trajectory()` records the gradient-pair mean (E₊ + E₋)/2 at every step, blocked steps included. `GradVQE.trajectory()` records every value-bearing request and is empty when the optimizer asks for no values. VQD's `rotosolve` also rejects incommensurate ansatze (Trap #52). |
| N2 | `str`, `bytes`, `bytearray` and `memoryview` are refused with TypeError in parameter vectors, bounds and `GradOpt.tell` gradients. Before, `b"ab"` was accepted as `[97, 98]`. |
| N3 | Shootout CLI validation (qubits 2..20, budget ≥ 1, shots ≥ 0, bonds ≥ 0); sanity asserts (finite energies, circuits ≤ budget, the variational bound when shots = 0, the random control present); a row in `examples/README.md` and a bullet in `examples/CONTEXT.md`. |

**`test_optimizers`:** 153/0 on Air and laptop-02, and 169/0 on laptop-01, where the CUDA build adds the GPU checks. All 13 Python suites pass on all 3 hosts. The library includes the r025b re-strikes (`c8c4c42`, `274e4fb`), which resolves the "Future change" item above.

### Shootout, exact (10-qubit TFIM, P = 50, budget 4000 circuits; Air, E − E0)

| Arm | E − E0 | Circuits |
|---|---|---|
| E(x0), untrained start | 18.63 | (reference) |
| random control | 5.56 | 3999 |
| PSR + L-BFGS / FD + L-BFGS | 2.27e−2 | 3939 |
| Rotosolve | 2.49e−2 | 4000 |
| COBYLA | 2.87e−2 | 3999 |
| Nelder-Mead / SPSA / Powell | 3.5e−2 to 4.3e−2 | 3999–4000 |
| SPSA2 | 7.58e−2 | 3997 |
| PSR + Adam / QN-SPSA / GradVQE Adam | 0.43 / 0.44 / 0.48 | 3939 / 3997 / 3959 |

Every trained arm beats the random control by two orders of magnitude when exact.

### Shootout, sampled (6-qubit TFIM, P = 30, budget 600 circuits, 256 shots per group; Air, E − E0)

| Arm | E − E0 | Circuits |
|---|---|---|
| E(x0), untrained start | 8.79 | (reference) |
| random control | 3.11 | 598 |
| Powell / Rotosolve / SPSA | 0.22 / 0.32 / 0.49 | 600 / 596 / 598 |
| PSR + L-BFGS | 1.41 | 488 |
| Nelder-Mead / QN-SPSA / COBYLA | 2.32 / 2.80 / 3.02 | 600 / 594 / 600 |
| SPSA2 / PSR + Adam / GradVQE Adam | 3.49 / 4.13 / 4.15 | 594 / 488 / 512 |
| FD + L-BFGS | 8.95 | 490 |

At 600 circuits with 256 shots, **only Powell, Rotosolve, SPSA and PSR + L-BFGS clearly beat the random control.** COBYLA and QN-SPSA are within noise of it; SPSA2, PSR + Adam and GradVQE Adam end worse than it; FD + L-BFGS ends above E(x0) (finite differences on 256-shot energies). This is one problem, one seed and a small budget: a ranking at this budget, not a verdict on the methods.

### Fleet runs (all pass, at `fd54587`)

| Run | Host | Notes |
|---|---|---|
| `20261227T231529Z-laptop-01-py-opt3-laptop01` | Ubuntu, gcc, CUDA 3050 Ti | 13 suites, `test_optimizers` 169/0; GPU idle (0 %) before the shootouts. |
| `20261227T231531Z-laptop-02-py-opt3-laptop02` | Apple clang, py 3.9, no numpy | 13 suites, 153/0; the shootouts print raw E (8.08 at x0 = 18.63 − 10.55, matching Air). |
| `20261227T231533Z-local-py-opt3-air` | Apple clang, py 3.12 | 13 suites, 153/0; links 0 broken. |

Each record's `step-logs.md` lists all 13 suite results, which the shared `step()` filter partly hides. Bounds are clean on all hosts. Links report 1 broken on each laptop: `blueprint.md`'s Air-only absolute path, not mine.

### Disclosures for this re-strike

- **Random control** is a single CMA-ES generation (best of u samples, σ0 = π). It costs exactly the budget but has no update step; it is a floor, not a tuned baseline.
- **Step granularity:** step arms cannot spend fractions of a step, so PSR arms use 488 of 600 circuits and 3939 of 4000. They are never over budget, and the shortfall is printed.
- **Cross-host divergence**, as before: gcc / clang floating-point differences change some trajectories. Exact: COBYLA 3.13e−2 (laptop-01) vs 2.87e−2 (Air), SPSA2 8.75e−2 vs 7.58e−2, QN-SPSA 0.556 vs 0.436. Sampled: Powell 0.366 vs 0.221, COBYLA 2.98 vs 3.02. Laptop-02 (clang) matches Air.
- **N2 scope:** `memoryview` was added beyond Carbon's list, since it iterates as ints too.
- **My first `gate_positive` run** failed one check: the test did not expect `HyqError` from `GradVQE(fold=2)`. The borrow was already released (`_borrowers == 0`); I fixed the test.
