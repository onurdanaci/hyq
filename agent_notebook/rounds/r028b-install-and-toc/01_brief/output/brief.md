# r028b Brief — Cross-Platform `INSTALL.md`, `manual/TOC.md` & `00`–`08` Stub Scaffolds (`Wave 1B`)

- **Assigned Strike Agent (`02_strike`):** `helium-writer` (`2` disjoint parallel Helium writers: **Writer B1** owns `INSTALL.md`; **Writer B2** owns `manual/` scaffolds + small onboarding pointers in `README.md`, `AGENTS.md`, `CONTEXT.md`)
- **Assigned Polemos Auditor (`03_polemos`):** `claude-opus-hitman` (cross-vendor reciprocal red-team audit of platform badges, Windows DLL rules, link integrity, stub schemas, and cozy voice)
- **Writable Scope (STRICT — 100% disjoint from parallel Wave 1A `r028a`):**
  - `INSTALL.md`
  - `manual/CONTEXT.md`, `manual/TOC.md`, and `manual/_index.md` (via `python3 -I _tools/index.py manual`)
  - Minimal `status: stub` scaffolds in all `9` folders `manual/00_install_and_doctor/` through `manual/08_sibling_ising_qubo_dwave/`: each folder receives `CONTEXT.md` (`status: stub`), `lesson.md` (`status: stub`), and a minimal valid 0-cell nbformat-4 `lesson.ipynb`
  - Small additive onboarding routing links in `README.md`, `AGENTS.md`, and `CONTEXT.md`
  - `agent_notebook/rounds/r028b-install-and-toc/02_strike/output/{strike-report.md,check.md}`
