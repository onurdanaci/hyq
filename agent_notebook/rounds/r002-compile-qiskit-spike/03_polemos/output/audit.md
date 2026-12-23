# r002 · `03_polemos` Cold Cross-Vendor Audit (`compile/` @ `3e448db`)

**Auditor:** Carbon (High) + Orchestrator (Neon) · **Date:** 2026-12-23 · **Target:** Claude Opus Hitman `02_strike` (`compile/src/hyq_compile.c`)
**Verdict:** **FAIL.** `4 hold, 8 broken` on both MacBook Air (clang 15, UBSan + Guard Malloc) and `laptop-01` (GCC 11.4, ASan + UBSan).

## 1. Commands & Measured Results

| Host / Toolchain | Command | Result | Record |
|---|---|---|---|
| MacBook Air (clang 15, UBSan + Guard Malloc) | `sh compile/tests/run_polemos_compile.sh` | **4 hold, 8 broken** | local |
| `laptop-01` (Ubuntu 22.04, GCC 11.4, ASan + UBSan) | `CC=gcc POLEMOS_SAN=address,undefined sh compile/tests/run_polemos_compile.sh` | **4 hold, 8 broken** | [run summary](../../../../../runs/20261223T184426Z-laptop-01-polemos-probes-asan-gcc/summary.md) |
| `laptop-02` (MacBook Pro, Qiskit C `2.6.3`) | *(unreachable: port 22 timeout during audit)* | **pending re-strike gate** | — |
| `alice3` | *(gateway timed out)* | pending | — |

