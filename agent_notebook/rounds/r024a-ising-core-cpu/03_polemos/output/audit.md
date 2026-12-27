# Polemos `RE-AUDIT #1` — `r024a-ising-core-cpu` (`5ff778e` + `2c28518`)
**Auditor:** `Gemini Carbon (High)` (`a85197b9`, read-only against repo; built from `git archive 2c28518` in `/tmp/polemos_r024a/re_audit1/`)
**Verdict:** **`FAIL`** (`2 BLOCKER`, `0 MEDIUM`, `0 NON-BLOCKING`)

## Verified Closed from `aa269d5`
- **`MEDIUM-1` (`CLOSED`):** Offset-free `BqmModel::energy` / `HuboModel::energy` (`diff_reads = 0/16`, bitwise identical `samples[]` at `E_0 = 1e17` `CPU_TABU` & `E_0 = 1e20` `CPU_SQA_PIMC`).
- **Original `224/224` probes & `516/0` `test_ising_core` (+UBSan):** `KSum::add` sticky non-finite guard, `1e308` `QISING_E_NUMERIC`, uniform `1e-320`/`2^-1050`/`2^-1070` QPBO & samplers, `1e15 + O(1..10)` persistency, `beta_min=1e-200..beta_max=1e200`, `OMP 1/4/16` digest identical, `28` `_qising_*` exports, `0` `hyq` edits, `check_boundaries.py` `pass`.

## Remaining `BLOCKER` Findings (`2`)

1. **`[BLOCKER-R1]` `ising/src/presolve_qpbo.cpp:72-76,95-109` & `bqm_hubo.cpp:187-225` — Global `ldexp(v, -ex)` underflows disconnected/multi-scale `1e-200` terms when `max_abs = 1e+200`:**
   - `presolve_qpbo.cpp:73-75` uses global `frexp(b->max_abs, &ex)` instead of per-component `frexp`/`ldexp`: on disconnected Component A (`J=+1e200, offset=+1e200`) + Component B (`h=+1e-200`), `ldexp(1e-200, -665) == 0.0`, emitting 0 arcs / 0 dust arcs so Tarjan SCC fixes Component B to its **maximizer** (`+8e-200` instead of `-8e-200`).
   - `bqm_hubo.cpp:187-192` unconditionally shifts by `-665` before `KSum::add`, flushing `1e-200` to `0.0` (`E(GS) == E(excited) == 0.0`).
   - **Fix:** (1) In `energy_exp`, shift only when `e > 960` (`return e > 960 ? (e - 960) : 0;`). (2) In `qpbo_fix`, decompose into connected components via BFS on nonzero couplers and run each with its own `M_comp` and minimal window shift `shift` (`[-960, +960]` unshifted; flag `has_underflow_dust` if a >1920-exp-span component still underflows).

2. **`[BLOCKER-R2]` `ising/src/samplers_cpu.cpp:43-51,88-96,211-214,218-224,343-345,393,426-437` — `beta_units` `DBL_MAX` clamp corrupts `SAMPLE_DIST` (`TVD = 0.478`) & `g0 + (g1 - g0) * f` produces `gamma = NaN`:**
   - On `h_0 = +1e307, J_{12} = -0.001` at `beta = 2000.0` (exact `P(s1==s2) = 0.9820`), `ldexp(2000, 1020)` clamps to `DBL_MAX` (**125x too small**): `CPU_SA` gives `0.5069` (`TVD >= 0.4752`), `CPU_SQA_PIMC` gives `0.5039` (`TVD >= 0.4781`, vs `< 0.02` kill gate!).
   - At `max_abs = 1e-320` with explicit `gamma_start=1.0, gamma_end=0.5`, line `393` still evaluates `g0 + (g1 - g0) * f = +Inf - Inf = NaN` on 100% of sweeps.
   - **Fix:** (1) Minimal window shift in `BqmModel`/`HuboModel` (`[-960, +960]` unshifted). (2) Represent `beta` and SQA `gamma` as factored `struct Fp2 { double m; int e; };` (`std::ldexp(beta.m * d, beta.e + e_model)` and `std::ldexp((beta.m * gamma.m) / P, beta.e + gamma.e)`, zero `DBL_MAX` clamp!). (3) Convex `gamma` interpolation `(1.0 - f) * g0 + f * g1` in physical/`Fp2` units (never `Inf - Inf`).
