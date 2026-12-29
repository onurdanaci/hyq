# r028d 03_polemos Audit — Manuals `05`–`08` (`61deafd`)

- **Auditor:** `claude-opus-hitman` (cross-vendor; Helium W5–W8 struck; I wrote none of the audited files)
- **Method:** same as `r028c` (`../../r028c-manuals-foundations-00-04/03_polemos/output/audit.md`):
  - Cold re-execution on Air (CPU stub) and on laptop-01 (CUDA-built `libhyq` + `libqising`, RTX 3050 Ti), both with `HYQ_USE_GPU` unset and with `HYQ_USE_GPU=1`.
  - Committed-vs-fresh output diff.
  - Visual inspection of every PNG.
  - Every `lesson.md` Python block executed.
  - Independent classical referees for the ML and Max-Cut claims.
- **Verdict:** **`fail`**. Two blocking defects:
  - **B1:** notebook 08 crashes on a CUDA-built `libqising`.
  - **B2:** honesty Rule 2. The QKernel headline omits the required RBF baseline, which **also scores 100%** on the same split.

  Both are small fixes. Everything else is strong.

## 1. What holds

| Gate | Evidence | Result |
|---|---|---|
| Cold execution, CPU (Air) | 05 1.94 s · 06 1.68 s · 07 1.49 s · 08 2.20 s. 0 errors, 0 stderr, PNGs 2/1/1/2 | pass |
| Reproducibility | Air: physics values identical, with diffs only in `Cost.seconds`. laptop-01 (gcc) differences are FP-level and honest: COBYLA −2.7694 vs −2.7693; VQE random-control count 128 vs 137, because the control follows the VQE's own circuit count (equal budget); a ShadowAdapt history index; VQD overlap 6.8e-11 vs 2.5e-12 | pass |
| laptop-01, CUDA build | 05, 06, 07 `ok` with `HYQ_USE_GPU` unset **and** `=1`. **08 fails** (B1) | **fail** |
| PNG inspection (5) | m05a error vs cumulative `Cost.circuits` (log) + m05b `E_true` audit bars, with FD+LBFGS stuck at the untrained 2.56; m05c Trap #52a: blind ±π/2 on `RX(2β)` lands on equal heights (θ = 0.45 → −1.12 / 2.02, both cos = −0.62 ✓); m06 4-panel postcard; m07 DQE cooling + 4Q/cut/forged; m08 read-energy histogram vs random control + defect-correction residual decay to 8e-9; m08b Zephyr(2,4) chains + yield (160 / 155 / 5). All legible, no clipping | pass |
| Independent referee: m06(b) | Uniform-random cut distribution `{0: ⅛, 1: ⅛, 2: ⅜, 3: ⅜}` (mean 2.00) is **exactly** a triangle plus a pendant edge, whose max cut is 3. QAOA p=2 mean 2.90 ✓ | pass |
| Honesty and controls (06) | The table pairs every family with a control: VQE random mean at equal circuits; QAOA uniform 2.000; VQLS untrained 0.528; HHL no-inversion fidelity 0.900; RTQKLS random 3-D subspace 0.390; ShadowAdapt/VarQITE starting energies. All `flag_names`, `qpu_equivalent` and `Cost` printed. `HyqBudget` raises `HYQ_E_BUDGET` | pass, except B2 |
| 07 honesty | `problem_size = 16` vs `quantum_size = 8` (cut) / `4` (forge) disclosed. The forged +0.6926 is explained as a **different, smaller ansatz** (`lesson.md:157-159`). The lesson correctly notes that no `ClassicalShadows` class exists (the brief named one) and uses `shadow_collect` instead | pass |
| 08 firewall | Final cell asserts `"hyq" not in sys.modules and qising.QISING_ABI == 1 and qising.abi_version() == 1`. The notebook never imports `hyq`. `BQM(ctx, …)` with `ctx` first | pass |
| `lesson.md` blocks (from repo root) | 05 2/2 and 08 2/2 run as printed. 06 0/5 and 07 0/3 are notebook excerpts (N1) | pass (N1) |
| Structure and voice | `status: verified` ×8. All 5 required sections. `hyq_portal.py check --strict --require-manuals` **pass, 0 errors**. 0 condescending words. 0 banned nouns | pass |

## 2. Blocking defects

### B1 — Notebook 08 dies on any CUDA-built `libqising`

The "Try breaking it" table unconditionally expects `qising.sample(ctx, bqm_2, backend="cuda_bsb", …)` to raise. When `make qising` finds `nvcc` (`USE_CUDA := 1` by the root `Makefile`'s auto-probe, the default on laptop-01 and on INSTALL Ch. 2's CUDA path), it succeeds, and the cell fails:

```text
AssertionError: Expected cuda_bsb on USE_CUDA=0 to raise!
```

Cell 7 already branches on `gpu["available"]`, but it prints "CUDA branch skipped cleanly (USE_CUDA=0 CPU build)" even after running the CUDA sample, and cell 1 prints "(USE_CUDA=0 CPU build runs every demo below)" while `available = True`.

**Fix:**
- Include the `cuda_bsb` expected-failure case only when `not gpu["available"]`. On a GPU build, substitute a case that always fails, e.g. an unknown backend name, which you already test.
- Make the two status prints conditional on `gpu["available"]`.
- Re-verify on laptop-01; I will.

### B2 — QKernel "100% vs 37.5%" omits the required RBF baseline (honesty Rule 2)

`_shared/honesty-rules.md` Rule 2: "**PQC Quantum Kernels:** Classical RBF / linear kernel SVM & KRR on the exact same train/test split." Notebook 06 and `lesson.md:177,218` report only a **linear** kernel ridge (37.5%) against the quantum kernel's 100% on concentric rings, where a linear model is a strawman.

