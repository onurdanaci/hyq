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
