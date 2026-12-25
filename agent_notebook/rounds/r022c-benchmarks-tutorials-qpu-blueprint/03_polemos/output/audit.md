# r022c Cold Polemos Audit — Wave 1 & Wave 2

## Wave 1 Audit (Committed as `51345d0`)

- **Auditor:** Carbon (High)
- **Verdict:** **`PASS`** (`0 BLOCKER`, `0 MEDIUM`, `0 NON-BLOCKING`)
- Verified `wiki/10-cloud-qpu-orchestration-blueprint.md` (23 exact `path:line` citations, `cloud_qpu_architecture.png`, Gaps A–E, Phase 13 provider layout) and Tutorial `4.10` (`10_cpu_vs_gpu_fair_benchmark.ipynb`, live RTX 3050 Ti vs 16T CPU benchmark + `HYQ_E_MEMORY (-6)` reserve guard).

## Wave 2 Initial Audit & RE-AUDIT #1

- **Auditor:** Carbon (High) (`510cb27b`)
- **Initial Audit:** `FAIL` (`0 BLOCKER`, `5 MEDIUM`, `3 NON-BLOCKING`):
  - `MEDIUM-01`: Literal `\n` in 4 Mermaid labels (`wiki/09-shadows-hadamard-ansatz-library.md:24-26,30`).
  - `MEDIUM-02`: Catalog / index mismatch across `wiki/CONTEXT.md`, `wiki/jupyter_tutorials/CONTEXT.md`, `README.md`.
  - `MEDIUM-03`: Conflated `hyq_prim_controlled_new`/`adjoint_new` qubit count and operator precedence in `glossary/algorithms.md:189,202`.
  - `MEDIUM-04`: `gate_stats(oc)` omitted multi-qubit `HYQ_PAULI_ROT` ops in Tutorial `4.9` Cells 8/9/11.
  - `MEDIUM-05`: Unclosed handles & missing honesty flag/cost annotations in Tutorial `4.9` Cells 6/11/12.
  - `NB-01`: Fig. 2b finite-sample SE vs Heron `~2.3%` RO shift note missing.
  - `NB-02`: Ignored `rot_gate="ry"` passed to `FeatureMap("reupload", ...)`.
  - `NB-03`: Inline `wiki/09` Python examples missing `with ...:` context managers.
- **RE-AUDIT #1 Verdict:** **`PASS`** (`0 BLOCKER`, `0 MEDIUM`, `0 NON-BLOCKING` remaining)
  - All `8 / 8` items verified resolved on disk and live-executed.
  - Tutorial `4.9`: valid `nbformat 4.5`, `14` cells (`8` code, `exec_count = 1..8`), `errs = 0`, `pngs = 4`, `nans = 0`, Air CPU `1.23 s` (headless in-memory re-exec `0.58 s` bit-identical), `laptop-01` RTX 3050 Ti GPU `3.14 s`.
  - Inline `wiki/09` snippets extracted and executed against `build/libhyq.dylib` (`exit 0`, `0` errors).
  - `_tools/check_boundaries.py`: `pass`; `_tools/links.py`: `1155 files, 2307 links and inputs checked, 0 broken`.
  - Frozen `HYQ_ABI = 3` headers & `py/hyq/_abi.py`: `0` edits.
