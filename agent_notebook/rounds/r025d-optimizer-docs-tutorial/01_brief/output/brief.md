# `r025d-optimizer-docs-tutorial` — `01_brief` (Helium Writers, Two Waves)

- **Design Authority:** Orchestrator (Neon) + Carbon (`5dc5707c`). Zero edits to `include/`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`, `cal/`, `py/`, `ising/`, or the 6 dirty `.gitkeep`s. Zero banned words (`epanet|wntr|pump|molecule|orbital`).

## Wave 1 (Immediate — Parallel with Opus `r025a`/`r025b`, ZERO File Conflict)
- **Owned file:** `wiki/13-gradients-and-quantum-aware-optimizers.md` ONLY (draft pedagogical chapter — clearly mark live code/numeric slots awaiting `r025c`, zero broken links, single-line quoted Mermaid node labels).
- **Content required:**
  1. Why gradient & quantum-aware optimizers matter alongside `SPSA`, `CMA-ES`, `COBYLA`, and existing `hyq_qng_new` (`adaptive.h`).
  2. Exact untied Pauli-rotation lowering vs. Wierichs paired `2R_p`-shift PSR (with variance propagation math).
  3. **Trap `#52` pedagogical callout:** `QAOA` `RX(2*beta)` identically-zero gradient bug, `Givens` `scale=±0.5` `41.4%` bias, incommensurate weighted `QAOA`, noisy NFT stale `E_0` drift, and dead-parameter `atan2(0, 0)` jump.
  4. Rotosolve / NFT (3-point cosine & degree-`R_p` DFT generalized Fourier interpolation).
  5. Classical workhorses: `L-BFGS` / `L-BFGS-B` (Strong Wolfe + cautious Li-Fukushima filter), `Adam` / `AMSGrad` / `AdamW` & `Momentum-SGD` + Rosalin/iCANS SNR shot-noise damping, `2-SPSA`, `Powell`, and Gao-Han `Nelder-Mead`.
  6. `QNG` (`DIAG`/`BLOCK_DIAG`/`FULL`) vs. $O(1)$-circuit **`QN-SPSA`** (Gacon et al. 2021) scaling & circuit-cost comparison table (including `Natural-Adam` via `GradVQE`).
  7. Quick-start decision guide ("Which optimizer should I pick?") + preview linking to Tutorial `4.15` (do NOT link a nonexistent `.ipynb` file yet — reference `wiki/jupyter_tutorials/CONTEXT.md` so `links.py` stays `0 broken`!).
- **Do NOT touch:** `wiki/CONTEXT.md`, `README.md`, `AGENTS.md`, `glossary/`, `map/`, `opt/`, `alg/`, or any `.ipynb` during Wave 1.

## Wave 2 (After `r025a`–`r025c` Close)
- **Owned files:** finalize `wiki/13` with live-executed snippets (zero leaked handles), update `wiki/06-optimizers-and-algorithms.md`, `wiki/CONTEXT.md`, `glossary/{optimizers,algorithms,python-api,CONTEXT}.md`, `map/objects/abi/hyq-optimizers-grad.md`, `map/{objects,effects}/CONTEXT.md`, `{opt,alg,include/hyq,py}/CONTEXT.md`, `wiki/jupyter_tutorials/CONTEXT.md`, `README.md`, `AGENTS.md`, `CONTEXT.md`, and **Tutorial `4.15`** (`wiki/jupyter_tutorials/15_vqa_optimizers_psr_adam_lbfgs_qnspsa_rotosolve.ipynb`).
- **Checks:** Execute Tutorial `4.15` live on **Air CPU** and **`laptop-01` RTX 3050 Ti GPU** (`HYQ_USE_GPU=1`, `errs=0`, `nans=0`, `>= 3` visually inspected PNGs, equal-circuit & equal-shot convergence across all 11 optimizers + Trap `#2` random controls + honest `HYQ_FLAG_EXACT` vs sampled QWC labeling); `check_boundaries.py` `pass`; `links.py` `0 broken`.
