# Polemos Red-Team Audit — `r027c-cut-workflows-gpu` (`03_polemos`)

- **Auditor:** `carbon` (Gemini Carbon High — cold context, zero builder transcript or `_shared/blueprint.md` loaded)
- **Re-Audit #1 Target Commit:** `0267915` (`claude-opus-hitman` re-strike 1, diff against initial strike `45e0d10` / `r027b` v3 `6ec6dab`)
- **Re-Audit #1 Verdict:** **`PASS`** (`0 BLOCKER`, `0 MEDIUM`, `1 NIT` — `3/3` prior findings closed)
- **Initial Audit Target Commit:** `45e0d10` (`FAIL`: `0 BLOCKER`, `2 MEDIUM`, `1 NIT`)

---

## 0. Re-Audit #1 (`0267915`) — Closure Ledger & Live Fleet Verification

### 0.1 Scope, Frozen ABI & Hygiene Verification (`0267915`)

| Check | Command / Method | Result |
|---|---|---|
| Re-strike commit scope (`0267915`) | `git show --name-status 0267915` & `git diff 45e0d10..0267915 -- examples/cut_forge_workflows.py` | **PASS** — `7` files (`120` insertions, `13` deletions) strictly inside `examples/cut_forge_workflows.py` (`887` -> `906` lines), `runs/20261228T194828Z-laptop-01-cut-workflows-gpu-default-v2/`, and `agent_notebook/rounds/r027c-cut-workflows-gpu/02_strike/output/{strike-report.md,check.md}`. Zero touches to `include/`, `alg/`, `core/`, `compile/`, `sim/`, `cal/`, `opt/`, `py/`, or `wiki/`. |
| Frozen ABI & `cut.h` invariance | `git log -n 1 --oneline -- include/hyq/core.h include/hyq/cut.h alg/` | **PASS** — `HYQ_ABI = 3` (`include/hyq/core.h:13`) and `include/hyq/cut.h` untouched (last modified in closed `r027a` commit `619c345`). |
| Boundary, link & banned-word firewall | `python3 -B _tools/check_boundaries.py`, `python3 -I _tools/links.py`, case-insensitive word-boundary scan across `examples/cut_forge_workflows.py`, `strike-report.md`, `check.md`, new `runs/` record, and `git show 0267915` | **PASS** — `check_boundaries.py` `pass`; `links.py` `2017` files / `3858` links checked, `0` broken; `0` banned domain words anywhere in added lines or code. |

### 0.2 Prior Finding Closure Ledger (`3/3` Closed)

