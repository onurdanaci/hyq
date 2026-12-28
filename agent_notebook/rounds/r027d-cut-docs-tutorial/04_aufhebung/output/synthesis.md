# r027d Aufhebung — Synthesis (`PASS 0B / 0M / 0N`)

- **Closed:** `2026-12-28` (`r027d-cut-docs-tutorial`: `wiki/15`, `glossary/circuit-cutting-and-forging.md`, `map/objects/abi/hyq-cut.md`, `wiki/jupyter_tutorials/17_circuit_cutting_and_entanglement_forging.ipynb`, indexes & `CONTEXT.md` files)
- **Final Strike Commit:** `ae33e44` (re-strike 1 by `helium_writer` Writers A & B answering `0ab7519`)
- **Final Polemos Verdict:** `pass` (**`0 BLOCKER, 0 MEDIUM, 0 NIT`**) by **`claude-opus-hitman`** (reciprocal cross-vendor re-audit `2254841`)
- **ABI & Scope:** Docs/glossary/map/notebook only; frozen `HYQ_ABI = 3` and `include/hyq/cut.h` untouched; `check_boundaries.py` `pass`; `links.py` `0 broken`; banned-word scan `0` hits.

## Closed Findings (`5/5` Resolved from `0ab7519`)
- **`MEDIUM-01` (`CLOSED`):** Corrected all `42` `include/hyq/cut.h` citations in `map/objects/abi/hyq-cut.md` (`41` shifted `-3`, `hyq_cut_mux_backend_new` moved `339 -> 338`). Opus's mechanical checker confirmed **`133/133` citations exact** (all `16` ranges bracket `enum {` / `typedef struct {` .. `};` / `} name;`, all single citations match their symbol line).
- **`MEDIUM-02` (`CLOSED`):** Tutorial `4.17` `G7` now executes live, amplitude-dependent GPU checks (`<Z_0> = cos(0.3)` and `W1` forged energy GPU vs CPU on `GpuNoiselessSim`), labels the `r027c` `12 + 6` table as `RECORDED_LAPTOP01_G7` linked to [runs/20261228T194828Z-laptop-01-cut-workflows-gpu-default-v2/summary.md](../../../../../runs/20261228T194828Z-laptop-01-cut-workflows-gpu-default-v2/summary.md), and asserts only live quantities in Cell 20.
- **`NIT-01` (`CLOSED`):** `decode_flags(r.flags)` and `r.cost` printed for exact (`EXACT|NOISELESS | circuits=9, shots=0`) and mitigated (`MITIGATED|NOISY_JACOBI_BIAS`, `MITIGATED`) results.
- **`NIT-02` (`CLOSED`):** `"fidelity of the best-cost random draw (0.1919)"` and `5.09×` margin aligned across `wiki/15` and Tutorial `4.17`.
- **`NIT-03` (`CLOSED`):** `wiki/15` §2.6 updated from `"variance"` to `"shots"`; `r027d` / Phase 17 status banners updated to `46/46` `done` here in `04_aufhebung`.

## Independent Re-Execution Verification (`2254841`)
- **Air CPU (`nbconvert --execute`):** `0` errors, `0` stderr, text output identical to committed notebook, **`204/204` handles closed**.
- **`laptop-01` (`RTX 3050 Ti`, `HYQ_USE_GPU=1`, [run record](../../../../../runs/20261228T210552Z-laptop-01-tutorial-4-17-gpu-exec-reaudit1/summary.md)):** `27.2 s`, `0` errors, `<Z_0>` CPU = GPU = `cos(0.3)` (`|cpu - gpu| = 0.0`), `W1` forged `-74.9941207707` on both (`|cpu - gpu| = 0.0`), **`208/208` handles closed**, all assertions pass.
- **Earlier Audit #0 (`0ab7519`) Verified Content (unchanged by re-strike):** `wiki/15` Track (a)/(b) algebra, Murris `G4.1`/`G4.2`/branch-swap counterexamples (`-2.0`, `-1.1180339887`, `-2.2360679775`, `-0.6708203932`), glossary `27` enums / `7` struct sizes / `75` offsets (`0` mismatches), and all `§5` live numbers matching `r027c`.

## Phase 17 Complete (`46/46` Rounds `done`)
- `r027a-alg-cut-forge`: `PASS 0B/0M/1N` (`b0de444`)
- `r027b-py-cut-ffsim`: `PASS 0B/0M/2N` (`7c90485`)
- `r027c-cut-workflows-gpu`: `PASS 0B/0M/1N` (`489da35`)
- `r027d-cut-docs-tutorial`: `PASS 0B/0M/0N` (closed here)
