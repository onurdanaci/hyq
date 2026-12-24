# `r018-jupyter-tutorials` — `04_aufhebung` Synthesis & Roadmap v2 Completion

- **Status:** **`PASS` (`done`)**
- **Round:** `r018-jupyter-tutorials` (Phase 8B — final round of Roadmap v2!)
- **Frozen Core ABI:** `HYQ_ABI = 3` untouched (`cal.h` & `qaoa.h` additive).

## Completed Tutorial Series (`wiki/jupyter_tutorials/`)
All 6 undergrad-level pedagogical notebooks (`4.1`–`4.6`) plus shared pure-NumPy/SciPy utilities (`_tutorial_utils.py`) are executed, plotted, and Carbon-audited **`PASS`**:
- `4.1` — 8Q Frozen-Oxygen H2O QNP-Fabric VQE + `CalBundle` `DIRECT_PTM` + `SYNTHETIC_SHOTS` vs `C=70` QWC
- `4.2` — 8Q $M_8$ Max-Cut & 10-Clause Exact-Cover QAOA (`MIXER_X`, `XY_RING`, `RZZ→CZ`, `PTM_PAULI`/`SUPEROP_2N`/`TRAJECTORIES`, Traps `#41`/`#42`/`#48`/`#49`)
- `4.3` — 8Q (+15Q `TRAJECTORIES`) HHL Linear Solver (Trap `#40` Nyquist bound)
- `4.4` — 8Q (`256×256` PDE) VQLS Linear Solver (29 routed layouts, answer-blind fit)
- `4.5` — 8Q/9Q TFIM (+4Q indefinite Trap `#9` crossover) RT-QKLS Linear Solver
- `4.6` — 8Q H2O Head-to-Head: HF vs VQE vs SKQD vs QKD (`C=70` QWC, Trap `#17`)

## Roadmap v2 Completion Ledger (`r001`–`r018`: 18/18 `done`)
- **Phases 0–5 (`r001`–`r012`):** `done` — frozen `HYQ_ABI = 3`, compiler, simulators, optimizers, 6 algorithms, Python bindings, acceptance suite.
- **Phase 6 (`r013`–`r014`):** `done` — `HYQ_SIM_SUPEROP_2N`, `HYQ_SIM_TRAJECTORIES`.
- **Phase 7 (`r015`–`r016`):** `done` — standalone `cal/` (`cal.h`, `py/hyq/cal.py`) & pure-C99 `qaoa.c` (`qaoa.h`, `hyq.QAOA`).
- **Phase 8 (`r017`–`r018`):** `done` — `glossary/`, pedagogical `wiki/`, and 6 verified Jupyter tutorials (`4.1`–`4.6`).
- **Traps Ledger:** `_shared/traps.md` promoted through **Trap `#49`**.
