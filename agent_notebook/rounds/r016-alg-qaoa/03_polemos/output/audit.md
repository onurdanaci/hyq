# `r016-alg-qaoa` — Cold `03_polemos` Audit Report (`6abb182`)

- **Audited Commit:** `6abb182` (`c01fda4..6abb182`, strike by Claude Opus Hitman)
- **Auditor:** Carbon (High) `03_polemos` (`732c349b`) + Fleet Verification by `Helium Fleet Runner` (`748c075e`)
- **Verdict:** **`FAIL`** (`1 BLOCKER`, `1 MEDIUM`, `4 NON-BLOCKING`)

---

## 0. Three-Host Fleet Verification Baseline (`6abb182`)

Clean `git archive 6abb182` at `/tmp/hyq_r016_audit` (**zero** edits to frozen `HYQ_ABI = 3` headers or existing `core/`/`compile/`/`sim/`/`opt/`/`cal/` sources):

| Host | Toolchain / Sanitizers | `make test` | `test_alg` (incl. `test_qaoa`) | `test_cal` | `test_sim` | `test-py` | `test_qaoa.py` |
|---|---|---|---|---|---|---|---|
| **Air** (local) | Apple Clang 15, UBSan | `pass` | `4778/73/95/202/213` + **`583/0`** (UBSan `583/0`) | `517/0` (`16.92 ms`) | `48,552/0` | `149/0` | **`43/0`** |
| **`laptop-01`** | GCC 11.4 + OpenMP, ASan+UBSan+LSan | — | `4778/73/95/202/213` + **`583/0`** (ASan `583/0`) | — | — | `149/0` | **`43/0`** |
| **`laptop-02`** | AppleClang 21, ASan+UBSan | — | `4778/73/95/202/213` + **`583/0`** (ASan `583/0`) | — | — | `149/0` | **`43/0`** |

- **`M_8` Max-Cut:** `p=2` ratio **`0.9473`** (Python `0.9299`), `p=3` ratio **`0.9859`** (vs `p=0`/uniform `0.5862`), optimal cut `-9.6` decoded.
- **Exact Cover (`p=3`, unique `z*=75, C=0`):** decoded under **both** `MIXER_X` (`4.2965` vs uniform `10.0`) and `MIXER_XY_RING` (`6.5276` vs uniform `7.8571`).
- Symbol visibility (`nm -gU` exports exclusively `hyq_qaoa_options_init`, `hyq_qaoa_new`, `hyq_qaoa_eval_cost`), `check_boundaries.py` (`pass`), `links.py` (`799 files, 1,472 links, 0 broken`), and Python Trap #38/#47 guards all pass.

---

## 1. Findings Requiring Re-Strike #1

### `BLOCKER-01` — Unchecked `2.0 * coeff` scale overflow & bound gate-angle (`2*c*gamma_l`, `2*beta_l`) overflow collapse shot-mode runs to `|11...1>` with `HYQ_OK`
- **Locations:** `alg/src/qaoa.c:171, 181, 355, 375, 415-417`
- **Root Cause:**
  1. `hyq_qaoa_new` checks only `isfinite(mt[i].coeff)`, while `qa_emit` emits `sc = 2.0 * coeff` (`|coeff| > DBL_MAX / 2` yields `scale = +-INFINITY`).
  2. `qa_next` checks only `isfinite(theta[i])`, not `(2*c) * gamma_l` or `2.0 * beta_l`. Overflowing `scale * theta = +-Inf` poisons `cos/sin(+-Inf) = NaN` in `RefStatevector` / `NoiselessSim`, turning the Z-basis sampling CDF into `[NaN, ..., NaN, 1.0]` and collapsing **100% of shots to `|11...1>`** with `var = 0.0`, **`HYQ_OK`, `converged = 1`, `error = 0.0`**!
- **Live Reproducer (`6abb182`):**
  - `H = -Z_0` at `gamma = 0.0, beta = 9e307` (`100` shots): BOTH `RefStatevector` and `NoiselessSim` silently return `best_expected_cost = +1.0, best_bitstring = 1, error = 0.0, converged = 1` (exact `<H> == 0.0`!).
  - `H = 1e308 * Z_0`: `RefStatevector` silently returns `-1e308, z=1`; `NoiselessSim` fails with `HYQ_E_ARG`.
