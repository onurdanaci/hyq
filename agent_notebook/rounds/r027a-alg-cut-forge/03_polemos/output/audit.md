# r027a Polemos Audit Report — C99 Multi-Cut Circuit Cutting & Entanglement Forging (`include/hyq/cut.h`)

- **Round:** `r027a-alg-cut-forge` (`03_polemos`)
- **Strike Commit Audited:** `6e498d4` (`claude-opus-hitman`) against pre-strike baseline `73dbd4b`
- **Polemos Auditor:** `carbon` (fresh cold Gemini Carbon High)
- **Date:** 2026-12-28
- **Verdict:** **`FAIL` (`3 BLOCKER`, `3 MEDIUM`, `3 NIT`)** — **`include/hyq/cut.h` requires ZERO changes** (verbatim `p027` v2, `HYQ_ABI = 3` untouched, `22` exports, `7` zero-pad LP64 structs verified `-Wpadded -Werror` clean under C99 & C++17 on Air and `laptop-01`); all fixes are confined to `alg/src/cut.c`, `alg/src/forge.c`, and `alg/tests/test_cut.c`.

---

## 1. Executive Summary & Static / Sanitizer Baseline Verification

Independent cold inspection and dynamic adversarial C99 probing (`/tmp/r027a_polemos/{probe_r027a.c,repro_suspects.c}`) across **Air** (Apple clang 15 `-fsanitize=undefined` + Guard Malloc `libgmalloc.dylib`) and **`laptop-01`** (`odanaci@odanaci-creator-m16-a11ud`, GCC 11.4.0 `-fsanitize=address,undefined` + LeakSanitizer `detect_leaks=1`) confirmed that the core mathematical engines in `6e498d4` are high-craft C99:
- **Frozen ABI Integrity:** `git diff 73dbd4b..6e498d4 -- include/hyq/{core,device,opt,compile,sim,alg}.h py/hyq/_abi.py` is **0 lines** (`HYQ_ABI = 3` untouched).
- **Header Contract (`include/hyq/cut.h`):** Byte-for-byte identical to `p027` v2 §3.1 (`26,627` bytes, `22` C99 function exports, `7` LP64 structs of exact sizes `72 / 80 / 48 / 80 / 88 / 104 / 72 B` and all `67` field `offsetof`s verified in C). Compiles with **`0` padding warnings** under `clang -std=c99 -pedantic -Wall -Wextra -Wpadded -Werror`, `clang++ -std=c++17 -Wpadded -Werror`, and GCC 11.4 C99/C++17. `Makefile` `build/header_check.stamp` includes `include/hyq/cut.h`.
- **Workspace Firewalls:** `python3 _tools/check_boundaries.py` -> `pass`; `python3 -I _tools/links.py` -> `0 broken` (`1,919` files, `3,748` links); banned domain-word scan across all round files -> **`0` hits**.
- **Existing Test Suite (`alg/tests/test_cut.c`):** Independently recompiled in `/tmp/r027a_polemos/` and executed cleanly on **Air** (`UBSan` + Guard Malloc: **`859/859` passed, `0` errors**) and **`laptop-01`** (GCC 11.4 `ASan+UBSan+LSan`: **`859/859` passed, `0` errors, `0` leaks**).
- **Adversarial Probe Suite (`/tmp/r027a_polemos/probe_r027a.c`):** **`388/388` assertions** executed identically on Air (`UBSan` + Guard Malloc) and `laptop-01` (GCC 11.4 `ASan+UBSan+LSan`, `0` leaks), verifying all pinned Schmidt decompositions (`H5`), 0-Toffoli cut-local Hadamard lowering (`G2`), `CTRL_BOTH` cross-circuit matrix elements (`H6`/`G2'`), §5 workflow dedup counts (`20 / 26 / 16 / 156`), covariance-aware variance (`group_commuting = 0, 1`), §7 untested shot modes (`SCHRODINGER + ENTANGLING`, `SCHRODINGER + PRODUCT`, `HEISENBERG + copysamples`, `HYQ_PRIM_IMAG` diagonal refusal, `fold = 3`, `ReadoutFix + ZNE`), and simultaneous 3-class parameter routing — while exposing **`3 BLOCKER`** and **`3 MEDIUM`** defects in `alg/src/cut.c` and `alg/src/forge.c`.

---

## 2. BLOCKER Findings (`3`)

### `BLOCKER-01` — `MuxBackend` Shallow-Copies Borrowed `hyq_result` Pointers Across Sequential Inner `run()` Calls, Causing Silent Result Clobbering & ASan `heap-use-after-free`

- **Exact Locations:** `alg/src/cut.c:1610` (`mux_run`), `alg/src/cut.c:1487-1498` (`mux_t`), `alg/src/cut.c:1620-1635` (`hyq_cut_mux_backend_new`).
- **Root Cause:** In `mux_run` (`alg/src/cut.c:1592-1611`), `MuxBackend` iterates `for (b = 0; b < m->nb; ++b)`, calls `m->b[b]->run(m->b[b]->self, &sr, &r)`, and performs a **shallow struct assignment** `m->res[i] = r->results[k++]` (`line 1610`). Under `HYQ_ABI = 3` (`include/hyq/core.h:129-138`), `hyq_result.{mean, var, keys, counts, state}` are borrowed pointers into inner backend `b`'s internal scratch buffers (`sim->num_buf` / `sim->u64_buf`), valid only until the next `run()` invocation on that backend. Whenever two slots in `backends[]` alias the same backend (`{sim, sim}`) or wrap a shared underlying simulator (`{hyq_zne_new(sim, ...), sim}` or `{hyq_readout_fix_new(sim, ..., 4), hyq_readout_fix_new(sim, ..., 5)}`):
  1. **Silent Data Corruption (`HYQ_OK`):** Inner backend `b = 1`'s `run()` overwrites `sim->num_buf[0..]`, clobbering `b = 0`'s already-recorded `m->res[i].mean` pointers before `mux_run` returns.
  2. **Heap Use-After-Free (Crash / UB):** Whenever `b = 1`'s sub-request requires a larger scratch buffer than `b = 0`'s (`core/src/ref_sim.c:63` `realloc(s->num_buf, ...)`), `b = 0`'s `m->res[i].mean` becomes a dangling pointer into freed heap memory.
