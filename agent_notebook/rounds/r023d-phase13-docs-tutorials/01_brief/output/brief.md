# `r023d-phase13-docs-tutorials` — `01_brief` (Helium Writers, Two Waves)

- **Design Authority:** Orchestrator (Neon) + Carbon (`864ff0b4`). Zero edits to `include/`, `alg/`, `sim/`, `core/`, `compile/`, `opt/`, `cal/`, `py/`, or the 6 pre-existing dirty `.gitkeep`s.

## Wave 1 (Immediate — Parallel with Opus `r023a`–`r023c`)
- **Owned files:** `CONTEXT.md`, `map/AGENTS.md`, `map/objects/**`, `map/processes/**`, `map/effects/**`.
- **Deliverables:**
  1. Update root `CONTEXT.md` table (`4.1`–`4.8` -> `4.1`–`4.10`).
  2. Refresh `map/` system map cards with verified `path:line` citations covering Phase 11–12 additions (`cal.h`, `qaoa.h`, `gpu.h`, `shadows.h`, `primitives.h`, `ansatz.h`, `qkernel_ext`), plus update `map/effects/CONTEXT.md` blast-radius guidance and regenerate `map/*/_index.md` via `python3 -I _tools/index.py`.
- **Checks:** `python3 -B _tools/check_boundaries.py` `pass`, `python3 -B _tools/links.py` `0 broken`, zero fabricated line numbers.

## Wave 2 (After `r023a`–`r023c` Close)
- **Owned files:** `wiki/11-excited-states-varqite-and-shadow-adapt.md`, `wiki/CONTEXT.md`, `wiki/jupyter_tutorials/CONTEXT.md`, `wiki/jupyter_tutorials/11_cloud_qpu_warmstart_and_resume.ipynb`, `wiki/jupyter_tutorials/12_excited_states_varqite_shadow_adapt.ipynb`, `glossary/**`, `README.md`.
- **Deliverables:**
  1. `wiki/11-excited-states-varqite-and-shadow-adapt.md`: pedagogical overview of `providers/`, `excited.h`, and `adaptive.h` with verified API signatures and Mermaid diagrams.
  2. Tutorial `4.11` (`11_cloud_qpu_warmstart_and_resume.ipynb`): GPU warm-start -> pinned layout -> `CloudQpuAdapter` + `MockCloudTransport` mid-batch crash & zero-double-spend SQLite/JSON resume + `mitigation_owner` & `CostEstimator` budget guard.
  3. Tutorial `4.12` (`12_excited_states_varqite_shadow_adapt.ipynb`): QSE/NO-QKD/VQD/SSVQE excited spectrum + McLachlan VarQITE vs QNG vs SPSA + Shadow-Pool ADAPT-VQE (`1` shadow request/step).
  4. Refresh `glossary/`, `wiki/CONTEXT.md`, `wiki/jupyter_tutorials/CONTEXT.md`, and `README.md` (`4.1`–`4.12`).
- **Checks:** Execute Tutorials `4.11` and `4.12` cleanly on **Air CPU** and **`laptop-01` RTX 3050 Ti GPU** (`errs=0`, `nans=0`, `>= 3` PNGs each); `check_boundaries.py` `pass`; `links.py` `0 broken`.
