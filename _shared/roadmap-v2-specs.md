# Roadmap v2 — Carbon Architectural Pre-Design Specs (`r015`, `r016`, `r018`)

**Author:** Carbon (High) · **Date:** 2026-12-24 · **ABI Impact:** ZERO edits to frozen `HYQ_ABI = 3` (`include/hyq/{core,device,opt,compile,sim,alg}.h`).

---

## 1. `r015-cal-parser-noisy-gates` (`cal/`, `include/hyq/cal.h`, `py/hyq/cal.py`)

- **Boundary Firewall:** `include/hyq/cal.h` `#include`s **only** `"device.h"` and `"sim.h"` (pure C99). Add `"cal": {"alg.h", "opt.h", "compile.h", "Python.h", "qiskit.h"}` and `"cal"` to `BANNED_WORDS` scan dirs in `_tools/check_boundaries.py`.
- **4 Auto-Detected Input Formats (`hyq_cal_parse_file`):**
  1. `hyq` canonical 21-key `hardware.json`;
  2. IBM `backend_properties` JSON (`qubits` + `gates`, `"s"|"ms"|"us"|"ns"` unit normalization);
  3. Modern Qiskit v2 `Target` / Runtime REST JSON (`qubit_properties` + `(q0, q1)` gate dict maps);
  4. IBM Quantum Web Dashboard `.csv` export (`Qubit, T1 (us), T2 (us), Frequency (GHz), Prob meas0 prep1, Prob meas1 prep0, Single-qubit [sx] error, CZ/ECR/CNOT error`).
- **Pre-Synthesized Noisy-Gate Tables:**
  - **Per physical qubit `j`:** standalone 1Q noise channel `N_j` + fused fixed native 1Q gates `S_noisy(g, j, f) = (N_j U_g)[(N_j U_g^dag)(N_j U_g)]^{(f-1)/2}` (`g in {SX, X}`, odd folds `f in {1, 3, 5}`) in **both** `4x4` real PTM (`16` doubles) and `4x4` column-major complex `vec(rho)` (`32` doubles).
  - **Per directed coupler `e = (j, k)`:** standalone 2Q noise channel `N_e` (`twirled in {0, 1}`) + fused fixed Clifford 2Q native gates `S_noisy(g, e, twirled, f)` (`{CX, CZ, ECR, SWAP} & native_mask`, `f in {1, 3, 5}`) in **both** `16x16` real PTM (`256` doubles) and `16x16` complex `vec(rho)` (`512` doubles).
- **Minimal Additive C99 API (`include/hyq/cal.h`):**
  - `hyq_cal_options` (`struct_size`, `noise_order`, `two_q_noise_model`, `cp_policy`, `overrot_axis`, `overrot_angle_rad`, `nfolds <= 4`, `folds[4]`), opaque `hyq_cal_bundle`.
  - `hyq_cal_options_init`, `hyq_cal_parse_file`, `hyq_cal_from_hardware`, `hyq_cal_save_cache`, `hyq_cal_load_cache`, `hyq_cal_hardware` (returns `const hyq_hardware *` with `gst_ptm1`/`gst_ptm2` pre-populated for zero-change `HYQ_NOISE_DIRECT_PTM` plug-in into `hyq_sim_noisy_new`!), `hyq_cal_find_pair`, `hyq_cal_gate1_ptm`, `hyq_cal_gate1_superop`, `hyq_cal_gate2_ptm`, `hyq_cal_gate2_superop`, `hyq_cal_destroy`.
- **Two-File On-Disk Cache (`manifest.json` + `gates.hyqcal`):**
  - `manifest.json`: `format="hyq_cal_cache_v1"`, `hyq_abi=3`, device metadata, options, `cp_clipped_entities`, `binary_bytes`, `fnv1a64_hex`.
  - `gates.hyqcal`: 64-byte aligned little-endian header (`magic="HYQCAL01"`, `endian_tag=0x01020304`, `hyq_abi=3`, FNV-1a-64 payload checksum) + contiguous IEEE-754 `double` tables (`~2.1 MB` for 14Q; `~19 MB` for 133Q `ibm_torino`, `< 8 ms` load).

---

## 2. `r016-alg-qaoa` (`include/hyq/qaoa.h`, `alg/src/qaoa.c`, `py/hyq/algorithms.py`)

- **Universal Diagonal Cost Hamiltonian:** `const hyq_observable *cost_H` (reject any `term.x != 0` with `NULL`). Covers weighted Max-Cut (`-w/2 I + w/2 Z_u Z_v`), QUBO, and `k`-SAT / Exact-Cover clauses expanded to `Z_S`.
- **Circuit Lowering (`nparams = 2 * p`: `gamma[0..p-1]`, `beta[0..p-1]`):**
  - Identity offset stripped classically & added back to `<H_C>`.
  - Weight-1 `c Z_q` -> `HYQ_RZ(q, param=l, scale=2*c)`; weight-2 `c Z_0 Z_1` -> `HYQ_RZZ(0, 1, param=l, scale=2*c)`; weight->=3 -> CNOT ladder + `HYQ_RZ` + reverse ladder.
  - Mixers: `HYQ_QAOA_MIXER_X = 1` (`H` init + `RX(2*beta)`) and `HYQ_QAOA_MIXER_XY_RING = 2` (Hamming-weight-preserving XY ring from `init_bitstring` for constrained Exact-Cover).