- **Minimal Reproducer & Live Measured Output:**
  - Passing `hyq_backend *same[2] = {b0, b0};` to `hyq_cut_mux_backend_new(same, 2, NULL, HYQ_CUT_MUX_BODY_ROUND_ROBIN)`:
    - Item 0 (`HYQ_Z` on `|0>`, true `<Z> = +1.0`) routes to slot 0; Item 1 (`HYQ_X` on `|0>`, true `<Z> = -1.0`) routes to slot 1:
      ```text
      hyq_cut_mux_backend_new({b0, b0}, 2) returned NON-NULL
      Aliased {b0, b0} run rc=0: item0 <Z> = -1.0 (expected +1.0!), item1 <Z> = -1.0 (expected -1.0)
      ```
    - Making Item 1 a 9-qubit `HYQ_EXACT_STATE` request (`1024` doubles > initial `256`-double `num_buf`) triggers immediate **AddressSanitizer `heap-use-after-free`** on `laptop-01` (GCC 11.4):
      ```text
      ==287670==ERROR: AddressSanitizer: heap-use-after-free on address 0x51d000002880
      READ of size 8 at 0x51d000002880 thread T0
          #0 in main /tmp/r027a_polemos/repro_suspects.c:270
      0x51d000002880 is located 0 bytes inside of 2048-byte region [0x51d000002880,0x51d000003080)
      freed by thread T0 here:
          #0 in __interceptor_realloc
          #1 in ensure_doubles core/src/ref_sim.c:63
          #2 in ref_run core/src/ref_sim.c:576
          #3 in mux_run alg/src/cut.c:1614
      ```
- **Required Fix (`04_aufhebung`):** Add growable `double *num_buf` and `uint64_t *u64_buf` scratch arenas to `mux_t` (freed in `mux_destroy`). Pre-size them for `req` before the `for (b = ...)` dispatch loop (or copy into per-backend staging prior to re-pointing), and deep-copy each valid (`r->results[k].status >= 0`, Trap `#20`) result's `mean` (`nobs`), `var` (`nobs` if non-`NULL`), `keys`/`counts` (`nkeys`), or `state` (`2ULL << circuit->nqubits`) immediately after `m->b[b]->run` returns and before `b + 1` executes.

---

### `BLOCKER-02` — Unchecked / Discarded Trap `#48` Bound-Angle Overflow (`scale * theta[param] -> +-Inf`) in `alg/src/forge.c` and `hyq_cut_block_vqe_new` Triggers Silent `|11...1>` Shot Collapse & `theta = [-inf, +inf]` Reports with `HYQ_OK`

- **Exact Locations:**
  1. `alg/src/forge.c:919-928` (`fg_thetas` in `hyq_forge_eval_energy`), `alg/src/forge.c:1037-1055` (`fv_next` in `hyq_forge_vqe_new`).
  2. `alg/src/cut.c:1952` (`bv_lower_theta`), `alg/src/cut.c:2102` (`bv_coef_fn`), `alg/src/cut.c:2165, 2178` (`bv_inner_jobs`), `alg/src/cut.c:2240, 2295, 2300, 2303, 2330` (`bv_next` / `bv_feed` in `hyq_cut_block_vqe_new`).
- **Root Cause:**
  1. In `alg/src/forge.c`, `fg_thetas` and `fv_next` check only `isfinite(theta[i])`, omitting Trap `#48`'s `isfinite(a->scale * theta[a->param] + a->shift)` check across `f->UA` and `f->UB` (contrast `alg/src/cut.c:838` `theta_ok`, which checks `op_angle` explicitly). When `UA` has `RY(2.0 * theta[0])` and `theta[0] = 9e307` under `shots_per_group > 0`, `2.0 * 9e307` overflows binary64 to `+INFINITY`, `cos/sin(0.5 * +Inf) = NaN` poisons `ref_sim`'s Z-basis CDF to `[NaN, ..., NaN, 1.0]`, 100% of shots collapse to `|11...1>` with `var = 0.0`, and both `hyq_forge_eval_energy` (`SCHRODINGER` and `HEISENBERG`) and `hyq_forge_vqe_new` return **`HYQ_OK` (`0`), `converged = 1`, `error = 0.0`** with fabricated energies.
  2. In `alg/src/cut.c`, `bv_lower_theta` (`line 1952`: `static void bv_lower_theta(bvqe_t *s) { hyq__gr_thu(&s->low, s->theta, s->thu); }`) and `bv_inner_jobs` (`lines 2165, 2178`) **discard the `int` return value (`HYQ_E_NUMERIC`) of `hyq__gr_thu`**, and `bv_feed` / `bv_next` never check `isfinite(s->theta[p])` after gradient updates `s->theta[p] -= s->b.inner_lr * g[p]`. On a `G8`-scaled Hamiltonian (`coeff = -1e308`) with valid `theta0 = {0.7, 0.7}` and **default `inner_lr = 0.30`** in shot mode (`shots_per_group = 200`), `s->theta` overflows to `[-inf, +inf]` on step 1, `bv_build` dispatches `thu = +-Inf` to `ref_sim` (collapsing shots to `|11>`), and `hyq_cut_block_vqe_new` completes with **`rc = HYQ_OK` (`0`), `converged = 1`, and `report.values[1..2] = [-inf, +inf]`**.
- **Minimal Reproducer & Live Measured Output (Air & `laptop-01`):**
  ```text
  forge_eval_energy (exact, 2*9e307): rc=-3 energy=0.000000
  forge_eval_energy (SCHRODINGER shots=1000, 2*9e307): rc=0 energy=-1.000000 var=0.000000
  forge_eval_energy (HEISENBERG shots=1000, 2*9e307): rc=0 energy=0.000000 var=0.000000
  forge_vqe_new (SCHRODINGER shots=1000, opt asks 9e307): rc=0 converged=1 E=-1.000000 err=0.000000
  cut_block_vqe_new (shots=200, ||H||=1e308, default lr=0.30): rc=0 converged=1 E=-7.400e+307 th=[-inf, inf]
  ```
- **Required Fix (`04_aufhebung`):**
  1. In `alg/src/forge.c`, validate `isfinite(op->a[r].scale * th[op->a[r].param] + op->a[r].shift)` across all ops/angles of `f->UA` and `f->UB` inside `fg_thetas` and `fv_next` (both candidate `pts` and `th_best`), returning / failing with `HYQ_E_NUMERIC` prior to building items.
  2. In `alg/src/cut.c`, check `isfinite(s->theta[p])` after every `PSR_GD`, `ROTOSOLVE`, compass, and `BJ_TIED` update; propagate `hyq__gr_thu(...) < 0` in `bv_lower_theta`, `bv_inner_jobs`, and `bv_tied_jobs`; and verify `isfinite(th[u])` across every `s->thbuf` row inside `bv_build` before issuing `s->req` (failing cleanly via `bv_fail(s, HYQ_E_NUMERIC, ...)`).

