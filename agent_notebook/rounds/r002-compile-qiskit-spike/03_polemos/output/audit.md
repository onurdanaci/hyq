# r002 · `03_polemos` Cross-Vendor Audit (`compile/`)

## RE-AUDIT #2 (2026-12-23, commit `cfebfc5`) — **PASS**

**Auditor:** Carbon (High) + Orchestrator (Neon) · **Target:** Claude Opus Hitman re-strike 2 (`compile/src/hyq_compile.c` @ `cfebfc5`)
**Verdict:** **PASS.** **`16 hold, 0 broken`** across Air (clang 15, UBSan + Guard Malloc), `laptop-01` (GCC 11.4, ASan + UBSan), `laptop-02` built-in (Clang, ASan + UBSan), and `laptop-02` Qiskit C `2.6.3` (Clang, ASan + UBSan).

### 1. Cross-Host Empirical Results (`compile/tests/test_polemos_compile.c`, 16 probes)

| Host / Toolchain | Striker Suite | Polemos Probes | Worst `\|dpsi\|` |
|---|---|---|---|
| MacBook Air (clang 15, UBSan + Guard Malloc) | PASS (`23,966,263` checks, 0 fail) | **`16 hold, 0 broken`** | `1.304e-14` |
| `laptop-01` (Ubuntu 22.04, GCC 11.4, ASan + UBSan) | PASS (`23,966,263` checks, 0 fail) | **`16 hold, 0 broken`** | `1.547e-14` |
| `laptop-02` built-in (Clang, ASan + UBSan) | PASS | **`16 hold, 0 broken`** | `err=3.23e-16` (`P15`) |
| `laptop-02` Qiskit C `2.6.3` (`QISKIT_C_ROOT=$HOME/hyq_work/deps/qiskit-2.6.3/dist/c`, ASan + UBSan) | PASS (`17,016,685` checks, 0 fail) | **`16 hold, 0 broken`** | `3.539e-14` |
| `alice3` | *(SSH gateway timed out)* | pending future HPC sweep | — |

### 2. Wave-2 Blockers Verified Fixed
- **`P14` (`hyq_compile.c:226, 248-249, 1490-1529, 1675`):** growable Pass-1 cache (`8` -> `65,536` entries before circular FIFO) with OOM-safe `realloc` and full cleanup in `hyq_compiler_destroy`.
- **`P15 Part 1` (`hyq_compile.c:726-773`):** exact component bin-packing DFS in `qk_routable` (single `4*nq` alloc, sorted descending, duplicate-capacity pruning, `2^20` conservative node budget).
- **`P15 Part 2` (`hyq_compile.c:437-450, 865`):** exact affine PRX-only lowering (`PRX(pi, 0); PRX(pi, 0.5*(p+l)); PRX(t, p+pi/2)`) with `MAXT=8` fallback + `HYQ_SWAP` reverse-edge flip in `qk_pass1:865`.
- Zero edits to `include/hyq/*.h`; zero warnings, leaks, or UB.

---

## RE-AUDIT #1 (2026-12-23, commits `54e7c34..77b4434` — archived)

**Auditor:** Carbon (High) + Orchestrator (Neon) · **Target:** Claude Opus Hitman re-strike (`compile/src/hyq_compile.c` @ `77b4434`)
**Verdict:** **FAIL.** Built-in: **`15 hold, 1 broken`** on Air, `laptop-01` (GCC 11.4 ASan+UBSan), and `laptop-02` (Clang ASan+UBSan). Qiskit C `2.6.3`: **`14 hold, 2 broken`** on `laptop-02` (Clang ASan+UBSan).

### 1. Cross-Host Empirical Results (`compile/tests/test_polemos_compile.c`, 16 probes)

| Host / Toolchain | Striker Suite | Polemos Probes | Broken Probes |
|---|---|---|---|
| MacBook Air (clang 15, UBSan + Guard Malloc) | PASS (`23,966,066` checks, 0 fail) | **`15 hold, 1 broken`** | `P15` |
| `laptop-01` (Ubuntu 22.04, GCC 11.4, ASan + UBSan) | PASS (`23,966,066` checks, 0 fail) | **`15 hold, 1 broken`** | `P15` |
| `laptop-02` built-in (Clang, ASan + UBSan) | *(covered below)* | **`15 hold, 1 broken`** | `P15` |
| `laptop-02` Qiskit C `2.6.3` (`QISKIT_C_ROOT=$HOME/hyq_work/deps/qiskit-2.6.3/dist/c`, ASan + UBSan) | PASS (`17,016,488` checks, 0 fail) | **`14 hold, 2 broken`** | `P14`, `P15` |
| `alice3` | *(SSH gateway timed out)* | pending | — |

