# r003 · `03_polemos` Cross-Vendor Audit (`sim/`)

## RE-AUDIT #2 (2026-12-23, commit `78e0dfc`) — **PASS**

**Auditor:** Carbon (High) + Orchestrator (Neon) · **Target:** Claude Opus Hitman re-strike 2 (`sim/src/hyq_sim.cpp` @ `78e0dfc`)
**Verdict:** **PASS.** **`13 hold, 0 broken`** identically on Air (clang 15, UBSan + Guard Malloc), `laptop-01` (GCC 11.4 + OpenMP, ASan + UBSan), and `laptop-02` (Clang, ASan + UBSan).

### 1. Cross-Host Empirical Results (`sim/tests/test_polemos_sim.c`, 13 probes)

| Host / Toolchain | Striker Suite | Polemos Probes | Notes |
|---|---|---|---|
| MacBook Air (clang 15, UBSan + Guard Malloc) | PASS (`8,977` checks, 0 fail) | **`13 hold, 0 broken`** | `worst \|PTM-DM\| = 1.088e-14`, `chi2 p = 0.808` |
| `laptop-01` (Ubuntu 22.04, GCC 11.4 + OpenMP, ASan + UBSan) | PASS (`8,977` checks, 0 fail) | **`13 hold, 0 broken`** | `worst \|PTM-DM\| = 1.243e-14`, `chi2 p = 0.544` |
| `laptop-02` (Clang, ASan + UBSan) | PASS (`8,977` checks, 0 fail) | **`13 hold, 0 broken`** | `worst \|PTM-DM\| = 1.088e-14`, `chi2 p = 0.808` |
| `alice3` | *(SSH gateway timed out)* | pending future HPC sweep | — |

