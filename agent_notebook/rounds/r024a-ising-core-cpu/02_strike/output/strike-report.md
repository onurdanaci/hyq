# r024a strike report — qising core CPU (`QISING_ABI = 1`)

Author: Claude Opus (Hitman). Code commits: `543c151` (original), then `5ff778e` + `2c28518` (fixes for Carbon's `FAIL` audit; see [Audit response](#audit-response-carbon-fail-at-543c151)), then `ddbb73a` (fixes for `RE-AUDIT #1`; see [Re-audit response](#re-audit-1-response-carbon-fail-at-2c28518)). Auditor: Carbon (`03_polemos`); this stage does not audit itself.

## What was delivered

| Path | Content |
|---|---|
| `include/qising/core.h` | Public C99 ABI. Includes `<stddef.h>` and `<stdint.h>` only. `struct_size` + explicit `reserved` padding; LP64 sizes static-asserted (options 152, hw_schedule 56, hardware_graph 80, gpu_info 304, sampleset 80). |
| `ising/src/bqm_hubo.cpp` | Upper COO + symmetric CSR IR; `topology_hash` over `(n, row_ptr, col_ind)` only (Trap #49); lossless QUBO↔Ising with exact `offset_E0` (Neumaier sums); duplicate/diagonal merge (`x²=x`, `s²=1`); HUBO IR; Rosenberg quadratization (`penalty_safety <= 0` → `QISING_E_ARG`); context, last_error(NULL) guard, QPU-callback registration (validated deep copy); embedding stub (`E_UNSUPPORTED`). |
| `ising/src/presolve_qpbo.cpp` | Boros–Hammer–Sun roof duality: posiform implication network, Dinic max-flow (iterative DFS), symmetrized residual, strong persistency (reachable from S) + weak persistency (iterative Tarjan SCC, self-complementary components skipped). Exact fold-back of the fixed part into `offset_E0`; `M == 0` and `n_rem == 0` short-circuits. |
| `ising/src/samplers_cpu.cpp` | `CPU_SA` (auto β ladder from 64 random states, 5th/95th percentile |ΔE|; O(deg) local fields), `TABU` (OPTIMIZE only; MST2-style restarts, aspiration), `CPU_SQA_PIMC` (Swendsen–Wang worldline segments + Metropolis at β/P; `P == 1` → classical). `SAMPLE_DIST` uses chains with burn-in/thin and strictly bypasses presolve and polish. Native k-local HUBO sampling in `SAMPLE_DIST`; OPTIMIZE goes through Rosenberg, then a native HUBO polish. Energies are always recomputed exactly on the caller's original model. |
| `ising/src/gpu_stub.c`, `qising_gpu_iface.h` | Hidden C interface for r024c; the stub returns `QISING_E_UNSUPPORTED`, and the probe reports `available = 0`. |
| `ising/src/qising.map`, `ising/Makefile`, `ising/CMakeLists.txt` | Standalone build. Only `qising_*` is exported: a GNU version script on Linux and `-exported_symbol,_qising_*` on macOS. `exports-check` counts every defined symbol type, including weak `W`/`V`. |
| root `Makefile`, root `CMakeLists.txt` | Appended `qising`, `test-qising`, `test-qising-ubsan`, `test-qising-asan`, `qising-header-check` and `add_subdirectory(ising)`. libhyq targets untouched. |

Firewall: zero edits to `include/hyq/`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`, `cal/` and `py/hyq/`. No `hyq/*`, `Python.h` or third-party includes. `HYQ_ABI` remains 3. `_tools/check_boundaries.py` → `pass`.

## Kill gates (brief §3) — measured

All gates are in `ising/tests/test_ising_core.c`: **480 passed, 0 failed** at `543c151`, **516 passed, 0 failed** at `2c28518`, and **542 passed, 0 failed** at `ddbb73a` on every host and build.

| # | Gate | Brief tolerance | Measured |
|---|---|---|---|
| 1 | Brute-force 2ⁿ ground-state parity, including `offset_E0`: frustrated Ising n=18 and QUBO n=14 across SA, TABU and SQA; HUBO d∈{3,4} (native + Rosenberg, `min_y` equality); `penalty_safety <= 0` → `E_ARG` | exact | exact (`==` on energies) |
| 2 | QPBO tests: a planted autarky is fixed (h₃=40 → −1, h₇=−40 → +1); 60 random persistency + fold-back trials; 2500 degenerate integer/zero-field instances; `n_rem == 0` (E = −14); `M == 0`; `vars_fixed_presolve == 0` in `SAMPLE_DIST` | exact | exact. A stress run outside the suite: 20,000 random instances vs brute force → 0 persistency violations. |
| 3 | SQA-PIMC `SAMPLE_DIST` TVD vs exact diag(e^{−βH})/Z (Jacobi), 6Q TFIM, P=32, 160k reads | < 0.02 | Γ=0: 0.0050 · Γ=0.5: 0.0048 · Γ=2.0: 0.0083 · P=1: 0.0056 · Γ=1e−300: 0.0054 · NaN: 0 |
| 4 | SA `SAMPLE_DIST` KL at N=12, β=0.7, 400k reads; `greedy_polish=1` has no effect (memcmp) | < 0.02 | 0.00376; memcmp identical |
| 5 | Bitwise identity at `OMP_NUM_THREADS` = 1/4/16 (`digest-check`) | identical | one digest per host: Macs `21208e56de9a7947`, laptop-01 `cbb42c61b8d5cefd` |
| 6 | Builds and sanitizers on three hosts; boundaries; links | clean | see the fleet table below |

Extra gates beyond the brief:
- native-HUBO `SAMPLE_DIST` TVD, spin 0.0088 and binary 0.0109 (250k reads);
- power-of-two scale invariance (2^±600) for SA, TABU, SQA and QPBO. **Correction:** at `543c151` this held only for the instances tested; it did not cover subnormal or multi-scale models (Carbon BLOCKER-1/2). The general claim is made only from `2c28518` on, backed by the gates in the audit response;
- full ABI misuse surface: struct_size, reserved, NaN, TABU in `SAMPLE_DIST`, CUDA/EXT/KRYLOV → `E_UNSUPPORTED`, and a 1e308+1e308 merge → `E_NUMERIC`. **Correction:** at `543c151` only the merge was guarded; energies, exports and samples that overflow could still return `QISING_OK` with ±Inf/NaN (BLOCKER-2). Fixed in `5ff778e`.

## Fleet runs (dispatched at `543c151`)

| Run | Host / toolchain | Steps | Result |
|---|---|---|---|
| [air](../../../../../runs/20261227T094940Z-local-qising-core-air/CONTEXT.md) | Air, Apple clang | clean, test (+header, exports, digest), test-ubsan, root `qising-header-check` | pass, 13.0 s |
| [laptop-01](../../../../../runs/20261227T094940Z-laptop-01-qising-core-laptop01/CONTEXT.md) | gcc 11.4 + OpenMP, 16 cores | clean, test, test-ubsan, test-asan (ASan + UBSan + LSan), standalone CMake build + test + `nm -D` (only the `QISING_1` version node besides `qising_*`) | pass, 28.0 s |
| [laptop-02](../../../../../runs/20261227T094940Z-laptop-02-qising-core-laptop02/CONTEXT.md) | Apple clang 21 | clean, test, test-asan (ASan + UBSan) | pass, 12.9 s |

Pre-flight on scratch copies: laptop-01 gcc at -O0, -O1, -O2 and -O3 built without warnings under `-Werror`. Wall time of a full test run on Air: ~1.9 s.

## Mutation testing (scratch harness, not committed)

**Killed: 24 mutants.**
- QPBO: `fold_twice`, `qpbo_drop_antiferro`, `qpbo_strong_flip`, `qpbo_weak_flip`, `qpbo_no_selfcomp`.
- SQA: `sqa_pbond_tanh`, `sqa_dist_argmin`, `sqa_cluster_beta`.
- `SAMPLE_DIST` bypass: `dist_polish`, `presolve_in_dist`.
- SA: `sa_metro_2beta`.
- HUBO: `hubo_bin_delta`, `hubo_spin_delta`, `hubo_dist_quadratize`.
- Rosenberg: `ros_small_penalty`, `ros_spin_sign`, `ros_penalty_zero_guard`.
- IR and energy: `qubo_half`, `hash_no_ci`, `diag_drop`, `energy_no_offset`, `export_qubo_lin`, `spin_hubo_parity`.
- Threads: a thread-keyed RNG mutant (laptop-01, killed by `digest-check`).

Three survivors led to new tests that now kill them:
- `qpbo_weak_flip` → the 2500 degenerate-instance test;
- `ros_penalty_zero_guard` → the zero-coefficient cubic penalty test;
- `hash_no_ci` → the same-degree-sequence hash test.

**Equivalent survivors (documented, not killable by a black-box test):**
- `qpbo_no_sym`: drops the residual symmetrization. The fixings changed in 16 of 200k random instances, and every one of the 16 remained a correct persistency under both variants. Symmetrization is kept because Boros–Hammer guarantee weak persistency for the symmetrized residual.
- `sqa_p1_as_ring`: a one-slice ring is exactly classical Metropolis.

## Honesty: what was NOT tested

- No CUDA (`CUDA_BSB`/`DSB`/`PT` go to the stub and return `E_UNSUPPORTED`; that is r024c). `EXT_PHYSICAL_QPU` sampling is not wired: callback registration is validated, but sampling returns `E_UNSUPPORTED` (r024d). Embedding is a stub (r024d). `REF_KRYLOV_FP64` returns `E_UNSUPPORTED` (r024b).
- CMake was built and tested on laptop-01 only. The Macs have no CMake, so the CMake macOS `exported_symbol` path is untested; the Makefile macOS path is tested.
- Air has no ASan (Trap #23); there it ran UBSan only. LSan ran on laptop-01 only (Apple clang has no LSan).
- Bitwise identity is claimed within a host across thread counts, not across hosts: digests differ between macOS libm and glibc libm.
- No ALICE/DelftBlue runs (not required by the brief). No performance or throughput gates; timings are wall-clock for the full suite only.
- No 32-bit or Windows builds. The struct layouts are asserted for LP64 only.

## Audit response (Carbon `FAIL` at `543c151`)

Carbon's [audit](../../03_polemos/output/audit.md) reported 2 BLOCKER, 1 MEDIUM and 1 NON-BLOCKING finding. All four are fixed. The new tests were also run against the old `543c151` library: **16 checks fail there**, reproducing every finding (399 multi-scale persistency violations, NaN/Inf energies, `fx = 1 1` on Carbon's subnormal instance).

| Finding | Fix (`ising/src/…`) | Regression gate (`tests/test_ising_core.c`, `test_audit_r024a`) |
|---|---|---|
| **BLOCKER-1** QPBO persistency on subnormal / multi-scale models | `presolve_qpbo.cpp`: capacities scaled by `frexp`/`ldexp` (exact, no `1/M`). Each arc gets its own threshold, 64·ε·cap. Arcs with 0 < rs ≤ threshold are "dust" and are handled conservatively. Strong stage: fix `+` only if lit⁺ ∈ R (dust closed) and lit⁻ ∉ R′ (dust open). Weak (SCC) stage: stands down if dust lies among the free literals, or **if any free literal is in R′** (`2c28518`). | Carbon's subnormal instance; 150 integer models at 2^-1070 must give QPBO output identical to the unscaled model; Carbon's multi-scale instance; 400 models with a 2^50 field (0 violations); a 4000-model multi-scale battery (weights 2^0..2^69 plus exact-cancellation multiples); two hard-coded dust instances. |
| **BLOCKER-2** silent ±Inf/NaN with `QISING_OK`; subnormal β = NaN | `qising_internal.hpp`: `KSum` is sticky on overflow. `bqm_hubo.cpp`: energies are summed in 2^-e units and rescaled; `eval_energy` (BQM and HUBO) and `export_qubo` (including 4J) return `E_NUMERIC`. `samplers_cpu.cpp`: models run on 2^-e-scaled copies (β·2^e, Γ·2^-e). β is clamped to `DBL_MAX`, and the ladder uses log space when the β ratio overflows. Read-out energies that are not finite return `E_NUMERIC` (BQM and native HUBO). | 1e308 BQM: E(+,+) → `E_NUMERIC`, E(−,−) = −1e308 exactly, export → `E_NUMERIC`, SA optimum −1e308. 1e308 HUBO; a 0.6e308 4-cycle (only 4J overflows); −inf optimum on BQM, HUBO and HUBO `SAMPLE_DIST` → `E_NUMERIC`. SA, TABU and SQA at 2^-1070 give identical samples and the exact optimum. The 1e-200..1e200 ladder still anneals, and its top β stays finite (a 2^-1000 gap stays thermal: 140 < count at min < 260 of 400; the mutant gives 400/400). SQA `SAMPLE_DIST` chain is identical under H·2^-40, β·2^40, Γ·2^-40. |
| **MEDIUM-1** TABU/SQA comparisons include `offset_E0` | TABU and SQA compare offset-free energies in model units. | TABU samples are bitwise identical at offset 1e17; SQA (Γ_end = 0.8, polish off) is bitwise identical at offset 1e20. |
| **NON-BLOCKING-1** CMake `nm` check never failed; overstated claims | The laptop-01 run command now counts extra symbols and fails unless the count is zero: `X=$(nm -D --defined-only … \| awk 'NF>=3' \| grep -v ' qising_' \| grep -v QISING_1 \| wc -l); [ $X -eq 0 ]`. It prints `extra-symbols=0`. The 2^±600 and 1e308 claims above are corrected in place. | — |

**A second defect, found during this response.** The first fix push (`5ff778e`) passed on both Macs but **failed on laptop-01**: the [failed run](../../../../../runs/20261227T104209Z-laptop-01-qising-fix-laptop01/CONTEXT.md) found 1 violation in the new multi-scale battery. Apple clang on arm64 contracts a·b+c into FMA, so the two platforms generate and round differently. Probing with more seeds on Air also found the bug: an ordinary O(1)-weight model with dust only on S/T arcs. Its trace:
- The strong stage correctly left all 8 spins undecided.
- The SCC stage then fixed all 8 spins to the **anti**-ground state (−40.38 vs −50.38). It ignored dust arcs touching S/T, and SCC assignment is valid only when the free literals are cut off from S.

`2c28518` adds the R′ guard and hard-codes the instance as a regression. Result: 0 violations in 360k multi-scale models (9 seeds) on Air and 160k on laptop-01, plus 40k in the earlier stress harness. Fixed totals drop by 0.17–0.19% vs `5ff778e` (3 seeds × 40k).

### Fleet runs at `2c28518` (fixes)

| Run | Host / toolchain | Steps | Result |
|---|---|---|---|
| [air](../../../../../runs/20261227T104820Z-local-qising-fix2-air/CONTEXT.md) | Air, Apple clang (working tree; also builds the uncommitted r024b sources, hence 40 exports + `test_ising_solvers`) | clean, test, test-ubsan, root `qising-header-check` | pass: core 516/0, digest `21208e56de9a7947` |
| [laptop-01](../../../../../runs/20261227T104820Z-laptop-01-qising-fix2-laptop01/CONTEXT.md) | gcc 11.4 + OpenMP | clean, test, test-ubsan, test-asan (+LSan), CMake build + test + **negated** `nm -D` check | pass: 516/0 in all four builds, `extra-symbols=0`, digest `cbb42c61b8d5cefd` |
| [laptop-02](../../../../../runs/20261227T104820Z-laptop-02-qising-fix2-laptop02/CONTEXT.md) | Apple clang 21 | clean, test, test-asan | pass: 516/0, digest `21208e56de9a7947` |

Per-host digests are unchanged from `543c151`. The fixes leave every integer-scale test instance bitwise identical.

### Mutation testing of the fixes (scratch harness)

The original battery was re-run, with patterns updated where the code had moved: all original mutants are still killed except `qpbo_no_sym`, the documented equivalent survivor. There are also 19 new mutants on the fix code:

| Result | Mutants |
|---|---|
| Killed | `ksum` → `energy_unscaled`; `model_unscaled`, `beta_unscaled`, `gamma_unscaled`, `tabu_offset`, `ladder_nolog`, `qpbo_global_thr`, `scaled_inv` (1/2^e instead of ldexp), `export_noguard`, `sample_noguard_bqm`, `sample_noguard_hubo`, `weak_no_rprime`, `energy_no_offset` |
| Survived: conservative margin | `dust_strong` (R′ := R) fixes ~0.4% more variables and shows 0 violations in 40k multi-scale models, so dust-open reachability is a safety margin with no witness instance. `dust_weak` (drop the dust-among-free stand-down) shows 0 violations in 360k once the R′ guard is in place; it is kept as defence in depth. |
| Survived: equivalent at the ABI | `ksum_nonsticky`: a non-sticky sum yields NaN instead of ±Inf, and both are non-finite and map to `E_NUMERIC`. |

### Still NOT tested (added)

- QPBO safety on multi-scale models is shown by randomized brute force (n ≤ 11) and by the hard-coded instances, not proven. The dust threshold of 64·ε·cap is a bound per augmentation count that is assumed, not derived.
- Exact-arithmetic max flow is not implemented. When dust leaves the residual order uncertain, the presolve gives up fixings instead.

## Re-audit #1 response (Carbon `FAIL` at `2c28518`)

Carbon's [re-audit](../../03_polemos/output/audit.md) reported 2 BLOCKERs. Both are right: the `5ff778e` scaling was a **global** shift keyed to the largest coefficient. That flushed small terms in unrelated components, and β·2^e was clamped to `DBL_MAX`. Both are fixed in `ddbb73a`. The new gates fail **10 checks** on the `2c28518` library.

| Finding | Fix | Gate (`test_audit_r024a`) |
|---|---|---|
| **R1** global `ldexp(v, -ex)` flushes 1e-200 next to 1e200 (energies and QPBO) | **Energies** (`bqm_hubo.cpp`, `ESum`): nothing is shifted unless max(\|c\|, \|E₀\|) > 2^960. Even then only the terms ≥ 2^900 are summed in shifted units, and the small terms are summed unshifted. **QPBO** (`presolve_qpbo.cpp`): each connected component over nonzero couplers is scaled by its own power of two to [2^959, 2^960). A component whose own span still leaves a nonzero coefficient below 2^-1000 (span > ~1960 bits) is marked unsafe and none of its spins is fixed. The weak-stage stand-down is now per component. | Carbon's instance: E(GS) = −1e-200 and E(exc) = +1e-200 exactly, QPBO never fixes the maximiser, SA optimum −1e-200. Subnormal 3e-310 next to 1e300 is exact. 300 + 300 block-diagonal unions at 2^600 ⊕ 2^-600 and at 2^990 ⊕ 2^-1000 (1990-bit span, beyond one window): fixings identical to each component alone, 0 violations. A single component spanning ~2000 bits is left unfixed. |
| **R2** `beta_units` `DBL_MAX` clamp (TVD 0.48); `g0 + (g1−g0)·f` = Inf − Inf | `samplers_cpu.cpp`: models shift only outside the exponent window [−960, 960]. β and Γ are `Temp` = m·2^e: β·ΔE is v·ΔE on the fast path (\|e\| < 1000, the same bits as before) and `ldexp(m·ΔE, e)` otherwise. Nothing is clamped. x = βΓ/P is formed from the factors. The auto-ladder computes ln k / q from frexp(q). The ladder runs in log2 space when an end is off the fast path. Γ(f) uses the linear form when it is finite, else the convex combination in the larger exponent. | Carbon's h₀ = 1e307, J₁₂ = −0.001, β = 2000: SA and SQA P(s₁=s₂) vs exact 0.9820 (old 0.4986 / 0.4870). β = 2e300 (2^1058 in model units, factored path), βJ = −0.5: SA and SQA vs exact 0.7311. Quantum regime on the factored path (β 2e300, Γ 2e-300, P = 32) vs exact 2-spin TFIM diag 0.5313. Ladder 1e-310 .. 0.5 over 3 sweeps: the middle sweep is hot, P(down) vs analytic 0.8161. Subnormal model with explicit Γ 1 → 0.5: exact optimum, finite reads. |

Carbon's subnormal Γ = NaN finding was real in the arithmetic, but it was **benign in observable behaviour**: with pb = NaN, `u < pb` is false, so no bond is placed. That is exactly the large-x limit pb → 0, which applies for any Γ ≳ 2^-38 at β ~ 1/max. No black-box gate can tell the two apart. The new code never forms the NaN: the window keeps Γ·2^102 finite, and the convex fallback never computes Inf − Inf.

**Digests are unchanged** (Macs `21208e56de9a7947`, laptop-01 `cbb42c61b8d5cefd`). All shifts are exact powers of two, and the fast path reproduces the old bits for every in-window model.

### Fleet runs at `ddbb73a`

| Run | Host / toolchain | Steps | Result |
|---|---|---|---|
| [air](../../../../../runs/20261227T111419Z-local-qising-fix3-air/CONTEXT.md) | Air, Apple clang (working tree, which includes the uncommitted r024b sources) | clean, test, test-ubsan, root `qising-header-check` | pass: core 542/0 |
| [laptop-01](../../../../../runs/20261227T111419Z-laptop-01-qising-fix3-laptop01/CONTEXT.md) | gcc 11.4 + OpenMP | clean, test, test-ubsan, test-asan (+LSan), CMake + negated `nm -D` | pass: 542/0 in all four builds, `extra-symbols=0` |
| [laptop-02](../../../../../runs/20261227T111419Z-laptop-02-qising-fix3-laptop02/CONTEXT.md) | Apple clang 21 | clean, test, test-asan | pass: 542/0 |

QPBO multi-scale probe outside the suite: 0 violations in 360k models on Air (9 seeds) and 160k on laptop-01; stress harness 200k: 0 violations.

### Mutation testing of the re-audit fixes

| Result | Mutants |
|---|---|
| Killed | `win_off` (global e shift, as before), `temp_nofactor`, `temp_clamp` (DBL_MAX), `sqa_x_unfactored`, `temp_div_wrong`, `ladder_nolog2`, `esum_noshift`, `esum_shiftall` (shift every term), `qpbo_global_shift`, `qpbo_unsafe_off`, `qpbo_comp_skip_global`, `weak_no_rprime`. Original-battery mutants adapted to the new code: `sa_metro_2beta`, `sqa_cluster_beta`, `qpbo_strong_flip`, `qpbo_no_selfcomp`, `hash_no_ci`, `ros_penalty_zero_guard`, `spin_hubo_parity`. All other original mutants are still killed. |
| Survived: equivalent | `win_noup` (no upward shift for subnormal models): `Temp` already absorbs a subnormal 1/q, so this is only a normal-number hygiene margin. `calib_noinv` (ln k / q without frexp): under the window, q never gets small enough to overflow in the tested models. `qpbo_no_sym` (documented earlier). |
| Not built | `gamma_old` (linear Γ formula everywhere): the build fails because the helper becomes unused. Per the NaN analysis above it is benign anyway. |

### Still NOT tested (added)

- Sampler models are still shifted globally when max > 2^960, so a term below ~2^-1000·2^(e−960) in such a model is flushed in the **dynamics**. Reported energies and QPBO are per term / per component and unaffected. A per-component sampler scaling was not implemented.
- QPBO components with a span > ~1960 bits are left unfixed (conservative): that is correct, but no fixing is attempted.