---

### `BLOCKER-03` — `hyq_cut_check_trace_psd` Shot-Mode Sensitivity Scaling (`wr = sp.min_eig * c`) Reports False PSD Violations (`is_psd == 0`) on `100%` of Multi-Cut `HYQ_CUT_MODEL_CPM` Runs

- **Exact Locations:** `alg/src/cut.c:1393-1404` (`hyq_cut_check_trace_psd`), `alg/src/cut.c:515-527` (`hyq__cu_psd_spectrum`).
- **Root Cause:** Under `HYQ_CUT_MODEL_CPM` ($\tilde{I} = [T] \times [T]$, $T \ge 2$), the pattern matrix $\tilde{A} = \mathbf{1}\mathbf{1}^\top$ has **rank 1** (`out->algebraic_psd == 1`), so $H = L^\dagger \tilde{A} L = (L^\dagger \mathbf{1})(L^\dagger \mathbf{1})^\dagger \succeq 0$ has $T - 1 \ge 1$ exact zero eigenvalues ($\tilde{A} L u_0 = 0$, so $d\lambda_0 / dG \equiv 0$ identically). Numerically, `hyq__cu_herm_eig` computes `lam[0]` on dense $T \times T$ $H$ with $\sim -10^{-16}$ IEEE-754 Jacobi roundoff (`sp.min_eig ~ -1.7e-16` at $T = 4$, `-3.6e-16` at $T = 8$). In shot mode (`alg/src/cut.c:1395-1403`), `hyq_cut_check_trace_psd` forms $x = L^{-\dagger} u_0$ ($\|x\| = O(1)$ on full-rank $G$, even though $\tilde{A} L u_0 = 0$!) and sets `wr[p] = sp.min_eig * c.re; wi[p] = sp.min_eig * c.im`. Because `sig = sqrt(ev_variance(&e)) = |sp.min_eig| * sigma_0`, **`|sp.min_eig|` cancels out of `sp.min_eig < -z * sig`**, turning `sp.min_eig < -z * sig` whenever `sp.min_eig < 0` into `z * sigma_0 < 1`! Consequently, for `shots_per_group = 4096`, `-1.7e-16` Jacobi roundoff on **`CPM`** is misclassified as a statistically significant variational-bound violation (**`is_psd = 0`**) on `100%` of multi-cut seeds while `out->algebraic_psd == 1`. The same defect hits any algebraically PSD principal-clique `SPM_CUSTOM` with $\ker(\tilde{A}) \neq \{0\}$ (e.g., `{(0,0)}`).
- **Minimal Reproducer & Live Measured Output (4Q `2+2` `HYQ_CX` cuts, `HYQ_CUT_MODEL_CPM`, `shots_per_group = 4096`, `32` seeds):**
  - Air (`clang 15`):
    ```text
    CPM k_cuts=1 (T=2, algebraic_psd=1, shots=4096, 32 seeds): is_psd={+1:19, 0(VIOLATED!):13, -1:0} min_eig=-4.279e-17
    CPM k_cuts=2 (T=4, algebraic_psd=1, shots=4096, 32 seeds): is_psd={+1:0, 0(VIOLATED!):32, -1:0} min_eig=-1.782e-16
    CPM k_cuts=3 (T=8, algebraic_psd=1, shots=4096, 32 seeds): is_psd={+1:0, 0(VIOLATED!):32, -1:0} min_eig=-3.593e-16
    ```
  - `laptop-01` (`gcc 11.4`):
    ```text
    CPM k_cuts=1 (T=2, algebraic_psd=1, shots=4096, 32 seeds): is_psd={+1:16, 0(VIOLATED!):10, -1:6} min_eig=-7.721e-17
    CPM k_cuts=2 (T=4, algebraic_psd=1, shots=4096, 32 seeds): is_psd={+1:0, 0(VIOLATED!):32, -1:0} min_eig=-1.664e-16
    CPM k_cuts=3 (T=8, algebraic_psd=1, shots=4096, 32 seeds): is_psd={+1:0, 0(VIOLATED!):32, -1:0} min_eig=-2.563e-16
    ```
