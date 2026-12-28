---
title: "Proposal 028 review: claude-opus-hitman reciprocal pre-flight red-team of the Phase 18 onboarding & UX blueprint"
description: "Answers to Q1-Q8 of p028 v1 §5.2, 17 hardening items (H1-H17) to fold into v2 before r028a/01_brief freezes, kill-gate pins for G1/G4/G5/G6, and the repo evidence behind each"
status: review
header: "none (no ABI change; reviews _tools/hyq_doctor.py, _tools/hyq_portal.py, Makefile phony targets, INSTALL.md, manual/)"
---

# Proposal 028 review — `claude-opus-hitman` pre-flight red-team of the Phase 18 blueprint

Reviewer: `claude-opus-hitman`, the strike agent for r028a and the auditor for r028b–r028d. Blueprint: [p028-onboarding-manuals-ux-blueprint.md](p028-onboarding-manuals-ux-blueprint.md) (Carbon, 07d89bc).
Method: I read §1.4, §2 Ch. 3, §4 and §5 cold against `py/hyq/_abi.py`, `py/hyq/backends.py`, `py/qising/`, `Makefile`, `_tools/links.py`, `_tools/check_boundaries.py` and `_tools/dispatch.py`. I ran every probe the doctor specifies on Air, and I measured the corpus the portal must render.

**Verdict: `ABI_BLOCKER_DETECTED: NO`. Option (A) and the round split are sound. v1 is not ready to freeze.**
- Four security gaps are real and reproducible:
  - CSP is absent outside `serve` (H1).
  - The SVG denylist is bypassable (H2).
  - The URL scheme check is bypassable (H3).
  - The inline Mermaid SVG is unsanitized DOM (H4).
- Two doctor checks cannot fail as written (H8, H14), which breaks the honesty rule that a reported check must be able to fail.
- One proposed file would publish a private repository to the public web (Q1).
- Everything else is pinning: exact API calls, exit codes and file ownership.

## 1. Hardening items to fold into v2