| ID | Prior Severity | Location in `0267915` | Verification & Adversarial Hostile-Mutation Evidence | Status |
|---|---|---|---|---|
| `MEDIUM-01` | `MEDIUM` | `examples/cut_forge_workflows.py:820,869-876` | **Verified fixed.** `probe()` line `820` now reads `f.energy_var` directly (`v.append(("W1 forged E", f.energy, f.energy_var))`). `gpu_parity()` lines `869-876` compute `pos = all(a[2] > 0 and b[2] > 0 for a, b in zip(pc, pg))`, print per-quantity `CPU val +- sd` vs `GPU val +- sd`, and enforce `expect(pos and len(zs) == len(pc) == 6 and max(zs) <= 3.5, ...)`. Hostile mutation probes (`/tmp/r027c_reaudit/hostile_mutation_probe.py` & `/tmp/r027c_reaudit/hostile_backend_probe.py`) confirm fail-closed rejection on: (a) `0.0` variance on CPU (`zero_var_forged_cpu`), (b) `0.0` variance on GPU (`zero_var_forged_gpu`), (c) negative variance (`neg_var_cut_gpu`), (d) `NaN` variance (`nan_var_forged_gpu`), (e) `3.55 sigma > 3.5 sigma` discrepancy (`gt_3.5_sigma_forged`), and (f) `10/10` C-ABI `hyq_result` injections of `NaN`/`+Inf` mean or `NaN`/`+Inf`/`< 0` variance across `forge_eval_energy` and `cut_eval_observable` (`HYQ_E_NUMERIC = -3`). | **`CLOSED`** |
| `MEDIUM-02` | `MEDIUM` | `examples/cut_forge_workflows.py:772-790` | **Verified fixed.** `noisy()` now evaluates Track (a) `"W1 forged E (4Q, Track a)"` (`forge_eval_energy` under `ReadoutFix(4)` at `shots_per_group = 20000` inside `with hyq.ReadoutFix(...) as fx:`) alongside both Track (b) cut rows (`W4 p=1` `ReadoutFix(4)` and `W1 4+4` `ReadoutFix(5)`), asserting `bool(flags & _abi.HYQ_FLAG_MITIGATED) and sd > 0 and sig <= 4.0`. Live Air measurement: `-74.20981 +- 0.0072 Ha` vs readout-free `-74.20859 Ha` (`0.17 sigma`; `63x` smaller shot standard error than `W1 4+4` Track (b) `+- 0.4513 Ha` on the same 8Q state). Live `laptop-01` measurement: `-74.20957 +- 0.0072 Ha` vs `-74.20863 Ha` (`0.13 sigma`). Hostile mutation probe (`/tmp/r027c_reaudit/hostile_noisy_probe.py`) confirms fail-closed rejection when `energy_var == 0.0`, when `HYQ_FLAG_MITIGATED` is cleared, or when `|val - E0| > 4 sigma` (`6.80 sigma`). | **`CLOSED`** |
| `NIT-01` | `NIT` | `examples/cut_forge_workflows.py:775-778` | **Verified fixed.** Four-line inline comment documents that C `ReadoutFix(m)` takes one static slice `ro_u[:m]` / `ro_d[:m]` for the request while compiler routing maps sub-circuits onto distinct physical layouts, notes Ourense's near-uniform `1.1–3.1%` rates keep the residual well inside shot uncertainty, and directs callers on strongly asymmetric devices to `hyq.providers.slice_physical_readout`. | **`CLOSED`** |

### 0.3 Live Re-Audit Fleet Measurements (`0267915`)

1. **Air CPU (`Apple clang`, cold-auditor live runs at `0267915`):**
   - *Strict `sys.meta_path` stdlib & sibling-isolation firewall (`/tmp/r027c_reaudit/air_audit_runner.py` blocking `numpy`, `scipy`, `matplotlib`, `qiskit`, `ffsim`, `qising`, `torch`, `jax`, `pennylane`):* **`PASS`** (`rc = 0`, `13.0–13.4 s`, `0` blocked modules loaded).
   - *Pre-GC C handle lifecycle (`gc.disable()` across 2 consecutive in-process `main()` executions):* **`PASS`** — Run 1: **`120` created, `120` destroyed (`0` alive, `100%` closed pre-GC)**; Run 2 cumulative: **`240` created, `240` destroyed (`0` alive, `100%` closed pre-GC)**.
   - *Bit-for-bit determinism:* **`PASS`** — stdout (modulo elapsed timings) is bit-for-bit identical across both 2 consecutive in-process `main()` calls (`True`) and 2 independent subprocess runs (`True`).
   - *Fail-closed `HYQ_USE_GPU=1` without CUDA:* **`PASS`** — exits `rc = 1` with `HYQ_USE_GPU=1 but this build / host has no CUDA device`.
   - *Test targets `make test-examples PYTHON="python3 -B"` and `make -C examples test PYTHON="python3 -B"`:* **`PASS`** (`rc = 0` on both; all 3 C `-O2 + UBSan` binaries and all 7 Python examples pass).