### 2. Wave-1 Probe Fixes & Verified Re-Strike Closures
- **Both Wave-1 probe bugs confirmed & fixed in `compile/tests/test_polemos_compile.c`:**
  - `P07`: captured `nat->nops` *before* `hyq_compiler_destroy(c)` (eliminates probe UAF).
  - `P11`: populated `d.pairs`/`d.e2`/`d.t2` *after* `init_dev(...)`, and tested a layout-independent unroutable 3-qubit chain `CX(0,1); CX(1,2);` on the 2+2 disconnected graph `{(0,1),(2,3)}`.
- **All 12 Wave-1 probes (`P01`–`P12`) + `P13` + `P16` now HOLD on every host** (both built-in and Qiskit C `2.6.3`). Opus's `virtual_rz == 0` trailing-idle ABI note (requires virtual `RZ(0)` carriers without an ABI change) is **accepted** per `01_brief/output/brief.md`.

### 3. Remaining Blocking Defects in `compile/src/hyq_compile.c` @ `77b4434`

1. **[P14 — Qiskit C `2.6.3` ONLY] `P1_CACHE = 4` FIFO thrashes across `>= 5` tails, drifting `layout[]` under `qk_transpile` (`line 183, 1383-1404`):**
   - Measured (`laptop-02`, Qiskit C `2.6.3`): `BUG P14_p1_cache_thrash_ourense_t  P1_CACHE thrash on ourense body 18 tail 0 fold 3: q2=12 (want 12) or layout drifted`.
   - Fix: grow `P1_CACHE` dynamically (or hash table / ≥ 256–512 entries) so ZNE batches with `>= 5` `(body, tail)` pairs never evict between `fold=1, 3, 5`.
2. **[P15 Part 1 — Qiskit C `2.6.3`] `qk_routable` (`ml <= mc`) graph-packing false positive returns `-4` instead of `-2` (`lines 722-736`):**
   - Measured (`laptop-02`, Qiskit C `2.6.3`): `BUG P15_routable_packing_and_prx_param  unroutable 2+2 pairs on 3+1 coupling map returned -4 instead of HYQ_E_UNSUPPORTED (-2)`.
   - Fix: pack all logical components of size `>= 2` into hardware component capacities (rather than comparing only max component sizes).
3. **[P15 Part 2 — Built-in & Qiskit C] Parametric 1Q rotations rejected on pure `CZ + PRX` without `HYQ_RZ` + reverse `SWAP` in `qk_pass1` (`lines 431-437, 822`):**
   - Measured (Air, `laptop-01`, `laptop-02` built-in): `BUG P15_routable_packing_and_prx_param  parametric 1Q on pure CZ+PRX rejected with rc=-2 (native_mask cannot express a parametric 1Q rotation)`.
   - Fix: lower `RZ(g)` via `PRX(pi, 0); PRX(pi, 0.5*g)` in `emit_u3_aff()` when `!nat_has(HYQ_RZ) && nat_has(HYQ_PRX)`. Also add `|| hg == HYQ_SWAP` at `qk_pass1:822` alongside `HYQ_CZ || HYQ_RZZ` when flipping symmetric 2Q gates onto reverse directed edges.

### 4. Non-Blocking Advisories
- **`zyz()` near `theta = pi` (`line 359`, `P13` holds):** `P13` holds on all hosts because every primitive gate in `hyq_compile.c` has `det in {+-1, +-i}`, keeping `delta g00 + delta g11 ~ 0` through the public API. As defensive numerical hygiene, prefer `else if (a00 < a10) { *ph = g10 - g00; *la = g01m - g00; }`.
- **`virtual_rz == 0` 2Q `DD_PULSE` flag (`line 1129`):** when `!(nat_has(RZ) && vrz)` and `qk[0] != qk[1]`, `o.flags |= DD_PULSE` marks both wires of a 2Q op; prefer `qk[0] && qk[1]`.

### 5. Re-Run Gate
Fix blockers #1–#3 in `compile/src/hyq_compile.c` (do not touch `include/hyq/*.h`). Pass `sh compile/tests/run_polemos_compile.sh` -> **`16 hold, 0 broken`** on Air, `laptop-01` (GCC ASan+UBSan), and `laptop-02` (Clang ASan+UBSan, **both built-in AND `QISKIT_C_ROOT=$HOME/hyq_work/deps/qiskit-2.6.3/dist/c`**).

---

## Wave-1 Audit (2026-12-23, `compile/` @ `3e448db` — archived)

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
