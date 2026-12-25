# `r022b-ansatz-kernel-library` — `03_polemos` Audit (`a1eca57` / `f3c14d4` / `744c55e`)

- **Auditor:** Carbon (High) (`1fb95869`) — cold read-only audit + live adversarial probes
- **Verdict:** **`FAIL`** (`4` `BLOCKER`, `2` `MEDIUM`, `3` `NON-BLOCKING`)

## 1. `BLOCKER` Findings (Must Fix in Re-Strike #1)

### `BLOCKER-01` — Trap `#38` C heap buffer over-read on unchecked `sample_weights` length
- **Locations:** `py/hyq/ansatz.py:329-332`, `alg/src/qkernel_ext.c:356-360, 385` (compare `py/hyq/algorithms.py:374-376`).
- **Repro:** `ha.QKernelExt(fm.circuit, X, y, mode="helstrom", n_train=4, sample_weights=[1.0])` succeeds with `HYQ_OK` while C reads `opts->sample_weights[0..3]` past a 1-element `ctypes` buffer.
- **Fix:** Materialize `sw_list = list(sample_weights)` and enforce `len(sw_list) == int(o.n_train)` (rejecting `sample_weights is not None` when `o.n_train == 0`) *before* calling C.

### `BLOCKER-02` — Trap `#48` unchecked bound-angle overflow (`scale * theta + shift -> +-Inf`) causing silent `NaN`-CDF `|11...1>` shot collapse (`HYQ_OK`)
- **Locations:** `alg/src/qkernel_ext.c:117-127, 365`, `alg/src/ansatz.c:553, 558, 563`.
- **Repro:** `fm = ha.FeatureMap("zz", 2); Xe = fm.expand([[1e154, 1e154], [0.2, 0.7]])` (`2.0 * 1e308 -> +Inf`): `DESTRUCTIVE_SWAP shots=100` returns `[1.0, 1.0, 1.0, 1.0]` (`HYQ_OK`) and `PQK_SHADOW S=50` returns `[1.0, ..., 1.0]` (`HYQ_OK`).
- **Fix:** Validate finiteness of every bound angle `g->scale * theta[g->param] + g->shift` across `s->items` (and all `N` rows for `EXACT_STATE` / `N == 1`) in `qx_next` before the first request, returning `HYQ_E_NUMERIC`.

### `BLOCKER-03` — Trap `#47` `bool`/truthy coercion, Trap `#38` `c_int32` mod-$2^{32}$ wraparound & `prep_amplitudes` imaginary-part loss
- **Locations:** `py/hyq/ansatz.py:175, 263, 315, 352-357`.
- **Defects:**
  1. `QKernelExt` option loop (`:315`) pre-coerces `bool` with `int(v)` and checks 5 `c_int32` fields (`fidelity_copies`, `rdm_order`, `mom_k`, `clip_psd`, `normalize_diagonal`) against `[0, U64]`, silently wrapping `fidelity_copies=2**32+2 -> 2`, `rdm_order=2**32+1 -> 1`, `mom_k=2**32+1 -> 1`, `clip_psd=2**32 -> 0`.
  2. `final_rot_layer="false"` (`:175`) and `trainable="false"` (`:263`) coerce truthy strings/floats/ints to `1`.
  3. `prep_amplitudes(["1j", "1"])` (`:352-357`) checks `isinstance(a, complex)` *before* conversion, dropping imaginary parts (and accepts `bool`/`str`).
- **Fix:** Use strict `_flag` (`bool` only) on `final_rot_layer`/`trainable`, `_flag01` (`bool` or exact `int` in `{0,1}`) on `clip_psd`/`normalize_diagonal`, route `QKernelExt` options via `_abi.fill_options` rejecting `bool` on all counts/orders/seeds and clamping `c_int32` to `[-2**31, 2**31-1]`, and validate `not isinstance(a, bool) and isinstance(a, numbers.Complex)` before checking `complex(a).imag != 0.0` in `prep_amplitudes`.

### `BLOCKER-04` — Trap `#34` missing exact-noiseless duplicate-row snap & unclamped `SWAP_TEST`/`DESTRUCTIVE_SWAP` `1 + O(1e-15)` overshoot corrupting SMO
- **Locations:** `alg/src/qkernel_ext.c:218-246` (compare `alg/src/qkernel.c:512-519`).
- **Repro:**
  - `SWAP_TEST` on identical rows `X[0] == X[1]` (`K_01 = 1.0000000000000064`) returns `[-1599.0, 4801.0, 1601.0]` even with `clip_psd = 1`.
  - `ADJOINT` on identical rows with opposite labels fits `alpha ~ 10^15` to `8.88e-16` residue and reports `err = 0.0` (vs `r009 QKernel`: `[1.0, 1.0, 1.0], err = 0.3333`).
- **Fix:** Port `alg/src/qkernel.c:512-519` guard to `ADJOINT` (`AVERAGES` & `EXACT_STATE`), `SWAP_TEST`, and unnormalized `DESTRUCTIVE_SWAP`: strictly when `shots_per_entry == 0 && (flags & (HYQ_FLAG_EXACT | HYQ_FLAG_NOISELESS)) == (HYQ_FLAG_EXACT | HYQ_FLAG_NOISELESS)`, clamp `v <= 1.0` and snap `v = 1.0` when `xi == xj` (never when `shots > 0` or noisy).