2. **`laptop-01` (`odanaci@odanaci-creator-m16-a11ud`, `NVIDIA GeForce RTX 3050 Ti Laptop GPU`, `sm_86`, `sha256`-verified identical to `0267915` across `examples/cut_forge_workflows.py` and all `19/19` `py/hyq/*.py` files, clean workspace untouched):**
   - *Default mode (`HYQ_USE_GPU` unset — `W1`–`W4` + Section `N` on CPU, Section `G` 6-engine parity on `RTX 3050 Ti`):* **`PASS`** (`rc = 0` in **`318.9 s`**).
   - *Section `N` (`G6` noisy Ourense `SUPEROP_2N`):*
     - `W1 forged E (4Q, Track a)` `ReadoutFix(4)` (`20,000` shots): `-74.20957 +- 0.0072 Ha` vs readout-free `-74.20863 Ha` (**`0.13 sigma`**).
     - `W4 p=1 cut <H_C> (4Q, Track b)` `ReadoutFix(4)` (`20,000` shots): `-5.49553 +- 0.0045` vs `-5.49023` (**`1.17 sigma`**).
     - `W1 4+4 cut <H> (5Q, Track b)` `ReadoutFix(5)` (`20,000` shots): `-74.27818 +- 0.4513 Ha` vs `-73.92702 Ha` (**`0.78 sigma`**).
     - `ZNE(1,3,5)`: forged `-74.76032 Ha` (moves from `-74.20863 Ha` toward noiseless `-74.99412 Ha`); `W4 p=1` `-5.46710`; 2-device noisy `MuxBackend` == single device (`-5.394911563095`).
   - *Section `G` (`G7` CPU vs `RTX 3050 Ti` CUDA parity across `12` deterministic + `6` shot quantities):*
     - Deterministic engines (gate `<= 1e-11`): noiseless `NATIVE_SV` **`1.4e-14`**, noiseless `PTM_PAULI` **`1.4e-14`**, noiseless `SUPEROP_2N` **`4.3e-14`**, Ourense `PTM_PAULI` **`1.4e-14`**, Ourense `SUPEROP_2N` **`1.4e-14`**.
     - `TRAJECTORIES` (`4,000` shots/group, independent seeds `9` vs `11`, gate `6/6` positive-variance & `max z <= 3.5 sigma`): **`6 / 6` quantities verified, `max |CPU - GPU| = 1.6859 sigma` (`1.69 sigma` printed)**:
       - `W1 forged E` (Track a): CPU `-74.120451 +- 0.015234` vs GPU `-74.152972 +- 0.015216` (**`1.5104 sigma`**)
       - `W1 cut 4+4` (Track b): CPU `-73.178925 +- 0.885574` vs GPU `-74.811358 +- 0.890298` (**`1.3000 sigma`**)
       - `W1 cut 4x2` (Track b): CPU `-76.613960 +- 2.181613` vs GPU `-74.795769 +- 2.171057` (**`0.5907 sigma`**)
       - `W2 <A^2>` (Track b): CPU `0.443692 +- 0.046349` vs GPU `0.557128 +- 0.048774` (**`1.6859 sigma`**)
       - `W4 p=1` (Track b): CPU `-5.421932 +- 0.010575` vs GPU `-5.400268 +- 0.010755` (**`1.4363 sigma`**)
       - `W4 p=2` (Track b): CPU `-5.521907 +- 0.016251` vs GPU `-5.527672 +- 0.016121` (**`0.2518 sigma`**)

### 0.4 Remaining Non-Blocking Observation (`0 BLOCKER`, `0 MEDIUM`, `1 NIT`)

- **`NEW-NIT-01` (`examples/cut_forge_workflows.py:869-876` — Optional `math.isfinite` guard in `gpu_parity()` if `probe()` were ever synthetically mocked outside `hyq`):** Against real `hyq` backends, `alg/src/cut.c:311-312,1248` and `alg/src/forge.c:755,876,886` strictly validate `isfinite(...)` on every backend mean, variance, and reconstructed energy, failing closed with `HYQ_E_NUMERIC (-3)` (`10/10` verified in `hostile_backend_probe.py`). If `probe()` itself were directly mocked in Python (bypassing C `HYQ_E_NUMERIC`) to inject raw `+Inf` variance (`float("inf") > 0` is `True`, yielding `z = 0.0`) or `NaN` value at index `>= 1` (`max([1.5, float("nan")]) == 1.5` in Python), adding `math.isfinite` to `pos` / `zs` would make the Python assertion self-contained even under pure-Python mocks. Non-blocking (`HYQ_E_NUMERIC` already makes those states unreachable in `hyq`).