### Empirical Probe Table (`compile/tests/test_polemos_compile.c`)
| Probe | Air / `laptop-01` | Measured Output |
|---|---|---|
| `P01_hw_cal_validation` | **BUG** | `hyq_compiler_new accepted invalid T1=-1` |
| `P02_qasm3_inf_nan` | **BUG** | `theta={inf,0} returned HYQ_OK (emits inf in QASM3)` |
| `P03_spectator_trailing_idle` | **BUG** | `trailing spectator idle dropped: idle2=3.700 us (dd=1), idle3=0.000 us (want >= 2.5 us)` |
| `P04_dd_short_and_native` | HOLDS | *(code-audit caveat below for `virtual_rz=0` 2Q flag & `opt=0`)* |
| `P05_zyz_near_pi` | HOLDS | *(code-audit caveat below for `1e-14 <= a00 <= 1e-6`)* |
| `P06_vrz0_fold_and_s_sdg` | **BUG** | `virtual_rz=0 SX fold scaling broken: fold=1 has 2 ops, fold=3 has 8 ops (want 6)` |
| `P07_prx_and_swap_rev` | **BUG** | `CZ+PRX+RZ basis rejected with rc=-2 (expected HYQ_OK)` |
| `P08_twirl_merge_and_flags` | **BUG** | `opt_level=0 failed to absorb twirl Paulis: tw=0 nops=5, tw=1 nops=9` |
| `P09_p1_cache_thrash` | HOLDS | *(built-in Pass 1 is deterministic; **critical on Qiskit C `2.6.3`** — see #8a below)* |
| `P10_affine_terms_and_large_theta` | HOLDS | `10 affine terms & theta=1e5 err=1.11e-16` *(built-in; **must re-run on Qiskit C `2.6.3`**)* |
| `P11_path300_and_disconnected` | **BUG** | `CX(0, 265) on 300q line failed with rc=-1 (path[256] truncation)` |
| `P12_fold_max_and_uninit_hash` | **CRASH** | `rc=137 signal 9` (OOM-killed allocating `in->n * INT32_MAX`) |

## 2. Exact Blockers (`compile/src/hyq_compile.c`)

1. **[P01] Incomplete `hw` validation & `npairs` signed overflow UB (`lines 1244-1277`):** `hyq_compiler_new` ignores `T1` (`<=0`, `NaN`), `T2` (`<=0`, `> 2*T1`), `T2star`, `ro_u`/`ro_d`, `freq_ghz`, `isnan(temperature_k)`, `native_mask == 0`, and computes `2 * hw->npairs + 1` in signed `int32_t` before casting to `size_t`.
2. **[P02] QASM3 emits `rz(inf)` / `rz(nan)` with `HYQ_OK` (`lines 1388, 1410-1412`):** checks `isnan(theta[k])` instead of `!isfinite(theta[k])` and skips `!isfinite(v)` after affine evaluation (`inf - inf = nan`, `1e308 - (-1e308)`).
3. **[P03] Pass 5/6 drops trailing / full-circuit spectator idle windows (`lines 1037-1091, 1403-1409`):** `idle_before` is only recorded before ops touching `q`; untouched spectator `q3` (and any qubit with no trailing op after entanglement) gets `0.0 us` idle and zero DD/QASM3 delay.
4. **[P04 code finding] DD physics discrepancies (`lines 1071-1081, 1368-1381`):** `virtual_rz == 0` sets per-op `HYQ_OP_FLAG_DD_PULSE` on a 2Q op when only one wire qualifies; short windows `< 2*t1` / `< 4*t1` can be tagged `DD_PULSE` when `dd_min_idle_us` is small; `qasm_idle` emits raw `y`/`x` even when `HYQ_Y`/`HYQ_X` is absent from `hw->native_mask`.
5. **[P05 code finding] `zyz()` phase cancellation near `theta = pi` (`lines 303-311, 338, 721`):** when `1e-14 <= a00 << 1`, computing `ph = g10 - g00; la = g11 - g10` amplifies `g00`/`g11` rounding noise; derive `ph - la` from the large off-diagonal entries (`g10 - g01m`) when `a00 < a10`.
6. **[P06] `virtual_rz == 0` breaks `1x/3x/5x` `SX` folding & unchecked `S`/`SDG` inverses (`lines 961-975`):** `SX` expands to `RZ(-pi); SX; RZ(pi)` (`1/5/9` physical ops instead of `1/3/5`); `emit_inverse` emits `HYQ_SDG`/`HYQ_S` without checking `native_mask`.
7. **[P07] Missing `HYQ_PRX` / native 1Q lowering & reverse `HYQ_SWAP` (`lines 314-384, 522, 700`):** `CZ + PRX + RZ` fails with `HYQ_E_UNSUPPORTED`; symmetric `SWAP` is not flipped onto reverse directed edge `(q, p)` and is stripped from Qiskit `QkTarget`.
8. **[P08] Pass 3/4 twirl absorption, lost `FOLDED` flags & post-twirl `RZ` fusion (`lines 835-882, 1007-1010, 1341-1342`):** at `opt_level == 0`, Pass 4 never absorbs twirl Paulis (`5 -> 9` ops); twirl Paulis around `FOLDED` copies drop `HYQ_OP_FLAG_FOLDED`; `fuse_rz` runs *before* `merge_runs` and never afterward.
9. **[P09/P10 Qiskit C `2.6.3` code findings] (`lines 182, 650-662, 702-710, 743, 765, 1315-1337`):** `P1_CACHE = 4` FIFO thrashes on `>= 5` `(body, tail)` ZNE batches under non-deterministic `qk_transpile`; `qk_aff` errors on `> 8` fused terms; `qk_param_str` truncates doubles (~12 digits); `qk_pass1` ignores `noise_aware`, duplicate `pairs`, and returns `HYQ_E_BACKEND` instead of `HYQ_E_UNSUPPORTED` on disconnected/`npairs == 0`. *(Must verify with `QISKIT_C_ROOT` on `laptop-02` at re-audit!)*
10. **[P11/P12] `path[256]` truncation, `fold = INT32_MAX` OOM / `segc` overflow UB, & `circ_hash` uninit-field read (`lines 582-589, 985-986, 1217-1222, 1303-1306`):** `CX(0, 265)` fails on 300q line; `fold = INT32_MAX` OOM-kills (`rc=137`); `circ_hash` reads inactive/uninitialized `hyq_op` fields.

## 3. Fleet Card & Re-Run Gate
- `_shared/fleet/laptop-02.md` updated to record the verified user-local Qiskit C `2.6.3` path (`QISKIT_C_ROOT=$HOME/hyq_work/deps/qiskit-2.6.3/dist/c`).
- **Re-run gate:** Fix blockers #1–#10 in `compile/src/` (also add `-DHYQ_HAVE_QISKIT_C=1` to test compile in `compile/Makefile` / `CMakeLists.txt`). Pass `sh compile/tests/run_polemos_compile.sh` -> **`12 hold, 0 broken`** on Air, `laptop-01` (GCC ASan), and `laptop-02` (Clang ASan, **both built-in and `QISKIT_C_ROOT` Qiskit C `2.6.3`**).
