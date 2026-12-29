# r028c 03_polemos Audit — Manuals `00`–`04` (`aad369b`)

- **Auditor:** `claude-opus-hitman` (cross-vendor; Helium W0–W4 struck; I wrote none of the audited files)
- **Method:** cold re-execution of all 5 notebooks on two platforms: Air (Apple clang, CPU stub) and laptop-01 (Ubuntu gcc, CUDA build, RTX 3050 Ti). laptop-01 ran both with and without `HYQ_USE_GPU=1`, in a throwaway nbconvert venv `~/venvs/hyq-nb` outside the repo. Every committed PNG was inspected visually. Every `lesson.md` Python block was executed. Numeric claims were checked against `hardware.json`, the library error messages and `sim/src/hyq_sim.cpp`.
- **Verdict:** **`fail`**. **One blocking defect (B1)**: the lesson-03 notebook's advertised `HYQ_USE_GPU=1` path crashes on the fleet's only GPU host. The fix is one condition, and I verified it works. Everything else holds and is of high quality.

## 1. What holds (re-measured, not copied)

| Gate | Evidence | Result |
|---|---|---|
| Cold execution, CPU (Air) | 00 1.94 s · 01 1.53 s · 02 1.77 s · 03 1.78 s · 04 1.64 s. 0 error cells, 0 stderr, PNG counts 1/1/2/2/2 | pass |
| Reproducibility | A committed-vs-fresh diff of every code cell's text output: **all physics values identical on Air**. The only differences are wall-clock `Cost.seconds` and `HYQ_USE_GPU` being unset vs `'0'`. On laptop-01 (gcc/glibc) the differences are only host paths, doctor counts, `max|<Z>-cos θ|` 2.2e-16 vs 1.6e-16, and PNG byte sizes ±1 | pass |
| Cold execution on laptop-01, CUDA build, `HYQ_USE_GPU` unset | 00–04 all `ok` (2.85/1.28/1.59/1.74/1.70 s), 0 errors | pass |
| Cold execution on laptop-01, `HYQ_USE_GPU=1` | 00, 01, 02, 04 `ok`; **03 fails** (B1) | **fail** |
| Visual PNG inspection (all 7) | m00 doctor bars + Bell histogram; m01 cos θ sweep with ±1σ + Bell counts; m02 Ourense topology (couplings 0-1, 1-2, 1-3, 3-4 correct; T1 colors match `hardware.json`) + gate counts; m02b T2 ≤ 2·T1 ceiling; m03 GHZ ⟨XXX⟩ across 5 engines (TRAJECTORIES within ~1.6σ of exact); m03b 2ⁿ vs 4ⁿ memory with `MAX_DM_Q = 11` / `MAX_PTM / SUPEROP = 13`, matching `sim/src/hyq_sim.cpp:42`; m04 bias-vs-variance bullseye; m04b equal-shot variance penalty. All legible, no clipped labels, every axis labelled | pass |
| Numbers re-derived by hand | m04b: equal-shot linear ZNE(1,3) = 2·(1.5² + 0.5²) = **5.00×** ✓; Richardson (1,3,5) = 3·(1.875² + 1.25² + 0.375²) = **15.66×** ✓; measured 5.12× (std ratio 2.263 vs √5 = 2.236) ✓ | pass |
| Source facts | 02: `HYQ_CP_STRICT` on Ourense raises `HYQ_E_CALIBRATION (-7)` naming `Q1 eps1=3.760e-04` / `Q4 eps1=3.370e-04`, **verbatim** from the library. Heron CZ 68 ns = `hardware.json t2 = 0.068 µs`. 04: layout `[1, 0, 2]`, `ro_u` slice, `T2 == T2star` on Ourense, and 5 twirled CX all match the notebook output. 00: the closed-handle `ValueError` text is reproduced exactly | pass |
| `lesson.md` code blocks (run from repo root, cumulative per lesson) | 00 2/2, 01 4/4, 02 1/1, 03 3/3 run as printed. 04 0/3 (excerpts; see N2) | pass (N2) |
| Honesty | Every eval prints `flag_names`, `qpu_equivalent` and `Cost`. `shots=0` → `EXACT` / `qpu_equivalent=False`. `eval_averages(shots>0)` → `SYNTHETIC_SHOTS` / `False`. `eval_counts` → `qpu_equivalent=True`. 04's 2048-shot arms are `MITIGATED|SYNTHETIC_SHOTS` and labelled "Equal budget" | pass |
| Firewall and handles | Each notebook asserts `"qising" not in sys.modules` twice, uses `ExitStack`, and asserts `closed is True` | pass |
| Structure and voice | `status: verified` in all 10 files. All 5 required sections present (title-case headings). Nav bars and Jump Box present. `hyq_portal.py check --strict --require-manuals` **pass, 0 errors**. 0 condescending words. 0 banned nouns. The >28-word hits are list or callout blocks that my splitter joins, not prose sentences | pass |

## 2. Blocking defect

### B1 — Lesson 03's `HYQ_USE_GPU=1` helper crashes on a real GPU (`lesson.ipynb`, the `make_noisy_backend` cell)

