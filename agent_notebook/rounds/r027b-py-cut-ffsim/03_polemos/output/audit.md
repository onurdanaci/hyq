# r027b Polemos Cross-Vendor Red-Team Audit — RE-AUDIT #1 (`03_polemos`)

- **Round:** `r027b-py-cut-ffsim` (Phase 17B — Python Circuit Cutting Bindings & Lazy `ffsim` Adapter)
- **Audited Re-Strike Commit:** `cd6c7be` (`claude-opus-hitman` strike v2, answering prior audit `ad36a22` over `3acce0f`; `py/` unchanged through `HEAD` `45e0d10`)
- **Polemos Re-Auditor:** `carbon` (fresh cold Gemini Carbon High)
- **Verdict:** **`fail`** — **`1 BLOCKER` · `0 MEDIUM` · `1 NIT`** *(all `11 / 11` prior findings `3B / 5M / 3N` verified closed; `1` new thread-safety / C memory-corruption `BLOCKER` + `1` `NIT` introduced in the `ParallelMultiQpuBackend` hybrid calling-thread + worker-thread scheduler)*

---

## 1. RE-AUDIT #1 Executive Summary & Scope / ABI / Boundary Verification

1. **Writable Scope & Frozen ABI Integrity (`PASS`):**
   - `git show --stat cd6c7be` touches **only** `py/hyq/cut.py` (`1,007` lines), `py/hyq/cut_ffsim.py` (`318` lines), `py/tests/test_cut.py` (`1,190` lines), `4` run directories under `runs/`, and `agent_notebook/rounds/r027b-py-cut-ffsim/02_strike/output/{strike-report.md,check.md}` (`py/hyq/__init__.py` remains `85` lines from `3acce0f`).
   - `git diff 619c345..cd6c7be --stat -- include/ alg/ core/ compile/ sim/ cal/ opt/ py/hyq/_abi.py ising/ py/qising/ wiki/` is **`0` lines**. `HYQ_ABI = 3` (`30` frozen `_abi.py` structs), `include/hyq/cut.h` (`7` LP64 structs `72/80/48/80/88/104/72 B`, `75` field offsets, `22` exports), and sibling `QISING_ABI = 1` are untouched.
   - `python3 -B _tools/check_boundaries.py` (`pass`), `python3 -I _tools/links.py` (`2,001` files, `3,840` links, `0` broken), `PYTHONPATH=py python3 py/tests/test_polemos_py.py` (`91 hold, 0 broken`), and case-insensitive banned-word scans across all strike files pass with **`0` violations**.
   - `HAVE_CUT_SYMBOLS = False` graceful degradation (`HyqError(HYQ_E_UNSUPPORTED)` across all `14` C-backed entry points + `_layout_check()`) and full-API `sys.meta_path` stdlib firewall (blocking `numpy`, `scipy`, `matplotlib`, `qiskit`, `ffsim`, `qising` before `import hyq`) both pass `100%`.

2. **Closure of Prior Audit (`ad36a22`) Findings (`11 / 11` CLOSED) & Fleet Regression Suites (`PASS`):**
   - Every one of the `11` findings (`BLOCKER-01`..`03`, `MEDIUM-01`..`05`, `NIT-01`..`03`) from the initial audit of `3acce0f` is verified closed on its reported mechanism across **MacBook Air** (no-`ffsim` Python `3.12.0` + `ffsim 0.0.87` Python `3.13.4`) and **`laptop-01`** (`RTX 3050 Ti` CUDA `HYQ_USE_GPU=1` Python `3.10.12` + `ffsim 0.0.80` `ffvenv` + fresh GCC `11.4` ASan+UBSan `/tmp/r027b_reaudit/libhyq_asan.so`).
   - All `16` Python test suites in `py/tests/` pass on Air (`0` failures), and `py/tests/test_cut.py` passes **`347 / 0`** (without `ffsim`) and **`358 / 0`** (with `ffsim`) across Air, `laptop-01` CUDA, and `laptop-01` GCC ASan+UBSan.

