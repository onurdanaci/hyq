# r003 · `03_polemos` Cold Cross-Vendor Audit (`sim/` @ `f103022`)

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
