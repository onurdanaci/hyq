# r027b Aufhebung — Synthesis (`PASS 0B / 0M / 2N`)

- **Closed:** `2026-12-28` (`r027b-py-cut-ffsim`, `py/hyq/cut.py`, `py/hyq/cut_ffsim.py`, `py/hyq/__init__.py`, `py/tests/test_cut.py`)
- **Final Strike Commit:** `6ec6dab` (re-strike 2 by `claude-opus-hitman` answering `ad36a22` & `31053b2`)
- **Final Polemos Verdict:** `pass` (**`0 BLOCKER, 0 MEDIUM, 2 NIT`**) by cold **Gemini Carbon (High)** re-auditor #2
- **ABI & Scope:** Frozen `HYQ_ABI = 3` (`py/hyq/_abi.py`) and `include/hyq/cut.h` (`7` structs `72/80/48/80/88/104/72 B`, `22` exports) untouched; stdlib-only `py/hyq/cut.py` firewall clean; `0` banned domain words.

## Closed Findings (`13/13` Resolved Across Audits #0–#2)
- **Audit #0 (`3acce0f` → `cd6c7be`, `3B / 5M / 3N` CLOSED):**
  - `BLOCKER-01`: `_opt(opt, nparams, what)` enforces `isinstance(opt, HyqOpt)` & exact `opt.n == nparams` across symmetric, `spin_symmetric=False`, and distinct-`circuit_B` modes (`0` GCC ASan OOB reads/writes).
  - `BLOCKER-02`: `_retain()` rollback on failed init, `self._deps = tuple(bs)` + `_execute` pre-check, and `_closure()` traversing `_deps`, `inner`, `compiler`, `manifest` (`os.path.realpath`), `transport`, and `sim`.
  - `BLOCKER-03`: SQLite WAL `JobManifest`-backed `CloudQpuAdapter`s run crash-free on the calling thread with crash-safe WAL resume (`strike-report.md` §7 scope disclosure accepted: `py/hyq/providers/manifest.py` is outside `r027b` writable scope; optional `check_same_thread=False` + per-manifest lock deferred as a future enhancement).
  - `MEDIUM-01`–`05` & `NIT-01`–`03`: all `10+` `cut_ffsim.py` Trap `#47`/`#48` validation bypasses rejected, `CutBlockVQE(polish_true_cost=...)`, `custom_pairs` mismatch check, bogus `policy` enum check, `sub.draw(...)`, removed `or True`, temp `Compiler(hw)` closure, and partial-spend prefix ordering.
- **Re-Audit #1 (`cd6c7be` → `6ec6dab`, `1B / 1N` CLOSED):**
  - `NEW-BLOCKER-01`: `ParallelMultiQpuBackend._bound_lanes` (`py/hyq/cut.py:868, 879-883, 939`) propagates thread-bound status across each entire shared-state lane (and lane `0` under `serialize=True`), re-deriving per request. All `3` attack vectors defeated (`25/25` exact `<Z_0> = 0.249815764675`, `48` uncached multi-item shared-`Compiler` runs `0` GCC ASan errors, `serialize=True` strictly single-threaded).
  - `NEW-NIT-01`: `max_workers` counts the calling thread (`slots = self._workers - (1 if here else 0)`); zero idle pool spawned when only the calling thread runs.

## Verified Fleet Numbers (`6ec6dab`)
- **Air (`Python 3.12.0` no-`ffsim` / `Python 3.13.4` `ffsim 0.0.87`):** `test_cut.py` **`357/0`** & **`368/0`**; **`16/16`** `py/tests` suites pass; `test_polemos_py.py` **`91/0`**; `probe_reaudit2.py` **`99/0`** (`200x` RSS `+0` / `+16 KiB`).
- **`laptop-01` (`RTX 3050 Ti` `HYQ_USE_GPU=1`, `Python 3.10.12` / `ffsim 0.0.80`):** `test_cut.py` **`357/0`** & **`368/0`**; `probe_reaudit2.py` **`104/0`** (`200x` RSS `+0 KiB`).
- **`laptop-01` (GCC `11.4` ASan+UBSan `libhyq.so`):** `test_cut.py` **`357/0`** & **`368/0`**; `probe_reaudit2.py` **`99/0`**, **`0` sanitizer errors**.
- **`laptop-02` (Apple clang 21):** `test_cut.py` **`357/0`**.
- **Non-blocking NITs (`2`):** `NIT-R2-01` (micro-optimization skipping `ThreadPoolExecutor(1)` when `here is None` and `max_workers=1` or `len(work)==1`); `NIT-R2-02` (per-reply `math.isfinite(cost.seconds)` check inside `one(part)` mirroring `_quote_split` and C `mux_run`).
