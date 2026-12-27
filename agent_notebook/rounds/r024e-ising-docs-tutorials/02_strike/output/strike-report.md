# `r024e-ising-docs-tutorials` — `02_strike` Report (Wave 1 + Wave 2)

**Authors:** Helium Writers (`654a573b`, `efb4c2a5`, `ccdd8796`, `8ff03d29`), integrated and GPU-verified by Orchestrator (Neon)  
**Scope:** Documentation, symbol glossary, ICM map, and live Tutorials `4.13` & `4.14` for the standalone sibling `qising` Ising / QUBO / HUBO / CUDA / D-Wave track (`QISING_ABI = 1`, zero `hyq` coupling). Zero edits to `include/`, `ising/`, `py/`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`, `cal/`, or the 6 pre-existing dirty `.gitkeep` files.

## Deliverables

- `wiki/12-ising-qubo-hubo-and-dwave-annealing.md` — Finalized chapter with live-executed Python walkthrough (`15/15` handles closed via `with qising.Context() as ctx:` + `try/finally: mock._ctx.close()`, verified against `USE_CUDA=0` Air CPU).
- `glossary/ising.md` + `glossary/CONTEXT.md` — Complete `QISING_ABI = 1` card (`43/43` exported `qising_*` C99 symbols, 8 status codes, 8 flags, 6 enums, 5 opaque handles, 7 LP64 structs, `py/qising/` & `py/qising/providers/` exports); `glossary/CONTEXT.md` updated to 9 cards.
- `map/objects/ising/{CONTEXT.md,bqm-hubo.md,solvers-lns.md,cuda-backends.md,embed-dwave-py.md,_index.md}` + `map/objects/CONTEXT.md` + `map/CONTEXT.md` — 4 live cards with `119/119` exact `path:line` citations (`11` drifted `py/qising/*.py` citations in `embed-dwave-py.md` fixed after `AUDIT #1`).
- `wiki/jupyter_tutorials/13_ising_qubo_hubo_boltzmann_dwave.ipynb` (Tutorial `4.13`) — Executed live on `laptop-01` RTX 3050 Ti (`sm_86`, `2.38 s`, `errs=0`, `3` visually inspected PNGs, Python `3.10` compatible) and scratch-verified on Air CPU (`errs=0`, `3` PNGs, `17/17` handles closed).
- `wiki/jupyter_tutorials/14_ising_linear_systems_l0_lns.ipynb` (Tutorial `4.14`) — Executed live on `laptop-01` RTX 3050 Ti (`sm_86`, `6.08 s`, `errs=0`, `3` visually inspected PNGs, Cell 0 `\\times` LaTeX fixed, `119/119` handles closed) and verified on Air CPU (`USE_CUDA=0` stub path).
- `wiki/CONTEXT.md`, `wiki/jupyter_tutorials/CONTEXT.md`, `README.md`, `CONTEXT.md` — Updated to `14 of 14 tutorials (4.1–4.14)` with direct `.ipynb` links and exact live RTX 3050 Ti + Air CPU metrics.

## Live Verification Summary

| Check | Result |
|---|---|
| `4.13` RTX 3050 Ti (`scqt_again`, Python `3.10.14`, `libqising.so`) | `2.38 s`, `errs=0`, `pngs=3`, `nan_inf=0`, `'hyq' in sys.modules: False`, `QUBO<->Ising 0.000e+00`, `HUBO -9.4000 (n_aux=3)`, `QPBO 16/16 vs 0/15`, `CPU_SA TVD=0.0204`, `TFIM PIMC TVD=0.0223/0.0212/0.0265`, `CUDA_PT TVD=0.0260`, `N=160` Max-Cut `681.88` vs random `479.58` (`FLAG_FP32_DYNAMICS`), Zephyr `K_8` `1` embed / `2` hits, `cbf=0.0000`, `EXT_PHYSICAL_QPU -26.1462 == exact_GS` |
| `4.14` RTX 3050 Ti (`scqt_again`, Python `3.10.14`, `libqising.so`) | `6.08 s`, `errs=0`, `pngs=3`, `nan_inf=0`, `'hyq' in sys.modules: False`, `topology_hash` invariant (`100` spins, `790` couplers), `CPU_SA` Poisson `B=4/6` `9.049e-07`/`4.876e-11` (`flags=0`), Trap `#2` margin `5.67e+05x`/`1.05e+10x`, `24x8` General LS `9.090e-11`, `CUDA_BSB` `6.192e-10` (`0.1651s -> 0.0850s`, `flags=0x10`), `CUDA_DSB` `5.505e-05` (`0.0959s -> 0.0803s`, `flags=0x10`), `CS 14x18` `1.689e-16`, banded QPBO `12/12`, `LNS N=120` `-205.2802` vs SA `-215.7168` vs random `-50.6798`, `N=40` DP `diff=+0.00e+00` |
| `4.13` Air CPU scratch re-check (`libqising.dylib`, `USE_CUDA=0`) | `errs=0`, `pngs=3` (after Python 3.10 f-string & Figure 1D title patches) |
| `wiki/12` Section 8 handle spy (Air CPU) | Output matches character-for-character; **`15/15` handles closed** |
| Visual QA (`6/6` embedded PNGs via `read_file`) | Fixed `13_fig1` panel (D) literal backticks and `14_fig2` panel (a) log `ylim` (`1e-12 -> 1e-14` so `Krylov IC0` `5.39e-13` renders clearly); re-executed & re-inspected clean |
| `python3 -B _tools/check_boundaries.py` | `pass` |
| `python3 -B _tools/links.py` | `1583 files, 3070 links and inputs checked, 0 broken` |
| Banned-word scan (`epanet\|wntr\|pump\|molecule\|orbital`) | `0` hits across all text and notebook source/stdout |
| `AUDIT #1` fixes (`33dab781`) | Resolved `BLOCKER-1` (this report + `check.md`), `MEDIUM-1` (11 `py/qising/*.py` citations in `embed-dwave-py.md`), `MEDIUM-2` (`\\times` in `4.14` Cell 0), `MEDIUM-3` (`wiki/12` `15/15` handles closed), `NB-1` (`README.md:3`), `NB-2` (`glossary/CONTEXT.md:12`), `NB-3` (`map/objects/ising/_index.md` + `map/CONTEXT.md:12`) |

## Notable Backlog Item (Out of `r024e` Scope)

- `ising/src/samplers_cpu.cpp`: on a *homogeneous* ferromagnetic ring (`h=0`, uniform `J`), fixed-order deterministic Metropolis sweeps flip `dE=0` domain walls deterministically and break ergodicity (`N=6, J=-1, beta=1`: `<E>=-2.02` vs exact `-5.11`; `h=0.01` recovers `-5.09`). Tutorial `4.13` documents this honestly and uses inhomogeneous couplings; logged for `04_aufhebung/output/synthesis.md`.
