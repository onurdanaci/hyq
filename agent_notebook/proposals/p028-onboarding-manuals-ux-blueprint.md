---
title: "Proposal 028 (v2 Pre-Freeze Reconciled): Phase 18 Onboarding, Cozy Manuals & Offline UX Portal Blueprint"
description: "Zero-ABI-change cross-platform INSTALL.md, 9-folder ICM beginner-to-researcher manual/ ladder (00-08), stdlib-only hyq_doctor.py, and offline-first hyq_portal.py static site & localhost server — reconciled with claude-opus-hitman pre-flight review"
status: pre-freeze-reconciled
header: "none (HYQ_ABI = 3 & QISING_ABI = 1 strictly untouched; additive INSTALL.md, manual/, and _tools/)"
---

# Proposal 028 (v2) — Phase 18 Engineering & Pedagogy Blueprint: Cross-Platform `INSTALL.md`, Cozy `manual/` Ladder (`00`–`08`), `_tools/hyq_doctor.py` & Offline UX Portal (`_tools/hyq_portal.py`)

**Author:** Chief Onboarding, Pedagogy & UX Architect (`Gemini Carbon (High)`)  
**Revision:** `v2` (`Pre-Freeze Reconciled` — accepts all `17` hardening items `H1`–`H17`, all `8` architectural answers `Q1`–`Q8`, and all kill-gate pins `G1`/`G4`/`G5`/`G6` from `claude-opus-hitman`'s reciprocal pre-flight red-team review in [p028-opus-redteam-review.md](p028-opus-redteam-review.md) verbatim; ready for `r028a`–`r028d` `01_brief` freeze)  
**Target Phase:** Phase 18 (`r028a`–`r028d`)  
**Frozen ABI Baseline:** `HYQ_ABI = 3` (`include/hyq/core.h`, `30` LP64 struct assertions + live `LIB_ABI == 3` vtable check in `py/hyq/_abi.py`) and sibling `QISING_ABI = 1` (`include/qising/core.h`, `43/43` `qising_*` exports in `build/libqising.{dylib,so}`)  
**Verdict:** `ABI_BLOCKER_DETECTED: NO` — zero edits to any C99/C++17/CUDA header or source file (`include/`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`, `cal/`, `ising/`) and zero edits to `py/hyq/` or `py/qising/`

---

## 0. `v2` Reconciliation Changelog (`H1`–`H17`, `Q1`–`Q8` & Kill-Gate Pins)

Every finding from [p028-opus-redteam-review.md](p028-opus-redteam-review.md) (`da65954`) is accepted verbatim with zero waivers:

| Item | Reconciled `v2` Pin | Exact `p028` Section(s) Updated |
|---|---|---|
| **`H1`** | Emit `<meta http-equiv="Content-Security-Policy" content="default-src 'none'; base-uri 'none'; form-action 'none'; object-src 'none'; script-src 'self'; style-src 'self'; img-src 'self' data:; font-src 'self'; connect-src 'self'">` in **every** generated `.html` page + HTTP CSP header in `serve`; document that `frame-ancestors`/`X-Frame-Options` are ignored in `<meta>`. | §4.2.3 #2, §4.2.5 #4, §4.3 (`G4`, `G6`), §5.2 (`Q2`) |
| **`H2`** | Replace SVG denylist with a strict **allowlist** comparing XML **local names** (`tag.rsplit('}', 1)[-1]`); drop `<style>` and `style=`; permit `url(...)` strictly as `url(#id)`; reject non-UTF-8 and case-insensitive `<!DOCTYPE`/`<!ENTITY` **before** XML parsing. | §4.2.3 #4, §4.3 (`G5`), §5.2 (`Q2`) |
| **`H3`** | Replace Markdown URL denylist with an **allowlist**: `html.unescape` -> strip all ASCII whitespace & C0 controls -> lowercase -> allow relative local paths, `#...`, `http:`, `https:`, `mailto:` on links, and relative local paths only on Markdown images (magic-byte `data:image/png\|jpeg` & H2-sanitized `data:image/svg+xml` on notebook outputs). | §4.2.5 #5, §4.3 (`G5`), §5.2 (`Q2`) |
| **`H4`** | Build-time Mermaid DAG (`flowchart`/`graph` `LR`/`TD` only; `sequenceDiagram` & `stateDiagram-v2` fall back to source card) uses XML-escaped labels and fixed elements (`svg`, `defs`, `marker`, `g`, `rect`, `path`, `text`), ignores `click`/`style`/`classDef`/`linkStyle`/`%%{init}%%`, passes H2 allowlist, and renders strictly via `<img src="data:image/svg+xml;base64,...">` (never inline DOM `<svg>`). | §4.2.3 #3, §4.3 (`G4`, `G5`), §5.2 (`Q2`, `Q5`) |
| **`H5`** | JSON inside `<script type="application/json" id="hyq-page-data">` (and `.js` asset wrappers) escapes `<`, `>`, `&`, `U+2028`, and `U+2029` as `\u003c`, `\u003e`, `\u0026`, `\u2028`, `\u2029`. | §4.2.5 #4, §4.3 (`G5`) |
| **`H6`** | Ship search index and knowledge graph as `assets/search_index.js` (`window.HYQ_SEARCH_INDEX = {...};`) and `assets/graph.js` (`window.HYQ_GRAPH = {...};`), inserted lazily via `document.createElement('script')`; size ceilings apply directly to `.js` files; mark `file://` direct browsing `[UNTESTED IN BROWSER]`. | §4.2.3 #2, §4.2.4 #4–#5, §4.2.6, §4.3 (`G4`), §5.2 (`Q4`) |
| **`H7`** | `serve` rejects any HTTP `Host` header outside `127.0.0.1:<port>`, `localhost:<port>`, `[::1]:<port>` with `421` (or `403`) unless `--allow-remote` is active; resolves `--host` via `socket.getaddrinfo()` and requires **every** resolved address to satisfy `.is_loopback`. | §4.2.5 #1, §4.3 (`G6`) |
| **`H8`** | `C05_libhyq_abi` asserts the **live library-reported vtable ABI** `hyq._abi.LIB_ABI == 3` (in addition to `hyq.HYQ_ABI == 3` struct checks) and logs `"lib_abi": 3` in `details`. | §3.4 (`00`), §4.1.2, §4.1.3 (`C05`), §4.3 (`G1`) |
| **`H9`** | Pin `C06_hyq_bell_sanity` to `means, var, flags, _ = sim.eval_averages(c, [ZZ, XX, P00], shots=0)` with `P00 = Observable([("II",.25),("ZI",.25),("IZ",.25),("ZZ",.25)])` (`flags == 3`) and `counts, cflags, _ = sim.eval_counts(c, shots=256)` (`cflags == 2`, `sim.closed is True`). | §4.1.2, §4.1.3 (`C06`), §4.3 (`G1`) |
| **`H10`** | Probe subprocesses run `[sys.executable, "-I", "-c", PROBE, str(root/"py")]` (`sys.path.insert(0, sys.argv[1])`) emitting **one** sentinel-prefixed JSON line; missing sentinel, `TimeoutExpired`, or **any nonzero `returncode != 0`** (incl. positive Windows `NTSTATUS`) maps to `fail` with `stderr` tail. Merge `C05+C06+C07` into 1 `hyq` probe and `C08` into 1 `qising` probe (`<= 4` child processes total). | §4.1.3, §4.3 (`G1`, `G2`), §5.2 (`Q3`) |
| **`H11`** | `C04_env_vars` reports `HYQ_USE_GPU` informationally and warns only on values outside `{"", "0", "1"}` (case/whitespace-insensitive), dropping the 11-token allowlist. | §2.1 Ch. 4, §3.4 (`03`), §4.1.3 (`C04`) |
| **`H12`** | `C09_optional_py_deps` queries `importlib.metadata.version()` in-process ONLY and never imports probed third-party packages (`< 2 s` cold budget). | §4.1.3 (`C09`) |
| **`H13`** | `C01_platform` forbidden-host check matches the `"snellius"` substring ONLY (matching `_tools/dispatch.py:47-54`), never `"surf"` (`laptop-02` is `surf-macbookpro`). | §4.1.3 (`C01`) |
| **`H14`** | Unbuilt `libqising` keeps `C08.status == "warn"` in JSON, sets `overall_status: "strict_warn"`, and exits **`1`** under `--strict` (`0` normally). Only a *built* `libqising` failing ABI, energy, or isolation gives `status: "fail"` and exit **`2`**. `G1(c)` asserts exit `1` exactly. | §4.1.1, §4.1.3 (`C08`), §4.3 (`G1`), §5.2 (`Q3`) |
| **`H15`** | Drop `--check-out PATH` from `hyq_doctor.py` and `hyq_portal.py` (and forbid writing any file inside `agent_notebook/` with exit `2`) so tools can never self-stamp stage `check.md` verdicts. | §4.1.1, §4.2.2 |
| **`H16`** | Extend offline math table to `~150` macros (`97.6%` full render across `2,885` repo expressions); render **all-or-nothing** per expression (any unknown macro or `\begin{...}` sends whole expression to HTML-escaped `<code class="math-raw">`); parenthesize multi-token `\frac{a+b}{c}` -> `(a+b)/c`; HTML-escape `<`/`>`. | §4.2.3 #3, §4.3 (`G5`), §5.2 (`Q5`) |
| **`H17`** | `hyq_portal.py check` banned-word gate scans `INSTALL.md`, `manual/**/*.md`, **and** `manual/**/*.ipynb`, importing `BANNED_WORDS` from `_tools/check_boundaries.py` extended in-memory across plural, participial, and adjectival inflections without editing `_tools/check_boundaries.py`. | §1.3 #1, §4.2.7 #4, §4.3 (`G8`) |
| **`Q1`** | **Omit `.github/workflows/pages.yml` from `r028a`** (`onurdanaci/hyq` is `PRIVATE`; personal-account Pages publishes publicly!). Document the ~25-line workflow strictly as an opt-in snippet in `INSTALL.md` Ch. 5 with an explicit public-exposure warning. | §2.1 Ch. 5, §4.2.1, §5.1, §5.2 (`Q1`) |
| **`Q2`** | Remove `'unsafe-inline'` from `style-src` (`style-src 'self'`); `G4` asserts zero `style=` attributes and zero `<style>` elements across all generated `.html` files. | §4.2.5 #4, §4.3 (`G4`), §5.2 (`Q2`) |
| **`Q3`–`Q5`** | Folded via `H10`/`H14` (`Q3`, noting `qising.BQM(ctx, ...)` takes `ctx` first), `H6` (`Q4`), and `H4`/`H16` (`Q5`). | §4.1.3, §4.2.3, §4.2.4, §5.2 (`Q3`–`Q5`) |
| **`Q6`** | `r028b` scaffolds `status: stub` `CONTEXT.md` + `lesson.md` + 0-cell nbformat-4 `lesson.ipynb` in `manual/00_*`..`08_*`; ownership transfers explicitly at `r028b` `04_aufhebung` (`00..04` -> `r028c` `W0..W4`; `05..08` -> `r028d` `W5..W8`). `hyq_portal.py check --strict --require-manuals` rejects any remaining `status: stub` or 0-cell `.ipynb` at `r028d` close. | §3.1, §4.2.2, §4.2.7, §4.3 (`G8`), §5.1, §5.2 (`Q6`) |
| **`Q7`** | Add Python `3.8+` Windows `ctypes.CDLL(full_path)` DLL search rule (`os.add_dll_directory` / co-located MinGW runtime DLLs, **not** `PATH`) to `INSTALL.md` Ch. 3 Path 3B, and tag non-source-derivable compiler claims inline with `[BUILD-SPEC ONLY]`. | §2.1 Ch. 3, §5.2 (`Q7`) |
| **`Q8`** | Keep `docs-check` out of `make test`, leave `check-icm` untouched, and append `docs-check: check-icm` at bottom of `Makefile` followed only by `$(PYTHON) -I _tools/hyq_portal.py check --strict`. | §4.2.2, §5.1, §5.2 (`Q8`) |
| **`G1`/`G4`/`G5`/`G6`** | Fold `G1(a)(c)(d)` (truncated 4 KiB `libhyq` crash-isolation test), `G4` (meta CSP, zero `style=`/`<style>`/inline `<svg>`, `.js` ceilings), `G5` (namespaced SVG, whitespace/entity schemes, `<animate>`, Mermaid `click`, JSON `<!--<script>`, plus **v1 denylist negative control** proving falsifiability), and `G6` (`Host: evil.example` -> `421`/`403`, `--host localhost` loopback allowed). | §4.3 (`G1`–`G8`) |

---

## 1. Goals, Pedagogical Voice & Scientific Honesty Contract

### 1.1 Mission: From "The Universe Was Once a Hot Mess of Gas" to Production Quantum Algorithms

`hyq` already ships an uncompromising, sanitizer-clean C99/C++17/CUDA engine (`HYQ_ABI = 3`), a zero-coupling Ising/QUBO/HUBO/D-Wave sibling track (`QISING_ABI = 1`), an 11-card technical glossary (`glossary/`), a 15-chapter undergraduate wiki (`wiki/01`–`15`), and 17 research-grade Jupyter tutorials (`wiki/jupyter_tutorials/` `4.1`–`4.17`). What `hyq` does **not** yet have is a **gentle, warm front door**: a single cross-platform installation guide that assumes nothing, a friendly diagnostic doctor that tells you what is missing without making you feel silly, a step-by-step beginner-to-advanced manual shelf (`manual/00_*`–`08_*`) written so clearly that a curious 16-year-old high-schooler can build and run real circuits in ten minutes, and a zero-dependency local web portal that weaves every manual, glossary card, wiki chapter, and notebook into one searchable, cozy reading room.

Phase 18 builds that front door while welcoming **two first-class audiences simultaneously**:

1. **Human learners at every rung** — high-school students meeting superposition for the first time, undergraduates bridging linear algebra to noisy hardware, and computational researchers deploying hybrid workflows on laptops or Slurm clusters without `sudo`.
2. **Autonomous LLM agents** — coding and research agents entering the workspace under the `< 8,000`-token ICM context budget (`AGENTS.md`, `CONTEXT.md`), who need instant structured orientation, exact handle-lifetime idioms, strict boundary reminders (`hyq` vs `qising`), and zero guesswork.

### 1.2 The Cozy Pedagogical Voice Guide (Mandatory Across `INSTALL.md` and `manual/00`–`08`)

Every writer in `r028b`–`r028d` MUST obey seven concrete voice and structure rules:

1. **Warm, kind, unhurried tone ("smart friend at a kitchen table"):**
   - Start from everyday reality before touching quantum mechanics: *"Right after the Big Bang, the universe was a hot, soupy mess of gas bumping around according to quantum rules — and honestly, simulating even 30 quantum bits on a normal laptop still makes modern silicon sweat."* Or *"Watch a toddler at the park: a slide has only two states (top or bottom), like a classical bit `0` or `1`, whereas a spinning coin mid-air carries both possibilities and a rhythm (phase) until your hand catches it."*
   - Never write condescension (*"obviously"*, *"trivially"*, *"it is elementary to see"*, *"as everyone knows"* are banned phrases in `manual/` and `INSTALL.md`). If something is tricky, validate the reader: *"If that felt weird on first read, good — physicists argued about it for thirty years too."*
2. **Crisp sentence & paragraph rhythm:**
   - **Sentence length:** target `14–18` words on average; hard ceiling of **`28` words** per sentence outside code comments and tables. If a sentence has two semicolons or three clauses, split it into two warm sentences.
   - **Paragraph length:** maximum **`4` sentences** (`<= 75` words) per prose paragraph so pages breathe visually in both GitHub Markdown and the local UX portal.
3. **`"Wait — why does this word exist?"` jargon-busting sidebars:**
   - The **very first time** a lesson introduces an intimidating technical noun (`ABI`, `ctypes`, `qubit`, `Hadamard`, `unitary`, `OpenQASM`, `T1/T2`, `Pauli Transfer Matrix`, `superoperator`, `Zero-Noise Extrapolation`, `ansatz`, `SPSA`, `Krylov subspace`, `Lindbladian`, `circuit cutting`, `QUBO`, `minor-embedding`), immediately follow it with a cozy callout:
     ```markdown
     > **Wait — why does this word exist?**
     > *Ansatz* is just the everyday German word for "initial approach" or "educated starter recipe." When physicists say *"pick an ansatz,"* they literally mean *"pick a circuit shape with a few tunable knobs so our optimizer has something sensible to turn."*
     ```
4. **Analogy -> One Gentle Equation -> Tiny Live Code (the 3-beat teaching arc):**
   - **Beat A (Analogy):** Everyday physical picture with zero symbols.
   - **Beat B (One gentle equation):** At most one clean display equation (`$$...$$`) per sub-concept, with every single letter named in plain English on the next line.
   - **Beat C (Tiny live code):** A self-contained `8–20` line Python snippet on `1Q–4Q` (`4–12` spins in `08`) that finishes in `< 2 s` and prints both the physics answer and the honesty receipt.
5. **`"Try breaking it on purpose!"` safety checkpoints (1 per lesson, mandatory):**
   - Beginners are often afraid that typing the wrong argument will crash C or corrupt memory. Every lesson includes one explicit **"Try breaking it on purpose!"** box where the reader passes an invalid argument (e.g., forgetting `theta` on a parameterized circuit, asking for more circuits than a `HyqBudget` allows, passing `shots=0` to a cloud QPU adapter, or passing `measure_ancilla_jumps=True` through `ReadoutFix(n_sys)`), catches `hyq.HyqError` or `ValueError` cleanly in `try / except`, inspects `err.rc` (such as `HYQ_E_ARG = -1` or `HYQ_E_BUDGET = -5`), and sees why frozen C99 validation protects them.
6. **`"You just leveled up!"` milestones:**
   - Every lesson ends with a warm 3-bullet `"You just leveled up!"` card stating in plain English what concrete engineering skill the reader now owns and which two doors open next (next manual lesson vs deeper Wiki/Tutorial dive).
7. **Explicit `"For LLM Agents Reading This"` 3-line summary block at the top of every manual:**
   - Right below the `# Title` and navigation bar of every `manual/0X_*/lesson.md` (and Markdown Cell 1 of every `lesson.ipynb`), include a deterministic callout parsed by agents and indexed by `hyq_portal.py`:
     ```markdown
     > **For LLM Agents Reading This**
     > - **Context & Token Budget:** `level: 0..3` · `est_tokens: ~1800` · `track: hyq (HYQ_ABI=3)` *(or `qising (QISING_ABI=1, zero hyq import)` in `08`)*
     > - **Verified Entry Symbols:** `hyq.Circuit`, `hyq.NoiselessSim`, `hyq.draw` *(exact public exports used in this lesson)*
     > - **Hard Invariants:** Close all C-backed handles via `with ExitStack()` · check `r.flag_names` & `r.qpu_equivalent` · never cross-import `hyq` and `qising`.
     ```

### 1.3 Scientific Honesty, Firewall & Platform Verification Tag Contract

Phase 18 enforces every scientific honesty rule in `_shared/honesty-rules.md` and every architectural firewall in `_tools/check_boundaries.py`:

1. **Zero Banned Application-Domain Nouns Across All Phase 18 Files (`H17`):**
   - Every new file created in Phase 18 (`INSTALL.md`, `manual/**`, `_tools/hyq_doctor.py`, `_tools/hyq_portal.py`, `_tools/tests/test_onboarding_ux.py`, and round artifacts) MUST have **zero** matches against the application-domain firewall (`BANNED_WORDS` imported directly from `_tools/check_boundaries.py` without editing `_tools/check_boundaries.py`, and extended in-memory inside `hyq_portal.py check` to match plural, `-ing`, and `-ular`/`-ulars` inflections across `INSTALL.md`, `manual/**/*.md`, and `manual/**/*.ipynb`). All chemistry or linear-system examples use neutral physical terms (*"multi-qubit active-space chemical Hamiltonian"*, *"four-mode correlated electronic system"*, *"sparse SPD linear system"*, *"fluid network PDE benchmark"*).
2. **Honesty Flags & Cost Receipts Never Hidden:**
   - Every algorithm or backend evaluation in `manual/03`–`07` prints `r.flag_names` (or decodes `flags` via `hyq.report.FLAG_NAMES`), `r.qpu_equivalent`, and `r.cost` (`circuits`, `shots`, `two_qubit_gates`, `seconds`).
   - Beginners learn early (in `manual/03`) why `EXACT` (`shots=0` direct inner product) and `SYNTHETIC_SHOTS` make `qpu_equivalent == False`, and why equal-budget random/untrained controls prevent self-deception.
3. **Bidirectional `hyq` <-> `qising` Sibling Firewall:**
   - `manual/00`–`07` assert `"qising" not in sys.modules`.
   - `manual/08_sibling_ising_qubo_dwave` imports **only** `qising` (`QISING_ABI = 1`) and asserts `"hyq" not in sys.modules` in its final verification cell.
   - `_tools/hyq_doctor.py` probes `libhyq` and `libqising` in **isolated `python3 -I` child subprocesses** (`H10`) so neither package ever pollutes the other's interpreter state.
4. **Mandatory Platform Verification Tags (`INSTALL.md`, `manual/00`, and `hyq_doctor.py` docs):**
   - Never fabricate console transcripts, timing numbers, or OS test claims. Every platform section in `INSTALL.md` MUST carry one of these exact verification badges at its heading:
     - `[VERIFIED LIVE — macOS arm64 (Apple Silicon Air/Pro, Clang + dylib, HYQ_CUDA=0 stub)]`
     - `[VERIFIED LIVE — Linux Ubuntu 22.04 x86_64 + CUDA 12.4 sm_86 (laptop-01, GCC 11.4 + OpenMP + RTX 3050 Ti)]`
     - `[VERIFIED LIVE — TU Delft DelftBlue Linux x86_64 Slurm (no-sudo HPC, GCC + 3900M/CPU limit)]`
     - `[FLEET SPEC — Leiden ALICE Linux x86_64 Slurm (alice3/alice4, configure-via-questionnaire)]`
     - `[BUILD-SPEC ONLY — UNTESTED ON REAL WINDOWS]` *(mandatory on Windows WSL2, MSYS2/MinGW-w64, and native MSVC/CMake subsections, plus inline `[BUILD-SPEC ONLY]` tags on any compiler behavior not directly readable from repository source `Q7`; command blocks show inputs/expected behavior conceptually without invented Windows stdout logs or fake elapsed times).*

### 1.4 Frozen ABI Compatibility Audit (`ABI_BLOCKER_DETECTED: NO`)

| Surface | Verified Repository Contract | Phase 18 Impact | Blocker? |
|---|---|---|---|
| Gate-model C99 ABI (`HYQ_ABI = 3`) | `include/hyq/core.h`..`include/hyq/cut.h` (`18` public headers checked by `build/header_check.stamp` in `Makefile`); `30` LP64 struct assertions + live `LIB_ABI` vtable check in `py/hyq/_abi.py` | **Read-only.** Zero edits to `include/hyq/*.h`, C/C++/CUDA library sources, or `py/hyq/*.py`. | **NO** |
| Sibling Ising C99 ABI (`QISING_ABI = 1`) | `include/qising/core.h`, `include/qising/solvers.h`; `43/43` `qising_*` symbol export gate in `ising/Makefile` | **Read-only.** Zero edits to `include/qising/*.h`, `ising/`, or `py/qising/*.py`. | **NO** |
| Build system (`Makefile`, `CMakeLists.txt`) | `Makefile` builds `build/libhyq.{dylib,so}` (`make all`, first rule at `:65`) and `build/libqising.{dylib,so}` (`make qising`) | Purely additive `.PHONY` targets appended at bottom of root `Makefile` (`doctor`, `docs-build`, `docs-serve`, `docs-check: check-icm`); existing targets untouched (`Q8`). | **NO** |
| ICM link & boundary checkers | `_tools/links.py` walks `*.md`; `_tools/check_boundaries.py` enforces `#include`, `import`, and domain-noun firewalls | Portal outputs strictly to gitignored `build/portal/` with **zero** `.md` files inside `build/portal/`; all `manual/**/*.md` links pass `links.py`. | **NO** |

**Verdict:** `ABI_BLOCKER_DETECTED: NO`. Zero C, C++, CUDA, or Python binding changes are required.

---

## 2. Extensive Cross-Platform Install & Setup Guide (`INSTALL.md`)

Root `INSTALL.md` is a standalone, GitHub-browsable setup manual written in the cozy Section 1.2 voice. It guides a brand-new human or agent from an empty terminal to a verified green `make doctor` check across all four target operating environments.

### 2.1 Exact Chapter Outline & Technical Requirements for `INSTALL.md`

#### Chapter 0 — Welcome! What Are We Actually Building? (`~2 min read`)
- **Cozy mental model:** Explain in three short paragraphs why `hyq` feels so snappy and lightweight:
  1. The heavy lifting lives in two small compiled C99/C++17 shared libraries (`build/libhyq.dylib` or `.so` for gate-model quantum circuits, and `build/libqising.dylib` or `.so` for Ising/QUBO/D-Wave spin problems).
  2. The Python packages (`py/hyq` and `py/qising`) talk to those libraries using Python's built-in `ctypes` module — meaning **core `hyq` and `qising` require ZERO `pip install` packages**! Even a bare system `python3` runs `make test-py` out of the box.
  3. Extra Python packages (`numpy`, `scipy`, `matplotlib`, `jupyter`, `nbconvert`, `ffsim`, `qiskit`, `dwave-ocean-sdk`) are **100% optional add-ons** only needed when you want pretty plots, Jupyter notebooks, fermionic reference helpers, or live cloud QPU submission.
- **Quick-Jump Environment Table:** Direct anchor links to Chapter 1 (macOS), Chapter 2 (Linux CPU & NVIDIA CUDA), Chapter 3 (Windows WSL2 & native notes), Chapter 4 (HPC Cluster with NO `sudo`), and Chapter 5 (Troubleshooting FAQ, Verification Matrix & Optional Hosting Note).

#### Chapter 1 — macOS (Apple Silicon `arm64` M1/M2/M3/M4 + Intel `x86_64`) `[VERIFIED LIVE — macOS arm64]`
1. **Step 1: Xcode Command Line Tools (the C/C++ compiler & `make`):**
   - Run `xcode-select --install` (and verify with `clang --version` and `make --version`).
   - Explain gently: macOS ships `clang`, `clang++`, `make`, and `python3` via Apple's Command Line Tools, which is already enough to compile `hyq`!
2. **Step 2: Optional Homebrew packages (`python`, `cmake`, `libomp`):**
   - `brew install python@3.12 cmake libomp`
   - **OpenMP nuance explained plainly:** `Makefile` auto-probes whether `$(CXX) -fopenmp` compiles (`OMP := $(shell ...)`). Apple's stock `/usr/bin/clang++` turns off `-fopenmp`, so `Makefile` automatically falls back to clean single-threaded compilation with zero errors. Show the exact optional one-liner for users who want multi-core OpenMP on macOS via Homebrew LLVM (`brew install llvm` -> `CC=$(brew --prefix llvm)/bin/clang CXX=$(brew --prefix llvm)/bin/clang++ make all`) or Homebrew GCC (`CC=gcc-14 CXX=g++-14`).
3. **Step 3: Compiling `libhyq.dylib` and sibling `libqising.dylib`:**
   - `make all` -> produces `build/libhyq_core.a`, `build/libhyq_core.dylib`, and `build/libhyq.dylib`.
   - `make qising` -> produces `build/libqising.dylib` (explicitly note that `make all` builds `libhyq` only by design so the two sibling tracks stay decoupled!).
   - **`HYQ_CUDA=0` stub note:** Explain that Apple Silicon GPUs use Metal rather than NVIDIA CUDA, so `Makefile` automatically links the pure-C99 CPU stub (`sim/src/gpu_stub.c` and `ising/src/gpu_stub.c`). Calling `hyq.gpu_available()` returns `False` politely instead of crashing.
4. **Step 4: Creating a cozy Python `.venv` for notebooks & plots:**
   - Obey `_shared/fleet/CONTEXT.md` Rule 3: if the repository lives inside a synced folder (like Dropbox or iCloud), create the virtualenv **outside** the repo tree (`python3 -m venv ~/venvs/hyq && source ~/venvs/hyq/bin/activate`) so cloud sync never tries to upload 15,000 tiny `.pyc` files! (Also note `.venv/` is gitignored if placed locally on non-synced disk.)
   - Install optional tutorial stack: `pip install --upgrade pip && pip install numpy scipy matplotlib jupyterlab nbconvert` (plus optional `pip install ffsim qiskit`).
5. **Step 5: Common macOS Pitfalls & 1-Line Fixes:**
   - **Apple SIP & `DYLD_LIBRARY_PATH`:** macOS System Integrity Protection strips `DYLD_*` env vars when invoking `/usr/bin/python3`. Explain why `hyq` uses `HYQ_LIB=/abs/path/to/build/libhyq.dylib` (and auto-discovers `<repo>/build/libhyq.dylib`), completely sidestepping SIP!
   - **Gatekeeper quarantine on copied binaries:** `xattr -dr com.apple.quarantine build/*.dylib` (only if someone copied prebuilt `.dylib` files over AirDrop/browser instead of compiling locally).
   - **Command Line Tools SDK mismatch after a macOS update:** `sudo xcode-select --reset` or reinstalling CLT when `<math.h>` / `<stdlib.h>` headers go missing after an OS upgrade.

#### Chapter 2 — Linux (Ubuntu/Debian, Fedora/RHEL, Arch — CPU & NVIDIA CUDA) `[VERIFIED LIVE — Linux Ubuntu 22.04 x86_64 + CUDA 12.4 sm_86]`
1. **Step 1: System packages by distribution:**
   - **Ubuntu / Debian:** `sudo apt-get update && sudo apt-get install -y build-essential gcc g++ clang cmake libomp-dev python3 python3-venv python3-dev`
   - **Fedora / RHEL / Rocky:** `sudo dnf install -y gcc gcc-c++ clang make cmake libomp-devel python3 python3-devel`
   - **Arch Linux:** `sudo pacman -S --needed base-devel clang cmake openmp python`
   - **Important `CC` / `CXX` note from `laptop-01`:** Root `Makefile` defaults to `CC ?= clang` and `CXX ?= clang++`. On Linux machines that only have GCC installed (like fleet node `laptop-01` with `g++ 11.4.0`), pass `CC=gcc CXX=g++` (e.g., `CC=gcc CXX=g++ make -j$(nproc) all`) — both toolchains pass `-std=c99`/`-std=c++17 -pedantic -Wall -Wextra -Werror` cleanly!
2. **Step 2: Pure-CPU Linux build (`HYQ_CUDA=0`):**
   - `CC=gcc CXX=g++ make -j$(nproc) all HYQ_CUDA=0` -> `build/libhyq.so`
   - `CC=gcc CXX=g++ make -j$(nproc) qising USE_CUDA=0` -> `build/libqising.so`
3. **Step 3: NVIDIA CUDA FP64 GPU build (`HYQ_CUDA=auto|1`):**
   - Pre-flight probe: `nvidia-smi` (checks driver & GPU model/VRAM) and `nvcc --version` (or `/usr/local/cuda/bin/nvcc --version` — note that `Makefile` auto-detects `/usr/local/cuda/bin/nvcc` even when non-login SSH omits `/usr/local/cuda/bin` from `$PATH`, and embeds `-Wl,-rpath,$(CUDA_LIBDIR)` automatically!).
   - **`CUDA_ARCH` Compute Capability table (critical for non-Ampere cards!):** `Makefile` and `ising/Makefile` default to `CUDA_ARCH ?= -arch=sm_86` (verified on `laptop-01` `RTX 3050 Ti`). Provide an exact lookup table:
     - Volta (`V100`): `CUDA_ARCH=-arch=sm_70`
     - Turing (`RTX 20xx`, `T4`): `CUDA_ARCH=-arch=sm_75`
     - Ampere datacenter (`A100`): `CUDA_ARCH=-arch=sm_80`
     - Ampere consumer/workstation (`RTX 30xx`, `A40`, `RTX A6000`): `CUDA_ARCH=-arch=sm_86` *(default)*
     - Ada Lovelace (`RTX 40xx`, `L4`, `L40S`): `CUDA_ARCH=-arch=sm_89`
     - Hopper (`H100`, `H200`): `CUDA_ARCH=-arch=sm_90`
   - Exact build commands:
     - `CC=gcc CXX=g++ make -j$(nproc) all HYQ_CUDA=1 CUDA_ARCH=-arch=sm_86`
     - `CC=gcc CXX=g++ make -j$(nproc) qising USE_CUDA=1 CUDA_ARCH=-arch=sm_86` *(note: `ising` links `-lcusparse -lcublas -lcudart`; zero cuQuantum required!)*
   - Running Python & notebooks on GPU: `HYQ_USE_GPU=1 PYTHONPATH=py python3 examples/py_gpu_quickstart.py`, plus checking `hyq.gpu_info()` and the `128 MiB` VRAM reserve (`HYQ_E_MEMORY = -6` clean recovery).
4. **Step 4: Linux Troubleshooting (`libcudart.so`, GCC/`nvcc` pairing, ASan + CUDA):**
   - `error while loading shared libraries: libcudart.so.12`: set `LD_LIBRARY_PATH=/usr/local/cuda/lib64:$LD_LIBRARY_PATH` or pass `CUDA_LIBDIR=/usr/local/cuda/lib64` at build time so `-Wl,-rpath` bakes it in.
   - `nvcc fatal: unsupported GNU version! gcc versions later than 12/13 are not supported`: install `g++-12` and pass `NVCC="nvcc -ccbin g++-12"`.
   - AddressSanitizer + CUDA UVA shadow-gap collision (verified on `laptop-01`): `make test-asan` automatically links the CPU stub for full ASan+LSan, while device memory safety is audited via `make test-gpu-memcheck` (`compute-sanitizer --tool memcheck`); if running a custom ASan binary against a CUDA-linked `libhyq.so`, export `ASAN_OPTIONS=protect_shadow_gap=0:detect_leaks=0`.

#### Chapter 3 — Windows (WSL2 Recommended Primary Path + Honest Native Build Specs) `[BUILD-SPEC ONLY — UNTESTED ON REAL WINDOWS]`
- Open with an explicit, friendly honesty banner:
  > **Honesty Badge: `[BUILD-SPEC ONLY — UNTESTED ON REAL WINDOWS]`**
  > All continuous Polemos verification for `hyq` runs on macOS `arm64` and Linux `x86_64` (laptops and Slurm clusters). None of the fleet machines run native Windows, so we never invent fake Windows terminal outputs here. Instead, Path 3A gives you a real Ubuntu Linux environment inside Windows via WSL2 (the smooth, headache-free path), and Paths 3B–3C document exact C/ABI caveats if you specifically need a native `.dll`.
1. **Path 3A (Strongly Recommended Primary Path): Windows Subsystem for Linux (WSL2 + Ubuntu):**
   - In elevated PowerShell: `wsl --install -d Ubuntu-24.04` (reboot once if prompted).
   - **Crucial performance tip:** Clone the repository inside the WSL2 Linux home directory (`cd ~ && git clone ...`), **NOT** under `/mnt/c/Users/...` (cross-OS 9P filesystem mounts slow `make` and `git status` by `5–15x` and lose POSIX execute bits).
   - Follow **Chapter 2 (Linux)** verbatim!
   - **CUDA-on-WSL2 note:** Install the regular **NVIDIA GeForce / RTX Game Ready or Studio Driver on Windows**, and inside WSL2 Ubuntu install **only** `cuda-toolkit` (`nvcc`, `libcudart`, `libcublas`, `libcusparse`) — **never** install `cuda-drivers` or a Linux `.run` display driver inside WSL2, or it will overwrite Microsoft's `/usr/lib/wsl/lib/libcuda.so` stub!
   - Accessing the UX Portal & Jupyter from your Windows browser: `127.0.0.1:8765` inside WSL2 automatically forwards to `http://127.0.0.1:8765/` in Edge/Chrome/Firefox on Windows.
2. **Path 3B (`[BUILD-SPEC ONLY]`): Native Windows via MSYS2 / MinGW-w64 (`UCRT64`) Caveats (`Q7`):**
   - Document the exact source-verified mechanics in `Makefile`, `ising/Makefile`, `py/hyq/_abi.py:264`, and `py/qising/_abi.py:104` (tagging any compiler-version-specific behavior not directly readable from repository files inline with `[BUILD-SPEC ONLY]`):
     - `Makefile` checks `UNAME_S := $(shell uname -s)` (`Darwin` -> `dylib`, `else` -> `so`), passes `-fPIC` (`[BUILD-SPEC ONLY]` — some MinGW GCC versions emit a `-fPIC` warning that trips `-Werror` because PE-COFF x64 code is always position-independent), and `ising/Makefile` passes ELF-only `-Wl,-soname,libqising.so -Wl,--version-script=src/qising.map`.
     - `py/hyq/_abi.py:264` and `py/qising/_abi.py:104` auto-search `build/libhyq.{dylib,so}` and `build/libqising.{dylib,so}` only, so native `.dll` loading requires setting `HYQ_LIB` and `QISING_LIB` to the full `.dll` paths (`set HYQ_LIB=C:\...\build\libhyq.dll`).
     - **Python `3.8+` `ctypes.CDLL` Windows DLL-Search Rule (`Q7`, `[BUILD-SPEC ONLY]`):** Since Python `3.8`, `ctypes.CDLL(full_path)` on Windows searches the target `.dll`'s own folder, `System32`, and directories explicitly registered via `os.add_dll_directory(...)` — and **does NOT search `PATH`**! Document the two zero-`py/`-edit remedies:
       1. Copy the MinGW-w64 UCRT64 runtime DLLs (`libgomp-1.dll`, `libwinpthread-1.dll`, `libstdc++-6.dll`, `libgcc_s_seh-1.dll`) and `cudart64_*.dll` (if CUDA-linked) into the same folder as `libhyq.dll` / `libqising.dll`; **or**
       2. Call `os.add_dll_directory(r"C:\msys64\ucrt64\bin")` at the top of your Python script **before** `import hyq` or `import qising`.
     - **LP64 vs LLP64 ABI check (source-verified):** All public headers in `include/hyq/*.h` and `include/qising/*.h` contain **zero** bare `long` or `unsigned long` fields (and `py/` uses zero `ctypes.c_long`), relying strictly on fixed-width C99 types (`int32_t`, `uint32_t`, `uint64_t`, `size_t`, `double`, pointers), so 64-bit LLP64 struct layouts match the 30 LP64 `sizeof` assertions in `py/hyq/_abi.py` when 64-bit Python is paired with a 64-bit UCRT64 toolchain.
3. **Path 3C (`[BUILD-SPEC ONLY]`): Native MSVC (`cl.exe`) + `CMakeLists.txt` Caveats:**
   - Document honestly why `cl.exe` will reject the current `CMakeLists.txt` without WSL2 or `clang-cl` adjustments: `CMakeLists.txt:16` passes GCC/Clang flags `add_compile_options(-Wall -Wextra -Werror -pedantic)`, links POSIX `m` (`target_link_libraries(... PUBLIC m)`), and `ising/CMakeLists.txt:49` uses GNU ld `--version-script`. Conclude clearly: *"Use WSL2 (Path 3A) unless you are actively porting a Windows C++ host application."*

#### Chapter 4 — Unix HPC Cluster with NO `sudo` Access `[VERIFIED LIVE — DelftBlue Slurm]` / `[FLEET SPEC — Leiden ALICE]`
1. **Hard Fleet Law Callout (Top of Chapter 4):**
   - **NEVER run builds, tests, or Slurm jobs on SURF `snellius`** (SBUs belong to an unrelated allocation; `_tools/dispatch.py` and `_tools/hyq_doctor.py` enforce this boundary via exact `"snellius"` substring check `H13`).
2. **Step 1: Loading cluster compiler, Python & CUDA modules (zero root required):**
   - Explain `module avail` / `module load` for newcomers who have never used Environment Modules or Lmod.
   - Real verified **TU Delft DelftBlue (`login01.delftblue.tudelft.net`)** module stack (`_shared/fleet/delftblue.md`):
     ```sh
     module load 2024r1 gcc cmake openblas python
     # On GPU partitions, also load the cluster's CUDA toolkit module, e.g.:
     # module load cuda
     ```
   - Real **Leiden ALICE (`alice3` / `alice4`)** module pattern (`_shared/fleet/alice.md`): load `GCC`, `CMake`, `OpenBLAS`, and Python `>= 3.11`.
3. **Step 2: Prefix-free build in `$HOME` or `$SCRATCH`:**
   - Because `hyq` and `qising` compile self-contained shared libraries directly into `./build/` with zero system-wide `make install` step, you need **zero `sudo` rights**:
     ```sh
     CC=gcc CXX=g++ make -j8 all
     CC=gcc CXX=g++ make -j8 qising
     ```
4. **Step 3: Non-root Python environments (`venv` in `$SCRATCH` + offline air-gapped wheelhouse):**
   - **Standard login node with HTTPS:**
     ```sh
     python3 -m venv /scratch/$USER/venvs/hyq-hpc
     /scratch/$USER/venvs/hyq-hpc/bin/pip install --upgrade pip
     /scratch/$USER/venvs/hyq-hpc/bin/pip install numpy scipy matplotlib jupyter nbconvert
     ```
     *(Explain briefly why a clean `.venv` in `/scratch/$USER/venvs/` is safer than `pip install --user`, which often collides across upgraded cluster `python` modules! Also show `PYTHONUSERBASE=/scratch/$USER/pyuser pip install --user ...` as a fallback when `ensurepip`/`python3-venv` is stripped on a minimal cluster image.)*
   - **Air-gapped compute/login nodes (zero internet on cluster):**
     - On laptop: `pip download --only-binary=:all: --platform manylinux2014_x86_64 --python-version 3.11 -d ./wheelhouse numpy scipy matplotlib`
     - Copy `./wheelhouse` via `scp` / `rsync` to `/scratch/$USER/wheelhouse`, then install offline:
       `/scratch/$USER/venvs/hyq-hpc/bin/pip install --no-index --find-links=/scratch/$USER/wheelhouse numpy scipy matplotlib`
5. **Step 4: Environment Variable Reference Card (exact table, `H11`):**
   - `PYTHONPATH`: `<repo>/py` (lets Python `import hyq` and `import qising` without `pip install -e`).
   - `HYQ_LIB`: `/abs/path/to/repo/build/libhyq.so` (or `.dylib` / `.dll`).
   - `QISING_LIB`: `/abs/path/to/repo/build/libqising.so` (or `.dylib` / `.dll`).
   - `HYQ_USE_GPU`: `0` (CPU default) or `1` (per-script / notebook convention in `examples/` and tutorials requesting CUDA GPU execution; note per `H11` that `py/hyq/` itself does not read `HYQ_USE_GPU`).
   - `OMP_NUM_THREADS`: match Slurm `--cpus-per-task` (e.g., `24` on DelftBlue, `16` on ALICE) + `OMP_PROC_BIND=close`.
   - `LD_LIBRARY_PATH`: include `$CUDA_HOME/lib64` if `module load cuda` does not set rpath automatically.
6. **Step 5: Verified Slurm `sbatch` Templates (DelftBlue & ALICE):**
   - **Template A — TU Delft DelftBlue (`delftblue` verified constraint!):**
     ```sh
     #!/bin/bash
     #SBATCH --job-name=hyq-verify
     #SBATCH --partition=compute
     #SBATCH --nodes=1
     #SBATCH --ntasks=1
     #SBATCH --cpus-per-task=24
     #SBATCH --mem-per-cpu=3900M   # CRITICAL on DelftBlue: Slurm enforces <= 3996 MB/CPU (4G is rejected!)
     #SBATCH --time=00:30:00
     #SBATCH --output=/scratch/%u/hyq_runs/slurm-%j.out

     set -euo pipefail
     module load 2024r1 gcc cmake openblas python
     export OMP_NUM_THREADS=${SLURM_CPUS_PER_TASK}
     export OMP_PROC_BIND=close
     export PYTHONPATH="$PWD/py"
     export HYQ_LIB="$PWD/build/libhyq.so"
     export QISING_LIB="$PWD/build/libqising.so"

     /scratch/$USER/venvs/hyq-db/bin/python _tools/hyq_doctor.py --skip-gpu
     make test && make test-py && make test-qising-py
     ```
   - **Template B — Leiden ALICE (`alice3` / `alice4`):** `--partition=cpu-short` (`12Q` smoke) or `--partition=cpu-medium` (`14Q` PTM sweeps), `--cpus-per-task=16`, `OMP_NUM_THREADS=16`, `OMP_PROC_BIND=close`, logs in `/data1/$USER/hyq_runs` (keeping raw Slurm logs out of git!).
   - **SSH Tunnel Tip for Viewing the UX Portal from an HPC Login/Interactive Node:** `ssh -L 8765:127.0.0.1:8765 <cluster-alias>`, then run `make docs-serve` remotely (`127.0.0.1:8765` only!) and open `http://127.0.0.1:8765/` on your local laptop browser safely without exposing open ports on a shared login node!

#### Chapter 5 — Troubleshooting FAQ ("10 Most Common 'Oh No!' Moments"), Verification Matrix & Opt-In GitHub Pages Snippet

`INSTALL.md` closes with two high-utility reference tables plus an opt-in static-hosting warning box (`Q1`):

**Table 2.1 — The 10 Most Common "Oh No!" Moments and Their Cozy 1-Line Fix:**

| # | Symptom / Error Message | Why It Happened | Cozy 1-Line Fix |
|---|---|---|---|
| 1 | `ModuleNotFoundError: No module named 'hyq'` (or `'qising'`) | Python does not know to look inside `./py` yet. | Prefix your command with `PYTHONPATH=py` (or `export PYTHONPATH="$PWD/py"`). |
| 2 | `OSError / ImportError: cannot locate libhyq.{dylib,so}` | The C/C++ shared library hasn't been compiled yet (or lives in a custom path). | Run `make all` from repo root (and export `HYQ_LIB="$PWD/build/libhyq.so"` if running outside repo root). |
| 3 | `OSError / ImportError: cannot locate libqising.{dylib,so}` | `make all` intentionally builds only `libhyq`; sibling `qising` has its own target. | Run `make qising` from repo root (`build/libqising.{dylib,so}`). |
| 4 | `make: clang: No such file or directory` on Linux / HPC | `Makefile` defaults `CC ?= clang`, and many Linux servers install `gcc`/`g++` only. | Run `CC=gcc CXX=g++ make -j$(nproc) all && CC=gcc CXX=g++ make -j$(nproc) qising`. |
| 5 | `clang: error: unsupported option '-fopenmp'` on macOS | Someone forced `-fopenmp` onto Apple's stock `/usr/bin/clang++`. | Let `Makefile` auto-probe `OMP`, or use Homebrew LLVM: `CC=$(brew --prefix llvm)/bin/clang CXX=$(brew --prefix llvm)/bin/clang++ make all`. |
| 6 | `CUDA error: no kernel image is available for execution on the device` | `CUDA_ARCH` defaulted to `-arch=sm_86`, which does not match an older (`sm_75`) or newer (`sm_89`) GPU. | Rebuild with your card's arch: `make clean && make all HYQ_CUDA=1 CUDA_ARCH=-arch=sm_89`. |
| 7 | `error while loading shared libraries: libcudart.so.12` | CUDA runtime library path was not found by the dynamic linker. | `export LD_LIBRARY_PATH=/usr/local/cuda/lib64:${LD_LIBRARY_PATH:-}` (or rebuild passing `CUDA_LIBDIR=/usr/local/cuda/lib64`). |
| 8 | `sbatch: error: Memory specification can not be satisfied` on DelftBlue | Requested `--mem-per-cpu=4G`, exceeding DelftBlue's `3996 MB/CPU` ceiling. | Change `--mem-per-cpu=4G` to `--mem-per-cpu=3900M`. |
| 9 | `HyqError: HYQ_E_UNSUPPORTED (-2)` when calling `GpuNoiselessSim` | Current build linked the CPU stub (`HYQ_CUDA=0`, e.g., on macOS) or no GPU is visible. | Guard with `sim = hyq.GpuNoiselessSim() if hyq.gpu_available() else hyq.NoiselessSim()`. |
| 10 | `OSError: [Errno 98] Address already in use` on `make docs-serve` | Another local tab or server is already using port `8765`. | `hyq_portal.py serve` auto-falls back to the next free port, or pass `--port 8800`. |

**Table 2.2 — Post-Install Verification Matrix:**

| Command | Requires | Expected Runtime (CPU) | What It Proves |
|---|---|---|---|
| `python3 _tools/hyq_doctor.py` | Python stdlib (`>= 3.9`) | `< 2 s` | Toolchain, `libhyq` (`LIB_ABI == 3`) 2Q Bell sanity, isolated `libqising` (`QISING_ABI = 1`), `hardware_configs/`, optional deps & GPU status |
| `make test` | C99/C++17 compiler + Python stdlib | `< 10 s` | `libhyq` compile, all 18 headers clean under `-std=c99` & `-std=c++17`, `test_core` + UBSan, `ctypes` parity, `check_boundaries.py` |
| `make test-py` | Built `libhyq` + Python stdlib | `< 8 s` | All core Python bindings, borrow-counted handles, wrappers, optimizers, and algorithms |
| `make qising && make test-qising-py` | C99/C++17 compiler + Python stdlib | `< 8 s` | Sibling `libqising` (`QISING_ABI = 1`, `43/43` `qising_*` exports) + `py/qising` with zero `hyq` coupling |
| `make docs-check && make docs-build` | Python stdlib (`>= 3.9`) | `< 10 s` | `check-icm` + every manual/wiki/glossary link resolves, every `manual/` notebook has `0` errors, offline portal generated in `build/portal/` |
| `make test-gpu && make test-qising-cuda` | *(Optional)* Linux NVIDIA CUDA host | `< 25 s` | Live FP64 CUDA `hyq` engines (`SV`, `PTM`, `SUPEROP_2N`, `TRAJ`) and stream-isolated `qising` (`CUDA_BSB`, `CUDA_DSB`, `CUDA_PT`) |

**Opt-In GitHub Pages Workflow Snippet & Private-Repository Exposure Warning (`Q1`):**
- `hyq` deliberately ships **no** `.github/workflows/pages.yml` file in the repository because `origin` (`onurdanaci/hyq`) is a **private** repository, and on non-Enterprise GitHub accounts a GitHub Pages deployment from a private repository publishes the generated site to the **public internet**.
- Provide the ~25-line Actions workflow (`python3 -I _tools/hyq_portal.py build --out build/portal --reproducible` -> `actions/upload-pages-artifact` -> `actions/deploy-pages`) purely as an opt-in fenced YAML snippet in `INSTALL.md` Ch. 5 wrapped inside an explicit `> [!WARNING]` callout stating that users must add it only after consciously deciding to publish the portal publicly (or running on GitHub Enterprise Cloud with private Pages enabled).

---

## 3. ICM Folder-by-Folder Manual Architecture (`manual/`)

### 3.1 ICM Form, Stub Scaffolding (`Q6`) & Structural Invariants

Following `.agents/skills/icm-architect/SKILL.md`, `manual/` is structured as an **ICM Sequence + Knowledge Bundle** directly under the workspace root:

```text
manual/
├── CONTEXT.md                                  # Folder contract, voice rules, link-depth rules, token budget (<8k)
├── TOC.md                                      # GitHub-native clickable Master Table of Contents & Skill Ladder
├── _index.md                                   # Auto-generated via `python3 -I _tools/index.py manual` (never hand-edited!)
├── 00_install_and_doctor/
│   ├── CONTEXT.md
│   ├── lesson.md
│   └── lesson.ipynb
├── 01_qubits_gates_and_first_circuit/
│   ├── CONTEXT.md
│   ├── lesson.md
│   └── lesson.ipynb
├── 02_compiling_and_hardware_configs/
│   ├── CONTEXT.md
│   ├── lesson.md
│   └── lesson.ipynb
├── 03_noiseless_vs_noisy_simulators/
│   ├── CONTEXT.md
│   ├── lesson.md
│   └── lesson.ipynb
├── 04_error_mitigation_and_inspection/
│   ├── CONTEXT.md
│   ├── lesson.md
│   └── lesson.ipynb
├── 05_optimizers_and_config_files/
│   ├── CONTEXT.md
│   ├── lesson.md
│   └── lesson.ipynb
├── 06_your_first_algorithms/
│   ├── CONTEXT.md
│   ├── lesson.md
│   └── lesson.ipynb
├── 07_advanced_dqe_cutting_and_cloud/
│   ├── CONTEXT.md
│   ├── lesson.md
│   └── lesson.ipynb
└── 08_sibling_ising_qubo_dwave/
    ├── CONTEXT.md
    ├── lesson.md
    └── lesson.ipynb
```

**Why every ICM invariant holds cleanly:**
- **Invariant #1 (One folder, one job) & #3 (Numbering encodes order):** Folders `00_` through `08_` form an unmistakable 9-rung learning ladder. Each folder teaches one coherent conceptual layer in both Markdown (`lesson.md`, readable anywhere including `cat` or GitHub mobile) and a live-executed Jupyter notebook (`lesson.ipynb`, with embedded outputs and visually inspected `matplotlib` PNGs).
- **Invariant #4 (Every working folder has a `CONTEXT.md`) & #7 (`< 8,000` tokens per step):** Each `manual/0X_*/CONTEXT.md` is `~35` lines naming exact reference paths, target symbols, runtime ceiling (`< 10 s`), check command (`python3 -I _tools/hyq_portal.py check --strict`), and a strict `Do NOT load` line (forbidding loading all 9 manuals or C++ implementation files at once).
- **Invariant #8 (Plain text, linkable, queryable) & #9 (Generated `_index.md`):** Every `.md` file starts with YAML frontmatter (`title`, `description`, `type: manual-lesson`, `level`, `est_read_minutes`, `est_run_seconds`, `status: stub | verified`, `tags`) so `python3 -I _tools/index.py manual` builds `manual/_index.md` automatically and `_tools/links.py --graph` weaves `manual/` directly into the workspace knowledge graph.
- **Wave 1 -> Wave 2 Stub-to-Verified Lifecycle (`Q6`):** In `r028b` (Wave 1), each `manual/0X_*/` folder is scaffolded with minimal valid `status: stub` `CONTEXT.md` and `lesson.md` files plus a 0-cell `nbformat: 4` `lesson.ipynb` so `manual/TOC.md` has 100% live links passing `_tools/links.py` immediately. At `r028b` `04_aufhebung`, file ownership of `manual/00_*`..`04_*` transfers explicitly to `r028c` writers `W0`..`W4`, and ownership of `manual/05_*`..`08_*` transfers explicitly to `r028d` writers `W5`..`W8`, who replace every stub with `status: verified` lessons and fully executed notebooks enforced by `hyq_portal.py check --strict --require-manuals` at `r028d` close.

### 3.2 `manual/CONTEXT.md` & `manual/TOC.md` Master Table of Contents Spec

1. **`manual/CONTEXT.md`:**
   - States the single job of `manual/`: *bridge total newcomers and LLM agents from terminal check (`00`) to advanced gate-model (`07`) and Ising/QUBO (`08`) workflows while linking forward into `glossary/`, `wiki/01`–`15`, and `wiki/jupyter_tutorials/` `4.1`–`4.17`.*
   - Enforces the **Relative Link Depth Rule** so parallel writers never write broken `../` hops:
     - Inside `manual/TOC.md` (depth `1` below root): link to manual lessons as `00_install_and_doctor/lesson.md`, root files as `../INSTALL.md`, glossary as `../glossary/<card>.md`, wiki as `../wiki/<chapter>.md`, tutorials as `../wiki/jupyter_tutorials/<file>.ipynb`, examples as `../examples/<file>`, hardware configs as `../hardware_configs/<record>/CONTEXT.md`.
     - Inside `manual/0X_<slug>/lesson.md` and `CONTEXT.md` (depth `2` below root): link to sibling manuals as `../0Y_<slug>/lesson.md`, Master TOC as `../TOC.md`, root files as `../../INSTALL.md`, glossary as `../../glossary/<card>.md`, wiki as `../../wiki/<chapter>.md`, tutorials as `../../wiki/jupyter_tutorials/<file>.ipynb`, examples as `../../examples/<file>`, hardware configs as `../../hardware_configs/<record>/hardware.json`.

2. **`manual/TOC.md` (GitHub-Native Master Table of Contents):**
   - Renders 100% natively on GitHub.com without running `make docs-build`.
   - Contains five sections:
     1. **"Pick Your Cozy Trail" Quick-Start Matrix** (`Brand-New / High School`: `00 -> 01 -> 02 -> 03`; `Undergrad Course Companion`: `00 -> 01..06` paired with `wiki/01..07`; `Quantum Algorithms Researcher`: `00 -> 04 -> 05 -> 06 -> 07` + `4.1..4.17`; `Combinatorial Optimization / D-Wave User`: `00 -> 08` + `wiki/12` + `4.13..4.14`; `Autonomous LLM Agent`: `AGENTS.md -> manual/00 -> glossary/python-api.md`).
     2. **Visual Mermaid Learning-Path Flowchart** (`flowchart TD` with quoted labels, connecting `INSTALL.md` -> `00`..`07` + sibling branch `00 -> 08`, feeding into `Glossary`, `Wiki 01–15`, and `Tutorials 4.1–4.17`).
     3. **Table A — The 9 Manual Lessons (`00`–`08`)** with clickable links to both `lesson.md` and `lesson.ipynb`, Difficulty Badge (`Level 0`–`Level 3`), Est. Reading Time, Est. Notebook CPU Runtime (`< 10 s` each; total `< 60 s` for all 9 combined!), and Key Superpower Unlocked.
     4. **Table B — Direct Click-to-Jump Index to All 11 ICM Glossary Cards (`../glossary/*.md`) & All 15 Undergraduate Wiki Chapters (`../wiki/01-*.md` .. `15-*.md`)**, grouped by topic so `manual/TOC.md` serves as the single unified sitemap of the entire repository.
     5. **Table C — Direct Click-to-Jump Index to All 17 Verified Research Tutorials (`4.1`–`4.17` in `../wiki/jupyter_tutorials/01_*.ipynb` .. `17_*.ipynb`) & Runnable `../examples/*.py` Scripts**, showing qubit/spin count and which manual lesson prepares you for each tutorial.

### 3.3 Standardized Navigation Bar & `"Go Deeper" Portal Jump Box` Template

Every `manual/0X_<slug>/lesson.md` (and the top/bottom Markdown cells of `manual/0X_<slug>/lesson.ipynb`) MUST include this exact top/bottom navigation frame so a human clicking on GitHub or inside `hyq_portal.py` is never more than **1 click** away from the rest of the ecosystem:

```markdown
---
title: "Manual 01: Qubits, Gates & Your Very First Quantum Circuit"
description: "From park light switches and spinning coins to superposition, Bell entanglement, hyq.Circuit, and hyq.draw"
type: manual-lesson
level: 0
est_read_minutes: 12
est_run_seconds: 2
status: verified
tags: [level-0, beginner, circuit, gates, bell-pair, draw]
---

[<- Prev: 00 Install & Doctor](../00_install_and_doctor/lesson.md) · [Master TOC](../TOC.md) · [Install Guide](../../INSTALL.md) · [Open Notebook](lesson.ipynb) · [Next: 02 Compiling & Hardware Configs ->](../02_compiling_and_hardware_configs/lesson.md)

# Manual 01 — Qubits, Gates & Your Very First Quantum Circuit (`Level 0` · ~12 min read · ~2 s CPU run)

> **For LLM Agents Reading This**
> - **Context & Token Budget:** `level: 0` · `est_tokens: ~2100` · `track: hyq (HYQ_ABI=3)`
> - **Verified Entry Symbols:** `hyq.Circuit`, `hyq.Observable`, `hyq.NoiselessSim`, `hyq.param`, `hyq.draw`, `hyq.draw_text`, `hyq.draw_svg`
> - **Hard Invariants:** Close `NoiselessSim` via `with ExitStack()` · check `hyq.report.FLAG_NAMES` & `cost` · assert `"qising" not in sys.modules`.

... (Lesson Body: Analogy -> "Wait — why does this word exist?" -> 1 Gentle Equation -> Live 1Q-4Q Code & Plot -> "Try breaking it on purpose!" -> ExitStack & Honesty Check) ...

## You Just Leveled Up!
- ...

## Go Deeper — Portal Jump Box
| Where to next? | Exact Verified Path | Why click this? |
|---|---|---|
| **Symbol Reference (Glossary)** | [ABI Types & 18 Gates](../../glossary/abi-types.md) · [Python API](../../glossary/python-api.md) | Every gate enum (`HYQ_H`..`HYQ_PAULI_ROT`) and `Circuit` method |
| **Concept Chapter (Wiki)** | [Ch. 01 — Architecture & ABI](../../wiki/01-architecture-and-abi.md) | How `hyq_circuit` and affine symbolic angles work in C99 |
| **Research Notebook (Tutorial)** | [Tutorial 4.9 — Shadows, Hadamard & Ansatz Library](../../wiki/jupyter_tutorials/09_shadows_hadamard_ansatz_library.ipynb) | Ready-made multi-qubit circuit builders (`hea`, `ry_cz`, `np_fabric`) |
| **Runnable Script (Examples)** | [examples/py_quickstart.py](../../examples/py_quickstart.py) | Minimal 41-line script you can run straight from your terminal |

[<- Prev: 00 Install & Doctor](../00_install_and_doctor/lesson.md) · [Master TOC](../TOC.md) · [Next: 02 Compiling & Hardware Configs ->](../02_compiling_and_hardware_configs/lesson.md)
```

---

### 3.4 Complete Lesson-by-Lesson Specifications (`00` through `08`)

Every notebook `00`–`08` uses `matplotlib` (with headless-safe inline rendering in Jupyter) to emit at least one crisp, warm, high-contrast plot (`dpi=140`, clear axis labels, title, legend, zero clipped text, visually inspected before `check.md` passes) and completes end-to-end in **`< 10 s` on 1–4 CPU cores** (`HYQ_USE_GPU=0`).

---

#### Folder `00` — `manual/00_install_and_doctor/`
1. **Job, Level & Time:**
   - **One-sentence job:** Orient total newcomers to what `hyq` is, run `_tools/hyq_doctor.py` to confirm a healthy machine, and execute a 2-line Python handshake against `libhyq`.
   - **Difficulty & Time:** `Level 0 (Zero Prerequisites)` · `~8 min` read · `~2 s` CPU notebook runtime.
2. **Analogy & Intuition Arc:**
   - **Opening:** *"Right after the Big Bang, the universe was a hot soup of particles obeying quantum rules. Today, when we want to test a quantum algorithm before sending it to a real cryogenic chip cooled colder than outer space, we need a trustworthy cockpit on our own laptop."*
   - **Analogy:** Compare `hyq` to an espresso machine with a solid brass boiler (`libhyq` in C99/C++17) and friendly front buttons (`py/hyq` in Python `ctypes`), and `_tools/hyq_doctor.py` to a pre-flight checklist before takeoff.
   - **Sidebars:** `"Wait — why does 'ABI' (`HYQ_ABI = 3`) exist?"` (a frozen plug shape so Python and C always agree on every byte) and `"Wait — what does 'stdlib-only' mean?"`.
   - **Gentle Equation:** Born probability sanity rule $P(00) + P(01) + P(10) + P(11) = 1$ — probabilities of all possible measurement outcomes always add up to `100%`.
   - **"Try breaking it on purpose!":** Call `sim.close()` and then try `sim.eval_counts(c, shots=16)` inside `try / except ValueError as err:` — see `ValueError: hyq_sim_noiseless_new is closed` instead of a C segmentation fault!
3. **Runnable Demo & Required Plot (`1Q–2Q`, `< 2 s`):**
   - Run `_tools/hyq_doctor.py --json --skip-gpu` via `subprocess.run`, parse the JSON report, print a friendly pass summary table, and run a 2-line `hyq._abi.LIB_ABI == 3` (`H8`) + `hyq.HYQ_ABI == 3` + `2Q` `Circuit(2, 0).h(0).cx(0, 1)` check (+ `hyq.gpu_info()` status note).
   - **Required Plot:** Horizontal health-dashboard bar chart of the `hyq_doctor.py` check durations (`duration_ms`) colored by status (`pass` emerald, `skip`/`warn` warm amber) alongside a 2-bar `00` vs `11` (`50% / 50%`) handshake histogram.
4. **`ExitStack` & Honesty Check:**
   - `with ExitStack() as stack: sim = stack.enter_context(hyq.NoiselessSim(seed=7))` -> after `with`, assert `sim.closed is True` and `"qising" not in sys.modules`.
   - Decode `flags` from `sim.eval_counts(c, shots=512)` using `hyq.report.FLAG_NAMES` -> prints `['NOISELESS']` (`qpu_equivalent=True` because real bitstrings were sampled, not exact state shortcuts!) and `Cost(circuits=1, shots=512, two_qubit_gates=1, seconds=...)`.
5. **Nav & Verified `"Go Deeper"` Jump Box Targets:**
   - Prev: `../../INSTALL.md` (`INSTALL.md`) · Master TOC: `../TOC.md` · Next: `../01_qubits_gates_and_first_circuit/lesson.md`
   - Glossary: `../../glossary/abi-types.md`, `../../glossary/python-api.md`
   - Wiki: `../../wiki/01-architecture-and-abi.md`, `../../wiki/07-honesty-and-reproducibility.md`
   - Tutorials: `../../wiki/jupyter_tutorials/10_cpu_vs_gpu_fair_benchmark.ipynb`
   - Examples: `../../examples/py_quickstart.py`, `../../examples/py_gpu_quickstart.py`

---

#### Folder `01` — `manual/01_qubits_gates_and_first_circuit/`
1. **Job, Level & Time:**
   - **One-sentence job:** Build physical intuition for superposition, phase, and entanglement, construct parameterized circuits with `hyq.Circuit`, draw them as text and SVG with `hyq.draw`, and measure a quantum coin flip and a 2-qubit Bell pair.
   - **Difficulty & Time:** `Level 0 (High-School Friendly)` · `~12 min` read · `~2 s` CPU notebook runtime.
2. **Analogy & Intuition Arc:**
   - **Opening:** Wall light switch (`0` or `1`) vs dimmer switch (classical probability) vs a spinning coin with an arrow painted on it (amplitude **and** minus-sign phase, which lets two paths cancel out like noise-canceling headphones!).
   - **Sidebars:** `"Wait — why is the H gate called 'Hadamard'?"`, `"Wait — what does 'CX' (Controlled-NOT) do?"` (*"if wire 0 is `1`, flip wire 1 — instant quantum teamwork"*), and `"Wait — what is `hyq.param(0)`?"` (a symbolic knob $\theta_0$ we can turn without rebuilding the circuit).
   - **Gentle Equation:** $|\Phi^+\rangle = \frac{1}{\sqrt{2}}\bigl(|00\rangle + |11\rangle\bigr)$, explaining why $|1/\sqrt{2}|^2 = 1/2$ gives `50%` $|00\rangle$ and `50%` $|11\rangle$, and `0%` $|01\rangle$ or $|10\rangle$.
   - **"Try breaking it on purpose!":** Build a 1-parameter circuit `Circuit(1, 1).ry(0, hyq.param(0))` and call `sim.eval_averages(c, [obs], theta=[1.0, 2.0])` (too many knob values!) or `theta=[float("nan")]` — catch `ValueError` / `hyq.HyqError` (`HYQ_E_ARG`, Trap `#48` non-finite angle guard).
3. **Runnable Demo & Required Plot (`1Q–2Q`, `< 2 s`):**
   - Demo A: `1Q` interference `H -> H` returning deterministically to `|0>` (noise-canceling wave cancellation!), then sweeping `RY(theta[0])` across `25` angles $\theta \in [0, 2\pi]$ to watch $\langle Z_0 \rangle = \cos(\theta)$.
   - Demo B: `2Q` Bell pair `Circuit(2, 0).h(0).cx(0, 1)`, rendered via `c.draw("text")` and `c.draw("svg")`, measuring both `<Z_0 Z_1> = +1.0`, `<X_0 X_1> = +1.0`, and `1024`-shot bitstring counts.
   - **Required Plot:** 2-panel `matplotlib` figure: Panel (a) smooth $\langle Z_0 \rangle = \cos\theta$ curve vs `256`-shot sampled dots with error bars; Panel (b) `2Q` Bell pair 4-bar histogram (`00`, `01`, `10`, `11`) showing `0` counts on `01` and `10`.
4. **`ExitStack` & Honesty Check:**
   - `ExitStack` closes `NoiselessSim`; assert `sim.closed is True` and `"qising" not in sys.modules`.
   - Compare flags on `shots=0` (`['EXACT', 'NOISELESS']`, `qpu_equivalent=False`) vs `shots=1024` (`['NOISELESS']`, `qpu_equivalent=True`) and print `Cost`.
5. **Nav & Verified `"Go Deeper"` Jump Box Targets:**
   - Prev: `../00_install_and_doctor/lesson.md` · Master TOC: `../TOC.md` · Next: `../02_compiling_and_hardware_configs/lesson.md`
   - Glossary: `../../glossary/abi-types.md`, `../../glossary/python-api.md`
   - Wiki: `../../wiki/01-architecture-and-abi.md`, `../../wiki/09-shadows-hadamard-ansatz-library.md`
   - Tutorials: `../../wiki/jupyter_tutorials/09_shadows_hadamard_ansatz_library.ipynb`
   - Examples: `../../examples/py_quickstart.py`

---

#### Folder `02` — `manual/02_compiling_and_hardware_configs/`
1. **Job, Level & Time:**
   - **One-sentence job:** Discover why physical superconducting chips only connect neighbor wires and speak a tiny native gate alphabet, tour `hardware_configs/`, compile a `3Q` GHZ circuit onto real `ibmq-ourense-2019-09-29` and `synthetic-heron-14q` topologies with `Compiler`, export OpenQASM 3, and inspect noisy-gate caches with `CalBundle`.
   - **Difficulty & Time:** `Level 1 (Foundations)` · `~14 min` read · `~3 s` CPU notebook runtime.
2. **Analogy & Intuition Arc:**
   - **Opening:** Passing a note in class when desks are bolted down in a `T`-shape (`ibmq_ourense`, 5 physical qubits where wire `0` talks only to wire `1`, and wire `1` is the busy crossroads talking to `0, 2, 3`!): if student `0` wants to whisper directly to student `4`, students in the middle must swap seats (`SWAP` routing) first.
   - **Sidebars:** `"Wait — what is the difference between 'logical qubits' and 'physical qubits'?"`, `"Wait — what are T1 and T2 times?"` (how quickly an excited qubit falls asleep `$T_1$` vs loses its rhythm `$T_2 \le 2 T_1$`), and `"Wait — what is OpenQASM 3?"` (universal sheet music for quantum hardware).
   - **Gentle Equation:** Complete-positivity physicality bound $T_2 \le 2\,T_1$, explaining why real calibration snapshots sometimes need `HYQ_CP_CLIP_AER` when daily experimental fits drift slightly past $2 T_1$.
   - **"Try breaking it on purpose!":** Try compiling a `6Q` circuit onto 5-qubit `ibmq-ourense-2019-09-29` (`nqubits = 5`) or calling `comp.to_qasm3(param_circ)` without binding `theta` — catch `hyq.HyqError` / `ValueError` cleanly and read `comp.error()`.
3. **Runnable Demo & Required Plot (`3Q` GHZ on `5Q` Ourense & `14Q` Heron, `< 3 s`):**
   - Load `hardware_configs/ibmq-ourense-2019-09-29/hardware.json` (`5Q` T-graph) and `hardware_configs/synthetic-heron-14q/hardware.json` (`14Q` `CZ, SX, RZ`).
   - Compile a `3Q` circuit requesting a non-adjacent `CX(0, 2)` via `comp.compile_snapshot(c, theta=[0.5], include_qasm3=True)`: inspect `snap.layout`, before/after `snap.draw("text")`, native 2Q gate count, and `comp.to_qasm3(...)`.
   - Open `hyq.CalBundle.from_file("hardware_configs/ibmq-ourense-2019-09-29", cp_policy=hyq._abi.HYQ_CP_CLIP_AER)` and inspect `cp_clipped_count` and a pre-fused `4x4` 1Q PTM.
   - **Required Plot:** 2-panel `matplotlib` figure: Panel (a) `5Q` `ibmq-ourense-2019-09-29` coupling-map node-link diagram colored by per-qubit $T_1$ ($\mu\text{s}$) and edge thickness by 2Q gate error; Panel (b) logical vs compiled gate-count breakdown (`1Q` vs `2Q` ops before and after routing onto Ourense vs Heron).
4. **`ExitStack` & Honesty Check:**
   - `ExitStack` enters `CalBundle`, `Compiler(ourense)`, `Compiler(heron)`, and `NoiselessSim` (verifying compiled QASM/snapshot fidelity matches logical `<Z_0 Z_2>`!); asserts every handle `.closed is True` (highlighting Trap `#38` borrow counting on `CalBundle.hardware`) and `"qising" not in sys.modules`.
5. **Nav & Verified `"Go Deeper"` Jump Box Targets:**
   - Prev: `../01_qubits_gates_and_first_circuit/lesson.md` · Master TOC: `../TOC.md` · Next: `../03_noiseless_vs_noisy_simulators/lesson.md`
   - Glossary: `../../glossary/compiler-wrappers.md`, `../../glossary/cal.md`
   - Wiki: `../../wiki/02-compilation-and-routing.md`, `../../wiki/03-noise-physics-and-cp.md`
   - Hardware Configs: `../../hardware_configs/CONTEXT.md`, `../../hardware_configs/ibmq-ourense-2019-09-29/hardware.json`, `../../hardware_configs/synthetic-heron-14q/hardware.json`, `../../hardware_configs/synthetic-eagle-14q/hardware.json`
   - Tutorials: `../../wiki/jupyter_tutorials/01_vqe_h2o_8q_np_fabric.ipynb`

---

#### Folder `03` — `manual/03_noiseless_vs_noisy_simulators/`
1. **Job, Level & Time:**
   - **One-sentence job:** Compare `hyq`'s five core simulator engines (`NATIVE_SV`, `PTM_PAULI`, `SUPEROP_2N`, `DENSITY_MAT`, `TRAJECTORIES`), understand exact expectations vs real shot sampling and honesty flags, and see how optional `HYQ_USE_GPU=1` accelerates the exact same circuits.
   - **Difficulty & Time:** `Level 1 (Foundations)` · `~15 min` read · `~3 s` CPU notebook runtime.
2. **Analogy & Intuition Arc:**
   - **Opening:** Five ways to predict where raindrops land in a gusty wind:
     1. `NATIVE_SV`: tracking one frictionless marble in a vacuum (`2^n` complex numbers — fast, ideal dream world).
     2. `DENSITY_MAT`: tracking the full smudge of every possible noisy marble (`2^n x 2^n` matrix — exact textbook reference).
     3. `PTM_PAULI`: tracking expectations in Pauli-compass coordinates (`4^n` real numbers — lightning-fast when noise is Pauli-twirled and you want `<H>`).
     4. `SUPEROP_2N`: vectorizing the smudge into a `2n`-qubit state (`vec(rho)` with pre-fused $16 \times 16$ dressed gates — shines for general untwirled channels and bitstring sampling).
     5. `TRAJECTORIES`: rolling Monte Carlo dice one noisy marble at a time (`2^n` memory per thread — reaches `15Q–24Q` where `4^n` tables cannot fit in RAM!).
   - **Sidebars:** `"Wait — what is a 'density matrix' $\rho$?"`, `"Wait — what does 'PTM' (Pauli Transfer Matrix) mean?"`, and `"Wait — why does `hyq` stamp honesty flags on every result?"`.
   - **Gentle Equation:** Expectation value of a Pauli sum $\langle H \rangle = \sum_k c_k \,\mathrm{Tr}(\rho P_k)$, contrasting `shots=0` (`EXACT`, zero statistical jitter) vs `shots=1024` ($\pm 1/\sqrt{N_{\text{shots}}}$ real shot noise).
   - **"Try breaking it on purpose!":** Request `GpuNoiselessSim` on a `HYQ_CUDA=0` CPU build (or an out-of-range simulator method enum) inside `try / except hyq.HyqError as err:` — inspect `err.rc` (`HYQ_E_UNSUPPORTED = -2` or `HYQ_E_ARG = -1`) and show the clean CPU fallback idiom `hyq.GpuNoiselessSim() if hyq.gpu_available() else hyq.NoiselessSim()`.
3. **Runnable Demo & Required Plot (`3Q` GHZ on `synthetic-heron-14q`, `< 3 s`):**
   - Run the exact same `3Q` GHZ state across `NoiselessSim(NATIVE_SV)` and `NoisySim` with `PTM_PAULI`, `SUPEROP_2N`, `DENSITY_MAT`, and `TRAJECTORIES` (`shots=2048`), printing `<Z_0 Z_2>`, `<X_0 X_1 X_2>`, decoded flags, `qpu_equivalent`, and `Cost`. Verify `|SUPEROP_2N - DENSITY_MAT| < 1e-12` at `shots=0`!
   - Include a 4-line GPU-ready helper checking `os.environ.get("HYQ_USE_GPU", "").strip() == "1" and hyq.gpu_available()` (`H11`) so CUDA users see `GpuNoisySim` parity live while CPU users run `NoisySim` seamlessly.
   - **Required Plot:** 2-panel `matplotlib` figure: Panel (a) `<X_0 X_1 X_2>` GHZ coherence across `NATIVE_SV` (ideal `1.0`) vs the 4 noisy engines (`DENSITY_MAT`, `SUPEROP_2N`, `PTM_PAULI`, `TRAJECTORIES` with `1\sigma` shot error bar); Panel (b) memory-footprint scaling curve ($\log_{10}$ bytes vs qubits `n = 2..20` comparing $2^n$ `NATIVE_SV`/`TRAJECTORIES` vs $4^n$ `PTM_PAULI`/`SUPEROP_2N` with a dashed laptop RAM line).
4. **`ExitStack` & Honesty Check:**
   - `ExitStack` closes `Compiler` and all `5` simulator backends cleanly (`all(b.closed for b in backends)`), asserts `"qising" not in sys.modules`, and prints a crisp honesty-flag comparison table (`EXACT|NOISELESS` vs `EXACT` vs `NONE` on `qpu_equivalent=True` sampled shots).
5. **Nav & Verified `"Go Deeper"` Jump Box Targets:**
   - Prev: `../02_compiling_and_hardware_configs/lesson.md` · Master TOC: `../TOC.md` · Next: `../04_error_mitigation_and_inspection/lesson.md`
   - Glossary: `../../glossary/simulators.md`, `../../glossary/abi-types.md`
   - Wiki: `../../wiki/04-simulators-sv-ptm-superop-traj.md`, `../../wiki/07-honesty-and-reproducibility.md`, `../../wiki/08-gpu-acceleration-and-benchmarks.md`
   - Tutorials: `../../wiki/jupyter_tutorials/10_cpu_vs_gpu_fair_benchmark.ipynb`, `../../wiki/jupyter_tutorials/03_hhl_8q_linear_system.ipynb`
   - Examples: `../../examples/py_gpu_quickstart.py`, `../../examples/c_gpu_bench.c`

---

#### Folder `04` — `manual/04_error_mitigation_and_inspection/`
1. **Job, Level & Time:**
   - **One-sentence job:** Fight real hardware decoherence and readout bias by composing `hyq`'s composable wrapper stack (`ReadoutFix`, `ZNE`, Pauli twirling, Dynamical Decoupling), spy on live circuits with `CircuitTap`, and record/replay runs deterministically with `Record` and `Replay`.
   - **Difficulty & Time:** `Level 2 (Practitioner)` · `~16 min` read · `~4 s` CPU notebook runtime.
2. **Analogy & Intuition Arc:**
   - **Opening:** Taking a photo through a slightly foggy, crooked camera lens when you aren't allowed to replace the lens:
     - **Readout Mitigation (`ReadoutFix`):** Calibrating a scale that always reads `+0.2 kg` heavy — measure how often `0` misreads as `1` (`ro_u`) and `1` misreads as `0` (`ro_d`), then invert that confusion matrix on `HYQ_AVERAGES`!
     - **Dynamical Decoupling (`HYQ_DD_XY4`):** Spinning a wobbling pizza dough mid-air (`X-Y-X-Y` echo pulses during idle waits) so slow drift cancels itself out ($T_2^* \to T_2$).
     - **Pauli Twirling (`pauli_twirl_2q=1`):** Turning lopsided coherent steering drift into symmetric random static so extrapolation isn't tricked (Trap `#14`).
     - **Zero-Noise Extrapolation (`ZNE(folds=(1, 3))`):** Deliberately running the noisy gate `1x` and `3x` ($G G^\dagger G$) and drawing a line backward to `0x` noise — while honestly paying the shot-variance amplification price (Trap `#41`, $\sqrt{5}\approx 2.236\times$ under equal total shots!).
   - **Sidebars:** `"Wait — why can't we just use `ReadoutFix` on raw bitstring `COUNTS`?"` (Trap `#42` explained gently: matrix inversion can produce tiny negative numbers on finite histograms, whereas on Pauli `AVERAGES` it is exact and unbiased!) and `"Wait — what is `CircuitTap`?"` (a harmless stethoscope clipped onto a backend wire).
   - **Gentle Equation:** Linear ZNE two-fold estimator $\hat{E}_{\text{ZNE}} = \frac{3}{2}\hat{E}(1) - \frac{1}{2}\hat{E}(3)$, showing immediately why $\mathrm{Var}(\hat{E}_{\text{ZNE}}) = \frac{9}{4}\sigma_1^2 + \frac{1}{4}\sigma_3^2$ amplifies shot noise!
   - **"Try breaking it on purpose!":** Build `ReadoutFix(inner, ro_u, ro_d, nqubits=2)` and try evaluating an observable touching wire `2` (a `3Q` circuit observable outside the `2` calibrated wires) — catch `HyqError(HYQ_E_ARG)` and also highlight layout-sliced `ro_u`/`ro_d` (`[hw_ro_u[p] for p in comp.layout(c)]`) so physical wire `3` never gets logical wire `0`'s calibration!
3. **Runnable Demo & Required Plot (`2Q–3Q` on `ibmq-ourense-2019-09-29`, `< 4 s`):**
   - Run a `3Q` idle-exposed circuit on `ibmq-ourense-2019-09-29` across `5` progressive arms (`Raw`, `+ReadoutFix` layout-mapped, `+DD(XY4)+Twirl`, `+ZNE(1,3)` exact, `+ZNE(1,3)` equal-shot `2048` total shots).
   - Wrap the backend in `CircuitTap(zne_backend, compiler=comp, max_circuits=4)` to inspect `fold=1` vs `fold=3` compiled snapshots, and save/reload a run via `Record` + `Replay` into `tempfile.TemporaryDirectory()` verifying `0.0` replay difference at `0` new simulator shots!
   - **Required Plot:** Horizontal target-bullseye comparison plot showing ideal expectation (`dashed vertical line`), raw noisy bias, progressive mitigation recovery across the `5` arms, and `1\sigma` error bars visually illustrating the ZNE bias-vs-variance tradeoff.
4. **`ExitStack` & Honesty Check:**
   - `ExitStack` manages `Compiler`, `NoisySim`, `ReadoutFix`, `ZNE`, `CircuitTap`, `Record`, and `Replay` in clean borrow order (`all(h.closed for h in handles)`), asserts `"qising" not in sys.modules`, and verifies `MITIGATED` appears in `flag_names` (`Cost.two_qubit_gates` reflects `1 + 3 = 4x` ZNE fold billing per `_shared/honesty-rules.md` Rule 4!).
5. **Nav & Verified `"Go Deeper"` Jump Box Targets:**
   - Prev: `../03_noiseless_vs_noisy_simulators/lesson.md` · Master TOC: `../TOC.md` · Next: `../05_optimizers_and_config_files/lesson.md`
   - Glossary: `../../glossary/compiler-wrappers.md`, `../../glossary/abi-types.md`
   - Wiki: `../../wiki/05-error-mitigation-zne-dd-twirl-ro.md`, `../../wiki/07-honesty-and-reproducibility.md`
   - Tutorials: `../../wiki/jupyter_tutorials/01_vqe_h2o_8q_np_fabric.ipynb`, `../../wiki/jupyter_tutorials/11_cloud_qpu_warmstart_and_resume.ipynb`
   - Examples: `../../examples/py_ourense_qkernel.py`

---

#### Folder `05` — `manual/05_optimizers_and_config_files/`
1. **Job, Level & Time:**
   - **One-sentence job:** Master `hyq`'s classical, gradient, and quantum-circuit-aware optimizers (`SPSA`, `COBYLA`, `CMAES`, `Powell`, `NelderMead`, `Adam`/`LBFGS` + `PSROpt`, `RotosolveOpt`, `QNSPSA`), design clean JSON experiment config files, and swap any optimizer into an algorithm with one dictionary key.
   - **Difficulty & Time:** `Level 2 (Practitioner)` · `~15 min` read · `~4 s` CPU notebook runtime.
2. **Analogy & Intuition Arc:**
   - **Opening:** Finding the lowest valley in a mountain park while blindfolded:
     - **Derivative-free (`COBYLA`, `NelderMead`, `Powell`, `CMAES`):** tapping the ground around your boots with a walking stick — zero derivatives needed, great on smooth terrain, easily tripped if pebbles (shot noise) jitter every tap!
     - **Stochastic simultaneous perturbation (`SPSA`, `SPSA2`, `QNSPSA`):** tapping only **two** random diagonal directions per step no matter whether you have `4` knobs or `400` knobs (`O(1)` circuits per step!), built specifically to survive noisy shots (including the honest Phase 15 Gate 4 note on `QNSPSA` vs tuned `SPSA`).
     - **Exact Quantum Parameter-Shift (`PSROpt` + `Adam` / `LBFGS`) & `RotosolveOpt`:** because single-Pauli quantum gates trace clean sine waves $E(\theta) = A\cos(\theta) + B\sin(\theta) + C$, measuring at $\theta \pm \pi/2$ gives the **exact** slope (not an approximate finite difference!), and `RotosolveOpt` jumps straight to the bottom of one knob's sine wave in a single 3-point fit!
   - **Sidebars:** `"Wait — why does finite-difference `(E(x+h) - E(x-h)) / 2h` collapse under shot noise?"` (dividing $\pm 0.02$ shot static by $h = 10^{-7}$ explodes into $\pm 200{,}000$ garbage!) and `"Wait — why keep experiment settings in a JSON config dictionary?"` (reproducibility without editing code!).
   - **Gentle Equation:** Parameter-shift identity $\frac{\partial E}{\partial \theta_k} = \frac{1}{2}\bigl[E(\theta + \frac{\pi}{2}e_k) - E(\theta - \frac{\pi}{2}e_k)\bigr]$ for untied single-Pauli generators (noting `HYQ_PSR_STRICT` Trap `#52` protection when a parameter has scale $\neq 1$ or appears twice!).
   - **"Try breaking it on purpose!":** Build a circuit where `hyq.param(0)` is scaled by `2.0` (`AngleExpr(0, scale=2.0)` or shared across two gates) in strict PSR mode (`PSROpt(..., psr_mode=...)` or `inspect_param_spectrum` check) — watch Trap `#52` catch naive $\pm \pi/2$ misuse instead of silently returning a wrong gradient!
3. **Runnable Demo & Required Plot (`3Q` Transverse-Field Ising Model `TFIM` with `ry_cz`, `< 4 s`):**
   - Define a clean, reusable JSON-serializable config schema (`{"seed": 7, "max_circuits": 180, "shots": 0, "optimizer": {"kind": "lbfgs_psr", ...}}`) and a 15-line `build_optimizer_from_config(cfg, circuit, x0)` factory supporting `"spsa"`, `"cobyla"`, `"cmaes"`, `"adam_psr"`, `"lbfgs_psr"`, `"rotosolve"`, and `"qnspsa"`.
   - Run an equal-budget (`<= 180` circuit evaluations!) mini-shootout on `3Q` TFIM both at `shots=0` (exact) and `shots=256` (real sampled noise, evaluating final $\theta^*$ against the true noiseless energy + an untrained `E(x0)` honesty control!).
   - **Required Plot:** 2-panel `matplotlib` convergence/shootout chart: Panel (a) noiseless energy error $|E - E_0|$ (log scale) vs **cumulative circuits spent** (`Cost.circuits`, never misleading "iterations"!) comparing `LBFGS+PSR`, `RotosolveOpt`, `COBYLA`, `SPSA`, and untrained baseline; Panel (b) `256`-shot true audited energy bar chart showing `SPSA`/`Adam+PSR` resilience vs finite-difference collapse.
4. **`ExitStack` & Honesty Check:**
   - `ExitStack` closes all `Backend`, `VQE` / `GradVQE`, and `Optimizer` handles (`all(h.closed for h in handles)`), asserts `"qising" not in sys.modules`, and prints `r.flag_names`, `r.qpu_equivalent`, and `r.cost.circuits <= budget` for every arm.
5. **Nav & Verified `"Go Deeper"` Jump Box Targets:**
   - Prev: `../04_error_mitigation_and_inspection/lesson.md` · Master TOC: `../TOC.md` · Next: `../06_your_first_algorithms/lesson.md`
   - Glossary: `../../glossary/optimizers.md`, `../../glossary/python-api.md`
   - Wiki: `../../wiki/06-optimizers-and-algorithms.md`, `../../wiki/13-gradients-and-quantum-aware-optimizers.md`
   - Tutorials: `../../wiki/jupyter_tutorials/15_vqa_optimizers_psr_adam_lbfgs_qnspsa_rotosolve.ipynb`
   - Examples: `../../examples/vqa_optimizer_shootout.py`

---

#### Folder `06` — `manual/06_your_first_algorithms/`
1. **Job, Level & Time:**
   - **One-sentence job:** Tour `hyq`'s core hybrid algorithm family on tiny, transparent `2Q–4Q` problems — ground states (`VQE`, `SKQD`, `ShadowAdapt`, `VarQITE`), excited states (`QSE`, `VQD`), combinatorial graphs (`QAOA`), linear systems (`VQLS`, `HHL`), Krylov dynamics (`RTQKLS`), and machine-learning kernels (`QKernel`) — always paired with equal-budget classical controls.
   - **Difficulty & Time:** `Level 2 (Practitioner)` · `~20 min` read · `~6 s` CPU notebook runtime.
2. **Analogy & Intuition Arc:**
   - **Opening:** Group the algorithms into **four cozy problem families** so a newcomer never drowns in acronyms:
     1. **"Find the calmest state (and higher musical harmonics)"** -> `VQE` (variational knob-turning), `ShadowAdapt` (growing the circuit one smart gate at a time), `VarQITE` (imaginary-time cooling), `SKQD` (sampling basis states & diagonalizing a tiny classical matrix), and `QSE` / `VQD` (first excited harmonic above the ground floor!).
     2. **"Cut a network fairly"** -> `QAOA` (alternating cost-nudge and mixer-shake layers on a `4`-node triangle-plus-tail graph).
     3. **"Solve $A x = b$ without inverting huge matrices by hand"** -> `VQLS` (variational residual fit), `RTQKLS` (real-time wave ripples building a Krylov subspace), and `HHL` (textbook quantum phase estimation + ancilla rotation on a tiny $2\times 2$ / `4Q` system).
     4. **"Recognize patterns in data"** -> `QKernel` (mapping 2D points into quantum feature states so a straight line separates concentric rings!).
   - **Sidebars:** `"Wait — why does `hyq.run(alg, backend, budget=...)` work identically for EVERY algorithm?"` (ask/tell inversion of control: algorithms emit `hyq_request` batches and never touch simulator internals!) and `"Wait — why must every run include an equal-budget control?"` (`_shared/honesty-rules.md` Rule 2).
   - **Gentle Equation:** Rayleigh-Ritz variational principle $E(\theta) = \langle\psi(\theta)|H|\psi(\theta)\rangle \ge E_0$ (nature never lets any trial wavefunction fake an energy lower than the true ground floor $E_0$ — unless an unphysical approximation cheats, which we'll meet in Lesson `07`!).
   - **"Try breaking it on purpose!":** Pass a strict `HyqBudget(max_circuits=2)` to `hyq.run(vqe, sim, budget=...)` inside `try / except hyq.HyqError as err:` — watch `hyq_run` halt cleanly with `HYQ_E_BUDGET (-5)` before overspending!
3. **Runnable Demo & Required Plot (`2Q–4Q` across 5 compact showcase cells, `< 6 s` total):**
   - Cell 1 (Ground & Excited States on `2Q` Heisenberg dimer): `VQE` + `VQD` (`k=2` states) + `QSE` vs untrained random parameter vector & exact eigenvalues.
   - Cell 2 (Adaptive & Imaginary-Time on `2Q` TFIM): 3-step `ShadowAdapt` / `VarQITE` trace.
   - Cell 3 (Combinatorial `4Q` Max-Cut): `QAOA(p=2)` vs uniform random bitstring control.
   - Cell 4 (Linear System $Ax=b$): `2Q` system `VQLS` + `4Q` textbook `HHL` (`1` system + `2` clock + `1` ancilla) reporting fidelity $|\langle x_{\text{exact}} | x_{\text{hyq}} \rangle|^2$, survival probability, and random vector control (+ `2Q` `RTQKLS` 3-step Krylov check).
   - Cell 5 (Quantum ML `2Q` Kernel): `QKernel` SVM on a 24-point 2D toy dataset vs linear kernel baseline.
   - **Required Plot:** 4-panel `2x2` "Algorithm Postcard" `matplotlib` figure: (a) `VQE` + `VQD` ground & 1st excited energy ladder vs exact levels; (b) `4Q` `QAOA` cut-value distribution vs random guessing; (c) `VQLS` & `HHL` normalized solution amplitudes vs exact $A^{-1}b/\|A^{-1}b\|$; (d) `2Q` `QKernel` Gram matrix heatmap ($K_{ij} \in [0, 1]$, diagonal $K_{ii} = 1$).
4. **`ExitStack` & Honesty Check:**
   - Every cell uses `with ExitStack() as stack:` closing all algorithm, optimizer, and backend handles (`0` leaked handles), asserts `"qising" not in sys.modules`, and prints a unified summary table (`Algorithm | Metric | Equal-Budget Control | Flags | qpu_equivalent | Circuits`).
5. **Nav & Verified `"Go Deeper"` Jump Box Targets:**
   - Prev: `../05_optimizers_and_config_files/lesson.md` · Master TOC: `../TOC.md` · Next: `../07_advanced_dqe_cutting_and_cloud/lesson.md`
   - Glossary: `../../glossary/algorithms.md`, `../../glossary/python-api.md`, `../../glossary/examples-acceptance.md`
   - Wiki: `../../wiki/06-optimizers-and-algorithms.md`, `../../wiki/09-shadows-hadamard-ansatz-library.md`, `../../wiki/11-excited-states-varqite-and-shadow-adapt.md`
   - Tutorials: `../../wiki/jupyter_tutorials/01_vqe_h2o_8q_np_fabric.ipynb`, `../../wiki/jupyter_tutorials/02_qaoa_8q_maxcut_sat.ipynb`, `../../wiki/jupyter_tutorials/03_hhl_8q_linear_system.ipynb`, `../../wiki/jupyter_tutorials/04_vqls_8q_linear_system.ipynb`, `../../wiki/jupyter_tutorials/05_rtqkls_8q_linear_system.ipynb`, `../../wiki/jupyter_tutorials/06_qkd_skqd_vqe_h2o_8q.ipynb`, `../../wiki/jupyter_tutorials/07_qml_pqk_kriging_voronoi_bo.ipynb`, `../../wiki/jupyter_tutorials/08_qml_pqk_mnist_pca_svm.ipynb`, `../../wiki/jupyter_tutorials/12_excited_states_varqite_shadow_adapt.ipynb`
   - Examples: `../../examples/py_fault_tolerant_vqe.py`, `../../examples/py_gpu_all_algorithms.py`

---

#### Folder `07` — `manual/07_advanced_dqe_cutting_and_cloud/`
1. **Job, Level & Time:**
   - **One-sentence job:** Step gently into `hyq`'s frontier research capabilities — parameter-free bath cooling (`DQELindblad` / `DQELocal`), running a `4Q` circuit across `2Q–3Q` sub-registers (`CutPlan` / `ForgedVQE` / `MuxBackend`), reusable `ClassicalShadows` + Hadamard overlaps, and crash-safe cloud QPU submission with `CloudQpuAdapter` and `JobManifest`.
   - **Difficulty & Time:** `Level 3 (Research Bridge)` · `~18 min` read · `~5 s` CPU notebook runtime.
2. **Analogy & Intuition Arc:**
   - **Opening:** Four clever tricks modern quantum physicists use when today's chips are noisy, small, and billed per shot:
     1. **Dissipative Cooling (`DQE`):** Instead of turning optimizer knobs on a bumpy hill (`VQE`), drop cold ice cubes (fresh `|0>` bath ancilla qubits!) next to your warm system qubits so excess energy drains out into the bath (`nparams == 0`, zero barren-plateau gradients, zero post-selection rejection!).
     2. **Circuit Cutting & Entanglement Forging (`cut` & `forge`):** Baking a `4Q` pizza when you only own `2Q` toaster ovens — slice the cross-oven wires mathematically into a sum of smaller `2Q` (or `2Q + 1` ancilla) bakes and stitch the numbers together in C99!
     3. **Classical Shadows (`shadow_collect`):** Taking rapid random 3-angle X/Y/Z snapshots ("Measure first, decide which observables to ask later!").
     4. **Crash-Safe Cloud QPU Manifests (`hyq.providers`):** Mailing postcards to a real quantum computer with a SHA-256 receipt book (`JobManifest`) so if your laptop Wi-Fi drops at circuit `7` of `10`, resuming never pays twice for circuits `1..6`!
   - **Sidebars:** `"Wait — why does `problem_size` differ from `quantum_size` when we cut a circuit?"` (`problem_size = 2^4 = 16` for `4Q`, while `quantum_size = 2^2 = 4` for `2Q+2Q` forging or `2^3 = 8` for `2Q+1` gate cutting — `_shared/honesty-rules.md` Rule 3 in action!) and `"Wait — what is `mitigation_owner` in `CloudQpuAdapter`?"` (making sure `hyq` and the cloud vendor don't both apply ZNE/readout mitigation twice!).
   - **Gentle Equation:** Unitary operator-Schmidt cut of a `CZ` gate $\mathrm{CZ} = \frac{1}{2}(I \otimes I + I \otimes Z + Z \otimes I - Z \otimes Z)$, showing with grade-school algebra how one two-qubit gate crossing two ovens becomes four single-qubit recipes!
   - **"Try breaking it on purpose!":** Try running `DQELocal` with `measure_ancilla_jumps=True` wrapped inside `ReadoutFix(inner, ro_u, ro_d, nqubits=n_sys)` (gets `HYQ_E_ARG` because bath ancilla wire lies outside `n_sys`!) OR try submitting `shots=0` (`EXACT`) through `CloudQpuAdapter` (gets `HYQ_E_ARG` because physical cloud QPUs cannot return `shots=0` statevectors!).
3. **Runnable Demo & Required Plot (`2Q–4Q`, `< 5 s`):**
   - Demo 1 (`DQE`): `2Q` TFIM cooled over `R = 4` rounds with `DQELocal` and `2`-round `DQELindblad` (plus unfiltered noise control), watching energy fall monotonically with `0` variational parameters.
   - Demo 2 (`Cutting & Forging`): Partition a `4Q` entangled circuit into `2Q + 2Q` blocks via `CutPlan` + `cut_eval_observable` over `MuxBackend([NoiselessSim(), NoiselessSim()])` (verifying `|E_cut - E_4Q| < 1e-12`, `problem_size == 16`, `quantum_size == 8`) plus a `4Q -> 2Q` `forge_eval_energy` check (`quantum_size == 4`) and `cut_check_trace_psd` variational-bound check!
   - Demo 3 (`Shadows & Mock Cloud Resume`): Collect `512` random Pauli shadows on a `3Q` GHZ state (`ShadowData` estimating 3 observables from 1 batch) + run a `4`-item `CloudQpuAdapter(MockCloudTransport(...), manifest=JobManifest(...))` simulated crash-and-resume verifying `0` duplicate cloud submissions!
   - **Required Plot:** 2-panel `matplotlib` figure: Panel (a) `DQE` energy cooling curve vs bath round `r = 0..4` compared against unfiltered control and exact ground energy $E_0$; Panel (b) `4Q` Exact vs `2Q+2Q` `CutPlan` vs `2Q` `Forged` expectation bar chart annotated with active register width (`4Q` vs `3Q` vs `2Q`).
4. **`ExitStack` & Honesty Check:**
   - `ExitStack` closes every `DQE*`, `CutPlan`, `MuxBackend`, inner `NoiselessSim`, `ShadowData`, `CloudQpuAdapter`, and `JobManifest` (`0` open handles, `TemporaryDirectory` cleaned up), asserts `"qising" not in sys.modules`, and prints `problem_size` vs `quantum_size`, `flag_names`, `qpu_equivalent`, and `Cost`.
5. **Nav & Verified `"Go Deeper"` Jump Box Targets:**
   - Prev: `../06_your_first_algorithms/lesson.md` · Master TOC: `../TOC.md` · Next: `../08_sibling_ising_qubo_dwave/lesson.md`
   - Glossary: `../../glossary/dissipative-quantum-eigensolver.md`, `../../glossary/circuit-cutting-and-forging.md`, `../../glossary/algorithms.md`, `../../glossary/python-api.md`
   - Wiki: `../../wiki/09-shadows-hadamard-ansatz-library.md`, `../../wiki/10-cloud-qpu-orchestration-blueprint.md`, `../../wiki/14-dissipative-quantum-eigensolver.md`, `../../wiki/15-circuit-cutting-and-entanglement-forging.md`
   - Tutorials: `../../wiki/jupyter_tutorials/09_shadows_hadamard_ansatz_library.ipynb`, `../../wiki/jupyter_tutorials/11_cloud_qpu_warmstart_and_resume.ipynb`, `../../wiki/jupyter_tutorials/16_dissipative_quantum_eigensolver_dqe.ipynb`, `../../wiki/jupyter_tutorials/17_circuit_cutting_and_entanglement_forging.ipynb`
   - Examples: `../../examples/dqe_cooling_demo.py`, `../../examples/cut_forge_workflows.py`

---

#### Folder `08` — `manual/08_sibling_ising_qubo_dwave/`
1. **Job, Level & Time:**
   - **One-sentence job:** Explore the standalone sibling `qising` library (`QISING_ABI = 1`, **strictly zero `import hyq`**) — translating everyday yes/no puzzles into QUBO/Ising/HUBO magnet energies, sampling with `cpu_sa` / `cpu_tabu` / `cpu_sqa_pimc`, solving discrete & defect-corrected $Ax=b$ linear systems, and minor-embedding onto a defective Zephyr annealer graph via `MockDWaveTransport`.
   - **Difficulty & Time:** `Level 2/3 (Standalone Sibling Track)` · `~16 min` read · `~4 s` CPU notebook runtime.
2. **Analogy & Intuition Arc:**
   - **Opening:** Tiny compass needles (`s_i in {-1, +1}`) on a tabletop:
     - Put a friendly bond ($J_{ij} < 0$) between two needles and they want to point the **same** way; put a rival bond ($J_{ij} > 0$, antiferromagnetic) and they want to point **opposite** ways. Nature cools the whole table until the total energy settles into the happiest compromise — which solves scheduling, Max-Cut, logic constraints, and binary least-squares puzzles!
     - Explain clearly why `qising` lives in its own sibling library (`build/libqising.{dylib,so}`, `py/qising`) with **zero coupling to `hyq`**: gate-model circuits (`HYQ_ABI = 3`) and Ising spin annealers (`QISING_ABI = 1`) have completely different physics primitives, so `_tools/check_boundaries.py` enforces a clean firewall between them.
   - **Sidebars:** `"Wait — what is the difference between Ising spins `{-1, +1}` and QUBO bits `{0, 1}`?"` ($s_i = 2 x_i - 1$, exact algebraic twins!), `"Wait — what is a HUBO?"` (3-way or higher magnet interactions lowered cleanly to pairwise bonds via Rosenberg auxiliary variables), and `"Wait — what is 'minor-embedding' on a D-Wave Zephyr chip?"` (chaining 2 physical magnets strongly together to act like 1 well-connected logical magnet!).
   - **Gentle Equation:** Ising Hamiltonian $E(s) = E_{\text{offset}} + \sum_i h_i s_i + \sum_{i < j} J_{ij} s_i s_j$, with $s_i \in \{-1, +1\}$.
   - **"Try breaking it on purpose!":** Pass an invalid backend name (`backend="warp_drive"`) or non-boolean/non-integer spin length to `qising.sample(ctx, bqm, ...)` or try `backend="cuda_bsb"` on a `USE_CUDA=0` CPU build inside `try / except (ValueError, qising.QisingError) as err:` — inspect `err.code` (`E_UNSUPPORTED = -2` or `E_ARG = -1`) and demonstrate `qising.gpu_info()` clean detection.
3. **Runnable Demo & Required Plot (`6–12` spins, `< 4 s`, ZERO `import hyq`!):**
   - Demo 1 (`BQM` & `HUBO`): Build a `6`-spin Max-Cut graph in both `"binary"` (QUBO) and `"spin"` (Ising) via `qising.BQM(ctx, linear, quadratic, ...)` (noting `ctx` is first argument!), verify exact energy conversion (`|dE| == 0.0`), run `cpu_sa`, `cpu_tabu`, and `cpu_sqa_pimc` (plus random spin baseline!), and quadratize a `4`-variable cubic `HUBO` (`FLAG_QUADRATIZED`).
   - Demo 2 (`solve_linear` & `binary_least_squares`): Solve a tiny $4\times 4$ SPD system $Ax=b$ via defect-corrected `qising.solve_linear(ctx, A, b, matrix_type="spd", backend="cpu_sa", bits_per_var=4)` side-by-side with the built-in `ref_krylov_fp64` classical honesty control (`FLAG_EXACT_REF`), plus a `6`-bit `binary_least_squares` recovery.
   - Demo 3 (Offline D-Wave Zephyr Embedding): Build a deterministic defective `zephyr_graph(m=2, t=4, defect_fraction=0.05, seed=1)` + `MockDWaveTransport`, register `DWavePhysicalProvider` / `PhysicalQpuAdapter` on `Context`, sample $K_6$ twice (`ctx.embedding_stats() == (1, 1)` proving cache hit!), and inspect `FLAG_EMBEDDED | FLAG_AUTOSCALED` and `chain_break_fraction == 0.0` (+ optional 4-line `cuda_bsb`/`cuda_pt` branch when `qising.gpu_info()["available"]` is True).
   - **Required Plot:** 2-panel `matplotlib` figure: Panel (a) energy histogram across `200` `cpu_sa` / `cpu_sqa_pimc` reads vs random spin control with exact ground-state marker; Panel (b) $4\times 4$ `solve_linear` residual norm $\|Ax_k - b\|_2$ decay per defect-correction outer step vs `ref_krylov_fp64` floor.
4. **`ExitStack` & Honesty Check:**
   - `with ExitStack() as stack:` closes `qising.Context`, every `BQM` / `HUBO` / `LinearSolver` handle (`all(h.closed for h in handles)`).
   - Prints `res.flag_names` (`PRESOLVED`, `QUADRATIZED`, `EMBEDDED`, `AUTOSCALED`, `EXACT_REF`), `res.wall_time_sec`, `res.chain_break_fraction`, and executes the **mandatory sibling firewall assertion**:
     ```python
     assert "hyq" not in sys.modules, "Sibling firewall violated: manual/08 must never import hyq!"
     assert qising.QISING_ABI == 1 and qising.abi_version() == 1
     ```
5. **Nav & Verified `"Go Deeper"` Jump Box Targets:**
   - Prev: `../07_advanced_dqe_cutting_and_cloud/lesson.md` · Master TOC: `../TOC.md` · Next: `../../wiki/12-ising-qubo-hubo-and-dwave-annealing.md`
   - Glossary: `../../glossary/ising.md`
   - Wiki: `../../wiki/12-ising-qubo-hubo-and-dwave-annealing.md`
   - Tutorials: `../../wiki/jupyter_tutorials/13_ising_qubo_hubo_boltzmann_dwave.ipynb`, `../../wiki/jupyter_tutorials/14_ising_linear_systems_l0_lns.ipynb`

---

## 4. Sophisticated UX, Serving Architecture & Tooling (`r028a` Spec for `claude-opus-hitman`)

Both new tools in `_tools/` (`_tools/hyq_doctor.py` and `_tools/hyq_portal.py`) MUST be **100% Python `>= 3.9` standard library** (invocable under `python3 -I` for `hyq_portal.py`), deterministic, offline-first, and guarded by automated unit/security gates in `_tools/tests/test_onboarding_ux.py`.

---

### 4.1 `_tools/hyq_doctor.py` (+ `make doctor`)

#### 4.1.1 CLI Interface & Exit-Code Contract (`H14`, `H15`)

```text
usage: python3 _tools/hyq_doctor.py [--root PATH] [--json] [--strict] [--skip-gpu]
                                    [--skip-qising] [--no-color] [--verbose]
```

*(Per `H15`, `--check-out` is intentionally omitted from both `hyq_doctor.py` and `hyq_portal.py` — and neither tool may ever write files inside `agent_notebook/` — so no tool can self-stamp a stage `check.md` verdict.)*

| Flag | Default | Behavior |
|---|---|---|
| `--root PATH` | Workspace root | Repository root to inspect (defaults to `Path(__file__).resolve().parent.parent`; allows `test_onboarding_ux.py` to test isolated temp workspaces cleanly). |
| `--json` | `False` | Emit ONLY valid UTF-8 JSON matching Schema `1.0` to `stdout` (zero ANSI codes or prose banners mixed into `stdout`). |
| `--strict` | `False` | If `fail == 0` and `warn >= 1` (e.g., unbuilt optional `libqising`, missing optional `matplotlib`, missing OpenMP), keep `status: "warn"` on the check(s), set `overall_status: "strict_warn"`, and exit **`1`** (`H14`). |
| `--skip-gpu` | `False` | Mark `C10_cuda_gpu` as `status: "skip"` without spawning `nvcc` / `nvidia-smi` subprocesses (ideal for headless CPU CI & Slurm compute partitions). |
| `--skip-qising` | `False` | Mark `C08_libqising_abi` as `status: "skip"` when working exclusively on the gate-model `hyq` track. |
| `--no-color` | Auto (`NO_COLOR` or non-TTY) | Disable ANSI color sequences in human terminal output (also auto-disabled whenever `NO_COLOR` is set in `os.environ` or `not sys.stdout.isatty()`). |
| `--verbose` | `False` | Print per-check `details` key-value pairs and exact resolved paths even for passing checks. |

**Pinned `(overall_status, exit_code)` Mapping (`H14`):**
- **`("healthy", 0)`:** Zero `fail` checks (and either `--strict` is inactive, or `warn == 0`).
- **`("strict_warn", 1)`:** Zero `fail` checks, at least one `warn` check, and `--strict` was passed.
- **`("failure", 2)`:** At least one check returned `fail`, or invalid CLI flags were passed.

#### 4.1.2 Exact JSON Report Schema (`schema_version = "1.0"`, `H8`, `H9`)

```json
{
  "schema_version": "1.0",
  "tool": "hyq_doctor",
  "timestamp_utc": "2026-12-28T23:00:00Z",
  "workspace_root": "/abs/path/to/repo",
  "overall_status": "healthy",
  "exit_code": 0,
  "platform": {
    "system": "Darwin",
    "release": "24.2.0",
    "machine": "arm64",
    "is_wsl2": false,
    "is_hpc_slurm": false,
    "python_version": "3.12.7",
    "python_executable": "/usr/local/bin/python3",
    "pointer_bits": 64
  },
  "summary_counts": { "pass": 10, "warn": 1, "fail": 0, "skip": 1 },
  "checks": [
    {
      "id": "C05_libhyq_abi",
      "category": "runtime",
      "required": true,
      "status": "pass",
      "duration_ms": 18.4,
      "summary": "libhyq loaded cleanly (HYQ_ABI = 3, live LIB_ABI = 3, 30 LP64 structs verified)",
      "details": {
        "libhyq_path": "/abs/path/to/repo/build/libhyq.dylib",
        "hyq_abi": 3,
        "lib_abi": 3,
        "qising_isolated": true
      },
      "fix_tip": null
    },
    {
      "id": "C06_hyq_bell_sanity",
      "category": "runtime",
      "required": true,
      "status": "pass",
      "duration_ms": 4.1,
      "summary": "2Q Bell pair verified on libhyq (<ZZ>=1.0, <XX>=1.0, <P00>=0.5, flags=3)",
      "details": {
        "zz_mean": 1.0,
        "xx_mean": 1.0,
        "p00_mean": 0.5,
        "exact_flags": 3,
        "counts_keys": [0, 3],
        "counts_total": 256,
        "counts_flags": 2,
        "handle_closed": true
      },
      "fix_tip": null
    }
  ]
}
```

Allowed `status` strings are strictly `{"pass", "warn", "fail", "skip"}`, and allowed `overall_status` strings are strictly `{"healthy", "strict_warn", "failure"}`. Every floating-point value serialized in `details` MUST be finite (`allow_nan=False`).

#### 4.1.3 The 12 Diagnostic Checks (`C01`–`C12`) & Isolated `-I` Subprocess Architecture (`H8`–`H14`, `Q3`)

`hyq_doctor.py` itself NEVER executes `import hyq` or `import qising` in its top-level process. Instead, library probes run inside bounded (`timeout=15.0`) isolated child processes (`H10`, `Q3`):

- **Exact Probe Invocation (`H10`):** `[sys.executable, "-I", "-c", PROBE, str(root / "py"), ...]` where `PROBE` executes `sys.path.insert(0, sys.argv[1])` (because `-I` ignores `PYTHONPATH` and blocks stray current-directory shadowing) and prints **one** sentinel-prefixed UTF-8 JSON line (`HYQ_DOCTOR_JSON:{...}`).
- **Crash & Error Mapping (`H10`):** A missing sentinel line, malformed JSON payload, `subprocess.TimeoutExpired`, or **any nonzero `returncode != 0`** (catching both negative POSIX signal codes such as `-11` `SIGSEGV` and positive Windows `NTSTATUS` crash codes such as `3221225477`) maps cleanly to `status: "fail"` with the sanitized tail of `stderr` in `details` and a warm OS-specific `fix_tip` — never crashing the parent doctor report!
- **Process Budget (`<= 4` child processes, `< 2.0 s` total cold wall time on Air):**
  1. **Child 1 (`hyq` combined probe):** Executes `C05_libhyq_abi` + `C06_hyq_bell_sanity` + `C07_hardware_configs` (`CalBundle.from_file`) in one `python3 -I` child, asserting `"qising" not in sys.modules`.
  2. **Child 2 (`qising` probe, when `libqising` exists and not `--skip-qising`):** Executes `C08_libqising_abi` in one `python3 -I` child, asserting `"hyq" not in sys.modules`.
  3. **Child 3 (GPU probe, only on non-`Darwin` when not `--skip-gpu`):** Queries `nvidia-smi`/`nvcc` and `hyq.gpu_info()` / `GpuNoiselessSim`.
  4. **Child 4 (Compiler `-fopenmp` probe in `C03`):** Tiny compiler invocation to `os.devnull`.
  *(Note per `H12`: `C09_optional_py_deps` runs in-process via `importlib.metadata.version()` and spawns `0` subprocesses.)*

| Check ID | Required? | Exact Verification Logic | Status Mapping & Cozy OS-Specific `fix_tip` |
|---|---|---|---|
| `C01_platform` | Yes | Detect `platform.system()`, `platform.machine()`, `64`-bit pointer check (`ctypes.sizeof(ctypes.c_void_p) == 8`), WSL2 (`"microsoft"` in `/proc/sys/kernel/osrelease` lowercased or `WSL_DISTRO_NAME`), Slurm (`SLURM_JOB_ID` or `shutil.which("sbatch")`), and **forbidden cluster guard (`H13`)**: fail ONLY if case-insensitive `"snellius"` appears in `socket.gethostname()`, `platform.node()`, or `SLURM_CLUSTER_NAME` (matching `_tools/dispatch.py:47-54`; **never** match `"surf"`, because `laptop-02` is `surf-macbookpro`!). | `fail` if 32-bit Python (LP64 ABI requires 64-bit) or `"snellius"` host; `pass` otherwise (notes WSL2 / Slurm / Apple Silicon cleanly). |
| `C02_python_stdlib` | Yes | Verify `sys.version_info >= (3, 9)` (`warn` if `3.9`–`3.10`, `pass` if `>= 3.11` per `_shared/fleet/CONTEXT.md`) and importability of `ctypes`, `sqlite3`, `json`, `http.server`, `hashlib`, `urllib.parse`, `contextlib`, `tempfile`, `importlib.metadata`. | `fail` if `< 3.9` or `ctypes` missing; `warn` if `sqlite3` missing (notes `JobManifest` JSON fallback works, SQLite WAL unavailable). |
| `C03_c_toolchain` | No (`warn`) | Resolve `CC` (`os.environ.get("CC")` -> `clang` -> `gcc`) and `CXX` (`CXX` -> `clang++` -> `g++`), check `--version`, and run the exact `Makefile` OpenMP compile probe (`int main(){return 0;}` with `-fopenmp` to `os.devnull`). | `warn` (not `fail`, because prebuilt `libhyq` on a compute node works without a compiler!) with OS-specific tip: macOS `xcode-select --install`, Ubuntu `sudo apt-get install build-essential`, Linux `CC=gcc CXX=g++`, HPC `module load gcc`. Note single-threaded fallback gently if `-fopenmp` is absent on macOS Apple Clang. |
| `C04_env_vars` | Yes | Inspect `HYQ_LIB`, `QISING_LIB`, `HYQ_USE_GPU`, `OMP_NUM_THREADS`, `PYTHONPATH`, `LD_LIBRARY_PATH`. Fail if `HYQ_LIB` is explicitly set to a non-existent file. Warn if `QISING_LIB` is set to a non-existent file, if DelftBlue Slurm env requests `> 3996` MB/CPU (`SLURM_MEM_PER_CPU`), or (`H11`) report `HYQ_USE_GPU` informationally and `warn` **only** if `HYQ_USE_GPU.strip().lower()` is outside `{"", "0", "1"}`. | `fail` if `HYQ_LIB` explicitly points to a missing path; `warn` for non-fatal env anomalies with exact `unset HYQ_LIB` or `export ...` 1-liner. |
| `C05_libhyq_abi` | Yes | Locate `libhyq.{dylib,so,dll}` (`$HYQ_LIB` else `<root>/build/libhyq.*`). In isolated `python3 -I` Child 1 (`H10`), import `hyq`, assert `"qising" not in sys.modules`, verify `hyq.HYQ_ABI == 3` (`30` LP64 struct assertions in `py/hyq/_abi.py:249`), **and assert live library-reported vtable ABI `hyq._abi.LIB_ABI == 3` (`H8`, `py/hyq/_abi.py:322-329`)**, logging `"lib_abi"` in `details`. | `fail` if library missing, truncated/corrupt (`returncode != 0`), or `LIB_ABI != 3`. Tip: macOS `make all`, Linux `CC=gcc CXX=g++ make -j$(nproc) all`, HPC `module load gcc && CC=gcc CXX=g++ make -j8 all`. |
| `C06_hyq_bell_sanity` | Yes | In Child 1 against `libhyq` (`H9`), build `c = hyq.Circuit(2, 0).h(0).cx(0, 1)`, `ZZ = hyq.Observable([("ZZ", 1.0)])`, `XX = hyq.Observable([("XX", 1.0)])`, and `P00 = hyq.Observable([("II", 0.25), ("ZI", 0.25), ("IZ", 0.25), ("ZZ", 0.25)])`. With `NoiselessSim(seed=42)`: (1) `means, var, flags, _ = sim.eval_averages(c, [ZZ, XX, P00], shots=0)` checks `|means[0] - 1.0| < 1e-12`, `|means[1] - 1.0| < 1e-12`, `|means[2] - 0.5| < 1e-12`, and `flags == 3` (`HYQ_FLAG_EXACT \| HYQ_FLAG_NOISELESS`); (2) `counts, cflags, _ = sim.eval_counts(c, shots=256)` checks `set(counts).issubset({0, 3})`, `sum(counts.values()) == 256`, and `cflags == 2`; (3) close `sim` and verify `sim.closed is True`. | `fail` on any numerical, flag, or handle-closure discrepancy. |
| `C07_hardware_configs` | Yes | Check `<root>/hardware_configs/` for `ibmq-ourense-2019-09-29/hardware.json`, `synthetic-eagle-14q/hardware.json`, and `synthetic-heron-14q/hardware.json`; parse JSON and in Child 1 run `CalBundle.from_file("<root>/hardware_configs/synthetic-heron-14q/hardware.json")` verifying `bundle.closed is True` after `close()`. | `fail` if core reference `hardware.json` files are missing, unreadable, or fail `CalBundle` load. |
| `C08_libqising_abi` | Optional (`warn`; `--skip-qising` skips) | Locate `libqising.{dylib,so,dll}` (`$QISING_LIB` else `<root>/build/libqising.*`). If absent (`H14`), return **`status: "warn"`** (even under `--strict`, where `overall_status` becomes `"strict_warn"` and exit code is **`1`**!) with tip `Run 'make qising' to build the sibling Ising/QUBO/D-Wave library`. If present, spawn isolated `python3 -I` Child 2 (`H10`, `Q3`), assert `"hyq" not in sys.modules`, import `qising`, verify `qising.QISING_ABI == 1` and `qising.abi_version() == 1`, construct `ctx = qising.Context()`, `bqm = qising.BQM(ctx, [0.0, 0.0], {(0, 1): -1.0})` (`ctx` first!), check `qising.sample(ctx, bqm, backend="cpu_sa", num_reads=16, seed=1).min_energy == -1.0`, close `bqm` & `ctx` (`bqm.closed and ctx.closed`). | `warn` (exit `0`, or exit **`1`** under `--strict`) if `libqising` is not built yet; `fail` (exit **`2`**) ONLY if a built `libqising` fails `dlopen`, `abi_version() == 1`, energy `-1.0`, handle closure, or `"hyq" not in sys.modules`! |
| `C09_optional_py_deps` | No (`pass`/`warn`) | Probe distributions `numpy`, `scipy`, `matplotlib`, `jupyterlab` (or `jupyter`), `nbconvert`, `qiskit`, `ffsim`, `dwave-ocean-sdk` **strictly via `importlib.metadata.version()` in-process (`H12`) — NEVER import any probed package!** | `pass` if `numpy` + `matplotlib` + (`jupyter` or `jupyterlab`) metadata are present; gentle `warn` if missing (noting core `hyq`/`qising` work right now with stdlib only, and giving exact `.venv` `pip install` command). |
| `C10_cuda_gpu` | No (`skip` on `--skip-gpu` or `Darwin`) | On `Darwin`, return `skip` (*"macOS uses the clean CPU stub (`HYQ_CUDA=0`) by design"*). On Linux/WSL2, probe `nvidia-smi` and `nvcc`, then query `hyq.gpu_info()` (and `qising.gpu_info()` in its own isolated probe if `libqising` exists). If `gpu_available()` is True, run a 2Q `GpuNoiselessSim` `<ZZ> == 1.0` smoke check (`sim.closed is True`). | `pass` if GPU live & verified; `skip` on macOS or CPU-only Linux without NVIDIA hardware; `warn` if `nvidia-smi` sees a GPU while `libhyq.so` was compiled with `HYQ_CUDA=0` (tip: rebuild with `HYQ_CUDA=1 CUDA_ARCH=-arch=sm_XX`). |
| `C11_icm_workspace` | Yes | Verify `AGENTS.md`, `CONTEXT.md`, `_tools/links.py`, and `_tools/check_boundaries.py` exist under `<root>`. | `fail` if workspace root structure is incomplete. |
| `C12_disk_and_build` | Yes | Check `shutil.disk_usage(root).free` (`warn` `< 1 GiB`, `fail` `< 64 MiB`) and verify `<root>/build` (or `<root>`) is writable. | `warn` / `fail` with scratch cleanup tip (`make clean` or `$SCRATCH` symlink on HPC). |

---

### 4.2 `_tools/hyq_portal.py` (+ `make docs-build`, `make docs-serve`, `make docs-check`)

#### 4.2.1 Architectural Decision: Output Directory & Private-Repository Safety (`build/portal/` vs `docs/`, `Q1`)

We evaluate the two candidate output architectures head-to-head:

| Criterion | Option (A): `build/portal/` (gitignored, built locally in `< 10 s`, zero `.github/` in repo) | Option (B): Committing generated static HTML into tracked `docs/` |
|---|---|---|
| **Git repo bloat & binary diffs** | **`0` bytes added to `.git`.** Notebooks (`4.1`–`4.17` + `manual/00`–`08`) contain dozens of base64 PNG plots; keeping generated HTML in `build/portal/` avoids duplicating ~35–50 MiB of base64 blobs on every doc tweak. | **Severe bloat:** every `.ipynb` re-execution rewrites multi-megabyte HTML files + `docs/assets/search_index.js`, inflating clone size permanently. |
| **Parallel multi-agent safety (`r028c` / `r028d`)** | **Zero merge conflicts.** `9` parallel `helium_writer`s edit disjoint `manual/0X_*/` folders; none touch shared generated `search_index.js` or `graph.js`. | **Guaranteed merge conflicts** on `docs/assets/search_index.js`, `docs/assets/graph.js`, and `docs/index.html` across every parallel round. |
| **ICM Invariants (#5, #8, #9) & `_tools/links.py`** | **100% compliant.** `build/` is already gitignored (`.gitignore` line 2). `build/portal/` emits zero `.md` files so `python3 -I _tools/links.py` requires zero `--skip` workarounds. One home per fact! | Violates ICM Invariant #5 (product build output mixed into source tree) and Invariant #8 (duplicate copies of every fact). |
| **Zero-build GitHub.com browsing** | **100% native!** `README.md`, `INSTALL.md`, `manual/TOC.md`, `manual/0X_*/lesson.md`, and `manual/0X_*/lesson.ipynb` render natively on GitHub.com (including Mermaid, `$...$` math, and notebook plots) without building anything. | Redundant on GitHub.com (raw HTML files in `docs/` render as unstyled source in GitHub's code viewer). |
| **Private-repo confidentiality (`Q1`)** | **`100%` private by default.** `origin` (`onurdanaci/hyq`) is **`PRIVATE`**, where enabling GitHub Pages on a personal account publishes the site to the open web. Shipping **no** `.github/workflows/pages.yml` prevents accidental public exposure! | Still requires Pages to render HTML, carrying the same public-exposure trap plus permanent git bloat. |

> **Frozen Architectural Decision (`Q1`): Option (A) — `build/portal/` (gitignored) + GitHub-native `manual/TOC.md`, with ZERO `.github/workflows/pages.yml` committed to the repository.**
> Generated HTML is NEVER committed to git, and `r028a` creates **no** `.github/` files. Locally (including offline or over an SSH tunnel to an HPC login node), `make docs-build` generates `build/portal/` in `< 10 s` using Python stdlib alone, and `make docs-serve` serves it safely on `127.0.0.1:8765`. (`file://` direct browser opening of `build/portal/index.html` is supported best-effort via `.js` index wrappers `H6`, and labeled `[UNTESTED IN BROWSER]` per `Q4`.)

#### 4.2.2 CLI Subcommands & Non-Invasive `Makefile` Targets (`H15`, `Q6`, `Q8`)

```text
python3 -I _tools/hyq_portal.py build [--out build/portal] [--reproducible] [--strict] [--quiet]
python3 -I _tools/hyq_portal.py serve [--dir build/portal] [--host 127.0.0.1] [--port 8765]
                                      [--allow-remote] [--open] [--no-build]
python3 -I _tools/hyq_portal.py check [--strict] [--require-manuals] [--json]
```

Additive phony targets appended **strictly at the bottom** of root `Makefile` (`Q8`: keeping `all` at `Makefile:65` as default goal, keeping `docs-check` out of `make test`, leaving `check-icm` untouched, and declaring `check-icm` as a prerequisite instead of duplicating its commands):

```makefile
.PHONY: doctor docs-build docs-serve docs-check
doctor:
	$(PYTHON) _tools/hyq_doctor.py

docs-build:
	$(PYTHON) -I _tools/hyq_portal.py build --out build/portal --reproducible

docs-serve:
	$(PYTHON) -I _tools/hyq_portal.py serve --dir build/portal --host 127.0.0.1 --port 8765

docs-check: check-icm
	$(PYTHON) -I _tools/hyq_portal.py check --strict
```

#### 4.2.3 Static Site Generator (`build`) — Content Manifest, Output Tree & Hardened Parsers (`H1`–`H6`, `H16`)

1. **Discovered Source Content Manifest (Graceful Bootstrap in `r028a` -> Stub Aware in `r028b` -> Full Enforcement in `r028d`):**
   - **Root pages:** `README.md`, `INSTALL.md` *(in `r028a`, before `r028b` lands `INSTALL.md` and `manual/`, `hyq_portal.py build` renders a polite `"Coming in r028b–r028d"` placeholder card if `INSTALL.md` or `manual/` is absent; in `r028b`, `status: stub` manual folders render a clean stub badge; at `r028d` close, `hyq_portal.py check --strict --require-manuals` enforces all `9` folders `00`–`08` as `status: verified`!)*.
   - **Manual ladder (`manual/`):** `manual/CONTEXT.md`, `manual/TOC.md`, and for each `00_install_and_doctor` .. `08_sibling_ising_qubo_dwave`: `CONTEXT.md`, `lesson.md`, and `lesson.ipynb`.
   - **ICM Glossary (`glossary/`):** `glossary/CONTEXT.md` + all `11` topic cards (`glossary/*.md`).
   - **Undergraduate Wiki (`wiki/`):** `wiki/CONTEXT.md` + all `15` chapters (`wiki/01-*.md` .. `wiki/15-*.md`) + static diagrams under `wiki/assets/` (copied safely after extension allowlisting `{.png, .jpg, .jpeg, .webp}` and H2 SVG sanitization for `.svg`).
   - **Jupyter Tutorials (`wiki/jupyter_tutorials/`):** `wiki/jupyter_tutorials/CONTEXT.md` + all `17` notebooks (`01_*.ipynb` .. `17_*.ipynb`).
   - **Examples Index:** `examples/README.md` and `examples/CONTEXT.md` (plus read-only syntax-highlighted views or repo-path copy pills for `examples/*.py` scripts referenced by manuals).
   - **Knowledge Graph Source:** Invokes `_tools/links.py`'s graph logic with stdlib only and augments the node/edge set with `.ipynb` links from `manual/` and `wiki/jupyter_tutorials/` so tutorials and notebooks appear as first-class clickable nodes in the Trail Viewer.

2. **Output Directory Layout (`build/portal/` — ZERO `.md` files emitted, `H1`, `H6`, `Q2`):**
   ```text
   build/portal/
   ├── index.html                           # Guided "Choose Your Starting Point" Navigator + Trail Progress + Quick Search
   ├── graph.html                           # Full-screen Interactive Offline Knowledge Graph & Trail Explorer
   ├── assets/
   │   ├── portal.css                       # Warm academic-modern light/dark theme, typography, print & WCAG AA styles
   │   ├── portal.js                        # < 30.0 KiB unminified vanilla JS: search, theme, progress, lightbox, canvas graph
   │   ├── search_index.js                  # < 2.0 MiB lazy-loaded JS wrapper: window.HYQ_SEARCH_INDEX = {...}; (H6)
   │   └── graph.js                         # < 512 KiB lazy-loaded JS wrapper: window.HYQ_GRAPH = {...}; (H6)
   └── pages/
       ├── README.html
       ├── INSTALL.html
       ├── manual/
       │   ├── TOC.html
       │   ├── 00_install_and_doctor/
       │   │   ├── lesson.html              # Rendered from lesson.md with "Switch to Notebook View" tab!
       │   │   └── lesson.nb.html           # Rendered from lesson.ipynb with "Switch to Guide View" tab!
       │   └── ... (01..08)
       ├── glossary/*.html
       ├── wiki/*.html
       ├── wiki/jupyter_tutorials/*.nb.html
       └── examples/README.html
   ```
   - **Mandatory `<meta>` CSP in `<head>` of EVERY generated `.html` page (`H1`, `Q2`):**
     ```html
     <meta http-equiv="Content-Security-Policy" content="default-src 'none'; base-uri 'none'; form-action 'none'; object-src 'none'; script-src 'self'; style-src 'self'; img-src 'self' data:; font-src 'self'; connect-src 'self'">
     ```
     *(Every generated `.html` file also contains **zero** `style=` attributes, **zero** `<style>` elements, **zero** inline executable `<script>` blocks, and **zero** inline DOM `<svg>` elements. Note explicitly in code/docs that browsers ignore `frame-ancestors` and `X-Frame-Options` inside `<meta http-equiv>` when opened via `file://` or static hosts, which is acceptable because the static portal has zero state-changing actions; `hyq_portal.py serve` additionally sends `frame-ancestors 'none'` and `X-Frame-Options: DENY` as HTTP headers.)*

3. **100% Stdlib Deterministic Markdown + All-or-Nothing Offline Math (`H16`) + Safe `<img>` Mermaid DAG Renderer (`H4`):**
   - **Protection Pass 0 (Placeholder Shielding Before Inline Markdown!):** Extract fenced code blocks (`` ``` `` / `~~~`), inline code spans (`` `...` ``), display math (`$$...$$`), and inline math (`$...$`, requiring non-space inner bounds so currency like `\$0` or `$5` never misfires!) into indexed sentinel tokens `\x00TOK_i\x00` **before** running emphasis (`*`/`_`) or link regexes. This prevents `$<Z_0 Z_1> + <Z_1 Z_2>$` from turning `_0 Z_` into `<em>0 Z</em>`.
   - **Supported GFM Block & Inline Grammar:**
     - YAML frontmatter (`--- ... ---`) parsed into metadata badges (`level`, `est_read_minutes`, `est_run_seconds`, `status`, `tags`).
     - ATX headings `#`..`######` with deterministic GitHub-compatible anchor slugs (`id="section-name"`, hover `#` permalink anchor, automatic right-rail `"On this page"` outline).
     - GFM pipe tables (`| col | col |` with alignment classes `.align-left`, `.align-center`, `.align-right` in `portal.css` — **never** inline `style="text-align:..."` per `Q2`!) wrapped in `<div class="table-scroll">`.
     - Fenced code blocks with language label (`python`, `c`, `cpp`, `sh`, `json`, `qasm3`), 1-click `"Copy"` button, and build-time regex syntax coloring (`<span class="tok-kw">`, `tok-str`, `tok-com`, `tok-num`).
     - GitHub-style alerts (`> [!NOTE]`, `> [!TIP]`, `> [!IMPORTANT]`, `> [!WARNING]`, `> [!CAUTION]`) AND warm styling for `> **Wait — why does this word exist?**` and `> **For LLM Agents Reading This**` callouts.
     - Nested unordered/ordered lists, task checkboxes `- [x]` / `- [ ]`, horizontal rules, bold/italic/strikethrough, allowlisted images (`H3`), and relative internal links (`../../wiki/03-noise-physics-and-cp.md#section` -> `../../wiki/03-noise-physics-and-cp.html#section`, `.ipynb` -> `.nb.html`).
   - **Offline-First All-or-Nothing LaTeX Math Rendering (`H16`, `Q5` — `97.6%` Measured Corpus Coverage, Zero CDN!):**
     - **Extended `~150`-Macro Symbol & Styling Table (`H16(a)`):** Covers the `139` distinct macros measured across the `2,885` expressions in `README.md`, `glossary/`, `wiki/`, and `4.1`–`4.17` (`2,817 / 2,885 = 97.6%` full render): full Greek lowercase/uppercase + variants (`\alpha`..`\omega`, `\Gamma`..`\Omega`, `\varepsilon`, `\varphi`, `\vartheta`, `\varrho`), quantum/linear-algebra operators (`\langle`, `\rangle`, `\otimes`, `\oplus`, `\ominus`, `\dagger`, `\hbar`, `\ell`, `\partial`, `\nabla`, `\infty`, `\forall`, `\exists`, `\emptyset`, `\perp`, `\parallel`, `\circ`, `\bullet`, `\star`, `\times`, `\cdot`, `\pm`, `\mp`, `\sum`, `\prod`, `\int`), relations & arrows (`\in`, `\notin`, `\subset`, `\subseteq`, `\cup`, `\cap`, `\le`, `\leq`, `\ge`, `\geq`, `\neq`, `\ne`, `\approx`, `\sim`, `\simeq`, `\equiv`, `\propto`, `\ll`, `\gg`, `\to`, `\rightarrow`, `\leftarrow`, `\leftrightarrow`, `\mapsto`, `\implies`, `\Rightarrow`, `\iff`, `\dots`, `\cdots`, `\ldots`, `\vdots`), named math operators (`\max`, `\min`, `\arg`, `\sup`, `\inf`, `\lim`, `\det`, `\dim`, `\ker`, `\cos`, `\sin`, `\tan`, `\exp`, `\ln`, `\log`, `\tanh`, `\cosh`, `\sinh`, `\operatorname{...}`), font/accent wrappers (`\mathrm{...}`, `\text{...}`, `\mathbf{...}`, `\mathcal{...}`, `\mathbb{...}`, `\hat{...}`, `\tilde{...}`, `\bar{...}`, `\overline{...}`, `\vec{...}`, `\dot{...}`), spacing commands (`\qquad`, `\quad`, `\,`, `\;`, `\:`, `\!`), delimiter sizing (`\left` and `\right` mapped to bare delimiter with `\left.`/`\right.` empty; `\big`, `\Big`, `\bigg`, `\Bigg`, `\bigl`, `\bigr`, `\Bigl`, `\Bigr` stripped cleanly), `\sqrt{...}`, `\frac{num}{den}`, and `_{...}` / `^{...}` (`<sub>` / `<sup>`).
     - **All-or-Nothing Per-Expression Fallback (`H16(b)`):** If an expression contains **any** unrecognized `\macro` or **any** `\begin{...}` environment (such as the `8` `pmatrix` and `6` `cases` blocks in `wiki/`), the **entire** expression falls back intact to HTML-escaped `<code class="math-raw">...</code>` — never emitting a misleading partial conversion!
     - **Parenthesized Fractions (`H16(c)`):** `\frac{a+b}{c}` renders as `(a+b)/c` (and `\frac{a}{b+c}` as `a/(b+c)`), wrapping numerator or denominator in parentheses whenever it contains more than a single atomic token.
     - **Strict HTML Escaping (`H16(d)`):** Literal `<`, `>`, and `&` inside math expressions are always HTML-escaped (`&lt;`, `&gt;`, `&amp;`) before emitting markup, with `title="<escaped raw LaTeX>"` hover tooltip on `<span class="math-inline">` / `<div class="math-display">`.
   - **Offline-First Sandboxed Mermaid DAG Rendering (`H4`, `Q5`):**
     - Supports `flowchart LR`, `flowchart TD`, `graph LR`, and `graph TD` blocks ONLY (`15` `flowchart LR` + `1` `flowchart TD` blocks in current repo). `sequenceDiagram`, `stateDiagram-v2`, and any unsupported grammar fall back cleanly to the styled collapsible `<pre>` diagram source card.
     - **Directive Stripping (`H4`):** Completely **ignores** `click`, `style`, `classDef`, `linkStyle`, and `%%{init:...}%%` lines so Mermaid directives can never inject links, styles, or event handlers.
     - **Fixed-Element XML + `<img>` Sandbox (`H4`):** Constructs the layered DAG strictly from XML-escaped node/edge labels and fixed SVG elements (`svg`, `defs`, `marker`, `g`, `rect`, `path`, `text` using presentation attributes only, zero `style=`), passes the generated XML through the **H2 SVG allowlist sanitizer**, base64-encodes it, and emits **`<img class="mermaid-svg" src="data:image/svg+xml;base64,..." alt="Mermaid flowchart">`** paired with `<details><summary>View Mermaid source</summary><pre>...</pre></details>`. **No SVG ever enters the HTML page DOM inline!**

4. **Native `.ipynb` Renderer & Allowlist Sanitization Architecture (`H2`, `H3`):**
   - Parses `.ipynb` as strict UTF-8 JSON, validating `cells[]` (`markdown`, `code`, `raw`).
   - **Code cells:** Render `In [execution_count]:`, syntax-highlighted source, Copy button, and `"jupyter lab <repo-relative-path>"` copyable command pill.
   - **Outputs (`outputs[]`):**
     - `stream` (`stdout`/`stderr`) and `execute_result` / `display_data` `text/plain`: strip ANSI terminal escapes, `html.escape(..., quote=True)`, and fold outputs `> 40` lines inside `<details class="output-fold">`.
     - `error` (`ename`, `evalue`, `traceback`): strip ANSI escapes, `html.escape`, render in coral error frame (and fail `hyq_portal.py check` on any non-stub `manual/**/*.ipynb`).
     - **`image/png` / `image/jpeg`:** Validate strict base64 (`base64.b64decode(..., validate=True)`) and exact magic header bytes (`\x89PNG\r\n\x1a\n` or `\xff\xd8\xff`), then emit `<img class="nb-plot" src="data:image/png;base64,..." alt="Notebook figure" loading="lazy">` wired to a native `<dialog>` lightbox.
     - **`image/svg+xml` Strict Local-Name Allowlist Sanitizer (`H2` — used for notebook SVGs, `wiki/assets/*.svg`, and `H4` Mermaid SVGs!):**
       1. **Pre-Parse Guards:** Verify strict UTF-8 decoding (reject non-UTF-8 bytes) and case-insensitively reject any input containing `<!DOCTYPE` or `<!ENTITY` **before** calling `xml.etree.ElementTree.fromstring` (load-bearing because stdlib `expat` expands internal general entities!).
       2. **Element Local-Name Allowlist:** Walk every element comparing `local_tag = elem.tag.rsplit('}', 1)[-1]`. Keep **only** elements in:
          `{"svg", "g", "rect", "line", "circle", "ellipse", "path", "polyline", "polygon", "text", "tspan", "title", "desc", "defs", "marker"}`.
          Drop any non-allowlisted element (along with its subtree), including namespaced `<svg:script>`, default-namespace `<script>`, `<style>`, `<foreignObject>`, `<animate>`, `<set>`, `<use>`, `<a>`, `<iframe>`, `<object>`, `<embed>`.
       3. **Attribute Local-Name Allowlist:** For each kept element, strip all attributes whose local name `attr.rsplit('}', 1)[-1]` is not in:
          `{"x", "y", "x1", "y1", "x2", "y2", "cx", "cy", "r", "rx", "ry", "width", "height", "viewBox", "d", "points", "transform", "fill", "stroke", "stroke-width", "opacity", "font-family", "font-size", "text-anchor", "dominant-baseline", "xmlns", "id", "markerWidth", "markerHeight", "refX", "refY", "orient", "markerUnits", "marker-end"}`.
          *(Drops every `style=` attribute, every `on*` event handler, and every `href` / `xlink:href`!)*
       4. **`url(...)` Fragment Pin:** In any kept attribute value, if `"url("` appears (case-insensitive after stripping whitespace/controls), require the entire `url(...)` token to match strictly `^url\(#[A-Za-z0-9_.-]+\)$` (local `<defs>` `#id` reference only); otherwise drop the attribute!
       5. **Render Exclusively via `<img>` Data URI:** Serialize sanitized UTF-8 XML, base64-encode, and emit `<img class="nb-svg" src="data:image/svg+xml;base64,..." alt="Quantum circuit SVG" loading="lazy">` — **NEVER** inline `<svg>` in the HTML DOM!
     - **`text/html` (Zero Raw Injection):** Never concatenate `text/html` into the page. If it parses cleanly into a simple data table (`<table>`, `<thead>`, `<tbody>`, `<tr>`, `<th>`, `<td>`, `<code>`, `<b>`, `<i>`, `<span>`, `<p>`, `<br>`) via `html.parser.HTMLParser`, rebuild emitting **only** those tags with **zero** attributes (except integer `colspan`/`rowspan` clamped to `1..32`) and all text escaped; otherwise render as `<details><summary>HTML output (escaped source)</summary><pre>...</pre></details>`.

#### 4.2.4 Cozy Academic-Modern UX Feature Set (`assets/portal.css` + `assets/portal.js`, `H6`, `Q2`, `Q4`)

1. **Visual Aesthetic & Accessibility (WCAG 2.1 AA Verified, Zero Inline Styles `Q2`):**
   - **Light theme ("Warm Parchment Study"):** Background `#FAF8F5`, elevated cards `#FFFFFF`, sidebar `#F3EFEA`, primary ink `#1C2229` (contrast `14.1:1`), muted ink `#525E6B` (contrast `5.9:1`), accent deep teal `#0F6B6E` & warm amber `#B45309`, code block surface `#F1ECE4` / dark slate `#161B22`.
   - **Dark theme ("Cozy Study Lamp"):** Background `#13171D`, elevated cards `#1B212A`, sidebar `#0F1318`, primary ink `#EAE6DF` (contrast `13.4:1`), muted ink `#9AA5B4` (contrast `6.1:1`), accent soft cyan `#4FD1C5` & warm gold `#F6AD55`.
   - **Theme & Typography Controls:** 1-click Sun/Moon toggle (`prefers-color-scheme` default + `localStorage['hyq_theme']` inside `try/catch`) and `Serif / Sans` prose toggle (`68ch` reading measure). All static styling uses CSS classes in `assets/portal.css`; dynamic JS geometry updates use CSSOM (`el.style.prop = ...`), which passes `style-src 'self'` cleanly (`Q2`).
   - **Accessibility:** `<a class="skip-link" href="#main-content">Skip to main content</a>`, semantic `<nav>`, `<main>`, `<aside>`, `<dialog>`, `:focus-visible` outlines, `aria-expanded` on sidebar groups, full keyboard navigation.
2. **"Choose Your Starting Point" Interactive Guided Navigator (`index.html`):**
   - Two pill selectors (`Brand New / High School` · `Undergrad Student` · `Quantum / HPC Researcher` · `Autonomous LLM Agent` x `macOS` · `Linux CPU/CUDA` · `Windows WSL2` · `HPC Cluster No-sudo/Slurm`) updating a **Tailored Cozy Playlist Card** with deep-link to `INSTALL.html#chapter-X`, copyable 2-line build & doctor command, and curated checklist of `manual/`, `wiki/`, and `4.x` tutorials.
3. **Breadcrumbs, Difficulty Badges & Local Progress Trail (`localStorage`):**
   - Page header badges: `[Difficulty: Level 0..3]`, `[~N min read · ~M s CPU run]`, `[Track: hyq ABI=3 | qising ABI=1]`, and `"Mark completed"` toggle.
   - Sidebar progress bar: `"My cozy learning trail: X / 9 manuals completed"` (wrapped in `try/catch` around `localStorage` so partitioned or disabled storage degrades gracefully to per-page state `Q4`).
4. **Instant Client-Side Full-Text Search via Lazy `assets/search_index.js` (`H6`, `Q4`):**
   - Triggered via `/` or `Cmd+K` / `Ctrl+K` (or clicking the sidebar search bar).
   - **Lazy `<script src>` Loading (`H6`):** Shipped as `build/portal/assets/search_index.js` assigning `window.HYQ_SEARCH_INDEX = {...};` (with `H5` `\u003c`/`\u003e`/`\u0026`/`\u2028`/`\u2029` escaping). On first search open, `portal.js` inserts `<script src="<rel_assets>/search_index.js">` via `document.createElement('script')` — 100% compatible with `script-src 'self'` on `http://127.0.0.1` AND avoids `fetch()` rejection on `file://` URLs (`file://` browsing explicitly documented as `[UNTESTED IN BROWSER]` per `Q4`).
   - **Compaction (`< 2.0 MiB` hard ceiling asserted on emitted `assets/search_index.js`):** Measured raw corpus across 31 Markdown files + 17 tutorial cell sources is `1,223 KiB` before the `600`-character excerpt cap and token deduplication; section entries store `{u, t, h, c, l, s, b, kw}` with base64 media and numeric arrays stripped.
   - **Scoring:** Exact API symbol match (`VQE`, `ReadoutFix`, `DQELocal`, `CutPlan`, `CPU_SQA_PIMC`, `HYQ_E_BUDGET`) `+50`, title prefix `+25`, heading prefix `+15`, body token prefix `+5`, with category filter chips.
5. **Offline Interactive Knowledge Graph & Trail Viewer via Lazy `assets/graph.js` (`H6`):**
   - Shipped as `build/portal/assets/graph.js` (`window.HYQ_GRAPH = {...};`, `< 512 KiB`), lazily loaded via `document.createElement('script')` when `graph.html` or the mini trail widget opens (**zero CDN scripts**).
   - Pure vanilla HTML5 `<canvas>` inside `assets/portal.js`: deterministic Python-computed layered coordinates (`Install` -> `Manual 00..08` -> `Glossary` / `Wiki 01..15` -> `Tutorials 4.1..4.17`) + pan, wheel zoom, drag, search filter, neighbor highlight, and click-to-open side card.

#### 4.2.5 Safe Local HTTP Server (`serve`) & Hard Security Invariants (`H1`–`H5`, `H7`, `Q2`)

1. **Loopback-Only `getaddrinfo` Resolution & DNS-Rebinding `Host` Header Guard (`H7`):**
   - Defaults strictly to `--host 127.0.0.1`.
   - **Startup `--host` Check (`H7`):** Unless `--allow-remote` is explicitly passed, resolve `(host, port)` with `socket.getaddrinfo(host, port, type=socket.SOCK_STREAM)` and verify that **every** returned socket address satisfies `ipaddress.ip_address(sockaddr[0].split('%')[0]).is_loopback == True` (so `--host localhost` works cleanly when resolving to `127.0.0.1` / `::1`, while `--host 0.0.0.0` or any non-loopback interface refuses to start with exit code **`2`** and prints the `ssh -L 8765:127.0.0.1:8765 ...` tip!). When `--allow-remote` IS passed, print a clear `WARNING` banner to `stderr`.
   - **Per-Request `Host` Header Check (`H7`):** Unless `--allow-remote` is active, inspect `self.headers.get("Host", "")` on every request and reject any request whose `Host` (lowercased) is not in `{f"127.0.0.1:{actual_port}", f"localhost:{actual_port}", f"[::1]:{actual_port}"}` (plus bare `"127.0.0.1"`, `"localhost"`, `"[::1]"` if `actual_port == 80`) with **`421 Misdirected Request`** (or **`403 Forbidden`**), closing DNS-rebinding attacks!
2. **Ephemeral Port Fallback & Clean Shutdown:**
   - Attempts `--port` (default `8765`); on `errno.EADDRINUSE` (unless `--strict-port`), probes `8766..8795` then OS port `0`, printing `http://127.0.0.1:<actual_port>/`.
   - Uses `ThreadingHTTPServer` (`daemon_threads = True`, `allow_reuse_address = True`) with clean `SIGINT`/`SIGTERM` `server_close()` handling.
3. **Filesystem `realpath` Jail & Zero Directory Listing:**
   - Permit `GET` and `HEAD` only (other HTTP methods -> `405 Method Not Allowed`).
   - Strip `?` query and `#` fragment, reject raw or percent-encoded NUL bytes (`\x00`, `%00`) and backslashes (`\`, `%5c`) before path resolution (`400` / `403`).
   - `urllib.parse.unquote` once, strip leading `/`, map `""` or trailing `"/"` to `"index.html"` (**never** invoke `list_directory()`!).
   - Compute `root_real = os.path.realpath(portal_dir)` and `cand_real = os.path.realpath(os.path.join(root_real, rel_path))`. Require `os.path.commonpath([root_real, cand_real]) == root_real` and `os.path.isfile(cand_real)`. Any `..`, `%2e%2e`, or symlink escaping `root_real` returns **`403`** or **`404`** without reading target bytes.
   - Strict extension->MIME allowlist (`.html`, `.css`, `.js`, `.json`, `.svg`, `.png`, `.jpg`, `.jpeg`, `.webp`, `.ico`, `.txt`); unknown extensions return `403`.
4. **Strict HTTP Security Headers (`H1`, `Q2`) & JSON Escaping (`H5`):**
   - Every HTTP response (`200`, `403`, `404`, `405`, `421`) sends:
     ```http
     Content-Security-Policy: default-src 'none'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'; object-src 'none'; script-src 'self'; style-src 'self'; img-src 'self' data:; font-src 'self'; connect-src 'self'
     X-Content-Type-Options: nosniff
     Referrer-Policy: no-referrer
     X-Frame-Options: DENY
     Cache-Control: no-store
     ```
     *(Note `style-src 'self'` with **zero `'unsafe-inline'`** per `Q2`, matching the `<meta http-equiv="Content-Security-Policy" ...>` tag emitted into every HTML file per `H1`!)*
   - **Safe JSON Serialization (`H5`):** Every `<script type="application/json" id="hyq-page-data">` block (and `search_index.js` / `graph.js` JSON payload) escapes `<`, `>`, `&`, `U+2028`, and `U+2029` as `\u003c`, `\u003e`, `\u0026`, `\u2028`, and `\u2029` so sequences like `<!--<script>` can never alter HTML tokenizer state.
5. **Hostile Input, URL Allowlist (`H3`) & Resource Guard Matrix (`build` & `check`):**
   - Reject any single source `.md`, `.ipynb`, or asset file `> 50 MiB` (`52,428,800` bytes) before reading into memory (`PortalSecurityError`).
   - **Strict Markdown Link & Image URL Allowlist (`H3`):**
     1. Run `u = html.unescape(raw_url)`.
     2. Delete all ASCII whitespace (`\t`, `\n`, `\r`, `\x0b`, `\x0c`, `' '`) and all C0 control characters (`\x00`–`\x1f`, `\x7f`).
     3. Lowercase scheme check:
        - **Links (`[text]({url})`):** allow ONLY relative local paths (no `:` before the first `/`, `?`, or `#`), same-page `#...` anchors, `http://...`, `https://...`, and `mailto:...`.
        - **Markdown images (`![alt]({url})`):** allow ONLY relative local paths resolving inside the workspace to allowlisted image types (`{.png, .jpg, .jpeg, .webp, .svg}`, with `.svg` sanitized via `H2`).
     4. Any non-allowlisted URL (`javascript:...`, `java\tscript:...`, `&#106;avascript:...`, `vbscript:...`, `file:...`, `data:...` in Markdown) renders as an inert `<span class="blocked-url">` and fails `build --strict` / `check --strict`.
   - Escape all raw HTML in Markdown prose (`<script>`, `<iframe>`, `<img onerror=...>`, `<!-- ... -->`) by HTML-escaping raw `<` and `>` outside parser-emitted AST nodes.
   - `--reproducible`: lexicographically sorted directory walks, POSIX relative paths, and deterministic build stamp (`SOURCE_DATE_EPOCH` or `"reproducible"`) producing bit-for-bit identical SHA-256 digests across consecutive builds.

#### 4.2.6 Performance, Size & Zero-Dependency Budgets (`H6`, `Q4`)

| Metric | Hard Ceiling | Target on Reference Fleet (`macOS arm64` / `laptop-01`) |
|---|---|---|
| Full-repo `hyq_portal.py build` wall time (`README` + `INSTALL` + `9` manuals + `11` glossary + `15` wiki + `17+9` `.ipynb`) | **`< 10.0 s`** | `~1.5 – 3.5 s` single-process Python stdlib |
| `build/portal/assets/search_index.js` uncompressed size (`H6`) | **`< 2.0 MiB`** (`2,097,152 B`) | `~450 – 850 KiB` |
| `build/portal/assets/graph.js` uncompressed size (`H6`) | **`< 512 KiB`** (`524,288 B`) | `~40 – 120 KiB` |
| `build/portal/assets/portal.js` unminified size | **`< 30.0 KiB`** (`30,720 B`) | `~18 – 26 KiB` |
| External Python third-party imports in `hyq_portal.py` & `hyq_doctor.py` | **`0`** (`python3 -I` + `sys.meta_path` firewall) | `0` (`stdlib` only) |
| External CDN / internet requests when opening any page in `build/portal/` | **`0`** (`CSP: default-src 'none'` in `<meta>` & HTTP) | `0` (`100%` offline) |

#### 4.2.7 Document & Notebook Integrity Validator (`hyq_portal.py check` / `make docs-check`, `H17`, `Q6`)

`python3 -I _tools/hyq_portal.py check [--strict] [--require-manuals] [--json]` enforces:
1. **Manual Ladder & Stub Lifecycle (`Q6`):**
   - Whenever `manual/TOC.md` exists, every `manual/0X_*` folder present on disk appears in `manual/TOC.md`.
   - When `--require-manuals` is passed (mandatory gate at `r028d` close!), all `9` folders `manual/00_install_and_doctor` .. `manual/08_sibling_ising_qubo_dwave` MUST exist with `CONTEXT.md`, `lesson.md`, and `lesson.ipynb`, **zero** files may carry `status: stub` in YAML frontmatter, and **zero** `lesson.ipynb` files may have `0` cells!
   - Without `--require-manuals` (during `r028b` and partial Wave 2), folders whose frontmatter declares `status: stub` must still pass valid YAML frontmatter, link resolution, valid `nbformat == 4` JSON on `lesson.ipynb`, and the `H17` banned-word scan, while full lesson-section and executed-cell checks apply to every `status: verified` folder.
2. **Link & Anchor Resolution:** Every relative link across `INSTALL.md`, `manual/**/*.md`, and Markdown cells inside `manual/**/*.ipynb` resolves to an existing file on disk (and `#anchor` slugs resolve when targeting `.md` files), and passes the `H3` URL allowlist.
3. **Verified Lesson Structure (`status: verified`):** Every verified `manual/0X_*/lesson.md` contains valid YAML frontmatter, the `"For LLM Agents Reading This"` block, a `"Try breaking it on purpose!"` checkpoint, a `"You just leveled up!"` milestone, top & bottom navigation bars, and a `"Go Deeper"` Jump Box.
4. **Verified Notebook Execution & Sibling Firewall (`status: verified`):** Every verified `manual/0X_*/lesson.ipynb` has `nbformat == 4`, `>= 1` code cell, **every non-empty code cell executed** (`execution_count` non-null), **`0` `"output_type": "error"` outputs**, at least **`1` embedded `image/png` plot output** (`> 1 KiB` valid PNG header), and in `08_sibling_ising_qubo_dwave/lesson.ipynb` zero occurrences of `import hyq` or `from hyq`.
5. **Unified Application-Domain Banned-Word Firewall (`H17`):** Scans `INSTALL.md`, `manual/**/*.md`, **AND** `manual/**/*.ipynb` (all cell sources and text outputs) using `BANNED_WORDS` imported directly from `_tools/check_boundaries.py` (one source of truth, zero edits to `check_boundaries.py`) extended in-memory to match singular, plural, participial (`-ing`), and adjectival (`-ular` / `-ulars`) forms case-insensitively on word boundaries.

---

### 4.3 Test Suite Placement Justification & Reconciled Kill Gates (`G1`–`G8`)

**Why `_tools/tests/test_onboarding_ux.py` (and NOT `acceptance/`):**
1. Under ICM Invariant #1 (*"One folder, one job"*), `acceptance/` (`acceptance/CONTEXT.md`) runs the multi-algorithm scientific physics gates (`A1`, `A2`, `A4` in `acceptance/run_acceptance.py`) against `libhyq`.
2. `_tools/hyq_doctor.py` and `_tools/hyq_portal.py` are stdlib-only workspace tools in `_tools/`. Placing their adversarial XSS, allowlist, DNS-rebinding, path-traversal, determinism, and subprocess-crash test suite in `_tools/tests/test_onboarding_ux.py` keeps `_tools/` self-contained and executable in `< 3 s` via `python3 -I -m unittest _tools/tests/test_onboarding_ux.py`.

**Exact Reconciled Kill Gates (`G1`–`G8`) Enforced by `_tools/tests/test_onboarding_ux.py`:**

| Gate | Target | Falsifiable Pass Criterion (Incorporating All `p028-opus-redteam-review.md` §3 Pins) |
|---|---|---|
| **`G1`** | `hyq_doctor.py` live ABI, Bell tuple API, strict exit codes & crash isolation | **(a)** Against built `libhyq`, `--json --skip-gpu` exits `0` (`overall_status == "healthy"`), parses against Schema `1.0`, confirms `C05` **`details.lib_abi == 3`** from live `hyq._abi.LIB_ABI` (`H8`), confirms `C06` pinned values (`|zz_mean - 1.0| < 1e-12`, `|xx_mean - 1.0| < 1e-12`, `|p00_mean - 0.5| < 1e-12`, `exact_flags == 3`, `set(counts_keys).issubset({0, 3})`, `counts_total == 256`, `counts_flags == 2`, `handle_closed is True` per `H9`), and `C07` `CalBundle` smoke pass;<br>**(b)** with `HYQ_LIB=/nonexistent/libhyq.so`, exits **`2`** (`overall_status == "failure"`) with non-empty OS-aware `fix_tip`;<br>**(c)** against a temp `--root` workspace containing `libhyq` without `build/libqising.*` (and `QISING_LIB` unset), `C08.status == "warn"`, `--strict` sets `overall_status == "strict_warn"` and exits **exact code `1`** (`H14`), while `--strict --skip-qising` (with `warn == 0` or mocked deps) exits `0`;<br>**(d)** copy the first **`4 KiB` (`4096 B`)** of built `libhyq` to a temp file and set `HYQ_LIB` to it: `C05` reports `status == "fail"`, `hyq_doctor.py` exits **`2`**, its `--json` output still parses cleanly, and the parent process never crashes (`H10`)! |
| **`G2`** | Subprocess `-I` `hyq` <-> `qising` isolation | Verify `hyq_doctor.py` parent process has `'hyq' not in sys.modules` and `'qising' not in sys.modules`, uses `python3 -I` child invocations (`<= 4` subprocesses total, `H10`), and when both `libhyq` and `libqising` exist, both `C05`–`C07` and `C08` pass in separate isolated children without ever co-loading both libraries. |
| **`G3`** | `hyq_portal.py` `sys.meta_path` stdlib firewall | Install a `sys.meta_path` blocker forbidding `{numpy, scipy, matplotlib, markdown, jinja2, nbconvert, nbformat, yaml, pygments, bs4, qiskit, ffsim, dwave, hyq, qising}` and run a full `hyq_portal.py build` + `check` -> `0` `ImportError`s. |
| **`G4`** | Full-repo build, meta CSP, zero inline styles/SVGs & `.js` size ceilings | Run `hyq_portal.py build --out <tmp>/portal --reproducible` on the real repository: wall time **`< 10.0 s`**, **`assets/search_index.js < 2.0 MiB`** (`H6`), **`assets/graph.js < 512 KiB`** (`H6`), **`assets/portal.js < 30.0 KiB`**, **`0` `.md` files** inside `<tmp>/portal`, **exact `<meta http-equiv="Content-Security-Policy" ...>` (with `style-src 'self'`, zero `'unsafe-inline'`) present on EVERY generated `.html` page (`H1`, `Q2`)**, **`0` `style=` attributes and `0` `<style>` elements in any `.html` (`Q2`)**, **`0` inline `<svg>` elements in any `.html` (`H4`)**, `0` external `http://`/`https://` subresources, and `0` inline executable `<script>` blocks. |
| **`G5`** | Hostile XSS, SVG allowlist, URL allowlist, Mermaid, JSON, math & **negative-control proof** | Feed hostile `.md` and `.ipynb` fixtures containing:<br>(1) `<script>alert(1)</script>` in prose, YAML frontmatter, tables, and notebook `text/html`;<br>(2) namespaced `<svg:script>` and default-namespace `<svg xmlns="http://www.w3.org/2000/svg"><script>...</script></svg>` (`H2`);<br>(3) `java\tscript:alert(1)`, `java\nscript:alert(1)`, and `&#106;avascript:alert(1)` in Markdown links/images (`H3`) and SVG `href`/`xlink:href` (`H2`);<br>(4) SVG `<animate attributeName="href" to="javascript:alert(1)"/>`, `style="fill:url(http://x)"`, `<!DOCTYPE svg [<!ENTITY a "x">]>`, and non-UTF-8 bytes (`H2`);<br>(5) Mermaid `flowchart LR` containing `click A "javascript:alert(1)"` and a node label containing `<script>` (`H4`);<br>(6) a page-data JSON string containing `<!--<script>` (`H5`);<br>(7) `$<Z_0 Z_1> + <Z_1 Z_2>$` underscore math, multi-token `\frac{a+b}{c}` -> `(a+b)/c`, and `\begin{pmatrix}` / unknown macro whole-expression `<code class="math-raw">` fallback (`H16`);<br>(8) a sparse `> 50 MiB` file (`PortalSecurityError`).<br>Assert every output is `100%` inert **AND run the exact same SVG/URL fixtures against a ~25-line v1-style denylist reference kept inside `test_onboarding_ux.py`, asserting that at least `1` hostile fixture bypasses the v1 denylist while `0` bypass `hyq_portal.py`'s allowlists**! |
| **`G6`** | `hyq_portal.py serve` jail, symlink, `Host` DNS-rebinding & CSP audit | Spin up `hyq_portal.py serve` on `127.0.0.1` ephemeral port `0` with an out-of-tree symlink inside `portal_dir`:<br>(1) `GET /` with `Host: 127.0.0.1:<port>` returns `200` with exact HTTP `Content-Security-Policy` (`style-src 'self'`, `frame-ancestors 'none'`), `X-Content-Type-Options: nosniff`, `Referrer-Policy: no-referrer`, `X-Frame-Options: DENY`;<br>(2) `GET /` with **`Host: evil.example`** returns **`421` or `403`** (`H7`);<br>(3) `GET /../Makefile`, `GET /%2e%2e/Makefile`, `GET /pages/../../Makefile`, `GET /escape_symlink.html`, `GET /index.html%00.png`, and `GET /pages/` all return `403` or `404` and leak `0` bytes;<br>(4) `POST /` returns `405`;<br>(5) `--host localhost` (loopback `getaddrinfo`) is **allowed** without `--allow-remote`, whereas `--host 0.0.0.0` without `--allow-remote` exits **`2`** before binding (`H7`)! |
| **`G7`** | Deterministic reproducible build | Run `hyq_portal.py build --reproducible` twice (`t` and `t + 1.1 s`) into two separate directories and assert identical file trees and **100% bitwise-identical SHA-256 hashes** across every generated `.html`, `.css`, and `.js` file. |
| **`G8`** | `hyq_portal.py check` validator, stub gate & banned-word firewall | Verify `check` rejects: (a) broken relative links / disallowed URL schemes in `INSTALL.md` or `manual/`; (b) a verified `lesson.ipynb` with an unexecuted code cell, `"output_type": "error"`, or missing `image/png` plot; (c) a `08` notebook containing `import hyq`; (d) any `INSTALL.md`, `manual/**/*.md`, or `manual/**/*.ipynb` fixture containing singular, plural, `-ing`, or `-ular` forms derived from `_tools/check_boundaries.py`'s `BANNED_WORDS` (`H17`); and (e) under `--require-manuals`, any `manual/0X_*/` folder still at `status: stub` or `0`-cell `.ipynb` (`Q6`). |

---

## 5. Phase 18 Round Split, Explicit Stub-to-Writer Ownership Transfer & Reconciled `Q1`–`Q8` Decisions

### 5.1 Four-Round Decomposition & Disjoint File Ownership (`Q1`, `Q6`, `Q8`)

Phase 18 executes in **4 cleanly bounded Polemos rounds (`r028a`–`r028d`)** organized into **2 parallel waves**, ensuring zero file-edit collisions across up to `9` concurrent writer agents and `0` self-audits (Workspace Law #3):

```mermaid
flowchart LR
    P028["p028 v1 Blueprint (Carbon)"] --> REV["p028-opus-redteam-review.md (Opus)"]
    REV --> P028V2["p028 v2 Reconciled & r028a-d Briefed"]
    P028V2 --> R28A["Wave 1A: r028a-ux-portal-doctor (Opus Strike -> Carbon Polemos)"]
    P028V2 --> R28B["Wave 1B: r028b-install-and-toc (Helium Writers -> Opus Polemos)"]
    R28A --> R28C["Wave 2A: r028c-manuals-foundations-00-04 (5x Disjoint Helium Writers -> Opus Polemos)"]
    R28B --> R28C
    R28A --> R28D["Wave 2B: r028d-manuals-algorithms-05-08 (4x Disjoint Helium Writers -> Opus Polemos)"]
    R28B --> R28D
```

| Round ID | Wave | Strike Agent(s) | Exact Disjoint Files Owned & Ownership Transfer Contract | Independent Polemos Referee | Mandatory Gate Commands for `check.md = pass` |
|---|---|---|---|---|---|
| **`r028a-ux-portal-doctor`** | Wave 1 | `claude-opus-hitman` (`1` staff systems builder) | `_tools/hyq_doctor.py`, `_tools/hyq_portal.py`, `_tools/tests/test_onboarding_ux.py`, root `Makefile` (bottom-append `.PHONY: doctor docs-build docs-serve` + `docs-check: check-icm` ONLY per `Q8`). **NO `.github/` files (`Q1`)!** Zero edits to `include/`, `core/`, `alg/`, `py/`, `ising/`, or `check-icm`. | **`carbon` (`Gemini Carbon (High)`)** (cold red-team audit of `H1`–`H17`, `G1`–`G8`, XSS/SVG/URL allowlists, `Host` rebinding, subprocess crash isolation) | `python3 -I -m unittest _tools/tests/test_onboarding_ux.py`, `make doctor`, `make docs-build`, `make docs-check`, `make test` |
| **`r028b-install-and-toc`** | Wave 1 *(parallel with `r028a`)* | `helium-writer` (`2` disjoint writers: **B1** `INSTALL.md`; **B2** `manual/` TOC/stubs + root pointers) | `INSTALL.md`, `manual/CONTEXT.md`, `manual/TOC.md`, `manual/_index.md` (`index.py`), minimal `status: stub` scaffolds in `manual/00_install_and_doctor/` .. `manual/08_sibling_ising_qubo_dwave/` (`CONTEXT.md`, `lesson.md`, 0-cell nbformat-4 `lesson.ipynb`), and small onboarding links in `README.md`, `AGENTS.md`, `CONTEXT.md`.<br>**Explicit Ownership Hand-Off (`Q6`):** At `r028b` `04_aufhebung`, ownership of `manual/00_*`..`04_*` transfers exclusively to `r028c` (`W0`..`W4`) and `manual/05_*`..`08_*` transfers exclusively to `r028d` (`W5`..`W8`). | **`claude-opus-hitman`** | `python3 -I _tools/index.py manual`, `python3 -I _tools/links.py`, `python3 -B _tools/check_boundaries.py`, extended banned-noun scan (`0` hits), `[BUILD-SPEC ONLY]` & `Q1`/`Q7` accuracy audit |
| **`r028c-manuals-foundations-00-04`** | Wave 2 *(after Wave 1)* | `helium-writer` (**`5` strictly disjoint writers** `W0`..`W4`, each owning ONLY its single transferred folder!) | **W0:** `manual/00_install_and_doctor/{CONTEXT.md,lesson.md,lesson.ipynb}`<br>**W1:** `manual/01_qubits_gates_and_first_circuit/{CONTEXT.md,lesson.md,lesson.ipynb}`<br>**W2:** `manual/02_compiling_and_hardware_configs/{CONTEXT.md,lesson.md,lesson.ipynb}`<br>**W3:** `manual/03_noiseless_vs_noisy_simulators/{CONTEXT.md,lesson.md,lesson.ipynb}`<br>**W4:** `manual/04_error_mitigation_and_inspection/{CONTEXT.md,lesson.md,lesson.ipynb}`<br>*(Plus coordinator `python3 -I _tools/index.py manual`; zero edits to `TOC.md`, `05..08`, or `Makefile`!)* | **`claude-opus-hitman`** (re-executes `00`–`04` `.ipynb` cold, visually inspects every PNG plot, audits voice, `ExitStack`, `LIB_ABI`, honesty flags & math) | Every `00`–`04` `.ipynb` runs `< 10 s` on CPU with `0` errors, `status: verified`, & closed handles; `python3 -I _tools/index.py manual`; `make docs-check`; `make docs-build` |
| **`r028d-manuals-algorithms-05-08`** | Wave 2 *(parallel with `r028c`)* | `helium-writer` (**`4` strictly disjoint writers** `W5`..`W8`, each owning ONLY its single transferred folder!) | **W5:** `manual/05_optimizers_and_config_files/{CONTEXT.md,lesson.md,lesson.ipynb}`<br>**W6:** `manual/06_your_first_algorithms/{CONTEXT.md,lesson.md,lesson.ipynb}`<br>**W7:** `manual/07_advanced_dqe_cutting_and_cloud/{CONTEXT.md,lesson.md,lesson.ipynb}`<br>**W8:** `manual/08_sibling_ising_qubo_dwave/{CONTEXT.md,lesson.md,lesson.ipynb}` *(strictly `assert "hyq" not in sys.modules`!)*<br>*(Followed by final `python3 -I _tools/index.py manual` & full `--require-manuals` verification once `r028c` + `r028d` both land!)* | **`claude-opus-hitman`** (re-executes `05`–`08` cold, verifies `08` `'hyq' not in sys.modules`, runs `--require-manuals`, `G1`–`G8`, & live portal visual audit) | Every `05`–`08` `.ipynb` runs `< 10 s` on CPU with `0` errors; `python3 -I _tools/index.py manual`; `python3 -I _tools/hyq_portal.py check --strict --require-manuals`; `make doctor`; `make docs-check`; `make docs-build`; `make test` |

---

### 5.2 Reconciled Red-Team Architectural Decisions (`Q1`–`Q8` Frozen Answers)

For audit traceability against [p028-opus-redteam-review.md](p028-opus-redteam-review.md) §2:

1. **`Q1` (`build/portal/` & No `.github/workflows/pages.yml`):** Frozen on Option (A) gitignored `build/portal/` emitting zero `.md` files + GitHub-native `manual/TOC.md`. Because `onurdanaci/hyq` is `PRIVATE` (and personal-account GitHub Pages publishes built sites publicly), `r028a` ships **no** `.github/` files; `INSTALL.md` Ch. 5 shows the ~25-line workflow strictly as an opt-in snippet with an explicit public-exposure warning.
2. **`Q2` (Meta + HTTP CSP without `'unsafe-inline'`, plus `H1`–`H5` Allowlists):** Emit `<meta http-equiv="Content-Security-Policy" ...>` in every `.html` page (`H1`), drop `'unsafe-inline'` from `style-src` (`style-src 'self'`), assert zero `style=` attributes and zero `<style>` elements in `G4`, enforce the local-name SVG allowlist (`H2`), URL allowlist (`H3`), `<img>`-sandboxed Mermaid DAG (`H4`), and full `\u003c` JSON escaping (`H5`).
3. **`Q3` (`python3 -I` Subprocess Isolation & Unbuilt `libqising` Exit Code):** Frozen on `[sys.executable, "-I", "-c", PROBE, str(root/"py")]` (`<= 4` child processes: combined `C05+C06+C07` `hyq` probe, `C08` `qising` probe with `BQM(ctx, ...)`, optional GPU probe, and compiler probe; `H10`). Unbuilt `libqising` remains `status: "warn"` (`exit 0` normally; `overall_status: "strict_warn"`, **`exit 1`** under `--strict`; `H14`).
4. **`Q4` (Lazy `.js` Search/Graph Wrappers & `file://` Honesty Label):** Emit `assets/search_index.js` (`< 2.0 MiB`) and `assets/graph.js` (`< 512 KiB`) loaded lazily via `document.createElement('script')` (`H6`), avoiding `file://` `fetch()` failures, and label `file://` direct browser viewing `[UNTESTED IN BROWSER]`.
5. **`Q5` (`~150`-Macro All-or-Nothing Offline Math & Flowchart-Only Mermaid):** Extend math table to `~150` macros (`97.6%` corpus coverage), fall back whole-expression to `<code class="math-raw">` on any unknown macro or `\begin{pmatrix}`/`\begin{cases}`, parenthesize multi-token `\frac{a+b}{c}` (`H16`), and restrict Mermaid DAG rendering to `flowchart`/`graph` `LR`/`TD` via `<img>` (`H4`).
6. **`Q6` (`r028b` Stubs + Explicit Ownership Hand-Off + `--require-manuals`):** `r028b` scaffolds `status: stub` `CONTEXT.md`, `lesson.md`, and 0-cell nbformat-4 `lesson.ipynb` across `manual/00_*`..`08_*` so `links.py` passes immediately, transferring ownership of `00..04` to `r028c` (`W0..W4`) and `05..08` to `r028d` (`W5..W8`) at `r028b` aufhebung; `hyq_portal.py check --strict --require-manuals` rejects any surviving stub at `r028d` close.
7. **`Q7` (Windows Python `3.8+` `ctypes.CDLL` DLL Search & `[BUILD-SPEC ONLY]` Tags):** Source-verified zero bare `long`/`c_long` across `include/` and `py/`. `INSTALL.md` Ch. 3 Path 3B adds the Python `3.8+` `os.add_dll_directory()` / co-located MinGW runtime DLL rule (not `PATH`) and tags non-source-derivable compiler claims inline with `[BUILD-SPEC ONLY]`.
8. **`Q8` (Append-Only `Makefile` Targets with `docs-check: check-icm`):** Append `doctor`, `docs-build`, `docs-serve`, and `docs-check: check-icm` at the bottom of `Makefile` without touching `all`, `make test`, or `check-icm` and without duplicating `links.py`/`check_boundaries.py` lines.
