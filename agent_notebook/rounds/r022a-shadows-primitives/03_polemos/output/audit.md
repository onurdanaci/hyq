# `r022a-shadows-primitives` — `03_polemos` Audit (`1668cc2` / `05c2042`)

- **Auditor:** Carbon (High) (`732c349b`) — cold read-only audit + live adversarial probes
- **Verdict:** **`FAIL`** (`2` `BLOCKER`, `1` `MEDIUM`, `1` `NON-BLOCKING`)

## 1. Findings Requiring Re-Strike #1

### `BLOCKER-01` — Trap `#47` `bool` / `float` / non-`bool` bypasses (`py/hyq/shadows.py`, `py/hyq/primitives.py`)
- **Locations:** `py/hyq/shadows.py:390, 424, 436-438, 449`; `py/hyq/primitives.py:181-185, 239-243, 330`.
- **Reproducer:**
  1. `ShadowData.overlap(db, [0, 1], shared_bases=False)`: in Python `False == 0` (`HYQ_SHADOW_BASES_AUTO`), so `AUTO` auto-detects identical bases and runs **`SHARED`** (omitting `s == t`) — the exact **opposite** of `False`! Passing `1.0` crashes inside `ctypes` with `ArgumentError`.
  2. `_imag` / `_mode` in `py/hyq/primitives.py:181-185, 239-243` silently coerce `bool` and crash on `float`.
  3. `project_cptp="false"`, `clamp_physical="false"`, `use_averages="false"` evaluate truthy (`1`) instead of rejecting non-`bool`.
- **Fix:** In `overlap`, `_imag`, `_mode`, reject `bool` and require `isinstance(v, int)` (via `_abi.check_int`) whenever `not isinstance(v, str)`. On `project_cptp`, `clamp_physical`, `use_averages`, enforce `if not isinstance(flag, bool): raise TypeError(...)`. Add regression tests in `py/tests/test_shadows.py` & `py/tests/test_primitives.py`.

### `BLOCKER-02` — U-statistic `var_mean` collapses to `0.0` (false zero-width CI) & misses finite-block jackknife DOF correction (`alg/src/shadows.c`)
- **Locations:** `alg/src/shadows.c:1066-1079` (`hyq_shadow_purity`), `1087-1107` (`hyq_shadow_renyi2`), `1129-1149` (`hyq_shadow_overlap`).
- **Root Cause:** For degree-2 symmetric kernels when block size `nb == 2` (`S == 2` or `S == 2 * mom_k`) or `1 × 1` independent overlap (`S_rho == mom_k`), `h1[s] - bm[b] == 0.0` algebraically:
  - Bell state `da.purity([0, 1], mom_k=10)` with `S=20` returns **`mean=0.25, var_mean=0.0, ci=[0.25, 0.25]`** (true value `1.0` is $\infty\,\sigma$ outside CI!).
  - Bell state `da.overlap(dc, [0, 1], mom_k=20, shared_bases="independent")` returns **`mean=0.25, var_mean=0.0, ci=[0.25, 0.25]`**.
  - At small `nb >= 3`, omitting `(nb - 2)` in Hoeffding's H-decomposition underestimates $\zeta_1$ (e.g. `4.5×` too small at `nb = 3`).
- **Fix:**
  1. `purity` / `renyi2`: `S < 3` -> `var_mean = INFINITY` (`ci = [-inf, +inf]`); `K >= 2 && S < 3 * K` -> between-block variance $\frac{1}{K(K-1)}\sum_b (U_b - \bar U)^2$; when every block has `nb >= 3`, use Sen/Hoeffding finite-block jackknife $\hat{V}_b = \frac{4(n_b-1)}{n_b(n_b-2)^2}\sum_s (\bar h_s - U_b)^2$, combined as $\frac{1}{K^2}\sum_b \hat{V}_b$.
  2. `overlap`: same rule for `shared` (`h10` and `h01`); for `!shared`, `S_rho < 2 && S_sigma < 2` -> `INFINITY`, `K >= 2 && (S_rho < 2*K || S_sigma < 2*K)` -> between-block variance, else per-block $\frac{1}{n_r(n_r-1)}\sum_s (\bar h_{10,s}-U_b)^2 + \frac{1}{n_s(n_s-1)}\sum_t (\bar h_{01,t}-U_b)^2$ divided by $K^2$ (omitting a 1-element side cleanly). Add regression tests for `S=2`, `S=2*K`, `S=K` independent, and `nb=3`.

