---
title: "hyq_shadow_data & hyq_shadow_estimate"
description: "Local-Clifford classical shadow CSR storage, universal collector, and U-statistic estimators"
type: object
cluster: abi
universe: live
status: verified
entity: include/hyq/shadows.h
---

# hyq_shadow_data & hyq_shadow_estimate (`include/hyq/shadows.h`)

Additive `core.h`-only classical shadows contract: keyed SplitMix64 local-Clifford basis sampling, CSR histogram storage (`hyq_shadow_data`), universal `hyq_alg` collector, bare-bitstring estimators (Pauli/observable median-of-means, 1-RDM, k-RDM for `k <= 4`), and factored `2x2` snapshot estimators (purity, Renyi-2, overlap, dense reconstruction up to 10 qubits).

## Why this shape
Storing per-setting shots as ascending CSR histogram rows avoids materializing $2^n \times 2^n$ matrices for path-(a) estimators (`1 <= n <= 62`), and making the collector a standard `hyq_alg` emitting adjacent `HYQ_COUNTS` items lets `shadow_collect` run identically on `ref_sim`, noisy CPU/GPU simulators, wrappers, and real QPUs.

## Shape
- Basis constants: `HYQ_SHADOW_X = 1`, `HYQ_SHADOW_Y = 2`, `HYQ_SHADOW_Z = 3`; `HYQ_SHADOW_MAX_QUBITS = 62`; overlap policy `HYQ_SHADOW_BASES_{AUTO,SHARED,INDEPENDENT}`.
- `hyq_shadow_data`: opaque creator-owned CSR snapshot store (`hyq_shadow_from_bitstrings`, `hyq_shadow_from_counts`, `hyq_shadow_data_info`, `hyq_shadow_data_bases`, `hyq_shadow_data_row`, `hyq_shadow_data_destroy`).
- `hyq_shadow_collect_options` / `hyq_shadow_collector_new` / `hyq_shadow_collect`: emits `HYQ_COUNTS` items sharing `(circuit, theta, fold)` with content-hashed basis tails (NULL for all-Z).
- `hyq_shadow_estimate`: `{mean, var_mean, ci_low, ci_high, hits, flags, reserved}` (`HYQ_FLAG_MITIGATED` when local readout inverse `(ro_u, ro_d)` is applied).
- `hyq_shadow_renyi2_result`: `{s2_bits, purity_raw, purity_used, was_clamped, reserved, purity}`.
- Degree-2 U-statistic variance guard (Trap #51): `hyq_shadow_purity` returns `INFINITY` for `S < 3` (`K == 1`), falls back to between-block variance when `K >= 2 && S < 3 * K`, and applies Sen/Hoeffding leave-one-setting-out jackknife scaling `4 (n - 1) / (n (n - 2)^2)` for `nb >= 3`.
- Python wrapper: `ShadowData`, `ShadowCollector`, `ShadowEstimate`, `Renyi2Result`, `sample_bases`, `shadow_collect` (`py/hyq/shadows.py`).

Citations: `include/hyq/shadows.h:26`, `include/hyq/shadows.h:31`, `include/hyq/shadows.h:35`, `include/hyq/shadows.h:42`, `include/hyq/shadows.h:45`, `include/hyq/shadows.h:54`, `include/hyq/shadows.h:81`, `include/hyq/shadows.h:87`, `include/hyq/shadows.h:94`, `include/hyq/shadows.h:106`, `include/hyq/shadows.h:116`, `include/hyq/shadows.h:142`, `include/hyq/shadows.h:151`, `include/hyq/shadows.h:158`, `include/hyq/shadows.h:162`, `alg/src/shadows.c:32`, `alg/src/shadows.c:99`, `alg/src/shadows.c:501`, `alg/src/shadows.c:576`, `alg/src/shadows.c:1119`, `alg/src/shadows.c:1143`, `alg/src/shadows.c:1150`, `alg/src/shadows.c:1184`, `alg/src/shadows.c:1258`, `py/hyq/shadows.py:42`, `py/hyq/shadows.py:132`, `py/hyq/shadows.py:150`, `py/hyq/shadows.py:215`, `py/hyq/shadows.py:462`, `py/hyq/shadows.py:509`

## Connected to
- **joins:** [hyq-core-vtables](hyq-core-vtables.md), [hyq-run-loop](../../processes/hyq-run-loop.md), [hyq-ansatz](hyq-ansatz.md) (`HYQ_QKERNEL_EXT_PQK_SHADOW`)
- **looks-like-but-is-not:** `HYQ_COUNTS` raw histogram replies (shadows pair histograms with sampled basis arrays)

## If you change this
- **Hits:** `alg/src/shadows.c`, `py/hyq/shadows.py`, `alg/src/qkernel_ext.c`, `alg/CMakeLists.txt`, and root `CMakeLists.txt` (`hyq_shared`).
- **Does not hit:** `core/`, `compile/`, `sim/`, `cal/`.

## Surfaces
| Surface | Role |
|---|---|
| `alg/src/shadows.c` | CSR storage, SplitMix64 basis sampler, collector `hyq_alg`, path (a)/(b) estimators |
| `py/hyq/shadows.py` | Python `Handle`-borrowed wrapper (`ShadowData`, `ShadowCollector`, `shadow_collect`) |

## See
- Source: `include/hyq/shadows.h`
