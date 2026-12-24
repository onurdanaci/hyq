# `r018-jupyter-tutorials` — `01_brief`

- **Owner:** Orchestrator (Neon) + Carbon (High) · **Assigned `02_strike`:** Parallel `Gemini Helium (Medium)` writers · **Auditor `03_polemos`:** Carbon (High)
- **Disjoint Parallelism Rule:** Write ONLY inside `wiki/jupyter_tutorials/` and `agent_notebook/rounds/r018-jupyter-tutorials/`. During concurrent `r015` work, execute notebooks with `HYQ_LIB=/tmp/hyq_r015_audit/build/libhyq.dylib` (zero race with live `build/`).
- **Waves:**
  - **Wave 1 (parallel with Opus `r015`):** `_tutorial_utils.py` (incl. verified first-principles STO-3G H2O RHF + CAS(4e, 4o) 8Q JW Hamiltonian & 2-CX NP-Fabric Givens builder), `03_hhl_8q_linear_system.ipynb`, `04_vqls_8q_linear_system.ipynb`, `05_rtqkls_8q_linear_system.ipynb`, `06_qkd_skqd_vqe_h2o_8q.ipynb`.
  - **Wave 2 (after `r015` & `r016` close):** `01_vqe_h2o_8q_np_fabric.ipynb` (using `cal` `CalBundle`) and `02_qaoa_8q_maxcut_sat.ipynb` (using `qaoa`).

## Technical Specifications
- Grounded verbatim in `_shared/roadmap-v2-specs.md` §3.
- Unified **8-arm ablation matrix** (`2 x 2 x 2` over `pauli_twirl_2q in {0, 1}`, `dd_kind in {NONE, XY4}` at `dd_min_idle_us = 0.05`, `zne in {False, True}` with `HYQ_ZNE_LINEAR (1, 3)` at equal total shot budget `qpu_equivalent = True` per Trap #41) + **4-arm discrete ablation** (`{none, DD, Twirl, DD+Twirl}`) for `HYQ_COUNTS` per Trap #42.
- Layout-mapped `ReadoutFix` (`ro_u[layout[l]]`, `ro_d[layout[l]]`) on `HYQ_AVERAGES`.
- Every notebook runs end-to-end via `jupyter nbconvert --to notebook --execute --inplace` with **zero errors**, embedded Matplotlib figures, explicit Honesty Rule #1 flag reporting, and equal-budget classical controls.

## Kill Gates
1. `_tutorial_utils.py` self-test passes: STO-3G H2O RHF `~ -74.9629 Ha`, 8Q CAS(4e, 4o) FCI `dE_corr ~ 38 mHa`, 2-CX Givens unitary error `< 1e-14`.
2. Every notebook executes cleanly (`exit 0`, zero cell exceptions) and produces scientifically honest comparisons with classical controls.
3. Cold Carbon `03_polemos` audit confirms math, Trap citations, Honesty Rule #1 labels, and zero edits outside `wiki/jupyter_tutorials/`.
4. `python3 -I _tools/links.py` `0 broken`, `python3 _tools/check_boundaries.py` `pass`.
