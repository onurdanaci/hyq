# r022c Strike Report — Wave 1 & Wave 2

## Wave 1 (Committed as `51345d0`)

- **Cloud QPU Orchestration Blueprint (`wiki/10-cloud-qpu-orchestration-blueprint.md`):**
  - Embeds user-supplied architecture diagram `wiki/assets/cloud_qpu_architecture.png`.
  - Maps 23 exact `path:line` contact points across Python and C++ layers, Gaps A–E, `mitigation_owner`, async job-ID manifest, Mermaid sequence diagram, and Phase 13 `py/hyq/providers/` layout.
- **Tutorial `4.10` (`wiki/jupyter_tutorials/10_cpu_vs_gpu_fair_benchmark.ipynb`):**
  - Executed live on `laptop-01` RTX 3050 Ti vs. 16T CPU (`102.2 s`, `errs=0`, `pngs=4`, `nan_hits=0`; Air CPU fallback `32 s`).
  - Headline measured ratios: `22Q NATIVE_SV 106.49×`, `6Q TRAJ 0.12×`, `18Q TRAJ 2.32×`, `max |G-C| = 3.969e-15`, `3675 MiB` usable VRAM, live `HYQ_E_MEMORY (-6)` reserve guard verified.

## Wave 2 (After `r022a` `39b026d` + `r022b` `c32c431` / `5d37ec7`)

- **Wiki Chapter (`wiki/09-shadows-hadamard-ansatz-library.md`):** Covers local Clifford shadows (`shadows.h`), exact zero-relative-phase Hadamard/SWAP primitives (`primitives.h`), ansätze/feature maps/6-mode `QKernelExt` (`ansatz.h`), Mermaid pipeline diagram, and `with ...:` Python examples.
- **Glossary & Navigation Updates:** `glossary/{CONTEXT,algorithms,python-api,examples-acceptance}.md`, `wiki/CONTEXT.md`, `wiki/jupyter_tutorials/CONTEXT.md`, and `README.md` (`10 executed, verified Jupyter tutorials (4.1–4.10)`).
- **Tutorial `4.9` (`wiki/jupyter_tutorials/09_shadows_hadamard_ansatz_library.ipynb`):**
  - 14 cells (`8` code, `exec_count = 1..8`), covering classical shadows + Trap `#42` readout mitigation (`synthetic-heron-14q`), Hadamard/SWAP primitives (`< 1e-12`), `HEA`/`RY-CZ`/`QNP`/`UCCSD` (`2Q/mQ=8, 9, 24, 20`) + `(Na, Nb, S2)` conservation + `UCCSD` VQE, and `FeatureMap` + `QKernelExt` (`adjoint`, `destructive_swap`, `pqk_exact`, `pqk_shadow`).
  - Post-audit patch (`MEDIUM-01..05`, `NB-01..03`) resolved all Carbon findings: Mermaid labels cleaned, catalog counts synced, `hyq_prim_controlled_new`/`adjoint_new` split & precedence parenthesized, `gate_stats` counts multi-qubit `HYQ_PAULI_ROT`, all handles wrapped in `with ...:`, `HYQ_FLAG_MITIGATED` & `rep.flag_names`/`rep.cost` printed/asserted, Fig. 2b variance-vs-bias note added, ignored `rot_gate="ry"` removed, inline wiki snippets wrapped in `with ...:`.
  - **Air CPU (`HYQ_USE_GPU=0`, `build/libhyq.dylib`):** `errs=0`, `pngs=4`, `nan_hits=0` (`1.23 s`).
  - **`laptop-01` RTX 3050 Ti GPU (`HYQ_USE_GPU=1`, `/tmp/hyq_r022b/build/libhyq.so`):** `errs=0`, `pngs=4`, `nan_hits=0` (`3.14 s`, `Compute target: GPU: NVIDIA GeForce RTX 3050 Ti Laptop GPU`).
  - **Checks:** `_tools/check_boundaries.py` → `pass`; `_tools/links.py` → `1155 files, 2307 links and inputs checked, 0 broken`.
  - **Frozen surfaces:** `0` edits to `HYQ_ABI = 3` headers or `py/hyq/_abi.py`.
