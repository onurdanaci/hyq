# Polemos `RE-AUDIT #1` — `r023b-alg-qse-vqd` (`c53d8c1` / `7b3ec3e` / `7fffe35`)
**Auditor:** `Gemini Carbon (High)` (`65c2a389`, read-only against repo; probes in `/tmp/polemos_r023b/`)
**Verdict:** **`PASS`** (`0 BLOCKER`, `0 MEDIUM`, `0` unresolved findings)

## Resolution Matrix (`7/7` Resolved & Re-Executed Under Strict UBSan)
- **`BLOCKER-01` (`alg/src/vqd.c:87-92,122,225-238,349-362,455,475`):** `vq_ensure` allocates `>= 1` slot; `vq_feed` uses `vq_no_result` on empty replies (`0` `NULL+0` UB on identity-only `H` across all 3 `VQD` modes & `SSVQE`); `vq_concat` checks `int64_t` overflow before `int32_t` shift; `K*np` / `k*np+i` use `size_t`. **RESOLVED**
- **`BLOCKER-02` (`alg/src/qse.c:324-330`):** `ex_gevp` anchors `thr` on `max|sigma|` and rejects `sig[a] < -thr` or `r == 0` with `HYQ_E_NUMERIC` (`100/100` random complex NSD singular `S`, `diag(-1,+1e-11)`, `diag(1,-2)` rejected; noisy-null PSD `diag(1,-1e-9)` kept). **RESOLVED**
- **`BLOCKER-03` (`alg/src/qse.c:400-419,540-553`):** Scaled residual & scaled `sigma` 2-norms accurate to `< 1e-12` at `1e-250`, `1e180`, and `1e290`; non-finite -> `HYQ_E_NUMERIC`. **RESOLVED**
- **`BLOCKER-04` (`alg/src/vqd.c:132-154`):** `vq_overlap` validates all `HYQ_COUNTS` replies up front (`nkeys > 0`, non-NULL, ascending, key range `< 2^nbits`, `counts >= 1`, `tot == ov_shots`) -> `HYQ_E_BACKEND` across all 8 malformed modes. **RESOLVED**
- **`MEDIUM-01` (`alg/src/qse.c:36`):** `hyq__ex_angles_finite` checks all `0..c->nparams-1` slots (rejects `NaN`/`+-Inf` in unused slots). **RESOLVED**
- **`MEDIUM-02` (`alg/src/vqd.c:501`):** `hyq_vqd_max_overlap` returns `HYQ_E_ARG` unless `s->phase == VQ_DONE`. **RESOLVED**
- **`MEDIUM-03` (`alg/src/vqd.c:337-339,448-453,466-468,520`, `py/hyq/excited.py:299-300,316-318`):** All 4 `hyq_opt` vtable pointers checked, duplicate `[opt, opt]` rejected in C & Python, `+Inf` default `beta` rejected at construction. **RESOLVED**
- **`NB-01` declined / `NB-02` deferred:** Accepted.

## Verified Suites (`HYQ_ABI == 3` untouched)
- Air: `test_excited_ubsan` `144/0`, `py/tests/test_excited.py` `155/0`, `check_boundaries.py` `pass`, `links.py` `1318 files, 2551 links, 0 broken`.
- `laptop-01` (Linux CUDA `sm_86` + ASan/UBSan/LSan + py-ASan) and `laptop-02` (`7fffe35`: Darwin C `144/0 x3`, Py `155/0`, ASan Py `155/0`): all **PASS**.