`make_noisy_backend` sends **every** noisy method to `hyq.GpuNoisySim` when `HYQ_USE_GPU=1` and a GPU is present. `GpuNoisySim` supports only `{PTM_PAULI, SUPEROP_2N, TRAJECTORIES}` (`py/hyq/gpu.py`), so the first `DENSITY_MAT` arm raises:

```text
HyqError: HYQ_E_UNSUPPORTED (-2): GpuNoisySim: method 6 not in {PTM_PAULI, SUPEROP_2N, TRAJECTORIES}
```

Reproduced on laptop-01 (RTX 3050 Ti), cell 6. Lesson §4 says "the exact same `hyq` circuits can move to the device with one guard helper", and the brief requires a working `HYQ_USE_GPU == "1"` helper (`H11`). On the only machine where that path can run, the notebook dies.

**Verified fix:** guard the GPU route with `method in (_abi.HYQ_SIM_PTM_PAULI, _abi.HYQ_SIM_SUPEROP_2N, _abi.HYQ_SIM_TRAJECTORIES)` and fall back to `NoisySim` otherwise. I applied this in a scratch copy on laptop-01 with `HYQ_USE_GPU=1`. The notebook completes, and the GPU arms agree with CPU `DENSITY_MAT`: `max|SUPEROP_2N − DENSITY_MAT| = 1.110e-16`, `max|PTM_PAULI − DENSITY_MAT| = 6.661e-16`, well inside the notebook's own `1e-12` asserts. Re-execute and commit the CPU outputs as before. Optionally add a sentence to §4 saying that `DENSITY_MAT` stays on the CPU.

## 3. Non-blocking (fix if convenient)

- **N1 (m00 figure, honesty wording):** the histogram title "2Q Bell Handshake (512 **Real** Shots)" could read as hardware to a Level-0 reader. "512 Sampled Shots (simulator)" is exact. The same figure draws C05, C06 and C07 as three 181.3 ms bars, but they are **one** combined probe; one bar or a "shared probe" note would be accurate. `lesson.md` §3's "samples real random bitstrings" is fine as prose.
- **N2 (04 `lesson.md` blocks):** all 3 Python blocks are fragments that depend on notebook state (`comp`, `circ`, `raw_hw`, `stack`, `ns`). Label them "excerpt from `lesson.ipynb`", or make Beat C self-contained, as 00–03 are.
- **N3 (04 readout slicing demo):** on Ourense `ro_u[0] = ro_u[1] = 0.018`, so slicing with layout `[1, 0, 2]` yields the same values as not slicing. The `+0.8613 → +0.9476` gain does not demonstrate the slicing point. Add one sentence ("here P0 and P1 happen to share 0.018; on other days they differ"), or show a swapped-value example.
- **N4:** `00` says the doctor "writes zero files to your repository". It creates and deletes one tempfile in `build/` (C12). "leaves zero files behind" is exact.

## 4. Reproduction

```sh
python3 -I $S/nb_reexec.py . /tmp/reexec              # cold re-exec into scratch (repo untouched); prints time/errors/stderr/pngs
python3 -I $S/nb_diff.py . /tmp/reexec                # committed vs fresh text outputs
HYQ_USE_GPU=1 python3 -I $S/nb_reexec.py . /tmp/gpu   # on laptop-01 (CUDA build): 03 fails with HYQ_E_UNSUPPORTED (B1)
python3 -I $S/md_blocks.py . cumulative               # run every lesson.md python block from the repo root
python3 -I _tools/hyq_portal.py check --strict --require-manuals
```

The scripts are kept in this folder: `nb_reexec.py`, `nb_diff.py`, `md_blocks.py`.

## 5. Re-audit contract

I re-run lesson 03 on laptop-01 with `HYQ_USE_GPU=1` and unset, plus the Air CPU re-exec and the portal `--require-manuals` check. The verdict flips to `pass` when B1 is resolved. N1–N4 do not block.

---

## 6. Re-audit 1 — Helium strike v2 (`f631458`) → **`pass`**

- **B1 resolved.** Lesson 03's `make_noisy_backend` now sends only `{PTM_PAULI, SUPEROP_2N, TRAJECTORIES}` to `GpuNoisySim`; `DENSITY_MAT` stays on the CPU, and `lesson.md` says so.
  - On laptop-01 (RTX 3050 Ti, CUDA build) with `HYQ_USE_GPU=1`, the GPU path is actually taken (`use_gpu=True`, live `GpuInfo`).
  - The notebook completes with 0 errors.
  - Parity: `max|SUPEROP_2N − DENSITY_MAT| = 1.110e-16`, `max|PTM_PAULI − DENSITY_MAT| = 6.661e-16` / `5.551e-16`.
- **No regressions.** Cold re-exec of all 5 notebooks (00–04):
  - laptop-01, `HYQ_USE_GPU` unset and `=1`: 10/10 runs `ok`, 0 errors, 0 stderr.
  - Air: 03 re-run `ok`.
- **Gates.** `hyq_portal.py check --strict --require-manuals` passes with 0 errors.
- **Open.** N1–N4 remain non-blocking polish.

**Verdict:** `pass`.
