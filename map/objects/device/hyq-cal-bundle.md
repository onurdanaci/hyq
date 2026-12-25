---
title: "hyq_cal_bundle & Pre-Fused Noise Tables"
description: "Calibration parser, CP-policy validator, and cached 1Q/2Q superoperator/PTM bundle"
type: object
cluster: device
universe: live
status: verified
entity: include/hyq/cal.h
---

# hyq_cal_bundle (`include/hyq/cal.h`)

Opaque calibration bundle (additive to `HYQ_ABI = 3`) holding an owned `hyq_hardware` view alongside pre-fused 1Q (`4x4` complex / 16-double PTM) and 2Q (`16x16` complex / 256-double PTM) noisy-gate tables across odd fold factors.

## Why this shape
Parsing IBM JSON/CSV snapshots, enforcing completely-positive (CP) policies (`HYQ_CP_STRICT`, `HYQ_CP_CLIP_AER`, `HYQ_CP_RESCALE_TIME`), and pre-fusing odd-fold sequences `S(g, ..., f)` offline prevents repeated matrix exponentiation during simulation sweeps and lets `cal_save_cache` / `cal_load_cache` reload `<dir_path>/manifest.json` + `<dir_path>/gates.hyqcal` deterministically.

## Shape
- `hyq_cal_options`: `noise_order`, `two_q_noise_model`, `cp_policy`, `overrot_axis`, `overrot_angle_rad`, `nfolds` (`1 <= nfolds <= HYQ_CAL_MAX_FOLDS = 4`), unique odd `folds[]` (defaults: `DEPOL_FIRST`, `CORRELATED_DEPOL`, `CP_STRICT`, no over-rotation, `{1, 3, 5}`).
- `hyq_cal_bundle`: owns `hyq_hardware hw`, flat payload `pay`, `pairs_i`, and sorted edge lookup `pair_sorted`; exposes `gst_ptm1 = N_j` and untwirled `gst_ptm2 = N_e` for direct drop-in into `hyq_sim_noisy_new(..., HYQ_NOISE_DIRECT_PTM)` and `hyq_compile_new`.
- Supported inputs for `hyq_cal_parse_file` (files > 128 MiB rejected): canonical `hardware.json`, IBM `backend_properties` JSON, Qiskit v2 Target / Runtime JSON (SI units), and IBM Quantum dashboard CSV.
- Noise/gate accessors: `hyq_cal_noise1_{ptm,superop}`, `hyq_cal_noise2_{ptm,superop}(..., twirled)`, `hyq_cal_gate1_{ptm,superop}`, `hyq_cal_gate2_{ptm,superop}` (NULL if non-native, out of range, or fold absent).
- Python wrapper: `HyqCalOptions`, `CalHardware`, `CalBundle` (`py/hyq/cal.py`).

Citations: `include/hyq/cal.h:28`, `include/hyq/cal.h:30`, `include/hyq/cal.h:41`, `include/hyq/cal.h:49`, `include/hyq/cal.h:53`, `include/hyq/cal.h:60`, `include/hyq/cal.h:66`, `include/hyq/cal.h:74`, `cal/src/cal_internal.h:29`, `cal/src/cal_parse.c:1034`, `cal/src/cal_math.c:603`, `cal/src/cal_cache.c:57`, `cal/src/cal_cache.c:129`, `py/hyq/cal.py:27`, `py/hyq/cal.py:88`, `py/hyq/cal.py:130`

## Connected to
- **owns:** bundle-scoped `hyq_hardware` (valid until `hyq_cal_destroy`), `manifest.json` + `gates.hyqcal` cache pair
- **joins:** [hyq-hardware](hyq-hardware.md)
- **looks-like-but-is-not:** caller-owned `hyq_hardware` (`hyq_cal_from_hardware` deep-copies it)

## If you change this
- **Hits:** `cal/`, `py/hyq/cal.py`, root `CMakeLists.txt` (`hyq_shared`), and serialized `gates.hyqcal` caches.
- **Does not hit:** `core/`, `opt/`, `alg/` (additive header includes only `device.h` and `sim.h`).

## Surfaces
| Surface | Role |
|---|---|
| `cal/src/cal_{math,parse,cache}.c` | builds, indexes, persists, and queries bundles |
| `sim/`, `compile/`, `py/hyq/cal.py` | consumes `hyq_cal_hardware` and pre-fused gate/noise tables |

## See
- Source: `include/hyq/cal.h`
