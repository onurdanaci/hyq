# r008 · `03_polemos` Cold Cross-Vendor Audit (`alg/src/hhl.c` @ `acd196e`)

**Auditor:** Carbon (High) + Orchestrator (Neon) · **Date:** 2026-12-23 · **Target:** Claude Opus Hitman `02_strike` (`acd196e`)
**Verdict:** **FAIL.** **1 `BLOCKER` + 3 `MEDIUM` defects** (unnormalized `hh_heig` Trap #30 subnormal non-unitarity -> **`0.000000` fidelity** & near-`DBL_MAX` Givens stall; premature `2^m * t0` / `lam` overflow; unguarded `MT == 0` empty loop; `test_hhl.c` frozen-`Delta lambda` off-grid sweep & coverage gaps). Zero memory leaks, zero ASan/UBSan hits.

## 1. Cross-Host Empirical Results (`acd196e`)

| Host / Toolchain | Striker Suite (`test-hhl` / `-asan`) | Polemos Probe (`alg/tests/test_polemos_hhl.c`) |
|---|---|---|
| MacBook Air (clang 15, UBSan) | PASS (`169/0`) | **`162 hold, 5 broken`** (0 UBSan) |
| `laptop-01` (GCC 11.4, ASan + UBSan + LSan) | PASS (`169/0`, 0 leaks) | **`162 hold, 5 broken`** (0 ASan/UBSan/leaks) |
| `laptop-02` (Clang, ASan + UBSan) | PASS (`169/0`, 0 leaks) | **`162 hold, 5 broken`** (0 ASan/UBSan/leaks) |

## 2. Exact Defects (`alg/src/hhl.c` @ `acd196e`)

1. **`[BLOCKER]` Trap #30 — Unnormalized `hh_heig` subnormal non-unitarity & near-`DBL_MAX` Givens stall (`hhl.c:85-144`, `probe :894, :949`):**
   - `hh_heig` computes `mx` only inside the convergence test (`hhl.c:90-96`) and runs complex Jacobi rotations on the **unnormalized** matrix with `if (r == 0.0) continue;` (`hhl.c:101`).
   - **Subnormal PSD density matrices (`probe :894`):** With `R[0,1] = mu + i*mu` (`mu = DBL_TRUE_MIN`), `hypot(mu, mu)` quantizes to `mu`, making `er = 1, ei = 1` (`|e|^2 = 2 != 1`) and doubling `R[1,1]`:
     - `rho_1` (`Tr = 1, rho_1 > 0`): **`fid = 0.000000`** (expected `1.0`), `error = 0.200000` (expected `0.494511`).
     - `rho_2` (`Tr = 1, rho_2 > 0`): `fid = 1.0`, **`error = 0.000000`** (expected `0.400000`).
   - **Near-`DBL_MAX` scale invariance (`probe :949`):** `R(1.0)` vs `R(1e308)` overflows `Ar[q,q] - Ar[p,p]` (`hhl.c:118`) to `±Inf`, stalling cross-gap rotations permanently (`fidelity = 0.997556007340`, expected `1.0`).
   - **Fix:** Normalize `Ar, Ai` by `mx0 = max|A|` *before* the sweeps (`if (!(mx0 > 0.0))` return zeros); replace `if (r == 0.0) continue;` with `if (!(r > 1e-30)) continue;`; rescale `w[i] = Ar[i*n + i] * mx0` on exit.

2. **`[MEDIUM]` Premature `2^m * t0` & `lam` overflow breaks dimensionless scale invariance (`hhl.c:453-459`, `probe :1087`):**
   - `A = 5e-308 Z_0, C = 5e-308, m = 3, t0 = 3.14159e307` and `A = 7e307 Z_0, C = 7e307, m = 3, t0 = 1.122e-308` both fail to construct (`NULL`) despite all inputs being finite `> 0` and all circuit angles being `O(1)`.
   - **Fix:** Compute dimensionless `r = C / lam_k` via `frexp`/`ldexp`: `mc = frexp(C, &ec); mt = frexp(t0, &et); r = ldexp((mc * mt) / (2.0 * HH_PI * ks), ec + et + m);` (checking `isnan(r)`).

3. **`[MEDIUM]` Unguarded `O(2^m * trotter_steps)` empty loop when `MT == 0` (`hhl.c:176-182, 445-447`):**
   - Pure identity `A = c_0 I` with `m = 12, trotter_steps = INT32_MAX` bypasses `HH_MAX_OPS` and executes `1.76e13` empty outer-loop iterations. Wrap the `r, st, t0i` loop in `if (MT > 0) { ... }`.

4. **`[MEDIUM]` Coverage gaps & Disclosure #2 frozen-`Delta lambda` off-grid sweep (`test_hhl.c:30, 352-357`):**
   - `test_hhl.c` shrinks `t0 = 2*pi / 2^m` as `m` grows (`2..5`), keeping `Delta lambda == 1.0` frozen (note: `hhl.c` itself has zero answer-tuning; `test_polemos_hhl.c` confirms fixed `t0 = pi/4` refines off-grid `{1.3, 2.7}` cleanly from `m = 3 -> 6`). `test_hhl.c` also omitted `n_sys = 3, 4` and `m = 1` (all verified passing in `test_polemos_hhl.c`).

## 3. Non-Blocking Notes & Verified Holds
- `hhl.c:484-485, 510`: clamp `tag` against `hh_mix(...) == 0` and wraparound (`if (tag == 0 || tag > UINT64_MAX - s->nset - 1) tag = 1;`).
- `hhl.c:212, 336, 338, 348`: set `s->err` message on non-sticky `HYQ_E_ARG`.
- **Clean holds (162 checks):** forward QPE (`+i * 2^j * t0 * A`), palindromic slices & uniform base step `tau`, `RZ(+2^j * t0 * c0)` identity phase, `QFT_m^dag`, signed `k_signed` boundary (`m = 1..12`), zero-Toffoli Gray-code `UCR_Y`, exact `QPE^dag`, `n_sys = 1..4` complex relative-phase fidelity (`>= 0.96`, `81` `HYQ_COUNTS` items), Trap #20, Trap #31, `flags` OR-ing, `error(NULL)`, `destroy(NULL)`, zero banned words, zero forbidden includes.

## 4. Re-Run Gate
Fix defects #1–#3 in `alg/src/hhl.c` (do not touch `include/hyq/*.h` or other algorithms). Re-run `make -C alg test-hhl` / `-asan` (`169/0`) AND `alg/tests/test_polemos_hhl.c` -> **`167 hold, 0 broken`** (0 ASan/UBSan/leaks) across Air, `laptop-01`, and `laptop-02`.