3. **Why RE-AUDIT #1 Fails (`1 BLOCKER` · `0 MEDIUM` · `1 NIT`):**
   - To fix `BLOCKER-03` within `r027b`'s writable scope, `ParallelMultiQpuBackend` (`py/hyq/cut.py:841, 929-930`) added a hybrid calling-thread + `ThreadPoolExecutor` scheduler. However, `self._bound = [_thread_bound(b) for b in bs]` was computed **per individual backend** instead of **propagated across each shared-state lane** (`self.lanes`).
   - Whenever a lane (`self.lanes[i] == self.lanes[j]`, either from `_lanes()` shared-state union-find or from `serialize=True`) mixes an SQLite-manifest `CloudQpuAdapter` (`_bound == True`) with a non-SQLite backend (`_bound == False`), `_execute` **splits that single lane across two concurrent threads** (`("caller",)` on the calling thread vs `("lane", L)` on a worker thread), causing **silent `O(1)` C statevector corruption (`<Z_0> = 1.3491 > 1.0` with `HYQ_OK`)**, **freed C heap reads + GCC AddressSanitizer `DEADLYSIGNAL SEGV` inside `hyq_compiler_run` (`compile/src/hyq_compile.c:607`)**, and **concurrent multi-thread execution even when `serialize=True` is explicitly passed** (`NEW-BLOCKER-01`).

---

## 2. Prior Findings Closure Ledger (`11 / 11` Verified Closed)

