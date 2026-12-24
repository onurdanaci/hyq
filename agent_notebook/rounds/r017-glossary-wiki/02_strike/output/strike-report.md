# r017 · `02_strike` — Parallel Helium Documentation Strike

- **Workers:** `Helium Glossary Author` (`bb8f8845`), `Helium Wiki Author` (`7fe081ee`), `Helium Hygiene Checker` (`e3156797`) (`Gemini Helium (Medium)`).
- **Parallelism:** Authored in 100% parallel with Claude Opus's `r015` strike (`060e6e5`) with zero file overlap.

## Deliverables (17 files)
- `glossary/`: `CONTEXT.md`, `abi-types.md`, `compiler-wrappers.md`, `simulators.md`, `optimizers.md`, `algorithms.md`, `python-api.md`, `examples-acceptance.md`.
- `wiki/`: `CONTEXT.md`, `01-architecture-and-abi.md` .. `07-honesty-and-reproducibility.md`, `jupyter_tutorials/CONTEXT.md`.

## Re-Strike Fixes Applied (for Carbon `03_polemos` findings)
- Resolved all 3 BLOCKERS (`B1` `HYQ_FLAG_NOISELESS` `qpu_equivalent` predicate, `B2` `compile.h <-> sim.h` firewall, `B3` `hyq_core.h -> core.h`).
- Resolved all 9 MEDIUM items (`M1`–`M9`: exact `options_init` defaults, `QKernel` `GRAM_ONLY` + `n_train == nsamples`, `MAX_*_Q` caps, `stateDiagram-v2` syntax, `ZNE`/`ReadoutFix` contracts, `hyq_opt` vtable classification, `RZZ` pass-1 placement, `r_d`/`T_dep` definitions, `hyq_record_new` truncation hazard).
- Applied all 5 NON-BLOCKING polish items (`N1`–`N5`).

## Hygiene Verification (`e3156797`)
- `python3 -I _tools/links.py`: `754 files, 1356 links and inputs checked, 0 broken`
- `python3 _tools/check_boundaries.py`: `pass`
- `5/5` Mermaid diagrams supported, `0` unbalanced fences, `0` odd backticks, `0` stray `$`, `0` uncommitted WIP leakage.
