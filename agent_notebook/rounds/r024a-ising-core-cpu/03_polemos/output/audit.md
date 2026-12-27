# Polemos Cold Red-Team Audit — `r024a-ising-core-cpu` (`543c151` / `4c04394`)
**Auditor:** `Gemini Carbon (High)` (`a85197b9`, read-only against repo; probes in `/tmp/polemos_r024a/`)
**Verdict:** **`FAIL`** (`2 BLOCKER`, `1 MEDIUM`, `1 NON-BLOCKING`)

## Passing Baseline Verified
- Sibling firewall: `0` bytes changed in `include/hyq/`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`, `cal/`, `py/hyq/`.
- `include/qising/core.h` includes only `<stddef.h>`/`<stdint.h>`, clean under strict C99 & C++17; `libqising.dylib` exports 28 symbols (100% `_qising_*`).
- `check_boundaries.py`: `pass`; `links.py`: `1416 files, 2805 links, 0 broken`; `0` banned words.
- Air re-run: `test_ising_core` + `test_ising_core_ubsan` `480/0`, `OMP 1/4/16` digest `21208e56de9a7947`.
- `218/224` independent UBSan probes passed (`struct_size`, LP64 layout, duplicate merging, QUBO↔Ising bijection, ASLR-invariant `topology_hash`, Rosenberg `penalty_safety <= 0`, 3,000-graph $O(1)$ QPBO, `SAMPLE_DIST` bypass, `CPU_SQA_PIMC` 6Q TFIM TVD `0.0061–0.0094`, native 6Q degree-4 HUBO TVD `0.0074–0.0089`, `gpu_stub.c`).

## `BLOCKER` Findings (Must Fix)

1. **`[BLOCKER-1]` `ising/src/presolve_qpbo.cpp:57-95,119,134-137,144,163,169,190-245` — QPBO persistency violations on subnormals & multi-scale models:**
   - **Subnormal `1.0 / M` overflow (`:60,82-92,136`):** At `M = 1e-320` or `2^-1050`, `1.0 / M = +Inf` -> Dinic `res -= f` produces `NaN` -> Tarjan SCC fixes every variable to `+1` (`h={+10,-1}*1e-320, J=-5e-320`: returns `fx=[+1,+1], E=+3.99996e-320` instead of `[-1,-1], -1.39998e-319`).
   - **Global threshold `64 * DBL_EPSILON * M` (`:59,119,144,169,206`):** When `h_0 = 1e15`, `O(1)`–`O(10)` arcs fall under cutoff (`14.21`):
     - Weak persistency flips `s_1..s_8` to maximizer (`+16.0` energy error, `n_rem = 0`).
     - Strong persistency on connected `h={1e15,-20,100,100,100}, J_{1,2..4}=-10` fixes `fx[1] = +1` (`+20.0` energy error).
   - **Fix:** Replace `1.0 / M` with per-component `std::frexp`/`std::ldexp` exponent shift (`exp_hi > 900` or `< -900`). Replace global cutoff with per-edge `peak[e]` relative threshold (`thr_sym[e] = 64 * DBL_EPSILON * max(peak[e], peak[mirror[e]])`), and skip assigning any weak-persistency SCC touching sub-threshold nonzero residual dust.

2. **`[BLOCKER-2]` `ising/src/qising_internal.hpp:132-140`, `bqm_hubo.cpp:378-387,415-439,501-510`, `samplers_cpu.cpp:155-164,198-200,307,355,401,526-527,609-613,677-681` — Silent `NaN`/`±Inf` with `QISING_OK` & subnormal `beta = NaN`:**
   - `KSum::add` turns `+Inf` overflow into `(+Inf)+(-Inf) = NaN`.
   - On `h={1e308,1e308}, J_01=1e308` (or HUBO `{1e308,1e308}`): `eval_energy`, `export_qubo`, `sample_bqm`, `sample_hubo` return `QISING_OK` with `NaN`/`+Inf` (`std::min(INFINITY, NaN) == INFINITY`!).
   - At subnormal scale (`1e-320` / `2^-1050`), `calibrate()` yields `lo = hi = +Inf`, `ratio = NaN`, running SA sweeps with `beta = NaN`; `beta_min=1e-200, beta_max=1e200` overflows `bmax/bmin`.
   - **Fix:** Guard `if (!std::isfinite(t)) { s = t; c = 0.0; return; }` in `KSum::add`. Check `isfinite` on every computed energy/exported coeff and return `QISING_E_NUMERIC`. Exponent-normalize `BqmModel`/`HuboModel` spin dynamics by `2^{-exp_s}` (`frexp`), interpolate `beta` in log-space `exp(lb0 + f*(lb1-lb0))`, interpolate `gamma` via `(1-f)*g0 + f*g1`, and guard `gamma == 0.0 => x = 0.0`.

## `MEDIUM` Finding

1. **`[MEDIUM-1]` `ising/src/samplers_cpu.cpp:49,77,246-274,360-366` — `CPU_TABU` & `CPU_SQA_PIMC` include `offset_E0` in internal comparisons:**
   - At `offset = 1e17`, `CPU_TABU` degrades from `-21.1529` to `-16.0000` (`+5.15` worse); at `offset = 1e20`, `CPU_SQA_PIMC` picks slice `0` (`-42.0 -> -40.375`).
   - **Fix:** Add offset-free `spin_energy(s)` on `BqmModel`/`HuboModel` and use it inside `tabu_read` and `sqa_read`; keep full `E_0` at final sampleset energy computation.

## `NON-BLOCKING`
- **`[NON-BLOCKING-1]`:** Fix the inline CMake symbol-export check in `laptop-01` run record (missing negation on `grep -v ' qising_'`). Note `2^±600` / `1e308` merge claims in `strike-report.md:36-37` overstated relative to `BLOCKER-1`/`BLOCKER-2`.