- **Required Fix (`alg/src/qaoa.c`):**
  1. Reject `!isfinite(2.0 * mt[i].coeff)` during `hyq_qaoa_new` (returning `NULL`) and store `s->max_sc = max_t fabs(2.0 * s->terms[t].coeff)`.
  2. Add `qa_theta_ok(s, th)` checking `isfinite(th[l]) && (s->nterm == 0 || isfinite(s->max_sc * th[l]))` and `isfinite(th[p+l]) && (s->o.mixer_kind != HYQ_QAOA_MIXER_X || isfinite(2.0 * th[p+l]))` on both `s->th_best` (`line 171`) and every asked point (`line 181`), failing with `HYQ_E_NUMERIC`.

### `MEDIUM-01` — Heap pointer `(uintptr_t)s` mixed into `s->circ.id` breaks cross-process (ASLR) & multi-handle replay under `NoisySim` Pauli twirling
- **Location:** `alg/src/qaoa.c:424` (`uint64_t h = qa_h64(0x9A0AULL, (uint64_t)(uintptr_t)s);`)
- **Live Reproducer (`6abb182`):** Two identical Python subprocesses running `QAOA(2, H, opt, depth_p=1, seed=42)` on `NoisySim(pauli_twirl_2q=1, twirl_samples=2, seed=99)` returned **`-0.6437636350432514`** vs **`-0.6037414988063763`** because `twirl_inst` (`sim/src/hyq_sim.cpp:1036`) keys on `it.circuit->id`.
- **Required Fix (`alg/src/qaoa.c:424`):** Replace `(uint64_t)(uintptr_t)s` with `opts->seed` (`uint64_t h = qa_h64(0x9A0AULL, opts->seed);`) so `s->circ.id` is both Trap #35 collision-free and ASLR-invariant.

---

## 2. Non-Blocking Notes (`NON-BLOCKING-01..04`)
1. `NON-BLOCKING-01` (`py/tests/test_qaoa.py:127-134`): consider adding Python `MIXER_X` Exact Cover, `run_python_loop(q, be)`, and `rep.to_json()` (`allow_nan=False`) checks.
2. `NON-BLOCKING-02` (`alg/src/qaoa.c:82`): guard `em ? em : "unknown"` before `snprintf(..., "%.150s", em)` in `qa_opt_fail`.
3. `NON-BLOCKING-03`: strike run records stamped parent `c01fda4`; future runs should stay self-contained.
4. `NON-BLOCKING-04` (`py/hyq/algorithms.py:448`): note `best_bitstring` exactness for `nqubits <= 53` in `QAOA.unpack` docstring (matching `include/hyq/qaoa.h:35`).

---

## 3. Re-Strike #1 Pass Gate
Fix `BLOCKER-01` and `MEDIUM-01` strictly inside `alg/src/qaoa.c` (plus regression tests in `alg/tests/test_qaoa.c` and/or `py/tests/test_qaoa.py` covering `|coeff| = 1e308`, `beta = 9e307` on `RefStatevector` & `NoiselessSim`, and cross-process/multi-handle Pauli-twirled `NoisySim` bitwise replay). Zero edits to frozen `HYQ_ABI = 3` headers. Re-verify across Air (UBSan), `laptop-01` (GCC+OMP+ASan+UBSan+LSan), and `laptop-02` (AppleClang+ASan+UBSan).

---

## 4. Candidate Traps for `_shared/traps.md` (`04_aufhebung`)
- **Candidate Trap #48:** Unchecked `2 * c * theta` gate-angle overflow triggering silent `NaN`-CDF `|11...1>` shot collapse (`HYQ_OK`, `converged = 1`, `error = 0.0`).
- **Candidate Trap #49:** Mixing `(uintptr_t)self` into content-hashed `hyq_circuit.id` leaking ASLR heap addresses into `NoisySim` Pauli-twirl RNG.


---

## RE-AUDIT #1 (`fdbfd33` / code `55b23b2`) — **`PASS`**