---

## 1. Initial Audit Record (`45e0d10` — Preserved for Audit Trail)

### 1.1 Initial Executive Summary (`45e0d10`)

`claude-opus-hitman`'s initial `r027c` strike (`examples/cut_forge_workflows.py`, 887 lines, wired into `examples/Makefile` and `examples/CONTEXT.md`) was mathematically sharp, stdlib-pure, leak-free (`0` bytes leaked under CUDA `compute-sanitizer`), and bit-for-bit deterministic on CPU. Independent dense `256 x 256` statevector/matrix referees confirmed every physics figure across `W1`–`W4`, including Opus's genuine catch that the `p027` §5.3 one-sided Toeplitz Krylov shortcut `H_d = <ref|H U^d|ref>` violates the Rayleigh–Ritz variational bound under Trotter non-commutativity (`-7.719420 < E_0 = -7.448788` at `M = 4`), whereas Opus's exact two-sided `CTRL_BOTH` cut Krylov Gram stays strictly variational (`-7.217007 >= E_0`, `48.19%` error removed, `|cut - uncut| = 2.4e-14`).

Two `MEDIUM` caller-side omissions (`MEDIUM-01`: `getattr(f, "variance", 0.0)` instead of `f.energy_var` dropping Track (a) from `G7` `TRAJECTORIES` parity; `MEDIUM-02`: Track (a) `ReadoutFix(4)` omitted from Section `N` `G6`) and one `NIT` (`NIT-01`: static readout-slice routing note) were flagged in `d33c9d6` and are **all closed in `0267915`** (§0.2 above).

---

## 2. Independent Referee Verification (`W1`–`W4`, `G6`, `G7`)

### 2.1 `W1` — 8Q Active-Space VQE (`185` Pauli Terms, Blocked-Spin Jordan–Wigner)
- **Provenance vs Tutorial `4.1` (`_tutorial_utils.py`):** Comparing `wf.tensors()` / `E_CORE` against first-principles active-space integrals gives `max|h1_wf - h1_ref| = 8.33e-16`, `max|g2_wf - g2_ref| = 2.22e-16`, `|E_CORE - e_core_ref| = 1.14e-13 Ha`, and full `256 x 256` eigenspectrum parity `max|eig_blocked - eig_interleaved| = 3.41e-13 Ha`.
- **Census & Reference Energies:** Verified `185 = 1 (I) + 28 (A) + 28 (B) + 128 (even-Y A x B)` (`0` odd-`Y` cross terms), `E_RHF = <0x33|H_8|0x33> = -74.9629272093 Ha`, and `(2a, 2b)` `36 x 36` sector `E_FCI = -74.9954297669 Ha` (matching the full `256 x 256` ground eigenvalue `-74.9954297669 Ha` to `1.56e-13 Ha`; correlation energy `32.502558 mHa`).
- **Track (a) `4Q + 4Q` Entanglement Forging (`G3.2`):** Independent `16 x 16` `RefStatevector` construction of `U(theta*)` (`3`-layer `EDDINS_CZ`, `9` params, `REFS = [0b0011, 0b0101, 0b1010]`) assembled into the explicit `256`-amplitude state `|\Psi_{\text{forged}}\rangle = \sum_{n=0}^2 \lambda_n^* (U|b_n\rangle)^{\otimes 2}` gives `||\Psi_{\text{forged}}||_2 = 1.0 - 7e-16` and `<Psi_forged|H_8|Psi_forged> = -74.99412077259942 Ha` vs `forge_eval_energy = -74.99412077259976 Ha` (**`|diff| = 3.41e-13 Ha <= 1e-8 Ha`**; `0.0` vs 8Q mirror on Air / `1.4e-13` on `laptop-01`, `<= 3.7e-13` Heisenberg, `0.0` product prep). Measured FCI gap is **`1.3090 mHa < 1.6 mHa`** (`||grad E(theta*)||_inf = 3.34e-7`); `k = 1` product forging reaches `-74.96292711 Ha` (`1.0e-7 Ha` above `E_RHF`).
- **Track (b) `4Q + 4Q` (`k_cuts = 2, T^2 = 16, dedup = 20, width = 5Q`) & `4 x 2Q` (`k_cuts = 3, T^2 = 64, dedup = 26, width = 3Q`):** Direct `256`-dim statevector fidelity between `|\Psi_{\text{forged}}\rangle` and `schmidt_circuit(U)` at `x_star` is `1 - F = 2.89e-15` (`|cut - forged| <= 3.7e-13 Ha`). Independent `CutVQE` over `MuxBackend(2 x 5Q)` reaches `-74.99412077 Ha` (`1.3090 mHa` above `E_FCI`), with `|cut - uncut 8Q| <= 2.7e-13 Ha` (`4+4`) and `<= 1.4e-13 Ha` (`4x2`). All initial points are uniform random draws (`Random(1)`, `Random(5)`, `Random(11)`) with zero answer-tuning (`_shared/honesty-rules.md` Rule 5).

