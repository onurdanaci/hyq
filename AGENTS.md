# hyq — ICM C/C++ Hybrid Quantum Algorithm Engine

Standalone C/C++ quantum compilation, AOT channel-fused simulation, optimization, and algorithm workspace coordinated via Polemos red-team rounds.

## Where things live

| Folder | What it holds |
|---|---|
| `include/hyq/` | [Frozen C99 ABI headers](include/hyq/CONTEXT.md) (`core.h`, `device.h`, `opt.h`, `compile.h`, `sim.h`, `alg.h`) |
| `include/qising/` `ising/` `py/qising/` | Sibling Ising / QUBO / HUBO / D-Wave track (`QISING_ABI = 1`, zero `hyq` coupling; `r024a`–`r024e`) |
| `core/` `compile/` `sim/` `opt/` `alg/` `cal/` `py/` | Linkable libraries; each has its own `CONTEXT.md`, `src/`, and `tests/` |
| `INSTALL.md` `manual/` | [Cross-platform install](INSTALL.md) & [cozy onboarding manual](manual/TOC.md) (`00`–`08`, all `status: verified`) |
| `glossary/` `wiki/` | [ICM Glossary](glossary/CONTEXT.md) & [undergrad pedagogical Wiki](wiki/CONTEXT.md) (Ch. `01`–`15`, incl. verified `jupyter_tutorials/` `4.1`–`4.17`) |
| `agent_notebook/` | [Polemos rounds & header proposals](agent_notebook/CONTEXT.md) (`01_brief` .. `04_aufhebung`) |
| `map/` | [ICM System Map](map/AGENTS.md): C types (`objects/`), flows (`processes/`), blast radius (`effects/`) |
| `hardware_configs/` | [QPU calibration library](hardware_configs/CONTEXT.md): daily IBM snapshots & synthetic topologies |
| `runs/` | [Execution record library](runs/CONTEXT.md): Tailscale laptops, Leiden ALICE, TU Delft DelftBlue |
| `_shared/` | [L3 Factory slices](_shared/CONTEXT.md): ABI, noise math, honesty, Polemos rules, traps, fleet |
| `_templates/` | Blank stamps for new rounds, run records, calibration snapshots, proposals, and map cards |
| `_tools/` | Standard-library scripts (`links.py`, `index.py`, `check_boundaries.py`, `dispatch.py`, `fetch_ibm_cal.py`) |
| `seed/` | [Read-only reference files](seed/CONTEXT.md) from prototype experiments |
| `setup/` | [One-time fleet & QPU questionnaire](setup/questionnaire.md) |

## Route by task

