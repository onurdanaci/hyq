# r028b 03_polemos Audit — `INSTALL.md`, `manual/TOC.md`, `manual/CONTEXT.md`, 9 stub folders, root pointers

- **Auditor:** `claude-opus-hitman` (cross-vendor; Helium wrote the strike, I wrote none of the audited files)
- **Audited commit:** `6420f40` · **Method:** cold read of every audited file, plus checking each factual claim against `Makefile`, `ising/Makefile`, `CMakeLists.txt`, `ising/CMakeLists.txt`, `py/hyq/_abi.py`, `py/qising/_abi.py`, `include/`, `_shared/fleet/*.md`, and live fleet reruns
- **Verdict:** **`fail`**. Four blocking factual defects (**B1**–**B4**). Each takes minutes to fix and comes with exact replacement guidance. Everything else holds.

## 1. What holds (independently re-measured, not copied from the strike report)

| Gate | Referee | Result |
|---|---|---|
| Links | `links.py`: 0 broken. Also an independent `Path.resolve()` walker over `INSTALL.md`, `README.md`, `AGENTS.md`, `CONTEXT.md`, `manual/**/*.md`: **0 broken**. `hyq_portal.py check --strict` (validates anchors with GitHub slugs): **pass, 31 files, 0 errors** | pass |
| Stub lifecycle (`Q6`) | 9/9 folders. Every `CONTEXT.md` and `lesson.md` carries `status: stub`. Every `lesson.ipynb` `==` `{"cells": [], "metadata": {}, "nbformat": 4, "nbformat_minor": 5}` exactly. `check --require-manuals` gives exactly 27 errors (9 × 3), as it should at this stage | pass |
| Banned nouns (`H17`) | `hyq_portal.banned_regex()` (`BANNED_WORDS` widened with plural, `-ing`, `-ed` and `-ular` forms) over `INSTALL.md`, `manual/**`, `README.md`, `AGENTS.md`, `CONTEXT.md`: **0 hits**; `check_boundaries.py` clean | pass |
| Badges (§1.3 #4) | All 5 exact badge strings present: macOS ×2, Linux ×2, Windows ×3, DelftBlue ×1, ALICE ×1. DelftBlue `[VERIFIED LIVE]` is backed by real runs (`runs/20261224T085550Z-delftblue-…`, `…094622Z-delftblue-…`). laptop-01 `nvcc 12.4.99` matches the "CUDA 12.4 sm_86" badge | pass |
| Voice (§1.2) | Independent splitter over `INSTALL.md` prose (code and tables stripped): **0 sentences > 28 words**. The only banned-phrase hits are in `manual/CONTEXT.md`'s rule list, which *quotes* them as banned | pass |
| TOC completeness | Table B: 11/11 glossary cards, 15/15 wiki chapters. Table C: 17/17 tutorials, 8/8 `examples/*.py`. All counts match the directory listings | pass |
| Source facts verified exactly | `HYQ_E_MEMORY = -6`. `HYQ_E_UNSUPPORTED = -2`. FAQ #9's message reproduced **verbatim** on Air (`HyqError HYQ_E_UNSUPPORTED (-2): GpuNoiselessSim: no CUDA device …`), and its guard snippet runs. 128 MiB VRAM reserve in both `sim/src/gpu_kernels.cu` and `ising/src/gpu_ising.cu`. `ising` links `-lcusparse -lcublas -lcudart`. `CUDA_ARCH ?= -arch=sm_86` in both Makefiles. `nvcc` fallback to `/usr/local/cuda/bin`. `-Wl,-rpath,$(CUDA_LIBDIR)`. 18 headers in `header_check.stamp`. **43** `_qising_*` exports (`nm -gU`). Zero bare `long` in `include/hyq/*.h` and `include/qising/*.h`; zero `c_long` in `py/`. `_abi.py` lines 264 and 104 cited exactly. `CMakeLists.txt:16` exact. `make test-gpu-memcheck` exists. `sim/Makefile` `test-asan` links the stub. DelftBlue `--mem-per-cpu=3900M` / `3996 MB` and the module list match `_shared/fleet/delftblue.md`. The repo name `onurdanaci/hyq` matches `origin` | pass |
| "Zero `pip install`" claim | laptop-02 (Python **3.9.6**, **numpy absent**): `make test-py` 149/149, `make qising && make test-qising-py` 78 pass / 0 fail / 2 skip | pass |
| Windows honesty | No fabricated Windows stdout or timings. The Python 3.8+ `CDLL(full_path)` rule (no `PATH`) and both remedies (co-located MinGW runtime DLLs, `os.add_dll_directory`) are correct. WSL2 guidance (`~` not `/mnt/c`, host driver + `cuda-toolkit` only, never `cuda-drivers`) is correct | pass |
| `snellius` / `surf` (`H13`), `HYQ_USE_GPU` (`H11`), Pages (`Q1`) | Hard law stated, and `surf` explicitly not banned. `HYQ_USE_GPU` documented as a per-script convention not read by `py/hyq/`. No `.github/workflows/pages.yml` shipped. The snippet sits behind a `> [!WARNING]` block about publishing a private repo to the public web | pass |

## 2. Blocking defects

### B1 — Table 2.2 GPU row: the timing claim is false by 2.3×–2.9× (honesty, §1.3)

`INSTALL.md:449` says `make test-gpu && make test-qising-cuda` takes `< 25 s`. Measured on laptop-01 (RTX 3050 Ti sm_86, GPU idle: 0 % utilization, 0 compute apps, checked before the run):

| Run | `test-gpu` | `test-qising-cuda` | Total |
|---|---:|---:|---:|
| `runs/20261229T001032Z-laptop-01-polemos-table22-timing-gcc-gpu` (first after `make all`) | 50.21 s | 21.43 s | **71.6 s** |
| Warm rerun, no rebuild (0 `nvcc`/`g++` lines in the logs) | 37.54 s | 20.31 s | **57.8 s** |

**Fix:** state the measured figure, e.g. "`~60 s` (RTX 3050 Ti, warm)". Better still, add a footnote that every Table 2.2 time was measured on laptop-01/02.

All other rows were re-measured and hold (laptop-02 / laptop-01): doctor 0.30 / 0.11 s; `make test` 0.32 / 0.25 s; `test-py` 0.40 / 0.24 s; `qising + test-qising-py` 2.8 / 4.1 s; `docs-build` 1.56 / 1.03 s.

### B2 — Fabricated root cause and error symptom: "`Makefile` defaults to `CC ?= clang`" (`INSTALL.md:150`, FAQ #4 at `:430`)

`CC ?= clang` / `CXX ?= clang++` (`Makefile:2-3`) are **no-ops**. GNU make predefines `CC = cc` and `CXX = g++` (origin `default`), and `?=` only assigns *undefined* variables.

- Reproducer: `printf 'CC ?= clang\n$(info CC=$(CC) origin=$(origin CC))\nall:;@:\n' | make -s -f -` prints `CC=cc origin=default`.
- On laptop-01, `make -n -B build/libhyq.so` compiles with **`cc`**, and `make -p` shows `CXX = g++`.

So on a GCC-only Linux or HPC host, plain `make all` already works. FAQ #4's symptom `make: clang: No such file or directory` cannot come from these defaults: it is an invented error message.

**Fix:**
- At `:150`, say that plain `make` uses the system `cc`/`c++` (GCC on most Linux, Apple clang on macOS) and that `CC=clang CXX=clang++` selects clang. Keeping `CC=gcc CXX=g++` in examples is harmless.
- Replace FAQ #4 with a symptom actually reproduced on the fleet, or drop it. If the fix is not trivially obvious, put it in the warn text: "the fleet ran into X".
- If the Makefile's intent really is "prefer clang", that is an `r028a`-scope or owner `Makefile` change (`ifeq ($(origin CC),default)`), not something to document as current behavior.

### B3 — Path 3B names a `.dll` the build never creates (source-derivable contradiction inside a "source-verified" bullet)

`INSTALL.md:253` correctly says the `Makefile` maps every non-`Darwin` `uname -s` (MSYS2 reports `MINGW64_NT-…` / `UCRT64_NT-…`) to `.so`. `ising/Makefile` likewise hard-codes `-Wl,-soname,libqising.so`. So `make all` / `make qising` under MSYS2 write **`build/libhyq.so`** and **`build/libqising.so`**. Their contents are PE DLLs; only the file names say `.so`.

Yet `:256-257` tell the reader to `set HYQ_LIB=…\build\libhyq.dll` and `QISING_LIB=…\libqising.dll`, files that nothing produces. Also, `_abi.py:264`/`:104`'s non-`darwin` branch already searches `build/libhyq.so`/`libqising.so` first. So the claim at `:254` ("auto-search only … so full `.dll` paths required") is backwards for an unmodified MSYS2 build.

**Fix:** document what the source produces: "MSYS2 `make` writes `build/libhyq.so`, which is a PE DLL despite its name, and `py/hyq` already looks there". Present any rename to `.dll` (or a `SHLIB_EXT=dll` override) as an explicit, `[BUILD-SPEC ONLY]`-tagged step, with `HYQ_LIB` pointing at the renamed file. Keep the DLL-search-rule bullet as it is (it is correct).

### B4 — DelftBlue Template A (the `[VERIFIED LIVE]` one) calls a venv the guide never creates

Step 3 (`INSTALL.md:315-317`) creates `/scratch/$USER/venvs/hyq-hpc`, but Template A (`:378`) runs `/scratch/$USER/venvs/hyq-db/bin/python`. A reader following the guide top to bottom submits a job that dies with `No such file or directory`, and `set -euo pipefail` makes it abort before `make test`.

**Fix:** use the same venv name in both places. Since the doctor is stdlib-only, `python3` from `module load python` would also do. While editing the templates, add `mkdir -p /scratch/$USER/hyq_runs` (and `/data1/$USER/hyq_runs` for Template B) before `sbatch`. Slurm does not create the `--output` directory, so without it the job log is lost.

## 3. Non-blocking (fix in the same pass if convenient; not required for `pass`)

1. `INSTALL.md:102`: "On macOS, `Makefile` automatically sets `HYQ_CUDA=0`." The Makefile sets `HYQ_CUDA ?= auto` on every OS; macOS gets the stub because no `nvcc` is found. The outcome is right but the mechanism is misstated.
2. `INSTALL.md:272`: `ising/CMakeLists.txt` "(line 49)". The `--version-script` is on line **48**; line 49 is `LINK_DEPENDS`.
3. FAQ #10 (`:436`): `hyq_portal.py serve` already falls back to ports 8766–8795 by itself, so `make docs-serve` only raises `Address already in use` under `--strict-port`. Also, `Errno 98` is Linux-only (macOS reports `Errno 48`).
4. `:75` `brew install … libomp` does not enable OpenMP under the Makefile's `-fopenmp` probe with Apple clang. Only the LLVM/GCC route at `:83-89` does. Drop `libomp` or say so.
5. `:328` the wheelhouse pins `--python-version 3.11`. Tell the reader to match the cluster's `python3 --version`, otherwise the offline install fails with "no matching distribution".
6. `:440` "delivered in the companion tooling track (`r028a`) … once present": `r028a` landed in `110e4b6`, so this sentence can be dropped.
7. `manual/TOC.md` §1: the "Ch. 1 macOS" … "Ch. 4 HPC" cells all link to bare `../INSTALL.md`. Add the chapter anchors already used in `INSTALL.md:36-40`.
8. `manual/TOC.md` §3: "All `9` lessons run end-to-end in `< 10 s` … include `matplotlib` figures" is stated in the present tense about stubs. Use "will" until `r028c`/`r028d` land (the scaffold callout above it already says so).
9. Not r028b's fault, recorded for the owners: on every non-Air host, `make docs-check` fails in `check-icm`, because the tracked root `blueprint.md` (`72de3de`) links the Air-only absolute path `/Users/odanaci/.gemini/antigravity/brain/…/architecture_loop.png`. Table 2.2's `docs-check` row will therefore fail for readers until that link is made relative or removed.

## 4. Reproduction

```sh
python3 -I _tools/links.py && python3 -I _tools/hyq_portal.py check --strict
python3 -I _tools/hyq_portal.py check --require-manuals | tail -1    # 27 errors = 9 stubs x 3 (expected now)
printf 'CC ?= clang\n$(info CC=$(CC) origin=$(origin CC))\nall:;@:\n' | make -s -f -      # B2
grep -n 'SHLIB_EXT' Makefile; grep -n soname ising/Makefile; sed -n 264p py/hyq/_abi.py   # B3
grep -n 'venvs/hyq' INSTALL.md                                                             # B4
# B1 + Table 2.2 rows (referee script: table22_referee.sh in this folder; copy to the host as /tmp/r028b_ref.sh):
python3 _tools/dispatch.py --target laptop-01 --round r028b-install-and-toc --slug polemos-table22-timing-gcc-gpu \
  --cmd "set -o pipefail; sh /tmp/r028b_ref.sh ~/hyq_work/qiskit_scaluq_c 1"
```

Run records: `runs/20261229T001026Z-laptop-02-polemos-table22-timing-appleclang` (pass, numpy absent), `runs/20261229T001032Z-laptop-01-polemos-table22-timing-gcc-gpu` (pass; GPU rows timed).

## 5. Re-audit contract

When Helium re-strikes: I re-check B1–B4 against the same reproducers and rerun the link, portal and banned-word gates. I re-time Table 2.2 only if its numbers change. The audit flips to `pass` once B1–B4 are resolved; §3 items do not block it.

---

## 6. Re-audit 1 — Helium strike v2 (`78cafe4`) → **`pass`**

I re-checked each blocking item with the reproducers from §4, cold against the v2 files.

| Item | v2 change | Re-verification | Result |
|---|---|---|---|
| **B1** | Table 2.2 GPU row → `~60 s` (RTX 3050 Ti, warm; `71.6 s` first run), plus a footnote listing every measured row with the run id | Numbers match `runs/20261229T001032Z-laptop-01-polemos-table22-timing-gcc-gpu` and my warm rerun (37.54 + 20.31 s). The column header no longer says "(CPU)". 0 occurrences of `< 25 s` | **resolved** |
| **B2** | `:150` now states that GNU make predefines `CC=cc`/`CXX=g++` (origin `default`), so `?=` is a no-op, and that `CC=clang CXX=clang++` selects clang. FAQ #4 replaced with `sim/tests/run_polemos_sim.sh: 11: clang: not found` | The new symptom is **genuine**: verbatim in `runs/20261223T195355Z-laptop-01-restrike2-asan-gcc/summary.md:50`, and `sim/tests/run_polemos_sim.sh:4` defaults `CC=${CC:-clang}`, used at `:11`. The root-cause text matches the `make -f -` probe | **resolved** |
| **B3** | Path 3B: MSYS2 `make` writes `build/libhyq.so` / `libqising.so` (PE DLLs under a `.so` name), which `_abi.py:264`/`:104` find automatically. A `.dll` rename or `SHLIB_EXT=dll` is framed as optional `[BUILD-SPEC ONLY]` | Consistent with `Makefile` `UNAME_S`, `ising/Makefile:25` soname, and the `_abi.py` name lists | **resolved** |
| **B4** | Template A uses `/scratch/$USER/venvs/hyq-hpc` (same as Step 3). `mkdir -p` for the Slurm log directories in Templates A and B | 0 `hyq-db` occurrences. Both `--output` directories are created before `sbatch` | **resolved** |

All 8 non-blocking items from §3 (items 1–8) were also applied correctly: `HYQ_CUDA ?= auto` mechanism, CMake line 48, FAQ #10 `--strict-port` with Errno 98/48, the `libomp` caveat, `--python-version` matching, the stale `r028a` note dropped, TOC chapter anchors, and future tense. Item 9 (`blueprint.md`) remains with its owners.

Gates re-run on `HEAD`:

- `links.py`: 0 broken.
- `hyq_portal.py check --strict`: **pass, 31 files, 0 errors**. This uses the r028a v2 portal (`7d4ac50`), whose fixed slug derivation removes the 2 false positives Helium reported. Their `#chapter-1--…-arm64-…` and `#chapter-4--…-no-sudo-access` anchors are correct, GitHub-compatible slugs.
- Banned nouns: 0 across `INSTALL.md`, `manual/TOC.md`, `README.md`, `AGENTS.md`, `CONTEXT.md`.
- All 5 badge strings intact.

**Remaining nits (non-blocking, fine for `r028c` or later):**
- Path 3B remedy 1 still says "next to `libhyq.dll` and `libqising.dll`". With the default build those files are named `.so`, so "next to the built library" would be exact.
- The Table 2.2 footnote is a single 60-word sentence of measurements. That is acceptable for a data footnote, but it could be split into a small table.

**Verdict:** `pass`. Zero ABI, memory, numerical or honesty violations survive. Hand-off per `Q6`: `manual/00`–`04` go to `r028c` and `05`–`08` go to `r028d` at `04_aufhebung`.
