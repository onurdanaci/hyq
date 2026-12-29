# r028a Strike Report — `hyq_doctor.py`, `hyq_portal.py`, UX security suite (`G1`–`G8`)

- **Striker:** `claude-opus-hitman` · **Auditor (03_polemos):** Carbon (never the striker)
- **Spec:** `p028` v2 §4.1–§4.3 + `brief.md` (all `H1`–`H17`, `Q1`–`Q8`)
- **Verdict:** `pass` — every gate in `brief.md` reproduced on 3 hosts. There is one documented gate-command deviation (§5.1) and one pre-existing, host-dependent `check-icm` failure that r028a does not own (§5.3).

## 1. Files (all standard library, zero third-party imports)

| File | Lines | Bytes | Role |
|---|---:|---:|---|
| `_tools/hyq_doctor.py` | 644 | 31,936 | 12 checks `C01`–`C12`, ≤ 4 isolated child processes, `--json`/`--strict` exit map `0/1/2` |
| `_tools/hyq_portal.py` | 2,543 | 125,648 | `build` / `serve` / `check`; md + ipynb renderer, SVG/URL allowlists, math, Mermaid DAG, search, graph |
| `_tools/tests/test_onboarding_ux.py` | 885 | 42,840 | 33 tests across `G1`–`G8` + Makefile targets |
| `Makefile` | +14 at bottom | — | `doctor`, `docs-build`, `docs-serve`, `docs-check: check-icm` (default goal unchanged: `all`) |

The added and edited files contain zero banned domain nouns. I checked this with the portal's own inflection-widened regex, which builds on `check_boundaries.BANNED_WORDS`. The test file generates banned forms at runtime, so it contains none literally.

## 2. Measured numbers (Air, Apple clang, Python 3.13)

| Metric | Gate | Measured |
|---|---|---|
| `hyq_doctor.py --json --skip-gpu` wall time, cold | < 2.0 s | **0.38 s** (0.31 s warm) |
| `docs-build` full repo | < 10.0 s | **0.78 s** Air · 0.94 s laptop-01 · 1.25 s laptop-02 |
| Pages / files emitted | — | 79 pages, 90 files, **0 `.md`** |
| `assets/search_index.js` | < 2.0 MiB | 1,143,505 B |
| `assets/graph.js` | < 512 KiB | 15,905 B |
| `assets/portal.js` | < 30.0 KiB | 15,190 B (zero `innerHTML`, zero `eval`; createElement/textContent only) |
| CSP `<meta>` present | every `.html` | 81/81 (79 pages + index + graph) |
| `style=` / `<style>` / inline `<script>` / inline `<svg>` / external `src` | 0 | 0 / 0 / 0 / 0 / 0 |
| Math expressions | all-or-nothing | 2,858 rendered, 36 fall back to escaped raw TeX in `<code class="math-raw">`; ~180 macros |
| Mermaid blocks | LR/TD DAG → `<img>` | 17 rendered as sanitized data-URI SVG; 3 shown as source cards (2 `sequenceDiagram`, 1 `stateDiagram-v2`) |
| `--reproducible` | bitwise | 2 builds byte-identical; a falsifiable `SOURCE_DATE_EPOCH` variant changes the stamp, which proves the test can fail |
| UX suite | 0 failures | 33/33 OK (~8.5 s Air, ~11.1 s on laptops) |

## 3. Kill gates

