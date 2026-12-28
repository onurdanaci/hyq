# r027d Strike Report — Circuit Cutting & Entanglement Forging Docs, Glossary, Map & Tutorial `4.17`

- **Status:** Wave 1 (`73dbd4b`) + Wave 2 complete; ready for **`claude-opus-hitman` reciprocal `03_polemos` audit**
- **Agents:** Gemini Helium (`helium_writer`) Writers A (docs/glossary/map/contexts) & B (Tutorial `4.17` live CPU+GPU execution), orchestrated & verified by Neon
- **Frozen ABI:** `HYQ_ABI = 3` and `include/hyq/cut.h` (`22` exports, `7` structs) untouched; zero edits to `include/`, `alg/src/`, `py/hyq/`, `examples/`, `runs/`

## 1. Deliverables (`19` Content Files + `2` Round Artifacts)
- **Writer A (`17` files):**
  - Updated `wiki/15-circuit-cutting-and-entanglement-forging.md` (`355` lines): **`6/6` `WAVE2_LIVE_SLOT` markers replaced** with verbatim live numbers from `r027a` (`619c345`), `r027b` (`6ec6dab`), and `r027c` (`0267915`); stale `circuit_cutting_forging_8q.py` replaced by `examples/cut_forge_workflows.py` (`0` stale refs).
  - Created `glossary/circuit-cutting-and-forging.md` (`73` lines) and `map/objects/abi/hyq-cut.md` (`66` lines, **`133` exact `path:line` citations, `0` bad**).
  - Regenerated `map/objects/abi/_index.md` (`10` notes via `python3 -I _tools/index.py map/objects/abi`).
  - Updated `wiki/06-optimizers-and-algorithms.md`, `wiki/CONTEXT.md`, `glossary/{algorithms,python-api,CONTEXT}.md`, `map/{objects,effects}/CONTEXT.md`, `{alg,include/hyq,py}/CONTEXT.md`, `README.md`, `AGENTS.md`, `CONTEXT.md`.
- **Writer B (`2` files):**
  - Created & executed `wiki/jupyter_tutorials/17_circuit_cutting_and_entanglement_forging.ipynb` (`22` cells, `2,161` lines, `1,290,244` B, **`0` errors, `0` stderr, `15.99 s` on Air CPU**, **`204/204` (`100%`) C handles closed via `ExitStack` / `TrackedScope`**, **`9/9` matplotlib PNGs visually inspected via `read_file`**).
  - Updated `wiki/jupyter_tutorials/CONTEXT.md` (added Tutorial `4.17` row).
  - Neon patch on Cell 19 `if USE_GPU:` branch: replaced closed `p_pm` guard with tracked `p_pm_gpu` + `assert abs(vc - vg) <= 1e-12` (Air CPU output cells untouched since `USE_GPU` is `False` on Air).

