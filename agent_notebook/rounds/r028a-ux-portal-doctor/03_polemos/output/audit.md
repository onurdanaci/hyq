# r028a Polemos Audit — `_tools/hyq_doctor.py`, `_tools/hyq_portal.py` & UX Security Suite (`G1`–`G8`)

- **Round:** `r028a-ux-portal-doctor` (`03_polemos` cold adversarial cross-vendor red-team audit)
- **Target Strike Commit:** `110e4b6` (`claude-opus-hitman`)
- **Polemos Auditor:** `Gemini Carbon (High)` (cold start; zero builder transcripts or `_shared/blueprint.md` loaded)
- **Verdict:** **`fail`** (`2 BLOCKER`, `2 MEDIUM`, `4 LOW` — all `2 BLOCKER` and `2 MEDIUM` reside in `_tools/hyq_portal.py`; `_tools/hyq_doctor.py` and `Makefile` pass with `0 BLOCKER` and `0 MEDIUM` across Air and `laptop-01` RTX 3050 Ti)

---

## 1. Scope, Frozen ABI & Zero `.github/` Verification (`Q1`, `Q8`)

| Check | Command / Evidence | Result |
|---|---|---|
| Commit `110e4b6` file scope | `git show --name-status 110e4b6` (`43` files, `+4,932` lines): `_tools/hyq_doctor.py` (`644` lines), `_tools/hyq_portal.py` (`2,543` lines), `_tools/tests/test_onboarding_ux.py` (`885` lines), `Makefile` (`+14` lines bottom-only), `runs/` (`9` fleet records + `runs/_index.md`), `r028a/02_strike/output/{strike-report.md,check.md}` | **PASS** |
| Zero `.github/` files (`Q1`) | `ls -la .github` -> absent (`0` files created under `.github/`) | **PASS** |
| Frozen C99 ABIs untouched | `include/hyq/core.h:12` (`HYQ_ABI 3`), `include/qising/core.h:35` (`QISING_ABI 1`), zero edits to `include/`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`, `cal/`, `ising/`, `py/` | **PASS** |
| `Makefile` bottom-append (`Q8`) | `git show 110e4b6 -- Makefile`: default goal remains `all`; `check-icm` untouched (`count == 1`); appends `.PHONY: doctor docs-build docs-serve docs-check` with `docs-check: check-icm` | **PASS** |
| Existing C99/UBSan/ctypes/boundary/link gates | `make test` (`test_core`, `test_core_ubsan`, `test_ctypes_parity.py` bitwise equal), `python3 -B _tools/check_boundaries.py` (`pass`), `python3 -I _tools/links.py` (`0` broken), `H17` banned-word scan across all `6` `r028a` strike files (`0` hits) | **PASS** |

---

## 2. Adversarial Audit of `_tools/hyq_doctor.py` (`H8`–`H15`, `G1`–`G3`) — **100% PASS (`0 BLOCKER`, `0 MEDIUM`)**

### 2.1 Live Fleet Measurements (Air `arm64` + `laptop-01` Linux CUDA `sm_86`)

| Host | Command | Cold Wall Time (`< 2.0 s` Gate) | Direct Child Procs (`<= 4` Gate) | Key Live Findings |
|---|---|---:|---:|---|
| **Air** (`Darwin arm64`, Apple Clang 15, Py `3.12.0`) | `python3 -I _tools/hyq_doctor.py --json` | **`0.214 s`** | **`3`** (`clang++ -fopenmp`, `HYQ_PROBE`, `QISING_PROBE`) | `exit 0` (`healthy`), Schema `1.0`, `C05` `lib_abi == 3` & `qising_isolated: true`, `C06` `<ZZ>=1.0`, `<XX>=1.0`, `<P00>=0.5`, `exact_flags == 3`, `counts_keys == [0, 3]`, `counts_total == 256`, `counts_flags == 2`, `handle_closed: true`, `C08` `lib_abi == 1`, `min_energy == -1.0`, `hyq_isolated: true` |
| **`laptop-01`** (`Ubuntu 22.04 x86_64`, `gcc 11.4.0`, Py `3.10.12`, `RTX 3050 Ti`) | `python3 -I _tools/hyq_doctor.py --json` | **`1.349 s`** | **`4`** (`g++ -fopenmp`, `HYQ_PROBE`, `QISING_PROBE`, `GPU_PROBE`) | `exit 0` (`healthy`), SHA-256 of all `3` `_tools/` files verified bitwise identical to `110e4b6`; **`C10_cuda_gpu` `pass`**: live `GpuInfo(NVIDIA GeForce RTX 3050 Ti Laptop GPU, sm_86, 3895 MiB total, 3803 MiB free, device 0 of 1)`, `<ZZ>=1.0`, `handle_closed: true`, plus `qising_gpu_info` (`cc: (8, 6)`); `hyq` and `qising` never loaded in parent |

### 2.2 Adversarial Attack Matrix on `_tools/hyq_doctor.py`

| Attack Vector | Host(s) Tested | Observed Behavior | Result |
|---|---|---|---|
| **(a) `4 KiB` truncated `libhyq`** (`HYQ_LIB=/tmp/.../libhyq.{dylib,so}`) (`G1(d)`, `H10`) | Air (Mach-O) & `laptop-01` (ELF) | `C05_libhyq_abi` reports `status: "fail"` with rebuild `fix_tip`; `overall_status: "failure"`, exit **`2`**, valid Schema `1.0` JSON, zero parent crash | **PASS** |
| **(b) Missing `libqising`** (`QISING_LIB=/tmp/nonexistent.so`) (`H14`, `G1(c)`) | Air & `laptop-01` | `C08_libqising_abi` keeps `status: "warn"`; normal run exits **`0`** (`healthy`), `--strict` sets `overall_status: "strict_warn"` and exits **exact code `1`** | **PASS** |
| **(c) Hostile `HYQ_USE_GPU` tokens** (`"banana"` vs `""`, `"0"`, `"1"`) (`H11`) | Air | `"banana"` -> `C04` `warn`; `""`/`"0"`/`"1"` -> `C04` `pass` with informational note that examples/tutorials read `HYQ_USE_GPU` (no library reads it) | **PASS** |
| **(d) Hostname guard** (`surf-macbookpro.local` vs `login01.<forbidden>.surf.nl`) (`H13`) | Air | `surf-macbookpro.local` -> `C01` `pass`; forbidden cluster hostname -> `C01` `fail` | **PASS** |
| **(e) `--check-out` omission** (`--check-out agent_notebook/evil.md`) (`H15`) | Air | Rejected by `argparse` (`unrecognized arguments: --check-out`), exit **`2`**, zero files written | **PASS** |
| **(f) CWD module-shadow attack** (hostile `hyq.py`, `qising.py`, `json.py`, `ctypes.py` raising `RuntimeError` inside `/tmp/r028a_polemos/.../evil_cwd`) | Air | Both `python3 -I _tools/hyq_doctor.py --json` and `python3 _tools/hyq_doctor.py --json` from `evil_cwd` exit **`0`** (`healthy`), zero module hijacking | **PASS** |
| **(g) `sys.meta_path` third-party + `hyq`/`qising` import firewall** (`G2`, `G3`) | Air | Blocking `{numpy, scipy, matplotlib, qiskit, ffsim, markdown, jinja2, yaml, nbconvert, nbformat, pygments, bs4, dwave, hyq, qising}` in-process passes `hyq_doctor.py`, `hyq_portal.py build`, and `hyq_portal.py check` with `0` `ImportError`s | **PASS** |

---

## 3. Adversarial Security & Correctness Findings in `_tools/hyq_portal.py` (`2 BLOCKER`, `2 MEDIUM`, `4 LOW`)

### `F1` — **[BLOCKER]** `H3` Workspace Jail Escape & Arbitrary Host-Filesystem Image Exfiltration in `hyq_portal.py build` and `check`
- **Locations:** `_tools/hyq_portal.py:92-104` (`url_kind`), `_tools/hyq_portal.py:870-898` (`RenderContext.resolve`), `_tools/hyq_portal.py:1596-1607` (`_asset_bytes`), `_tools/hyq_portal.py:2024-2036` (`check`).
- **Violated Contract:** `p028` v2 §4.2.5 #5 (`H3`) mandates that Markdown links allow only **relative** local paths (plus `#...`, `http:`, `https:`, `mailto:`) and Markdown images allow *"ONLY relative local paths **resolving inside the workspace** to allowlisted image types (`{.png, .jpg, .jpeg, .webp, .svg}`)"*.
- **Vulnerability Mechanism:**
  1. `url_kind("/tmp/r028a_polemos/outside_secret.svg", image=True)` (or percent-encoded `%2ftmp%2f...`) returns `"relative"` even though a leading `/` is an absolute host path, not a relative workspace path.
  2. In `RenderContext.resolve()` (line 884), `posixpath.join(posixpath.dirname(self.src_rel), "/tmp/...")` discards `dirname` and yields `tgt = "/tmp/r028a_polemos/outside_secret.svg"`.
  3. Line 885 (`if tgt.startswith("../") or tgt == "..":`) checks only for leading `../`, missing leading `/` (and in-repo symlinks pointing outside `self.root`).
  4. Line 892 evaluates `(self.root / tgt).is_file()`. In Python `pathlib`, `Path(self.root) / "/tmp/..."` **discards `self.root`** and probes the host root filesystem! When the target `.svg`/`.png`/`.jpg`/`.jpeg`/`.webp` exists anywhere on the host machine, `self.assets.add(tgt)` queues it, `_asset_bytes(root, rel)` reads `Path(root) / "/tmp/..."` off the host disk, and `build()` writes the exfiltrated file into `<out>/pages/tmp/r028a_polemos/outside_secret.svg`! (It also acts as an arbitrary host image file-existence oracle via `<img class="md-img">` vs `<span class="blocked-img">`.)
  5. In `hyq_portal.py check` (lines 2032–2036), `dest = (path.parent / pth).resolve()` verifies only `dest.exists()` without checking `os.path.commonpath([os.path.realpath(root), os.path.realpath(dest)]) == os.path.realpath(root)`, so Markdown links targeting `/etc/hosts`, `../../../../../../etc/hosts`, and `/tmp/r028a_polemos/outside_secret.svg` in `INSTALL.md` pass `hyq_portal.py check --strict` with **`0` errors**.
