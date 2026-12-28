# r027b Polemos Cross-Vendor Red-Team Audit (`03_polemos`)

- **Round:** `r027b-py-cut-ffsim` (Phase 17B — Python Circuit Cutting Bindings & Lazy `ffsim` Adapter)
- **Audited Strike Commit:** `3acce0f` (`claude-opus-hitman`, over C baseline `619c345`)
- **Polemos Auditor:** `carbon` (fresh cold Gemini Carbon High)
- **Verdict:** **`fail`** — **`3 BLOCKER` · `5 MEDIUM` · `3 NIT`**

---

## 1. Executive Summary & Scope / ABI Isolation Audit

Opus's `3acce0f` strike delivers clean, high-accuracy numerical plumbing across `py/hyq/cut.py` (`953` lines), `py/hyq/cut_ffsim.py` (`263` lines), `py/hyq/__init__.py` (`+18 / -1` lines), and `py/tests/test_cut.py` (`1,044` lines):
- **Frozen Scope & `HYQ_ABI = 3` Integrity (`PASS`):** `git diff --stat 619c345..3acce0f -- include/ alg/ core/ compile/ sim/ cal/ opt/ py/hyq/_abi.py ising/ py/qising/ wiki/` is **`0` lines**. `HYQ_ABI = 3` (`30` frozen `_abi.py` structs) and sibling `QISING_ABI = 1` are untouched. `python3 _tools/check_boundaries.py` and `python3 -I _tools/links.py` (`1,956` files, `3,785` links) pass with **`0` banned domain words**.
- **Struct Layout & `22` Export Signatures (`PASS`):** Independently verified all **`7` LP64 struct sizes** (`HyqForgeOptions: 72 B`, `HyqForgeEvalResult: 80 B`, `HyqCutPlanInfo: 48 B`, `HyqCutOptions: 80 B`, `HyqCutEvalResult: 88 B`, `HyqCutPsdReport: 104 B`, `HyqCutBlockOptOptions: 72 B`), all **`75` `offsetof` field offsets** against `include/hyq/cut.h`, all **`22` C99 function prototypes**, and `HAVE_CUT_SYMBOLS = False` graceful `HYQ_E_UNSUPPORTED` degradation across all `14` C-backed callables plus `_layout_check()`.
- **Stdlib-Only Core Firewall (`PASS`):** Verified in an isolated subprocess inserting a `sys.meta_path` blocker for `numpy`, `scipy`, `matplotlib`, `qiskit`, and `ffsim` *before* `import hyq`: `hyq.cut` imports eagerly, `hyq.cut_ffsim` remains lazy until attribute access (`__getattr__`), `qising` is absent from `sys.modules`, and every Track (a), Track (b), `MuxBackend`, `ParallelMultiQpuBackend`, `CircuitTap`, `draw("text" | "svg")`, and `cut_ffsim` mock API executes with `0` blocked imports.
- **Independent Fleet & CUDA GPU Execution (`PASS` on positive capability gates):**
  - **MacBook Air (Apple clang, Darwin arm64):** `py/tests/test_cut.py` passes **`292 / 0`** (`1.97 s`, Python `3.12.0`, no `ffsim`) and **`303 / 0`** (`3.04 s`, Python `3.13.4`, `ffsim 0.0.87`, `numpy 2.5.5`). Cold Polemos capability suite `/tmp/r027b_polemos/probe_r027b.py` passes **`258 / 0`** (no `ffsim`) and **`259 / 0`** (`ffsim 0.0.87`), including Tutorial `4.1` `185`-term / `E_0 = -74.99542977 Ha` sector FCI parity (`|diff| <= 3.1e-13`) and a `200x` create/run/close RSS stress loop (`+256` to `+304 KiB` flat RSS).
  - **`laptop-01` (`odanaci-creator-m16-a11ud`, Ubuntu 22.04, `gcc 11.4`, `NVIDIA GeForce RTX 3050 Ti Laptop GPU` `sm_86`):** `HYQ_USE_GPU=1` `py/tests/test_cut.py` passes **`292 / 0`** (`4.20 s`, `/usr/bin/python3` `3.10.12`) and **`303 / 0`** (`6.85 s`, `ffvenv` `ffsim 0.0.80`, `numpy 2.2.6`). Cold Polemos capability suite passes **`277 / 0`** (no `ffsim`) and **`278 / 0`** (`ffsim 0.0.80`), including live `RTX 3050 Ti` `GpuNoiselessSim` (`NATIVE_SV`, `PTM_PAULI`, `SUPEROP_2N`: `|CPU - GPU| <= 1e-12`), `GpuNoisySim` on 5Q `ibmq_ourense` (`PTM_PAULI`, `SUPEROP_2N`: `<= 1e-10`; `TRAJECTORIES` `8,000` shots within `3.5 sigma`), `MuxBackend` / `ParallelMultiQpuBackend` over `[GpuNoiselessSim, RefStatevector]`, and `200x` RSS flatness (`+60` to `+68 KiB`).

