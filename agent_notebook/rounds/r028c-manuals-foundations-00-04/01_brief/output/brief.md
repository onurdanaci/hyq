# r028c Brief — Cozy Beginner-to-Practitioner Manuals `00`–`04` (`Wave 2A`)

- **Assigned Strike Agent (`02_strike`):** `helium-writer` (**`5` strictly disjoint parallel writers `W0`–`W4`**, launched only after Wave 1 `r028a` + `r028b` close and transfer stub ownership per `Q6`)
- **Assigned Polemos Auditor (`03_polemos`):** `claude-opus-hitman` (cold re-execution of all `5` notebooks, visual PNG inspection, `ExitStack` handle audit, honesty-flag verification, and voice/link audit)
- **Disjoint Per-Writer Writable Scope (STRICT — ZERO OVERLAP):**
  - **Writer `W0`:** `manual/00_install_and_doctor/{CONTEXT.md,lesson.md,lesson.ipynb}` ONLY
  - **Writer `W1`:** `manual/01_qubits_gates_and_first_circuit/{CONTEXT.md,lesson.md,lesson.ipynb}` ONLY
  - **Writer `W2`:** `manual/02_compiling_and_hardware_configs/{CONTEXT.md,lesson.md,lesson.ipynb}` ONLY
  - **Writer `W3`:** `manual/03_noiseless_vs_noisy_simulators/{CONTEXT.md,lesson.md,lesson.ipynb}` ONLY
  - **Writer `W4`:** `manual/04_error_mitigation_and_inspection/{CONTEXT.md,lesson.md,lesson.ipynb}` ONLY
  - **Round Coordinator (post-merge):** `manual/_index.md` (via `python3 -I _tools/index.py manual`) and `agent_notebook/rounds/r028c-manuals-foundations-00-04/02_strike/output/{strike-report.md,check.md}`
- **Read-Only / Forbidden:** `manual/05_optimizers_and_config_files/` .. `manual/08_sibling_ising_qubo_dwave/` (owned by parallel Wave 2B `r028d`!), `manual/CONTEXT.md`, `manual/TOC.md`, `INSTALL.md`, `README.md`, `AGENTS.md`, `CONTEXT.md`, `_tools/`, `Makefile`, `include/`, `py/`, `ising/`, `.github/`.

## Authoritative Inputs (<= 6 files per writer)
1. `agent_notebook/proposals/p028-onboarding-manuals-ux-blueprint.md` (v2 — §1.2 cozy voice rules, §1.3 honesty/firewall rules, §3.3 nav/Jump-Box template, and §3.4 exact lesson spec for your assigned folder `00`..`04`)
2. `glossary/python-api.md` plus your lesson's companion glossary card (`glossary/abi-types.md`, `glossary/compiler-wrappers.md`, `glossary/cal.md`, or `glossary/simulators.md`)
3. Your lesson's companion wiki chapter (`wiki/01-architecture-and-abi.md` .. `wiki/05-error-mitigation-zne-dd-twirl-ro.md` and `wiki/07-honesty-and-reproducibility.md`)
4. `_shared/honesty-rules.md` & `_shared/traps.md` (especially Traps `#14`, `#38`, `#41`, `#42`, `#48`)
5. `hardware_configs/ibmq-ourense-2019-09-29/hardware.json` and `hardware_configs/synthetic-heron-14q/hardware.json` (read-only for `W2`–`W4`)
6. Wave 1 deliverables (`INSTALL.md`, `manual/CONTEXT.md`, `manual/TOC.md`, `_tools/hyq_doctor.py`, `_tools/hyq_portal.py` — read-only prerequisites)

*Do NOT load:* Other writers' `manual/0Y_*/` folders, `ising/` / `py/qising/`, C/C++/CUDA `src/` trees, or closed rounds.

