# Blueprint v0.4: ICM-Native C/C++ Engine for Hybrid Quantum Algorithms

**Version:** 0.4 (Final Pre-Freeze ICM & Polemos Edition) · **Date:** 2026-12-23 · **Repo:** `/Users/odanaci/Dropbox/SURF/qiskit_scaluq_c` · **Prefix:** `hyq`

> [!IMPORTANT]
> **ICM Context-Budget Rule:** Inside the repository, this file lives at `_shared/blueprint.md` as the **Umbrella Architectural Charter** read in full only by the project owner, **Orchestrator (Neon)** during phase planning, and **Carbon** during architectural disputes. Tactical runs (**Claude Opus Hitman** and **Helium** crew) load only `AGENTS.md` plus their assigned folder's `CONTEXT.md` and 1–2 named L3 `_shared/` slices (< 8,000 tokens total) so context compaction never triggers.

Claims carry one of three provenance tags:
- **`[tested]`** — measured in prototype runs on Linux / macOS, with numbers shown.
- **`[seed]`** — implemented and passing tests in the read-only `seed/` shelf (`composed_noise.py`, `pauli_engine.cpp`, `superop_engine.cpp`, `qiskit_frontend.c`, `noisy_core.cpp`).
- **`[expected]`** — architectural or analytical judgement awaiting its round `check.md` gate.

---

## 1. Mission & Outer/Inner C++ Loop Architecture

We are building a standalone C/C++ hybrid quantum engine—all compilation, AOT noise-channel absorption, cache-blocked simulation, classical hybrid optimization, and algorithm state machines in C/C++, commanded once per job from a thin Python skin (which also adapts Python-only cloud QPUs).

![Outer AOT compilation and noise attachment vs. inner 4x4 angle-rebind loop](/Users/odanaci/.gemini/antigravity/brain/6e9004ab-4024-4fd7-9100-a5b01e384916/architecture_loop.png)

### The Two-Timescale Execution Split

1. **Outer AOT Setup (Runs ONCE per unique circuit topology `(circuit->id, tail_id, fold)`):**
   - **Compile (`compile/`):** Qiskit C `2.6.3` / TKET C++ lowers logical `hyq_circuit` to native gates on `hyq_hardware` while keeping parameters as symbolic affine expressions.
   - **Attach Mitigation & Noise (`compile/` -> `sim/` plan cache):** Executes the **mandatory 6-step pass order** (`1. Optimize & Noise-Aware Route -> 2. Fold -> 3. Twirl -> 4. Merge 1Q Gates Only -> 5. ALAP Schedule Delays -> 6. DD`) and pre-composes gates, spectator idle relaxation, and gate noise into $4 \times 4$ 1Q transfer matrices, 16-entry **monomial** Clifford-twirled 2Q operators, or $16 \times 16$ dense 2Q operators, grouped into $k$-qubit L2-cache blocks (`k = 6`).
2. **Inner Hot Loop ↻ (Runs entirely in C/C++ across hundreds of optimizer steps):**
   - **Bind Angles:** Evaluates affine angles and updates only the parametric $4 \times 4$ register blocks (~128 FLOPs; static blocks and twirled/folded 2Q monomials are untouched).
   - **Simulate:** Evolves state via `pauli_engine` ($4^n$ real `double`s), `superop_engine` ($2n$-qubit `vec(rho)` with Hermitian tile mirroring), native C statevector, or unmodified Scaluq / Qulacs.
   - **Estimate:** Either `O(1)` per-term PTM array lookup (`shots == 0`, `HYQ_FLAG_EXACT`) or WHT + readout-confusion bitstring sampling (`shots > 0`), composed with `zne` (`HYQ_ZNE_EXPONENTIAL`) and `readout_fix`.
   - **Optimize:** Ask/tell `SPSA`, `COBYLA`, `CMA-ES`, or damped `Gauss-Newton` proposes next angles—identical whether backed by `sim` or a real cloud QPU adapter.

---

## 2. ICM Workspace Architecture & Five-Layer Token Budget

The repository `/Users/odanaci/Dropbox/SURF/qiskit_scaluq_c` is an **ICM Umbrella** governed by the 10 ICM invariants:

- **L0 (`AGENTS.md`, 37 lines):** Pure routing table (`CLAUDE.md` holds `@AGENTS.md`; `GEMINI.md` holds `@./AGENTS.md`).
- **L1 (`CONTEXT.md`, `agent_notebook/CONTEXT.md`, `map/AGENTS.md`):** Sub-tree routers and write-ownership rules.
- **L2 (Per-stage & per-library `CONTEXT.md`):** Explicit `## Inputs` (`Working` vs `Reference`), `Do NOT load`, numbered `## Process`, `## Outputs`, and executable `## Check` writing `check.md` (`pass` or `fail: <why>`).
- **L3 (`_shared/*.md` & `include/hyq/*.h`):** Small (<1,200-token) modular factory slices (`abi-rules.md`, `noise-math.md`, `honesty-rules.md`, `polemos-protocol.md`, `traps.md`, `fleet/*.md`).
- **L4 (`agent_notebook/rounds/rNNN-*/`, `runs/`, `hardware_configs/`, library `src/`):** Per-round and per-run artifacts indexed strictly via `python3 -I _tools/index.py` and validated via `python3 -I _tools/links.py`.

---

## 3. Model Tiering & The POLEMOS -> AUFHEBUNG Protocol

```mermaid
flowchart LR
    B["01_brief (Thesis Spec)<br/>Orchestrator (Neon) + Carbon<br/><8k-token brief.md + check.md"] --> S["02_strike (Implementation)<br/>Claude Opus Hitman OR Helium<br/>1 library folder + sanitizers"]
    S --> P["03_polemos (Red-Team Antithesis)<br/>Cross-Vendor Swap!<br/>Cold break attempt + check.md"]
    P -->|"fail: <why>"| S
    P -->|"pass"| A["04_aufhebung (Synthesis)<br/>Neon + Carbon<br/>Update traps.md & map/, promote"]
```

| Agent / Model | Role | Assigned Work | Never Used For |
|---|---|---|---|
| **Orchestrator (Neon)** *(Antigravity VS Code)* | **Team Lead & ICM State Keeper** | Long-horizon phase decomposition into <8k-token single-folder `01_brief` specs; assigning rounds; gating `04_aufhebung` | Boilerplate, repetitive compile/fix loops, plot formatting |
| **Carbon (High)** *(Antigravity VS Code)* | **Analytical Theorist & Chief Auditor** | Superoperator/PTM/Krylov derivations, ABI & header reviews, sketchy bug triage, `03_polemos` audits against Claude Opus strikes | Routine Slurm dispatch, file indexing, Python config glue |
| **Helium** *(Antigravity Subagents)* | **Fleet & Operations Workhorse** | `_tools/dispatch.py` runs across the 3 Tailscale laptops, Leiden `alice3`/`alice4`, and `delftblue`; daily IBM calibration fetches; CI boundary/link checks; thin `py/` glue | Editing frozen headers, inventing approximations, signing off `04_aufhebung` |
| **Claude Opus** *(Claude Code VS Code)* | **"The Hitman" (Striker & Breaker)** | Short-horizon, single-folder C/C++ kernel grinding (`02_strike`) until tolerances + sanitizers pass; cold zero-history assassination audits (`03_polemos`) on Antigravity code | Multi-library architecture, long-horizon planning, header edits |

---

## 4. Physics, Compiler Pass Order & Cache-Blocked Simulator Findings

All measured lessons from `seed/composed_noise.py`, `seed/pauli_engine.cpp`, `seed/superop_engine.cpp`, and Blank et al. (`arXiv:1909.02611v2`) are locked into `_shared/noise-math.md` and `_shared/traps.md`:

