# `r017-glossary-wiki` — `01_brief`

- **Owner:** Orchestrator (Neon) · **Assigned `02_strike`:** Two parallel `helium_writer` (`Gemini Helium (Medium)`) agents · **Auditor `03_polemos`:** Carbon (High)
- **Disjoint Parallelism Rule:** Run strictly inside `glossary/`, `wiki/`, and `agent_notebook/rounds/r017-glossary-wiki/`. **ZERO** edits to `include/`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`, `cal/`, `py/`, `Makefile`, `CMakeLists.txt`, `runs/`, `AGENTS.md`, `_shared/roadmap-v2.md`, or `agent_notebook/rounds/_index.md` until merge time (so Claude Opus's concurrent `r015` strike is never touched).
- **Source Grounding:** Document ONLY the frozen `HYQ_ABI = 3` surface (`core.h`, `device.h`, `opt.h`, `compile.h`, `sim.h`, `alg.h`), existing `py/hyq/{_abi,algorithms,backends,hardware,report}.py`, `examples/`, and `acceptance/`. Do NOT read or document uncommitted `include/hyq/cal.h` or `py/hyq/cal.py` (leave brief placeholders noting `r015` `cal` and `r016` `qaoa` will be appended once closed).

## Deliverables

### 1. `glossary/` Shelf (Worker A)
- `glossary/CONTEXT.md` (routing table + `< 8,000`-token ICM guidance)
- `glossary/abi-types.md` (every enum, flag, error code, struct, and function in `core.h` & `device.h`)
- `glossary/compiler-wrappers.md` (`compile.h` + `core.h` wrappers + mandatory 6-step pass order)
- `glossary/simulators.md` (`sim.h`: all 7 `HYQ_SIM_*`, `NOISE_*`, `2Q_*`, `CP_*`, `OVERROT_*`, `hyq_sim_options`, capabilities/limits)
- `glossary/optimizers.md` (`opt.h`: `SPSA`, `CMA-ES`, `COBYLA`, `hyq_gauss_newton_step`, ask/tell state machine)
- `glossary/algorithms.md` (`alg.h`: `VQLS`, `VQE`, `SKQD`, `RT-QKLS`, `HHL`, `QKernel` — options, `values` layouts, controls)
- `glossary/python-api.md` (`py/hyq` public classes, functions, exceptions, excluding uncommitted `cal.py`)
- `glossary/examples-acceptance.md` (all 4 `examples/` programs + `acceptance/run_acceptance.py`)

### 2. `wiki/` Shelf (Worker B)
- `wiki/CONTEXT.md` (guided reading roadmap for undergrads/researchers)
- `wiki/01-architecture-and-abi.md` (frozen C99 ABI, ask/tell inversion of control, library firewalls, Mermaid flowchart)
- `wiki/02-compilation-and-routing.md` (routing, affine angle tables, 6-step pass order / Trap #12, virtual `RZ(0)` carriers / Trap #28)
- `wiki/03-noise-physics-and-cp.md` ($T_1$, $T_2$ vs $T_2^*$, thermal $p_e$, depolarizing, CP floor / Trap #6, `CP_*` policies)
- `wiki/04-simulators-sv-ptm-superop-traj.md` (SV vs DM vs PTM vs `vec(rho)` vs trajectories, Traps #11 & #45)
- `wiki/05-error-mitigation-zne-dd-twirl-ro.md` (twirling / Trap #14, ZNE variance / Traps #39/#41, DD / Trap #15, RO / Trap #42, Krylov / Trap #9)
- `wiki/06-optimizers-and-algorithms.md` (`SPSA`/`CMA-ES`/`COBYLA`/GN + `VQE`/`SKQD`/`VQLS`/`RT-QKLS`/`HHL` incl. Trap #40/`QKernel`)
- `wiki/07-honesty-and-reproducibility.md` (Honesty Rule #1 flags, controls, keyed RNG / Trap #8, record/replay)
- `wiki/jupyter_tutorials/CONTEXT.md` (ICM landing card for upcoming `r018` `4.1`–`4.6`, zero links to non-existent `.ipynb` files)

## Kill Gates (Cold Carbon `03_polemos`)
1. **Zero hallucinated APIs:** Every symbol, enum integer, struct field, option default, flag, and formula matches the actual headers/source verbatim.
2. **ICM & link hygiene:** `python3 -I _tools/links.py` reports **`0 broken`**, `python3 _tools/check_boundaries.py` reports **`pass`**.
3. **Pedagogical clarity:** Undergrad-readable explanations with accurate math (KaTeX, Mermaid diagrams, real measured `hyq` traps cited accurately).
4. **Disjointness:** Zero edits outside `glossary/`, `wiki/`, and `agent_notebook/rounds/r017-glossary-wiki/`.