## Key Requirements (`p028` v2 §1.2–§1.3 & §3.3–§3.4)
1. **Mandatory Voice, Structure & Navigation (`00`–`04`):**
   - Upgrade `status: stub` -> `status: verified` in both `CONTEXT.md` and `lesson.md`.
   - Enforce §1.2 rules: warm kitchen-table tone (`<= 28`-word sentence ceiling, `<= 4`-sentence prose paragraphs, zero condescending words), `"For LLM Agents Reading This"` 3-line summary block right below `# Title`, `"Wait — why does this word exist?"` callouts on first technical nouns, 3-beat `Analogy -> One Gentle Equation -> Tiny Live Code` arc, 1 mandatory `"Try breaking it on purpose!"` `try / except` safety box, `"You just leveled up!"` 3-bullet milestone, and exact depth-2 (`../` and `../../`) top/bottom nav bars + `"Go Deeper — Portal Jump Box"`.
2. **Per-Lesson Live Execution & Scientific Honesty (`< 10 s` CPU each, `0` errors):**
   - **`00` (`W0`):** Run `_tools/hyq_doctor.py --json --skip-gpu`, verify live `hyq._abi.LIB_ABI == 3` (`H8`) & `hyq.HYQ_ABI == 3`, sample 2Q Bell handshake, plot check-duration health bars + `00`/`11` histogram, demonstrate closed-handle `ValueError` guard.
   - **`01` (`W1`):** `1Q` `H -> H` wave cancellation + `25`-angle `RY(hyq.param(0))` sweep + `2Q` Bell pair (`c.draw("text")` & `c.draw("svg")`), compare `shots=0` (`['EXACT', 'NOISELESS']`, `qpu_equivalent=False`) vs `shots=1024` (`['NOISELESS']`, `qpu_equivalent=True`), catch wrong-length / `NaN` `theta` (`Trap #48`), plot 2-panel $\cos\theta$ curve + Bell histogram.
   - **`02` (`W2`):** Compile `3Q` non-adjacent circuit onto `5Q` `ibmq-ourense-2019-09-29` and `14Q` `synthetic-heron-14q` (`compile_snapshot(..., include_qasm3=True)`), inspect `CalBundle` (`HYQ_CP_CLIP_AER` for $T_2 \le 2 T_1$, `Trap #38` borrow lifetime), catch `6Q`-on-`5Q` / unbound `to_qasm3`, plot Ourense $T_1$/error topology graph + gate-count bars.
   - **`03` (`W3`):** Compare `NATIVE_SV`, `DENSITY_MAT`, `SUPEROP_2N`, `PTM_PAULI`, and `TRAJECTORIES` (`|SUPEROP_2N - DENSITY_MAT| < 1e-12` at `shots=0`), include `HYQ_USE_GPU == "1"` helper (`H11`), catch `GpuNoiselessSim` `HYQ_E_UNSUPPORTED` cleanly, plot `3Q` GHZ `<XXX>` coherence + $2^n$ vs $4^n$ RAM scaling curve.
   - **`04` (`W4`):** Run 5-arm mitigation progression on Ourense (`Raw`, layout-sliced `ReadoutFix`, `DD(XY4)+Twirl`, `ZNE(1,3)` exact & equal-shot `2048` illustrating `Trap #41`/`#42`), inspect fold snapshots via `CircuitTap`, round-trip `Record`/`Replay` in `TemporaryDirectory`, plot horizontal bullseye bias-vs-variance figure.
   - **Every notebook `00`–`04`:** Closes all handles via `with ExitStack()` (`assert handle.closed is True`), asserts `"qising" not in sys.modules`, embeds `>= 1` visually inspected `dpi=140` `matplotlib` PNG (`> 1 KiB`, zero clipped labels), and contains **`0` banned domain nouns** (`H17`).

## Mandatory Verification Commands (`02_strike` Gate)
- Execute all `5` notebooks `00`–`04` cold on CPU (`< 10 s` each, `0` error cells) and visually inspect every rendered plot PNG via `read_file` / portal build
- Confirm `0` `status: stub` entries remain across `manual/00_*`..`04_*`
- `python3 -I _tools/index.py manual`
- `make docs-check` and `make docs-build` (never touch `snellius`)

## Outputs
- `agent_notebook/rounds/r028c-manuals-foundations-00-04/02_strike/output/{strike-report.md,check.md}` (`pass` or `fail: <why>`).