However, cold adversarial probing (`/tmp/r027b_polemos/probe_r027b.py` + GCC AddressSanitizer shared-library reproducers on `laptop-01`) exposed **`3 BLOCKER`s**, **`5 MEDIUM`s**, and **`3 NIT`s** across memory safety (Trap `#38`), `Handle` lifetime / thread safety, cloud SQLite `JobManifest` execution, and Trap `#47` validation.

---

## 2. Findings Ledger (`3 BLOCKER` · `5 MEDIUM` · `3 NIT`)

### `BLOCKER-01` — Trap `#38` Unchecked Optimizer Dimension `opt.n` in `CutVQE` & `ForgedVQE` Triggers C Heap Buffer Over-Read (`ask`) and Heap Buffer Overflow Write (`best`)

- **Location:** `py/hyq/cut.py:298-301` (`_opt`), `py/hyq/cut.py:524-530` (`CutVQE.__init__`), `py/hyq/cut.py:692-702` (`ForgedVQE.__init__`)
- **Mechanism:** Under frozen `HYQ_ABI = 3`, `hyq_opt` (`include/hyq/opt.h`) has no `dim` field in its vtable: `opt->ask` returns a raw `const double *pts` buffer sized for `npts * opt.n` doubles, and `opt->best` writes `opt.n` doubles into a lengthless `double *x_out` buffer (`s->th_best`, allocated for `s->np + 1` doubles at `alg/src/cut.c:1970` and `alg/src/forge.c:1153`). Prior Python wrappers (`QAOA` at `py/hyq/algorithms.py:447`, `SSVQE` at `py/hyq/excited.py:342`, `PSROpt` at `py/hyq/optimizers.py:513`, `GradVQE` at `py/hyq/optimizers.py:585`) explicitly enforce `opt.n == expected_nparams` in Python before calling C (`Trap #38`). `CutVQE` and `ForgedVQE` omit this check completely:
  1. When `opt.n < np` — including the realistic asymmetric open-shell forging mistake where `U` has `9` parameters, `spin_symmetric=False` requires `18` parameters (`theta_A` + `theta_B`), and the caller supplies `COBYLA([0.1] * 9)` — `cv_next` (`alg/src/cut.c:1891`) and `fv_next` (`alg/src/forge.c:1060`) read past `pts` on the C heap, leaking raw adjacent heap bytes (e.g. `3.39519326574e-313` on Air, `1.6e-322` on `laptop-01`) directly into `Report.values`.
  2. When `opt.n > np` (e.g. `SPSA([0.25] * 16)` or `COBYLA([0.25] * 256)` on a `1`-parameter circuit), `spsa_best` / `cob_best` **writes past `s->th_best` on the C heap**, overwriting adjacent C structs (on Air, `0.25 == 0x3fd0000000000000` overwrote an adjacent `hyq_pauli.x` bitmask, yielding `observable Pauli support 0x3fd0000000000000 out of range for 2 qubits` before `SIGSEGV` `rc = -11` / `SIGTRAP` `rc = -5`!).
  3. Additionally, `_opt(opt)` (`py/hyq/cut.py:298-301`) only checks `isinstance(opt, Handle) and hasattr(opt, "ptr")` and its error string explicitly lists `GradOpt` (`"opt must be a hyq optimizer (SPSA, CMAES, COBYLA, GradOpt, ...)"`), which passes `_opt()` and then fails with `ctypes.ArgumentError: expected LP_HyqOpt instance instead of LP_HyqGradOpt` instead of `TypeError`.