### 2.2 `W2` — 8Q Multi-Cut VQLS (`256 x 256` Linear System `A x = b`)
- **Independent Dense Referee:** Exact `256 x 256` matrix `A` is real symmetric positive-definite with `\lambda_{\min}(A) = 0.26903464`, `\lambda_{\max}(A) = 4.73096536`, `\kappa(A) = 17.584968`, and `|<b|x^*>|^2 = 0.867832`.
- **Rational Rotosolve & Honesty Control (Trap `#2`):** Verified algebraically that both `<psi|A^2|psi>` and `|<b|A|psi>|^2` have pure Fourier degree `1` (`1, cos s, sin s`) in each untied `RY` angle, so the 3-point `{0, +-2pi/3}` coordinate solver is exact in 1-D. Starting from `cost = 0.99836` (`fidelity < 0.002`, zero answer-tuning), `8` sweeps (`768` `(num, den)` cut evaluations on `2Q/3Q` registers, `k_cuts = 3, T^2 = 64, dedup = 26`) reach `cost = 0.179468` and exact solution fidelity **`|<x^*|psi(theta^*)>|^2 = 0.977535 >= 0.97`**, matching uncut 8Q `(num, den)` to **`<= 2.3e-15`** and matching the `4Q + 4Q` companion (`k_cuts = 1, T^2 = 4, dedup = 6, width = 5Q`) to `<= 1.2e-14`. Equal-budget Trap `#2` control (`768` uniform `[-pi, pi]^{32}` draws, selecting the minimum-cost draw) yields `best_rand = 0.1919` (**`5.095x > 5x` margin**) and median `0.0004` (`> 2,400x`).

### 2.3 `W3` — 8Q Real-Time Quantum Krylov (`3 + 3 + 2` TFIM Across Cut Bridges)
- **Independent Dense Referee & Variational Proof:** Dense `256 x 256` diagonalization confirms `E_0 = -7.44878790` (`E_1 = -7.23274007`, `E_ref = -7.001416`). Because the first-order Trotter step `U_step(dt = 0.40)` does not commute with `H`, `H^{\text{Toep}}_{ij} = <ref|H U_{\text{step}}^{j-i}|ref>` (`i <= j`) differs from `<psi_i|H|psi_j> = <ref|(U_{\text{step}}^\dagger)^i H U_{\text{step}}^j|ref>` and produces a non-variational root `-7.71941990 < E_0` at `M = 4`.
- **Two-Sided Cut `CTRL_BOTH` Krylov Gram:** `M = 2 / 3 / 4` (`k_cut(max) = 2 / 4 / 6`, `T_a T_b = 16 / 256 / 4096`, max width `4Q`, `0` variational parameters) yields `-7.186132 / -7.197681 / -7.217007`, strictly above `E_0`, monotonically decreasing, removing **`41.29% / 43.87% / 48.19% >= 45%`** of the initial energy error, and matching uncut 8Q matrix elements to **`<= 2.4e-14`** (`4.9e-14` under `HYQ_USE_GPU=1`).