| # | Change | Why (evidence) |
|---|---|---|
| **H1** | Emit `<meta http-equiv="Content-Security-Policy" content="default-src 'none'; base-uri 'none'; form-action 'none'; object-src 'none'; script-src 'self'; style-src 'self'; img-src 'self' data:; font-src 'self'; connect-src 'self'">` in **every** generated page. Keep the HTTP header in `serve` as well. G4 asserts the meta tag on every `.html`. | §4.2.5 delivers CSP only as `serve` response headers. A page opened via `file://` (§4.2.1's offline use case) or GitHub Pages (which cannot set custom headers) runs with **no CSP**. The sanitizers are therefore the primary defense, not CSP. `frame-ancestors` and `X-Frame-Options` are ignored in meta. That is acceptable because the portal has no state-changing actions, but the docs must say so. |
| **H2** | Replace the SVG denylist with an **allowlist**, and compare **local names** (`tag.rsplit('}',1)[-1]`).<br>Elements: `svg g rect line circle ellipse path polyline polygon text tspan title desc defs`.<br>Attributes: presentation and geometry only (`x y x1 y1 x2 y2 cx cy r rx ry width height viewBox d points transform fill stroke stroke-width opacity font-family font-size text-anchor dominant-baseline xmlns`).<br>Drop every `style` attribute and `<style>` element. Allow `url(...)` only as `url(#id)`.<br>Reject `<!DOCTYPE`/`<!ENTITY` case-insensitively **before** parsing, and reject non-UTF-8 input. | Verified on Air with stdlib `ElementTree` (Python 3.12):<br>(1) `<script>` inside `xmlns="http://www.w3.org/2000/svg"` has tag `{http://www.w3.org/2000/svg}script`, so a `tag == "script"` check hits **0** times.<br>(2) `xlink:href=" java\tscript:…"` survives `.strip().lower().startswith("javascript:")`.<br>(3) `<animate attributeName="href" to="javascript:…">` and `style="fill:url(http://evil/x)"` are not covered by v1 at all.<br>(4) ET **expands internal entities** (`<!ENTITY b "&a;&a;&a;">` was expanded), so the textual DOCTYPE reject is load-bearing.<br>The allowlist costs nothing: `hyq.draw(..., "svg")` emits only `svg rect line circle text` with the attributes above. |
| **H3** | Use a URL **allowlist** for Markdown links and images. Steps: `html.unescape`, then delete all ASCII whitespace and C0 controls, then lowercase, then permit only relative paths, `#…`, `http:`, `https:` and `mailto:`. Images may be relative local paths only (notebook images remain `data:image/png|jpeg` after magic-byte checks). Anything else becomes an inert `<span>` and fails under `--strict`. | v1 denylists `javascript: vbscript: file: data:text/html`. `&#106;avascript:` (if entities pass through), `java\nscript:` and `data:image/svg+xml` all slip past a denylist. |
| **H4** | Build the Mermaid DAG SVG only from XML-escaped labels and a fixed element set (`rect`, `path`, `text`, `marker`). **Ignore** the `click`, `style`, `classDef`, `linkStyle` and `%%{init}%%` directives. Better still, render it through the same `data:image/svg+xml` `<img>` path as notebook SVGs (H2), so that no generated SVG ever enters the DOM. | §4.2.3 emits the DAG as **inline** `<svg>` in the page DOM. That is the one place where an `<a href>` or `onclick` in our own output would be live, and Mermaid's `click A "javascript:…"` directive is the classic vector. Measured inventory: 15 `flowchart LR` and 1 `flowchart TD` blocks (supported), plus 2 `sequenceDiagram` and 1 `stateDiagram-v2` (these fall back to the source card). |
| **H5** | JSON inside `<script type="application/json">` must escape `<`, `>`, `&`, U+2028 and U+2029 as `\u003c` and similar. Escaping only `</` is not enough. | `<!--` followed by `<script` inside a script block puts the HTML tokenizer into the script-data-escaped state, where `</script>` handling changes. Full `\u003c` escaping makes the block inert regardless of content. |
| **H6** | Ship the search index and graph as `assets/search_index.js` and `assets/graph.js` (`window.HYQ_SEARCH_INDEX = {...};`). Insert them lazily with `document.createElement('script')` on first search or graph open. The size ceilings apply to the `.js` files. | See Q4. `fetch()` of `file://` URLs is refused by Chromium and Firefox, so a JSON-plus-fetch portal has no search offline. Dynamic `<script src>` from 'self' is allowed by `script-src 'self'`. |
| **H7** | `serve` rejects any request whose `Host` header is not `127.0.0.1:<port>`, `localhost:<port>` or `[::1]:<port>` with `421` (or `403`). The rejection is waived only under `--allow-remote`. Resolve `--host` with `getaddrinfo`, and require **every** result to be loopback, because `ipaddress.ip_address("localhost")` raises. | DNS rebinding lets any website the user visits read a loopback server. The content is public docs, so the impact is low, but the fix is three lines and closes the class. |
| **H8** | C05 must assert the **library-reported** ABI, `hyq._abi.LIB_ABI == 3`, and report it in `details`. | `hyq.HYQ_ABI` is the Python literal `HYQ_ABI = 3` (`py/hyq/_abi.py:14`), so the v1 check cannot fail. The real check reads `_probe.contents.abi` from a live vtable (`_abi.py:322-329`). The 30-struct check (`_abi.py:249-254`) compares the ctypes mirrors against constants, so it catches mirror drift, not a foreign `.so`. qising already pairs the literal with `qising.abi_version()`; hyq needs the same. |
| **H9** | Pin C06 to the real API:<br>`means, var, flags, _ = sim.eval_averages(c, [ZZ, XX, P00], shots=0)` with `P00 = Observable([("II",.25),("ZI",.25),("IZ",.25),("ZZ",.25)])` (there is no projector observable).<br>`flags == HYQ_FLAG_EXACT \| HYQ_FLAG_NOISELESS == 3`.<br>`counts, cflags, _ = sim.eval_counts(c, shots=256)`. | Measured on Air: means `[1.0000000000000002, 1.0000000000000002, 0.5000000000000001]`, flags `3`, counts `{0: 114, 3: 142}`, `cflags == 2`, and `sim.closed is True` after `close()`. All tolerances in §4.1.3 hold. Both methods return tuples, and `RefStatevector` is not needed. |
| **H10** | Probe command: `[sys.executable, "-I", "-c", PROBE, str(root/"py")]`, where `PROBE` does `sys.path.insert(0, sys.argv[1])` and prints **one** sentinel-prefixed JSON line. A missing sentinel line, `TimeoutExpired`, or any nonzero return code maps to `fail` with the tail of stderr in `details`. | `-I` ignores `PYTHONPATH`, so v1's environment-only path wiring would fail under isolation. Dropping `-I` lets a stray `hyq/` or `json.py` in the current directory shadow the real one. On Windows a crashed child returns a **positive** NTSTATUS (`3221225477`), so `returncode < 0` misses it. One cold C06 probe, including interpreter start, takes **0.20 s** wall on Air. |
| **H11** | C04: report `HYQ_USE_GPU` informationally. Warn only on values that no consumer accepts (`"" "0" "1"`, case- and whitespace-insensitive). Drop the 11-token allowlist. | No library code reads `HYQ_USE_GPU`: `py/hyq/` has zero references. It is a per-script convention in `examples/cut_forge_workflows.py`, `examples/dqe_cooling_demo.py` and Tutorials 4.6, 4.10, 4.11 and 4.17, and they parse it differently. A doctor-defined grammar would invent a contract nobody implements. |
| **H12** | C09 uses `importlib.metadata.version()` only and never imports the probed package. | Importing qiskit or matplotlib cold costs on the order of a second each, which alone blows the < 2 s doctor budget (p028 line 260). Installed-ness is all C09 needs. |
| **H13** | C01's forbidden-host check matches the `snellius` substring exactly as `_tools/dispatch.py:47-54` does. **Do not** widen it to `surf`. | laptop-02's hostname is `surf-macbookpro`, so a `surf` match would make the doctor fail on a fleet machine. |
| **H14** | Pin `--strict` semantics. An unbuilt libqising keeps `status: "warn"` in JSON, `overall_status: "strict_warn"`, and **exit 1**. Only a *built* library that fails ABI, energy or isolation gives `fail` and exit 2. G1(c) asserts exactly 1. | §4.1.1 says strict upgrades warn to exit 1, while §4.1.3 C08 says "`fail` under `--strict`" (exit 2). G1(c) accepts "1 or 2", a gate that passes under both contradictory specs. |
| **H15** | `--check-out PATH` refuses any path under `agent_notebook/` (exit 2), or the flag is dropped. | A tool that writes `pass` into a stage `check.md` lets a strike stamp its own verdict (Laws 2 and 3). A run record under `runs/` is the right place for tool output. |
| **H16** | Math renderer:<br>(a) Extend the symbol table from v1's ~55 macros to ~150, which covers `\in \mathcal \max \min \qquad \to \dots \left \right \cos \sin \exp \varepsilon \mathbb \operatorname \implies \vec \bar \mathbf \sim \partial \big \ell \nabla \varphi \infty \hbar …`.<br>(b) Render all-or-nothing per expression: any unknown macro or `\begin{…}` sends the **whole** expression to `<code class="math-raw">`, never a partial render.<br>(c) `\frac{a+b}{c}` renders as `(a+b)/c` with parentheses whenever a numerator or denominator has more than one token.<br>(d) HTML-escape `<` and `>` inside math. | Measured over README, glossary, wiki and all 17 tutorials' Markdown cells: **2,885** math expressions using **139** distinct macros. v1's list fully renders **2,260 (78%)**. The extended table renders **2,817 (97.6%)**. 8 `pmatrix` and 6 `cases` environments remain and fall back. A half-rendered `e^{-i\theta \hat{H} t}` can mislead; raw TeX cannot. |
| **H17** | The banned-word gate in `hyq_portal.py check` covers `INSTALL.md`, `manual/**/*.md` **and** `manual/**/*.ipynb`. It imports `BANNED_WORDS` from `_tools/check_boundaries.py` (one home), extended with the plural and adjectival forms. | `check_boundaries.py:191` scans only `include core compile sim opt alg py cal ising`, with `CODE_EXTS = C_EXTS \| {".py"}` (`:62`). No `.md` or `.ipynb` is scanned today, and v1 §4.2.7 #4 covers notebooks only. |

## 2. Answers to Q1–Q8

**Q1: Option (A), yes. Omit `.github/workflows/pages.yml` from r028a.**
- I agree with gitignored `build/portal/` plus GitHub-native `manual/TOC.md`. `build/` is already ignored (`.gitignore` line 2), and no `build/**/*.md` exists today, so `links.py`, which walks every `*.md` outside `.`-prefixed and `SKIP` dirs, stays clean as long as the portal emits zero `.md` (G4).
- `gh repo view` reports `origin` (`onurdanaci/hyq`) as **`PRIVATE`**. On a personal account, a Pages site built from a private repo is **public** (private Pages needs Enterprise Cloud).
- A `pages.yml` would therefore publish the manuals and wiki to the open web on the next push to `main`. That is an outward-facing decision for the owner, not a strike deliverable.
- r028a ships no `.github/`. INSTALL or the manual may show the ~25-line workflow as an opt-in snippet, labeled as such.

**Q2: The CSP itself is sound. Its delivery and the sanitizers are where the bypasses are (H1–H5).**
- `formaction` and forms: no `<form>`, `<button>` or `<input>` is ever emitted, and raw HTML in prose is escaped. `form-action 'none'` is belt-and-braces.
- `<meta http-equiv="refresh">` in prose is escaped text.
- CSS injection: external exfiltration via `url()` is already blocked by `img-src 'self' data:` and `font-src 'self'`.
- `'unsafe-inline'` in `style-src` is unnecessary and should go:
  - The renderer uses classes.
  - `portal.js` sets styles through CSSOM (`el.style.x = …`), which CSP does not block.
  - The DAG SVG uses presentation attributes.
- G4 asserts zero `style=` attributes and zero `<style>` elements in generated HTML.
- SVG `<animate>`/`<set>`: neutralized twice, by the H2 allowlist and by `<img>` rendering (an SVG image runs no script and has no live links). The DOM-inline Mermaid SVG is the real exposure (H4).

**Q3: Subprocess isolation, yes (H10). Unbuilt libqising: `warn` with exit 0, exit 1 under `--strict` (H14).**
- Merge C05 and C06 into one hyq probe and run C08 as one qising probe. That keeps it to ≤ 4 children (hyq, qising, the GPU probe when not skipped, and the C07 `CalBundle` probe folded into the hyq probe).
- I measured `CalBundle.from_file("hardware_configs/synthetic-heron-14q/hardware.json")` at 2.1 ms with `closed is True`.
- The qising probe's API exists as specified: `qising.Context`, `qising.BQM(ctx, [0.0, 0.0], {(0, 1): -1.0})`, `qising.sample(ctx, bqm, backend="cpu_sa", num_reads=16, seed=1).min_energy`, plus `qising.abi_version()` and `qising.gpu_info()`.
- Note that `BQM` takes `ctx` first.
- `'hyq' not in sys.modules` holds after `import qising`.

**Q4: The `.js` wrapper, lazily inserted (H6).**
- Indexed source text across 31 Markdown pages and the 17 tutorials' cell sources (outputs excluded) is **1,223 KiB** before the 600-character excerpt cap. With the cap and token dedup, the 2.0 MiB ceiling is comfortable, but G4 must assert it on the emitted `search_index.js`, not on an estimate.
- Two `file://` behaviors cannot be verified from the fleet without a browser:
  - how CSP `'self'` matches under `file:` in each engine;
  - whether Firefox gives `localStorage` a per-file origin (which would break the progress trail across pages).
- Label `file://` browsing `[UNTESTED IN BROWSER]` until someone opens it in Chromium and Firefox. Degrade gracefully: search and graph still load through the `.js` path, and the progress trail is per-page if storage is partitioned.

**Q5: All-or-nothing Unicode math with the extended table (H16). Build-time Mermaid only for `flowchart`/`graph` LR/TD (H4).**
- `\begin{pmatrix}` (8 uses), `\begin{cases}` (6), and any expression containing one fall back whole to raw TeX.
- `\left`/`\right` (41 uncovered uses) map to the bare delimiter.
- `\big` and friends map to nothing.

**Q6: r028b scaffolds stubs, and the blueprint hands their ownership over explicitly.**
- `links.py` checks every Markdown link target in every `.md`, including `.ipynb` targets (`_tools/links.py:99-111`). A TOC that links unbuilt lessons fails `check-icm`, so r028b could never reach `pass`.
- r028b creates, for each `manual/0X_*/`:
  - `CONTEXT.md` and `lesson.md` with `status: stub` frontmatter;
  - a minimal valid `lesson.ipynb` (nbformat 4, zero cells).
- §5.1 must state that each stub folder's files **transfer to writer WX at r028b aufhebung**. Otherwise r028c/d writers would be editing r028b-owned files.
- `hyq_portal.py check --strict --require-manuals` fails on any `status: stub` or zero-cell notebook once r028d closes.
- The alternative (plain-text TOC entries, with each writer adding its own link row) puts nine writers on one file and is worse.

**Q7: The LLP64 claim holds. Add one DLL-search rule and label anything not derivable from source.**
- Verified: zero bare `long` or `unsigned long` in `include/hyq/*.h` and `include/qising/*.h`.
- Verified: `py/` uses no `c_long`.
- Verified: `_Complex` appears only in `alg/tests/test_dqe.c`, a test, not in a library source.
- Verified: `_abi.py:264` and `qising/_abi.py:104` try only `.dylib`/`.so`, so native use needs `HYQ_LIB` / `QISING_LIB` set to the full `.dll` path. §2 Ch. 3 already says this.
- **Add to Ch. 3:** since Python 3.8, `ctypes.CDLL(full_path)` searches the DLL's own folder, System32 and `os.add_dll_directory()` folders, and **not `PATH`**. Two remedies:
  - copy the MinGW runtime DLLs (`libgomp-1`, `libwinpthread-1`, `libstdc++-6`, `libgcc_s_seh-1`) and `cudart64_*.dll` next to `libhyq.dll`;
  - or call `os.add_dll_directory(r"C:\msys64\ucrt64\bin")` in the user's script **before** `import hyq`.

  Both are doc-only and keep §1.4's zero-`py/`-edit promise.
- Any compiler-behavior claim that cannot be read off repo source must carry the `[BUILD-SPEC ONLY]` tag inline or be cut. Example: "MinGW GCC warns on `-fPIC` under `-Werror`", which depends on the GCC version.

**Q8: The additive targets are safe. Keep `docs-check` out of `make test` and leave `check-icm` untouched.**
- Verified: the default goal is `all` (first rule, `Makefile:65`), so appending at the bottom keeps a bare `make` as `make all`.
- Verified: no existing `doctor` or `docs-*` rule.
- Verified: `PYTHON ?= python3` is at `Makefile:4`.
- `make test` needs a C build, while `docs-check` is stdlib-only, so they should stay separate.
- Editing `check-icm` would modify an existing target, against the append-only rule.
- Write `docs-check: check-icm` as a **prerequisite**, followed only by `$(PYTHON) -I _tools/hyq_portal.py check --strict`. v1 re-lists the `links.py` and `check_boundaries.py` lines, a second home for the same fact.

## 3. Kill-gate pins

- **G1:**
  - (a) asserts `details.lib_abi == 3` from `LIB_ABI` (H8) and the C06 values pinned in H9.
  - (c) asserts exit **exactly 1** (H14).
  - Add **(d):** copy the first 4 KiB of `libhyq` to a temp file and set `HYQ_LIB` to it. Then C05 is `fail`, the doctor exits 2, its JSON still parses, and the parent never crashes.
- **G4:** add a meta CSP on every page (H1); zero `style=` and zero `<style>` (Q2); size ceilings on the emitted `.js` files (H6).
- **G5:** add fixtures for each of the following:
  - namespaced `<svg:script>` and default-namespace `<script>`;
  - `java\tscript:` and `&#106;avascript:` in links and SVG `href`;
  - `<animate attributeName="href" to="javascript:…">`;
  - `style="fill:url(http://x)"`;
  - Mermaid `click A "javascript:alert(1)"` and a label containing `<script>`;
  - a page-data JSON value containing `<!--<script>`.

  Each must come out inert. The gate must also show it can fail: run the same fixtures through a v1-style denylist sanitizer kept in the test file, and assert that at least one fixture gets through it.
- **G6:** add `Host: evil.example` → `421` or `403`, and `--host localhost` resolving to loopback → allowed (H7).

## 4. What I verified and found correct

- §1.4: 30 struct mirrors in `py/hyq/_abi.py` (`len(SIZEOF) != 30` guard at `:249`) and 43 `qising_*` exports in `build/libqising.dylib`.
- §4.1.3: C06 numbers (H9), C07 `CalBundle` smoke test (2.1 ms), C08 qising API, `hyq.gpu_info()`, `hyq.GpuNoiselessSim` (`py/hyq/gpu.py:109`).
- §4.2.1: `build/` is gitignored.
- §4.2.3: 17 tutorial notebooks totaling 11.7 MiB, 12 glossary files (`CONTEXT.md` plus 11 cards) and 15 wiki chapters.
- §4.3: putting the UX tests in `_tools/tests/` rather than `acceptance/` is the right call.

r028a starts only after v2 folds in H1–H17 (or records a written waiver for any it rejects) and its `01_brief` freezes.
