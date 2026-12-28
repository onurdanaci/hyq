# r028d Brief — Cozy Practitioner-to-Researcher Manuals `05`–`08` & Phase 18 Portal Closeout (`Wave 2B`)

- **Assigned Strike Agent (`02_strike`):** `helium-writer` (**`4` strictly disjoint parallel writers `W5`–`W8`**, launched after Wave 1 `r028a` + `r028b` close and transfer stub ownership per `Q6`)
- **Assigned Polemos Auditor (`03_polemos`):** `claude-opus-hitman` (cold re-execution of `05`–`08` `.ipynb`, `08` `'hyq' not in sys.modules` firewall verification, visual PNG inspection, full `--require-manuals` + `G1`–`G8` + live portal audit)
- **Disjoint Per-Writer Writable Scope (STRICT — ZERO OVERLAP):**
  - **Writer `W5`:** `manual/05_optimizers_and_config_files/{CONTEXT.md,lesson.md,lesson.ipynb}` ONLY
  - **Writer `W6`:** `manual/06_your_first_algorithms/{CONTEXT.md,lesson.md,lesson.ipynb}` ONLY
  - **Writer `W7`:** `manual/07_advanced_dqe_cutting_and_cloud/{CONTEXT.md,lesson.md,lesson.ipynb}` ONLY
  - **Writer `W8`:** `manual/08_sibling_ising_qubo_dwave/{CONTEXT.md,lesson.md,lesson.ipynb}` ONLY *(strictly `qising` ONLY — ZERO `import hyq` or `from hyq`!)*
  - **Round Coordinator (post-merge):** `manual/_index.md` (via `python3 -I _tools/index.py manual`) and `agent_notebook/rounds/r028d-manuals-algorithms-05-08/02_strike/output/{strike-report.md,check.md}`
- **Read-Only / Forbidden:** `manual/00_install_and_doctor/` .. `manual/04_error_mitigation_and_inspection/` (owned by parallel Wave 2A `r028c`!), `manual/CONTEXT.md`, `manual/TOC.md`, `INSTALL.md`, `README.md`, `AGENTS.md`, `CONTEXT.md`, `_tools/`, `Makefile`, `include/`, `py/`, `ising/`, `.github/`.

## Authoritative Inputs (<= 6 files per writer)
1. `agent_notebook/proposals/p028-onboarding-manuals-ux-blueprint.md` (v2 — §1.2 cozy voice rules, §1.3 honesty/firewall rules, §3.3 nav/Jump-Box template, and §3.4 exact lesson spec for your assigned folder `05`..`08`)
2. For `W5`–`W7`: `glossary/python-api.md` + your companion card (`glossary/optimizers.md`, `glossary/algorithms.md`, `glossary/dissipative-quantum-eigensolver.md`, `glossary/circuit-cutting-and-forging.md`). **For `W8` (`qising` isolated):** `glossary/ising.md` and `py/qising/__init__.py` ONLY (`W8` MUST NOT load `py/hyq/`!)
3. Your companion wiki chapter (`wiki/06-optimizers-and-algorithms.md`, `wiki/09-shadows-hadamard-ansatz-library.md` .. `wiki/15-circuit-cutting-and-entanglement-forging.md`)
4. `_shared/honesty-rules.md` & `_shared/traps.md` (especially Traps `#38`, `#47`, `#52`)
5. Companion runnable scripts in `examples/` (`examples/vqa_optimizer_shootout.py`, `examples/dqe_cooling_demo.py`, `examples/cut_forge_workflows.py` — read-only)
6. Wave 1 deliverables (`INSTALL.md`, `manual/CONTEXT.md`, `manual/TOC.md`, `_tools/hyq_doctor.py`, `_tools/hyq_portal.py` — read-only prerequisites)

*Do NOT load:* Other writers' `manual/0Y_*/` folders, C/C++/CUDA `src/` trees, or closed rounds (`W5`–`W7` do NOT load `ising/`; `W8` does NOT load `hyq`!).

## Key Requirements (`p028` v2 §1.2–§1.3 & §3.3–§3.4)
1. **Mandatory Voice, Structure & Navigation (`05`–`08`):**
   - Upgrade `status: stub` -> `status: verified` in both `CONTEXT.md` and `lesson.md`.
   - Enforce §1.2 rules: warm kitchen-table tone (`<= 28`-word sentence ceiling, `<= 4`-sentence prose paragraphs, zero condescending words), `"For LLM Agents Reading This"` 3-line summary block right below `# Title`, `"Wait — why does this word exist?"` callouts, 3-beat `Analogy -> One Gentle Equation -> Tiny Live Code` arc, 1 mandatory `"Try breaking it on purpose!"` `try / except` safety box, `"You just leveled up!"` 3-bullet milestone, and exact depth-2 (`../` and `../../`) top/bottom nav bars + `"Go Deeper — Portal Jump Box"`.
