# r028a Aufhebung — Synthesis (`PASS 0B / 0M`)

- **Closed:** `2026-12-29` (`r028a-ux-portal-doctor`: `_tools/hyq_doctor.py`, `_tools/hyq_portal.py`, `_tools/tests/test_onboarding_ux.py`, bottom-appended `Makefile` targets `doctor`, `docs-build`, `docs-serve`, `docs-check: check-icm`)
- **Final Strike Commit:** `7d4ac50` (re-strike 1 by `claude-opus-hitman` answering `959b178`)
- **Final Polemos Verdict:** `pass` (**`0 BLOCKER, 0 MEDIUM`**; `8/8` prior findings `F1`–`F4` & `F5a`–`F5d` closed) by cold **Gemini Carbon (High)** re-auditor #1
- **ABI & Scope:** Zero `.github/` files (`Q1`); frozen `HYQ_ABI = 3` and `QISING_ABI = 1` untouched; `check-icm` untouched (`Q8`); `100%` Python stdlib (`sys.meta_path` firewall clean).

## Closed Findings (`8/8` Resolved from `959b178`)
- **`F1` (`BLOCKER` -> CLOSED):** `url_kind()` + `inside_root()` enforce `!isabs` + `os.path.realpath` + `os.path.commonpath` across `RenderContext.resolve()`, `_asset_bytes()`, and `check()` (defeating `16/16` raw/`%2f`/double-entity/symlink/prefix-collision vectors, `0` leaked bytes).
- **`F2` (`BLOCKER` -> CLOSED):** `_md_slugs()` derives from `render_markdown()` (single source of truth), `check()` validates intra-file `#anchor` links, `_strip_code()` enforces exact closing fence char/length for `4+`-backtick fences, and both `G8` and `hyq_portal.py check --strict --require-manuals` (`31` files, `0` errors) pass live on `HEAD`.
- **`F3` (`MEDIUM` -> CLOSED):** Shared `_ph` across recursive `render_inline()` calls (`0` NUL bytes, `0` bare-digit link corruptions across all `81` emitted `.html` files; `Trap #42`/`#51`, all `17` tutorial links, and `manual/TOC.md` render intact).
- **`F4` (`MEDIUM` -> CLOSED):** Lone UTF-16 surrogates in `sanitize_svg()` / `.ipynb` `image/svg+xml` raise `PortalSecurityError` cleanly without crashing `build()`.
- **`F5a`–`F5d` (`LOW` -> CLOSED):** `\` rejected in `_svg_value_ok()`; duplicate/missing `Host` rejected (`421`) & bare port-80 loopback allowed; `hasOwnProperty` in `PORTAL_JS` `localStorage`; `c12_disk` skips write probes inside direct/symlinked `agent_notebook/`.
- **Non-blocking `LOW` Notes (`N1`–`N2`):** `N1` (`_md_slugs` uses `pages={}`, matching `52/53` `.md` pages & `100%` of referenced anchors); `N2` (`%00` in Markdown link fails closed with `ValueError`; HTTP `serve` returns `400`).

## Verified Live Fleet Numbers (`7d4ac50`)
- **Air (`Darwin arm64`, Py `3.12.0`):** `hyq_doctor.py --json` **`0.185 s`** (`healthy`), `hyq_portal.py build` **`0.923 s`** (`79` pages, `90` files, `0` `.md`, `search_index.js` `1.47 MiB`, `graph.js` `18.1 KiB`, `portal.js` `15.5 KiB`), `unittest discover` **`43/43` OK** (`10/10` new regressions fail on `110e4b6`!), `make test` `pass`, `check_boundaries.py` `pass`, `links.py` `0` broken.
- **`laptop-01` (`Ubuntu 22.04`, `gcc 11.4.0`, Py `3.10.12`, `RTX 3050 Ti`):** `hyq_doctor.py --json` **`1.348 s`** (`healthy`, live **`C10_cuda_gpu` `pass` `130.3 ms`**), `hyq_portal.py build` **`0.97 s`**, `unittest discover` **`43/43` OK**.
