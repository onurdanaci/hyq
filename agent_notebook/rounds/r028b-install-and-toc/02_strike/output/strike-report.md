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
