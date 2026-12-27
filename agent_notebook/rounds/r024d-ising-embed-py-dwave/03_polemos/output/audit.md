# r024d-ising-embed-py-dwave — `03_polemos` Adversarial Audit Log

## RE-AUDIT #2 (Final Verdict: **`PASS`** — `0 BLOCKER / 0 MEDIUM / 0 NON-BLOCKING`)

- **Auditor:** Carbon (High) (`81a893bd`, cold cross-vendor `research` review) + dynamic verification by Orchestrator (Neon)
- **Target commits:** code `bf8af88` (incl. `RA-6` `b5b2fd9`), 3-host strike verification `a1579f2`
- **Verdict:** **`pass`** — All findings across Audit #1 (`RA-1`–`RA-6`) and Re-Audit #1 (`RA1-1`–`RA1-3`, `RA1-NB1`) are cleanly closed.

### Dynamic Verification Matrix (`bf8af88` via `git archive`)

| Host / Config | `polemos_r024d.c` | `ra1_extra.c` | `polemos_r024d.py` | `ra1_extra.py` | Sanitizers / Hygiene |
|---|---|---|---|---|---|
| Air (Apple Clang `15.0.0`, `+UBSan`, `jaxqml` `scipy 1.14.0`) | **19/0** (`RC=0`) | **1/0** (`RC=0`) | **20/0** (`RC=0`) | **5/1** (`RA1-1b2`: `scipy 1.14.0` setter casts `coo.col` to `int32` before `qising` is called) | `0` UBSan errors; `43/43 qising_*` exports; `0` `hyq` files touched |
| `laptop-01` (GCC `11.4.0`, OpenMP, `ASan+UBSan+LSan`, `scqt_again` `scipy 1.10`) | **19/0** (`RC=0`) | **1/0** (`RC=0`) | **20/0** (`RC=0`) | **6/0** (`RC=0`) | `0` ASan/UBSan/LSan errors |

### Closure Summary (`RA1-1`–`RA1-3`, `RA1-NB1`, `RA-6`, plus `RA-1`–`RA-5`)
- **`RA1-1` (`MEDIUM` -> `CLOSED`):** `as_csr` rejects `dtype` outside `"fiu"` and passes `c.indptr`/`c.indices`/`c.data` uncast (`_coo_of` passes `c.row`/`c.col`/`c.data` uncast); `(ipb[1:] < ipb[:-1]).any()` removes signed `int64` `np.diff` overflow. Independently verified Air's `scipy 1.14.0` `coo.col` setter truncates `int64 -> int32 [0, 1]` before `qising` sees it.
- **`RA1-2` (`MEDIUM` -> `CLOSED`):** Canonical `(mantissa, exp2)` autoscale factor (`frexp`/`ldexp`, zero `+Inf` even on `[-1e308, 1e308]`), 0-ULP clamp to `[rg[0], rg[1]]`, exact-identity unflagged (`!(sm == 0.5 && se - sh == 1)`), and `have_s && se < 1` check for `auto_scale == 0`.
- **`RA1-3` (`MEDIUM` -> `CLOSED`):** `PhysicalQpuAdapter._schedule_struct` materializes `points` once and validates every coordinate with `_abi.check_float`.
- **`RA1-NB1` (`NB` -> `CLOSED`):** Per-spin `tsh[i]` tie-break exponent window prevents cross-component subnormal field flushing.
- **`RA-6` (`NB` -> `CLOSED`):** Registered hardware graph pre-indexed once in `qising_context_set_physical_qpu_callback` (`graph_aedges`, `graph_hw`).
- **`RA-1`–`RA-5` (from `f819a6b` -> `CLOSED`):** Validated CSR buffers & pattern equality, scaled UTC 2-norm, strict int/float/spin guards, square-shape-preserving COO & single-pass iterables, shared hardware-graph validator, `nr==0` / `max_lns_iters==0` gates, non-negative provider IDs, `set_physical_qpu` refused during running call, `BaseException` passthrough.

---

## Prior Audit History (superseded)
- **RE-AUDIT #1 (`f819a6b`):** `FAIL` (`7adcb61`, `0 BLOCKER / 3 MEDIUM / 2 NB`).
- **AUDIT #1 (`84a72de`):** `FAIL` (`7d98ed9`, `3 BLOCKER / 2 MEDIUM / 1 NB`).
