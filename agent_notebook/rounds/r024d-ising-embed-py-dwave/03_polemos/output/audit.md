# r024d-ising-embed-py-dwave — `03_polemos` Adversarial Audit Log

## RE-AUDIT #1 (Active Verdict: **`FAIL`** — `0 BLOCKER / 3 MEDIUM / 2 NON-BLOCKING`)

- **Auditor:** Carbon (High) (`81a893bd`, cold cross-vendor `research` review) + dynamic verification by Orchestrator (Neon)
- **Target commit:** `f819a6b` (`git diff 84a72de..f819a6b`)
- **Verdict:** **`fail`** — All **`BLOCKER`s closed (`0` remaining!)**: original `polemos_r024d.c` **`19/0`** and `polemos_r024d.py` **`20/0`** on both Air and `laptop-01` (`0` sanitizer/leak errors). Static re-audit uncovered **3 `MEDIUM` residual/introduced bugs (`RA1-1`–`RA1-3`)** and **2 `NON-BLOCKING` notes (`RA1-NB1`, `RA-6`)**.
- **Supplemental reproducers:**
  - `polemos_r024d_ra1_extra.c` (`/Users/odanaci/.gemini/antigravity/brain/22fb4b84-a5a3-42a8-a1ca-fe0a3137d83c/scratch/polemos_r024d_ra1_extra.c`)
  - `polemos_r024d_ra1_extra.py` (`/Users/odanaci/.gemini/antigravity/brain/22fb4b84-a5a3-42a8-a1ca-fe0a3137d83c/scratch/polemos_r024d_ra1_extra.py`)

### Dynamic Test Matrix (`f819a6b` via `git archive`)

| Host / Config | `polemos_r024d.c` | `polemos_r024d.py` | `ra1_extra.c` | `ra1_extra.py` | Sanitizers |
|---|---|---|---|---|---|
| Air (Apple Clang `15.0.0`, `+UBSan`, `jaxqml`) | **19/0** (`RC=0`) | **20/0** (`RC=0`) | **0/1** (`RA1-2`) | **0/6** (`RA1-1`, `RA1-3`) | `0` UBSan errors |
| `laptop-01` (GCC `11.4.0`, `ASan+UBSan+LSan`, `scqt_again`) | **19/0** (`RC=0`) | **20/0** (`RC=0`) | **0/1** (`RA1-2`) | **0/6** (`RA1-1`, `RA1-3`) | `0` ASan/UBSan/LSan errors |

### Surviving / Newly Introduced Findings (`0` `BLOCKER`, `3` `MEDIUM`, `2` `NB`)

| ID | Severity | Location (`path:line`) | Live Reproducer & Discrepancy | Required Fix |
|---|---|---|---|---|
| **`RA1-1`** | **`MEDIUM`** | `py/qising/solvers.py:44, 69-77`, `py/qising/core.py:210-219` | `RA1-1a`: `as_csr` accepts `sp.csr_matrix(np.eye(2, dtype=bool))` (`Trap #47`). `RA1-1b`/`b2`: `scipy.sparse` fast paths cast `int64` `indices`/`col` `>= 2^31` to `int32` before `_ptr_array` bounds check (wrapping `2^32 + 1 -> 1`). `RA1-1c`: `np.diff(ipb) < 0` overflows signed `int64` on `[0, 5e18, -5e18, 0]`, leaking to C (`QisingError` instead of `ValueError`). | In `as_csr` check `c.data.dtype.kind in "fiu"` and pass `c.indptr, c.indices, c.data` directly to `Csr(...)`; in `_coo_of` pass `c.row, c.col, c.data` directly to `_ptr_array`; replace `(np.diff(ipb) < 0).any()` with `(ipb[1:] < ipb[:-1]).any()`. |
| **`RA1-2`** | **`MEDIUM`** | `ising/src/minorminer_embed.cpp:399-401, 453-471` | `RA1-2`: `h={64.0, -16.0}` into valid wide `h_range=[-1e308, 1e308]` pre-normalizes `hp` to `(0.5, -0.125)`, then `s = 1e308 / 0.5 = +Inf` skips scaling, leaving `hp=(0.5, -0.125)` silently mutated by `2^-7` without `QISING_FLAG_AUTOSCALED`. | Compute autoscale factor as `(sm, se)` via `frexp(rg) / frexp(c)` and apply `ldexp(c * sm, se)` clamped to `[rg[0], rg[1]]` (stamping `QISING_FLAG_AUTOSCALED` when `ldexp(sm, se - sh) != 1.0`). |
| **`RA1-3`** | **`MEDIUM`** | `py/qising/core.py:609-613` | `RA1-3a`/`b`: `PhysicalQpuAdapter._schedule_struct` still uses `float(p[0])`/`float(p[1])`, silently coercing `bool` (`(False, True)`) and `str` (`("0.0", "1.0")`) and crashing `len(pts)` on generators. | Materialize `pts = list(...)` and convert via `_abi.check_float("schedule time_us", p[0])` and `_abi.check_float("schedule s_frac", p[1])`. |
| **`RA1-NB1`** | **`NON-BLOCKING`** | `ising/src/minorminer_embed.cpp:495-497` | Tie-break `tsh` uses global `b->max_abs` instead of per-spin max, potentially flushing `< 9e-305` fields when an unrelated coupler exceeds `2^960`. | Optional: per-spin shift. |
| **`RA-6`** | **`NON-BLOCKING`** | `ising/src/minorminer_embed.cpp:312, 387` | `active_edges(graph)` sorted before cache lookup on cache hits. | Optional: precompute on `set_physical_qpu_callback`. |

### Re-Strike #2 Gate
`polemos_r024d.c` (**19/19**), `polemos_r024d.py` (**20/20**), `polemos_r024d_ra1_extra.c` (**1/1**), and `polemos_r024d_ra1_extra.py` (**6/6**) must all pass with `0` sanitizer/leak errors on both Air (`+UBSan`, `jaxqml`) and `laptop-01` (`ASan+UBSan+LSan`, `scqt_again`).

---

## Audit #1 History (`84a72de` — superseded)
- `FAIL` (`7d98ed9`): `3` `BLOCKER` (`RA-1`–`RA-3`), `2` `MEDIUM` (`RA-4`–`RA-5`), `1` `NB` (`RA-6`); C `10/9`, py `2/18` identically on both hosts. All `BLOCKER`s and original probes verified closed at `f819a6b` (`19/0` C, `20/0` py).