- **Live GCC AddressSanitizer Confirmation (`laptop-01`, `/tmp/r027b_polemos/laptop01_asan_b1.log`):**
  - `CutVQE` (`opt.n = 1 < plan.nparams = 16`): `ERROR: AddressSanitizer: heap-buffer-overflow ... READ of size 256 ... in cv_next alg/src/cut.c:1891`
  - `CutVQE` (`opt.n = 16 > plan.nparams = 1`): `ERROR: AddressSanitizer: heap-buffer-overflow ... WRITE of size 128 ... in spsa_best opt/src/hyq_opt.c:100 -> cv_next alg/src/cut.c:1877`
  - `ForgedVQE` (`opt.n = 9 < s->np = 18`, `spin_symmetric=False`): `ERROR: AddressSanitizer: heap-buffer-overflow ... READ of size 8 ... in fv_next alg/src/forge.c:1060`
  - `ForgedVQE` (`opt.n = 16 > s->np = 1`): `ERROR: AddressSanitizer: heap-buffer-overflow ... WRITE of size 128 ... in cob_best opt/src/cmaes_cobyla.c:471 -> fv_next alg/src/forge.c:1041`
- **Required Fix:** In `_opt(opt)`, verify `isinstance(getattr(opt, "ptr", None), POINTER(_abi.HyqOpt))` (clarifying that `GradOpt` requires `PSROpt` / `FDGradOpt` or `GradVQE`). In `CutVQE.__init__`, check `opt.n == plan.nparams` (`ValueError` on mismatch). In `ForgedVQE.__init__`, compute `expected_np = npA if (cb is None and o.spin_symmetric) else (npA + (int(cb.contents.nparams) if cb is not None else npA))` and check `opt.n == expected_np` (`ValueError` on mismatch).

---

### `BLOCKER-02` — `ParallelMultiQpuBackend` Broken `Handle` Dependency Wiring: Permanent C Handle Leak on Partial Init Failure, Bypassed Use-After-Close Check, & Unserialized `CloudQpuAdapter` Shared C State

- **Location:** `py/hyq/cut.py:751-780` (`_closure`, `_lanes`), `py/hyq/cut.py:795-814` (`ParallelMultiQpuBackend.__init__`, `_destroy_now`)
- **Three coupled defects:**
  1. **Permanent C handle leak on failed construction (`Trap #38`):** Lines `803-805` run `for b in bs: b._retain(); self._retained = True` without `try / except` prior to `super().__init__`. Calling `ParallelMultiQpuBackend([live_sim, closed_sim])` increments `live_sim._borrowers` to `1`, then raises `ValueError` on `closed_sim._retain()` before `self._retained` or `_init_handle` is reached. Thereafter `live_sim._borrowers` remains `1` permanently: `live_sim.close()` leaves `live_sim._raw` non-`NULL` forever, leaking the C simulator / GPU context. (Compare `CircuitTap.__init__` in `py/hyq/tap.py:78-88`.)
  2. **Bypassed `_check_usable()` when an inner backend is closed (`Trap #38`):** Because `ParallelMultiQpuBackend` leaves `self._deps == ()` instead of `self._deps = tuple(bs)`, calling `b0.close()` while `pm = ParallelMultiQpuBackend([b0, b1])` lives does **not** make `pm.ptr` (or outer wrappers `ZNE(pm)`, `Record(pm)`, `MuxBackend([pm])`) raise `ValueError`! In our probe with `max_qubits=[2, 6]`, closing `b0.close()` left `pm.ptr` accessible, allowed `4Q` requests routed to `b1` to silently succeed (`HYQ_OK`) despite a closed dependency, and on mixed `2Q + 4Q` batches dispatched `b1` concurrently on a worker thread (incurring partial spend) before failing on closed `b0`.
  3. **Shared `CloudQpuAdapter` simulator / `Compiler` data race (`r027a` BLOCKER-01 recurrence):** `_closure(h)` (`lines 751-761`) walks only `_deps` and `inner`, ignoring `CloudQpuAdapter.compiler` (`hyq_compiler_run` reuses a single non-reentrant C buffer, `py/hyq/backends.py:303`) and `getattr(getattr(x, "transport", None), "sim", None)` (`MockCloudTransport.sim`). Passing `[ca1, ca2]` sharing a `Compiler` or `MockCloudTransport` simulator assigns separate concurrent lanes `[0, 1]`, racing on non-reentrant C memory across worker threads.
