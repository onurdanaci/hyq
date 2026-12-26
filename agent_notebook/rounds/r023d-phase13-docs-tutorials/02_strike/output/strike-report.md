# r023d Strike Report — Wave 1 & Wave 2

## Wave 1 (Committed as `c49295b`, Carbon `PASS` `0/0/0`)
- Refreshed `CONTEXT.md` (`4.1`–`4.10`), `map/AGENTS.md`, `map/effects/CONTEXT.md`, `map/processes/hyq-run-loop.md`, and 6 Phase 11–12 object cards (`hyq-{qaoa,shadows,primitives,ansatz,cal-bundle,gpu-backend}.md`) with `189/189` verified `path:line` citations.

## Wave 2 (After `r023a` `782792f`, `r023b` `8f02d24`, `r023c` `8f02d24`)
- **Wiki, Glossary, Map & Indexes:**
  - `wiki/11-excited-states-varqite-and-shadow-adapt.md` (single-line Mermaid labels; both inline Python blocks wrapped in `with ...:` and executed cleanly against `build/libhyq.dylib`).
  - `map/objects/abi/hyq-{excited,adaptive}.md`, `map/objects/device/hyq-cloud-providers.md`, refreshed `map/AGENTS.md` (`CircuitTap` fixed to `py/hyq/tap.py:48`), `map/effects/CONTEXT.md`, regenerated `_index.md` files (`7` abi, `4` device notes).
  - `glossary/{CONTEXT,algorithms,python-api,examples-acceptance}.md` (`Sources:` line updated with `adaptive.py`, `excited.py`, `providers/__init__.py`).
  - `wiki/CONTEXT.md`, `wiki/jupyter_tutorials/CONTEXT.md` (`12 of 12 tutorials (4.1–4.12)`, `4.12` labeled `2Q–4Q`), `README.md` (Mermaid `ALG` node updated to 14 algorithms), and `CONTEXT.md`.
- **Tutorial `4.11` (`wiki/jupyter_tutorials/11_cloud_qpu_warmstart_and_resume.ipynb`):**
  - `10` cells, `3` multi-panel PNGs, all `hyq` handles (including `ansatz` and `ansatz3`) closed via `with ...:`; `Local flags: ['EXACT'] | qpu_equivalent=False` and `QPU verify flags: ['MITIGATED'] | qpu_equivalent=True` printed.
  - **Air CPU (`HYQ_USE_GPU=0`, `build/libhyq.dylib`):** `errs=0`, `pngs=3`, `nans=0`, `1.05 s`.
  - **`laptop-01` RTX 3050 Ti GPU (`HYQ_USE_GPU=1`, `/tmp/hyq_r023/build/libhyq.so`, `sm_86`):** `errs=0`, `pngs=3`, `nans=0`, `Compute target: GPU: NVIDIA GeForce RTX 3050 Ti Laptop GPU`.
- **Tutorial `4.12` (`wiki/jupyter_tutorials/12_excited_states_varqite_shadow_adapt.ipynb`):**
  - `12` cells, `3` multi-panel PNGs, `103/103` handles closed via `with ...:`; ADAPT commutator formulas corrected to $|g_k| = \frac{1}{2}|\langle\psi|[H, P_k]|\psi\rangle|$ and $C_k = \frac{i}{2}[P_k, H] = -\frac{i}{2}[H, P_k]$.
  - **Air CPU (`HYQ_USE_GPU=0`, `build/libhyq.dylib`):** `errs=0`, `pngs=3`, `0` real NaNs, `2.79 s`.
  - **`laptop-01` RTX 3050 Ti GPU (`HYQ_USE_GPU=1`, `/tmp/hyq_r023/build/libhyq.so`, `sm_86`):** `errs=0`, `pngs=3`, `0` real NaNs, `21 s`, `Compute target: GPU: NVIDIA GeForce RTX 3050 Ti Laptop GPU` (`VarQITE max infidelity=2.28e-06`, `QNG E-E0=6.03e-08 @ 651`, `ShadowAdapt 7 HYQ_COUNTS reqs for 7 macro-steps`).
- **Checks:** `_tools/check_boundaries.py` → `pass`; `_tools/links.py` → `1361 files, 2680 links and inputs checked, 0 broken`; `0` banned domain words; `0` edits to frozen `HYQ_ABI = 3` headers.
