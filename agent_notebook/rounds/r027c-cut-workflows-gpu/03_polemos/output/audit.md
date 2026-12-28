# Polemos Red-Team Audit — `r027c-cut-workflows-gpu` (`03_polemos`)

- **Auditor:** `carbon` (Gemini Carbon High — cold context, zero builder transcript or `_shared/blueprint.md` loaded)
- **Target Strike Commit:** `45e0d10` (`claude-opus-hitman`, diff against `cd6c7be`)
- **Verdict:** **`FAIL`** (`0 BLOCKER`, `2 MEDIUM`, `1 NIT`)

---

## 1. Executive Summary

`claude-opus-hitman`'s `r027c` strike (`examples/cut_forge_workflows.py`, 887 lines, wired into `examples/Makefile` and `examples/CONTEXT.md`) is mathematically sharp, stdlib-pure, leak-free (`71/71` C handles closed prior to GC on a single run; `145/145` across two consecutive runs; `0` bytes leaked under CUDA `compute-sanitizer`), and bit-for-bit deterministic on CPU. Independent dense `256 x 256` statevector/matrix referees confirm every physics figure across `W1`–`W4`, including Opus's genuine catch that the `p027` §5.3 one-sided Toeplitz Krylov shortcut `H_d = <ref|H U^d|ref>` violates the Rayleigh–Ritz variational bound under Trotter non-commutativity (`-7.719420 < E_0 = -7.448788` at `M = 4`), whereas Opus's exact two-sided `CTRL_BOTH` cut Krylov Gram stays strictly variational (`-7.217007 >= E_0`, `48.19%` error removed, `|cut - uncut| = 2.4e-14`).

However, two **MEDIUM** defects in Sections `G` (`G7`) and `N` (`G6`) of `examples/cut_forge_workflows.py` prevent an immediate `pass`:

1. **`MEDIUM-01` (`examples/cut_forge_workflows.py:797,837` — Broken `getattr(f, "variance", 0.0)` silently omits ALL Track (a) forged evaluations from `G7` `TRAJECTORIES` GPU parity & uses a fail-open zero-variance filter):** `ForgeEvalResult` (`py/hyq/cut.py:371-381`, mirroring `hyq_forge_eval_result.energy_var`) stores shot variance in **`f.energy_var`**, not `f.variance` (`hasattr(f, "variance") == False`). Consequently, `getattr(f, "variance", 0.0)` always returns `0.0` even at `shots = 4000`, causing `zs = [... for a, b in zip(pc, pg) if a[2] + b[2] > 0]` on line `837` to **silently drop `"W1 forged E"` (the sole Track (a) forged quantity in `probe()`)** from `G7` `TRAJECTORIES` parity (`5 quantities` checked instead of `6`; `0` forged `TRAJECTORIES` parity checks executed). Furthermore, `if a[2] + b[2] > 0` combined with `expect(len(zs) >= 4 ...)` on a 6-quantity list is fail-open if up to two shot quantities regress to zero variance.
2. **`MEDIUM-02` (`examples/cut_forge_workflows.py:768-785` — Track (a) `ReadoutFix(4)` omitted from Section `N` (`G6`), despite `p027` §6.2 `G6` and `strike-report.md` Table 1 claiming `ReadoutFix(4) (Track a) / ReadoutFix(5) (Track b)`):** Section `N` (`noisy()`) only wraps two **Track (b)** `cut_eval_observable` workloads in `ReadoutFix` (`W4 p=1 cut <H_C> (4Q)` and `W1 4+4 cut <H> (5Q)`), while **Track (a)** (`W1 forged E (4Q)`, `forge_eval_energy`) is evaluated strictly at `shots = 0` (`dm`, `dm0`, `ZNE(dm0)`), leaving `hyq_forge_eval_energy` + `ReadoutFix(4)` unexercised in `r027c`.

Both `MEDIUM` items are pure caller-side omissions in `examples/cut_forge_workflows.py` (our live `RTX 3050 Ti` `compute-sanitizer` probe and Air `ReadoutFix(4)` probe confirm the underlying `r027a`/`r027b` C, CUDA, and Python libraries already pass both checks cleanly) and require only a ~15-line surgical re-strike.

---

## 2. Scope, ABI, Stdlib Firewall, Resource Hygiene & Boundary Audit

