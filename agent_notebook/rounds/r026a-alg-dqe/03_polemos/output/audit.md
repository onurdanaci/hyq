# r026a Polemos Audit Report — Dissipative Quantum Eigensolver (`include/hyq/dqe.h`, `alg/src/dqe.c`)

- **Round / Stage:** `r026a-alg-dqe` / `03_polemos`
- **Initial Audited Strike Commit (`5461261`):** `00aabc363086a2ee552524f8e569294cbef58d01` (`claude-opus`) — `fail: 0 BLOCKER, 2 MEDIUM, 3 NIT`
- **Re-Audited Strike Commit (Re-Audit #1):** `3585081` (`claude-opus` re-strike 1 answering `5461261`)
- **Cross-Vendor Polemos Auditor:** Gemini Carbon (High), cold independent inspection + fresh dynamic C99 adversarial probes in `/tmp/r026a_polemos/` (Audit #1) and `/tmp/r026a_reaudit/` (Re-Audit #1)
- **Current Verdict (Re-Audit #1 on `3585081`):** **`pass` (`0 BLOCKER, 0 MEDIUM, 0 NIT`)** — all `5/5` findings (`MEDIUM-01`, `MEDIUM-02`, `NIT-01`, `NIT-02`, `NIT-03`) resolved and independently verified across `Air` and `laptop-01` (see `## RE-AUDIT #1 (3585081)` below; initial audit record preserved verbatim in §1–§5).
- **ABI Impact:** **Zero.** `include/hyq/dqe.h` (`154` lines) is byte-identical to `dqe_blueprint.md` §4.1 (`0` diff lines across `00aabc3..3585081`, `128 B` & `88 B` LP64 layouts verified across `39/39` `sizeof`/`offsetof` assertions) and frozen `HYQ_ABI = 3` headers (`core.h`, `device.h`, `opt.h`, `compile.h`, `sim.h`, `alg.h`, `py/hyq/_abi.py`) have `0` diff lines.

---

## 1. Executive Summary & Gate Verification

Opus's `r026a` strike (`alg/src/dqe.c`, `915` lines; `alg/tests/test_dqe.c`, `1,058` lines; `include/hyq/dqe.h`, `154` lines) is mathematically sound on its core Stinespring unrolled-bath algorithms, memory-safe under every tested sanitizer, and scrupulously honest in disclosing where the blueprint's automatic defaults miss `G2`/`G3` without tuned options:

1. **Frozen `HYQ_ABI = 3` & Header Layout (`PASS`):**
   - `git diff 9ab5c3b..00aabc3 -- include/hyq/{core,device,opt,compile,sim,alg}.h py/hyq/_abi.py` is **0 lines**.
   - `diff -u` of `dqe_blueprint.md` lines `433–586` (§4.1) against `include/hyq/dqe.h` is **0 lines**.
   - `clang -std=c99 -pedantic -Wall -Wextra -Werror -fsyntax-only` and `clang++ -std=c++17 -pedantic -Wall -Wextra -Werror -x c++-header -fsyntax-only` both pass cleanly on `include/hyq/dqe.h`.
   - Independent C99 probe `/tmp/r026a_polemos/layout_probe.c` verified `HYQ_ABI == 3`, `sizeof(hyq_dqe_lindblad_options) == 128`, `sizeof(hyq_dqe_local_options) == 88`, and all `39/39` exact field `offsetof` values on both `Air` (`arm64` Apple clang) and `laptop-01` (`x86_64` Ubuntu GCC 11.4).
2. **Boundary, Link & Domain Firewalls (`PASS`):**
   - `python3 -B _tools/check_boundaries.py`: `pass` (`include/hyq/dqe.h` includes only `"core.h"` and `"primitives.h"`; zero prohibited domain nouns).
   - `python3 -I _tools/links.py`: `1789 files, 3472 links and inputs checked, 0 broken`.
3. **Independent Re-Execution of Strike Suite & Fresh Adversarial Suite (`PASS` on memory/UB):**
   - Opus's `alg/tests/test_dqe.c` recompiled out-of-tree into `/tmp/r026a_polemos/test_dqe_bin`: **`146 passed, 0 failed`** under Apple clang `-fsanitize=undefined` + Guard Malloc (`libgmalloc.dylib`, `MALLOC_PROTECT_BEFORE=1`) on `Air`, and **`146 passed, 0 failed`** under GCC 11.4 `-fsanitize=address,undefined` (`ASAN_OPTIONS=detect_leaks=1`) on `laptop-01` (`0` leaks).
   - Fresh `3,376`-assertion adversarial probe `/tmp/r026a_polemos/probe_r026a.c` passed all memory/UB sanitizers (`0` UBSan, `0` Guard Malloc, `0` ASan/LSan faults across `Air` and `laptop-01`), confirmed exact $O(m_G^{-2})$ Strang and $O(m_G^{-1})$ first-order convergence on multi-term non-commuting + identity couplings, confirmed ASLR-invariant content hashing across distinct OS subprocesses, and exposed **`2 MEDIUM`** defects and **`3 NIT`** items detailed in §2.

---

## 2. Findings (`0 BLOCKER, 2 MEDIUM, 3 NIT`)

### `MEDIUM-01` — `hyq_dqe_eval_round` omits `backend->abi != HYQ_ABI` validation (`Trap #22`), forwards unvalidated `cooled_circuit` ops/angles into `backend->run` (`Trap #19` / `Trap #48`), and accepts non-finite or negative `rep->cost.seconds` (`core.h:106`)

- **Locations:** `alg/src/dqe.c:495-497` (`dq_reply_ok`) and `alg/src/dqe.c:505-528` (`hyq_dqe_eval_round`).
- **Evidence & Comparison with Sibling Evaluators:**
  1. **Missing `backend->abi != HYQ_ABI` guard (`Trap #22`):**
     `alg/src/dqe.c:507` checks `!backend || !backend->run`, omitting `backend->abi != HYQ_ABI`. Every other backend entry point in `core/` and `alg/` enforces `backend->abi == HYQ_ABI`: `core/src/hyq_run.c:20`, `alg/src/primitives.c:555` (`pr_run`), and `alg/src/psr_grad.c:768` (`/* M1: Trap #22 */`).
  2. **Unvalidated `cooled_circuit` ops/qubits/angles (`Trap #19` / `Trap #48`):**
     `alg/src/dqe.c:505-507` checks only `cooled_circuit->nqubits`, `cooled_circuit->nparams != 0`, and `(nops > 0 && !ops)`. Unlike `alg/src/psr_grad.c:771,777` (`hyq_owned_circuit_new` + `hyq__ex_angles_finite`) and `alg/src/primitives.c:557` (`pr_angles_ok`), `hyq_dqe_eval_round` never validates `cooled_circuit->ops` before invoking `backend->run`. A stack-constructed `hyq_circuit` (`nqubits = 3, nparams = 0, nops = 1`) carrying `op.a[0].shift = NAN` (`Trap #48`: *"reject `!isfinite(...)` with `HYQ_E_NUMERIC` before issuing backend requests"*), `op.q[0] = 99` (`Trap #19`), or `op.a[0].param = 0` is handed directly to `backend->run`.
  3. **Unchecked `rep->cost.seconds` (`include/hyq/core.h:106`):**
     `core.h:106` requires `hyq_cost.seconds` to be finite and `>= 0.0`, enforced by `core/src/hyq_run.c:134` and `alg/src/psr_grad.c:787` (`if (!isfinite(rep->cost.seconds) || rep->cost.seconds < 0.0) return HYQ_E_BACKEND;`). Both `hyq_dqe_eval_round` (`alg/src/dqe.c:525`) and direct `alg->feed` (`dq_reply_ok`, `alg/src/dqe.c:495`) omit this check and propagate `NaN` or negative `seconds` with `HYQ_OK`.
- **Minimal Reproducer & Measured Output (`/tmp/r026a_polemos/probe_r026a.c`, `probe_eval_round_adversarial`):**
  ```text
  [FINDING F1-TRAP22] hyq_dqe_eval_round accepted backend->abi=2 (expected HYQ_E_ARG=-1, got rc=0, backend->run called=1)
  [FINDING F2-TRAP48] hyq_dqe_eval_round forwarded malformed circuit (op.shift=NaN) to backend->run (rc=0, called=1)
  [FINDING F2-TRAP19] hyq_dqe_eval_round forwarded out-of-range op.q[0]=99 on nqubits=3 to backend->run (rc=0, called=1)
  [FINDING F3-COST] hyq_dqe_eval_round accepted rep->cost.seconds=NaN (got rc=0, out->cost.seconds=nan; hyq_run/psr_grad return HYQ_E_BACKEND=-4)
  [FINDING F3-COST-NEG] hyq_dqe_eval_round accepted rep->cost.seconds=-5.0 (got rc=0, out->cost.seconds=-5)
  ```
- **Required Fix:**
  1. In `hyq_dqe_eval_round` (`alg/src/dqe.c:507`), add `backend->abi != HYQ_ABI`.
  2. Before issuing `backend->run` in `hyq_dqe_eval_round`, check `!hyq__ex_angles_finite(cooled_circuit, NULL)` (returning `HYQ_E_NUMERIC` when a `param < 0` constant `shift` is non-finite, `Trap #48`) and validate `cooled_circuit` op/qubit/mask/param integrity via `hyq_owned_circuit_new(cooled_circuit, &own)` (returning `HYQ_E_ARG` on invalid gate, qubit `>= nqubits`, Pauli mask, or `param >= 0` when `nparams == 0`, `Trap #19`).
  3. In `dq_reply_ok` (`alg/src/dqe.c:495`), include `isfinite(rep->cost.seconds) && rep->cost.seconds >= 0.0` so both `hyq_dqe_eval_round` and direct `alg->feed` return `HYQ_E_BACKEND` on corrupt `rep->cost.seconds`.

---

### `MEDIUM-02` — Mode A (`dq_fval` & `dq_lind_setup`) breaks energy-scale invariance via dimensional `fabs(s) < 1e-12` `sinc` replacement (`1,311x` silent `HYQ_OK` error under `HYQ_DQE_FILTER_ERF`), ungrouped `-0.5 * sig * sig * s * s` overflow, and unconditional `drift_steps > INT32_MAX` `HYQ_E_MEMORY` failure when `coherent_drift == 0` (`Trap #30` / `Trap #33`)

- **Locations:** `alg/src/dqe.c:235-244` (`dq_fval`), `alg/src/dqe.c:299-306`, and `alg/src/dqe.c:332, 339` (`dq_lind_setup`).
- **Mathematical Cause:**
  Under a positive energy-unit rescaling $(H, \Delta, a, b, \sigma) \mapsto \alpha (H, \Delta, a, b, \sigma)$ with $(S_{\max}, \Delta s, s_j) \mapsto \alpha^{-1}(S_{\max}, \Delta s, s_j)$ and `coherent_drift == 0`, the discrete quadrature jump operator $K_Q = \sum_{j=-N_q}^{N_q} (\Delta s\, f(s_j))\, e^{i H s_j} A e^{-i H s_j}$ is algebraically **scale-invariant**: every dimensionless phase $\sigma s_j$, $(a \pm b) s_j$, $H s_j$, and quadrature weight $w_j = \Delta s\, f(s_j)$ is completely independent of $\alpha$. Three implementation defects break this invariance:
  1. **Silent `HYQ_OK` corruption of `HYQ_DQE_FILTER_ERF` (`alg/src/dqe.c:238`):**
     ```c
     const double core = fabs(s) < 1e-12 ? (L->a - L->b) / (2.0 * DQ_PI)
                                         : sin(0.5 * (L->a - L->b) * s) / (DQ_PI * s); /* Trap #30 */
     ```
     Because `fabs(s) < 1e-12` tests the **dimensional** variable `s` instead of `s == 0.0` or the **dimensionless** `sinc` argument `u = 0.5 * (L->a - L->b) * s` *(note: `dqe_blueprint.md` §4.4's summary table contributed to this trap by writing `(|s| < 1e-12)` parenthetically, recorded as Blueprint Erratum `E8` in §5 below)*, whenever $\|H\|_1 \ge 10^{13}$ (e.g. GHz/THz angular-frequency Hamiltonians in $\text{rad/s}$, where $S_{\max} = 3/\sigma \lesssim 10^{-12}$), non-zero quadrature nodes $j \neq 0$ have $|s_j| < 10^{-12}$ while $u = \frac{1}{2}(a - b)s_j$ spans $O(1\text{–}50)$ radians. Replacing oscillatory $\frac{\sin u}{u}$ with `1.0` converts the soft-box `ERF` filter into an unnormalized Gaussian spike and collapses the cooling rate by `> 99.9%` while returning `HYQ_OK`.
  2. **Unconditional `L->drift_steps > 2147483647.0` rejection when `coherent_drift == 0` (`alg/src/dqe.c:332, 339`):**
     `L->drift_steps = fmax(1.0, ceil(L->tau / L->ds) * (double)L->ks)` is checked against `2147483647.0` even when `L->drift == 0` (`o->coherent_drift == 0`), where **zero** drift gates are ever emitted and `L->drift_steps` is unused. Any `coherent_drift = 0` circuit with `tau / ds > 2^31` (e.g., `1Q`, `rounds = 1`, `quad_order = 4`, `quad_s_max = 1e-10`, `tau = 1.0` — fewer than `50` gates total, or $\alpha \ge 10^{11}$ at $\tau = 1.0$) fails with `HYQ_E_MEMORY` (`-6`).
  3. **Ungrouped `-0.5 * L->sig * L->sig * s * s` intermediate overflow (`alg/src/dqe.c:235`):**
     Left-associative evaluation computes `(-0.5 * L->sig) * L->sig` before multiplying by `s * s`. When `L->sig > 1.897e154` (e.g. $\alpha = 10^{156}$, where `2 * coeff` is finite and `L->sig * s` lies in `[-3, +3]`), `-0.5 * sig * sig` overflows to `-INFINITY`, producing `(-INFINITY) * 0.0 = NaN` at node `j = nq` (`s = 0.0`, failing with `HYQ_E_NUMERIC = -3`).
- **Minimal Reproducer & Measured Output (`/tmp/r026a_polemos/scale_silent_probe.c` & `probe_r026a.c`):**
  1. Silent `HYQ_OK` `ERF` collapse on `1Q` $H = -\frac{\alpha}{2} Z_0, A = X_0$ from $|1\rangle$ (`gap_est = 0.5 * alpha`, `coherent_drift = 0`, `tau = 1e-8`, `rounds = 1`):
     ```text
     alpha=1e+00: ERF rc=0 F_gs=2.498611706425e-09 (ratio_to_true=1.0000) | GAUSS rc=0 F_gs=3.607170118158e-12 (diff=0.00e+00)
     alpha=1e+12: ERF rc=0 F_gs=2.498612483581e-09 (ratio_to_true=1.0000) | GAUSS rc=0 F_gs=3.611944077164e-12 (diff=4.77e-15)
     alpha=1e+13: ERF rc=0 F_gs=1.828586171371e-10 (ratio_to_true=0.0732) | GAUSS rc=0 F_gs=3.610722831837e-12 (diff=3.55e-15)
     alpha=1e+14: ERF rc=0 F_gs=1.905364754862e-12 (ratio_to_true=0.0008) | GAUSS rc=0 F_gs=3.608224830032e-12 (diff=1.05e-15)
     alpha=1e+15: ERF rc=0 F_gs=1.908695423936e-12 (ratio_to_true=0.0008) | GAUSS rc=0 F_gs=3.606948073553e-12 (diff=2.22e-16)
     ```
  2. Spurious `HYQ_E_MEMORY` when `coherent_drift == 0`:
     ```text
     [FINDING F5-DRIFT-GUARD] coherent_drift=0 rejected with rc=-6 (HYQ_E_MEMORY=-6) solely because unused drift_steps=ceil(tau/ds)=4e10 > INT32_MAX
     [INFO] scale alpha=1e+156: ERF rc=-3 F_gs=nan | GAUSS rc=-3 F_gs=nan
     ```
- **Required Fix:**
  1. Compute the dimensionless quadrature weight $w_j = \Delta s\, f(s_j)$ directly using dimensionless products (`Trap #33`):
     - `const double z = L->sig * s, env = exp(-0.5 * z * z);`
     - For `HYQ_DQE_FILTER_ERF`: `const double u = 0.5 * (L->a - L->b) * s, sinc = fabs(u) < 1e-8 ? (1.0 - u * u / 6.0) : sin(u) / u;` and `mag = env * ((0.5 * (L->a - L->b) * L->ds) / DQ_PI) * sinc; ph = 0.5 * (L->a + L->b) * s;`
     - For `HYQ_DQE_FILTER_GAUSSIAN`: `mag = ((L->sig * L->ds) / sqrt(2.0 * DQ_PI)) * env; ph = L->a * s;`
     (removing the separate `re *= L->ds; im *= L->ds;` multiplication in `dq_lind_setup` so `L->sig * L->ds` never overflows at large `||H||_1`).
  2. In `dq_lind_setup` (`alg/src/dqe.c:332, 339`), compute/check `L->drift_steps` only when `L->drift != 0` (`L->drift_steps = L->drift ? fmax(1.0, ceil(L->tau / L->ds) * (double)L->ks) : 0.0;` and `(L->drift && L->drift_steps > 2147483647.0)`).

---

### `NIT-01` — `HYQ_DQE_EVAL_BATCH_ALL` leaves `converged = 1` sticky if an early mid-batch plateau is broken by a later checkpoint jump

- **Location:** `alg/src/dqe.c:771-775` (`dq_feed`).
- **Details:** In `BATCH_ALL`, all checkpoints $0 \dots K$ are evaluated in a single batch and `report()` returns $E_K$ (`s->h_E[s->np - 1]`). If checkpoints `0..2` satisfy `energy_tol` (`stall_rounds = 2`), `s->converged` becomes `1`; if checkpoint `3` then jumps from `-1.002` to `-0.200`, `s->hits` resets to `0` while `s->converged` stays `1` (`[FINDING F7-BATCH-CONV]` measured `converged = 1, values[0] = -0.200, error = 0.802` at `energy_tol = 0.01`). Since `include/hyq/dqe.h:63, 81` documents `energy_tol` as a `PROGRESSIVE` stopping tolerance, either restrict `converged` to `PROGRESSIVE` or set `s->converged = (s->tol > 0.0 && s->hits >= s->stall)` at the end of `BATCH_ALL`.

### `NIT-02` — `dq_bind_init` retains `-0.0` signbit in `op.a[k].shift` when `init_circuit` has `shift = -0.0`

- **Location:** `alg/src/dqe.c:175` (`dq_bind_init`).
- **Details:** Content-hash `hyq_circuit.id` is already canonicalized (`-0.0 == +0.0` verified in `probe_r026a.c`), and `dq_rot` never emits `0.0` angles, but an input `init_circuit` carrying `shift = -0.0` with `init_theta = {-0.0}` preserves `signbit(op.a[0].shift) == 1`. Canonicalizing `if (v == 0.0) v = 0.0;` (and `op.a[k].shift == 0.0`) makes `ops[]` bit-canonical as well.

### `NIT-03` — `include/hyq/dqe.h` omitted from `build/header_check.stamp` prerequisites in root `Makefile`

- **Location:** `Makefile:200`.
- **Details:** `build/header_check.stamp` lists `include/hyq/core.h ... include/hyq/opt_ext.h include/hyq/grad.h` without `include/hyq/dqe.h`. Clean builds still validate `include/hyq/dqe.h` because the recipe loops over `include/hyq/*.h`, but incremental `make test` after touching only `include/hyq/dqe.h` will not re-run `header_check.stamp`.

---

## 3. Independent Adversarial Probe Matrix (`/tmp/r026a_polemos/`)

All binaries were compiled strictly inside `/tmp/r026a_polemos/` (zero repo build artifacts touched) under `-std=c99 -pedantic -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all` (+ Guard Malloc on `Air` and GCC 11.4 `-fsanitize=address,undefined` + LSan on `laptop-01`):

| Probe ID | Target / Attack Vector | Assertions | Measured Result | Verdict |
|---|---|---:|---|---|
| `P0-ABI` | Frozen `HYQ_ABI = 3` diff, `dqe.h` vs §4.1 `diff`, C99 & C++17 `-fsyntax-only`, `layout_probe` (`128 B` / `88 B` + `39` `sizeof`/`offsetof`) | `39` | `0` diff lines; `39/39` exact layout checks on `Air` & `laptop-01` | **PASS** |
| `P0-STRIKE` | Re-run Opus `alg/tests/test_dqe.c` (`UBSan`, `Guard Malloc`, `ASan+LSan`) | `146` | `146 passed, 0 failed`, `0` leaks | **PASS** |
| `P1-ARGS` | Wrong `struct_size` (`0,127,129,87,89`), `reserved != 0` (`-1, INT32_MIN`), `n = 0,-1,63`, `n+R = 63`, `n+S = 63`, `sweeps*B` `int32` overflow, `NaN`/`+-Inf`/`-0.0` across all options/coeffs/`init_theta`, invalid `fold`/enums/booleans, `ERF` `b == a` & `b > a` | `118` | All hostile configs rejected cleanly; `-0.0` auto-options & `n+M = 62` boundaries accepted | **PASS** |
| `P1-CANCEL` | Identity-only `H` / `couplings`, zero-only `H`, **canceling duplicates** (`Z0 - Z0`, `2I + Z0 - Z0` in `H`; `X0 - X0`, `0.4I + X0 - X0` in `couplings`), duplicate `5e307 + 5e307` `2*c` overflow (`Trap #48`), partial cancelation (`Z0 - Z0 - 0.5 X0`) | `14` | Full cancelations & `2*c` overflows rejected (`HYQ_E_ARG`/`NULL`) across Mode A, Mode B, and `eval_round`; partial cancelation exact | **PASS** |
| `P2-EVAL` | `hyq_dqe_eval_round`: `nparams > 0`, `n_sys == nqubits` with `measure_last_ancilla = 1`, `group_commuting = 0` vs `1`, `Trap #34` jump clamping (`EXACT`/`NOISELESS` clamped to `[0,1]`; `MITIGATED` unclamped `-0.03`), **`backend->abi = 2`**, **malformed `cooled_circuit`**, **`rep->cost.seconds = NaN / -5`** | `11` | `nparams`, `n_sys`, `group_commuting`, and `Trap #34` pass; **`backend->abi`, circuit op/angle check, and `cost.seconds` exposed `MEDIUM-01`** | **FAIL (`MEDIUM-01`)** |
| `P3-SM` | State machine: `feed(NULL)`, premature `feed`, post-`HYQ_DONE` `feed`, idempotent double `next()`, wrong `request_id`/`nitems`/`NULL results`, `status < 0` with `NULL` payload (`Trap #20`), `NULL mean`, `NULL`/`< 0` `var` (`var[1] < 0` on jump obs), `Inf` jump `mean[1]`, sticky errors, `report()` before `feed`, foreign `hyq_vqe_new` rejected by `history`/`circuit`, **`hyq_dqe_circuit(-1)` before `feed` (`K`) vs uphill trajectory `[0.5, -1.45, -0.80, -1.10]` (`k = 1`)** | `47` | All `47` state-machine & uphill `checkpoint_index = -1` invariants hold (`k = 1`, `nqubits = 3` returned while `report` holds `E_final = -1.10`) | **PASS** |
| `P4-MATH` | `m_G = 1, 2, 4` (`dilation_substeps`) turnaround gate cancellation & accuracy vs exact `8x8` `expm` on **multi-term non-commuting + identity coupling** `A = 0.3I + 0.8X0 + 0.5Y0 + 0.45 Z0X1`; `coherent_drift = 0` vs `1`; `trotter_order = 1` vs `2` | `5` | `STRANG` `m_G = 1,2,4` errs `2.24e-3 -> 5.68e-4 -> 1.48e-4` (ratios `3.95x, 3.83x`, `nops(m_G=2) = 54,735 < 2*32,745`); `FIRST` ratios `1.96x, 1.99x`; `drift=0/1` `<= 3.9e-5`; `trotter2` `5.0x` sharper than `trotter1` | **PASS** |
| `P5-SCALE` | Energy-scale invariance $H \mapsto \alpha H$ ($\alpha = 1 \dots 10^{156}$, `coherent_drift = 0`) & `coherent_drift = 0` with `tau / ds > 2^31` | `17` | `GAUSSIAN` invariant to `4.8e-15` across `1..1e15`; **`ERF` silently loses `99.92%` (`1,311x`) at `alpha = 1e14` (`rc = 0`) and `coherent_drift = 0` fails with `HYQ_E_MEMORY` when `tau / ds > 2^31` (`MEDIUM-02`)** | **FAIL (`MEDIUM-02`)** |
| `P6-HASH` | `BATCH_ALL == PROGRESSIVE` bitwise on `E` and `jump_rates`, `BATCH_ALL` pre-flight `HYQ_E_BUDGET` (`np = 0`), `hyq_dqe_circuit(k) == hyq_dqe_*_circuit_new(k)` content hash `id`, angle slot scrubbing (`Trap #35`/`#39`), 3-subprocess ASLR `id` invariance (`Trap #49`), `2^26` gate guard & `INT32_MAX` `ks*mG` overflow guard, multi-coupling failure leak loop | `3,128` | Bitwise schedule parity, `3/3` subprocess ASLR `id` match (`5708919456824706458`), `2^26` & `INT32_MAX` overflow-safe `HYQ_E_MEMORY`, `0` bytes leaked under LSan & Guard Malloc (`NIT-01`/`NIT-02` noted) | **PASS** |

---

## 4. Formal Adjudication of Strike Deviations (`#1`–`#13`), `CMakeLists.txt`, `G5` Split & §6.3 Red-Team Challenges

1. **Deviation `#1` (`include/hyq/dqe.h` defaults `tau = 1.0`, auto `gap_est = max(0.1, 0.25 * ||H_nid||_1)`, default `{Z, X, Y}` pool vs `G2`/`G3` tuned options) — APPROVED (Keep Defaults As-Is; Zero Header Proposal Needed):**
   - `include/hyq/dqe.h` must remain byte-identical to `dqe_blueprint.md` §4.1.
   - No `||H_nid||_1`-only heuristic can infer a frustrated spectral gap without diagonalizing $H$ (which Honesty Rule 5 forbids): on the 3Q XXZ triangle, `0.25 * ||H_nid||_1 = 1.20` is `3x` the true doublet gap `0.40`. Likewise, `tau = 1.0` is a safe general default that avoids Rabi over-rotation on large-norm couplings, while `tau = 2.0` and transverse pools (`{Y_0, Z_1}` or `{X_q, Y_q}`) target the non-perturbative Rabi cooling regime (§2.4). Printing **both** the untuned default row and the disclosed tuned row in `alg/tests/test_dqe.c` is the right scientific standard and must be mirrored in `r026b` demos and `r026c` Wave 2 docs.
2. **Deviation `#2` (ERF auto `a = max(2 * ||H_nid||_1, 1.5 * Delta)` per §4.2 over §2.3 `a = W_est`):** **APPROVED** — required so `b = 0.55 * Delta < a` always holds under automatic `spec_bound = 0.0`.
3. **Deviation `#3` (`eta = sqrt(tau) / m_G` per §3.3 over §2.4 `sqrt(tau / m_G)`):** **APPROVED** — required for $(e^{-i\eta G})^{m_G} = e^{-i\sqrt{\tau} G}$; independently confirmed by `P4-MATH` $O(m_G^{-2})$ Strang convergence.
4. **Deviation `#4` (Anchor 2 16th decimal digit `...570` / exact `...572` vs blueprint `...567`):** **APPROVED** — independently verified (`exact = 0.4703657384503572`, `5`-node Strang = `0.4703657384503573`, ~5 ULPs).
5. **Deviation `#5` (3Q XXZ triangle `E_0 = -1.60` per §6.1 `G3` over §2.6 `-3.10` / `-1.52`):** **APPROVED** — §6.1 `G3`'s explicit Hamiltonian has ground doublet `E_0 = -1.60` and `E_init = +1.80` (§2.6 prose quoted a `2x`-scaled copy).
6. **Deviation `#6` (4Q $J_1$–$J_2$ open 5-edge chain, `15` Pauli terms):** **APPROVED** — open boundary conditions uniquely match §3.5 (`L_{2Q} = 15`) and §6.1 `G3` (`E_0 = -3.00`, Néel `E_init = -1.00`).
7. **Deviation `#7` (`converged == 1` only when `energy_tol > 0` plateau rule fires):** **APPROVED** (apply `NIT-01` refinement for `BATCH_ALL`).
8. **Deviation `#8` (`HYQ_E_BACKEND` / item status / `HYQ_E_NUMERIC` sticky reply screening):** **APPROVED** (add `rep->cost.seconds` check per `MEDIUM-01`).
9. **Deviation `#9` (`DQ_MAX_OPS = 2^26` pre-flight schedule gate cap -> `HYQ_E_MEMORY`):** **APPROVED** (gate `drift_steps > INT32_MAX` on `L->drift != 0` per `MEDIUM-02`).
10. **Deviation `#10` (`couplings` may include an identity term provided `>= 1` non-zero non-identity term remains):** **APPROVED** — verified exact against `8x8` matrix exponential in `P4-MATH`.
11. **Deviation `#11` (`opts->reserved != 0` rejected):** **APPROVED**.
12. **Deviation `#12` (`hyq_dqe_eval_round` requires `nparams == 0` and passes `request_id` through unchanged):** **APPROVED** (add `MEDIUM-01` `backend->abi` and `cooled_circuit` checks).
13. **Deviation `#13` (Explicit `quad_order > 0` accepted below Nyquist; auto `quad_order == 0` > `512` rejected):** **APPROVED** — satisfies §4.2 and §6.3 `#4`.
14. **`alg/CMakeLists.txt` 6-line wiring & `G5` boundary split (`r026a` reference oracle + fleet scratch harness -> `r026b` committed `py/tests/test_dqe.py`):** **APPROVED** — `libhyq_alg` lives in `alg/CMakeLists.txt`, and `_tools/check_boundaries.py` strictly forbids `sim.h`/`gpu.h`/`compile.h` in `alg/`; fleet logs (`20261228T105144Z-laptop-01-dqe1-laptop01`, `20261228T105931Z-laptop-02-dqe2-laptop02`, `20261228T105148Z-local-dqe1-air`) already verified `CPU`/`GPU` parity `<= 5.92e-13`, `compute-sanitizer` `0 errors / 0 leaks`, and `ibmq-ourense` noisy + `ZNE` + `ReadoutFix` behavior ahead of `r026b`'s committed Python regression suite.
15. **§6.3 Red-Team Answers (`#1`–`#8`):** **ALL 8 ACCEPTED** — Opus's empirical findings (especially `#1` `k_t = 1` vs `64` Trotter floor, `#3` non-commuting multi-term `A` preserving $O(\tau^2)$, and `#7` Mode B cross-sweep limit-cycle ripple on the frustrated triangle) are verified and instructive.

---

## 5. Authoritative Blueprint Errata List (Mandatory Input for `r026c` Wave 2)

To prevent blueprint inconsistencies from propagating into `wiki/14-dissipative-quantum-eigensolver.md`, `glossary/`, `map/`, or Tutorial `4.16` before Opus's reciprocal `r026c/03_polemos` audit, `r026c` Wave 2 MUST incorporate all **9** verified errata below:

1. **`E1` (§2.3 vs §4.2 — ERF automatic upper bound $a$):** §2.3 writes auto $a = W_{\text{est}} = 2\|H_{\text{non-id}}\|_1$, which violates $b < a$ when `gap_est` is large; use §4.2's implemented formula **$a = \max(2\|H_{\text{non-id}}\|_1, 1.5\,\Delta)$**.
2. **`E2` (§2.4 vs §3.3 — Dilation substep parameter $\eta$):** §2.4 parenthetically writes $\eta = \sqrt{\tau / m_G}$; the implemented and algebraically valid substep is **$\eta = \sqrt{\tau} / m_G$** (§3.3) so $(e^{-i\eta G})^{m_G} = e^{-i\sqrt{\tau} G}$.
3. **`E3` (§2.6 vs §6.1 `G3` — 3Q frustrated XXZ triangle energy scale):** §2.6 prose quotes unscaled $E_0 = -3.10, E_{\text{floor}}^{\text{loc}} \approx -1.52, E_{\text{init}} = +3.50$; for the explicit Hamiltonian in §6.1 `G3` ($H = \sum_{(i,j)\in\triangle}(0.5 X_i X_j + 0.5 Y_i Y_j + 0.4 Z_i Z_j) + 0.2\sum_i Z_i$), the exact ground doublet is **$E_0 = -1.60$** (next level $-1.20$, true gap $\Delta = 0.40$), $|000\rangle$ has **$E_{\text{init}} = +1.80$**, and Mode B (`S = 20`) cools to **$-0.6599$** (`72.3%` span closed).
4. **`E4` (§2.8 — Anchor 2 16th decimal digit):** §2.8 quotes $F_1^{\text{circuit}} = 0.4703657384503567$; exact matrix exponential is `0.4703657384503572` and the 5-node Strang circuit evaluates to `0.4703657384503570`–`...573` (~5 ULPs, `15`-digit agreement).
5. **`E5` (§6.1 `G2` — Explicit 2Q asymmetric TFIM Hamiltonian & pool disclosure):** State explicitly **$H = Z_0 Z_1 + 0.7 X_0 + 0.7 X_1 + 0.2 Z_0$** (eigenvalues $\pm 1.76490710, \pm 0.96182271$) and show both the default `{Z, X, Y}` pool ($\tau = 1, R = 6 \implies E_6 = -1.4708, F_{\text{gs}} = 0.712$) and the transverse/off-diagonal `{Y_0, Z_1}` pool ($\tau = 1, R = 6 \implies E_6 = -1.6090, F_{\text{gs}} = 0.8948$, unfiltered bath control $-0.1272$).
6. **`E6` (§3.5 & §6.1 `G3` — 4Q $J_1$–$J_2$ open chain vs periodic ring):** State explicitly that the 4Q $J_1$–$J_2$ chain ($J_1 = 0.5, J_2 = 0.25$, $15$ Pauli terms, $E_0 = -3.00$, Néel $|0101\rangle$ $E_{\text{init}} = -1.00$) has **open boundary conditions** (5 edges $\times 3 = 15$ terms; periodic ring has $E_0 = -3.50, E_{\text{init}} = -1.50$), reaching $E_6 = -2.5077, F_{\text{gs}} = 0.7419$ at $\tau = 2.0$ with the default pool (vs $\tau = 1.0 \implies E_6 = -2.1881, F_{\text{gs}} = 0.552$).
7. **`E7` (§6.1 `G3` & §6.3 `#7` — Mode B frustrated limit-cycle ripple across sweep boundaries & Mode A `gap_est` sensitivity):** Document that on frustrated Hamiltonians (3Q XXZ triangle, $B = 12$), Mode B energies oscillate slightly even across sweep boundaries (sweeps `1..5`: `-0.342, -0.533, -0.527, -0.537, -0.527`; `cooling_decay > 0` damps the oscillation), and explain why Mode A requires a physical `gap_est = 0.4` (plus `tau = 2.0`, transverse `{X_q, Y_q}` pool -> $E_6 = -1.5642, F_{\text{gs}} = 0.9692$) when automatic `0.25 ||H_nid||_1 = 1.20` overestimates a frustrated gap by `3x`.
8. **`E8` (§4.4 Trap `#30` row — Dimensionless `sinc` guard):** Replace the dimensional parenthetical `(|s| < 1e-12)` with the **dimensionless** phase check $|u| = |\frac{1}{2}(a - b)s| < 10^{-8}$ (and $z = \sigma s$ in $e^{-\frac{1}{2}z^2}$) so `HYQ_DQE_FILTER_ERF` preserves exact scale invariance across arbitrary energy units (`MEDIUM-02`).
9. **`E9` (§2.8 Anchor 1 — Quadrature resolution for ideal-filter `1e-12` limit):** Note that realizing the ideal $\kappa_- = 1, \kappa_+ = 0$ limit to `<= 1e-12` with a narrow Gaussian ($\omega_0 = 1, \sigma = 0.2, S_{\max} = 50$) requires explicit `quad_order = 100` ($\kappa_+ \approx 10^{-17}$), because automatic `N_{q,\text{auto}} = 22` leaves an alias tail $\kappa_+ \approx 2 \times 10^{-3}$.

---

## RE-AUDIT #1 (`3585081`) — Cold Independent Verification (`PASS: 0 BLOCKER, 0 MEDIUM, 0 NIT`)

- **Re-Audited Commit:** `3585081` (`alg/src/dqe.c`: `940` lines, `+39/-14`; `alg/tests/test_dqe.c`: `1,237` lines, `+181/-0`, `146 -> 172` checks; `Makefile`: `+1/-1` token)
- **Re-Auditor:** Fresh cold Gemini Carbon (High) session (`a321642b`), zero shared state with `02_strike`, all scratch probes/binaries isolated strictly inside `/tmp/r026a_reaudit/` on `Air` and `laptop-01`
- **Verdict:** **`pass` (`0 BLOCKER, 0 MEDIUM, 0 NIT`)**

### R1. ABI, Header, Boundary & Firewall Gate Checks

1. **Zero Header / ABI Drift (`PASS`):**
   - `git diff 00aabc3..3585081 -- include/hyq/dqe.h include/hyq/core.h include/hyq/device.h include/hyq/opt.h include/hyq/compile.h include/hyq/sim.h include/hyq/alg.h py/hyq/_abi.py` -> **`0` lines**.
   - Strict `-std=c99 -pedantic -Wall -Wextra -Werror -fsyntax-only` and `-std=c++17 -pedantic -Wall -Wextra -Werror -x c++-header -fsyntax-only` pass on `include/hyq/dqe.h` under both Apple clang (`Air`) and GCC/G++ 11.4.0 (`laptop-01`).
   - `39/39` `sizeof` + `offsetof` assertions (`HYQ_ABI == 3`, `128 B` `hyq_dqe_lindblad_options`, `88 B` `hyq_dqe_local_options`) re-verified in `/tmp/r026a_reaudit/probe_reaudit.c` across `Air` (`arm64`) and `laptop-01` (`x86_64`).
2. **Boundaries, Links & Banned-Word Firewall (`PASS`):**
   - `python3 -B _tools/check_boundaries.py`: **`pass`**.
   - `python3 -I _tools/links.py`: **`1829 files, 3508 links and inputs checked, 0 broken`**.
   - Case-insensitive prohibited-domain-noun scan across all `r026a` code, tests, strike, and audit files: **`0` hits**.

### R2. Independent Sanitizer Execution (`Air` & `laptop-01`)

Source SHA-256 parity verified bit-identical across both hosts (`include/hyq/dqe.h`: `94c65a78...`, `alg/src/dqe.c`: `b0b6952a...`, `alg/tests/test_dqe.c`: `75638c4f...`, `/tmp/r026a_reaudit/probe_reaudit.c`: `dd6173ad...`):

| Suite | `Air` (`arm64` Apple clang `-fsanitize=undefined` + `libgmalloc.dylib` `MALLOC_PROTECT_BEFORE=1`) | `laptop-01` (`x86_64` Ubuntu GCC 11.4.0 `-fsanitize=address,undefined` + LSan `detect_leaks=1`) | Result |
|---|---|---|---|
| `alg/tests/test_dqe.c` | **`172 passed, 0 failed`** (`UBSan` + `Guard Malloc`) | **`172 passed, 0 failed`** (`ASan+UBSan+LSan`, `0` bytes leaked) | **PASS** |
| `/tmp/r026a_reaudit/probe_reaudit.c` | **`477 passed, 0 failed`** (`UBSan` + `Guard Malloc`) | **`477 passed, 0 failed`** (`ASan+UBSan+LSan`, `0` bytes leaked) | **PASS** |

### R3. Finding-by-Finding Closure Verification

1. **`MEDIUM-01` (`hyq_dqe_eval_round` `backend->abi`, `cooled_circuit` op/angle validation, and `rep->cost.seconds` check) — `RESOLVED`:**
   - **Code inspection (`alg/src/dqe.c:514-536, 560-566`):**
     - `hyq_dqe_eval_round` enforces `backend->abi == HYQ_ABI` (`Trap #22`) before any work.
     - `dq_cooled_ok` validates gate range `HYQ_H..HYQ_PAULI_ROT`, checks `op->a[k].param < 0 && !isfinite(op->a[k].shift)` -> `HYQ_E_NUMERIC` (`Trap #48`) across all `hyq__ex_nangles(op->gate)` active angle slots, and delegates full structural/qubit/mask/parameter-slot validation to `hyq_owned_circuit_new` -> `HYQ_E_ARG` (`Trap #19`), destroying the temporary owned circuit cleanly before returning.
     - `dq_reply_ok` checks `isfinite(rep->cost.seconds) && rep->cost.seconds >= 0.0`, protecting both `hyq_dqe_eval_round` and `alg->feed` (`HYQ_E_BACKEND`).
   - **Adversarial verification (`probe_medium01`):**
     - `backend->abi` in `{0, 2, 4, 99, UINT32_MAX}` -> `HYQ_E_ARG`, `0` backend requests, `out->anc_jump_rate == -1.0`.
     - Invalid `cooled_circuit` gates (`-1, 18, 99, INT32_MIN, INT32_MAX`), out-of-range 1Q/2Q qubits (`q[0] = -1, 3, 99`; `q[1] = -1, 3, 99, q[0]` across `CX, CZ, ECR, SWAP, RZZ`), bad `HYQ_PAULI_ROT` masks (`(x|z) == 0`, bit `3` on `3Q`, bits `62` & `63` on `62Q`), and `param >= 0` (`nparams = 1, -1`, or `nparams = 0` on `RX a[0]`, `PRX a[1]`, `U3 a[2]`) -> `HYQ_E_ARG`, `0` backend requests.
     - Valid `HYQ_PAULI_ROT` with arbitrary `q[0] = 99` and unused `a[1..2]` garbage (`r002 P12` / `Trap #35`), and `param = -1` with unused `scale = NaN` (`core.h:53`), succeed cleanly (`cos(0.7)` / `cos(0.5)` to `<= 1e-14`); `init_circuit` with `param = 0, scale = NaN` is rejected across all 4 constructors, while `param = -1, scale = NaN` is scrubbed to `scale = +0.0`.
     - Non-finite `shift` (`NaN, +Inf, -Inf`) across `RX a[0]`, `PRX a[1]`, `U3 a[2]`, `PAULI_ROT a[0]` -> `HYQ_E_NUMERIC`, `0` backend requests.
     - `rep->cost.seconds` in `{NaN, -Inf, +Inf, -1e-9, -DBL_MIN}` -> `HYQ_E_BACKEND` on both `hyq_dqe_eval_round` and `alg->feed` (sticky on subsequent `next()`/`feed()`), while `{-0.0, +0.0, +0.25}` succeed (`HYQ_OK`) on both paths.
     - `120` multi-clique QWC partial-failure iterations (`backend->run < 0`, `Trap #20` `status < 0` with `NULL` payload pointers, `mean = NaN`) pass with `0` leaks under LSan & Guard Malloc.

2. **`MEDIUM-02` (Mode A `dq_wval` energy-scale invariance & `coherent_drift` step guard) — `RESOLVED`:**
   - **Code inspection (`alg/src/dqe.c:228-239, 299, 339-348`):**
     - `dq_wval` computes $w_j = \Delta s\, f(s_j)$ exclusively from dimensionless products (`z = sig * s`, `hw = 0.5 * a - 0.5 * b`, `u = hw * s`, `fabs(u) < 1e-8 ? 1.0 - u*u/6.0 : sin(u)/u`, `(hw * ds)/DQ_PI`, `(0.5 * a + 0.5 * b) * s`, `(sig * ds)/sqrt(2*DQ_PI)`), eliminating dimensional `|s| < 1e-12` corruption, `sig * sig` intermediate overflow, and `a + b` intermediate overflow.
     - `L->drift_steps` is computed only when `L->drift != 0` and guarded via `(L->drift && !(L->drift_steps <= 2147483647.0))` (catching both `> INT32_MAX` and `+Inf`/`NaN` before the `(int32_t)L->drift_steps` cast at `alg/src/dqe.c:404`).
   - **Adversarial & numerical referee verification (`probe_medium02`):**
     - **1Q scale invariance (`1e-300 .. 1e300`, `15` scales spanning `600` orders of magnitude, `coherent_drift = 0`):**
       - `ERF`: `<Z_0> = -0.594014999703109` vs independent 2D Strang referee `-0.594014999703107` (`max_diff = 4.774e-15` on `Air`, `6.439e-15` on `laptop-01`; all op angles finite).
       - `GAUSSIAN`: `<Z_0> = -0.999408072527684` vs independent 2D Strang referee `-0.999408072527681` (`max_diff = 9.659e-15` on `Air`, `1.099e-14` on `laptop-01`; all op angles finite).
     - **2Q non-commuting TFIM + multi-term coupling (`X_0 + 0.4 Y_1`, `2` rounds, `1e-300 .. 1e200`, `coherent_drift = 0`):**
       - `ERF`: `<H_unit> = -0.647089782985553`, `max_diff = 1.688e-14` (`Air`) / `1.033e-14` (`laptop-01`).
       - `GAUSSIAN`: `<H_unit> = +0.748580521547131`, `max_diff = 2.909e-14` (`Air`) / `3.397e-14` (`laptop-01`).
     - **Exact `s = 0` weight & `|u| = 1e-8` continuity:** `quad_order = 1` matches the analytical referee to `<= 1e-15` across `u in {1e-14, 0.5e-8, 0.999e-8, 1.001e-8, 2e-8}` (`|E(1.001e-8) - E(0.999e-8)| <= 1e-15`) and for `GAUSSIAN`.
     - **Overflow / `drift_steps` guards:** subnormal `alpha = 1e-308` (`smax = +Inf`) fails cleanly with `HYQ_E_ARG` (`NULL` circuit); `tau / ds = 4e10` builds cleanly when `coherent_drift = 0` and fails cleanly with `HYQ_E_MEMORY` (`NULL` in `hyq_dqe_lindblad_new`) when `coherent_drift = 1` (both at `4e10` and `tau / ds = +Inf`), with zero UBSan traps.

3. **`NIT-01` (`HYQ_DQE_EVAL_BATCH_ALL` sticky mid-batch `converged`) — `RESOLVED`:**
   - `alg/src/dqe.c:799` sets `if (s->sched != HYQ_DQE_EVAL_PROGRESSIVE) s->converged = s->tol > 0.0 && s->hits >= s->stall;`.
   - Verified in `probe_nits`: mid-batch plateau followed by uphill jump (`converged == 0`, `hyq_dqe_circuit(-1)` returns lowest-energy checkpoint `k = 2`) or steep downhill drop (`converged == 0`), plateau ending at final checkpoint (`converged == 1`), 1-hit tail at `stall_rounds = 2` (`converged == 0`), `FINAL_ONLY` (`converged == 0`), and `PROGRESSIVE` early-stop (`4` requests, `converged == 1`).

4. **`NIT-02` (`dq_bind_init` `-0.0` signbit canonicalization) — `RESOLVED`:**
   - `alg/src/dqe.c:182` canonicalizes `if (op.a[k].shift == 0.0) op.a[k].shift = 0.0;` alongside `hyq_owned_circuit_new`'s `scale = 0.0` scrub.
   - Verified in `probe_nits` across `HYQ_RX`, `HYQ_PRX`, and `HYQ_U3` (constant and bound `-0.0` combinations) in both Mode A and Mode B: `signbit == 0` on all `shift` and `scale` slots `a[0..2]`, and content-hash `id` matches `+0.0` inputs identically.

5. **`NIT-03` (`include/hyq/dqe.h` prerequisite on `build/header_check.stamp`) — `RESOLVED`:**
   - `Makefile:199` includes `include/hyq/dqe.h`; dry-run `make -n -W include/hyq/dqe.h build/header_check.stamp` triggers the C99/C++17 header check loop cleanly.