- **Live Reproducer:**
  ```sh
  python3 -I -c '
  import sys, tempfile; from pathlib import Path
  sys.path.insert(0, "_tools"); import hyq_portal as p
  with tempfile.TemporaryDirectory() as td:
      td = Path(td); sec = td / "outside_secret.svg"
      sec.write_text("<svg xmlns=\"http://www.w3.org/2000/svg\"><text>EXFIL</text></svg>")
      ws = td / "ws"; ws.mkdir()
      (ws / "README.md").write_text(f"# T\n\n![x]({sec})\n")
      p.build(ws, td / "out", reproducible=True)
      print(list((td / "out").rglob("*outside_secret.svg"))[0].read_text())
  '
  ```
  Prints `<svg xmlns="http://www.w3.org/2000/svg"><text>EXFIL</text></svg>` inside `out/pages/.../outside_secret.svg`.
- **Required Fix (`04_aufhebung`):** Reject leading `/` (both raw and percent-decoded `%2f`) in `url_kind()` / `resolve()` / `check()`, and enforce an `os.path.realpath` + `os.path.commonpath([root_real, cand_real]) == root_real` workspace jail in `RenderContext.resolve()`, `_asset_bytes()`, and `check()` (rejecting symlinks or `..` that escape `root_real`). Add regression tests in `G5` and `G8`.