### 2. Wave-2 Blockers Verified Fixed
- **W2-1 / `P11` (`hyq_sim.cpp:695-702`):** `relax_params()` factors out `exp(-tau / q.T1)` (`dac = rd > 0 ? -exp(-tau/T1) * expm1(-tau*rd) : 0`), bounding both factors to `[0, 1]` for all `t2`, `tau >= 0` (`tau = 0`, `370`, `400`, `2000`, `1e5`, `1e9`).
- **W2-2 / `P12` (`hyq_sim.cpp:945, 986`):** overflow-free check `na > 0 && (p.ab[i] < 0 || p.ab[i] > nat->nangles - na)` cleanly rejects `ang_base = INT32_MAX`, `INT32_MIN`, `-1` (when `na > 0`), and `nangles == 0`.
- **W2-3 / `P13` (`hyq_sim.cpp:1330-1360`):** reachability checked before any division (`D_of(kap) >= T`, `T = 15 - 20*eps >= 2^-49 > 0`); Citardauq root handles `s0 == 0` / `s1 == 0` without `x/0` or `0/0 = NaN`. *(Probe `P13(c)` updated from `e1[1] = 1e-3` to `0.02` because `1e-3` was below Q1's own `9.901e-3` 1Q relaxation floor under `CP_STRICT`.)*

### 3. Closure Notes
- Zero edits to `include/hyq/*.h`; zero warnings/leaks/UB under `-std=c++17 -pedantic -Wall -Wextra -Werror` and `-std=c99 -pedantic -Wall -Wextra -Werror`.
- Deferred `NATIVE_SV` adjacent `(circuit, theta)` body-sharing remains non-blocking per `r003/01_brief` and `include/hyq/core.h:118`.

---

## RE-AUDIT #1 (2026-12-23, commits `54e7c34..7152dd0` — archived)

**Auditor:** Carbon (High) + Orchestrator (Neon) · **Target:** Claude Opus Hitman re-strike (`sim/src/hyq_sim.cpp` @ `7152dd0`)
**Verdict:** **FAIL.** **`10 hold, 3 broken`** identically on Air (clang 15, UBSan + Guard Malloc), `laptop-01` (GCC 11.4 + OpenMP, ASan + UBSan), and `laptop-02` (Clang, ASan + UBSan).

### 1. Cross-Host Empirical Results (`sim/tests/test_polemos_sim.c`, 13 probes)

| Host / Toolchain | Striker Suite | Polemos Probes | Broken Probes |
|---|---|---|---|
| MacBook Air (clang 15, UBSan + Guard Malloc) | PASS (`8,959` checks, 0 fail) | **`10 hold, 3 broken`** | `P11`, `P12`, `P13` |
| `laptop-01` (Ubuntu 22.04, GCC 11.4 + OpenMP, ASan + UBSan) | PASS (`8,959` checks, 0 fail) | **`10 hold, 3 broken`** | `P11`, `P12`, `P13` |
| `laptop-02` (Clang, ASan + UBSan) | *(no change from Air/L1)* | **`10 hold, 3 broken`** | `P11`, `P12`, `P13` |
| `alice3` | *(SSH gateway timed out)* | pending | — |

### 2. Wave-1 Verification Summary
- **All 10 Wave-1 probes (`P01`–`P10`) now HOLD on all 3 hosts.**
- **Deferred `NATIVE_SV` adjacent `(circuit, theta)` body-sharing is confirmed NON-BLOCKING:** `r003/01_brief` does not require it, and `include/hyq/core.h:118` permits per-item execution/billing as long as `quote() == run()`.

### 3. Blocking Defects in `sim/src/hyq_sim.cpp` @ `7152dd0`

1. **[W2-1 / P11 — NEW REGRESSION] `relax_params()` `expm1(+tau*(2/t2 - 1/T1))` overflows on dephasing idles (`T2* << T1`) (`lines 203-206, 697`):**
   - Measured: Air & `laptop-02`: `BUG P11_kraus_dephasing_overflow_nan  tau=370 dephasing Kraus broken: PTM=0.948701189324037 DM=nan diff=nan`; `laptop-01`: `DM=-nan diff=nan`. At `tau = 400 us`, `0.0 * (+Inf) = NaN` clamps to `dac = 0.0`, losing `1.80e-2` trace.
   - Fix: factor out `exp(-tau / q.T1)` instead of `exp(-2*tau / t2)`:
     `const double rd = 2.0 / t2 - 1.0 / q.T1; dac = rd > 0.0 ? -std::exp(-tau / q.T1) * std::expm1(-tau * rd) : 0.0;`
2. **[W2-2 / P12] Signed 32-bit overflow in `get_plan()` `p.ab[i] + na > nat->nangles` (`lines 984, 1014`):**
   - Measured: Air & `laptop-02`: `CRASH P12_native_ang_base_int32_overflow  rc=134 signed integer overflow: 2147483647 + 1 cannot be represented in type 'int'`; `laptop-01`: `rc=1 signed integer overflow: 1 + 2147483647 cannot be represented in type 'int'`. Under `-O3`, wraparound passes validation and reads `p.off[INT32_MAX]` OOB.
   - Fix: `if (na > 0 && (p.ab[i] < 0 || p.ab[i] > nat->nangles - na))`.
3. **[W2-3 / P13] 2Q `calibrate()` `lam_of()` divides by zero (`(pos)/0.0` & `0.0/0.0 = NaN`) when `s0 == 0` or `s1 == 0` (`lines 1331-1350`):**
   - Measured (all 3 hosts): `BUG P13_2q_long_gate_divzero_nan  (c) asymmetric LOCAL_DEPOL reachable case failed`. Also covers subcases (a) `CORRELATED_DEPOL` `s0=s1=0` div-by-zero (`CP_CLIP_AER`) and (b) `LOCAL_DEPOL` `s0=s1=0` `0/0=NaN` bypassing `CP_STRICT` checks.
   - Fix: check `d2 = (1 + s0)*(1 + s1) - 1 >= target2` before dividing in `CORRELATED_DEPOL`, and in `LOCAL_DEPOL` check `(1 + s0)*(1 + s1) >= 16 - 20*eps` and use Citardauq's root:
     `lam = 2.0 * (15.0 - 20.0 * eps) / ((s0 + s1) + std::sqrt((s0 - s1)*(s0 - s1) + 4.0 * s0 * s1 * (16.0 - 20.0 * eps)))`.

### 4. Re-Run Gate
Fix blockers #1–#3 in `sim/src/hyq_sim.cpp` (do not touch `include/hyq/*.h`). Re-run `sh sim/tests/run_polemos_sim.sh` -> **`13 hold, 0 broken`** on Air, `laptop-01` (GCC OpenMP ASan+UBSan), and `laptop-02` (Clang ASan+UBSan).

---

## Wave-1 Audit (2026-12-23, `sim/` @ `f103022` — archived)

**Auditor:** Carbon (High) + Orchestrator (Neon) · **Date:** 2026-12-23 · **Target:** Claude Opus Hitman `02_strike` (`sim/src/hyq_sim.cpp`)
**Verdict:** **FAIL.** `3 hold, 7 broken` on both MacBook Air (clang 15, UBSan + Guard Malloc) and `laptop-01` (GCC 11.4 + OpenMP, ASan + UBSan).

## 1. Commands & Measured Results

| Host / Toolchain | Command | Result | Record |
|---|---|---|---|
| MacBook Air (clang 15, UBSan + Guard Malloc) | `sh sim/tests/run_polemos_sim.sh` | **3 hold, 7 broken** | local |
| `laptop-01` (Ubuntu 22.04, GCC 11.4 + OpenMP, ASan + UBSan) | `CC=gcc CXX=g++ POLEMOS_SAN=address,undefined sh sim/tests/run_polemos_sim.sh` | **3 hold, 7 broken** | [run summary](../../../../../runs/20261223T184504Z-laptop-01-polemos-probes-asan-gcc-omp-v2/summary.md) |
| `laptop-02` / `alice3` | *(unreachable during audit)* | pending re-strike gate | — |

### Empirical Probe Table (`sim/tests/test_polemos_sim.c`)
| Probe | Air / `laptop-01` | Measured Output |
|---|---|---|
| `P01_kraus_t2_eq_2t1` | **BUG** | Air: `PTM=<Z>=-0.999999999998, DM=<Z>=-1.12499999999775, diff=1.250e-01`; `laptop-01`: `DM=-1.0999999999978, diff=1.000e-01` |
| `P02_overrot_neg_zero_denom` | **BUG** | `(b) denom<0 CP_CLIP_AER returned -7 (expected HYQ_OK)` *(also sub-cases a/c/d in `hyq_sim.cpp:1223-1242`)* |
| `P03_twirl_samples_honesty_cost` | **BUG** | `twirl_samples=5 underbilled: quote=1 circ / 6 2Q, run=1 circ / 6 2Q (want 5 / 30)` |
| `P04_huge_shots_quote_vs_run` | **BUG** | `quote() returned HYQ_OK on shots=2^61+1, then run() returned -4 (exception: vector / cannot create std::vector larger than max_size())` |
| `P05_malformed_csr_and_layout` | **CRASH** | `rc=134/1 reference binding to null pointer of type 'const value_type'` (unvalidated CSR `ptr={0,16,0}`) |
| `P06_nonfinite_angle_and_temp` | **BUG** | `(a) HYQ_RX shift=NAN returned HYQ_OK (mean=nan)` *(plus `temperature_k = NAN/+Inf`)* |
| `P07_first_principles_anchor` | HOLDS | `closed-form DEPOL-THERMAL diff 2.779e-03 & non-CP Q0 check OK` |
| `P08_fusion_and_rzz_rebind` | HOLDS | `reversed CX + idle + RZZ CSR rebind diff 5.55e-16 (1 compile/backend)` |
| `P09_spectators_and_cache_blocks` | HOLDS | `9Q spectator + k={1,2,3,5,10} diff 2.22e-16` (Air `3.33e-16`) |
| `P10_var_cancel_and_sv_share` | **BUG** | Air: `var=1.752107e-02`, `laptop-01`: `3.418803e-03` (want `~2.441406e-04`, `sum2 - sh*mu*mu` cancellation) |

*(Note: run `20261223T184417Z` had a probe-local UAF printing `rep->cost` after `kill_b(b)` in `P03`; fixed before `20261223T184504Z` `v2`, which reports the clean library underbilling bug above.)*

## 2. Exact Blockers (`sim/src/hyq_sim.cpp`)

1. **[P01] Catastrophic cancellation in `DENSITY_MAT` `kraus_relax()` at `T2 == 2*T1` (`lines 213-223`):** subtracting `2*omc - (u + d)` cancels the `O(tau)` term, losing all 53 bits and blowing `|<Z>|` to `1.125` (Air) / `1.100` (`laptop-01`) vs `PTM_PAULI` (`-1.0`). Fix: compute `delta_ac = a - c^2 = exp(-2*tau/t2) * expm1(tau*(2/t2 - 1/T1)) >= 0`, `AD - c^2 = delta_ac + u*d`, `s = omc*omc + delta_ac` (pure sums of non-negative terms).
2. **[P02] Coherent over-rotation `denom(1.0) <= 0` (`lines 1223-1242`):** when `delta in [pi/2, pi]`, `denom(1.0) == 0.0` triggers divide-by-zero; `denom(1.0) < 0` breaks `CP_CLIP_AER` (`-7`), lets unphysical `p > 1` (`lam < 0`) pass `CP_STRICT`, and breaks `CP_RESCALE_TIME` when `denom(kap)` is non-monotone.
3. **[P03] `twirl_samples > 0` Honesty Rule #4 violation & Trap #8 freeze (`lines 989-991, 1014-1065`):** `cost_of()` only compiles/bills `smp = 0` (`1` circuit, `6` 2Q gates instead of `5` circuits, `30` 2Q gates), misses compilation failures on `smp >= 1` in `quote()`, and `twirl_inst()` omits `req->id`/`item_idx`.
4. **[P04] `O(shots)` allocation in `HYQ_COUNTS` & diagonal `HYQ_AVERAGES` (`lines 1051, 1087, 1117`):** `quote()` returns `HYQ_OK` for `shots = 2^61 + 1` while `run()` throws `std::length_error` (`HYQ_E_BACKEND`). Replace with `O(2^n_l)` histogram / streaming Welford draws and a consistent shot cap checked in `quote()` and `run()`.
5. **[P05] Unvalidated CSR `ptr[]` & non-injective `layout[]` (`lines 927, 940-948, 967-983`):** never checks `ptr[0] == 0`, monotonicity `0 <= ptr[ai] <= ptr[ai+1] <= nt`, `isfinite(off/coef)`, `nlogical <= nphysical`, or distinct `layout[]` (allows heap OOB read, negative WHT probs, and `1ull << 65` shift UB).
6. **[P06] Non-finite `hyq_angle` (`scale`/`shift`) & `temperature_k` (`lines 631-635, 1210`):** `HYQ_RX shift = NAN` returns `HYQ_OK` with `mean = NaN` (and all-`1` counts on `HYQ_COUNTS`); `temperature_k = NAN/+Inf` silently simulates `T=0` / `T=Inf`.
7. **[P10, Minor/Advisory] Diagonal variance cancellation (`line 1126`) + `expect_ro` dead loop (`lines 794-816`) + `NATIVE_SV` body-sharing:** replace `sum2 - sh*mu*mu` with Welford's algorithm; iterate only over qubits with `h[k] != 0` in `expect_ro()`; share adjacent `(circuit, theta, fold)` body evolution in `NATIVE_SV`; fix non-diagonal Bernoulli RNG key overlap (`line 1133`).

## 3. What Held (First-Principles Verified)
- Thermal `p_e` sign and SI 2019 constant `0.047992430733662212` K/GHz (`hf`, not `2hf`), `DEPOL_FIRST - THERMAL_FIRST` exact closed-form difference (`2.779e-3`), and non-CP Transpose `DIRECT_PTM` returning sticky `-7` naming `Q0` (`P07`).
- Reversed `CX` non-fusion, interior `idle_before`, mixed `TWIRL_2Q`, and 2-term CSR `RZZ` rebinding without recompiling (`P08`, diff `5.55e-16`).
- 9Q physical / 5 active / untouched spectator readout & `cache_block_qubits = {1,2,3,5,10}` under OpenMP (`P09`, diff `<= 3.33e-16`).

## 4. Re-Run Gate
Fix blockers #1–#7 in `sim/src/hyq_sim.cpp` (without touching `include/hyq/*.h`). Re-run `sh sim/tests/run_polemos_sim.sh` -> **`10 hold, 0 broken`** on Air, `laptop-01` (GCC OpenMP ASan), and `laptop-02` (Clang ASan; plus `alice3` if reachable).
