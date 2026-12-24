# hyq Roadmap v2 — Phases 6–8 (Post-`r012` Expansion)

**Status:** Owner-approved roadmap (2026-12-24) · **Architectural specs:** [roadmap-v2-specs.md](roadmap-v2-specs.md) · **Frozen Core ABI:** `HYQ_ABI = 3` (`include/hyq/{core,device,opt,compile,sim,alg}.h` remain untouched; new libraries use additive headers).

> [!NOTE]
> **ICM Context-Budget Rule:** Only Orchestrator (Neon), Carbon during architectural design, and the project owner load this file. Tactical `02_strike` / `03_polemos` rounds load only their assigned round's `01_brief/output/brief.md`.

## Round Sequence

| Round | Phase | Target Shelf / Lib | Summary | Status |
|---|---|---|---|---|
| `r013-sim-superop-2n` | 6A | `sim/` (`superop_2n.hpp`) | Fast computational-basis column-major `vec(rho)` superoperator (`HYQ_SIM_SUPEROP_2N = 5`): $k$-rail L2 blocking, 8-wide SIMD, OpenMP, Hermitian mirroring, direct $O(2^n)$ diagonal multinomial sampling | `done` (`44f410c` / `16af193`) |
| `r014-sim-trajectories` | 6B | `sim/` (`trajectories.hpp`) | `HYQ_SIM_TRAJECTORIES = 7` for `n > 14Q` noisy simulation (identity-first $O(1)$ Kraus skip, right-whitened `DIRECT_PTM` Choi Kraus, deterministic OpenMP reductions across `1..32` threads) | `done` (`666e12a` / `f4af3e1`) |
| `r015-cal-parser-noisy-gates` | 7A | `cal/`, `include/hyq/cal.h`, `py/hyq/cal.py` | **Item 0:** Standalone calibration data parser (IBM-Q cloud JSON/CSV -> validated `hyq_hardware`) + pre-fused noisy native-gate superoperator cache per physical qubit `j` ($S_{\text{noisy}}(g, j) = \mathcal{N}_j \circ \mathcal{U}_g$) and coupler `(j, k)` ($S_{\text{noisy}}(g, j, k) = \mathcal{N}_{j,k} \circ \mathcal{U}_g$) in both Pauli-Liouville PTM and column-major `vec(rho)` bases (incl. twirled-diagonal & folded variants), persisted to disk for direct load-and-run simulation | `done` (`4a75aef`) |
| `r016-alg-qaoa` | 7B | `alg/src/qaoa.c`, `include/hyq/qaoa.h`, `py/hyq/algorithms.py` | **Item 1:** Pure-C99 QAOA (arbitrary diagonal cost Hamiltonians: Max-Cut, weighted Max-Cut, SAT-cover / Exact-Cover / QUBO; X-mixer; depth $p \ge 1$; `SPSA`/`CMAES`/`COBYLA`; exact & shot-sampled `HYQ_AVERAGES` + `HYQ_COUNTS` bitstring decoding; random/greedy controls) | `briefed` (assigned to Claude Opus Hitman) |
| `r017-glossary-wiki` | 8A | `glossary/`, `wiki/` | **Items 2 & 3:** ICM `glossary/` shelf (indexed cards for every C struct/enum/function, Python class/method, algorithm, simulator, optimizer, example) + pedagogical undergrad-level ICM `wiki/` shelf covering `hyq` architecture, quantum noise physics, error mitigation, and algorithms | `done` (Helium parallel + Carbon `RE-AUDIT #1` `PASS`) |
| `r018-jupyter-tutorials` | 8B | `wiki/jupyter_tutorials/` | **Item 4 (`4.1`–`4.6`):** 6 executable, verified Jupyter notebooks (ICM-indexed) running noiseless statevector -> noisy superoperator/trajectories + full **ZNE / DD / Pauli-twirling ablation matrix (off, individual, and combinations)** + equal-budget classical controls | `in-strike` (Wave 1 `4.3`–`4.6` **`PASS`**; Wave 2 `4.1`+`4.2` next) |

## Item 4 — Jupyter Tutorial Specifications (`wiki/jupyter_tutorials/`)