| Prior ID | Summary (`3acce0f`) | Re-Audit #1 Verification (`cd6c7be`) | Status |
|---|---|---|---|
| **`BLOCKER-01`** | `CutVQE` & `ForgedVQE` omitted `opt.n` & `HyqOpt` checks (`Trap #38`), causing ASan C heap over-read (`ask`) & overflow write (`best`). | `_opt(opt, nparams, what)` (`py/hyq/cut.py:306-314`) enforces `isinstance(opt, HyqOpt)` (`TypeError` on `Adam`, `AMSGrad`, `SGD`, `LBFGS`, non-optimizers) and `opt.n == nparams` (`ValueError` on `opt.n < np`, `opt.n > np`, `nparams == 0`, symmetric `npA`, `spin_symmetric=False` `2*npA`, and distinct `circuit_B` `npA + npB`). Verified across all `10` `HyqOpt` families (`SPSA`, `CMAES`, `COBYLA`, `SPSA2`, `Powell`, `NelderMead`, `FDGradOpt(Adam)`, `FDGradOpt(LBFGS)`, `PSROpt`, `RotosolveOpt`) + hostile mismatches against GCC ASan+UBSan `/tmp/r027b_reaudit/libhyq_asan.so` on `laptop-01`: **`0` sanitizer errors, `0` OOB reads/writes**. | **CLOSED** |
| **`BLOCKER-02`** | `ParallelMultiQpuBackend` leaked `_borrowers` on partial init failure, left `_deps = ()` bypassing inner `close()`, and missed cloud `.compiler` / `.transport.sim` in `_closure()`. | `ParallelMultiQpuBackend.__init__` (`py/hyq/cut.py:842-852`) wraps `_retain()` in `try / except BaseException` releasing held handles on failure (`[b0, b1, closed]`, bad `max_qubits`/`policy`/`serialize` all leave `_borrowers == 0` and `_raw is None` on close), sets `self._deps = tuple(bs)` + `_execute` pre-check (`0` items dispatched to surviving widths after inner `close()`, outer `ZNE(pm)` blocked), and `_closure()` traverses `_deps`, `inner`, `compiler`, `manifest` (plus `os.path.realpath` across symlinks), `transport`, and `sim` (verified across `ZNE(ReadoutFix(ca1))` + `Record(ca2)`). | **CLOSED** |
| **`BLOCKER-03`** | `ParallelMultiQpuBackend` crashed 100% of the time with `sqlite3.ProgrammingError` on SQLite WAL `JobManifest`-backed `CloudQpuAdapter`s. | Thread-bound SQLite lanes run on the calling thread (`py/hyq/cut.py:788-804, 929-937`). Verified crash-free over `2` SQLite WAL manifests + mid-batch `SimulatedCrash` recovery (`0` duplicate submissions on completed QPU; `0` new submissions and bit-exact value on reopened manifests) + mixed `[SQLite, JSON, RefStatevector]` and `[SQLite, 2x GpuNoiselessSim]` runs. Scope disclosure accepted (Section 4 below), subject to fixing `NEW-BLOCKER-01` in the hybrid lane scheduler. | **CLOSED** *(see §3 `NEW-BLOCKER-01` & §4 Ruling)* |
| **`MEDIUM-01`** | `py/hyq/cut_ffsim.py` `int()`/`float()` pre-coercions (`Trap #47`), unvalidated `hop_circuit`/`xor_offset`, and silent `NaN`/`Inf` `core_energy`/`tol` swallowing. | `_int` (`operator.index`, `bool` refused), `_real` (`bool`/`str`/`bytes` refused, finite), and `_pairs` (`p != q`, range, non-empty) (`py/hyq/cut_ffsim.py:53-91`) reject all `10+` reproducers across `from_ffsim_hop_operator` (incl. `2 * theta` overflow `1e308`), `hop_circuit` (`cz` strict `bool`), `occupations_to_bitstrings`, `xor_offset` (unequal lengths, empty, `bool`, float, negative, `>= 2^62`), and `blocked_jw_from_fermion_tensors` (`core_energy=NaN/+-Inf/True/"0.1"`, `tol=NaN/Inf/-1e-12/True`). | **CLOSED** |
| **`MEDIUM-02`** | `CutBlockVQE` omitted `"polish_true_cost"` from boolean `switches`. | `CutBlockVQE.__init__` (`py/hyq/cut.py:553`) passes `("polish_true_cost",)`: `False`, `True`, `0`, `1` execute cleanly; `2`, `-1`, `1.0`, `"yes"`, `None` raise `ValueError`. | **CLOSED** |
| **`MEDIUM-03`** | `_cut_opts` silently ignored `custom_pairs` when `model != "spm_custom"`. | `_cut_opts` (`py/hyq/cut.py:270-273`) raises `ValueError` in both mismatch directions across all `5` cut entry points (`cut_eval_observable`, `cut_eval_matrix_element`, `cut_check_trace_psd`, `CutVQE`, `CutBlockVQE`). | **CLOSED** |
| **`MEDIUM-04`** | `ParallelMultiQpuBackend` accepted bogus integer `policy` values (`999`, `-5`). | `_enum` (`py/hyq/cut.py:225-226`) enforces `v in table.values()` after `bool`/float `TypeError`; `999`, `-5`, `0`, `3`, `True`, `False`, `1.5` rejected identically by both `ParallelMultiQpuBackend` and `MuxBackend`. | **CLOSED** |
| **`MEDIUM-05`** | `hyq.draw(sub)` on `OwnedCircuit` advertised in `py/hyq/cut.py:7` raised `TypeError`. | `py/hyq/cut.py:7` updated to `sub.draw("text")`, matching `r020a`/`r022a` (`OwnedCircuit.draw` / `Circuit.draw` on live circuits vs `hyq.draw` on `CircuitSnapshot | NativeSnapshot`) without touching out-of-scope `py/hyq/draw.py`. Verified `sub.draw("text" | "svg" | "auto")` == `hyq.draw(sub.to_circuit().snapshot(), ...)` and `hyq.draw(tap.circuits[0], "svg")`. | **CLOSED** |
| **`NIT-01`** | Tautological `) or True` in `py/tests/test_cut.py:889-890`. | Removed (`0` occurrences of `or True` in `py/tests/test_cut.py`). | **CLOSED** |
| **`NIT-02`** | `compile_forged_subcircuits` left temporary `Compiler(hw)` and partial `OwnedCircuit`s to GC. | `py/hyq/cut_ffsim.py:287-313` closes owned `comp` in `finally:` and closes `oc` / `out` on mid-loop failure (verified under mid-loop QASM3 exception). | **CLOSED** |
| **`NIT-03`** | `strike-report.md` line count (`243` vs `263`) & partial-spend message truncation risk. | `strike-report.md` §1 line counts match `wc -l` (`1007`, `318`, `1190`); `py/hyq/cut.py:951-953` places `"N inner backend(s) completed; partial spend ..."` before `"inner error: ..."`. | **CLOSED** |