### 2.4 `W4` — 8Q Multi-Cluster QAOA Max-Cut (`K = 3` & `K = 4`)
- **Brute-Force Optima & Ratios:** Exhaustive `256`-cut enumeration confirms `opt(EDGES3) = 6.2000` and `opt(EDGES4) = 5.5000`. On `EDGES3` (`3+3+2`, max width `4Q`), `p = 1` (`k_cuts = 2, T^2 = 16, dedup = 16`) reaches `<H_C> = -5.572792` (**ratio `0.898837 >= 0.89`**, `|cut - 8Q| <= 3.6e-15`) and `p = 2` (`k_cuts = 4, T^2 = 256, dedup = 156`) reaches `<H_C> = -5.846103` (**ratio `0.942920 >= 0.94`**, `|cut - 8Q| <= 1.2e-14`). On `EDGES4` (`4 x 2Q` routed over `MuxBackend(4 x 3Q)`, `k_cuts = 3, T^2 = 64, dedup = 26, width = 3Q`), `p = 1` reaches `<H_C> = -4.523716` (ratio `0.8225`, `|cut - 8Q| <= 6.2e-15`).

---

## 3. Explicit Rulings on All Strike Disclosures (`strike-report.md` §2 & §6)

| # | Strike Disclosure | Ruling | Audit Basis |
|---|---|---|---|
| **1** | **W3 uses exact two-sided Gram `<psi_i\|H\|psi_j>` instead of `p027` Toeplitz shortcut `<ref\|H U^d\|ref>`** (§2.1) | **`ACCEPT`** | Independently verified: `[U_step(dt=0.40), H] != 0`, so Toeplitz `H_d` gives `-7.719420 < E_0 = -7.448788` at `M = 4` (non-variational). Two-sided `CTRL_BOTH` cut Gram (`T_a T_b <= 4096`, width `4Q`) is strictly variational (`-7.217007 >= E_0`), removes `48.19% >= 45%` of error with `0` params, and prints Toeplitz as contrast. |
| **2** | **W1 `HOMOTOPY` block-VQE (`18.84 mHa`) and `4 x 2Q` (`0.80 mHa` above RHF) energies** (§2.2) | **`ACCEPT`** | Independently verified: on `w1_circuit("4x2")`, `\|\|grad E(0)\|\|_inf == 0.0` and random-start BFGS converges to `E_RHF = -74.96292718 Ha` (the reference determinant is a local minimum of that 1-layer particle-number-breaking `RY-CZ` circuit). Reporting un-cherry-picked optimizer outcomes obeys `_shared/honesty-rules.md` Rule 5, while `4Q+4Q` forging and `CutVQE` both hit `1.3090 mHa < 1.6 mHa`. |
| **3** | **W2 forged LCU VQLS companion row and W3 forging arm omitted** (§2.3, §2.4) | **`ACCEPT`** | Checked against `r027c/01_brief/output/brief.md` and `p027` v2 §5.2–§5.3 & §6.2 `G6`: `01_brief` W2 did not request forged LCU VQLS, `p027` §5.3 W3 defines no forging arm, and neither appears in Kill Gate `G6`. Frozen `include/hyq/cut.h` provides Rayleigh-quotient state forging (`hyq_forge_eval_energy`), not cross-state forged LCU/Krylov overlaps, and zero-parameter Trotter Krylov states lack a low-rank `4\|4` Schmidt decomposition. |
| **4** | **W4 `4 x 2Q` graph uses 4-dimer chain (`EDGES4`, Max-Cut `5.5`) instead of `p027` 3-cluster graph (`EDGES3`)** (§2.5) | **`ACCEPT`** | Independently proved via `hyq_cut_auto_partition(ans3, 4, max_block_qubits=2)`: `EDGES3` requires **at least `5` cut edges** (`T^2 = 1024`) under every `4 x 2Q` partition because its two triangles straddle 2Q blocks. `EDGES3` is used verbatim for the `p = 1` (`0.8988`) and `p = 2` (`0.9429`) gates, while `EDGES4` cleanly realizes `k_cuts = 3, T^2 = 64` over `MuxBackend(4 x 3Q)`. |
| **5** | **GPU default (`HYQ_USE_GPU` unset runs W1–W4 on CPU + Section `G` on GPU; `HYQ_USE_GPU=1` runs W1–W4 on GPU too)** (§2.6) | **`ACCEPT`** | Verified live on `laptop-01` `RTX 3050 Ti` (`318.9 s` unset vs `508.1 s` `HYQ_USE_GPU=1`) and Air (`HYQ_USE_GPU=1` fails closed with `rc = 1`). Thousands of `2Q–5Q` sub-circuits are launch-bound on GPU, so keeping default CI runtime at `~315 s` while still executing full 6-engine GPU parity in Section `G` (and full GPU workflows under `HYQ_USE_GPU=1`) is sound engineering. |
| **6** | **Aborted memcheck run record `runs/20261228T172856Z-laptop-01-cut-workflows-memcheck/`** (§2.7) | **`ACCEPT`** | Retaining killed `dispatch.py` records in the append-only `runs/` ledger alongside the superseding passing run `runs/20261228T175746Z-laptop-01-cut-workflows-memcheck-default/` (`2832.8 s`, `0 errors, 0 bytes leaked`) preserves audit history cleanly. |
| **7** | **Initial fleet runs against `3acce0f` Python + `3e-5 Ha` cross-host noisy forged drift** (§6, §2.8, §7) | **`ACCEPT`** | Re-strike 1 (`0267915`) and our cold re-audit execute directly against the final `r027b` v3 (`6ec6dab`) Python on both Air and `laptop-01` (`sha256`-identical across all `19/19` `py/hyq/*.py` files). The `3e-5 Ha` cross-host noisy drift (`-74.15270` Air vs `-74.15273` `laptop-01`) is benign `~1e-5` rad `COBYLA` `theta*` drift along a near-flat noiseless direction (`E_noiseless = -74.99412077` to 10 digits on all hosts) evaluated on the non-stationary noisy surface. |