1. **`4.1` — `01_vqe_h2o_8q_np_fabric.ipynb`:** 8-qubit frozen-oxygen $\text{H}_2\text{O}$ VQE using the **NP-Fabric ansatz** (Givens rotations, [arXiv:2104.05695](https://arxiv.org/pdf/2104.05695)) lowered to `hyq`'s frozen 18-gate ABI. Noiseless statevector -> noisy Pauli-Liouville real-vector simulation using SOTA IBM-Q daily calibration synthesized gate PTMs: cost function = real vector-vector inner product $\langle H_{\text{PL}}, \vec{\rho}_{\text{PL}}\rangle$ + additive Gaussian shot noise scaled to Pauli coefficients (**explicitly labeled `HYQ_FLAG_SYNTHETIC_SHOTS`** per `_shared/honesty-rules.md` Rule #1, contrasting with true clique sampling). Ablations: ZNE, DD, Pauli twirling, and combinations.
2. **`4.2` — `02_qaoa_8q_maxcut_sat.ipynb`:** Carbon-selected 8-qubit QAOA benchmarks (Max-Cut + SAT-cover / Exact-Cover). Noiseless statevector -> noisy superoperator (`PTM_PAULI` / `SUPEROP_2N`). Full ZNE / DD / Pauli-twirling ablations & combinations + classical controls.
3. **`4.3` — `03_hhl_8q_linear_system.ipynb`:** Carbon-selected 8-qubit HHL solving $Ax = b$ (signed-QPE Nyquist-safe `t0 <= pi / ||A||_1` per Trap #40). Noiseless statevector -> noisy superoperator + **`HYQ_SIM_TRAJECTORIES`** for bitstring sampling. Full ZNE / DD / Pauli-twirling ablations & combinations + classical $A^{-1}b$ & survival probability.
4. **`4.4` — `04_vqls_8q_linear_system.ipynb`:** Carbon-selected 8-qubit VQLS solving $Ax = b$. Noiseless statevector -> noisy superoperator + **`HYQ_SIM_TRAJECTORIES`** for bitstring sampling. Full ZNE / DD / Pauli-twirling ablations & combinations + untrained control.
5. **`4.5` — `05_rtqkls_8q_linear_system.ipynb`:** Carbon-selected 8-qubit RT-QKLS solving $Ax = b$ (explicitly demonstrating Trap #9 ZNE-on-Krylov ablation). Noiseless statevector -> noisy superoperator + **`HYQ_SIM_TRAJECTORIES`** for bitstring sampling. Full ZNE / DD / Pauli-twirling ablations & combinations + equal-$K$ random subspace & exact Krylov controls.
6. **`4.6` — `06_qkd_skqd_vqe_h2o_8q.ipynb`:** Same 8-qubit frozen-oxygen $\text{H}_2\text{O}$ Hamiltonian as `4.1`, comparing VQE (NP-Fabric) vs Quantum Krylov Diagonalization (QKD) vs Sample-Based QKD (SKQD). Noiseless statevector -> noisy superoperator + **`HYQ_SIM_TRAJECTORIES`** for bitstring sampling. Full ZNE / DD / Pauli-twirling ablations & combinations + symmetry-matched random bitstring & HF determinant controls.

## Standing Constraints

- Never modify frozen `include/hyq/{core,device,opt,compile,sim,alg}.h` (`HYQ_ABI = 3`) without an approved header proposal + owner sign-off; prefer additive headers (`cal.h`, `qaoa.h`).
- Never run two `02_strike` rounds touching the same C/C++ source file concurrently (`r013` -> `r014` serialized on `sim/src/hyq_sim.cpp`).
- Every round follows `01_brief` -> `02_strike` -> cross-vendor `03_polemos` -> `04_aufhebung`.
- Domain nouns (`epanet`, `wntr`, `pump`, `molecule`, `orbital`) stay strictly outside `include/`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`, `py/`, `cal/` (`_tools/check_boundaries.py` enforced).
- Verify compute targets: Air (UBSan, no ASan), `laptop-01` (GCC+OpenMP+ASan), `laptop-02` (AppleClang+ASan), `delftblue` (32-core Xeon Gold 6226R, eduVPN verified). Never use `snellius`.