- **Additive C99 API (`include/hyq/qaoa.h`):**
  - `hyq_qaoa_options` (`struct_size`, `depth_p >= 1`, `mixer_kind`, `init_bitstring`, `shots_per_eval`, `final_sample_shots`, `seed`), `hyq_qaoa_options_init`, `hyq_qaoa_new`, `hyq_qaoa_eval_cost`.
  - `hyq_report.values` (`nvalues = 3 + 2*p`, `allow_nan=False` safe): `[best_expected_cost, best_sampled_bitstring (-1.0 if skipped), best_sampled_cost, gamma_best[0..p-1], beta_best[0..p-1]]`.
- **Kill Gates:** 8Q weighted frustrated Max-Cut (`p=2,3`) approx ratio `>= 0.88` + optimal cut decoded (`final_sample_shots=1024`) beating uniform random & `p=0`; 8Q Exact-Cover / 1-in-3 SAT (`p=3`) finds `C(z^*) == 0.0`.

---

## 3. `r018-jupyter-tutorials` (`wiki/jupyter_tutorials/`, `4.1`–`4.6`)

- **Unified 8-Arm Ablation Matrix:** `2 x 2 x 2` over **Pauli Twirling** (`0/1`), **DD** (`NONE`/`XY4` at `dd_min_idle_us=0.05`), and **ZNE** (`off`/`on`, `HYQ_ZNE_LINEAR (1, 3)` for equal-shot `qpu_equivalent=True` per Trap #41; 4-arm `{none, DD, Twirl, DD+Twirl}` for discrete `HYQ_COUNTS` per Trap #42), plus layout-mapped `ReadoutFix` on `HYQ_AVERAGES`.
- **`4.1` `01_vqe_h2o_8q_np_fabric.ipynb`:** STO-3G H2O (`R_OH = 0.9572 A`, `104.52 deg`) freezing `{1a1^2, 2a1^2, 1b1^2}` -> **CAS(4e, 4o)** `{1b2, 3a1, 2b2*, 4a1*}` on 8 interleaved spin-modes (`HF = |11110000>`, 36-det sector, `dE_corr ~ 38 mHa`). **2-CX NP-Fabric Givens gate** (arXiv:2104.05695): `RX(-pi/2, a); RX(+pi/2, b); H(b); CX(a, b); RX(param=k, scale=0.5, a); RZ(param=k, scale=0.5, b); CX(a, b); H(b); RX(-pi/2, b); RX(+pi/2, a)`. Real Pauli-Liouville inner product `<H_PL, rho_PL>` + additive Gaussian noise (`HYQ_FLAG_SYNTHETIC_SHOTS`, `qpu_equivalent=False`) contrasted directly with true QWC clique sampling (`qpu_equivalent=True`).
- **`4.2` `02_qaoa_8q_maxcut_sat.ipynb`:** 8-vertex weighted Möbius Ladder `M_8` (`w_ring=1.0, w_diag=1.4`, 12 edges) + 8-var 6-clause Exact-Cover (unique zero-energy solution). `PTM_PAULI` for variational `<H_C>` + `SUPEROP_2N` for WHT-free `HYQ_COUNTS`. Controls: uniform random, `p=0`, 1-flip greedy local search.
- **`4.3` `03_hhl_8q_linear_system.ipynb`:** `alg/src/hhl.c:400` caps `1 <= n_sys <= 4`, so **8 total qubits = `n_sys=3` (`8x8` indefinite `0.5 Z_0 + 1.0 X_1 + 0.25 Z_1 Z_2`, `||A||_1 = 1.75`, `t0 = 1.50 <= pi/1.75` Trap #40), `m=4` clock, `1` ancilla**. Engines: `SUPEROP_2N` (8Q) + **`HYQ_SIM_TRAJECTORIES`** (`shots=4096`, plus bonus **15Q** `n_sys=4, m=10, anc=1` run exceeding density-matrix RAM!).
- **`4.4` `04_vqls_8q_linear_system.ipynb`:** `256x256` 1D non-symmetric advection-diffusion PDE (`diag=2.4, sub=-1.25, sup=-0.75`, `kappa ~ 4.8`, `b_j = 1 + 0.5 cos(2*pi*j/256)`). **`ansatz_bonds = 14`** (36 params, `< 0.5 s`/arm). Engines: `PTM_PAULI` + **`HYQ_SIM_TRAJECTORIES`** (`shots_per_setting=512`, `purify_state=1 vs 0`).
- **`4.5` `05_rtqkls_8q_linear_system.ipynb`:** 8-system-qubit TFIM resolvent (`2.50 I - 0.35 sum Z_i Z_{i+1} - 0.25 sum X_i`, `9Q` Hadamard circuit, `K=6, dt=0.35, trotter_steps=3`). Engines: `PTM_PAULI` + **`HYQ_SIM_TRAJECTORIES`** (`shots=4096`). Empirically proves **Trap #9** (`DD+Twirl` beats `ZNE` on Krylov solvers!).
- **`4.6` `06_qkd_skqd_vqe_h2o_8q.ipynb`:** Same 8Q CAS(4e, 4o) H2O (`HF=|11110000>`, `symmetries=[(0x55,2),(0xAA,2)]`, 36-state sector): head-to-head **VQE (NP-Fabric)** vs **QKD (`9Q`, `K=6`)** vs **SKQD (`8Q` `HYQ_COUNTS` on `SUPEROP_2N` & `HYQ_SIM_TRAJECTORIES`)** vs HF & equal-`|S|` symmetry-matched random bitstrings (Trap #17).