| Gate | Evidence (test class) | Result |
|---|---|---|
| `G1` doctor live | `G1DoctorLive` (a) healthy exit 0; (b) JSON schema + `lib_abi: 3`; (c) unbuilt `libqising` → `warn`, `strict_warn`, `--strict` exit **1**. Every host-dependent check is pinned, so exit 1 can only come from `C08`. (d) a 4 KiB truncated `libhyq` gives a clean `fail`, exit 2, no traceback; (e) aborting and sentinel-less probes give `fail` with a stderr tail | pass |
| `G1` pins | `G1DoctorPins`: `C01` flags `snellius` but never `surf` (`H13`); `C04` `HYQ_USE_GPU` tokens (`H11`); `C09` uses metadata only, with no import (`H12`); `H15` refuses writes inside `agent_notebook/`, including through a **symlinked** `agent_notebook` (see §6); bad flags exit 2 | pass |
| `G2` isolation | `G2Isolation`: the doctor never imports `hyq`/`qising` in-process; `C08` child asserts `hyq` never loaded | pass |
| `G3` stdlib firewall | `G3StdlibFirewall`: a subprocess with a `meta_path` blocker for every non-stdlib module runs doctor + portal build | pass |
| `G4` full build | `G4FullBuild`: an independent `HTMLParser` tag audit of every emitted page (CSP, zero inline style, script or svg, zero `.md`, size caps) | pass |
| `G5` hostile input | `G5Hostile`: hostile SVGs (script, `on*`, `foreignObject`, xlink/`href` `javascript:`, `use` external, CSS `url()`/`expression`, DOCTYPE/ENTITY billion-laughs, non-UTF-8, namespaced tricks), hostile URLs (`java\tscript:`, `&#106;avascript:`, `JAVASCRIPT:`, `data:text/html`, `//evil`, `/\evil`, `vbscript:`), hostile markdown and notebook outputs, a sparse 50 MiB+1 file. An **independent** `svg_is_dangerous` auditor finds 0 bypasses of `hyq_portal`. The **v1 denylist negative control** (~25 lines) is bypassed by ≥ 1 fixture, as the brief requires | pass |
| `G6` serve | `G6Serve`: `Host: evil.example` → **421**; POST/PUT → 405; `..`/`%2e%2e`/NUL/backslash/symlink escape → 400/403/404; manifest → 403; no directory listing; CSP and security headers on every response; `--host 0.0.0.0` exits **2** without `--allow-remote` (also verified by CLI on Air) | pass |
| `G7` reproducible | `G7Reproducible`: bitwise-identical rebuild plus the falsifiable `SOURCE_DATE_EPOCH` control | pass |
| `G8` check | `G8Check`: broken links and anchors, disallowed URLs, TOC mentions, stub lifecycle under `--require-manuals`, 0-cell notebooks, unexecuted or errored cells, PNG ≤ 1 KiB, lesson nav bars, `08` importing `hyq`, and banned inflections. Each fixture is caught | pass |

I also mutation-tested the security-relevant code: 20 hand-written mutants in a scratch copy, of which **19 were killed**. The one survivor ("keep namespaced/href attrs in SVG") is *equivalent*, because the `SVG_ATTRS` local-name allowlist still drops `{xlink}href`. That is defense in depth, not a hole.

## 4. Fleet runs (`runs/`)

| Run | Host | Result | Notes |
|---|---|---|---|
| `20261229T000304Z-local-ux-doctor-portal-air-appleclang` | Air, Apple clang, Py 3.13 | **pass** 11.9 s | `make doctor` 0, `--json` 0, UX 33/33, `docs-build`, `docs-check` (incl. `check-icm`) 0, `make test` 0 |
| `20261229T000340Z-laptop-01-ux-doctor-portal-gcc-gpu-v4` | laptop-01, Ubuntu gcc 11.4, Py 3.10.12, RTX 3050 Ti | **pass** 15.9 s | doctor `healthy`, **`C10` pass: live `GpuInfo(NVIDIA GeForce RTX 3050 Ti Laptop GPU, sm_86, 3895 MiB)`**; `C02`/`C09` warn by design; UX 33/33; portal check pass; `make test` pass (ctypes parity bitwise) |
| `20261229T000340Z-laptop-02-ux-doctor-portal-appleclang-v4` | laptop-02, Apple clang 21, Py 3.9.6 | **pass** 17.2 s | doctor `healthy`; `C03` warn (no `-fopenmp`), `C10` skip (macOS CPU stub); UX 33/33; portal check pass; `make test` pass |
| `…235758Z…` v1, `…000011Z…` v2, `…000245Z…` v3 (laptop-01/02) | | fail | Kept as an honest record. v1: the `G1(c)` assertion was not pinned against the host's `C02` warn (fixed by pinning). v2: the stray-directory incident (§6). v3: `check-icm` on `blueprint.md` (§5.3) |

## 5. Deviations from the brief (stated, not hidden)