## 2. Reconciled Live Numbers Quoted Across `wiki/15` & Tutorial `4.17`
- **`W1` (8Q Active-Space VQE, 185-term blocked-JW vs interleaved Tutorial `4.1`):** `E_RHF = -74.96292721 Ha`, `E_FCI = -74.99542977 Ha` (`3.41e-13 Ha` parity); Eddins `k=3` forged `-74.99412077 Ha` (`1.3090 mHa < 1.6 mHa`; Opus pre-flight best-of-24 `1.3112 mHa`); `4Q+4Q` cut matches forged to `3.7e-13 Ha` and reaches `1.3090 mHa`; `HOMOTOPY` `18.8428 mHa`; generic `4x2Q` `+0.7996 mHa` above `E_RHF` (exact parity `1.1e-13 Ha`).
- **`G4.1` / `G4.2` (Murris Ch. 3):** rank-2 unitary `CX` yields `-2.000000` (`SPM_CROSS`, `is_psd = 0`) and `-1.118033988749895` (`SPM_CUSTOM`, `is_psd = 0`) vs PSD `CPM` (`is_psd = 1`).
- **`G5` (Murris Ch. 4):** `8Q CZ` plateau (`SIGN` lags `-0.916096` at sweep `10` then reaches `-1.000000` at sweep `20`) and `4Q RZZ(0.9)` (`SIGN` permanent bias `+0.0366` vs `HOMOTOPY -1.448932`, `+0.0377` vs `SUB -1.450000`).
- **`W2` (8Q VQLS `4x2Q`):** fidelity **`0.977535`** (`5.09x`/`5.10x` best of `768` random draws `0.1919`, median `0.0004`), `|cut - 8Q| = 2.0e-15`.
- **`W3` (8Q RT-QK `CTRL_BOTH`):** exact two-sided `M=2/3/4` `-7.186132 / -7.197681 / -7.217007` (**`48.2%`** error removed, variational vs non-variational Toeplitz shortcut `-7.719420 < -7.448788`), `|cut - 8Q| = 2.4e-14`.
- **`W4` (8Q QAOA Max-Cut):** `EDGES3` `p=1` `0.8988`, `p=2` `0.9429` (`|cut - 8Q| <= 8.9e-15`); `EDGES4` `4x2Q` `k_cuts=3`, ratio `0.8225`, `MuxBackend(4 x 3Q)` (`|cut - 8Q| = 3.6e-15`).
- **`G6` (`ibmq-ourense-2019-09-29`, `SUPEROP_2N`, `20,000` shots/group):** Track (a) `W1 forged E (4Q)` `ReadoutFix(4)` `-74.20981 +- 0.0072 Ha` (`0.17 sigma` Air / `0.13 sigma` `laptop-01`, `63x` smaller std-error than Track (b) `W1 4+4` `ReadoutFix(5)` `+- 0.4513 Ha`), `W4 p=1` `ReadoutFix(4)` `0.59 sigma`, noisy `MuxBackend` parity `0.0e+00`.
- **`G7` (Live `laptop-01` `RTX 3050 Ti` `sm_86`):** standalone `/tmp/r027d_tut17_gpu/run_gpu_parity.py` (`repo` clean): deterministic `12` quantities `NATIVE_SV` `1.42e-14`, `PTM_PAULI` `1.42e-14`, `SUPEROP_2N` `4.26e-14`, Ourense `PTM_PAULI` `1.42e-14`, `SUPEROP_2N` `1.42e-14`; `TRAJECTORIES` `6/6` positive-variance (`W1 forged E` `1.51 sigma`, `W1 4+4` `1.30 sigma`, `W1 4x2` `0.59 sigma`, `W2 <A^2>` `1.69 sigma`, `W4 p=1` `1.44 sigma`, `W4 p=2` `0.25 sigma`, `max = 1.69 sigma <= 3.5 sigma`).

## 3. Checks & Known Disclosures
- `python3 -B _tools/check_boundaries.py`: `pass`
- `python3 -I _tools/links.py`: `2023 files, 3948 links and inputs checked, 0 broken`
- Banned domain words regex across all `19` files + `02_strike` outputs (excluding base64 PNGs): `0` hits
- `r027c` full-GPU timing wording note: `r027c/02_strike/output/strike-report.md` quotes `501 s` while `r027c/03_polemos/output/audit.md` quotes `508.1 s` (default runs `313.6 s`–`318.9 s`); `wiki/15` uses `318.9 s` from `r027c/04_aufhebung/output/synthesis.md`.
- `wiki/15` and Tutorial `4.17` single-run GPU timings on the shared `RTX 3050 Ti` are explicitly labeled as observational wall-clock timings, not a formal benchmark.
- Cell 19's `if USE_GPU:` branch was patched after Air execution to track a fresh `p_pm_gpu` handle and assert `abs(vc - vg) <= 1e-12`; it compiles cleanly and is NOT executed on Air (CPU-only host). Opus is invited to test `HYQ_USE_GPU=1` on `laptop-01` during reciprocal `03_polemos`!