## 2. `MEDIUM` Findings

### `MEDIUM-01` — Unchecked `N * d` / `N * w` `size_t` overflow & in-place aliasing in `hyq_fmap_expand_features`
- **Locations:** `alg/src/ansatz.c:482-508`, `include/hyq/ansatz.h:146-147`.
- **Fix:** Guard `w > SIZE_MAX / N` before `N * d`, and reject overlapping `[X, X + N*d)` and `[Y, Y + N*w)` when `np > 0 && N > 1` (`HYQ_E_ARG`).

### `MEDIUM-02` — `_pairs_array` exhausts single-pass iterators & Python `*_nparams` return `-1` instead of raising
- **Locations:** `py/hyq/ansatz.py:160-166, 183-187, 206-209, 232-234, 270`.
- **Fix:** Materialize `ps = [tuple(p) for p in pairs]` first and verify `len(p) == 2`; check `isinstance(paulis, str)` when not `None`; raise `HyqError(n, ...)` when `n < 0` in Python `*_nparams`.

## 3. `NON-BLOCKING` Notes
- **`NB-01` (`alg/src/qkernel_ext.c:245`):** use `/ (sqrt(diag[i]) * sqrt(diag[j]))` to avoid intermediate underflow/overflow below `1e-154`.
- **`NB-02` (`alg/src/ansatz.c:582-586`):** optional FWHT for `an_ucr` (`n = 16` takes `2.08 s`).
- **`NB-03` (§5 `NOT tested` triage):** recommend fast regression tests in Re-Strike #1 for `HEA(U3+ECR)` state oracle, `PQK_SHADOW` `mom_k > 1`, `QKernelExt` `SVM` held-out test, and deterministic `DESTRUCTIVE_SWAP` `P_i <= 0 -> HYQ_E_NUMERIC`.

## 4. Verified Clean
- Frozen `HYQ_ABI = 3` headers & `py/hyq/_abi.py`: **0 edits**; `primitives.h` `hyq_owned_circuit_new` cleanly additive.
- `check_boundaries.py`: **`pass`** (zero banned words); `links.py`: **`0 broken`**.
- All ansatz algebra (`HEA`, `RY-CZ`, `NP-Fabric` `QUBIT_GIVENS` & spin-adapted `QNP`, algebraic-JW `UCCSD`, Möttönen prep, Trotter, Warm-Start `QAOA`, `hyq_vqls_ansatz_new`), import-time `struct_size` checks (`48, 48, 56, 104, 48`), and `Handle`/deep-copy lifecycles verified sound.

---

## RE-AUDIT #1 (`501490a..509bccd`) — **`PASS`**

- **Auditor:** Carbon (High) (`1fb95869`) — cold read-only audit + live adversarial probes
- **Findings Remaining:** `0 BLOCKER`, `0 MEDIUM`, `0 NON-BLOCKING`
- **All Fixes Verified:**
  - `BLOCKER-01`: `QKernelExt` materializes `sample_weights` and enforces `len == n_train` before calling C (`py/hyq/ansatz.py:357-362`).
  - `BLOCKER-02`: `qx_angles_ok(s)` checks `scale * theta + shift` finite across all `N` rows & ops in all 6 modes incl. `EXACT_STATE` & `N == 1` (`HYQ_E_NUMERIC`, `alg/src/qkernel_ext.c:128-152`).
  - `BLOCKER-03`: strict `_flag`/`_flag01`, exact `ctypes` field-type ranges (`c_int32` vs `c_uint64`/`c_size_t`), and `prep_amplitudes` `numbers.Complex` validation (`np.complex64` `<Y> = -1.0` preserved).
  - `BLOCKER-04`: `qx_exact(s, flags)` snaps identical rows to `1.0` & clamps `[0, 1]` strictly on exact-noiseless runs (`shots == 0 && (EXACT | NOISELESS)`), leaving noisy/shot runs untouched.
  - `MEDIUM-01`: `hyq_fmap_expand_features` `w > SIZE_MAX / sizeof(double) / N` overflow & half-open overlap guard (`alg/src/ansatz.c:498-503`).
  - `MEDIUM-02`: `_pairs_array` materializes iterators once; `paulis` type check; `*_nparams` raise `HyqError`.
  - `NB-01..03`: `sqrt(diag[i]) * sqrt(diag[j])` + 4 new permanent regression checks (`HEA U3+ECR`, `P_i <= 0`, `PQK_SHADOW mom_k=5`, held-out `SVM`).

### Independent 3-Host Verification (`509bccd`)

| Host | `make test` / `py_bindings` | `test_ansatz` (C) | `py/tests/test_ansatz.py` | Other CUDA Suites |
|---|---|---|---|---|
| `Air` (`HYQ_CUDA=0`) | PASS / `149/0` | `1,201/0` | `105/0` | n/a |
| `laptop-02` (`HYQ_CUDA=0`) | PASS / `149/0` | `1,201/0` (plain + ASan+UBSan) | `105/0` | n/a |
| `laptop-01` **CUDA `sm_86`** | PASS / `149/0` | **`1,201/0`** (plain + ASan+UBSan+LSan) | **`109/0`** CUDA (`|d| 2.50e-16`) | `shadows 157/0`, `primitives 146/0` (`|d| 3.24e-16`) |