- **Required Fix:** Follow `CircuitTap.__init__` (`py/hyq/tap.py:78-88`): retain `bs` inside `try ... except BaseException` releasing already-retained handles on failure, set `self._deps = tuple(bs)` (so `Handle._check_usable()` and `Handle._destroy_now()` work uniformly without custom `_retained` state), and extend `_closure(h)` to traverse `getattr(x, "compiler", None)`, `getattr(x, "manifest", None)`, `getattr(x, "transport", None)`, and `getattr(getattr(x, "transport", None), "sim", None)`.

---

### `BLOCKER-03` — `ParallelMultiQpuBackend` Crashes 100% of the Time with SQLite WAL `JobManifest`-Backed `CloudQpuAdapter` Instances

- **Location:** `py/hyq/cut.py:875-907` (`ParallelMultiQpuBackend._execute`) vs `py/hyq/providers/manifest.py:187` (`JobManifest.__init__`)
- **Mechanism:** `p027` §4.1 specifies `ParallelMultiQpuBackend` specifically so that *"when `backends` are `hyq.providers.CloudQpuAdapter` instances backed by SQLite WAL `JobManifest`, independent small-QPU queues submit concurrently and resume crash-safely with `0` duplicate cloud jobs."* However, `JobManifest(path, fmt="sqlite")` opens `sqlite3.connect(self.path, isolation_level=None)` on the caller's thread (`check_same_thread=True` by default in Python `sqlite3`), while `ParallelMultiQpuBackend._execute` executes every lane inside `ThreadPoolExecutor` worker threads. Even with two completely separate SQLite manifest files (`qpu1.sqlite`, `qpu2.sqlite`), every run fails immediately with:
  `HyqError(HYQ_E_BACKEND, "... inner backend 0 failed (-4): cloud:mock: ProgrammingError: SQLite objects created in a thread can only be used in that same thread.")`
  `py/tests/test_cut.py:826-833` missed this because it constructed both mock providers with `manifest=None`.
