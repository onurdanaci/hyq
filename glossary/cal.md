# Calibration Parser & Pre-Fused Noisy-Gate Cache (`cal.h` & `py/hyq/cal.py`)

Additive to `HYQ_ABI = 3` (`r015`, closed).
Sources: [cal.h](../include/hyq/cal.h), [cal.py](../py/hyq/cal.py). Companion chapter: [wiki/03 — Noise Physics & Complete Positivity](../wiki/03-noise-physics-and-cp.md).
[cal.h](../include/hyq/cal.h) includes **only** [device.h](../include/hyq/device.h) and [sim.h](../include/hyq/sim.h) (pure C99 and C++17 clean).

```python
from hyq import CalBundle, Compiler, NoisySim, _abi
with CalBundle.from_file("hardware_configs/ibmq-ourense-2019-09-29", cp_policy=_abi.HYQ_CP_CLIP_AER) as b:
    sim = NoisySim(b.hardware, Compiler(b.hardware), noise_order=_abi.HYQ_NOISE_DIRECT_PTM)
    b.save_cache("/tmp/ourense_cache")
```

## 1. Conventions & Pre-Fused Gate Definitions

Conventions match `sim/` (`PTM_PAULI`, `DENSITY_MAT`, `SUPEROP_2N`):

- **1Q PTM:** `16` doubles, row-major, Pauli order `(I, X, Y, Z)`: `R[a*4 + b] = Tr(P_a E(P_b)) / 2`.
- **2Q PTM:** `256` doubles, row-major, `a = a0 + 4*a1` (`a0` = digit of `q0 = pairs[2*e]`, low digit).
- **1Q superop:** `4x4` complex (`32` doubles interleaved `[re, im]`), column-stacked `vec(rho)` index `s = r + 2*c`; entry `(s_out, s_in)` at `2*(s_out*4 + s_in)`.
- **2Q superop:** `16x16` complex (`512` doubles interleaved), `s = r + 4*c = r0 + 2*r1 + 4*c0 + 8*c1` (bit `0` = `q0`).
- **Noise tables:** `N_j` (1Q gate noise of qubit `j`, after the gate and coherent over-rotation `V`) and `N_e` (2Q gate noise of directed pair `e`, listed orientation). `twirled = 1` is the exact Pauli twirl `diag(diag(N_e))`.
- **Pre-fused odd folds** `f` (sequence `g, g^dag, g, ..., g` of `f` gates, each followed by its noise):
  - 1Q: `S(g, j, f) = (N_j V U_g) [ (N_j V U_g^dag) (N_j V U_g) ]^((f-1)/2)` for `g` in `{HYQ_SX, HYQ_X} & native_mask`.
  - 2Q: `S(g, e, tw, f) = (N_e(tw) U_g) [ (N_e(tw) U_g^dag) (N_e(tw) U_g) ]^((f-1)/2)` for `g` in `{HYQ_CX, HYQ_CZ, HYQ_ECR, HYQ_SWAP} & native_mask`.

## 2. Constants & Options (`cal.h`)

`enum { HYQ_CAL_MAX_FOLDS = 4 };`

### `hyq_cal_options`

| Field | Type | Default (`hyq_cal_options_init`) & Notes |
|---|---|---|
| `struct_size` | `size_t` | `sizeof(hyq_cal_options)` |
| `noise_order` | `int32_t` | `HYQ_NOISE_DEPOL_FIRST` (`DEPOL_FIRST`, `THERMAL_FIRST`, or `DIRECT_PTM`) |
| `two_q_noise_model` | `int32_t` | `HYQ_2Q_CORRELATED_DEPOL` (`CORRELATED_DEPOL` or `LOCAL_DEPOL`) |
| `cp_policy` | `int32_t` | `HYQ_CP_STRICT` (`STRICT`, `CLIP_AER`, or `RESCALE_TIME`) |
| `overrot_axis` | `int32_t` | `HYQ_OVERROT_NONE` (`NONE`, `XY`, or `Z`) |
| `overrot_angle_rad` | `double` | `0.0` — coherent residual angle `delta` absorbed offline |
| `nfolds` | `int32_t` | `3` (valid `1 <= nfolds <= HYQ_CAL_MAX_FOLDS`) |
| `folds` | `int32_t[4]` | `{1, 3, 5}` — strictly unique odd integers `>= 1` (entries past `nfolds` ignored) |

## 3. Auto-Detected Input Formats & Two-File Cache

`hyq_cal_parse_file` auto-detects 4 formats (files larger than `128 MiB` are rejected):

1. `hyq` canonical `hardware.json`
2. IBM `backend_properties` JSON
3. Qiskit v2 `Target` / Runtime JSON (`qubit_properties` in SI units: seconds, Hz; instruction durations in seconds)
4. IBM Quantum dashboard CSV

`hyq_cal_save_cache(b, dir_path, err_buf, err_cap)` writes two files into an existing directory:
- `<dir_path>/manifest.json`
- `<dir_path>/gates.hyqcal`

Error reporting: constructors return `NULL` (`save` returns a negative `HYQ_E_*` code) and write a NUL-terminated diagnostic into `err_buf[err_cap]` when `err_buf != NULL` and `err_cap > 0`.

## 4. `DIRECT_PTM` Plug-In via `hyq_cal_hardware`

