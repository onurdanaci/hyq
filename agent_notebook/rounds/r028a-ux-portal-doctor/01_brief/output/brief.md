# r028a Brief — Stdlib `_tools/hyq_doctor.py`, Offline `_tools/hyq_portal.py` & UX Security Suite (`G1`–`G8`)

- **Assigned Strike Agent (`02_strike`):** `claude-opus-hitman`
- **Assigned Polemos Auditor (`03_polemos`):** `carbon` (cold Gemini Carbon High — cross-vendor reciprocal red-team!)
- **Pre-Flight Status:** **READY TO EXECUTE** — `p028` **v2** folds in all `17` hardening items (`H1`–`H17`), all `8` architectural pins (`Q1`–`Q8`), and all kill-gate pins (`G1`/`G4`/`G5`/`G6`) from `p028-opus-redteam-review.md` verbatim (`ABI_BLOCKER_DETECTED: NO`).
- **Writable Scope (STRICT):**
  - `_tools/hyq_doctor.py` (100% Python `>= 3.9` stdlib)
  - `_tools/hyq_portal.py` (100% Python `>= 3.9` stdlib, invocable under `python3 -I`)
  - `_tools/tests/test_onboarding_ux.py` (`unittest` suite enforcing `G1`–`G8`)
  - `Makefile` (append-only at the very bottom: `.PHONY: doctor docs-build docs-serve docs-check` with `docs-check: check-icm` per `Q8`)
  - `runs/<run_id>/` and `agent_notebook/rounds/r028a-ux-portal-doctor/02_strike/output/{strike-report.md,check.md}`