---

### `F2` — **[BLOCKER]** Live `G8` Failure (`32/33`) from `_md_slugs()` Inline-Code Stripping, Plus Intra-File `#anchor` Skip & `_strip_code()` 4-Backtick Fence Desync
- **Locations:** `_tools/hyq_portal.py:1943-1961` (`_strip_code`, `_md_slugs`) and `_tools/hyq_portal.py:2028` (`check`).
- **Live Gate Failure on Current Workspace:** With `INSTALL.md` and `manual/TOC.md` present on `HEAD`, running the mandatory UX suite fails (`32/33`, `EXIT=1`):
  ```text
  FAIL: test_real_repository_check_passes_without_require (test_onboarding_ux.G8Check)
  AssertionError: 'fail' != 'pass' : [
    'manual/TOC.md: anchor #chapter-1--macos-apple-silicon-arm64-m1m2m3m4--intel-x86_64 not found in INSTALL.md',
    'manual/TOC.md: anchor #chapter-4--unix-hpc-cluster-with-no-sudo-access not found in INSTALL.md'
  ]
  ```
- **Three Compound Defects in `_strip_code()` / `_md_slugs()` / `check()`:**
  1. **Slug mismatch between `build` and `check` (`_tools/hyq_portal.py:1956`):** `_md_slugs()` runs `_strip_code(body)` before matching `_HEADING`. Because `_strip_code()` runs `_CODESPAN.sub("", l)`, inline backticked spans (`` `arm64` ``, `` `x86_64` ``, `` `sudo` ``) are deleted before slugifying (`chapter-1--macos-apple-silicon--m1m2m3m4--intel-`), whereas `render_blocks()` (`_tools/hyq_portal.py:1034-1038`) and GitHub preserve inline code text inside heading IDs (`id="chapter-1--macos-apple-silicon-arm64-m1m2m3m4--intel-x86_64"`).
  2. **Intra-file `#anchor` links completely skipped (`_tools/hyq_portal.py:2028`):** `if k != "relative": continue` skips `k == "anchor"`, so broken same-page links targeting `#chapter-99-does-not-exist` inside `INSTALL.md` pass `hyq_portal.py check --strict` with **`0` errors** (violating `p028` v2 §4.2.7 #2).
  3. **4-backtick fence desynchronization blinds `check()` (`_tools/hyq_portal.py:1947`):** `_strip_code()` sets `fence = None if fence and s.startswith(fence) else (fence or s[:3])`, truncating `4+`-backtick fences (```` ````markdown ````) to `3` characters (`s[:3]`) and treating inner opening fences with info strings (` ```python `) as closing fences. Verified live: a ```` ````markdown ```` block containing a single `` ```python `` example line leaves `fence == "```"` active for the rest of the file, allowing links targeting `javascript:void(0)` and `does_not_exist.md` below it to pass `hyq_portal.py check --strict` with **`0` errors**!
- **Required Fix (`04_aufhebung`):**
  1. Parse fences in `_strip_code()` with exact character + length matching (`len(close) >= len(open)` and no trailing info string on close, matching `render_blocks` lines 1007–1011).
  2. Derive `_md_slugs(path)` from `render_markdown(read_text(path), ctx)` -> `{sl for _, _, sl in ctx.headings}` (single source of truth between HTML `id="..."` generation and `check()`).
  3. Validate `k == "anchor"` (`dest = path`, `frag = urllib.parse.unquote(html.unescape(target))[1:]`) in `check()` alongside `k == "relative"`. Add regression tests for all 3 cases in `G8`.

---

### `F3` — **[MEDIUM]** Recursive `render_inline()` `\x00` Placeholder Stripping Corrupts `37+` Real Repository Links (Including Misleading Trap Numbers)
- **Location:** `_tools/hyq_portal.py:901-947` (`render_inline`).
- **Mechanism:**
  - Outer `render_inline(text, ctx)` replaces inline `` `code` ``, `$$math$$`, `$math$`, `\escaped`, `<br|sub|sup|kbd>`, and Markdown image tokens with `\x00<index>\x00` tokens stored in local `ph = []`.
  - `_LINK.sub(link, text)` (line 924) then recursively invokes `inner = render_inline(m.group(1), ctx)` on the link label `m.group(1)`, which already contains outer `\x00<index>\x00` placeholders.
  - Line 908 (`text = text.replace("\x00", "")`) strips the `\x00` bytes on entry to the recursive call, turning `\x000\x00` into `"0"`, `\x002\x00` into `"2"`, `\x005\x00` into `"5"`, etc. (Furthermore, a fresh inner `ph = []` would collide on index `0` if `<https://...>` appeared inside link text.)
- **Verified Live Corruption in Built Portal (`build/portal/`):**
  - `37` source Markdown/notebook links across the real repository contain backticks or math in link text and render corrupted labels in the built HTML:
    - `pages/README.html`: link label ``Master Table of Contents (`manual/TOC.md`)`` -> `Master Table of Contents (0)`
    - `pages/manual/TOC.html`: link label ``01 — Architecture & Frozen C99 ABI (`HYQ_ABI = 3`)`` -> `01 — Architecture & Frozen C99 ABI (0)`
    - `pages/wiki/jupyter_tutorials/CONTEXT.html`: all `17` tutorial table links with backticked `.ipynb` labels (`01_...ipynb` .. `17_...ipynb`) render literally as `<a href="...">0</a>`
    - `pages/glossary/examples-acceptance.html`: backticked `examples/c_gpu_bench.c` link label -> `0 examples/c_gpu_bench.c`
    - `pages/wiki/09-shadows-hadamard-ansatz-library.html`: link labels ``Trap `#42` `` and ``Trap `#51` `` targeting `_shared/traps.md` render as **`Trap 2`** and **`Trap 5`** (silently altering factual trap numbers!).
- **Required Fix (`04_aufhebung`):** Thread a shared placeholder table `render_inline(text, ctx, _ph=None)` (stripping `\x00` only at top-level entry when `_ph is None`, and expanding `\x00(\d+)\x00` only at top-level exit) so nested inline calls preserve every code/math/image token intact. Add a `G4`/`G5` assertion that Markdown links with `` `hyq.Circuit` `` and `$H$` in their link label render `<code>hyq.Circuit</code>` and math inside `<a>`.

---

### `F4` — **[MEDIUM]** Uncaught `UnicodeEncodeError` Crash in `sanitize_svg()` on Lone UTF-16 Surrogates in `.ipynb` `image/svg+xml` (`H2` Pre-Parse Guard Gap)
- **Location:** `_tools/hyq_portal.py:139-160` (`sanitize_svg`) and `_tools/hyq_portal.py:1245-1255` (`render_output`).
- **Mechanism:** `p028` v2 §4.2.3 #4 (`H2`) requires strict UTF-8 validation before `ET.fromstring` and graceful `PortalSecurityError` refusal in `render_output()`. When `data` is a `str` decoded by `json.loads()` from an `.ipynb` containing a lone surrogate (e.g., `"\ud800"`), `if isinstance(data, str): text = data` skips `.encode("utf-8")` validation. `ET.fromstring(text)` then raises `UnicodeEncodeError` (uncaught by `except ET.ParseError:`), crashing the entire `hyq_portal.py build` run instead of raising `PortalSecurityError`.
- **Live Reproducer:** Verified in `/tmp/r028a_polemos` (`SURROGATE_BUILD_CRASH: UnicodeEncodeError 'utf-8' codec can't encode character '\ud800' in position 46: surrogates not allowed`).
- **Required Fix (`04_aufhebung`):** Validate `text.encode("utf-8")` (catching `UnicodeEncodeError` -> `raise PortalSecurityError("SVG is not valid UTF-8")`) when `isinstance(data, str)` in `sanitize_svg()`.

---

### `F5` — **[LOW]** Defense-in-Depth Hardening Notes (Non-Blocking, Recommended for `04_aufhebung`)
- **`F5a` (`_svg_value_ok` CSS backslash escape in SVG attributes, `_tools/hyq_portal.py:130-136`):** `fill="u\72 l(https://evil.example/x)"` passes `sanitize_svg()` because `\` is not rejected in `_svg_value_ok` (unlike `url_kind` line 96). Contained in practice by `<img src="data:image/svg+xml;base64,...">` subresource isolation + `META_CSP` (`default-src 'none'; img-src 'self' data:`), but rejecting `"\\" in v` in `_svg_value_ok` closes CSS hex-escape `u\72 l(...)` tricks completely.
- **`F5b` (`make_handler._host_ok` duplicate `Host` headers & port-80 bare `Host`, `_tools/hyq_portal.py:1694-1699`):** `self.headers.get("Host")` inspects only the first `Host` header when two `Host` headers are sent (`200` observed when `Host: 127.0.0.1:<port>` is followed by `Host: evil.example`); checking `len(self.headers.get_all("Host") or []) == 1` enforces RFC 9112 §3.2 (and allowing bare `127.0.0.1`/`localhost`/`[::1]` when `port == 80` matches `p028` v2 §4.2.5 #1). Single-header browser DNS-rebinding (`Host: evil.example`, `Host: 127.0.0.1.evil.example:<port>`) is properly rejected with `421`.
- **`F5c` (`PORTAL_JS` prototype-key guard on `localStorage`, `_tools/hyq_portal.py:2387-2405`):** Guard `data.playlists[who]` and `data.machines[os]` with `Object.prototype.hasOwnProperty.call(...)` so a corrupted `localStorage['hyq_persona'] = 'toString'` degrades cleanly instead of throwing a `TypeError`.
- **`F5d` (`hyq_doctor.py` `c12_disk` transient writability tempfile under `--root agent_notebook`, `_tools/hyq_doctor.py:499-510`):** `NamedTemporaryFile(delete=True)` unlinks immediately and `hyq_doctor.py` exits `2` via `c11_icm`, leaving zero files, but skipping the probe when `"agent_notebook"` is in `target.resolve().parts` aligns `c12_disk` with `_check_out_dir`'s `H15` guard.

---

## 4. What Passed Adversarially in `_tools/hyq_portal.py` (`G3`–`G8` Verified Defenses)

| Surface | Independent Polemos Probe & Measurements | Result |
|---|---|---|
| Full-repo build budgets & CSP (`G4`, `H1`, `H6`, `Q2`) | `79` pages (`81` `.html` incl. `index.html` & `graph.html`), `90` files, **`0` `.md` files** in **`0.751 s`** Air / **`0.92 s`** `laptop-01` (`< 10.0 s`); `search_index.js = 1,144,065 B` (`< 2.0 MiB`), `graph.js = 15,905 B` (`< 512 KiB`), `portal.js = 15,190 B` (`< 30.0 KiB`); `81/81` `.html` carry exact `<meta http-equiv="Content-Security-Policy">` with `style-src 'self'` (zero `'unsafe-inline'`), `0` `style=`, `0` `<style>`, `0` inline `<svg>`, `0` inline executable `<script>`, `0` external subresources | **PASS** |
| Beyond-Opus SVG attacks (`H2`, `G5`) | `<s:svg><s:script>`, nested `<foreignObject><iframe src=javascript:1>`, `<use xlink:href="data:image/svg+xml;base64,...">`, `<filter><feImage href="https://evil...">`, `url( #id )`, `url(//evil)`, `url("javascript:1")`, XML billion-laughs, external entity `SYSTEM "file:///etc/passwd"`, UTF-16 BOM `\xff\xfe`, malformed XML, UTF-8 BOM `\ufeff` -> `0` dangerous outputs; v1 denylist negative control proven bypassed while allowlist holds | **PASS** *(except `F4` surrogate crash & `F5a` `\` note)* |
| Beyond-Opus URL, Mermaid, JSON, Notebook & `50 MiB` guards (`H3`–`H5`, `H16`, `G5`) | Double-encoded `&#x26;#106;avascript:`, `JaVa&#x09;ScRiPt:`, `https:\\evil`, `//evil`, `vbscript:`, `data:text/html`, `data:image/svg+xml`, `file:///etc/passwd` all blocked; Mermaid `click A "javascript:..."`, `click B call fn()`, `style`/`linkStyle` `url(http://evil)`, `%%{init:...}%%`, `A["]><script>"]` neutralized & rendered strictly via `<img>`; `safe_json` escapes `<`, `>`, `&`, `U+2028`, `U+2029`; fake PNG magic bytes containing `<script>` refused; notebook `text/html` strips `<style>`, `onclick=`, `style=`, and escapes `<svg>` / `<a href=javascript:>`; `50 MiB + 1 B` sparse file refused with exit `2` | **PASS** *(except `F1` `/abs/path` workspace escape)* |
| `portal.js` DOM XSS audit | Audited all `249` lines of `PORTAL_JS`: `0` `innerHTML`, `0` `outerHTML`, `0` `insertAdjacentHTML`, `0` `document.write`, `0` `eval`, `0` `new Function`; DOM built strictly via `createElement` + `textContent`; every dynamic `.href` resolves to `root + "pages/..."` | **PASS** |
| `serve` HTTP security (`H7`, `G6`) | `Host: evil.example` -> `421`; `Host: 127.0.0.1.evil.example:<port>` -> `421`; `Host: [::1]:<port>` -> `200`; `/../`, `/%2e%2e%2f`, `/%252e%252e/`, `/index.html%00.png`, file symlink escape, directory symlink escape, `/pages/` directory listing, `/.hyq_portal_manifest.json` -> `400`/`403`/`404` (`0` bytes leaked); `POST`/`PUT`/`DELETE` -> `405`; `--host 0.0.0.0` exits `2` before socket bind without `--allow-remote`; `--host localhost` loopback allowed; CSP + `X-Content-Type-Options: nosniff` + `Referrer-Policy: no-referrer` + `X-Frame-Options: DENY` on every response | **PASS** |
| Reproducibility (`G7`) & `H17` / `G8(e)` gates | Consecutive `--reproducible` builds bitwise SHA-256 identical; `--require-manuals` fails on current `status: stub` / `0`-cell scaffolds (`29` errors); `portal.banned_regex()` catches singular, plural, `-ing`, `-ed`, `-ular`, `-ulars` across all `5` base words in `INSTALL.md`, `manual/**/*.md`, and `manual/**/*.ipynb` | **PASS** |

---

## 5. Rulings on Striker Disclosures (`strike-report.md` §5 & §6)

1. **§5.1 (`python3 -I -m unittest -v _tools/tests/test_onboarding_ux.py` vs `unittest discover`):** **ACCEPTED.** Confirmed on Python `3.12`/`3.13`: `-I` implies `-P` (`safe_path`), preventing path-based `unittest` import without `-s _tools/tests`. Both `python3 -I -m unittest discover -s _tools/tests -p test_onboarding_ux.py -v` and `python3 -I _tools/tests/test_onboarding_ux.py -v` execute all `33` tests under `-I`. Downstream `r028c`/`r028d` briefs should cite the `discover` form.
2. **§5.2 (`assets/graph.js` derived from resolved portal page links):** **ACCEPTED.** Keeps `build` single-pass stdlib (`< 1 s`, `15,905 B`) and aligns graph nodes 1-to-1 with clickable portal pages (including `.ipynb`).
3. **§5.3 (Pre-existing `blueprint.md` Air-only absolute image path breaking `check-icm` on `laptop-01`/`laptop-02`):** **CONFIRMED OUT-OF-SCOPE FOR `r028a`.** `blueprint.md` predates `r028a` (`72de3de`) and is outside `r028a`'s writable scope.
4. **§5.4 (`file://` `[UNTESTED IN BROWSER]` footer label):** **ACCEPTED (`H6`, `Q4`).**
5. **§6 (Reverted `agent_notebook/` symlink mutation-test artifact):** **VERIFIED CLEAN.** Confirmed `agent_notebook/portal_test_out/` is absent on both Air and `laptop-01`, `_check_out_dir` resolves `(root / "agent_notebook").resolve()`, and `G1DoctorPins.test_h15_no_check_out_flag` enforces symlinked `agent_notebook` refusal.

---

## 6. Required `04_aufhebung` Closure Checklist

To flip `r028a` to `pass`, fix **`F1`–`F4`** in `_tools/hyq_portal.py` (optionally folding `F5a`–`F5d`) and add unit tests in `_tools/tests/test_onboarding_ux.py`:
1. **`F1` (`BLOCKER`):** Reject leading `/` (raw or `%2f`) in `url_kind()` / `resolve()` / `check()`, and enforce `os.path.realpath` + `os.path.commonpath` workspace confinement inside `root` in `RenderContext.resolve()`, `_asset_bytes()`, and `check()`.
2. **`F2` (`BLOCKER`):** Fix `_strip_code()` fence length/info-string matching, compute `_md_slugs()` via `render_markdown()` heading slugs (keeping inline code text so `G8Check.test_real_repository_check_passes_without_require` passes `33/33` on `HEAD` with `INSTALL.md` + `manual/TOC.md`), and validate intra-file `k == "anchor"` links in `check()`.
3. **`F3` (`MEDIUM`):** Share `_ph` across recursive `render_inline()` calls so links containing `` `code` `` or `$math$` render intact instead of placeholder integers (`0`, `Trap 2`, etc.).
4. **`F4` (`MEDIUM`):** Catch lone UTF-16 surrogates via `text.encode("utf-8")` -> `PortalSecurityError` in `sanitize_svg()`.