- **Audited Commit:** `fdbfd33` (`7476391..fdbfd33`, code `55b23b2`, re-strike #1 by Claude Opus Hitman)
- **Auditor:** Carbon (High) `03_polemos` (`732c349b`) + Fleet Verification by `Helium Fleet Runner` (`748c075e`)
- **Verdict:** **`PASS`** (`BLOCKER-01`, `MEDIUM-01`, and `NON-BLOCKING-01..03` resolved; `NON-BLOCKING-04` accepted as documented; `0` new defects)
- **Frozen Surface & Hygiene:** `git diff c01fda4..fdbfd33` across `include/hyq/{core,device,opt,compile,sim,alg,cal}.h`, `py/hyq/_abi.py`, and `core/`/`compile/`/`sim/`/`opt/`/`cal/` is **`0` lines**. `nm -gU` exports exclusively `_hyq_qaoa_options_init`, `_hyq_qaoa_new`, `_hyq_qaoa_eval_cost`. `_tools/check_boundaries.py` (`pass`), `_tools/links.py` (`810 files, 1484 links, 0 broken`).

### Three-Host Fleet Verification Matrix (`fdbfd33`, clean `git archive` at `/tmp/hyq_r016_restrike1`)

| Suite | Air (macOS, UBSan only) | `laptop-01` (Ubuntu, GCC 11.4+OMP, ASan+UBSan+LSan) | `laptop-02` (macOS, AppleClang 21, ASan+UBSan) |
|---|---|---|---|
| `make test` (core rel+UBSan, ctypes, boundaries) | **PASS** (exit `0`) | **PASS** (exit `0`) | **PASS** (exit `0`) |
| `make -C alg test` (`vqls`/`vqe+skqd`/`rtqkls`/`hhl`/`qkernel`) | `4778/0`, `73/0`, `95/0`, `202/0`, `213/0` | `4778/0`, `73/0`, `95/0`, `202/0`, `213/0` | `4778/0`, `73/0`, `95/0`, `202/0`, `213/0` |
| `test_qaoa` (release) | **`591/0`** | **`591/0`** | **`591/0`** |
| `test_qaoa` (sanitized) | **`591/0`** (UBSan) | **`591/0`** (ASan+UBSan+LSan) | **`591/0`** (ASan+UBSan) |
| `make -C cal test` | **`517/0`** (`8.2 s`) | **`517/0`** (`16.9 s`) | **`517/0`** (`24.8 s`) |
| `make -C sim test` | **`48552/0`** | **`48552/0`** | **`48552/0`** |
| `make test-py` (`test_py_bindings.py`) | **`149/0`** | **`149/0`** | **`149/0`** |
| `py/tests/test_cal.py` | **`67/0`** | **`67/0`** | **`67/0`** |
| `py/tests/test_qaoa.py` | **`59/0`** | **`59/0`** | **`59/0`** |

### Finding Disposition Table

| ID | Original Severity | Re-Strike #1 Fix (`55b23b2` / `fdbfd33`) | Verification & Disposition |
|---|---|---|---|
| **`BLOCKER-01`** | `BLOCKER` | `alg/src/qaoa.c:442-446`: `hyq_qaoa_new` rejects `!isfinite(2.0 * mt[i].coeff)` with `NULL` for every kept non-identity merged term and records `s->max_sc = max_t fabs(2.0 * mt[i].coeff)`. `alg/src/qaoa.c:107-116`: `qa_theta_ok(s, th)` checks `isfinite(g) && isfinite(b)`, `(s->nterm == 0 || isfinite(s->max_sc * g))`, and `(mixer_kind != MIXER_X || isfinite(2.0 * b))` for every layer `l = 0..p-1`, enforced on both `s->th_best` (`line 187`) and every asked batch point (`line 198`) with `HYQ_E_NUMERIC`. | **`RESOLVED` (`PASS`)** — IEEE-754 multiplication monotonicity guarantees every emitted `RZ`/`RZZ`/`RX`/`PAULI_ROT` angle is finite in $O(p)$ per point; no `+-Inf` angle can reach `ref_sim`, `sim`, or `compile`. |
| **`MEDIUM-01`** | `MEDIUM` | `alg/src/qaoa.c:455`: `uint64_t h = qa_h64(0x9A0AULL, opts->seed);` removes `(uint64_t)(uintptr_t)s` while retaining `opts->seed`, `nqubits`, `s->np`, `nops`, every `s->ops[i]` field (`-0.0 -> +0.0` via `qa_hd`), and the `[1, UINT64_MAX - 3]` clamp. | **`RESOLVED` (`PASS`)** — `s->circ.id` is deterministic across OS ASLR subprocesses and across live handles while remaining collision-free across structural changes. |
| **`NON-BLOCKING-01`** | `NON-BLOCKING` | `py/tests/test_qaoa.py:216-237`: added `gate_mixer_x_loop_json()` testing 8Q Exact-Cover under `HYQ_QAOA_MIXER_X` (`z* = 75, C = 0.0`), `run_python_loop` vs `run` bitwise parity, and `Report.to_json()` (`allow_nan=False`). | **`RESOLVED` (`PASS`)** (`test_qaoa.py`: `59/0`). |
| **`NON-BLOCKING-02`** | `NON-BLOCKING` | `alg/src/qaoa.c:82-83`: `const char *em = s->opt->error(s->opt->self);` guarded with `em ? em : "(no message)"`. | **`RESOLVED` (`PASS`)** — verified via custom C `hyq_opt` returning `NULL` from `error()`. |
| **`NON-BLOCKING-03`** | `NON-BLOCKING` | `runs/20261224T154848Z-{laptop-01,laptop-02,local}-restrike1-*/summary.md` all stamp exact tested code commit `55b23b2`. | **`RESOLVED` (`PASS`)**. |
| **`NON-BLOCKING-04`** | `NON-BLOCKING` | Kept documented in `include/hyq/qaoa.h:35` (`exact for nqubits <= 53` per `brief.md` §1 `double` report layout); `py/hyq/algorithms.py` untouched. | **`ACCEPTED` (`NON-BLOCKING`)**. |
| *(New findings)* | — | Audited every emitted op/angle, `s->nterm == 0` constant-cost loop + `HYQ_COUNTS` decode, `Compiler` adjacent-`RX` lowering, `HYQ_COUNTS` / Welford `3 * (0.5 * DBL_MAX)` overflow, and `circ.id` uniqueness. | **`NONE`** (`0` new defects). |

### Carbon Adversarial Probe Summary (`32/32 PASS`)

1. **Exact binary64 `2 * coeff` construction boundary:** `+-0.5 * DBL_MAX` accepted; `+-nextafter(0.5 * DBL_MAX, inf)` and `+-1e308` rejected; duplicate-mask merge overflow rejected; cancelling duplicates accepted; identity offset `[(0, 0, 1e308)]` accepted (`<H_C> == 1e308`).
2. **Runtime gate-angle boundary probes (`RefStatevector`, `NoiselessSim`, `Compiler + NoisySim`):** `coeff = 0.5 * DBL_MAX, |gamma| <= 0.5` clean; `MIXER_X` at `beta = 0.5 * DBL_MAX` clean; `beta = nextafter(0.5 * DBL_MAX, inf)` fails with `HYQ_E_NUMERIC (-3)` on both `RefStatevector` and `NoiselessSim`; dropped zero term with `gamma = DBL_MAX` accepted; `MIXER_XY_RING` at `beta = DBL_MAX` clean across `RefStatevector`, `NoiselessSim`, and `Compiler(pauli_twirl_2q=1) + NoisySim(PTM_PAULI)`; adjacent `RX(2*beta_0), RX(2*beta_1)` at `beta = [8e307, 8e307]` clean across all 4 noisy engines (`PTM_PAULI`, `SUPEROP_2N`, `DENSITY_MAT`, `TRAJECTORIES`).
3. **Custom C `hyq_opt` vtable & post-failure state-machine probes:** 4-point `ask` batch with overflowing point 3 rejected with `HYQ_E_NUMERIC (-3)` before issuing any request, sticky across `next()`/`feed()`/`report()`; `opt->best` overflow rejected before final sampling; `opt->error() == NULL` formats `"(no message)"` cleanly.
4. **Classical & sampled sum overflow (`3 * HALF_MAX`):** `qaoa_eval_cost` returns `+inf` (never `NaN`); `HYQ_COUNTS` decode & shot-mode reject with `HYQ_E_NUMERIC (-3)` on both `RefStatevector` and `NoiselessSim`; exact mode (`spe = 0` at small angles) matches to 16 digits across both simulators.
5. **`circ.id` uniqueness & cross-process ASLR Pauli-twirled replay:** 17 distinct configs yield 17 distinct `circ.id` values in `[1, UINT64_MAX - 3]`; merged equivalent Hamiltonians share identical `circ.id`; original `MEDIUM-01` reproducer on `synthetic-eagle-14q` reproduces **bitwise identically** across 2 live handles x 2 ASLR subprocesses (`[-0.5914561694797301, -1.0, 0.0, 0.6308441179393043, 1.2460104993403525]`).

### Promoted Traps for `_shared/traps.md` (`04_aufhebung`)
- **Trap #48:** Unchecked `2 * c * theta` gate-angle overflow triggering silent `NaN`-CDF `|11...1>` shot collapse (`HYQ_OK`).
- **Trap #49:** Mixing `(uintptr_t)self` into content-hashed `hyq_circuit.id` leaking ASLR heap addresses into Pauli-twirl RNG.