- **Read-Only / Forbidden:**
  - **NO `.github/` files (`Q1` — `onurdanaci/hyq` is `PRIVATE`)!**
  - Zero edits to `include/`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`, `cal/`, `ising/`, `py/`, `_tools/check_boundaries.py`, `_tools/links.py`, `_tools/dispatch.py`, `INSTALL.md`, `manual/`, `README.md`, `AGENTS.md`, `CONTEXT.md`, or existing `Makefile` targets (`all`, `test`, `check-icm`, `qising`).

## Authoritative Inputs (<= 6 files)
1. `agent_notebook/proposals/p028-onboarding-manuals-ux-blueprint.md` (v2 — authoritative spec: §0 changelog, §4.1 `hyq_doctor.py`, §4.2 `hyq_portal.py`, §4.3 kill gates `G1`–`G8`)
2. `agent_notebook/proposals/p028-opus-redteam-review.md` (`H1`–`H17`, `Q1`–`Q8`, and §3 gate pins)
3. `py/hyq/_abi.py` and `py/qising/__init__.py` (read-only verification of `LIB_ABI`, `eval_averages` / `eval_counts` tuple API, and `qising.BQM(ctx, ...)`)
4. `_tools/links.py`, `_tools/check_boundaries.py`, and `_tools/dispatch.py` (read-only: `BANNED_WORDS` import for `H17`, `"snellius"` guard for `H13`, graph walk for portal)
5. `Makefile` (read-only inspection of `PYTHON ?= python3` at `:4`, `all` at `:65`, and `check-icm` before bottom append)
6. `_shared/honesty-rules.md` & `_shared/fleet/CONTEXT.md`

*Do NOT load:* C/C++/CUDA implementation sources (`core/src/`, `sim/src/`, `alg/src/`, `ising/src/`) or closed round folders.

## Key Implementation Requirements (`p028` v2 §4, `H1`–`H17` & `Q1`–`Q8`)
1. **`_tools/hyq_doctor.py` (`p028` v2 §4.1, `< 2.0 s` cold wall time):**
   - CLI: `[--root PATH] [--json] [--strict] [--skip-gpu] [--skip-qising] [--no-color] [--verbose]` (omit `--check-out` and refuse writing inside `agent_notebook/` per `H15`).
   - Isolated child probes (`H10`, `Q3`): `[sys.executable, "-I", "-c", PROBE, str(root / "py"), ...]` inserting `sys.argv[1]` into `sys.path` and emitting **one** sentinel-prefixed JSON line; missing sentinel, `TimeoutExpired`, or **any `returncode != 0`** (incl. positive Windows `NTSTATUS`) maps to `status: "fail"` with `stderr` tail (`<= 4` child processes total: combined `C05+C06+C07` `hyq` probe, `C08` `qising` probe, optional GPU probe, and compiler `-fopenmp` probe).
   - Pin checks: `C01` forbids `"snellius"` substring ONLY, never `"surf"` (`H13`); `C04` reports `HYQ_USE_GPU` informationally and warns only outside `{"", "0", "1"}` (`H11`); `C05` asserts live `hyq._abi.LIB_ABI == 3` and logs `"lib_abi": 3` (`H8`); `C06` runs `means, var, flags, _ = sim.eval_averages(c, [ZZ, XX, P00], shots=0)` (`P00 = Observable([("II",.25),("ZI",.25),("IZ",.25),("ZZ",.25)])`, `flags == 3`) + `eval_counts(c, shots=256)` (`cflags == 2`, `sim.closed is True`, `H9`); `C08` keeps unbuilt `libqising` as `status: "warn"` (`overall_status: "strict_warn"`, exit **`1`** under `--strict`; exit **`2`** only if built `libqising` fails ABI/energy `-1.0`/isolation, `H14`); `C09` uses `importlib.metadata.version()` in-process ONLY (`H12`).
2. **`_tools/hyq_portal.py` (`p028` v2 §4.2, `build` | `serve` | `check`):**
   - `build` outputs strictly to gitignored `build/portal/` with **`0` `.md` files**, `< 10.0 s` full-repo build time, and bitwise reproducibility under `--reproducible` (`G7`). Gracefully handles pre-`r028b` workspace (when `INSTALL.md` / `manual/` do not exist yet) and `r028b` `status: stub` manual scaffolds (`Q6`).
   - Hardened security (`H1`–`H7`, `Q2`): `<meta http-equiv="Content-Security-Policy" ...>` (with `style-src 'self'`, **zero `'unsafe-inline'`**) in every `.html` page + HTTP headers in `serve` (`H1`, `Q2`); zero `style=`, zero `<style>`, zero inline executable `<script>`, zero inline DOM `<svg>`; local-name SVG allowlist (`tag.rsplit('}', 1)[-1]`, pre-parse UTF-8 & `<!DOCTYPE`/`<!ENTITY` rejection, `url(#id)` only, rendered via `<img src="data:image/svg+xml;base64,...">`, `H2`); Markdown URL allowlist (`html.unescape` -> strip whitespace/C0 -> lowercase -> relative/`#`/`http:`/`https:`/`mailto:`, `H3`); `flowchart`/`graph` `LR`/`TD` Mermaid DAG ignoring `click`/`style`/`classDef`/`linkStyle`/`%%{init}%%` rendered via `H2` + `<img>` (`sequenceDiagram`/`stateDiagram-v2` -> source card, `H4`); `\u003c`/`\u003e`/`\u0026`/`\u2028`/`\u2029` JSON escaping (`H5`); lazy `<script src>` `assets/search_index.js` (`< 2.0 MiB`) & `assets/graph.js` (`< 512 KiB`) + `portal.js` (`< 30.0 KiB`) with `file://` marked `[UNTESTED IN BROWSER]` (`H6`, `Q4`); `~150`-macro all-or-nothing math renderer with `(a+b)/c` parenthesization & HTML escaping (`H16`, `Q5`).
   - `serve` (`H7`): `realpath` jail, zero directory listing, `GET`/`HEAD` only, `getaddrinfo` all-loopback check on `--host` (`--host localhost` allowed; `--host 0.0.0.0` exits `2` unless `--allow-remote`), and `Host` header validation (`127.0.0.1:<port>`, `localhost:<port>`, `[::1]:<port>`, else `421`/`403`).
   - `check [--strict] [--require-manuals] [--json]` (`H17`, `Q6`): validates link/anchor resolution, verified lesson/notebook gates, rejects `status: stub` / 0-cell `.ipynb` under `--require-manuals`, and scans `INSTALL.md`, `manual/**/*.md`, and `manual/**/*.ipynb` using `BANNED_WORDS` imported from `_tools/check_boundaries.py` extended across plural/`-ing`/`-ular` inflections.
3. **`Makefile` (`Q8`) & `_tools/tests/test_onboarding_ux.py` (`G1`–`G8`):**
   - Append `doctor`, `docs-build`, `docs-serve`, and `docs-check: check-icm` at bottom of `Makefile`.
   - Implement all `8` kill gates `G1`–`G8` from `p028` v2 §4.3, including `G1(d)` (4 KiB truncated `libhyq` non-crashing `fail`), `G5` (**including the ~25-line v1 denylist negative control** proving at least 1 hostile fixture bypasses it while `0` bypass `hyq_portal.py`), and `G6` (`Host: evil.example` -> `421`/`403`).

## Mandatory Verification Commands (`02_strike` Gate)
- `python3 -I -m unittest -v _tools/tests/test_onboarding_ux.py` (`0` failures across `G1`–`G8`)
- `make doctor` and `python3 _tools/hyq_doctor.py --json --skip-gpu`
- `make docs-build` and `make docs-check`
- `make test` (confirming existing C/Python build & tests remain 100% intact; never touch `snellius`)
- Zero banned domain nouns across all added/edited files.

## Outputs
- `agent_notebook/rounds/r028a-ux-portal-doctor/02_strike/output/{strike-report.md,check.md}` (`pass` or `fail: <why>`).