`hyq_cal_hardware(b)` returns a bundle-owned `const hyq_hardware *` valid until `hyq_cal_destroy(b)`:
- `T2` / `T2star` hold the effective values (capped at `2*T1` under `HYQ_CP_CLIP_AER`).
- `gst_ptm1 = N_j` and `gst_ptm2 = untwirled N_e`.
- Plugs directly into `hyq_sim_noisy_new` with `HYQ_NOISE_DIRECT_PTM` (using the same `overrot_*` options) and into `hyq_compiler_new` unchanged.

## 5. C99 API — All 19 `hyq_cal_*` Prototypes (`cal.h`)

```c
typedef struct hyq_cal_bundle hyq_cal_bundle;

/* Options & lifecycle */
void            hyq_cal_options_init(hyq_cal_options *opts);
hyq_cal_bundle *hyq_cal_parse_file(const char *path, const hyq_cal_options *opts, char *err_buf, size_t err_cap);
hyq_cal_bundle *hyq_cal_from_hardware(const hyq_hardware *hw, const hyq_cal_options *opts, char *err_buf, size_t err_cap);
int             hyq_cal_save_cache(const hyq_cal_bundle *b, const char *dir_path, char *err_buf, size_t err_cap);
hyq_cal_bundle *hyq_cal_load_cache(const char *dir_path, char *err_buf, size_t err_cap);
void            hyq_cal_destroy(hyq_cal_bundle *b);  /* safe on NULL */

/* Hardware view & metadata */
const hyq_hardware *hyq_cal_hardware(const hyq_cal_bundle *b);
int32_t             hyq_cal_nfolds(const hyq_cal_bundle *b);
int32_t             hyq_cal_fold_at(const hyq_cal_bundle *b, int32_t fold_idx);   /* 0 if out of range */
int32_t             hyq_cal_cp_clipped_count(const hyq_cal_bundle *b);            /* qubits + pairs clipped/rescaled */
int32_t             hyq_cal_find_pair(const hyq_cal_bundle *b, int32_t q0, int32_t q1);  /* directed edge, -1 if absent */

/* Noise tables (element counts in comments) */
const double *hyq_cal_noise1_ptm(const hyq_cal_bundle *b, int32_t q);                             /* 16 */
const double *hyq_cal_noise1_superop(const hyq_cal_bundle *b, int32_t q);                         /* 32 */
const double *hyq_cal_noise2_ptm(const hyq_cal_bundle *b, int32_t pair_idx, int32_t twirled);     /* 256 */
const double *hyq_cal_noise2_superop(const hyq_cal_bundle *b, int32_t pair_idx, int32_t twirled); /* 512 */

/* Pre-fused gate tables (NULL if non-native, out of range, or fold absent) */
const double *hyq_cal_gate1_ptm(const hyq_cal_bundle *b, int32_t gate, int32_t q, int32_t fold);                        /* 16 */
const double *hyq_cal_gate1_superop(const hyq_cal_bundle *b, int32_t gate, int32_t q, int32_t fold);                    /* 32 */
const double *hyq_cal_gate2_ptm(const hyq_cal_bundle *b, int32_t gate, int32_t pair_idx, int32_t twirled, int32_t fold);     /* 256 */
const double *hyq_cal_gate2_superop(const hyq_cal_bundle *b, int32_t gate, int32_t pair_idx, int32_t twirled, int32_t fold); /* 512 */
```

## 6. Python Wrapper (`py/hyq/cal.py`)

Both `CalBundle` and `CalHardware` are re-exported from top-level `hyq` (`__init__.py`).

| Class / Member | Role |
|---|---|
| `HyqCalOptions` | `ctypes.Structure` mirror of `hyq_cal_options` (`HYQ_CAL_MAX_FOLDS = 4`). |
| `CalBundle(Handle)` | Owns one `hyq_cal_bundle *`. Constructors: `from_file(path, folds=(1, 3, 5), **options)` (appends `hardware.json` when `path` is a directory), `from_hardware(hw, folds=(1, 3, 5), **options)`, `load_cache(dir_path)`. Method: `save_cache(dir_path)` (creates directory with `mkdir(parents=True, exist_ok=True)`). |
| `CalBundle` properties & lookups | `hardware -> CalHardware`, `nfolds`, `folds`, `cp_clipped_count`, `find_pair(q0, q1)`. |
| `CalBundle` table accessors | `noise1_ptm(q)`, `noise1_superop(q)`, `noise2_ptm(pair_idx, twirled=0)`, `noise2_superop(pair_idx, twirled=0)`, `gate1_ptm(gate, q, fold=1)`, `gate1_superop(gate, q, fold=1)`, `gate2_ptm(gate, pair_idx, twirled=0, fold=1)`, `gate2_superop(gate, pair_idx, twirled=0, fold=1)`. PTMs return tuples of `float`; superops return tuples of `complex` (`16` or `256` entries). |
| `CalHardware` | Borrowing view of bundle-owned `hyq_hardware` (`name`, `nqubits`, `npairs`, `native_mask`, `ptr`, `table(key) -> tuple`, `release()`). Calls `bundle._retain()` on init and `bundle._release()` on `release()` / `__del__` (Trap #38): closing `CalBundle` while any `CalHardware` view is alive marks it closed immediately while deferring `hyq_cal_destroy` until the last view exits. |