| Check | Command / Method | Result |
|---|---|---|
| Git commit scope (`cd6c7be..45e0d10`) | `git diff cd6c7be..45e0d10 --name-only` | **PASS** — `38` files (`1,576` insertions, `1` deletion), strictly inside `examples/{cut_forge_workflows.py,Makefile,CONTEXT.md}`, `runs/`, and `agent_notebook/rounds/r027c-cut-workflows-gpu/02_strike/output/`. Zero touches to `include/`, `alg/`, `core/`, `compile/`, `sim/`, `cal/`, `opt/`, `py/`, `wiki/`. Frozen `HYQ_ABI = 3` and `include/hyq/cut.h` untouched. |
| Stdlib-only & sibling-isolation firewall | `sys.meta_path` blocker rejecting `numpy`, `scipy`, `matplotlib`, `qiskit`, `ffsim`, `qising`, `torch`, `jax`, `pennylane` during full execution of `examples/cut_forge_workflows.py` | **PASS** — `rc = 0`, `0` third-party or `qising` modules imported (`12.5 s` on Air). |
| Air fail-closed `HYQ_USE_GPU=1` | `HYQ_USE_GPU=1 PYTHONPATH=py DYLD_LIBRARY_PATH=build python3 -B examples/cut_forge_workflows.py` | **PASS** — Exits non-zero (`rc = 1`) with message: `HYQ_USE_GPU=1 but this build / host has no CUDA device`. |
| Air `make test-examples` | `make test-examples PYTHON="python3 -B"` | **PASS** — `rc = 0`; all 3 C `-O2 + UBSan` binaries and all 7 Python examples pass (`cut_forge_workflows.py` in `12.9 s`). |
| C handle lifecycle & determinism | Monkey-patched `Handle._init_handle` / `Handle._destroy_now` across 2 consecutive `main()` calls in one process | **PASS** — Run 1: `71` created, `71` destroyed *before* `gc.collect()` (`0` alive); Run 2 cumulative: `145` created, `145` destroyed (`0` alive); stdout (modulo elapsed timings) bit-for-bit identical (`True`). |
| Boundary & domain-word firewall | `python3 -B _tools/check_boundaries.py` + regex scan across all `1,576` added diff lines | **PASS** — `check_boundaries.py` `pass`; `0` banned domain words in any added line, code file, strike report, or run record. |
| ICM link integrity | `python3 -I _tools/links.py` | **PASS** — `2001` files, `3840` links and inputs checked, `0` broken. |

---

## 3. Independent Referee Verification (`W1`–`W4`, `G6`, `G7`)

### 3.1 `W1` — 8Q Active-Space VQE (`185` Pauli Terms, Blocked-Spin Jordan–Wigner)
- **Provenance vs Tutorial `4.1` (`_tutorial_utils.py`):** Comparing `wf.tensors()` / `E_CORE` against first-principles active-space integrals gives `max|h1_wf - h1_ref| = 8.33e-16`, `max|g2_wf - g2_ref| = 2.22e-16`, `|E_CORE - e_core_ref| = 1.14e-13 Ha`, and full `256 x 256` eigenspectrum parity `max|eig_blocked - eig_interleaved| = 3.41e-13 Ha`.
- **Census & Reference Energies:** Verified `185 = 1 (I) + 28 (A) + 28 (B) + 128 (even-Y A x B)` (`0` odd-`Y` cross terms), `E_RHF = <0x33|H_8|0x33> = -74.9629272093 Ha`, and `(2a, 2b)` `36 x 36` sector `E_FCI = -74.9954297669 Ha` (matching the full `256 x 256` ground eigenvalue `-74.9954297669 Ha` to `1.56e-13 Ha`; correlation energy `32.502558 mHa`).
- **Track (a) `4Q + 4Q` Entanglement Forging (`G3.2`):** Independent `16 x 16` `RefStatevector` construction of `U(theta*)` (`3`-layer `EDDINS_CZ`, `9` params, `REFS = [0b0011, 0b0101, 0b1010]`) assembled into the explicit `256`-amplitude state `|\Psi_{\text{forged}}\rangle = \sum_{n=0}^2 \lambda_n^* (U|b_n\rangle)^{\otimes 2}` gives `||\Psi_{\text{forged}}||_2 = 1.0 - 7e-16` and `<Psi_forged|H_8|Psi_forged> = -74.99412077259942 Ha` vs `forge_eval_energy = -74.99412077259976 Ha` (**`|diff| = 3.41e-13 Ha <= 1e-8 Ha`**; `0.0` vs 8Q mirror, `3.0e-13` Heisenberg, `0.0` product prep). Measured FCI gap is **`1.3090 mHa < 1.6 mHa`** (`||grad E(theta*)||_inf = 3.34e-7`); `k = 1` product forging reaches `-74.96292711 Ha` (`1.0e-7 Ha` above `E_RHF`).
- **Track (b) `4Q + 4Q` (`k_cuts = 2, T^2 = 16, dedup = 20, width = 5Q`) & `4 x 2Q` (`k_cuts = 3, T^2 = 64, dedup = 26, width = 3Q`):** Direct `256`-dim statevector fidelity between `|\Psi_{\text{forged}}\rangle` and `schmidt_circuit(U)` at `x_star` is `1 - F = 2.89e-15` (`|cut - forged| = 3.7e-13 Ha`). Independent `CutVQE` over `MuxBackend(2 x 5Q)` reaches `-74.99412077 Ha` (`1.3090 mHa` above `E_FCI`), with `|cut - uncut 8Q| <= 2.7e-13 Ha` (`4+4`) and `<= 1.4e-13 Ha` (`4x2`). All initial points are uniform random draws (`Random(1)`, `Random(5)`, `Random(11)`) with zero answer-tuning (`_shared/honesty-rules.md` Rule 5).