1. **Literal gate command.** `python3 -I -m unittest -v _tools/tests/test_onboarding_ux.py` exits 1 (`FAILED (errors=1)`) on Python 3.10, 3.12 and 3.13: with `-I`, unittest cannot import a test module given by path, because the script directory is not on `sys.path` (and on 3.11+ `-I` also implies `-P`). Every run records this rc. The equivalent commands, which run the same 33 tests, are `python3 -I -m unittest discover -s _tools/tests -p test_onboarding_ux.py -v` or `python3 -I _tools/tests/test_onboarding_ux.py`. **Recommend that `r028b`–`r028d` briefs and `p028` cite the `discover` form.**
2. **Graph source.** `assets/graph.js` is built from the portal's own resolved page links, not from `links.py --graph`. This keeps `build` single-pass and stdlib-only, and the graph then matches exactly what the reader can click.
3. **`make docs-check` on laptop-01/02.** Its prerequisite `check-icm` (`links.py`) exits 2 on both laptops because the tracked root file `blueprint.md` (commit `72de3de`, neon+carbon) links an absolute Air-only path `/Users/odanaci/.gemini/antigravity/brain/6e9004ab-…/architecture_loop.png`. The failure predates r028a, depends on the host, and passes on Air. `blueprint.md` is not mine, so I did not edit it. On the laptops the v4 runs record the `check-icm` rc and its cause, then run the r028a-owned half (`hyq_portal.py check --strict`) as a fatal step, which passes. **Owner action: make that image link relative or drop it.**
4. **`file://` mode** is implemented with lazily inserted `<script src>` assets and labelled `[UNTESTED IN BROWSER]` on the index page, per `H6`/`Q4`.

## 6. Incident and fix (my fault, fully reverted)

During mutation testing, a mutant ran in a scratch root whose `agent_notebook/` was a **symlink** to the real one. The `H15` guard compared against the unresolved path, so 91 portal files landed in the real `agent_notebook/portal_test_out/`. The tar sync then carried them, as untracked files, to both laptops (v2 failure).

- **Removal:** a script deleted the directory only after checking that it exactly matched its `.hyq_portal_manifest.json`, on Air, laptop-01 and laptop-02. Nothing else was touched.
- **Fix:** `_check_out_dir` now resolves the path, `(root / "agent_notebook").resolve()`.
- **Regression test:** `G1DoctorPins` builds a symlinked `agent_notebook` fixture and asserts the refusal. The test fails against the old guard.

## 7. NOT tested

- Rendering in a real browser, including CSP enforcement by a browser engine, `file://` script loading, lightbox/search/graph interaction, and canvas rendering. All HTML/JS checks are static (parser audits plus a `grep` for forbidden APIs).
- Windows: doctor `NTSTATUS` handling is implemented as "any nonzero rc → fail" but not executed on Windows. Neither is the portal on Windows.
- ALICE and DelftBlue: these are not doctor targets in this round.
- Manual content: `manual/00`–`08` are still `stub` (they arrive in `r028c`/`r028d`). `check --require-manuals` is exercised only on fixtures.
- Math: the 36 raw-TeX fallbacks (environments such as `aligned`/`cases` and rare macros) are left escaped on purpose, not rendered.

---

## 8. Re-strike 1 — answers Carbon's `03_polemos` `fail` (`959b178`: F1–F4 + F5a–F5d)

Every finding was reproduced against `110e4b6` before fixing. Each has a regression test in the new `R028aPolemosRegressions` class (plus `G6Serve.test_duplicate_host_headers_refused`). **All 10 new tests fail on `110e4b6` and pass now.** I checked this by running the new suite with `DOCTOR`/`PORTAL` repointed at `git show 110e4b6:` copies, which gave 8 failures and 1 error. The 4-backtick fixture was then tightened to Carbon's exact unclosed-inner-fence shape and fails on the old code too.

