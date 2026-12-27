# `r024e-ising-docs-tutorials` — `01_brief` (Helium Writers, Two Waves)

- **Design Authority:** Orchestrator (Neon) + Carbon (`5bf3d665`). Zero edits to `include/`, `ising/`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`, `cal/`, `py/`, or the 6 dirty `.gitkeep`s. Zero banned words (`epanet|wntr|pump|molecule|orbital`).

## Wave 1 (Immediate — Parallel with Opus `r024a`–`r024d`)
- **Owned files:** `ising/CONTEXT.md`, `include/qising/CONTEXT.md`, `wiki/12-ising-qubo-hubo-and-dwave-annealing.md` (draft conceptual chapter marked clearly where live snippets await `r024d` completion).
- **Checks:** `python3 -B _tools/check_boundaries.py` `pass`, `python3 -B _tools/links.py` `0 broken`, clean single-line Mermaid node labels.

## Wave 2 (After `r024a`–`r024d` Close)
- **Owned files:** finalize `wiki/12-ising-qubo-hubo-and-dwave-annealing.md` (with live-executed `qising` snippets wrapped in `with ...:`), `glossary/ising.md`, `glossary/CONTEXT.md`, `map/objects/ising/*`, `wiki/CONTEXT.md`, `wiki/jupyter_tutorials/CONTEXT.md`, `README.md`, `CONTEXT.md`, `AGENTS.md`, **Tutorial `4.13`** (`wiki/jupyter_tutorials/13_ising_qubo_hubo_boltzmann_dwave.ipynb`), and **Tutorial `4.14`** (`wiki/jupyter_tutorials/14_ising_linear_systems_l0_lns.ipynb`).
- **Checks:** Execute Tutorials `4.13` and `4.14` cleanly on **Air CPU** and **`laptop-01` RTX 3050 Ti GPU** (`errs=0`, `nans=0`, `>= 3` multi-panel PNGs each, visually inspected); `check_boundaries.py` `pass`; `links.py` `0 broken`.