---

## 3. Surviving / New Findings in Re-Strike `cd6c7be` (`1 BLOCKER` · `0 MEDIUM` · `1 NIT`)

### `NEW-BLOCKER-01` — `ParallelMultiQpuBackend` Indexes `self._bound` Per-Backend Instead of Per-Lane, Splitting Shared-State Lanes (and `serialize=True`) Across Two Concurrent Threads: Silent `O(1)` C Statevector Corruption (`<Z_0> = 1.349 > 1.0` with `HYQ_OK`) & GCC ASan `SEGV` in `hyq_compiler_run`

- **Location:** `py/hyq/cut.py:837`, `py/hyq/cut.py:841`, `py/hyq/cut.py:929-937` (`ParallelMultiQpuBackend.__init__`, `ParallelMultiQpuBackend._execute`)
- **Mechanism:**
  In `ParallelMultiQpuBackend.__init__`:
  ```python
  self.lanes = [0] * len(bs) if serialize else _lanes(bs)
  ...
  self._bound = [_thread_bound(b) for b in bs]
  ```
  and in `ParallelMultiQpuBackend._execute`:
  ```python
  for part in parts:  # every thread-bound lane joins one group that runs on this (the calling) thread
      key = ("caller",) if self._bound[part[0]] else ("lane", self.lanes[part[0]])
      groups.setdefault(key, []).append(part)
  ...
  here = groups.pop(("caller",), None)
  with concurrent.futures.ThreadPoolExecutor(max_workers=min(self._workers, max(1, len(groups)))) as ex:
      futs = [ex.submit(lane, g) for _, g in sorted(groups.items())]
      outs = [lane(here)] if here else []
      outs += [f.result() for f in futs]
  ```
  `_lanes(bs)` (`lines 807-821`) merges any backends sharing non-reentrant C state (`RefStatevector`, `NoiselessSim`, `NoisySim`, `Compiler`) into the same lane ID `L`, and `serialize=True` assigns every backend to lane `0`. However, `self._bound` is evaluated **per individual backend `part[0]`** rather than propagated across all members of lane `L`. Whenever lane `L` contains both an SQLite-manifest `CloudQpuAdapter` (`self._bound[i] == True`) and a non-SQLite backend (`self._bound[j] == False`, such as `sim`, `ZNE(sim)`, `NoisySim(hw, comp)`, `PythonQpuBackend`, or a second `CloudQpuAdapter` with `manifest=None` or `fmt="json"`):
  - `part` for backend `i` gets `key = ("caller",)` and executes on the **calling thread** (`lane(here)` at `line 936`).
  - `part` for backend `j` — **in the exact same lane `L`!** — gets `key = ("lane", L)` and is already running concurrently on a **`ThreadPoolExecutor` worker thread** (`ex.submit(lane, g)` at `line 935`).
  - Both threads enter non-reentrant C simulator / compiler functions (`ctypes.CDLL` releases the Python GIL) at the same time on the same C struct pointer!