### 3.2 `W2` — 8Q Multi-Cut VQLS (`256 x 256` Linear System `A x = b`)
- **Independent Dense Referee:** Exact `256 x 256` matrix `A` is real symmetric positive-definite with `\lambda_{\min}(A) = 0.26903464`, `\lambda_{\max}(A) = 4.73096536`, `\kappa(A) = 17.584968`, and `|<b|x^*>|^2 = 0.867832`.
- **Rational Rotosolve & Honesty Control (Trap `#2`):** Verified algebraically that both `<psi|A^2|psi>` and `|<b|A|psi>|^2` have pure Fourier degree `1` (`1, cos s, sin s`) in each untied `RY` angle, so the 3-point `{0, +-2pi/3}` coordinate solver is exact in 1-D. Starting from `cost = 0.99836` (`fidelity < 0.002`, zero answer-tuning), `8` sweeps (`768` `(num, den)` cut evaluations on `2Q/3Q` registers, `k_cuts = 3, T^2 = 64, dedup = 26`) reach `cost = 0.179468` and exact solution fidelity **`|<x^*|psi(theta^*)>|^2 = 0.977535 >= 0.97`**, matching uncut 8Q `(num, den)` to **`2.0e-15`** (`2.3e-15` on `laptop-01`) and matching the `4Q + 4Q` companion (`k_cuts = 1, T^2 = 4, dedup = 6, width = 5Q`) to `1.1e-14`. Equal-budget Trap `#2` control (`768` uniform `[-pi, pi]^{32}` draws, selecting the minimum-cost draw) yields `best_rand = 0.1919` (**`5.095x > 5x` margin**) and median `0.0004` (`> 2,400x`).

### 3.3 `W3` — 8Q Real-Time Quantum Krylov (`3 + 3 + 2` TFIM Across Cut Bridges)
- **Independent Dense Referee & Variational Proof:** Dense `256 x 256` diagonalization confirms `E_0 = -7.44878790` (`E_1 = -7.23274007`, `E_ref = -7.001416`). Because the first-order Trotter step `U_step(dt = 0.40)` does not commute with `H`, `H^{\text{Toep}}_{ij} = <ref|H U_{\text{step}}^{j-i}|ref>` (`i <= j`) is not equal to `<psi_i|H|psi_j> = <ref|(U_{\text{step}}^\dagger)^i H U_{\text{step}}^j|ref>` and produces a non-variational root `-7.71941990 < E_0` at `M = 4`.
- **Two-Sided Cut `CTRL_BOTH` Krylov Gram:** `M = 2 / 3 / 4` (`k_cut(max) = 2 / 4 / 6`, `T_a T_b = 16 / 256 / 4096`, max width `4Q`, `0` variational parameters) yields `-7.186132 / -7.197681 / -7.217007`, strictly above `E_0`, monotonically decreasing, removing **`41.29% / 43.87% / 48.19% >= 45%`** of the initial energy error, and matching uncut 8Q matrix elements to **`2.4e-14`** (`4.9e-14` on `RTX 3050 Ti` `HYQ_USE_GPU=1`).