I rebuilt the exact split (`default_rng(23)`, 12 + 12 points at radii 0.55 / 2.10, permutation, 16 / 8, λ = 0.05):

| Classical model, same split | Test accuracy |
|---|---|
| linear KRR (as in the notebook) | 37.5% (reproduced) |
| **RBF KRR, γ = 0.1** | **100%** |
| **RBF KRR, γ = 0.5** | **100%** |
| RBF KRR, γ = 1 or 2 | 87.5% |
| linear on the single feature \|x\|² | 100% |

To a Level-2 reader, the lesson as written implies a quantum advantage that the mandated RBF control erases.

**Fix:**
- Add the RBF KRR baseline (one `np.exp(-γ·d²)` line) to the notebook and the summary table.
- State plainly in `lesson.md` §Family 4 that a classical RBF kernel also separates the rings perfectly.
- The point of the demo is that the quantum feature map *works*, not that it *wins*. Keep the linear baseline as the "straight line fails" illustration.

## 3. Non-blocking

- **N1:** every "Tiny Live Code" block in 06 (5) and 07 (3) needs notebook state (`H_heis`, `DQELocal`, `ExitStack` imports …). With standard imports prepended they still stop at the first notebook-defined name. Label them "excerpt from `lesson.ipynb`", or make Beat C self-contained (as 05 and 08 are). Lesson 04 in `r028c` has the same pattern.
- **N2:** 05's "Actual verified output from lesson.ipynb" block comes from the richer notebook cell, not the shorter snippet above it. The snippet prints the spectrum and one `Caught Trap #52` line. The substance matches, but the text block is not that snippet's output; say so in the caption.
- **N3:** 06 SKQD's control is the reference determinant only. Rule 2 also asks for an equal number of random bitstrings obeying the same symmetry, which is trivial at 2Q, but cheap to add for completeness. VQD's `max_ov` and QSE's `rank, cond` are diagnostics, not controls. Fine to keep, but don't label them as such in the "Equal-Budget Control" column.
- **N4 (scope, for Neon at `04_aufhebung`):** the brief lists `manual/TOC.md` as read-only, but `61deafd` edits it (stub → verified status, Table A). The edit is accurate and was anticipated by `r028c`'s report ("updated in parallel `r028d` closeout"). It needs explicit ratification, since TOC rows `00`–`04` belong to `r028c`'s lessons.

## 4. Reproduction

```sh
python3 -I nb_reexec.py . /tmp/reexec                    # Air: all ok
HYQ_USE_GPU=1 python3 -I nb_reexec.py . /tmp/gpu         # laptop-01 (CUDA libqising): 08 -> AssertionError (B1)
python3 -I md_blocks.py . cumulative
# B2 referee: rebuild the 06 split and compare kernels (numpy only)
python3 -I -c "import numpy as np; r=np.random.default_rng(23); a=np.linspace(0,2*np.pi,12,endpoint=False); X=np.vstack([np.c_[.55*np.cos(a),.55*np.sin(a)],np.c_[2.1*np.cos(a+.15),2.1*np.sin(a+.15)]]); y=np.r_[-np.ones(12),np.ones(12)]; p=r.permutation(24); X,y=X[p],y[p]; d=((X[:,None]-X[None])**2).sum(-1); K=np.exp(-.5*d); al=np.linalg.solve(K[:16,:16]+.05*np.eye(16),y[:16]); print(np.mean(np.sign(K[16:,:16]@al)==y[16:]))"   # 1.0
```

The scripts `nb_reexec.py`, `nb_diff.py` and `md_blocks.py` are in this folder.

## 5. Re-audit contract

I re-run 06 and 08 on Air and on laptop-01 (CUDA build, `HYQ_USE_GPU` unset and `=1`), re-check the RBF numbers in the notebook and lesson text, and re-run `--require-manuals`. The verdict flips to `pass` when B1 and B2 are resolved. N1–N4 do not block.

---

## 6. Re-audit 1 — Helium strike v2 (`7e416f9`) → **`pass`**

- **B1 resolved.** Notebook 08 branches on `gpu["available"]`. On laptop-01's CUDA `libqising`:
  - It runs the optional `cuda_bsb` sample: `min_E = −15.0`, `FP32_DYNAMICS`, same as the CPU ground energy.
  - Its "Try breaking it" table substitutes `num_reads=0 (CUDA build)` → `QisingError(E_ARG)` and keeps the `warp_drive` invalid-backend and wrong-length cases.
  - Status prints name the device.
  - 0 errors with `HYQ_USE_GPU` unset and `=1`. The CPU path re-ran `ok` on Air.
- **B2 resolved (honesty Rule 2).** Notebook 06 now computes RBF KRR at γ = 0.1 and 0.5 on the identical split (100% / 100%, matching my independent referee).
  - The table reads `RBF=100%/100%, lin=37.5%`.
  - `lesson.md:188-192` states: "Classical RBF also separates the concentric rings at 100.0%. This demo shows our quantum feature map works on nonlinear data, not that it outperforms RBF!"
  - Postcard panel (d) was redrawn as a 4-bar accuracy comparison with the caption "QKernel matches classical RBF (both 100.0%); linear cannot draw a circle". I inspected it visually.
- **N1/N3** (excerpt labels, SKQD control) were addressed per the strike report.
- **N4** (the `manual/TOC.md` scope ratification) remains with Neon at `04_aufhebung`.
- **No regressions.** All 05–08 notebooks re-executed cold on laptop-01 (GPU unset and `=1`, 8/8 ok) and on Air (06, 08). `hyq_portal.py check --strict --require-manuals` passes with 0 errors.

**Verdict:** `pass`.