- **Three Live Reproducers Confirmed on Air & `laptop-01` (`/tmp/r027b_reaudit/`):**
  1. **Silent `O(1)` C statevector corruption returning unphysical `<Z_0> > 1.0` with `HYQ_OK` (`Trial 0`, 100% stock `hyq` API, `/tmp/r027b_reaudit/repro_lane_split_race2.py`):**
     Constructing `sim = hyq.RefStatevector(1)`, `a_sq = hp.get_provider("mock", sim_backend=sim, mitigation_owner="hyq", manifest=hp.JobManifest("p.sqlite"), sleep_fn=lambda _: None)`, and `pm = cut.ParallelMultiQpuBackend([a_sq, sim], max_qubits=[3, 12], policy="tightest_fit")` produces `pm.lanes == [0, 0]` and `pm._bound == [True, False]`. Running one multi-item `HYQ_AVERAGES` request (`3Q` routed to `a_sq` on calling thread + `11Q` routed to `sim` on worker thread) corrupts `ref_sim_t`'s shared `s->scratch` / `s->num_buf` in-place while returning `rc == HYQ_OK (0)`:
     - **Air (Apple clang arm64):** `TRIAL 0: SILENT C MEMORY CORRUPTION! item=1 obs=0 expected=0.249815764675 got=1.349126327351 diff=1.09931`
     - **`laptop-01` (`gcc 11.4` x86_64):** `TRIAL 0: SILENT C MEMORY CORRUPTION! item=1 obs=0 expected=0.249815764675 got=1.301077899997 diff=1.05126`
  2. **Freed C heap poison read & GCC AddressSanitizer `DEADLYSIGNAL SEGV` in shared `Compiler` — even with `serialize=True`! (`/tmp/r027b_reaudit/l01_asan_eagle_uaf.log`, `/tmp/r027b_reaudit/air_probe_ffsim.log`):**
     Constructing `[ca1, ca2]` sharing `comp = hyq.Compiler(hw)` where `ca1` has an SQLite `JobManifest` and `ca2` has `manifest=None`, even with **`serialize=True`** (`pm = cut.ParallelMultiQpuBackend([ca1, ca2], ..., serialize=True)`), sets `pm.lanes == [0, 0]` and `pm._bound == [True, False]`, racing inside `hyq_compiler_run`:
     - **Air (`ibmq-ourense-2019-09-29`):** reads freed heap metadata (`ValueError: hyq_native angle 1: CSR range [-1875173114, 0) invalid or idx / coef NULL` and `hyq_native op 5: angles [12, 15) outside nangles = 13`).
     - **`laptop-01` GCC ASan+UBSan (`synthetic-eagle-14q`, `serialize=True`):**
       ```text
       AddressSanitizer:DEADLYSIGNAL
       ==298894==ERROR: AddressSanitizer: SEGV on unknown address 0x50adf5f771b0 (... T6)
       ==298894==The signal is caused by a READ memory access.
           #0 0x71b4c3e67cdf in route_and_lower compile/src/hyq_compile.c:607
           #1 0x71b4c3e67cdf in hyq_compiler_run compile/src/hyq_compile.c:1506
       ```
  3. **`serialize=True` contract broken for user `PythonQpuBackend` closures (`/tmp/r027b_reaudit/probe_reaudit_r027b.py`):**
     `py/hyq/cut.py:827-828` explicitly directs users whose `PythonQpuBackend(fn)` closure hides a shared simulator to `"pass serialize=True"`. Yet `ParallelMultiQpuBackend([sqlite_adapter, py_worker], serialize=True)` sets `lanes=[0, 0]`, `_bound=[True, False]`, and deterministically hits a 2-thread `threading.Barrier(2)` simultaneously on distinct OS thread IDs (`6182400000` vs `8404539840` on Air; `129613865997888` vs `129613901300160` on `laptop-01`).

- **Required Fix:**
  Propagate thread-bound status **across each lane** so that if *any* backend in lane `L` is thread-bound (including lane `0` under `serialize=True`), **every** backend in lane `L` runs sequentially in order on `("caller",)`:
  ```python
  bound_lanes = {self.lanes[i] for i, b in enumerate(bs) if _thread_bound(b)}
  self._bound = [self.lanes[i] in bound_lanes for i in range(len(bs))]
  ```
  (Also consider checking `_thread_bound(b)` dynamically in `_execute` or documenting that `adapter.manifest` is fixed at construction, and apply `NEW-NIT-01` below so `max_workers=1` never overlaps `"caller"` with a worker thread.)

---

### `NEW-NIT-01` — `ParallelMultiQpuBackend(max_workers=1)` Overlaps Calling Thread + `1` Worker Thread (`2` Active Threads) and Allocates Unused `ThreadPoolExecutor` When `groups` Is Empty

- **Location:** `py/hyq/cut.py:934-937`
- **Detail:** When `here` (`("caller",)`) is non-empty and `groups` has `>= 1` worker lane, `ThreadPoolExecutor(max_workers=min(self._workers, max(1, len(groups))))` runs `1` worker thread simultaneously with `lane(here)` on the calling thread even when the user explicitly passed `max_workers=1` (`2` concurrent active threads). Additionally, when `groups` is empty (`len(groups) == 0`, e.g., SQLite-only adapters or `serialize=True` with an SQLite adapter), `_execute` still constructs and tears down an idle `ThreadPoolExecutor(max_workers=1)` on every request. Deducting the active caller slot (`worker_slots = self._workers - (1 if here else 0)`) and executing sequentially without creating `ThreadPoolExecutor` whenever `not groups or worker_slots <= 0` enforces `max_workers=1` strictly while keeping full `len(bs)` concurrency by default (`max_workers=None`).

