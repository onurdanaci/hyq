# r027c Brief — Four 8Q Multi-Cut & Forging Workflows + Noisy / RTX 3050 Ti GPU Parity

- **Assigned Strike Agent (`02_strike`):** `claude-opus-hitman` (starts after `r027b` `02_strike` passes)
- **Assigned Polemos Auditor (`03_polemos`):** `carbon` (fresh cold Gemini Carbon High — reciprocal!)
- **Writable Scope:**
  - `examples/cut_forge_workflows.py` (or cohesive `examples/cut_*.py` + wiring in `examples/Makefile` & `examples/CONTEXT.md`)
  - `runs/<run_id>/` and `agent_notebook/rounds/r027c-cut-workflows-gpu/02_strike/output/{strike-report.md,check.md}`
- **Read-Only / Frozen:** `include/`, `alg/`, `core/`, `compile/`, `sim/`, `cal/`, `opt/`, `py/`, `wiki/`.

## Authoritative Inputs (<= 4 files)
1. `agent_notebook/proposals/p027-circuit-cutting-forging-blueprint.md` (v2, §5 `W1`–`W4`, §6 `G6`–`G7`)
2. `py/hyq/cut.py` & `py/hyq/cut_ffsim.py` (from `r027b`)
3. `_shared/honesty-rules.md` & `_shared/fleet/CONTEXT.md`

## Deliverables & Acceptance Gates (`G6` & `G7`)
1. **Four Mandatory 8-Qubit Workflows (multi-cut `k_cuts >= 2`, `K >= 3` + 2-way `4Q+4Q` forging side-by-side!):**
   - **W1 — 8Q VQE** (Tutorial `4.1` 185-term active-space benchmark in blocked-JW order via `cut_ffsim.blocked_jw_from_fermion_tensors`): `4Q+4Q` Eddins `HopGate` forging (`G3.2`: `|E_forged - E_exact_forged_optimum| <= 1e-8`, report FCI gap measured!) + multi-cut Leiden comparison.
   - **W2 — 8Q VQLS** (`Ax = b` across `4Q+4Q` & `K=3` weakly coupled subsystems, exercising `hyq_cut_eval_matrix_element` `CTRL_BOTH`).
   - **W3 — 8Q Real-Time Quantum Krylov Diagonalization (RT-QK / QKD / SKQD)** (evolution/Hadamard overlaps under multi-cut bridges + forging comparison).
   - **W4 — 8Q QAOA Max-Cut** (`K = 3, 4` weakly coupled clusters, e.g., `2+3+3` or `4×2` with `2–3` cut bridge `RZZ` gates — literally a multi-cut Max-Cut!).
2. **Noisy `ibmq_ourense` + `ReadoutFix(max_exec_qubits)` + `ZNE` + Multi-QPU `MuxBackend`** demonstration.
3. **CPU (`Air`, `laptop-02`) + Live CUDA `RTX 3050 Ti` (`laptop-01`, `HYQ_USE_GPU=1`) Parity:** `G6`/`G7` parity `<= 1e-11` on `SV`/`PTM`/`SO`, `TRAJECTORIES` within `4 sigma`, zero banned words (`epanet|wntr|pump|molecule|orbital` in code/new output), `check_boundaries.py` `pass`, `links.py` `0 broken`. Never touch `snellius`.

## Outputs
- `agent_notebook/rounds/r027c-cut-workflows-gpu/02_strike/output/{strike-report.md,check.md}` (`pass` or `fail: <why>`).
- Commit and push to `origin/main`.