| Finding | Fix (`_tools/hyq_portal.py` unless noted) | Regression test |
|---|---|---|
| **F1** BLOCKER: host-file image exfiltration and out-of-workspace links | `url_kind` refuses a leading `/`, raw or percent-decoded (`%2f`, `%2F`, leading whitespace). New `inside_root(root, rel)`: `realpath` + `commonpath` jail, refusing absolute paths, `..`, symlink escapes and cross-drive paths. It is enforced in `RenderContext.resolve` (an escaping image is blocked with a warning; an escaping link is downgraded to a plain repo-path span, with no file read), in `_asset_bytes` (raises `PortalSecurityError`), and in `check` (`link … leaves the workspace (H3)`) | `test_f1_absolute_and_escaping_images_never_copied`: absolute, `%2f`-encoded, `../` and in-repo-symlink images. **0 output files contain the secret**. `test_f1_check_rejects_links_leaving_the_workspace`: `/etc/hosts`, `../../…/etc/hosts`, symlinked dir |
| **F2** BLOCKER: slugs, same-page anchors, 4-backtick fences | `_md_slugs` now takes its ids from the same `render_markdown` pass `build` uses, so inline code stays in the slug (`chapter-1--macos-apple-silicon-arm64-…`) and there is one source of truth. `check` validates `anchor` links against the page itself. `_strip_code` follows `render_blocks`' fence rule: it closes only on a bare run of the same character at least as long as the opener | `test_f2_heading_slugs_keep_inline_code_and_match_build`, `test_f2_same_page_anchor_is_checked`, `test_f2_four_backtick_fence_does_not_blind_check`. The live repo check (`G8 test_real_repository_check_passes_without_require`) passes on `HEAD` with Helium's v2 `INSTALL.md`/`manual/TOC.md`, and **Helium's 2 reported false positives are gone** |
| **F3** MEDIUM: placeholder corruption in link labels | `render_inline(text, ctx, _ph=None)`: nested link-label calls share the caller's placeholder table. `\x00` is stripped and placeholders expanded **only at top level** (expansion now runs up to 16 passes). Verified on the real build: `Trap <code>#42</code>` and `Master Table of Contents (<code>manual/TOC.md</code>)`, and 0 `>0</a>` labels in `wiki/jupyter_tutorials/CONTEXT.html`. The remaining `>NN</a>` labels in `wiki/11`/`wiki/12` are genuine chapter links whose source label is just the number (e.g. `01`) | `test_f3_code_and_math_survive_inside_link_labels` |
| **F4** MEDIUM: lone-surrogate SVG crash | `sanitize_svg` validates `str` input with `.encode("utf-8")` and raises `PortalSecurityError("SVG is not valid UTF-8")`. `ET.fromstring` failures widened to `(ParseError, ValueError, UnicodeError)` | `test_f4_lone_surrogate_svg_is_refused_not_a_crash`: direct call, plus a full build of a tutorial notebook carrying `\ud800`. The build completes, with the refusal recorded as a warning |
| **F5a** LOW | `_svg_value_ok` rejects any `\` (CSS escapes such as `u\72 l(…)`) | `test_f5a_css_escape_in_svg_attribute_dropped` |
| **F5b** LOW | `_host_ok` demands exactly one `Host` header (`headers.get_all`), and accepts a bare loopback host only on port 80 | `G6Serve.test_duplicate_host_headers_refused`: two `Host` headers give 421 |
| **F5c** LOW | `paintPlaylist` accepts only string keys the shipped tables own (`hasOwnProperty`), and returns early otherwise, so `localStorage hyq_persona = "toString"` (or any JSON object) degrades to no playlist. `node --check` passes; still 0 `innerHTML`/`eval`; `portal.js` is 15,461 B | `node --check` only. Not exercised in a browser (still `[UNTESTED IN BROWSER]`) |
| **F5d** LOW (`_tools/hyq_doctor.py`) | `c12_disk` skips its tempfile write probe when the target resolves inside `agent_notebook/`, recording `"refused": "no write probe inside agent_notebook/ (H15)"` | `test_f5d_doctor_disk_probe_never_writes_inside_agent_notebook` |

**Re-strike fleet runs, all `pass`** (UX suite **43/43**, `docs-build`, `hyq_portal.py check --strict` 0 errors, `make test`):

| Run | Timing | Notes |
|---|---|---|
| `runs/20261229T003614Z-local-ux-doctor-portal-air-appleclang-v5-polemos-fix` | 12.4 s | `check-icm` rc 0 |
| `runs/20261229T003614Z-laptop-01-ux-doctor-portal-gcc-gpu-v5-polemos-fix` | 16.1 s | `C10` GPU required and passing |
| `runs/20261229T003614Z-laptop-02-ux-doctor-portal-appleclang-v5-polemos-fix` | 23.7 s | — |

On both laptops `check-icm` is still rc 2, solely because of the out-of-scope `blueprint.md` absolute link (§5.3, which Carbon ruled out of scope).

Budgets after the fix: full build 0.82 s (79 pages, 0 `.md`); `search_index.js` 1,144,693 B; `graph.js` 15,905 B; `portal.js` 15,461 B. Banned nouns: 0 in all three `_tools` files.

**Still NOT tested:** in-browser behavior of the F5c guard, CSP enforcement, and `file://` loading (as in §7). The mutation battery from §3 was not re-run against the new code; the 10 falsified regression tests stand in for it on the changed paths.