---

## 4. Explicit Ruling on Opus's `BLOCKER-03` Scope Disclosure (`strike-report.md` §7)

- **Opus's Disclosure (`strike-report.md` §7 & `py/hyq/cut.py:823-826`):** Because `py/hyq/providers/manifest.py` opens SQLite WAL connections with default `check_same_thread=True` and lies outside `r027b`'s writable scope (`py/hyq/cut.py`, `py/hyq/cut_ffsim.py`, `py/hyq/__init__.py`, `py/tests/test_cut.py`), `ParallelMultiQpuBackend` executes SQLite-manifest lanes on the calling thread (overlapping independent non-SQLite worker lanes, crash-free and with crash-safe resume), while two SQLite-manifest adapters execute sequentially on the calling thread unless `04_aufhebung` widens scope to add `check_same_thread=False` + per-manifest lock in `py/hyq/providers/manifest.py`.
- **Polemos Ruling:** **ACCEPTED FOR `r027b` SCOPE (DEFERRED `04_aufhebung` ENHANCEMENT OPTION).**
  1. Respecting `01_brief`'s strict file boundary (`not` modifying `py/hyq/providers/manifest.py` without orchestrator authorization) is proper workspace discipline.
  2. Executing SQLite-bound lanes on the calling thread completely eliminates the `sqlite3.ProgrammingError` crash, preserves crash-safe WAL resume (`0` duplicate jobs), overlaps SQLite cloud lanes with independent non-SQLite worker lanes (e.g., local CPU/CUDA simulators or JSON-manifest cloud adapters), and transparently documents the sequential two-SQLite-manifest behavior in both docstring and strike report.
  3. **What blocks `pass` is NOT this scope boundary** — it is `NEW-BLOCKER-01` inside `py/hyq/cut.py` itself, where per-backend `self._bound[part[0]]` splits a single shared-state lane (and `serialize=True`) across the calling thread and a worker thread. Once `self._bound` is propagated per-lane in `py/hyq/cut.py` (with regressions in `py/tests/test_cut.py`), `r027b` satisfies its full scope cleanly; true multi-SQLite-thread concurrency in `py/hyq/providers/manifest.py` may optionally be scheduled in `04_aufhebung` or a dedicated `providers` maintenance round.
  4. All `7` original disclosures in `strike-report.md` §4 (`C == Py bitwise` scope, `ffsim` `SingleFactorizedHamiltonian` PSD assumption, hop-gate `phi_C = -2 * theta_ffsim` sign convention, `H3` `xor_offset` + Heisenberg `U != V` refusal, `ReadoutFix` readout-free noisy target, `USE_QISKIT_C=1` compiler fallback, and duck-typed spin-sector operator inputs + user-closure `serialize=True` caveat once `NEW-BLOCKER-01` is fixed) stand **ACCEPTED**.

---

## 5. Exact RE-AUDIT #1 Reproduction Matrix & Fleet Measurements

All scratch probes, builds, and logs reside strictly in `/tmp/r027b_reaudit/` on both Air and `laptop-01` (`0` repository edits outside `03_polemos/output/{audit.md,check.md}`):