### 4.1 Exact Composed Noise Channel `(u, d, c)` & Infidelity Matching **`[seed]`**
With gate/delay time $T_g$, $0 < T_2 \le 2 T_1$, $a = e^{-T_g / T_1}$, $b = e^{-T_g / T_2}$, depolarizing parameter $p = 1 - \lambda$, and excited-state population $p_e = 1 / (1 + e^{h f / k_B T})$ *(using $hf$, fixing Blank et al. Suppl. Note III's stray $2hf$ copied from Aer 0.1.1)*:
- Coherence damping is $c = (1 - p) b$ and longitudinal damping is $\gamma_\parallel = 1 - u - d = (1 - p) a$ in both orders:
  - **Depolarizing first (`HYQ_NOISE_DEPOL_FIRST`, Qiskit Aer default, $\mathcal{E}_{\mathrm{tr}} \circ \mathcal{E}_{\mathrm{dep}}$):** $u = p_e(1-a) + \frac{ap}{2}$, $d = (1-p_e)(1-a) + \frac{ap}{2}$.
  - **Relaxation first (`HYQ_NOISE_THERMAL_FIRST`, $\mathcal{E}_{\mathrm{dep}} \circ \mathcal{E}_{\mathrm{tr}}$):** $u = (1-p)p_e(1-a) + \frac{p}{2}$, $d = (1-p)(1-p_e)(1-a) + \frac{p}{2}$.
- **Infidelity Anchors ($s_q = a_q + 2 b_q$):**
  - **1Q incoherent:** $1 - p = \frac{3(1 - 2\epsilon_1)}{s_q}$.
  - **1Q with offline coherent over-rotation $S(V^* \otimes V)$ by angle $\delta$:** $1 - p = \frac{3(1 - 2\epsilon_1)}{a + 2b\cos\delta}$ ($Z$-axis) or $\frac{3(1 - 2\epsilon_1)}{b + (a+b)\cos\delta}$ ($X/Y$-axis) **`[tested]`**.
  - **2Q correlated depolarizing (`HYQ_2Q_CORRELATED_DEPOL`, Aer $\ge 0.2.0$):** $1 - p_2 = \frac{5(3 - 4\epsilon_2)}{(1+s_j)(1+s_k) - 1}$. *(Never validate against Aer `0.1.x`, whose `5/3` bug gave $p_2 \approx 0.67$ instead of $0.0016$.)*
  - **2Q local per-wire channels (`HYQ_2Q_LOCAL_DEPOL`):** Solve $(1 + \lambda s_j)(1 + \lambda s_k) = 16 - 20\epsilon_2$ for $\lambda = 1 - p_{\mathrm{local}}$ *(using the 1Q formula overestimates 2Q error ~2.4x)*.
- **Below-Floor Calibrations (`ibmq_ourense` Q1 & Q4):** When $\epsilon < \epsilon_{\mathrm{floor}}(T_1, T_2)$ ($p < 0$), `_tools/verify_cal_cp.py` flags the exact qubits; `sim` supports `HYQ_CP_STRICT` (default `HYQ_E_CALIBRATION`), `HYQ_CP_CLIP_AER` ($p = 0$, matching Aer), and `HYQ_CP_RESCALE_TIME` (shortening effective relaxation duration to hit $\epsilon$ exactly).

### 4.2 Group Theory of Pauli Twirling, Zero-Extra-Cost Folding & Exponential ZNE **`[tested]`**
- **Pauli twirling yields a 15-rate stochastic Pauli channel, NOT 1-parameter depolarizing:** By Schur's lemma, twirling over the Pauli group keeps the entire 16-entry diagonal of the 2Q noise PTM (`N = diag(diag(N))`; on `CX(1,3)` of `ibmq_ourense`, $Z_1 I_3$ alone carries 44% of total error and rates span ~50x).
- **Why twirling unlocks ZNE:** Twirling eliminates coherent over-rotation drift (without twirling, ZNE *worsened* coherent Trotter error `0.069 -> 0.073`; with twirling + exponential fit `HYQ_ZNE_EXPONENTIAL`, ZNE reduced it `0.027 -> 0.001`!) and removes non-unital $|0\rangle$ pull. It requires **Clifford** 2Q gates (`CX`, `CZ`, `ECR`, `SWAP`).
- **Zero extra cost for folded gates (& fold 1Q + 2Q by default):** A Clifford 2Q PTM $G$ is a signed permutation (`is_monomial`). Times diagonal twirled noise $N$, $M = N G$—and any odd fold $M(N G^T M)^{(f-1)/2}$—has **at most 1 nonzero per row** (`Op.kind = 2`: 16 indices + 16 weights). Fold 1, 3, and 5 cost the exact same runtime! Moreover, folding 1-qubit gates alongside 2-qubit gates (`fold_one_qubit = 1` default) cut 8-qubit $\text{H}_4$ ZNE error from `0.015` down to `0.0004` **`[tested]`**.
- **Sampling vs. Averages:** For pure sampling algorithms (`SKQD`), twirling improved coherent-error TVD (`0.27 -> 0.10`) while slightly nudging pure $T_1/T_2$ noise (`0.09 -> 0.10`); ZNE stays strictly on `HYQ_AVERAGES` (and off by default for Krylov, where it lost in 9/12 settings **`[tested]`**).

### 4.3 Mandatory 6-Step Compiler Pass Order & Markovian DD Rule **`[tested]`**
1. **Pass Order in `compile`:** Qiskit opt levels 1–3 and TKET `RemoveRedundancies` cancel $CX^3 \to CX$. Pass order is strictly:
   **`1. Optimize & Noise-Aware Route` $\to$ `2. Fold` $\to$ `3. Twirl` $\to$ `4. Merge 1Q Gates Only` $\to$ `5. Schedule Delays (spectator wires!)` $\to$ `6. DD`**.
   *(Spectator Q4 idling through 576 ns `CX(1,3)` picks up `6.2e-3` error—18x its own gate error—so `idle_before` delays on spectator wires are mandatory.)*
2. **DD in QPU Export vs. Markovian Simulator:** DD refocuses slow quasi-static detuning (`0.0115 -> 0.0070`), not fast $T_1/T_2$; simulating noisy `X-X` pulses on top of a pure Markovian $T_1/T_2$ channel artificially degrades fidelity (`0.0062 -> 0.0070`). Therefore `compile` exports physical `CPMG`/`XY4` pulses to QASM3 for real QPUs, while `sim` models scheduled delays directly as relaxation channels using unprotected $T_2^*$ (`HYQ_DD_NONE`) vs DD-protected $T_2$ (`HYQ_DD_CPMG`/`XY4`).

### 4.4 Re-Verified Precision & CPU Speedups (`k`-Qubit Cache Blocking + 8-Wide Outer SIMD) **`[tested]`**

Re-run accuracy checks against independent referees (`Qiskit 2.6.3`, `Aer 0.18.4`, `Qulacs 0.6.14`, `Scaluq 0.2.0`):
- **Compiled & rebound circuit vs. Qulacs (noiseless):** max diff `3.5e-15`
- **Noisy density matrix vs. Qiskit Aer (`0.18.4`):** max diff `2.3e-10`
- **Folding, twirling, idling & DD vs. gate-by-gate reference:** max diff `5.1e-12`
- **Readout error vs. explicit confusion matrix / 1Q & 2Q infidelity anchor:** `6.7e-16` / `2.4e-16` (1Q), `3.6e-12` (correlated 2Q)

Both `pauli_engine.cpp` ($4^n$ real doubles, half the RAM, `O(1)` array-lookup expectations) and `superop_engine.cpp` ($2n$-qubit `vec(rho)` with upper-triangle Hermitian tile mirroring) group operations touching $\le k = 6$ qubits into L2 cache and vectorize `W = 8` outer blocks (`vector_size(64)`), turning 111–177 gates into ~5 memory sweeps.

*(Note: All prototype timings below were measured on a shared 2-core Intel Xeon 2.10 GHz cloud VM where absolute walltimes vary by up to ~2x between repeats; dedicated baselines will be recorded on the Tailscale laptops, `alice3`/`alice4`, and `delftblue`. On noiseless 14-qubit statevectors with 2 threads over 15 repeats, plain C `4.2 ms`, Scaluq `5.2 ms`, and Qulacs `6.2 ms` were a statistical tie [plain C won 8/15], confirming no fork is warranted.)*

| Engine Route (shared 2-core Xeon VM, ~2x repeat variance) | 10Q (147g) | 12Q (177g), Fold 1 | 12Q, Fold 3 | 12Q, Fold 5 | 12Q, Folds 1+3+5 |
|---|---|---|---|---|---|
| Qulacs `DensityMatrix` (3 separate / 1 composed channel) | 11.1 s / 5.7 s | — | — | — | — |
| Qulacs $2n$-qubit vector + optimizer | 0.26–0.28 s | 8.7–8.9 s | 26 s | 43–48.9 s | 78 s |
| Scaluq `0.2.0` $2n$-qubit vector + optimizer | 0.20–0.21 s | 4.8–6.0 s | — | — | — |
| **`superop_engine.cpp` ($k=6$, Hermitian mirror)** | **0.03 s** | **0.64–0.67 s** | **1.4 s** | **2.1 s** | **4.2 s** |
| **`pauli_engine.cpp` ($k=6$, twirled monomial)** | **0.02 s** | **0.36–0.53 s** | **0.40 s** | **0.38–0.55 s** | **1.1 s** |

Full noisy molecular/spin energy evaluations (`noisy_core` `[tested]`): $\text{H}_4$ (8Q) `0.86 ms`, spin chain (10Q) `22 ms`, $\text{LiH}$ (12Q) `0.51 s`, water $\text{H}_2\text{O}$ (14Q) `8.8 s` (`2.4 GB` RAM). *(For $>14$ noisy qubits, `HYQ_SIM_TRAJECTORIES` uses `composed_noise.py`'s identity-first Kraus set $K_0 = \sqrt{w}I$, running 18 noisy qubits near noiseless statevector cost.)*

---

## 5. Frozen C99 Contracts (`include/hyq/*.h`)

All 6 headers are implemented and verified warning-free under `-std=c99 -pedantic -Wall -Wextra -Werror` and `-std=c++17 -Wall -Wextra -Werror` in `/Users/odanaci/Dropbox/SURF/qiskit_scaluq_c/include/hyq/`:

- **`core.h`:** `HYQ_ABI = 2`, 18 logical gates (`HYQ_H`..`HYQ_PAULI_ROT` including 3-angle `HYQ_U3`, `HYQ_ECR`, `HYQ_RZZ`), `hyq_request` kinds (`HYQ_AVERAGES`, `HYQ_COUNTS`, `HYQ_EXACT_STATE`, plus reserved `HYQ_QUBO = 4` for D-Wave and `HYQ_ANALOG = 5` for neutral-atom analog hardware such as Pasqal so future analog adapters require zero ABI changes), `tail` body-sharing, `HYQ_FLAG_{EXACT, NOISELESS, MITIGATED, SYNTHETIC_SHOTS}`, `hyq_run` pre-request budget guard, and wrappers (`hyq_record_new`, `hyq_replay_new`, `hyq_zne_new` supporting `LINEAR`, `RICHARDSON`, `EXPONENTIAL`, and `EXP_ASYMPTOTIC`, `hyq_readout_fix_new`, `hyq_ref_statevector_new`).
- **`device.h`:** `hyq_hardware` (with `temperature_k`, `freq_ghz`, `T1`, `T2`, `T2star`, `eps1`, `t1`, `ro_u`, `ro_d`, directed `pairs`, `eps2`, `t2`, optional `gst_ptm1`/`gst_ptm2`) and `hyq_native` (symbolic affine CSR angle table, `op_flags`, `idle_before`).
- **`compile.h`:** Qiskit C `2.6.3` & TKET C++ backends, `fold_one_qubit`, `pauli_twirl_2q`, `dd_kind`/`dd_min_idle_us`, QASM3 exporter.
- **`sim.h`:** `NATIVE_SV`, `SCALUQ_SV`, `QULACS_SV`, `PTM_PAULI`, `SUPEROP_2N`, `DENSITY_MAT`, `TRAJECTORIES`; `DEPOL_FIRST` (Aer) vs `THERMAL_FIRST` vs `DIRECT_PTM`; `CORRELATED_DEPOL` vs `LOCAL_DEPOL`; `CP_STRICT` / `CP_CLIP_AER` / `CP_RESCALE_TIME`; `cache_block_qubits` (`6`); offline `overrot_axis` / `overrot_angle_rad`.
- **`opt.h`:** Callback-free ask/tell `SPSA`, `CMA-ES`, `COBYLA` (OptimPack audited against PRIMA), and `hyq_gauss_newton_step`.
- **`alg.h`:** Constructors for all 6 benchmark families (`hyq_vqe_new`, `hyq_vqls_new`, `hyq_skqd_new`, `hyq_rtqkls_new`, `hyq_hhl_new`, `hyq_qkernel_new` including `HYQ_KERNEL_FIDELITY`, `HYQ_KERNEL_PROJECTED`, and Blank et al.'s `HYQ_KERNEL_SWAP_CLASSIFIER` / `HYQ_KERNEL_TASK_HELSTROM`).

---

## 6. Benchmark Matrix & Compute Fleet Execution Plan

### 6.1 Fleet Topology (`_shared/fleet/` & `_tools/dispatch.py`)
- **3 Tailscale Laptops (`laptop-01..03`):** Dedicated `.venv`s for fast C99/ASan/UBSan gates (`laptop-01`), Qiskit C / TKET + daily `fetch_ibm_cal.py` pulls (`laptop-02`), and Qulacs / Scaluq / Qiskit Aer `0.18.4` / PRIMA referee parity (`laptop-03`).
- **Leiden ALICE (`alice3` / `alice4`) & TU Delft `delftblue`:** Slurm OpenMP nodes for 12–14Q noisy $4^n$ PTM & $2n$-superoperator campaigns, 40-matrix $\times$ 10-seed VQLS/RT-QKLS ensembles, and 12Q+ `LiH` chemistry. (**SURF Snellius is hard-blocked in `_tools/dispatch.py`.**)

### 6.2 Phased Roadmap & Quantitative Gates

| Phase | Strike / Polemos Swap | Scope & Hard Pass Gate (`check.md == pass`) |
|---|---|---|
| **Phase 0 (`r001`)** *(Built; in Polemos)* | **Built:** Antigravity Carbon<br>**Polemos:** Claude Opus Hitman (cold!) | ICM tree (`65` files, `0` broken links), `include/hyq/*.h`, `libhyq_core` passing UBSan + C-vs-Python `ctypes` **bitwise parity**, `heron-14q`, `eagle-14q`, and `ibmq-ourense-2019-09-29` (Q1/Q4 CP floor flagged). Freeze headers after Opus `03_polemos`. |
| **Phase 1A (`r002`)** | **Strike:** Claude Opus Hitman<br>**Polemos:** Carbon + Helium (`laptop-02`) | Pure-C Qiskit `2.6.3` linkage test + TKET C++ co-route; 6-step pass order; rebound unitaries match logical circuits to `<= 1e-10` across opt levels 0–3; `fold=3,5` uncancelled. |
| **Phase 1B (`r003`, `r004`)** | **Strike:** Claude Opus Hitman<br>**Polemos:** Carbon + Helium (`laptop-03`, `alice`) | `sim`: `pauli_engine` ($k=6$ blocked, monomial twirl/fold) + `superop_engine` + Scaluq/Qulacs adapters matching `qulacs.DensityMatrix` & Aer `0.18.4` to `<= 1e-10` / `1e-9` (`vec(I)` overlap verified on $n \ge 2$). `opt`: `SPSA`, `Gauss-Newton`, `CMA-ES`, `COBYLA` matching SciPy/`pycma`/PRIMA. |
| **Phase 2 (`r005`, `r006`)** | **Strike:** Claude Opus Hitman<br>**Polemos:** Carbon + Helium (`alice`, `delftblue`) | **VQLS** *(linear systems prioritized first: leading-eigenvector purification cuts 3Q state error `0.037 -> 0.005` exact / `0.066 -> 0.019` at 2k shots `[tested]`; `<= 0.05` raw / `<= 1e-6` refined across 40 non-symmetric $8\times 8$ matrices)*, **VQE** (`shots=0` $O(M)$ lookup & `shots>0` QWC tails + exponential ZNE + `readout_fix`), **SKQD** (`H4 <= 0.1 mHa`, `LiH 12Q <= 1.0 mHa`, `>= 10x` over symmetry-matched random control). |
| **Phase 3 (`r007`–`r009`)** | **Strike/Polemos:** Cross-vendor swap | **RT-QKLS** (Hadamard overlaps + SVD threshold, ZNE off, `<= 0.03` residual), **HHL** (4–7Q QPE + inversion, noiseless fidelity `>= 0.96` + noisy IBM decay curve), **Quantum Kernels** (`FIDELITY` Gram, `PROJECTED` $O(N)$, and **Blank et al. `SWAP_CLASSIFIER`** reproducing `ibmq_ourense` 27-gate curve: exact $a=1.0$, Aer incoherent $a \approx 0.8213$, coherent shift test toward $a_{\mathrm{exp}} \approx 0.6515, \vartheta \approx 2^\circ$). |
| **Phase 4–5 (`r010`+)** | **Orchestration:** Neon + Helium<br>**Audit:** Carbon + Claude Opus | Thin `py/` QPU fault-tolerant replay adapter + live daily IBM Heron/Eagle calibration ingestion -> full 6-algorithm noiseless & noisy benchmark library shelved in `runs/`. |

---

## 7. Complete 18-Trap Ledger (`_shared/traps.md`)

1. **Full-layer `CZ` ansatze fail on BOTH 3 and 4 qubits `[tested]`:** Simultaneous `CZ` layers on a 3Q line conserve $\langle Y_0 Y_2 \rangle$ (`4e-16`), and four full `CZ` layers on a 4Q line leave `0.46` median distance to random states; use alternating single-bond `CZ` + `RY` and test reachability on Haar-random states.
2. **Classical history mixing in VQLS `[tested]`:** Allowed random circuits to solve $Ax=b$; run random control first.
3. **2-angle struct limit:** Fused 1Q chains need 3 Euler angles (`hyq_op.a[3]` + `HYQ_U3`).
4. **Qulacs rotation sign & depol scaling `[seed]`:** Qulacs rotates by $+\theta/2$; Qulacs/Scaluq 1Q depol is $3p/4$ (2Q: $15p/16$).
5. **Qulacs `0.6.14` optimizer + noise gates `[seed]`:** Corrupts state (`NaN` / `Tr=0.5`); disable Qulacs optimizer on noisy circuits.
6. **Calibrations below $T_1/T_2$ floor (`ibmq_ourense` Q1 & Q4) `[tested]`:** $T_2 < T_1$ holds yet $\epsilon < (3-s)/6$ ($p < 0$); handle explicitly via `HYQ_CP_STRICT` / `CLIP_AER` / `RESCALE_TIME`.
7. **Duplicate Qiskit C symbol names `[seed]`:** Distinct pointers with same name stay distinct parameters.
8. **Fixed RNG seed across optimizer steps `[tested]`:** Smooths shot noise into a fake landscape; key RNG by `(seed, req_id, item, draw)`.
9. **ZNE on Krylov solvers `[tested]`:** Degraded 9/12 noisy runs; keep ZNE off by default for `RT-QKLS` and `SKQD`.
10. **APFS case-folding & chat compaction:** Always uppercase `CONTEXT.md`; keep stage loads `< 8,000` tokens.
11. **`QuantumState(2*n)` readout trap `[tested]`:** `get_expectation_value(v)` returns $\mathrm{Tr}(O\rho^2)$—and **agrees with $\mathrm{Tr}(O\rho)$ on 1 qubit**, hiding the bug until $n \ge 2$! Use `O.get_transition_amplitude(vec_I, v)` and diagonal `rho_{bb}` sampling; never `normalize()`.
12. **Transpilers cancelling folded gates `[tested]`:** Enforce `Optimize/Route -> Fold -> Twirl -> Merge 1Q Only -> Schedule -> DD`.
13. **Aer `0.1.x` `5/3` bug & paper's stray `2hf` `[tested]`:** Validate only against Aer $\ge 0.2.0$ (`0.18.4`); use $p_e = 1/(1 + e^{hf/k_B T})$; never apply 1Q formula to 2Q local channels (~2.4x error).
14. **Pauli twirling != depolarizing & non-Clifford `RZZ` `[tested]`:** Leaves 15 distinct Pauli rates (50x spread); valid only on Clifford 2Q gates; untwirled coherent error breaks ZNE (`0.069 -> 0.073`); directional GHZ ladders mix rate pairs under `CX` folding (~21% residual without learned Pauli amplification).
15. **Simulating physical DD pulses on Markovian $T_1/T_2$ `[tested]`:** Adds pulse error (`0.0062 -> 0.0070`); export pulses to QPU QASM3, model delays in `sim` using $T_2^{\mathrm{DD}}$ vs $T_2^*$.
16. **Ignoring spectator idle wires `[tested]`:** Spectator Q4 idling during 576 ns `CX(1,3)` picks up `6.2e-3` (18x its 1Q gate error).
17. **Noise appearing to "help" SKQD on tiny subspaces (`LiH` 225 states) `[tested]`:** 2% readout flips moved `LiH` SKQD error `0.50 -> 0.08 mHa` only by randomly populating nearby determinants in a tiny 225-state sector; never mistake small-sector diffusion for true noise advantage.
18. **Sparsity-ordered classical pre-elimination & readout/shot scaling `[tested]`:** Optional classical reduction (`quantum_size < problem_size`) stalls if ordered by sparsity—eliminate strongest couplings first; also remember 2% readout flips shift `LiH` by `151 mHa` and 14Q `H2O` by `996 mHa`, and shot noise scales with $\|H\|_1$ (`~2/sqrt(N)` Ha on `LiH`, `~15/sqrt(N)` Ha on `H2O`), not `1/sqrt(N)`.