- **Required Fix:** Open SQLite WAL manifests in `py/hyq/providers/manifest.py` with `check_same_thread=False` guarded by a per-`JobManifest` `threading.RLock()` around `_db` operations (and include `x.manifest` — plus normalized `os.path.realpath(x.manifest.path)` when two `JobManifest` instances point to the same file — in `_closure` / lane grouping in `py/hyq/cut.py`), and add a live `ParallelMultiQpuBackend` + SQLite WAL `JobManifest` crash-resume regression test in `py/tests/test_cut.py`. (Note: `py/hyq/providers/manifest.py` is inside `py/`, which is not in `01_brief`'s frozen list; confirm scope in `04_aufhebung` if `py/hyq/providers/manifest.py` is touched, or open/serialize thread-safely.)

---

### `MEDIUM-01` — Trap `#47` `int(x)` / `float(x)` Pre-Coercion Bypasses, Unvalidated `hop_circuit` / `xor_offset`, and Silent `NaN` Swallowing in `py/hyq/cut_ffsim.py`

- **Location:** `py/hyq/cut_ffsim.py:83-84, 114-117, 134-143, 151-155, 178, 204-207`
- **Confirmed Bypasses (`10` live reproducers in `/tmp/r027b_polemos/probe_r027b.py`):**
  1. `_hop_pairs` (`lines 134, 137, 143`): wraps `int(norb)`, `int(v)`, and `float(t)` *before* `_abi.check_int` / `_abi.check_float` (verbatim Trap `#47`!), silently accepting `interaction_pairs=[(False, True)]`, `thetas=[True]`, `norb=2.9`, `interaction_pairs=[(0, 1.9)]`, and `thetas=["0.25"]`. (To accept `numpy` integer/float scalars without importing `numpy` while obeying Trap `#47`, reject `isinstance(v, bool)` first, then use `operator.index(v)` for ints, and reject `isinstance(v, (bool, str, bytes, bytearray))` before `__float__` for floats.)
  2. `_occ_mask` (`line 178`): wraps `int(p)` before `_abi.check_int`, silently accepting `occupations_to_bitstrings([[False, True]], 3)` and `[[0.9, 1.9]]` as `([3], None)`.
  3. `hop_circuit` (`lines 151-155`): `prs = [(int(p), int(q)) for p, q in interaction_pairs]` omits `_abi.check_int`, `0 <= p, q < n`, `p != q`, non-empty `prs`, and `isinstance(cz, bool)` checks (`hop_circuit(3, [(0, 0)], 1, cz=False)` and `hop_circuit(3, [(False, True)], 1)` silently succeed; `hop_circuit(3, [], 1)` raises `ZeroDivisionError`).
  4. `xor_offset` (`lines 204-207`): `zip(bitstrings_A, bitstrings_B)` silently truncates unequal lengths (`xor_offset([1], [3, 999]) -> 2`), `int(a) ^ int(b)` accepts `bool` (`xor_offset([False], [True]) -> 1`) and negative ints, and empty inputs return `None` instead of raising `ValueError`.
  5. `blocked_jw_from_fermion_tensors` (`lines 83-84, 114-117`): `core_energy` and `tol` are not checked for `math.isfinite` (or `tol >= 0`). Because `abs(NaN) > tol` is `False`, `core_energy=float("nan")` silently drops the core energy, `core_energy=float("inf")` emits an infinite Pauli weight, and `tol=float("nan")` disables the non-Hermitian imaginary-residue check (`abs(c.imag) > NaN` is `False`) while dropping all terms!

---

### `MEDIUM-02` — `CutBlockVQE` Omits `"polish_true_cost"` from Boolean `switches`, Rejecting `polish_true_cost=False` / `True`

- **Location:** `py/hyq/cut.py:543`
- **Mechanism:** `py/hyq/cut.py:18` documents `"0 / 1 switches accept only bool / 0 / 1 (Trap #47)"`, enforced on `("group_commuting", "deduplicate_local")` in `_cut_opts` and `("spin_symmetric", "skip_pauli_symmetries", "group_commuting")` in `_forge_opts`. `CutBlockVQE.__init__` passes `switches=()` to `_fill(HyqCutBlockOptOptions, ...)`, omitting `"polish_true_cost"` (`0 | 1` in `include/hyq/cut.h:219`). Calling `CutBlockVQE(plan, H, theta0, polish_true_cost=False)` raises `ValueError: polish_true_cost must be an integer (bool rejected), got 'bool'`.
- **Required Fix:** Pass `("polish_true_cost",)` as `switches` in `CutBlockVQE.__init__`.

---

### `MEDIUM-03` — `_cut_opts` Silently Ignores `custom_pairs` When `model != "spm_custom"`

- **Location:** `py/hyq/cut.py:265-279`
- **Mechanism:** Calling `cut_eval_observable(plan, H, theta, backend, custom_pairs=[(0, 0)])` without `model="spm_custom"` (leaving `model="cpm"` default, or passing `model="spm_diag"` / `"spm_cross"`) populates `ncustom_pairs / custom_pair_i / custom_pair_j`, which C ignores whenever `o->model != HYQ_CUT_MODEL_SPM_CUSTOM` (`alg/src/cut.c:830, 1792`), silently evaluating all `T^2` `CPM` terms (`terms_evaluated == 4`) instead of the caller's custom pairs!
- **Required Fix:** In `_cut_opts`, raise `ValueError("custom_pairs requires model='spm_custom'")` when `custom_pairs is not None and o.model != HYQ_CUT_MODEL_SPM_CUSTOM` (and `ValueError("model='spm_custom' requires custom_pairs")` when `o.model == HYQ_CUT_MODEL_SPM_CUSTOM and custom_pairs is None`).

---

### `MEDIUM-04` — `ParallelMultiQpuBackend` Silently Accepts Invalid Integer `policy` Values and Falls Back to Round-Robin

- **Location:** `py/hyq/cut.py:220-228` (`_enum`), `py/hyq/cut.py:801, 826-832` (`ParallelMultiQpuBackend`)
- **Mechanism:** `_enum(name, v, table)` accepts any `int32` without checking `v in table.values()`. While C `hyq_cut_mux_backend_new` rejects `MuxBackend([ref], policy=999)` with `HyqError(HYQ_E_ARG)`, pure-Python `ParallelMultiQpuBackend([ref], policy=999)` (or `policy=-5`) never calls C, silently accepting the bogus integer and falling into the `else:` round-robin branch (`line 831`).
- **Required Fix:** Validate `v in table.values()` (allowing `0` only if `0` is explicitly documented as default, matching `alg/src/cut.c:1761`) inside `_enum` or `ParallelMultiQpuBackend.__init__`.

---

### `MEDIUM-05` — `hyq.draw(sub)` on `OwnedCircuit` Advertised in `py/hyq/cut.py:7` Docstring & `p027` §4.1 Raises `TypeError`

- **Location:** `py/hyq/cut.py:7`, `py/tests/test_cut.py:789-790` (and `py/hyq/draw.py:490`)
- **Mechanism:** `py/hyq/cut.py` line 7's quickstart example states:
  `sub = plan.subcircuit(1, 0, 3, "real")  # an OwnedCircuit: hyq.draw(sub), any Backend`
  matching `p027` §4.1 (`hyq.draw(sub, output="text" | "svg" | "mpl")`). Calling `hyq.draw(sub)` or `hyq.draw(sub, output="text" | "svg")` actually raises `TypeError: expected a CircuitSnapshot or NativeSnapshot, got OwnedCircuit` (`py/hyq/draw.py:491`). `py/tests/test_cut.py:789` masked this by calling `sub.draw("text")` while naming the check `"hyq.draw text / svg of plan.subcircuit"`.
- **Required Fix:** Either coerce `Circuit` / `OwnedCircuit` (`snap.to_circuit().snapshot()` / `snap.snapshot()`) inside `py/hyq/draw.py` (if permitted in `04_aufhebung` scope, making `hyq.draw(sub, output="text" | "svg" | "mpl")` work everywhere as `p027` §4.1 & `r027d` expect), or update `py/hyq/cut.py:7` to `sub.draw("text")` so module sample code does not crash.

---

### `NIT-01` — Tautological `) or True` Assertion in `py/tests/test_cut.py:889-890`

- **Location:** `py/tests/test_cut.py:889-890`
- **Detail:** `check(isinstance(raises(ValueError, cf.blocked_jw_from_fermion_tensors, [[0.0, 1j], [-1j, 0.0]], ...), (ValueError, TypeError)) or True, "complex input")` unconditionally passes because of `or True` (added after `raises(ValueError, ...)` returned `("wrong", TypeError(...))` on Python 3.9 where `complex.__float__` raises `TypeError`). Use `raises((ValueError, TypeError), ...)` without `or True`.

### `NIT-02` — Deterministic Handle Cleanup in `compile_forged_subcircuits`

- **Location:** `py/hyq/cut_ffsim.py:235, 245-248`
- **Detail:** When `compiler_or_hw` is a `Hardware`, `compile_forged_subcircuits` allocates a temporary `comp = Compiler(compiler_or_hw, **compile_opts)` and leaves it open until GC; if `compile_snapshot` raises mid-loop, already-created `OwnedCircuit` handles in `out` / `oc` also wait on GC. Wrap the loop in `try / except / finally` closing the owned temporary `comp` in `finally:` and closing `out` / `oc` on exception.

### `NIT-03` — `strike-report.md` Line Count & `ParallelMultiQpuBackend` Partial-Spend Prefix Order

- **Location:** `strike-report.md` §1 (`243` vs actual `263` lines for `py/hyq/cut_ffsim.py`) and `py/hyq/cut.py:913`
- **Detail:** `ParallelMultiQpuBackend._execute` formats `"%s after %d inner backend(s) completed; partial spend ..."` with the inner error `%s` first; if an inner Python exception exceeds ~420 bytes, `PythonQpuBackend`'s 512-byte `_err_buf` truncates the trailing `partial spend ...` telemetry. Putting `partial spend ...` before `inner error: ...` (matching C `mux_run` at `alg/src/cut.c:1716`) prevents truncation.

---

## 3. Explicit Rulings on Opus's `7` Disclosures (`strike-report.md` §4)

| # | Disclosure in `strike-report.md` §4 | Polemos Ruling | Verification Basis |
|---|---|---|---|
| **1** | **Meaning of `"C == Py bitwise"`:** Bitwise-exact for C `hyq_run` vs `run_python_loop` (`CutVQE`, `CutBlockVQE`, `ForgedVQE`) and pass-through routing layers (`MuxBackend`, `ParallelMultiQpuBackend`, `CircuitTap`, `forward_to`) on each host; `<= 1e-12` (`<= 1.9e-16` Track b, `<= 3.1e-13` Track a) against independent pure-Python summation mirrors; minor cross-compiler FMA/libm drift across 3 `HOMOTOPY` sweeps (`-0.452595220151` Apple clang vs `-0.453430362935` GCC 11.4). | **ACCEPTED** | Independently reproduced on both `Air` (Apple clang) and `laptop-01` (`gcc 11.4`). Different summation trees and compiler FMA contractions cannot be bitwise identical, whereas same-host `hyq_run == run_python_loop` and routing layers are verified bit-exact. |
| **2** | **`ffsim` `SingleFactorizedHamiltonian` PSD assumption:** `ffsim.multireference_state_prod` assumes a PSD 2-body tensor (`tol=1e-8`) and fails on indefinite 2-body tensors where `hyq` matches exact `ffsim.linear_operator`. | **ACCEPTED** | Independently reproduced in `/tmp/r027b_polemos/probe_r027b.py` Section 7 on an indefinite $N = 3$ tensor $G = L_1 \otimes L_1 - 1.7\, L_2 \otimes L_2$ (`ffsim 0.0.87` on Air & `0.0.80` on `laptop-01`): `\|E_hyq - E_linear_operator\| <= 1e-12` while `multireference_state_prod` diverged by `> 1e-2`. |
| **3** | **Hop-gate sign convention (`C phi = -2 * theta_ffsim`):** `ffsim`'s $\mathrm{NN}(\pi)\exp(\theta(a_p^\dagger a_q - \mathrm{h.c.}))$ maps to `CZ` + `PAULI_ROT` scales `(-1/2, +1/2)` on $\varphi = 2\theta$ (flipped for $p > q$), whereas C `EDDINS_CZ` uses `(+1/2, -1/2)`, so $\varphi_{\text{C}} = -2\theta_{\text{ffsim}}$. | **ACCEPTED** | Independently verified across all 12 directed pairs $(p, q)$ on $N = 4$ (adjacent & non-adjacent JW `Z_mid` strings) and 2/3-layer brick-wall circuits (`\|E_C(-2*theta) - E_adapter(2*theta)\| <= 1e-12`, `\|E_hyq - E_ffsim\| <= 2.1e-13`). |
| **4** | **`H3` XOR-offset & Heisenberg `U != V` refusal:** `xor_offset(A, B)` exposes constant $c = b_{n,A} \oplus b_{n,B}$ (else `None`); open-shell $U \neq V$ uses Schrödinger forging with `bitstrings_B` (`spin_symmetric=0`); Heisenberg refuses $U \neq V$ with `HYQ_E_ARG`. | **ACCEPTED ON MATH, FIX `MEDIUM-01`** | Verified `bitstrings_B` == prepended $X^c$ on $V$ to `<= 1e-12` when `xor_offset == c` and `HYQ_E_ARG` refusal in `HEISENBERG`; fix `xor_offset` length/`bool` checks and `occupations_to_bitstrings` Trap `#47` `int(p)` pre-coercion (`MEDIUM-01`). |
| **5** | **`ReadoutFix` noisy target (`ro_u = ro_d = 0`, same compiler layout):** `ReadoutFix(3)` on 5Q `ibmq_ourense` `SUPEROP_2N` (`20,000` shots: `0.2044 +- 0.0054`) targets the readout-free noisy channel (`0.2090`, `0.85 sigma`), not gate-noiseless SV (`0.1854`). | **ACCEPTED** | Scientifically exact: tensor-product confusion inversion removes measurement readout error only, leaving Markovian gate/idle channels intact. |
| **6** | **`USE_QISKIT_C=1` compiler fallback:** `compile_forged_subcircuits` builds `Compiler(hw)` (`HYQ_COMPILER_QISKIT_C`), routing to Qiskit C when linked with `USE_QISKIT_C=1` and to the deterministic built-in pass otherwise. | **ACCEPTED** | Matches `01_brief` Deliverable 2 verbatim (`4` `ibmq_ourense` snapshots + OpenQASM 3 export verified); apply `NIT-02` deterministic `comp.close()`. |
| **7** | **Duck-typed spin-sector inputs (no `qiskit_nature` import) & opaque-closure lane limit (§3):** Generic extra-field `NotImplementedError` avoids banned imports/identifiers; arbitrary user `PythonQpuBackend(fn)` closures are invisible to `_closure()`. | **PARTIAL (`7a` ACCEPTED; `7b` BLOCKED BY `B2`/`B3`)** | Refusing untranslated operator attributes (`final_rotation` etc.) with `NotImplementedError` is clean. However, `hyq.providers.CloudQpuAdapter` is `hyq`'s own class (not an opaque user closure!), and `ParallelMultiQpuBackend` fails on its SQLite `JobManifest` (`BLOCKER-03`) and misses its `.compiler` / `.transport.sim` / `.manifest` attributes (`BLOCKER-02`). |

---

## 4. Exact Reproduction Matrix & Commands

All scratch logs and probes reside strictly in `/tmp/r027b_polemos/` on both hosts (`0` untracked or modified repository files):

| Host / Environment | Command | Measured Result |
|---|---|---|
| **Air** (macOS arm64, Python `3.12.0`, no `ffsim`) | `PYTHONPATH=py python3 py/tests/test_cut.py` | `292 checks, 0 failures (1.97 s)` |
| **Air** (macOS arm64, Python `3.13.4`, `ffsim 0.0.87`) | `PYTHONPATH=py /private/tmp/claude-501/s/305095304063/scratchpad/ffvenv/bin/python py/tests/test_cut.py` | `303 checks, 0 failures (3.04 s)` |
| **Air** (Polemos probe, no `ffsim` / `ffsim 0.0.87`) | `HYQ_REPO=$PWD python3 /tmp/r027b_polemos/probe_r027b.py` (and `ffvenv`) | `258/0` & `259/0` capability probes pass; RSS `+256` / `+304 KiB`; **`12/12` defect reproducers confirmed** |
| **`laptop-01`** (Ubuntu 22.04, `gcc 11.4`, `RTX 3050 Ti`, Python `3.10.12`, no `ffsim`) | `HYQ_USE_GPU=1 PYTHONPATH=py /usr/bin/python3 py/tests/test_cut.py` | `292 checks, 0 failures (4.20 s)` |
| **`laptop-01`** (`RTX 3050 Ti`, `ffvenv` `ffsim 0.0.80`) | `HYQ_USE_GPU=1 PYTHONPATH=py ~/hyq_work/ffvenv/bin/python py/tests/test_cut.py` | `303 checks, 0 failures (6.85 s)` |
| **`laptop-01`** (Polemos probe + live `RTX 3050 Ti` CUDA parity, no `ffsim` / `ffsim 0.0.80`) | `HYQ_USE_GPU=1 HYQ_REPO=~/hyq_work/qiskit_scaluq_c ~/hyq_work/ffvenv/bin/python /tmp/r027b_polemos/probe_r027b.py` | `277/0` & `278/0` capability probes pass (incl. `GpuNoiselessSim` & `GpuNoisySim`); RSS `+60` / `+68 KiB`; **`12/12` defect reproducers confirmed** |
| **`laptop-01`** (GCC ASan `libhyq_asan.so` in `/tmp/r027b_polemos/`) | `LD_PRELOAD=$(gcc -print-file-name=libasan.so) HYQ_LIB=/tmp/r027b_polemos/libhyq_asan.so PYTHONPATH=py /usr/bin/python3 ...` | **`4/4` `AddressSanitizer: heap-buffer-overflow`** (`READ` at `cut.c:1891` & `forge.c:1060`; `WRITE` at `hyq_opt.c:100` & `cmaes_cobyla.c:471`) |