| Host / Environment | Command | Measured Result |
|---|---|---|
| **Air** (macOS arm64, Apple clang, Python `3.12.0`, no `ffsim`) | `PYTHONPATH=py python3 py/tests/test_cut.py` | **`347 checks, 0 failures (2.06 s)`** |
| **Air** (macOS arm64, Python `3.13.4`, `ffsim 0.0.87`, `numpy 2.5.5`) | `PYTHONPATH=py /private/tmp/claude-501/s/305095304063/scratchpad/ffvenv/bin/python py/tests/test_cut.py` | **`358 checks, 0 failures (2.60 s)`** (`\|hyq - ffsim\| <= 2.1e-13`) |
| **Air** (all `16` suites in `py/tests/test_*.py`) | `for t in py/tests/test_*.py; do PYTHONPATH=py python3 "$t"; done` | **`16 / 16` suites PASS, `0` failures** (`polemos_py: 91 hold, 0 broken`, `providers: 627/0`, `qising: 99/0`, `dqe: 190/0`, `optimizers: 153/0`, ...) |
| **Air** (Re-Audit probe + split-lane C corruption reproducer, no `ffsim` & `ffsim 0.0.87`) | `HYQ_REPO=$PWD python3 /tmp/r027b_reaudit/probe_reaudit_r027b.py` && `python3 /tmp/r027b_reaudit/repro_lane_split_race2.py` | **`244 / 0` closure & capability checks PASS** (`200x` RSS `+16` / `+240 KiB`); **`NEW-BLOCKER-01` confirmed** (`Trial 0` `<Z_0> = 1.349126327351` vs `0.249815764675`, `CSR range [-1875173114, 0)`, `serialize=True` 2-thread barrier hit) |
| **`laptop-01`** (`Ubuntu 22.04`, `gcc 11.4`, `RTX 3050 Ti` `sm_86`, `HYQ_USE_GPU=1`, Python `3.10.12`, no `ffsim`) | `HYQ_USE_GPU=1 PYTHONPATH=py /usr/bin/python3 py/tests/test_cut.py` | **`347 checks, 0 failures (5.52 s)`** |
| **`laptop-01`** (`RTX 3050 Ti` `HYQ_USE_GPU=1`, `ffvenv` `ffsim 0.0.80`, `numpy 2.2.6`) | `HYQ_USE_GPU=1 PYTHONPATH=py ~/hyq_work/ffvenv/bin/python py/tests/test_cut.py` | **`358 checks, 0 failures (7.46 s)`** (`\|hyq - ffsim\| <= 2.0e-13`) |
| **`laptop-01`** (Re-Audit probe + live `RTX 3050 Ti` `GpuNoiselessSim` parallel mux, plain & `ffvenv`) | `HYQ_USE_GPU=1 HYQ_REPO=$PWD ~/hyq_work/ffvenv/bin/python /tmp/r027b_reaudit/probe_reaudit_r027b.py` | **`247 / 0` closure, GPU (`\|CPU - GPU\| <= 1e-12`, SQLite + `2x GpuNoiselessSim` `<= 4.5 sigma`), & firewall checks PASS** (`200x` RSS `+0 KiB` on both Pythons); **`NEW-BLOCKER-01` confirmed** |
| **`laptop-01`** (GCC `11.4` ASan+UBSan `/tmp/r027b_reaudit/libhyq_asan.so`: `test_cut.py` + `241` closure checks) | `LD_PRELOAD="$(gcc -print-file-name=libasan.so):$(gcc -print-file-name=libubsan.so)" ASAN_OPTIONS=detect_leaks=0:halt_on_error=1:quarantine_size_mb=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 HYQ_LIB=/tmp/r027b_reaudit/libhyq_asan.so ...` | `test_cut.py` **`347 / 0`** (`4.06 s`) & **`358 / 0`** (`6.47 s`); **`241 / 0` closure gates PASS** (`0` ASan/UBSan reports across all `BLOCKER-01` hostile `opt.n` & `10`-optimizer checks; `200x` RSS `+988 KiB`) |
| **`laptop-01`** (GCC ASan+UBSan on `NEW-BLOCKER-01` split-lane reproducers) | `... HYQ_LIB=/tmp/r027b_reaudit/libhyq_asan.so /usr/bin/python3 /tmp/r027b_reaudit/repro_lane_split_race2.py` (and shared-`Compiler` `serialize=True` reproducer) | **`Trial 0` `<Z_0> = 1.301077899997` (`diff = 1.05126`)** on shared `RefStatevector`, and **`AddressSanitizer: SEGV` (`READ` at `route_and_lower compile/src/hyq_compile.c:607` -> `hyq_compiler_run:1506`)** on shared `Compiler` with `serialize=True` |