---

## 4. Reproduction Commands (`0267915`)

```sh
# 1. Scope, boundaries & ICM link audit
git show --stat 0267915
git diff 45e0d10..0267915 -- examples/cut_forge_workflows.py
python3 -B _tools/check_boundaries.py
python3 -I _tools/links.py

# 2. Local Air CPU execution, fail-closed HYQ_USE_GPU=1 check & example suite
PYTHONPATH=py DYLD_LIBRARY_PATH=build python3 -B examples/cut_forge_workflows.py
HYQ_USE_GPU=1 PYTHONPATH=py DYLD_LIBRARY_PATH=build python3 -B examples/cut_forge_workflows.py  # exits 1
make test-examples PYTHON="python3 -B"
make -C examples test PYTHON="python3 -B"

# 3. Live laptop-01 RTX 3050 Ti CUDA parity execution (6 engines, 12 deterministic + 6/6 TRAJECTORIES quantities)
ssh odanaci@odanaci-creator-m16-a11ud 'cd ~/hyq_work/qiskit_scaluq_c && export PATH=/usr/local/cuda/bin:$PATH && PYTHONPATH=py LD_LIBRARY_PATH=build HYQ_LIB=$PWD/build/libhyq.so python3 -B examples/cut_forge_workflows.py'
```