### `MEDIUM-01` — C-level validation discrepancies & `struct_size` contract (`alg/src/shadows.c`, `alg/src/primitives.c`)
- **Locations:** `alg/src/shadows.c:241-247, 315-328, 501, 529-533, 662`; `alg/src/primitives.c:515, 526-538`.
- **Fixes:**
  1. Validate `isfinite(theta[p])` for **all** `0 <= p < c->nparams` in `cl_next` and `pr_angles_ok` (not only referenced params) so `RefStatevector` and `NoiselessSim` agree.
  2. Scrub `param < 0` to `param = -1, scale = 0.0` for `a = 0..2` in `hyq_shadow_collector_new` (matching `primitives.c:121`).
  3. Enforce `struct_size != sizeof(...)` (not `<`) at `shadows.c:501, 662` and `primitives.c:515`, and validate `out->struct_size == 0 || out->struct_size == sizeof(*out)` in `hyq_shadow_data_info` (`shadows.c:241`) before `memset`.

### `NON-BLOCKING-01` — `OwnedCircuit(Handle)` & `-0.0` in `hyq_shadow_renyi2`
- **Locations:** `py/hyq/primitives.py:109-162`; `alg/src/shadows.c:1105`.
- Make `OwnedCircuit` subclass `Handle` for `.closed` / `with ...:` / Trap `#38` borrow counting; clamp `out->s2_bits = out->purity_used >= 1.0 ? 0.0 : -log2(out->purity_used);`.

## 2. Verified Clean
- Frozen `HYQ_ABI = 3` headers & `py/hyq/_abi.py`: **0 edits**.
- `check_boundaries.py`: **`pass`** (zero banned words); `links.py`: **`0 broken`**.
- All 18 `core.h` controlled gates: exact zero relative-phase error.
- Overlap (`CTRL_BOTH` & `CTRL_UDAG_U`), matrix-element QWC, destructive SWAP (`2n`), ancilla SWAP (`2n+1`), multi-copy SWAP, generalized Helstrom (`<= 62Q`): algebraically exact.
- Shadows `{1,2,3}` encoding, unbiased mod-3 `SplitMix64`, CSR/Trap #19/#31/#35/#48/#49, per-snapshot linear-sum MoM, local readout inverse, `1-RDM`/`k-RDM`/SGS, `s < t` pairing, and dense `m <= 10` fast transform: mathematically sound.

---

## RE-AUDIT #1 (`dc78c6a..7ecbc87`) — **`PASS`**

- **Auditor:** Carbon (High) (`732c349b`) — cold read-only audit on exact `7ecbc87` blobs (`git show`)
- **Fleet Verification:** Helium Fleet Runner (`748c075e`) — clean `git archive 7ecbc87` across `Air`, `laptop-02`, and `laptop-01` (RTX 3050 Ti `sm_86` CUDA + ASan/UBSan/LSan)
- **Findings Remaining:** `0 BLOCKER`, `0 MEDIUM`, `0 NON-BLOCKING`

| ID | Status | Verification in `7ecbc87` |
|---|---|---|
| `BLOCKER-01` | **RESOLVED** | `shared_bases`, `_imag`, `_mode` enforce exact `str` or non-`bool` `int` (`TypeError` on `bool`/`float`); `project_cptp`, `clamp_physical`, `use_averages` enforce `isinstance(..., bool)`. |
| `BLOCKER-02` | **RESOLVED** | `purity`/`renyi2`/`overlap` return `INFINITY` at 0 DOF, between-block variance when any block is too small, and exact Sen/Hoeffding/Lehmann leave-one-setting-out jackknife (`(nb - 2)^{-2}`) otherwise (`1e-12` vs brute force). |
| `MEDIUM-01` | **RESOLVED** | `cl_next`/`pr_angles_ok` validate `isfinite(theta[i])` across all `0..nparams-1`; `hyq_shadow_collector_new` scrubs `param < 0 => scale = 0.0`; exact `struct_size != sizeof(...)` (and `0 || exact` in `hyq_shadow_data_info`). |
| `NON-BLOCKING-01` | **RESOLVED** | `OwnedCircuit(Handle)` provides `.closed`, `with`, and Trap `#38` borrow counting; `hyq_shadow_renyi2` maps `purity_used >= 1.0` to `+0.0`. |

### Independent 3-Host Verification (`7ecbc87`)

| Host | `make test` / `py_bindings` | `test_shadows` (C) | `test_primitives` (C) | `py/tests/test_shadows.py` | `py/tests/test_primitives.py` |
|---|---|---|---|---|---|
| `Air` (`HYQ_CUDA=0`) | PASS / `149/0` | `30,277/0` (plain + UBSan) | `234/0` (plain + UBSan) | `151/0` | `141/0` |
| `laptop-02` (`HYQ_CUDA=0`) | PASS / `149/0` | `30,277/0` (ASan+UBSan) | `234/0` (ASan+UBSan) | `151/0` | `141/0` |
| `laptop-01` **CUDA `sm_86`** | PASS / `149/0` | **`30,277/0`** (ASan+UBSan+LSan) | **`234/0`** (ASan+UBSan+LSan) | **`157/0`** CUDA | **`146/0`** CUDA (`|d| 3.24e-16`) |