- **Required Fix (`04_aufhebung`):**
  1. Floor the shot-mode noise threshold by the Jacobi relative machine-precision floor (`1e-12 * mx`, matching exact mode's `1e-12 * mx` tolerance at `alg/src/cut.c:1391-1392`), e.g. `sig = fmax(sig, 1e-12 * mx)` (and/or snap eigenvalues `fabs(lam[a]) <= 1e-13 * max(|lam[0]|, |lam[T-1]|)` in `hyq__cu_psd_spectrum`), so sub-`1e-12 * mx` Jacobi roundoff in $\ker(\tilde{A})$ can **never** satisfy `sp.min_eig < -z * sig` (`is_psd == 0`).
  2. In addition, compute the true left/right perturbation sensitivity directly without dividing and multiplying by $\lambda_{\min} = 0$: for $(L^\dagger \tilde{A} L) u_0 = \lambda_0 u_0$, the exact derivative of $u_0^\dagger (L^\dagger \tilde{A} L) u_0$ via $\tilde{A} G$ is $(\tilde{A} L u_0)^\dagger dG \, x$? Wait: note $(\tilde{A} L u_0) = L^{-\dagger}(L^\dagger \tilde{A} L u_0) = \lambda_0 x$ when $L$ is invertible, so on $\ker(\tilde{A})$ the true first-order sensitivity genuinely vanishes (`0.0`); applying the `1e-12 * mx` Jacobi numerical floor ensures `|sp.min_eig| <= z * sig` (`is_psd = -1`, on the PSD boundary $\lambda_{\min} = 0$) or, when `out->algebraic_psd == 1 && sp.gram_min > z * sigma_gram_min && rank(Atil) == T`, `is_psd = 1` (while preserving `G4.2`'s shot-noisy rank-deficient `SPM_DIAG` `is_psd == -1` gate at `alg/tests/test_cut.c:675`).

---

## 3. MEDIUM Findings (`3`)

### `MEDIUM-01` — `MuxBackend` Returns `HYQ_E_ARG` (`-1`) Instead of `HYQ_E_UNSUPPORTED` (`-2`) for Valid Items Exceeding All Inner Backends' `max_qubits_optional` Caps

- **Exact Location:** `alg/src/cut.c:1545` (`mux_route`).
- **Evidence:** When a valid 5-qubit circuit item is submitted to a `MuxBackend` with `max_qubits_optional = {2, 4, 4}`, `mux_route` correctly halts prior to dispatching any inner backend (`0` inner runs), but returns `HYQ_E_ARG` (`-1`) instead of `HYQ_E_UNSUPPORTED` (`-2`). Every native backend in `hyq` (`core/src/ref_sim.c:400` and `sim/src/hyq_sim.cpp`) returns `HYQ_E_UNSUPPORTED` when a valid circuit's width exceeds the backend's qubit capacity.
- **Required Fix (`04_aufhebung`):** Return `HYQ_E_UNSUPPORTED` when `pick == SIZE_MAX` at `alg/src/cut.c:1545`.

---

### `MEDIUM-02` — `mux_quote` Silently Saturates `UINT64_MAX` Cost Overflows to `HYQ_OK` and Cancels Negative Inner `quote()` `seconds`

- **Exact Locations:** `alg/src/cut.c:1559-1584` (`mux_quote`), `alg/src/cut.c:471-476` (`hyq__cu_cost_add`).
- **Evidence:**
  1. `include/hyq/cut.h:336` specifies: *"quote() returns the UINT64_MAX-overflow-checked sum of inner quotes on the exact run() split for atomic pre-flight HYQ_E_BUDGET enforcement"*. Instead of rejecting `UINT64_MAX` overflow (as `core/src/ref_sim.c:487` returns `HYQ_E_ARG` and `core/src/hyq_run.c:76, 146` rejects `> UINT64_MAX - acc`), `mux_quote` saturates via `hyq__cu_add64` and returns `HYQ_OK` with `qc.shots = UINT64_MAX`. Under `budget.max_shots = UINT64_MAX` (or direct `mux->quote`), `(UINT64_MAX - 10) + 100` passes pre-flight `quote()` and then fails mid-batch in `hyq_run.c:146` (`HYQ_E_BACKEND`) *after* inner backends already executed.
  2. `mux_quote` omits `!isfinite(c.seconds) || c.seconds < 0.0` per inner quote before summing `acc.seconds += c.seconds`. Measured output: inner quotes `seconds = -5.0`, `+12.0`, `+1.0` return **`rc = 0` (`HYQ_OK`), `qc.shots = 18446744073709551615`, `qc.seconds = 8.0`**, masking backend 0's illegal negative `seconds`.
- **Required Fix (`04_aufhebung`):** In `mux_quote`, reject `!isfinite(c.seconds) || c.seconds < 0.0` with `HYQ_E_BACKEND`, check `sr.items[i].shots > UINT64_MAX - c.shots` in the `quote == NULL` fallback with `HYQ_E_ARG` (matching `ref_sim.c:487`), and reject `c.circuits > UINT64_MAX - acc.circuits`, `c.shots > UINT64_MAX - acc.shots`, `c.two_qubit_gates > UINT64_MAX - acc.two_qubit_gates`, or `!isfinite(acc.seconds + c.seconds)` instead of saturating.

---

### `MEDIUM-03` — `hyq_forge_vqe_new` Freezes Step-0 `copysamples` Importance-Sampled Strata Across All VQE Steps (Trap `#8` Violation)

- **Exact Locations:** `alg/src/forge.c:663-677` (`fg_init`), `alg/src/forge.c:1013-1021` (`fv_build`), `alg/src/forge.c:1121` (`hyq_forge_vqe_new`).
- **Evidence:** Under `HYQ_FORGE_PICTURE_HEISENBERG` with `shots_per_group > 0 && copysamples >= 1` (`SM.6`), `fg_init` draws `ns[0..k-1]` and `f->omega[0..k-1]` once using a hardcoded step-0 stream (`/* SM.6 random importance draws, keyed (seed, step 0, stream tag, draw) */`). Because `hyq_forge_vqe_new` invokes `fg_init` once at construction and reuses `s->f` across every `fv_build`, the stratum draw is never re-seeded per optimizer iteration (`s->counter`), violating Trap `#8` and `p027` §3.3 (`(opts->seed, step_index, stream_tag, draw_index)`). Measured live on 2-sector `H = -100 I + 50 Z_0` (`k = 3`, `lam = [0.6, 0.6, sqrt(0.28)]`, true forged energy strictly in `[-114.0, -86.0]`, `shots_per_group = 64, copysamples = 64` -> `D = 1` draw): across all `13` SPSA request batches, `rq->items[0].circuit->id` remained pinned to `7524651149979943543` (stratum 1 alone; strata 0 and 2 received `0` shots for the entire VQE run), converging to bogus **`E_best = -146.88`** outside `[-114, -86]`.
- **Required Fix (`04_aufhebung`):** Pre-create circuits/msets for all active `lam_alloc[n] > 0` strata in `fg_init` when `copysamples >= 1`, and factor the `SM.6` binomial draw (`ns[]`, `omega[]`, per-state `shots`/`nit`/`item0`, `f->nitems`) into `fg_draw_copysamples(&s->f, step_counter)` keyed on `(o->seed, step_counter, 0x534d36ULL, d)`, called at `step_counter = 0` in `hyq_forge_eval_energy` and at `s->counter` on each `fv_build` in `hyq_forge_vqe_new`.

---

## 4. NIT Findings (`3`)

- **`NIT-01` (`alg/src/forge.c:690-693`, `include/hyq/cut.h:163, 177`):** In `HYQ_FORGE_PICTURE_SCHRODINGER`, setting `copysamples >= 1` is accepted with `HYQ_OK` and silently ignored (`s->shots = o->shots_per_group`, producing bit-identical cost and energy to `copysamples = 0`). `cut.h:163` scopes `copysamples` to `HEISENBERG` mode, whereas field comment `cut.h:177` says `0 => deterministic batch; >= 1 => SM.6 draws`. Either return `HYQ_E_UNSUPPORTED` when `picture == HYQ_FORGE_PICTURE_SCHRODINGER && copysamples > 0` or document in `py/hyq/cut.py` / Wiki Ch. 15 that `copysamples` applies only to `HEISENBERG` mode.
- **`NIT-02` (`include/hyq/cut.h:153`, `alg/src/cut.c:2169-2181, 2301-2305`):** `HYQ_CUT_INNER_OPT_COBYLA` is implemented as a batched `(2 * np + 1)`-point coordinate compass trust-region search (`rhobeg = inner_lr`, `rho *= 0.5` on non-improving steps) rather than Powell's simplex `hyq_cobyla_new` (see §5 Disclosure 2 ruling below). Document this explicitly in `py/hyq/cut.py` and Wiki Ch. 15.
- **`NIT-03` (`alg/tests/test_cut.c`, `strike-report.md` §7):** Add unit tests in `alg/tests/test_cut.c` for the paths disclosed as untested in `strike-report.md` §7 (`hyq_cut_plan_subcircuit_new` `HYQ_PRIM_IMAG` refusal on `a == b`, shot-mode unbiasedness & variance for `SCHRODINGER + ENTANGLING`, `SCHRODINGER + PRODUCT`, `HEISENBERG + copysamples`, `cut` with `group_commuting = 0`, and `fold = 3`) alongside regression tests for `BLOCKER-01`..`03` and `MEDIUM-01`..`03`.

---

## 5. Explicit Adjudication of Strike Agent's 4 Disclosures (`strike-report.md` §§3–4)

| # | Strike Disclosure | Polemos Independent Probe & Ruling |
|---|---|---|
| **1** | **`G5` `SIGN` fixed-point bias vs convergence lag (`strike-report.md` §3):** Opus reported that on the 8Q `K=4, k_cuts=3` `H = -Z^{\otimes 8}` plateau benchmark, `SIGN` scores `-0.91610` at 10 sweeps (`gap = 0.0839 >= 0.03`) but reaches `-1.000000` at 40 sweeps, and declined to claim asymptotic fixed-point bias $\phi^* \notin \Theta^*$ on that circuit. | **VALIDATED & COMMENDED (`0` defect; exemplary `_shared/honesty-rules.md` compliance).** Our independent probe ran `SIGN` and `HOMOTOPY` at `10`, `50`, and `200` sweeps on both Air and `laptop-01`: on `G5`'s single-Pauli `H = -Z^{\otimes 8}` with equal-weight Clifford `CZ` cuts ($|\gamma_0| = |\gamma_1| = 1/\sqrt{2}$), `SIGN` gives `-0.916095874` / `-0.916094069` at `10` sweeps and **`-1.000000000`** at `50` and `200` sweeps because $\Theta^*$ is also stationary for `SIGN` when a single Pauli term has symmetric branch magnitudes. Conversely, our multi-term fractional-cut probe (`4Q`, `2+2`, cut `RZZ(0.9)` with $\cos 0.45 \neq \sin 0.45$ on $H = -Z^{\otimes 4} - 0.45 X^{\otimes 4} - 0.35 Z_1 Z_2$, `lr = 0.1`) verified Murris Ch. 4's genuine asymptotic fixed-point bias: at `10 / 50 / 200` sweeps `SIGN` stalls permanently at **`-1.407554 -> -1.412308 -> -1.412308`** (`+0.0366` permanent bias above `SUB = -1.450000` and `HOMOTOPY = -1.448932`). Both `SIGN` and `HOMOTOPY` in `alg/src/cut.c` are mathematically exact. |
| **2** | **`HYQ_CUT_INNER_OPT_COBYLA` = compass trust-region search (`strike-report.md` §4 D2):** Uses batched `theta_p +- rho` coordinate TR steps instead of `hyq_cobyla_new`. | **RULED `NIT-02` (Acceptable Design Choice, NOT `MEDIUM`).** `include/hyq/cut.h:153` defines the contract as *"Derivative-free trust-region steps on cached block surrogate"*. Powell's `hyq_cobyla_new` requires `np + 1` sequential evaluations merely to construct its initial linear simplex—taking **zero** trust-region steps within default `inner_steps = 6` whenever a block has `np >= 6` parameters—and cannot batch `2 * np + 1` probes into one parallel `hyq_request` per inner step. |
| **3** | **Controlled-`RZZ` costs `2` multi-qubit rotations in `G2'` (`strike-report.md` §4 D3):** `p027` G2' grouped `RZZ` with `S`/`SDG` (`1`), whereas `primitives.h` emits `2`. | **VALIDATED (Blueprint Typo Confirmed Against Frozen `alg/src/primitives.c:150-153, 162-165, 179`).** Controlled `S`/`SDG` lowers to `1` `RZZ` + two 1Q `RZ`s, whereas controlled `RZZ` lowers via `e_cpauli_rot` to **two** multi-qubit Pauli rotations (`Z_0 Z_1(+a/2)` and `Z_c Z_0 Z_1(-a/2)`). `alg/tests/test_cut.c` (`test_g2p`) verifies exact `hyq_prim_controlled_new` 2Q counts. |
| **4** | **Private `alg/src/cut_internal.h` (`87` lines) outside brief's listed writable files (`strike-report.md` §1 / §4 D1).** | **VALIDATED & ACCEPTED (`0` ABI / Firewall Impact).** Matches the established `alg/src/{ex,adaptive,grad}_internal.h` convention, is not installed under `include/hyq/`, prefixes all helpers `hyq__cu_*`, `#include`s only `"hyq/cut.h"`, `<stddef.h>`, `<stdint.h>`, and passes `python3 _tools/check_boundaries.py`. |

---

## 6. Independent Adversarial Probe Matrix (`Air` + `laptop-01`)

All commands below were compiled and run strictly inside `/tmp/r027a_polemos/` without modifying any repository file:
- **Air (Apple clang 15 + `UBSan` + Guard Malloc):**
  `DYLD_INSERT_LIBRARIES=/usr/lib/libgmalloc.dylib /tmp/r027a_polemos/test_cut_ubsan` -> **`859/859` passed**
  `DYLD_INSERT_LIBRARIES=/usr/lib/libgmalloc.dylib /tmp/r027a_polemos/probe_r027a_ubsan` -> **`388/388` assertions matched**
- **`laptop-01` (Ubuntu 22.04, GCC 11.4.0 + `ASan + UBSan + LSan` `ASAN_OPTIONS=detect_leaks=1:abort_on_error=1`):**
  `ASAN_OPTIONS=detect_leaks=1:abort_on_error=1 /tmp/r027a_polemos/test_cut_asan` -> **`859/859` passed, `0` leaks**
  `ASAN_OPTIONS=detect_leaks=1:abort_on_error=1 /tmp/r027a_polemos/probe_r027a_asan` -> **`388/388` assertions matched, `0` leaks**

| Attack Domain | What Was Probed Independently | Result |
|---|---|---|
| **ABI & Struct Hygiene (`P1`)** | `HYQ_ABI == 3` (`0` diff on frozen headers & `_abi.py`), `22` exports, `7` LP64 struct sizes (`72/80/48/80/88/104/72 B`), all `67` field `offsetof`s, `-Wpadded -Werror` C99 & C++17, `Makefile` `header_check.stamp` | **PASS** |
| **`MuxBackend` (`H1`, `H2`, `P2`)** | Contiguous `(circuit, theta, fold)` body-group routing (`ROUND_ROBIN` & `TIGHTEST_FIT` + RR ties), atomic summed `quote()` `HYQ_E_BUDGET` (`0` inner runs), mid-batch failure partial-spend `error()`, runtime `cost.seconds = NaN / -0.5` rejection | **PASS** |
| **`MuxBackend` Adversarial (`P2`)** | Aliased `{b0, b0}` & shared-inner `{ZNE(b0), b0}` clobbering / `realloc` UAF; over-width item return code; `mux_quote` `UINT64_MAX` overflow & negative `seconds` cancellation | **`FAIL` (`BLOCKER-01`, `MEDIUM-01`, `MEDIUM-02`)** |
| **Forging Contracts (`H3`, `H7`, `H8`, `P3`)** | `bitstrings_B` / `circuit_B` / `theta_B` with `spin_symmetric == 1` or `HEISENBERG` -> `HYQ_E_ARG`; duplicate `b_n == b_m` in `A` or `B` -> `HYQ_E_ARG`; `b_n >= 2^N`, `N = 32`, `k = 0, 65` -> `HYQ_E_ARG`; `SM.3` `ENTANGLING` & `4^d` `PRODUCT` parity (`<= 6.7e-16`); `d > max_product_hamming` -> `HYQ_E_BUDGET`; `HYQ_FORGE_FLAG_NOISY_JACOBI_BIAS`; `H7` extreme skew `lambda = (1, 1e-6, 1e-6)` & `(1, 0, 1e-9)` at `shots = 10` (`0` zero-shot items); §7 shot unbiasedness across `SCHRODINGER+ENT`, `SCHRODINGER+PRODUCT`, `HEISENBERG+copysamples=5` | **PASS** |
| **Forging Adversarial (`P3`)** | Trap `#48` `RY(2.0 * 9e307)` under `shots > 0` in `hyq_forge_eval_energy` & `hyq_forge_vqe_new`; Trap `#8` frozen step-0 `copysamples` stratum in `hyq_forge_vqe_new`; `SCHRODINGER` `copysamples > 0` silent no-op | **`FAIL` (`BLOCKER-02`, `MEDIUM-03`, `NIT-01`)** |
| **Multi-Cut & `H5`/`H6` (`P4`, `P6`)** | Pinned `HYQ_CX(0,1)` branch-0 counterexamples (`-2.000000000000001` on `(Z+I)⊗(Z+I)`, `-1.118033988749895` / `-2.236067977499791` on `{(0,0),(0,1),(1,0)}`); `0` Toffolis across all `6` cuttable gates (`CZ, CX, RZZ, ECR, SWAP, 3-block PAULI_ROT`); §7 `HYQ_PRIM_IMAG` refusal on `a == b`; exact §5 dedup counts (`20 / 26 / 16 / 156`); `40`-`SWAP` `UINT64_MAX` saturation -> `HYQ_E_BUDGET`; covariance-aware `variance` (`group_commuting = 0, 1`, reported/empirical `0.96..1.14`); `fold = 3` 2Q billing; `ReadoutFix(3) + ZNE(1,3)` composition; `H6` `CTRL_BOTH` cross-circuit matrix elements incl. `O == NULL` overlap (`<= 1.4e-16`); `auto_partition` Stirling `S(14,3) = 788,970` (`HYQ_OK`) vs `S(15,3) = 2,375,101` (`HYQ_E_UNSUPPORTED`) | **PASS** |
| **`H4` PSD Detector (`104 B`, `P4`)** | Exact-mode relative `-1e-13 * gram_max_eigval` indefinite-Gram rejection (`HYQ_E_NUMERIC`) & `1e-200 .. 1e200` scale invariance; shot-mode rank-1 `SPM_DIAG` `is_psd == -1` & `gram_clipped` | **PASS** |
| **`H4` PSD Shot-Mode `CPM` (`P4`)** | `hyq_cut_check_trace_psd` with `HYQ_CUT_MODEL_CPM` ($k_{\text{cuts}} = 1, 2, 3 \implies T = 2, 4, 8$) and `shots_per_group = 4096` across `32` seeds | **`FAIL` (`BLOCKER-03`: `32/32` false `is_psd == 0` on $k_{\text{cuts}} \ge 2$)** |
| **3-Class Block VQE & Hygiene (`P5`, `P6`)** | Simultaneous 3-class QAOA-like circuit (`tied` `gamma` + `coeff-only` `phi` + `block-exclusive` `RX(2*beta)`): `0` extra quantum items (`380 == 380` at 2 sweeps), `<= 1e-12` statevector parity, cache invalidation; `-0.0` subcircuit hash canonicalization; hostile `abi`, `var == NULL`, `var < 0`, `seconds = +Inf`, malformed `HYQ_COUNTS`; sticky errors & `100x` create/fail/destroy leak loops (`0` leaks) | **PASS** |
| **Block VQE Trap `#48` (`P5`)** | `hyq_cut_block_vqe_new` on `||H|| = 1e308` with `theta0 = {0.7, 0.7}`, default `inner_lr = 0.30`, `shots_per_group = 200` | **`FAIL` (`BLOCKER-02`: `rc = HYQ_OK`, `theta = [-inf, +inf]`)** |

---

## RE-AUDIT #1 (619c345)

- **Strike v2 Commit Audited:** `619c345` (`claude-opus-hitman`) answering Polemos audit `32befa7` (diff range `6e498d4..619c345`)
- **Polemos Re-Auditor:** `carbon` (fresh cold Gemini Carbon High)
- **Date:** 2026-12-28
- **Verdict:** **`PASS` (`0 BLOCKER`, `0 MEDIUM`, `1 NIT`)** — All `9/9` prior findings (`BLOCKER-01`..`03`, `MEDIUM-01`..`03`, `NIT-01`..`03`) are **CLOSED** and independently verified under adversarial C99 probing on both **Air** (`UBSan` + Guard Malloc) and **`laptop-01`** (GCC 11.4.0 `ASan + UBSan + LSan`, `0` leaks).

### 1. Frozen ABI, Header Contract, & Static Hygiene Verification

- **Zero Header Drift:** `git diff 6e498d4..619c345 -- include/hyq/cut.h include/hyq/{core,device,opt,compile,sim,alg}.h py/hyq/_abi.py` is **`0` lines** (and `git diff 73dbd4b..619c345` on all frozen `HYQ_ABI = 3` headers + `py/hyq/_abi.py` is **`0` lines**).
- **Exact Source Checksums & Line Counts (`619c345`, verified identical across Air and `laptop-01`):**
  - `include/hyq/cut.h`: `344` lines (`SHA256: 26f08fcb...`)
  - `alg/src/cut.c`: `2,714` lines (`SHA256: e5f12205...`)
  - `alg/src/cut_internal.h`: `88` lines (`SHA256: 895ebd85...`, adds `hyq__cu_angles_ok`)
  - `alg/src/forge.c`: `1,170` lines (`SHA256: 0b4cbe14...`)
  - `alg/tests/test_cut.c`: `1,912` lines (`SHA256: 81096e63...`, `859 + 28 = 887` assertions)
- **Padding, Symbol Export, & Zero-Mutable-Global Audit:**
  - `include/hyq/cut.h` compiles with **`0` padding warnings** under `-std=c99 -pedantic -Wall -Wextra -Wpadded -Werror` and `-std=c++17 -pedantic -Wall -Wextra -Wpadded -Werror` on both Apple clang 15 (Air) and GCC 11.4.0 (`laptop-01`).
  - `nm` on `cut.o` + `forge.o` (Air & `laptop-01`) confirms exact **`22`** public `hyq_cut_*` / `hyq_forge_*` function exports, **`0`** unprefixed non-`hyq__cu_*` globals, and **`0`** mutable static/global data symbols (`mux_empty_d` and `mux_empty_u` at `alg/src/cut.c:1523-1524` reside in read-only `const` storage).
- **Workspace Firewalls:** `python3 _tools/check_boundaries.py` -> `pass`; `python3 -I _tools/links.py` -> `0 broken`; case-insensitive banned domain-word scan across all `r027a` code, tests, strike report, and audit artifacts -> **`0` hits**.

### 2. Sanitizer Re-Verification & Fresh Adversarial Probe Execution (`/tmp/r027a_reaudit/`)

All scratch builds and probes were compiled and executed strictly inside `/tmp/r027a_reaudit/` without modifying any repository source or build file:

- **Air (Apple clang 15 `-std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=undefined -fno-sanitize-recover=all` + Guard Malloc `libgmalloc.dylib`):**
  - `UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 DYLD_INSERT_LIBRARIES=/usr/lib/libgmalloc.dylib /tmp/r027a_reaudit/test_cut_ubsan` -> **`887/887` passed, `0` errors**
  - `UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 DYLD_INSERT_LIBRARIES=/usr/lib/libgmalloc.dylib /tmp/r027a_reaudit/probe_reaudit_ubsan` -> **`309/309` passed, `0` errors**
- **`laptop-01` (Ubuntu 22.04, GCC 11.4.0 `-std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all` + LeakSanitizer):**
  - `ASAN_OPTIONS=detect_leaks=1:abort_on_error=1:halt_on_error=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 /tmp/r027a_reaudit/test_cut_asan` -> **`887/887` passed, `0` errors, `0` leaks**
  - `ASAN_OPTIONS=detect_leaks=1:abort_on_error=1:halt_on_error=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 /tmp/r027a_reaudit/probe_reaudit_asan` -> **`309/309` passed, `0` errors, `0` leaks**

### 3. Closure Matrix for All 9 Prior Findings (`32befa7` -> `619c345`)

| ID | Prior Severity | Code Fix Verified in `619c345` | Independent Re-Audit Adversarial Verification (`probe_reaudit.c`, `309/309` Air + `laptop-01`) | Status |
|---|---|---|---|---|
| **`BLOCKER-01`** | `BLOCKER` | `alg/src/cut.c:1515-1586, 1710-1755`: `mux_t` owns growable `dbuf` / `ubuf` arenas and `off[cap * 5]` offset table; `mux_keep` deep-copies every valid (`status >= 0`, Trap `#20`) result immediately after each inner `run()` and `mux_point` resolves pointers only after all inner runs complete. | Verified `{sim, sim, sim}` mixed batch (`HYQ_AVERAGES` shot `mean`+`var`, `HYQ_COUNTS`, `9Q` `HYQ_EXACT_STATE` forcing shared `sim->num_buf` `realloc`, exact `HYQ_AVERAGES`, and `nobs = 0`), `{ZNE(sim), sim}`, `{ReadoutFix(4, sim), ReadoutFix(5, sim)}` (bit-identical to isolated sims), `nitems = 0` before/after growth, grow/shrink cycles, mid-batch slot failure + clean subsequent-run recovery, Trap `#20` failed-item pointer clearing, `nkeys > 0` with `keys == NULL` NULL-guard, and `45Q` `HYQ_EXACT_STATE` `HYQ_E_MEMORY` cap (`0` UAF, `0` clobbering, `0` leaks). | **CLOSED** |
| **`BLOCKER-02`** | `BLOCKER` | `alg/src/cut.c:664-673` (`hyq__cu_angles_ok`), `alg/src/forge.c:898-908, 1007-1064` (`fg_thetas`, `fv_build`, `fv_next`), `alg/src/cut.c:2056, 2065-2069, 2260-2269, 2338, 2355, 2402` (sticky `bvqe_t.nonfinite` checked before any request or `BV_DONE`, `bv_coef_fn` overflow guard). | Verified `HYQ_E_NUMERIC` across `RY(2 * 9e307)`, `RY(9e307 + 9e307)` shift overflow, asymmetric `UB`-only overflow, and `NaN`/`+-Inf` in all `6` `hyq_forge_eval_energy` modes, `FV_FINAL` / `CV_FINAL` `best()`-only overflow in `hyq_forge_vqe_new` & `hyq_cut_vqe_new`, `hyq_cut_eval_matrix_element`, all `3 x 3` `(surrogate x inner_opt)` combinations of `hyq_cut_block_vqe_new` on `||H|| = 1e308` (`shots = 0, 200`), 3-class (`block + coeff + tied`) `||H|| = 1e308`, compass `theta0 = 1e308 + rho = 1e308` on `RY(0.01 * theta)`, tiny-scale `RZZ(1e-308 * phi)` (`4*pi/smin = +Inf`), and sticky `HYQ_E_NUMERIC` on subsequent `next()`/`report()`. | **CLOSED** |
| **`BLOCKER-03`** | `BLOCKER` | `alg/src/cut.c:1400-1404`: first-order eigenvalue perturbation sensitivity $d\lambda = \lambda \sum_{i,j}\overline{x_i}x_j\,dG_{ij}$ verified exact; `sig` floored by `1e-12 * mx` so sub-`1e-12` Jacobi roundoff on $\ker(\tilde{A})$ reads as PSD boundary (`-1`), never `0`. | Re-ran `32`-seed multi-cut `CPM` suite ($k_{\text{cuts}} = 1, 2, 3$, `shots = 4096`) + `16`-seed rank-1 `SPM_CUSTOM {(0,0)}`: **`0` false `is_psd == 0` reports** on both Air and `laptop-01`. Confirmed genuine violations (`G4.1` `SPM_CROSS` $\lambda_{\min} = -0.5$ and `G4.2` 3-pair $\lambda_{\min} \approx -0.309$) still report `is_psd == 0` on `16/16` shot seeds, borderline `3Q` violation reports `is_psd == -1` at `16` shots and transitions to `is_psd == 0` at `65536` shots, and full-rank `SPM_DIAG` reports `is_psd == +1` at `65536` shots. | **CLOSED** |
| **`MEDIUM-01`** | `MEDIUM` | `alg/src/cut.c:1651`: `mux_route` returns `HYQ_E_UNSUPPORTED` (`-2`) when `pick == SIZE_MAX`. | Verified over-width body (`5Q > max 4Q`) and over-width tail (`2Q` body + `5Q` tail `> max 4Q`) both return `HYQ_E_UNSUPPORTED` from `quote()` and `run()` with **`0` inner dispatches**. | **CLOSED** |
| **`MEDIUM-02`** | `MEDIUM` | `alg/src/cut.c:1590-1596, 1684-1695, 1731-1734`: `mux_cost_add` rejects `UINT64_MAX` overflow in `circuits`/`shots`/`two_qubit_gates` and `seconds` overflow; `mux_quote` rejects `!isfinite(c.seconds) || c.seconds < 0.0` (`HYQ_E_BACKEND`) and no-quote fallback shot overflow (`HYQ_E_ARG`); `mux_run` rejects runtime cost overflow (`HYQ_E_BACKEND`). | Verified `UINT64_MAX` overflow rejection across `circuits`, `shots` (quoted & fallback), `two_qubit_gates`, and runtime `mux_run` spend, plus `-5 + 12 + 1` negative `seconds` masking rejection, `+-Inf` / `NaN` rejection, and `DBL_MAX + DBL_MAX` overflow rejection. | **CLOSED** |
| **`MEDIUM-03`** | `MEDIUM` | `alg/src/forge.c:572-609, 698-722, 774, 1007-1022`: pre-builds circuits/msets for all strata; `fg_draw(f, step)` re-draws `SM.6` strata per request (`step = 0` for single eval, `s->counter + 1` per VQE batch) keyed on `(seed, step, 0x534d36, d)` and dynamically resizes item buffers while preserving `H7` (`0` zero-shot items). | Verified per-step dynamic `req->nitems` resizing (`4` vs `8` items across 1-stratum and 2-stratum `D = 2` draws), bit-identical streams & reports across identical seeds, distinct streams across distinct seeds (Trap `#8`), and physically consistent converged energy inside `[-122, -78]` on the `H = -100 I + 50 Z_0` reproducer (eliminating the prior `-146.88` single-stratum artifact). | **CLOSED** |
| **`NIT-01`** | `NIT` | `alg/src/forge.c:620`: `fg_init` returns `HYQ_E_UNSUPPORTED` when `picture == HYQ_FORGE_PICTURE_SCHRODINGER && copysamples > 0`. | Verified `hyq_forge_eval_energy` returns `HYQ_E_UNSUPPORTED` and `hyq_forge_vqe_new` returns `NULL`. | **CLOSED** |
| **`NIT-02`** | `NIT` | Documented in `strike-report.md` §4 D2 and `py/hyq/cut.py:537` (`CutBlockVQE` docstring: `inner_opt "cobyla" is a derivative-free compass trust-region search, not Powell's COBYLA`). | Verified directly in `py/hyq/cut.py:537` and `strike-report.md`. | **CLOSED** |
| **`NIT-03`** | `NIT` | `alg/tests/test_cut.c:1825-1887` (`test_audit_gaps`) adds `28` total re-strike checks covering `HYQ_PRIM_IMAG` equal-branch refusal, `group_commuting = 0` vs `1`, `fold = 3` value & `3x` 2Q billing, and `40`-seed shot unbiasedness across `SCHRODINGER+ENT`, `SCHRODINGER+PRODUCT`, and `HEISENBERG+copysamples`. | Executed live in `test_cut` (`887/887` on Air `UBSan`+GuardMalloc and `laptop-01` GCC `ASan+UBSan+LSan`). | **CLOSED** |

### 4. Adjudication of Strike v2 Disclosures & Residual Findings (`0 BLOCKER`, `0 MEDIUM`, `1 NIT`)

- **Strike v2 Disclosures (`strike-report.md` §8):** All 4 disclosures (`HYQ_E_UNSUPPORTED` on `SCHRODINGER + copysamples > 0` and over-width mux items; shot-mode `is_psd = -1` boundary classification on structural $\ker(\tilde{A})$ zeros while genuine violations still report `0`; bit-identical step-0 RNG key preserving single-eval reproducibility; legality of huge-but-finite `theta` whose bound angles remain finite per Trap `#48`) are **VALIDATED** and match `include/hyq/cut.h` contracts.
- **`NIT-R01` (`alg/src/cut.c:1563-1567`, defensive mock-backend shift guard in `mux_keep`):** In the `HYQ_EXACT_STATE` branch of `mux_keep`, `const int32_t n = it->circuit->nqubits; if (r->state) { if (n > 40) return HYQ_E_MEMORY; o[4] = mux_push_d(m, r->state, (size_t)2 << n, &rc); }` guards `n > 40` against left-shift overflow, without an explicit `n < 1` check. No valid `HYQ_ABI = 3` circuit or native backend (`ref_sim`, `hyq_sim`, `zne`, `readout_fix`, `hyq_owned_circuit_new`) can ever trigger `n < 1` with `r->state != NULL` (all reject `nqubits < 1` with `HYQ_E_ARG`), so this is strictly a cosmetic defensive nit for malformed raw negative-`nqubits` structs paired with a non-validating custom mock backend.