### 3.4 `W4` — 8Q Multi-Cluster QAOA Max-Cut (`K = 3` & `K = 4`)
- **Brute-Force Optima & Ratios:** Exhaustive `256`-cut enumeration confirms `opt(EDGES3) = 6.2000` and `opt(EDGES4) = 5.5000`. On `EDGES3` (`3+3+2`, max width `4Q`), `p = 1` (`k_cuts = 2, T^2 = 16, dedup = 16`) reaches `<H_C> = -5.572792` (**ratio `0.898837 >= 0.89`**, `|cut - 8Q| <= 3.6e-15`) and `p = 2` (`k_cuts = 4, T^2 = 256, dedup = 156`) reaches `<H_C> = -5.846103` (**ratio `0.942920 >= 0.94`**, `|cut - 8Q| <= 1.2e-14`). On `EDGES4` (`4 x 2Q` routed over `MuxBackend(4 x 3Q)`, `k_cuts = 3, T^2 = 64, dedup = 26, width = 3Q`), `p = 1` reaches `<H_C> = -4.523716` (ratio `0.8225`, `|cut - 8Q| <= 6.2e-15`).

### 3.5 `G6` (Noisy Ourense) & `G7` (Live `laptop-01` `RTX 3050 Ti` CUDA Fleet Verification)
- **Live Cold-Auditor `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`, `RTX 3050 Ti` `sm_86`) Runs Against `45e0d10` (`sha256`-verified `cd6c7be` Python):**
  1. *Default mode (`HYQ_USE_GPU` unset):* `rc = 0` in **`312.1 s`** (`12` deterministic quantities: noiseless `NATIVE_SV` `1.4e-14`, `PTM_PAULI` `1.4e-14`, `SUPEROP_2N` `4.3e-14`; noisy Ourense `PTM_PAULI` `1.4e-14`, `SUPEROP_2N` `1.4e-14` — all `<= 1e-12`).
  2. *Full GPU mode (`HYQ_USE_GPU=1`):* `rc = 0` in **`508.1 s`** (`W1` `100.5 s`, `W2` `14.7 s`, `W3` `11.7 s`, `W4` `74.0 s` on `GpuNoiselessSim(NATIVE_SV)`, matching CPU workflow results to `<= 4.9e-14`).
  3. *Independent Polemos `compute-sanitizer --tool memcheck --leak-check full` GPU probe (`/tmp/r027c_polemos/gpu_polemos_probe.py`):* `rc = 0` in **`112 s`**, verifying noiseless/noisy GPU == CPU across all 3 engines, all 3 forge modes (`schrodinger/entangling`, `schrodinger/product`, `heisenberg`), `MuxBackend(3 x 3Q GpuNoiselessSim)` (`6.66e-16`), `cut_check_trace_psd` (`<= 1e-12`), `TRAJECTORIES` forged (`0.42 sigma` Schrödinger, `1.48 sigma` Heisenberg, `1.79 sigma` 8Q 185-term `W1` using `f.energy_var`), and `0 bytes leaked in 0 allocations`, `0 errors` (confirming Opus's `2832.8 s` memcheck record `runs/20261228T175746Z-laptop-01-cut-workflows-memcheck-default/`).
- **Defects Identified in `G7` & `G6`:** Detailed in §4 (`MEDIUM-01`, `MEDIUM-02`, `NIT-01`).

---

## 4. Detailed Findings (`0 BLOCKER`, `2 MEDIUM`, `1 NIT`)

### `MEDIUM-01` — `examples/cut_forge_workflows.py:797,837`: Misspelled `ForgeEvalResult` variance attribute (`getattr(f, "variance", 0.0)` instead of `f.energy_var`) silently drops ALL Track (a) forged evaluations from `G7` `TRAJECTORIES` GPU parity

- **Location:** `examples/cut_forge_workflows.py:796-797` and `examples/cut_forge_workflows.py:837-840`.
- **Evidence & Reproduction:**
  In `py/hyq/cut.py:371-381` (wrapping `hyq_forge_eval_result.energy_var` in `include/hyq/cut.h`), `ForgeEvalResult` defines `energy_var: float` and has **no** `.variance` attribute (`hasattr(f, "variance") == False`). In `probe(be, out, shots=0)`:
  ```python
  f = cut.forge_eval_energy(U, thf, REFS, H8, be, **kw)
  v.append(("W1 forged E", f.energy, getattr(f, "variance", 0.0)))
  ```
  When `gpu_parity()` runs `pc, pg = probe(c, out, shots=4000), probe(g, out, shots=4000)` on `NoisySim(TRAJECTORIES)` and `GpuNoisySim(TRAJECTORIES)`, `probe()` pays the full runtime cost of `4000`-shot forged evaluations on CPU and GPU, but `getattr(f, "variance", 0.0)` evaluates to `0.0` on both sides. Line `837` then executes:
  ```python
  zs = [abs(a[1] - b[1]) / math.sqrt(a[2] + b[2]) for a, b in zip(pc, pg) if a[2] + b[2] > 0]
  ```
  which silently filters out `"W1 forged E"` (`5 quantities` reported out of `6` in `pc`/`pg`), leaving **`0` Track (a) forged `TRAJECTORIES` parity assertions** despite Kill Gate `G7` (`p027` §6.2) requiring `TRAJECTORIES` CPU-vs-GPU parity across **both forged and multi-cut** evaluations. In addition, `if a[2] + b[2] > 0` paired with `expect(len(zs) >= 4 ...)` on a 6-element list is fail-open if up to two shot quantities erroneously report `0.0` variance.
- **Live Verification on `laptop-01` `RTX 3050 Ti`:** Evaluating `"W1 forged E"` at `shots_per_group = 4000` with `f.energy_var` gives `fc.energy_var = 2.260e-4`, `fg.energy_var = 2.248e-4`, and `z = 1.79 sigma <= 3.5 sigma`.
- **Required Fix:**
  1. Replace `getattr(f, "variance", 0.0)` on line `797` with `f.energy_var`.
  2. In `gpu_parity()` (`shots = 4000`), check `all(a[2] > 0 and b[2] > 0 for a, b in zip(pc, pg))` and `len(zs) == len(pc) == 6` (`max(zs) <= 3.5` per `p027` `G7`, or `<= 4.0` per `01_brief` — `1.79 sigma` satisfies both).

### `MEDIUM-02` — `examples/cut_forge_workflows.py:768-785`: Track (a) `ReadoutFix(4)` omitted from Section `N` (`G6`)

- **Location:** `examples/cut_forge_workflows.py:768-785` (`noisy(out)`) and `strike-report.md` §1 Table (`G6 noisy Ourense`).
- **Evidence & Reproduction:**
  Kill Gate `G6` (`p027` §6.2) and `strike-report.md` §1 Table explicitly specify `SUPEROP_2N + ReadoutFix(4) (Track a) / ReadoutFix(5) (Track b)` on 5-qubit `ibmq-ourense-2019-09-29`. However, `noisy(out)` only runs `ReadoutFix` on two **Track (b)** `cut_eval_observable` workloads (`W4 p=1 cut <H_C> (4Q)` with `m = 4` and `W1 4+4 cut <H> (5Q)` with `m = 5`). Track (a) (`W1 forged E (4Q)`, `forge_eval_energy`) is only run at `shots = 0` (`dm`, `dm0`, and `ZNE(dm0)`), leaving `hyq_forge_eval_energy` + `ReadoutFix(4)` (`f.energy_var` & `HYQ_FLAG_MITIGATED | HYQ_FORGE_FLAG_NOISY_JACOBI_BIAS`) untested in `r027c` (and absent from `py/tests/test_cut.py`).
- **Live Verification on Air:** Running `cut.forge_eval_energy(U, thf, REFS, H8, fx4, shots_per_group=20000)` through `ReadoutFix(dm, list(hw.struct.ro_u[:4]), list(hw.struct.ro_d[:4]), 4)` completes in `< 0.05 s`, yields `-74.20981 +- 0.0072 Ha` (`0.17 sigma` from readout-free `-74.20859 Ha`, flags `0x10004`), and provides a direct apples-to-apples comparison on the same 8Q state showing Track (a)'s `63x` smaller shot standard error (`+- 7.2 mHa`) relative to Track (b) `W1 4+4` `ReadoutFix(5)` (`+- 451.3 mHa`).
- **Required Fix:** Add the Track (a) `W1 forged E (4Q)` `ReadoutFix(4)` row (`shots_per_group = 20000`, checking `HYQ_FLAG_MITIGATED` and `sig <= 4.0` using `math.sqrt(max(r.energy_var, 0.0))`) to the `ReadoutFix` table in `noisy(out)`.

### `NIT-01` — `examples/cut_forge_workflows.py:770`: Document physical-layout routing nuance of static C `ReadoutFix(m)` on heterogeneous sub-circuit batches

- **Location:** `examples/cut_forge_workflows.py:770` (`ReadoutFix(dm, list(hw.struct.ro_u[:m]), list(hw.struct.ro_d[:m]), m)`).
- **Observation:** On T-shaped 5Q `ibmq-ourense-2019-09-29`, `hyq.Compiler(hw)` routes `68/76` sub-circuits of `W4 p=1` and `56/56` sub-circuits of `W1 4+4` to non-identity physical layouts `nat->layout[]` (e.g., `(3, 0, 2, 1)` and `(4, 3, 1, 2, 0)`). Because frozen `HYQ_ABI = 3`'s single C `hyq_readout_fix_new` takes one static logical-wire slice `ro_u[:m]` for the entire multi-item request, exact `shots = 0` probing reveals a small residual layout-mismatch offset (`1.169e-3` on `W4 p=1`, removing `98.8%` of readout bias; `17.40 mHa` on `W1 4+4`, removing `72.4%`) versus `0.000e+00` for per-item `nat->layout[]`-routed `ReadoutFix`. Because Ourense's physical readout rates are near-uniform (`1.1%–3.1%`), this residual sits `< 0.26 sigma` at `20,000` shots and satisfies `01_brief`'s `ReadoutFix(max_exec_qubits)` contract, so a one-line inline comment noting per-item layout routing (`providers.slice_physical_readout`) for strongly asymmetric hardware suffices.

---

## 5. Explicit Rulings on All Strike Disclosures (`strike-report.md` §2 & §6)

| # | Strike Disclosure | Ruling | Audit Basis |
|---|---|---|---|
| **1** | **W3 uses exact two-sided Gram `<psi_i\|H\|psi_j>` instead of `p027` Toeplitz shortcut `<ref\|H U^d\|ref>`** (§2.1) | **`ACCEPT`** | Independently verified: `[U_step(dt=0.40), H] != 0`, so Toeplitz `H_d` gives `-7.719420 < E_0 = -7.448788` at `M = 4` (non-variational). Two-sided `CTRL_BOTH` cut Gram (`T_a T_b <= 4096`, width `4Q`) is strictly variational (`-7.217007 >= E_0`), removes `48.19% >= 45%` of error with `0` params, and prints Toeplitz as contrast. |
| **2** | **W1 `HOMOTOPY` block-VQE (`18.84 mHa`) and `4 x 2Q` (`0.80 mHa` above RHF) energies** (§2.2) | **`ACCEPT`** | Independently verified: on `w1_circuit("4x2")`, `\|\|grad E(0)\|\|_inf == 0.0` and random-start BFGS converges to `E_RHF = -74.96292718 Ha` (the reference determinant is a local minimum of that 1-layer particle-number-breaking `RY-CZ` circuit). Reporting un-cherry-picked optimizer outcomes obeys `_shared/honesty-rules.md` Rule 5, while `4Q+4Q` forging and `CutVQE` both hit `1.3090 mHa < 1.6 mHa`. |
| **3** | **W2 forged LCU VQLS companion row and W3 forging arm omitted** (§2.3, §2.4) | **`ACCEPT`** | Checked against `r027c/01_brief/output/brief.md` and `p027` v2 §5.2–§5.3 & §6.2 `G6`: `01_brief` W2 did not request forged LCU VQLS, `p027` §5.3 W3 defines no forging arm, and neither appears in Kill Gate `G6`. Frozen `include/hyq/cut.h` provides Rayleigh-quotient state forging (`hyq_forge_eval_energy`), not cross-state forged LCU/Krylov overlaps, and zero-parameter Trotter Krylov states lack a low-rank `4\|4` Schmidt decomposition. |
| **4** | **W4 `4 x 2Q` graph uses 4-dimer chain (`EDGES4`, Max-Cut `5.5`) instead of `p027` 3-cluster graph (`EDGES3`)** (§2.5) | **`ACCEPT`** | Independently proved via `hyq_cut_auto_partition(ans3, 4, max_block_qubits=2)`: `EDGES3` requires **at least `5` cut edges** (`T^2 = 1024`) under every `4 x 2Q` partition because its two triangles straddle 2Q blocks. `EDGES3` is used verbatim for the `p = 1` (`0.8988`) and `p = 2` (`0.9429`) gates, while `EDGES4` cleanly realizes `k_cuts = 3, T^2 = 64` over `MuxBackend(4 x 3Q)`. |
| **5** | **GPU default (`HYQ_USE_GPU` unset runs W1–W4 on CPU + Section `G` on GPU; `HYQ_USE_GPU=1` runs W1–W4 on GPU too)** (§2.6) | **`ACCEPT`** | Verified live on `laptop-01` `RTX 3050 Ti` (`312.1 s` unset vs `508.1 s` `HYQ_USE_GPU=1`) and Air (`HYQ_USE_GPU=1` fails closed with `rc = 1`). Thousands of `2Q–5Q` sub-circuits are launch-bound on GPU, so keeping default CI runtime at `~312 s` while still executing full 6-engine GPU parity in Section `G` (and full GPU workflows under `HYQ_USE_GPU=1`) is sound engineering. |
| **6** | **Aborted memcheck run record `runs/20261228T172856Z-laptop-01-cut-workflows-memcheck/`** (§2.7) | **`ACCEPT`** | Retaining killed `dispatch.py` records in the append-only `runs/` ledger alongside the superseding passing run `runs/20261228T175746Z-laptop-01-cut-workflows-memcheck-default/` (`2832.8 s`, `0 errors, 0 bytes leaked`) preserves audit history cleanly. |
| **7** | **Strike fleet runs executed against `3acce0f` Python prior to `cd6c7be` `r027b` re-strike (+ §2.8 `3e-5 Ha` cross-host noisy forged drift)** (§6, §2.8) | **`ACCEPT`** | Independently re-verified live against `45e0d10` (`sha256`-matched `cd6c7be` Python) on Air (`12.5 s` + `make test-examples` `12.9 s`) and `laptop-01` `RTX 3050 Ti` (`312.1 s` default, `508.1 s` `HYQ_USE_GPU=1`, `112 s` `compute-sanitizer`). The `3e-5 Ha` cross-host noisy drift (`-74.15270` Air vs `-74.15273` `laptop-01`/`laptop-02`) is benign `~1e-5` rad `COBYLA` `theta*` drift along a near-flat noiseless direction (`E_noiseless = -74.99412077` to 10 digits on all hosts) evaluated on the non-stationary noisy surface. |

---

## 6. Reproduction Commands

```sh
# 1. Scope, boundaries, links & banned-word audit
git diff cd6c7be..45e0d10 --stat
python3 -B _tools/check_boundaries.py
python3 -I _tools/links.py

# 2. Local Air CPU execution, stdlib firewall & fail-closed HYQ_USE_GPU=1 check
PYTHONPATH=py DYLD_LIBRARY_PATH=build python3 -B examples/cut_forge_workflows.py
HYQ_USE_GPU=1 PYTHONPATH=py DYLD_LIBRARY_PATH=build python3 -B examples/cut_forge_workflows.py  # exits 1
make test-examples PYTHON="python3 -B"

# 3. Live laptop-01 RTX 3050 Ti execution (default, HYQ_USE_GPU=1, and compute-sanitizer memcheck)
ssh odanaci@odanaci-creator-m16-a11ud 'cd ~/hyq_work/qiskit_scaluq_c && export PATH=/usr/local/cuda/bin:$PATH && PYTHONPATH=py LD_LIBRARY_PATH=build python3 -B examples/cut_forge_workflows.py'
ssh odanaci@odanaci-creator-m16-a11ud 'cd ~/hyq_work/qiskit_scaluq_c && export PATH=/usr/local/cuda/bin:$PATH && HYQ_USE_GPU=1 PYTHONPATH=py LD_LIBRARY_PATH=build python3 -B examples/cut_forge_workflows.py'
```