- **Closed rounds (Phases 0–18 complete; `HYQ_ABI = 3` frozen, `QISING_ABI = 1`, `52` traps; `50/50` rounds `done`, `0` active rounds):** [r001](agent_notebook/rounds/r001-phase0-polemos-freeze/CONTEXT.md) · [r002](agent_notebook/rounds/r002-compile-qiskit-spike/CONTEXT.md) · [r003](agent_notebook/rounds/r003-sim-pauli-engine/CONTEXT.md) · [r004](agent_notebook/rounds/r004-opt-spsa-gn/CONTEXT.md) · [r005](agent_notebook/rounds/r005-alg-vqls/CONTEXT.md) · [r006](agent_notebook/rounds/r006-alg-vqe-skqd/CONTEXT.md) · [r007](agent_notebook/rounds/r007-alg-rtqkls/CONTEXT.md) · [r008](agent_notebook/rounds/r008-alg-hhl/CONTEXT.md) · [r009](agent_notebook/rounds/r009-alg-qkernel/CONTEXT.md) · [r010](agent_notebook/rounds/r010-py-bindings-qpu/CONTEXT.md) · [r011](agent_notebook/rounds/r011-opt-cmaes-cobyla/CONTEXT.md) · [r012](agent_notebook/rounds/r012-acceptance-examples/CONTEXT.md) · [r013](agent_notebook/rounds/r013-sim-superop-2n/CONTEXT.md) · [r014](agent_notebook/rounds/r014-sim-trajectories/CONTEXT.md) · [r015](agent_notebook/rounds/r015-cal-parser-noisy-gates/CONTEXT.md) · [r016](agent_notebook/rounds/r016-alg-qaoa/CONTEXT.md) · [r017](agent_notebook/rounds/r017-glossary-wiki/CONTEXT.md) · [r018](agent_notebook/rounds/r018-jupyter-tutorials/CONTEXT.md) · [r019](agent_notebook/rounds/r019-qml-tutorials/CONTEXT.md) · [r020a](agent_notebook/rounds/r020a-py-circuit-draw-tap/CONTEXT.md) · [r020b](agent_notebook/rounds/r020b-pedagogy-docs-visuals/CONTEXT.md) · [r021a](agent_notebook/rounds/r021a-sim-gpu-cuda-py/CONTEXT.md) · [r021b](agent_notebook/rounds/r021b-gpu-examples-tutorials-docs/CONTEXT.md) · [r022a](agent_notebook/rounds/r022a-shadows-primitives/CONTEXT.md) · [r022b](agent_notebook/rounds/r022b-ansatz-kernel-library/CONTEXT.md) · [r022c](agent_notebook/rounds/r022c-benchmarks-tutorials-qpu-blueprint/CONTEXT.md) · [r023a](agent_notebook/rounds/r023a-cloud-qpu-providers/CONTEXT.md) · [r023b](agent_notebook/rounds/r023b-alg-qse-vqd/CONTEXT.md) · [r023c](agent_notebook/rounds/r023c-alg-qng-adapt/CONTEXT.md) · [r023d](agent_notebook/rounds/r023d-phase13-docs-tutorials/CONTEXT.md) · [r024a](agent_notebook/rounds/r024a-ising-core-cpu/CONTEXT.md) · [r024b](agent_notebook/rounds/r024b-ising-linear-lns/CONTEXT.md) · [r024c](agent_notebook/rounds/r024c-ising-cuda-kernels/CONTEXT.md) · [r024d](agent_notebook/rounds/r024d-ising-embed-py-dwave/CONTEXT.md) · [r024e](agent_notebook/rounds/r024e-ising-docs-tutorials/CONTEXT.md) · [r025a](agent_notebook/rounds/r025a-opt-grad-dfree/CONTEXT.md) · [r025b](agent_notebook/rounds/r025b-alg-psr-qnspsa-rotosolve/CONTEXT.md) · [r025c](agent_notebook/rounds/r025c-py-optimizers-benchmarks/CONTEXT.md) · [r025d](agent_notebook/rounds/r025d-optimizer-docs-tutorial/CONTEXT.md) · [r026a](agent_notebook/rounds/r026a-alg-dqe/CONTEXT.md) · [r026b](agent_notebook/rounds/r026b-py-dqe/CONTEXT.md) · [r026c](agent_notebook/rounds/r026c-dqe-docs-tutorial/CONTEXT.md) · [r027a](agent_notebook/rounds/r027a-alg-cut-forge/CONTEXT.md) · [r027b](agent_notebook/rounds/r027b-py-cut-ffsim/CONTEXT.md) · [r027c](agent_notebook/rounds/r027c-cut-workflows-gpu/CONTEXT.md) · [r027d](agent_notebook/rounds/r027d-cut-docs-tutorial/CONTEXT.md) · [r028a](agent_notebook/rounds/r028a-ux-portal-doctor/CONTEXT.md) · [r028b](agent_notebook/rounds/r028b-install-and-toc/CONTEXT.md) · [r028c](agent_notebook/rounds/r028c-manuals-foundations-00-04/CONTEXT.md) · [r028d](agent_notebook/rounds/r028d-manuals-algorithms-05-08/CONTEXT.md)
- **Active rounds:** None (`0` active — Phases 0–18 complete).

| If | Go to | Then stop at |
|---|---|---|
| checking status or planning a phase | [rounds index](agent_notebook/rounds/_index.md) and [root CONTEXT](CONTEXT.md) | stage `check.md` verdicts |
| syncing work across agents / GitHub | [git-sync protocol](_shared/git-sync.md) | clean commit + `origin` push (when attached) |
| executing an assigned implementation strike | your round's `02_strike/CONTEXT.md` inside [agent_notebook](agent_notebook/CONTEXT.md) | `02_strike/output/check.md` |
| red-team auditing another agent's work | your round's `03_polemos/CONTEXT.md` inside [agent_notebook](agent_notebook/CONTEXT.md) | `03_polemos/output/check.md` |
| checking blast radius before a code edit | [change-impact index](map/effects/CONTEXT.md) | cited `path:line` cards |
| pulling or validating daily IBM calibration | [hardware_configs](hardware_configs/CONTEXT.md) | `verify_cal_cp.py` `check.md` |
| running builds or tests on laptops or HPC | [fleet rules](_shared/fleet/CONTEXT.md) | `runs/<id>/check.md` |
| configuring Tailscale or Slurm accounts | [setup questionnaire](setup/questionnaire.md) | cards in `_shared/fleet/` |

## The three workspace laws

1. Keep total loaded context per step under ~8,000 tokens; obey every `CONTEXT.md`'s `Do NOT load` line.
2. Nothing advances past any stage until its `output/check.md` starts with `pass`.
3. No agent ever audits its own `02_strike/`; never submit jobs to `snellius`.
