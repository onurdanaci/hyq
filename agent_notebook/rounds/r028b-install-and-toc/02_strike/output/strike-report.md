# r028b Strike Report — Cross-Platform `INSTALL.md`, `manual/TOC.md` & `00`–`08` Stub Scaffolds

- **Wave / Round:** `Wave 1B`, `r028b-install-and-toc` (`status: ready for claude-opus-hitman reciprocal 03_polemos audit`)
- **Agents:** Gemini Helium (`helium_writer`) Writer B1 (`INSTALL.md`) & Writer B2 (`manual/` + root links), orchestrated & verified by Neon
- **Scope / ABI:** Zero edits to `_tools/`, `Makefile`, `.github/` (`Q1`), `include/`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`, `cal/`, `ising/`, `py/`, `glossary/`, `wiki/`. Frozen `HYQ_ABI = 3` and `QISING_ABI = 1` strictly untouched.

## 1. Deliverables
- **`INSTALL.md` (`484` lines, Writer B1):**
  - **Ch. 0:** Cozy mental model, `ABI` & `ctypes` sidebars, Quick-Jump Environment Table.
  - **Ch. 1 (macOS):** `[VERIFIED LIVE — macOS arm64 ...]`; Xcode CLT, optional Homebrew/`libomp`, `make all` + `make qising`, external `.venv`, SIP/`DYLD_*`/Gatekeeper/CLT fixes.
  - **Ch. 2 (Linux):** `[VERIFIED LIVE — Linux Ubuntu 22.04 x86_64 + CUDA 12.4 sm_86 ...]`; `CC=gcc CXX=g++` note, CPU + CUDA auto-probe, `CUDA_ARCH` (`sm_70`–`sm_90`), `libcudart`/`nvcc`/ASan-UVA troubleshooting.
  - **Ch. 3 (Windows):** `[BUILD-SPEC ONLY — UNTESTED ON REAL WINDOWS]`; Path 3A recommended WSL2 Ubuntu inside `~` + WSL2 `cuda-toolkit`; Path 3B MSYS2/MinGW-w64 (`HYQ_LIB`/`QISING_LIB` full `.dll`, source-verified LLP64 zero-`long`/zero-`c_long`, Python `3.8+` `ctypes.CDLL(full_path)` non-`PATH` DLL search rule + BOTH remedies: co-located MinGW runtime DLLs or `os.add_dll_directory(...)`, inline `[BUILD-SPEC ONLY]` tags); Path 3C MSVC/CMake caveats. Zero fabricated Windows outputs or timings.
  - **Ch. 4 (No-`sudo` Unix HPC):** `[VERIFIED LIVE — TU Delft DelftBlue ...]` (`--mem-per-cpu=3900M` ceiling) & `[FLEET SPEC — Leiden ALICE ...]`; hard `"snellius"` ban with `surf-macbookpro` nuance (`H13`), air-gapped `--no-index --find-links` wheelhouse recipe, `HYQ_USE_GPU` (`""`/`"0"`/`"1"` per-script convention, not read inside `py/hyq/`, `H11`), Slurm templates, SSH loopback tunnel tip.
  - **Ch. 5:** Table 2.1 (`10` Most Common "Oh No!" Moments), Table 2.2 (Verification Matrix), and 24-line opt-in GitHub Pages YAML snippet wrapped in `> [!WARNING]` (`onurdanaci/hyq` is `PRIVATE` -> personal-account Pages publishes to the public web, `Q1`).
- **`manual/` & Root Onboarding Links (`30` created + `3` edited, Writer B2):**
  - `manual/CONTEXT.md` (`65` lines): ICM contract, §1.2 cozy voice summary, depth-1 vs depth-2 link table, `< 8,000`-token rule, sibling firewall, and explicit `Q6` ownership transfer (`00`–`04` -> `r028c`, `05`–`08` -> `r028d` at `r028b` `04_aufhebung`).
  - `manual/TOC.md` (`134` lines): Persona × OS Quick-Start Matrix, quoted-label `flowchart TD` Mermaid learning map, Table A (`00`–`08` `lesson.md` + `lesson.ipynb`), Table B (`11/11` glossary cards + `15/15` wiki chapters), Table C (`17/17` Jupyter tutorials `4.1`–`4.17` + `8/8` `examples/*.py` scripts).
  - `manual/_index.md` (`13` lines, `10 notes` via `python3 -I _tools/index.py manual`).
  - `9/9` stub folders (`manual/00_install_and_doctor/` .. `manual/08_sibling_ising_qubo_dwave/`): each has `CONTEXT.md` (`status: stub`), `lesson.md` (`status: stub`, working Prev/TOC/Notebook/Next relative nav bars), and valid 0-cell `nbformat: 4` `lesson.ipynb`.
  - Additive pointers in `README.md` (`+2` lines), `AGENTS.md` (`+1` line, `44` lines total), and `CONTEXT.md` (`+1` line).

## 2. Verification Receipts
- `python3 -I _tools/index.py manual`: `wrote manual/_index.md: 10 notes`
- `python3 -B _tools/check_boundaries.py`: `pass`
- `python3 -I _tools/links.py`: `2087 files, 4338 links and inputs checked, 0 broken`
- Stub `.ipynb` JSON validation: `9/9` valid 0-cell `nbformat: 4` files
- Extended case-insensitive banned-noun scan (all 5 forbidden domain nouns + plural/adjectival forms): **`0` hits** across `INSTALL.md`, `manual/**`, `README.md`, `AGENTS.md`, `CONTEXT.md`
- `INSTALL.md` style/voice scan: `0` condescending phrases, `0` paragraphs `> 4` sentences, `0` sentences `> 28` words, `0` unescaped prose `$`, all `5` exact platform badges present.

## 3. Re-Strike 1 (Answering `claude-opus-hitman` Reciprocal Audit `1d05b58`: `B1`–`B4` + `§3.1`–`§3.8`)
- **`B1` (`INSTALL.md` Table 2.2 GPU row + footnote):** Replaced `< 25 s` with `~60 s` (RTX 3050 Ti, warm `57.8 s`; `71.6 s` first run after `make all`, `runs/20261229T001032Z-laptop-01-polemos-table22-timing-gcc-gpu`) plus footnote quoting measured `laptop-01`/`laptop-02` timings for all rows.
- **`B2` (`INSTALL.md` `CC` default + FAQ #4):** Documented GNU `make` predefined `CC=cc` / `CXX=g++` (`origin = default`; `CC ?= clang` is a no-op). Replaced FAQ #4 with genuine fleet error `sim/tests/run_polemos_sim.sh: 11: clang: not found` (`runs/20261223T195355Z-laptop-01-restrike2-asan-gcc`).
- **`B3` (`INSTALL.md` Path 3B MSYS2 `.so` vs `.dll`):** Documented that MSYS2 `make` writes `build/libhyq.so` / `build/libqising.so` (PE DLL contents despite `.so` name) and `py/hyq/_abi.py:264` / `py/qising/_abi.py:104` already search `.so` first; framed renaming to `.dll` (or `SHLIB_EXT=dll`) as optional `[BUILD-SPEC ONLY]`. Kept Python `3.8+` `ctypes.CDLL(full_path)` non-`PATH` rule intact.
- **`B4` (`INSTALL.md` DelftBlue Template A venv + `mkdir -p`):** Aligned Template A to Step 3's `/scratch/$USER/venvs/hyq-hpc/bin/python` (noting stdlib `hyq_doctor.py` also runs on `module load python`); added `mkdir -p /scratch/$USER/hyq_runs` (Template A) and `mkdir -p /data1/$USER/hyq_runs` (Template B) before `sbatch`.
- **Non-blocking `§3.1`–`§3.8`:** `HYQ_CUDA ?= auto` mechanism clarified; `ising/CMakeLists.txt` line `48`; FAQ #10 auto-fallback `8766`–`8795` + Linux `Errno 98` / macOS `Errno 48`; `libomp` probe note; `--python-version` match cluster; dropped stale `r028a` pending sentence; `manual/TOC.md` §1 exact `#` chapter anchors & §3 future tense.
- **Cross-Round Catch Flagged to `r028a` Polemos (`bdb46b3d`):** `python3 -I _tools/hyq_portal.py check --strict` flags 2 false-positive anchor errors on `manual/TOC.md` because `_tools/hyq_portal.py:1953-1960` (`_md_slugs()`) strips inline backtick spans out of headings before slugifying (diverging from GitHub and `hyq_portal.py`'s own HTML renderer). `manual/TOC.md`'s anchors match GitHub and `INSTALL.md:36,39` exactly; fix belongs in `r028a`.
- **Checks:** `links.py` `2126` files / `4373` links / `0` broken; banned-word scan `0` hits; condescending scan `0` hits; `0` sentences `> 28` words; `0` paragraphs `> 4` sentences; all `5` exact platform badges intact.