2. **Per-Lesson Live Execution, Controls & Sibling Firewall (`< 10 s` CPU each, `0` errors):**
   - **`05` (`W5`):** JSON config dictionary + `build_optimizer_from_config` factory; equal-budget (`<= 180` `Cost.circuits`) `3Q` TFIM shootout comparing `LBFGS+PSROpt`, `RotosolveOpt`, `COBYLA`, `SPSA`, `QNSPSA` (+ untrained `E(x0)` control) at `shots=0` and `shots=256`; demonstrate `Trap #52` `HYQ_PSR_STRICT` protection on scaled/tied parameters; plot log error vs **cumulative circuits** + `256`-shot true energy bars.
   - **`06` (`W6`):** Four cozy algorithm families across `2Q–4Q` (`VQE` + `VQD` + `QSE` on `2Q` Heisenberg dimer; `ShadowAdapt`/`VarQITE` on `2Q` TFIM; `4Q` `QAOA(p=2)` Max-Cut; `2Q` `VQLS` + `4Q` `HHL` + `2Q` `RTQKLS`; `2Q` `QKernel` SVM), **every run paired with an equal-budget random/untrained control** (`_shared/honesty-rules.md` Rule 2); catch `HyqBudget(max_circuits=2)` `HYQ_E_BUDGET (-5)`; plot `2x2` Algorithm Postcard.
   - **`07` (`W7`):** Parameter-free `2Q` `DQELocal` (`R=4`) & `DQELindblad` (`R=2`) vs unfiltered control; `4Q -> 2Q+2Q` `CutPlan` over `MuxBackend` (`|E_cut - E_4Q| < 1e-12`, disclosing `problem_size == 16` vs `quantum_size == 8`) + `4Q -> 2Q` `forge_eval_energy` (`quantum_size == 4`) + `cut_check_trace_psd`; `3Q` `ClassicalShadows` (`512` snapshots) + `CloudQpuAdapter(MockCloudTransport, JobManifest)` crash-and-resume (`0` duplicate submissions); catch `measure_ancilla_jumps=True` with `ReadoutFix(n_sys)` or `shots=0` on `CloudQpuAdapter`; plot `DQE` cooling curve + `4Q`/cut/forged comparison.
   - **`08` (`W8` — STRICT SIBLING FIREWALL):** Standalone `qising` (`QISING_ABI = 1`, `qising.BQM(ctx, ...)` with `ctx` first): `6`-spin QUBO<->Ising `|dE| == 0.0`, `cpu_sa`/`cpu_tabu`/`cpu_sqa_pimc` vs random spin control, `4`-var cubic `HUBO` (`FLAG_QUADRATIZED`), $4\times 4$ SPD `solve_linear` vs `ref_krylov_fp64` (`FLAG_EXACT_REF`) + `binary_least_squares`, defective `zephyr_graph` + `MockDWaveTransport` (`ctx.embedding_stats() == (1, 1)` cache hit, `chain_break_fraction == 0.0`); catch invalid backend / `cuda_bsb` on `USE_CUDA=0`; plot energy histogram + defect-correction residual decay; **final cell MUST assert `"hyq" not in sys.modules` and `qising.QISING_ABI == 1 and qising.abi_version() == 1`**!
   - **Every notebook `05`–`08`:** Closes all handles via `with ExitStack()` (`assert handle.closed is True`; `05`–`07` assert `"qising" not in sys.modules`), embeds `>= 1` visually inspected `dpi=140` `matplotlib` PNG (`> 1 KiB`), and contains **`0` banned domain nouns** (`H17`).

## Mandatory Verification Commands (`02_strike` & Phase 18 Closeout Gate)
- Execute all `4` notebooks `05`–`08` cold on CPU (`< 10 s` each, `0` error cells) and visually inspect every rendered plot PNG
- `python3 -I _tools/index.py manual`
- Once `r028c` (`00`–`04`) and `r028d` (`05`–`08`) are both merged:
  - `python3 -I _tools/hyq_portal.py check --strict --require-manuals` (`0` `status: stub`, `0` zero-cell notebooks, `0` broken links, `0` banned nouns!)
  - `make docs-check` and `make docs-build`
  - `make doctor` and `python3 -I -m unittest -v _tools/tests/test_onboarding_ux.py`
  - `make test` and `make test-qising-py` (never touch `snellius`)

## Outputs
- `agent_notebook/rounds/r028d-manuals-algorithms-05-08/02_strike/output/{strike-report.md,check.md}` (`pass` or `fail: <why>`).