- **Explicit Ownership Hand-Off Pin (`Q6`):** At `r028b` `04_aufhebung`, ownership of `manual/00_install_and_doctor/` .. `manual/04_error_mitigation_and_inspection/` (`CONTEXT.md`, `lesson.md`, `lesson.ipynb`) transfers exclusively to `r028c` writers `W0`..`W4`, and ownership of `manual/05_optimizers_and_config_files/` .. `manual/08_sibling_ising_qubo_dwave/` transfers exclusively to `r028d` writers `W5`..`W8`.
- **Read-Only / Forbidden:** `_tools/` and `Makefile` (owned by parallel `r028a`), `.github/` (`Q1`), `include/`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`, `cal/`, `ising/`, `py/`, `glossary/`, `wiki/`.

## Authoritative Inputs (<= 6 files)
1. `agent_notebook/proposals/p028-onboarding-manuals-ux-blueprint.md` (v2 — §1.2 cozy voice rules, §1.3 platform badges & honesty rules, §2 `INSTALL.md` Ch. 0–5 spec, §3.1–§3.3 `manual/` TOC & stub spec, `Q1`/`Q6`/`Q7`)
2. `agent_notebook/proposals/p028-opus-redteam-review.md` (`Q1`, `Q6`, `Q7`, `H11`, `H13`, `H17`)
3. `_shared/fleet/CONTEXT.md`, `_shared/fleet/delftblue.md`, and `_shared/fleet/alice.md` (verified DelftBlue `3900M`/CPU & ALICE Slurm rules, external `.venv` rule, `"snellius"` ban)
4. `Makefile`, `ising/Makefile`, `CMakeLists.txt`, `py/hyq/_abi.py`, `py/qising/_abi.py` (read-only verification of every compiler flag, `CUDA_ARCH`, and library search path cited in `INSTALL.md`)
5. `glossary/CONTEXT.md` and `wiki/CONTEXT.md` (exact filenames for `manual/TOC.md` Tables B & C)
6. `README.md`, `AGENTS.md`, and `CONTEXT.md`

*Do NOT load:* C/C++/CUDA library `src/` trees, `.ipynb` tutorial payloads, or closed round folders.

## Key Requirements (`p028` v2 §1–§3, `Q1`, `Q6`, `Q7`, `H11`, `H13`, `H17`)
1. **`INSTALL.md` (Writer B1 — `p028` v2 §2.1 Chapters `0`–`5`):**
   - Obey §1.2 cozy pedagogical voice (`<= 28`-word sentences, `<= 4`-sentence paragraphs, zero condescending words, `"Wait — why does this word exist?"` sidebars).
   - Stamp exact §1.3 #4 platform verification badges on every OS chapter: `[VERIFIED LIVE — macOS arm64 ...]`, `[VERIFIED LIVE — Linux Ubuntu 22.04 x86_64 + CUDA 12.4 sm_86 ...]`, `[BUILD-SPEC ONLY — UNTESTED ON REAL WINDOWS]`, `[VERIFIED LIVE — TU Delft DelftBlue ...]` / `[FLEET SPEC — Leiden ALICE ...]`. Never invent fake Windows stdout transcripts or elapsed times.
   - **Chapter 3 Windows pins (`Q7`):** Recommend WSL2 Ubuntu inside `~` (not `/mnt/c`) with Windows host NVIDIA driver + WSL2 `cuda-toolkit` only (Path 3A). In Path 3B (`[BUILD-SPEC ONLY]`), document `HYQ_LIB` / `QISING_LIB` full `.dll` paths, source-verified fixed-width C99 LLP64 safety (zero bare `long` / `c_long`), **Python `3.8+` `ctypes.CDLL(full_path)` DLL search rules** (searches `.dll` folder, `System32`, and `os.add_dll_directory(...)` — **NOT `PATH`** — with the two remedies: co-locating MinGW runtime DLLs `libgomp-1`, `libwinpthread-1`, `libstdc++-6`, `libgcc_s_seh-1` + `cudart64_*.dll` next to `libhyq.dll`, or calling `os.add_dll_directory(r"C:\msys64\ucrt64\bin")` before `import hyq`), and tag any non-source-derivable compiler claim (e.g., version-dependent MinGW `-fPIC` diagnostics under `-Werror`) inline with `[BUILD-SPEC ONLY]`.
   - **Chapter 4 HPC & Chapter 5 FAQ/Pages pins (`H11`, `H13`, `Q1`):** Highlight the `"snellius"` prohibition (`H13`), DelftBlue `--mem-per-cpu=3900M` ceiling, air-gapped `--no-index --find-links` wheelhouse recipe, `HYQ_USE_GPU` (`0` or `1` per-script convention, not read inside `py/hyq/`, `H11`), Table 2.1 ("10 Most Common 'Oh No!' Moments"), Table 2.2 (Verification Matrix), and the **opt-in ~25-line GitHub Pages YAML snippet** wrapped in an explicit `> [!WARNING]` callout explaining that `onurdanaci/hyq` is `PRIVATE` and personal-account Pages publishes the built site to the public web (`Q1`).
2. **`manual/CONTEXT.md`, `manual/TOC.md` & `00`–`08` Stubs (Writer B2 — `p028` v2 §3.1–§3.2, `Q6`):**
   - Write `manual/CONTEXT.md` (contract, §1.2 voice summary, depth-1 vs depth-2 relative link table, `< 8,000`-token rule, `Do NOT load` line) and `manual/TOC.md` (Quick-Start persona matrix, `flowchart TD` Mermaid learning map with quoted labels, Table A `00`–`08` links to `lesson.md` & `lesson.ipynb`, Table B all `11` glossary cards + all `15` wiki chapters, Table C all `17` `4.1`–`4.17` tutorials + `examples/*.py`).
   - Scaffold all `9` folders `manual/00_install_and_doctor/` .. `manual/08_sibling_ising_qubo_dwave/` with valid `status: stub` YAML frontmatter in `CONTEXT.md` and `lesson.md` (with working Prev/TOC/Next relative links) plus a valid 0-cell `nbformat: 4` `lesson.ipynb` (`{"cells": [], "metadata": {}, "nbformat": 4, "nbformat_minor": 5}`), then run `python3 -I _tools/index.py manual`.
   - Add concise 2–4 line pointers to `INSTALL.md` and `manual/TOC.md` in `README.md`, `AGENTS.md`, and `CONTEXT.md`.

## Mandatory Verification Commands (`02_strike` Gate)
- `python3 -I _tools/index.py manual`
- `python3 -I _tools/links.py` (`0` broken links across `INSTALL.md`, `manual/TOC.md`, `manual/00..08`, and root catalogs!)
- `python3 -B _tools/check_boundaries.py`
- Extended case-insensitive banned-noun scan (`0` matches across `INSTALL.md`, `manual/**`, `README.md`, `AGENTS.md`, `CONTEXT.md`, `H17`) + JSON validity check on all `9` stub `lesson.ipynb` files.

## Outputs
- `agent_notebook/rounds/r028b-install-and-toc/02_strike/output/{strike-report.md,check.md}` (`pass` or `fail: <why>`).
