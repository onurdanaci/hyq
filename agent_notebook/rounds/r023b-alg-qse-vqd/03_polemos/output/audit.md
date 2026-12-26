# Polemos Cold-Context Audit Report — `r023b-alg-qse-vqd` (`893169f` / `a84380e` / `ab947fe` / `b16633e`)
**Auditor:** `Gemini Carbon (High)` (`65c2a389`, cold-context, read-only against repo)
**Verdict:** **`FAIL`** (`4 BLOCKER`, `3 MEDIUM`, `2 NON-BLOCKING`)

## Baseline & Boundary Verification
- Frozen ABI & `py/hyq/_abi.py`: `0` lines changed (`HYQ_ABI == 3`); `include/hyq/excited.h` includes only `core.h`, `opt.h`, `primitives.h`.
- 4-way build registration verified (`Makefile`, `alg/Makefile`, `CMakeLists.txt`, `alg/CMakeLists.txt`); all 11 public symbols exported in `build/libhyq.dylib`.
- `check_boundaries.py`: `pass`; `links.py`: `1285 files, 2526 links, 0 broken`.
- Air re-runs: `test_excited_ubsan` `105/0`, `py/tests/test_excited.py` `153/0` (`7.25 s`).
- Strong points verified: complex Hermitian GEVP degeneracy `3.55e-15` ($S$-orthonormality `1.69e-15`), Trap `#33` subnormals, complex QSE & all-18-gate NO-QKD parity `<= 8.88e-16`, VQD unpenalized `report.values` (`0` ULPs), `ReadoutFix(ZNE(NoisySim))` + `Record`/`Replay`, Python Trap `#38/#47` guards.

## `BLOCKER` Findings (Must Fix)

1. **`[BLOCKER-01]` `alg/src/vqd.c:221,228,340,343,430,447` — UBSan `NULL + 0` UB on identity-only `H` & signed `int32_t` overflow / silent adjoint erasure in `vq_concat`:**
   - Pure-identity `H` emits `req.nitems = 0`; `vq_feed` runs `rep->results + n` (`NULL + 0`), aborting under UBSan.
   - `vq_concat` shifts `o->a[a].param += vshift` and `V->nparams + vshift` in signed `int32_t`, overflowing to negative constant angles at large `nparams` (also `K * np` / `k * np + i` at `:430,447`).
   - **Fix:** Pass `ne ? (rep->results + n) : NULL` to `hyq__ex_hplan_sum`; guard `(int64_t)V->nparams + (int64_t)vshift > INT32_MAX` and per-op `param + vshift` in `vq_concat`; cast `K, np, k` to `size_t` at `:430,447`.

2. **`[BLOCKER-02]` `alg/src/qse.c:321-326` — `hyq_gevp_solve_hermitian` fabricates `~1e16..1e17` ghost eigenvalues on negative-semidefinite / indefinite `S`:**
   - Uses signed `sigmax = max_a sig[a]` instead of `sigabs_max = max_a fabs(sig[a])`. On `18/20` random complex negative-semidefinite singular `S`, rounding jitter `+1e-16` gives `rc=0, rank=1, cond_s=1.0, E[0] ~ 1e16..1e17`! Also accepts `S=diag(-1, +1e-11)` and drops `-2.0` on `diag(1, -2)`.
   - **Fix:** Compute `sigabs_max = max_a fabs(sig[a])`, set `thr = fmax(sv_tol, 1e-12) * sigabs_max`, reject `sig[a] < -thr` (`HYQ_E_NUMERIC`), keep `sig[a] > thr` (`r == 0 -> HYQ_E_NUMERIC`).

3. **`[BLOCKER-03]` `alg/src/qse.c:397-410, 530-531` — Trap `#30/#32` scale-invariance breakdown at `||H|| = 1e180`:**
   - `ex_gevp` squares unscaled residual components (`rep.error = +Inf` with `HYQ_OK`).
   - `ex_model_solve` squares unscaled `m->g[k] ~ 1e180` to `+Inf`, then silently coerces `!isfinite(var)` to `sigma = 0.0, rep.error = 0.0` with `HYQ_OK`.
   - **Fix:** Scale residual components by `qmax` (or `fmax(hmax, smax * fabs(E[m]))`) before squaring; in `ex_model_solve` compute scaled 2-norm via `t_k = fabs(m->g[k]) * sqrt(m->qv[k])` and `tmax = max_k t_k`, returning `HYQ_E_NUMERIC` if `!isfinite(sigma)`.

4. **`[BLOCKER-04]` `alg/src/vqd.c:129-146` — Trap `#19/#31` `HYQ_COUNTS` validation bypass in `vq_overlap`:**
   - `ADJOINT` skips `(keys[q] >> nq) != 0` and `nkeys == 0`, returning `HYQ_E_NUMERIC` instead of `HYQ_E_BACKEND`.
   - `DESTRUCTIVE_SWAP` skips `sum(counts) == s->ov_shots` and propagates `HYQ_E_ARG` instead of `HYQ_E_BACKEND`.
   - **Fix:** Validate every `HYQ_COUNTS` reply up front (`nkeys > 0`, non-NULL arrays, strictly ascending keys, `(nbits < 64 && (keys[q] >> nbits) != 0)` rejected with `nbits = nq` / `2*nq`, overflow-safe `tot == s->ov_shots`), returning `HYQ_E_BACKEND` on any failure.

## `MEDIUM` Findings

1. **`[MEDIUM-01]` `alg/src/qse.c:34-50`:** `hyq__ex_angles_finite` ignores `NaN`/`Inf` in unused `theta` slots; check all `0..c->nparams-1` entries up front.
2. **`[MEDIUM-02]` `alg/src/vqd.c:469-476`:** `hyq_vqd_max_overlap` returns `HYQ_OK` with `0.0` before `VQ_DONE`; require `s->phase == VQ_DONE` (else `HYQ_E_ARG`).
3. **`[MEDIUM-03]` `alg/src/vqd.c:428,440,492` & `py/hyq/excited.py:320-326`:** Validate all 4 `hyq_opt` vtable pointers (`ask`, `tell`, `best`, `error`); reject duplicate borrowed optimizers `[opt, opt]` (C + Python); reject `!isfinite(s->betas[k])` on default `beta = 2.5 * l1 + 1.0`.

## `NON-BLOCKING` Notes & Deviations
- `NON-BLOCKING-01`: `QSE`/`NO-QKD`/`SSVQE` ignore `opts->seed` (`req_id = 1`); mix non-zero `seed` into initial `req_id`.
- `NON-BLOCKING-02`: Consider hiding `_hyq__ex_*` symbols, validating even `len(report.values)` in `subspace_split`, and adding off-diagonal $c_k^\dagger S c_l = 0$ checks.
- Deviations `D1, D3–D10, D12–D13` accepted (subject to `BLOCKER-03` & `MEDIUM-03`). `F1, F2` properly left untouched.
