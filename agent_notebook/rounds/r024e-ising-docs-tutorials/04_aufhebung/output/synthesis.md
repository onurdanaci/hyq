# `r024e-ising-docs-tutorials` — `04_aufhebung` Synthesis (Phase 14 Complete — `35/35` `done`)

**Final Verdict:** `PASS (0/0/0)` — `r024e` closed, completing **Phase 14** (sibling `qising` Ising / QUBO / HUBO / CUDA / D-Wave track, `QISING_ABI = 1`, zero `hyq` coupling, `HYQ_ABI = 3` untouched).

## Phase 14 Summary (`r024a`–`r024e`, `5/5` `PASS (0/0/0)`)

| Round | Scope | Commit | Status |
|---|---|---|---|
| `r024a` | Core C99 ABI, BQM/HUBO, Rosenberg, QPBO, CPU SA/SQA | `e0f5b61` | `done` (`PASS 0/0/0`) |
| `r024b` | Linear solvers (`BALANCED_BINARY`/`EQUAL_WEIGHT`, Krylov ref), L0/CS, LNS | `383114d` | `done` (`PASS 0/0/0`) |
| `r024c` | CUDA `sm_86` kernels (`CUDA_BSB`, `CUDA_DSB`, `CUDA_PT`, factored SpMM) | `ccb08b5` | `done` (`PASS 0/0/0`) |
| `r024d` | CMR minor-embedding, cache, `0`-ULP autoscale, `py/qising/`, D-Wave providers | `7d4bcde` | `done` (`PASS 0/0/0`) |
| `r024e` | `wiki/12`, `glossary/ising.md`, `map/objects/ising/`, live Tutorials `4.13` & `4.14` | *(this commit)* | `done` (`PASS 0/0/0`) |

## Key `r024e` Measured Results (Live RTX 3050 Ti `sm_86` + Air CPU)

- **`wiki/12-ising-qubo-hubo-and-dwave-annealing.md`:** Live-verified walkthrough with `15/15` handles closed (`with qising.Context() as ctx:` + `try/finally: mock._ctx.close()`).
- **`glossary/ising.md` & `map/objects/ising/`:** `43/43` exported `qising_*` C99 symbols, `34` `qising.__all__` + `6` `qising.providers.__all__` exports, `119/119` exact `path:line` citations, generated `_index.md` (`4` verified cards).
- **Tutorial `4.13` (`13_ising_qubo_hubo_boltzmann_dwave.ipynb`, `2.38 s`, `errs=0`, `3` visually inspected PNGs):** QUBO↔Ising `max |ΔE| = 0.000e+00`, cubic HUBO `-9.4000` (Rosenberg `n_aux=3`, `3.553e-15`), QPBO `16/16` FM vs `0/15` AFM, `CPU_SA` Boltzmann TVD `0.0204` (`KL=0.0030`), 6Q TFIM `CPU_SQA_PIMC` TVD `0.0223`/`0.0212`/`0.0265` vs SA control `0.0184`/`0.0608`/`0.2301`, RTX 3050 Ti `CUDA_PT` TVD `0.0260`, $N=160$ Max-Cut `681.88` (`CPU_SA`/`CUDA_BSB`/`CUDA_DSB`/`CUDA_PT`) vs random `479.58` (`FLAG_FP32_DYNAMICS`), defective `Zephyr(3,4)` $K_8$ (`1` embed / `2` hits, `13` phys qubits, `cbf=0.0000`, `EXT_PHYSICAL_QPU -26.1462 == exact_GS`), `'hyq' in sys.modules: False`, `17/17` handles closed.
- **Tutorial `4.14` (`14_ising_linear_systems_l0_lns.ipynb`, `6.08 s`, `errs=0`, `3` visually inspected PNGs):** `topology_hash` invariant (`100` spins, `790` couplers), $5\times 5$ Poisson SPD `CPU_SA` `B=4/6` `9.049e-07`/`4.876e-11` (`flags=0`), Trap `#2` random margin `5.67e+05x`/`1.05e+10x`, `24x8` General LS `9.090e-11`, RTX 3050 Ti `CUDA_BSB` `6.192e-10` (`0.1651s -> 0.0850s`, `flags=0x10`) & `CUDA_DSB` `5.505e-05` (`0.0959s -> 0.0803s`, `flags=0x10`), `FLAG_IC0_SHIFTED` demo, Binary/$L_0$ CS (`14x18`, `1.689e-16`), banded QPBO `12/12`, `LNS N=120` `-205.2802` vs SA `-215.7168` vs random `-50.6798`, `N=40` DP `diff=+0.00e+00`, `'hyq' in sys.modules: False`, `119/119` handles closed.

## Post-Phase-14 Backlog Note

- **`ising/src/samplers_cpu.cpp` — homogeneous FM ring ergodicity:** On a *homogeneous* ferromagnetic ring (`h=0`, uniform `J`), fixed-order deterministic Metropolis sweeps flip `dE=0` domain walls deterministically and break ergodicity (`N=6, J=-1, beta=1`: `<E>=-2.02` vs exact `-5.11`; `h=0.01` recovers `-5.09`). Consider adding random-sweep-order or Checkerboard/Glauber option in a future `r025` CPU sampler hardening round. Tutorial `4.13` documents this honestly and uses inhomogeneous couplings `[0.35, 0.48, 0.62, 0.41, 0.55, 0.30]`.
