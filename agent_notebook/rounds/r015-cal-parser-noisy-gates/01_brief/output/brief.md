# `r015-cal-parser-noisy-gates` — `01_brief` (Carbon Pre-Vetted)

- **Owner:** Orchestrator (Neon) + Carbon (High) · **Assigned `02_strike`:** Claude Opus Hitman · **Auditor `03_polemos`:** Carbon
- **Hard Constraint:** **ZERO edits** to frozen `HYQ_ABI = 3` headers (`include/hyq/{core,device,opt,compile,sim,alg}.h`) or existing C/C++ sources in `core/`, `compile/`, `sim/`, `opt/`, `alg/`. All public additions go in the new additive header `include/hyq/cal.h` (`#include`ing **only** `"device.h"` and `"sim.h"`).
- **Allowed Deliverables:** `include/hyq/cal.h`, `cal/{src/,tests/,Makefile,CMakeLists.txt}`, `py/hyq/cal.py`, additive export in `py/hyq/__init__.py`, `py/tests/test_cal.py`, root `Makefile` & `CMakeLists.txt` wiring (`cal/src/*.c` into `libhyq.{dylib,so}`, `test-cal` target, `cal` subdirectory in `CMakeLists.txt`, `header_check.stamp` already globs `include/hyq/*.h`), run records in `runs/`, and `02_strike/output/{strike-report.md,check.md}`.
- **Boundary Firewall:** `_tools/check_boundaries.py` already enforces `cal/` `#include` isolation (`alg.h`, `opt.h`, `compile.h`, `Python.h`, `qiskit.h` forbidden) and zero banned domain words (`{epanet, wntr, pump, molecule, orbital}`) in `include/`, `cal/`, `py/`.
- **Fleet:** Verify on Air (UBSan, **NO ASan**, Trap #23), `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`, GCC 11.4 + ASan+UBSan+LSan), `laptop-02` (`danac001@surf-macbookpro`, AppleClang 21 + ASan+UBSan). **NEVER use `snellius`.**

---

## 1. Additive C99 Public API (`include/hyq/cal.h`)

Pure C99 **and** C++17 clean (`-std=c99 -pedantic -Wall -Wextra -Werror` and `-std=c++17 -Wall -Wextra -Werror`). Opaque handle `typedef struct hyq_cal_bundle hyq_cal_bundle;`.

```c
enum { HYQ_CAL_MAX_FOLDS = 4 };

typedef struct {
    size_t  struct_size;
    int32_t noise_order;                /* HYQ_NOISE_DEPOL_FIRST | HYQ_NOISE_THERMAL_FIRST | HYQ_NOISE_DIRECT_PTM */
    int32_t two_q_noise_model;          /* HYQ_2Q_CORRELATED_DEPOL | HYQ_2Q_LOCAL_DEPOL */
    int32_t cp_policy;                  /* HYQ_CP_STRICT | HYQ_CP_CLIP_AER | HYQ_CP_RESCALE_TIME */
    int32_t overrot_axis;               /* HYQ_OVERROT_NONE | HYQ_OVERROT_XY | HYQ_OVERROT_Z */
    double  overrot_angle_rad;          /* coherent residual angle delta absorbed offline */
    int32_t nfolds;                     /* 1 <= nfolds <= HYQ_CAL_MAX_FOLDS */
    int32_t folds[HYQ_CAL_MAX_FOLDS];   /* strictly unique odd integers >= 1 */
} hyq_cal_options;
```

- `void hyq_cal_options_init(hyq_cal_options *opts);`
  - Defaults: `struct_size = sizeof(hyq_cal_options)`, `noise_order = HYQ_NOISE_DEPOL_FIRST`, `two_q_noise_model = HYQ_2Q_CORRELATED_DEPOL`, `cp_policy = HYQ_CP_STRICT`, `overrot_axis = HYQ_OVERROT_NONE`, `overrot_angle_rad = 0.0`, `nfolds = 3`, `folds = {1, 3, 5, 0}`.
- **Constructors & Persistence** (all write concise diagnostic text to `err_buf[err_cap]` on failure when `err_buf && err_cap > 0`, returning `NULL` or negative `HYQ_E_*` code):
  - `hyq_cal_bundle *hyq_cal_parse_file(const char *path, const hyq_cal_options *opts, char *err_buf, size_t err_cap);`
  - `hyq_cal_bundle *hyq_cal_from_hardware(const hyq_hardware *hw, const hyq_cal_options *opts, char *err_buf, size_t err_cap);`
  - `int hyq_cal_save_cache(const hyq_cal_bundle *b, const char *dir_path, char *err_buf, size_t err_cap);`
  - `hyq_cal_bundle *hyq_cal_load_cache(const char *dir_path, char *err_buf, size_t err_cap);`
  - `void hyq_cal_destroy(hyq_cal_bundle *b);` (safe on `NULL`)
- **Accessors & Pre-Fused Superoperator Lookups:**
  - `const hyq_hardware *hyq_cal_hardware(const hyq_cal_bundle *b);`
    - Returns a bundle-owned `hyq_hardware` with `gst_ptm1` (`[nqubits * 16]`) and `gst_ptm2` (`[npairs * 256]`) **pre-populated** with the synthesized standalone noise PTMs (`N_j` / untwirled `N_e`) for zero-change `HYQ_NOISE_DIRECT_PTM` plug-in into `hyq_sim_noisy_new`, AND valid for `hyq_compile_new`.
  - `int32_t hyq_cal_nfolds(const hyq_cal_bundle *b);`
  - `int32_t hyq_cal_fold_at(const hyq_cal_bundle *b, int32_t fold_idx);` (returns `0` if out of range)
  - `int32_t hyq_cal_cp_clipped_count(const hyq_cal_bundle *b);` (count of qubits/pairs clipped or rescaled under `CP_CLIP_AER` / `CP_RESCALE_TIME`)
  - `int32_t hyq_cal_find_pair(const hyq_cal_bundle *b, int32_t q0, int32_t q1);` (returns directed edge index `0..npairs-1`, or `-1` if absent)
  - `const double *hyq_cal_noise1_ptm(const hyq_cal_bundle *b, int32_t q);` (`16` doubles, `NULL` if out of range)
  - `const double *hyq_cal_noise1_superop(const hyq_cal_bundle *b, int32_t q);` (`32` doubles, interleaved `[re, im]`)
  - `const double *hyq_cal_noise2_ptm(const hyq_cal_bundle *b, int32_t pair_idx, int32_t twirled);` (`256` doubles; `twirled in {0, 1}`)
  - `const double *hyq_cal_noise2_superop(const hyq_cal_bundle *b, int32_t pair_idx, int32_t twirled);` (`512` doubles, interleaved `[re, im]`)
  - `const double *hyq_cal_gate1_ptm(const hyq_cal_bundle *b, int32_t gate, int32_t q, int32_t fold);` (`16` doubles; `gate in {HYQ_SX, HYQ_X}` & in `native_mask`; `NULL` if unavailable)
  - `const double *hyq_cal_gate1_superop(const hyq_cal_bundle *b, int32_t gate, int32_t q, int32_t fold);` (`32` doubles)
  - `const double *hyq_cal_gate2_ptm(const hyq_cal_bundle *b, int32_t gate, int32_t pair_idx, int32_t twirled, int32_t fold);` (`256` doubles; `gate in {HYQ_CX, HYQ_CZ, HYQ_ECR, HYQ_SWAP}` & in `native_mask`)
  - `const double *hyq_cal_gate2_superop(const hyq_cal_bundle *b, int32_t gate, int32_t pair_idx, int32_t twirled, int32_t fold);` (`512` doubles)
- **Validation Rules:**
  - Reject `opts->struct_size != sizeof(hyq_cal_options)`, non-odd / `< 1` / duplicate folds, `nfolds < 1 || nfolds > HYQ_CAL_MAX_FOLDS`, invalid enum values, non-finite `overrot_angle_rad`, `nqubits < 1 || nqubits > 1024`, `npairs < 0 || npairs > (1 << 20)`, non-finite or out-of-range `T1 > 0`, `T2 > 0`, `T2star > 0`, `t1/t2 >= 0`, `eps1/eps2/ro_u/ro_d in [0, 1]`, `pairs` outside `[0, nqubits-1]`, self-edges `q0 == q1`, or duplicate directed pairs.
  - Enforce **Traps #6, #24, #25** identically to `sim/src/hyq_sim.cpp`:
    - `HYQ_CP_STRICT`: return error naming offending qubit (`Q<j>`) or pair (`pair (q0,q1)`) when `eps` sits below the `T1/T2` relaxation floor or `T2 > 2*T1`.
    - `HYQ_CP_CLIP_AER` and `HYQ_CP_RESCALE_TIME`: match `sim`'s exact calibration math and increment `cp_clipped_count` per clipped/rescaled entity.
    - When `opts->noise_order == HYQ_NOISE_DIRECT_PTM`, require non-NULL `gst_ptm1` (and `gst_ptm2` if `npairs > 0`), validate finiteness, unitality/TP (`|R[0]-1| < 1e-9`, `|R[0,1..]| < 1e-9`), and CP (`min_choi_eig >= -1e-9`).

---

## 2. Four Auto-Detected Calibration Input Formats (Pure C99, Zero External Deps)

`hyq_cal_parse_file` reads the file safely (bounded size check, e.g., reject `> 128 MiB`, zero UB on hostile input) and auto-detects:

1. **`hyq` canonical 21-key `hardware.json`** (matches `hardware_configs/*/hardware.json` and `py/hyq/hardware.py`, allowing `nqubits <= 1024`).
2. **IBM `backend_properties` JSON** (`qubits` array + `gates` array):
   - Unit normalization: `"s" -> *1e6`, `"ms" -> *1e3`, `"us" -> *1`, `"ns" -> *1e-3`; frequency `"GHz" -> *1`, `"MHz" -> *1e-3`, `"Hz" -> *1e-9`.
   - `prob_meas0_prep1 -> ro_d`, `prob_meas1_prep0 -> ro_u` (fallback `readout_error`); `sx`/`x` 1Q `gate_error`/`gate_length`; `cz`/`ecr`/`cx`/`rzz` 2Q directed pairs.
3. **Modern Qiskit v2 `Target` / Runtime REST JSON** (`qubit_properties` + gate maps keyed by `"(q0, q1)"` or `"q0,q1"` with `error`/`duration` fields).
4. **IBM Quantum Web Dashboard `.csv` export** (flexible case-insensitive header matching for `Qubit`, `T1 (us)`, `T2 (us)`, `Frequency (GHz)`, `Prob meas0 prep1`, `Prob meas1 prep0`, `Single-qubit [sx] error`, `CZ/ECR/CNOT error` with pair notation `0_1:0.004;1_2:0.005` or `0-1:0.004`, optional duration columns, strict rejection of malformed rows, NaN/Inf, or out-of-range values).

---

## 3. Exact Basis Conventions & Pre-Fused Noisy-Gate Superoperators

Must agree with `sim/` (`PTM_PAULI`, `DENSITY_MAT`, `SUPEROP_2N`) to **`<= 1e-14`**:

- **1Q PTM (`4x4` real, 16 doubles):** row-major in `(I, X, Y, Z)` basis, `R[a*4 + b] = Tr(P_a E(P_b)) / 2`.
- **2Q PTM (`16x16` real, 256 doubles):** row-major with `q0 = pairs[2*e]` as **low base-4 digit** `a = a0 + 4*a1`.
- **1Q `vec(rho)` superop (`4x4` complex interleaved `[re, im]`, 32 doubles):** column-major `s = r + 2*c`.
- **2Q `vec(rho)` superop (`16x16` complex interleaved `[re, im]`, 512 doubles):** column-major `s = r + (c << 2) = r0 + 2*r1 + 4*c0 + 8*c1`.
- **Pre-fused fixed 1Q native gates** (`g in {HYQ_SX, HYQ_X}` & `native_mask`, odd fold `f` in `opts->folds`):
  - `S_noisy(g, j, f) = (N_j V_u U_g) [ (N_j V_u U_g^dag) (N_j V_u U_g) ]^{(f-1)/2}`.
- **Pre-fused fixed 2Q Clifford native gates** (`g in {HYQ_CX, HYQ_CZ, HYQ_ECR, HYQ_SWAP}` & `native_mask`, `twirled in {0, 1}`, odd fold `f`):
  - `S_noisy(g, e, twirled, f) = (N_e(twirled) U_g) [ (N_e(twirled) U_g^dag) (N_e(twirled) U_g) ]^{(f-1)/2}`, where `N_e(1)` is exact diagonalized 15-rate Pauli twirl (`diag(diag(N_e))` in PTM basis).
- **Numerical safety:** Reuse **Trap #24** (`dac = -exp(-tau/T1) * expm1(-tau*rd)`) and **Trap #25** (long-gate `s_q == 0` guard + Citardauq `LOCAL_DEPOL` root) and **Trap #33** (scale-safe Hermitian Jacobi for `DIRECT_PTM` Choi check).

---

## 4. Two-File On-Disk Cache (`manifest.json` + `gates.hyqcal`)

- **`manifest.json`:** `format = "hyq_cal_cache_v1"`, `hyq_abi = 3`, device name, timestamp, `nqubits`, `npairs`, `native_mask`, `virtual_rz`, `temperature_k`, options, `folds`, `cp_clipped_entities`, `binary_bytes`, `fnv1a64_hex`.
- **`gates.hyqcal`:** 64-byte aligned little-endian header:
  - `magic[8] = "HYQCAL01"`, `endian_tag = 0x01020304u`, `hyq_abi = 3`, `nqubits`, `npairs`, `nfolds`, `gate1_count`, `gate2_count`, `payload_bytes` (`uint64_t`), `fnv1a64` (`uint64_t` of payload), reserved zero padding to 64 bytes.
  - Contiguous IEEE-754 `double` payload arrays (hardware tables + `noise1`/`noise2` + `gate1`/`gate2` in both PTM and `vec(rho)`).
- **Hostile-input safety:** Reject missing files, truncated headers/payloads, bad magic, bad endian tag, mismatched `hyq_abi`, mismatched `manifest.json` vs `gates.hyqcal` checksum/size, integer overflow in table byte sizing, and non-finite payload doubles cleanly with zero UB/OOB reads.

---

## 5. Python Wrapper (`py/hyq/cal.py`)

- Pure stdlib + `ctypes` (zero `numpy`/`scipy` requirement).
- `CalBundle` context manager with **Trap #38 borrow-counting** (`_retain`/`_release` or pinning compatible with `py/hyq/backends.py`) so `bundle.hardware` can safely be passed to `Compiler` and `NoisySim` without use-after-free.
- Methods: `CalBundle.from_file(path, ...)`, `from_hardware(hw, ...)`, `load_cache(dir_path)`, `save_cache(dir_path)`, `find_pair(q0, q1)`, `noise1_ptm(q)`, `noise1_superop(q)`, `noise2_ptm(pair_idx, twirled=0)`, `noise2_superop(pair_idx, twirled=0)`, `gate1_ptm(gate, q, fold=1)`, `gate1_superop(gate, q, fold=1)`, `gate2_ptm(gate, pair_idx, twirled=0, fold=1)`, `gate2_superop(gate, pair_idx, twirled=0, fold=1)`, plus properties `hardware`, `nfolds`, `folds`, `cp_clipped_count`.
- Export `CalBundle` in `py/hyq/__init__.py` without modifying `py/hyq/_abi.py`'s frozen `30/30` struct check or breaking `test_py_bindings.py` (`149/0`).

---

## 6. Quantitative Kill Gates

1. **4-format parsing & CP policy parity:** All 3 existing `hardware_configs/*/hardware.json` snapshots + synthetic fixtures for IBM `backend_properties` JSON, Qiskit v2 `Target` JSON, and IBM CSV parse cleanly; `ibmq_ourense` rejects with `HYQ_E_CALIBRATION` naming Q1/Q4 under `CP_STRICT` and succeeds under `CP_CLIP_AER` (`cp_clipped_count == 2`) & `CP_RESCALE_TIME`. Hostile/malformed JSON/CSV/binary inputs fail cleanly with zero crashes or leaks.
2. **`<= 1e-14` superoperator & `DIRECT_PTM` simulation parity:** Across `{DEPOL_FIRST, THERMAL_FIRST (T > 0)}`, `{CORRELATED_DEPOL, LOCAL_DEPOL}`, `{CP_CLIP_AER, CP_RESCALE_TIME}`, `overrot`, `twirled in {0, 1}`, and `fold in {1, 3, 5}`, pre-fused `gate1`/`gate2` PTMs and `vec(rho)` superoperators match direct matrix-product / `hyq_sim_noisy_new` (`PTM_PAULI`, `DENSITY_MAT`, `SUPEROP_2N`) to **`<= 1e-14`**. Plugging `hyq_cal_hardware(b)` into `hyq_sim_noisy_new(..., HYQ_NOISE_DIRECT_PTM)` matches raw-hardware simulation to **`<= 1e-14`**.
3. **Bit-exact disk cache round-trip & 133Q Heron scale:** `save_cache` -> `load_cache` reproduces every table bit-for-bit (`memcmp == 0`), rejects 1-bit payload flips, truncation, bad magic, bad ABI, and manifest/binary mismatch; a 133-qubit heavy-hex Heron calibration builds, saves, and loads cleanly (`gates.hyqcal` loads in **`< 50 ms`** on Air, `laptop-01`, `laptop-02`).
4. **Sanitizers, Python & workspace hygiene:** `cal` C99 unit tests pass cleanly under UBSan (Air) and ASan+UBSan+LSan (`laptop-01`, `laptop-02`), `py/tests/test_cal.py` passes, existing `make test`, `make -C sim test`, and `make test-py` (`149/0`) pass, `links.py` `0 broken`, `check_boundaries.py` `pass`, and zero edits to frozen `HYQ_ABI = 3` headers or existing `core/`/`compile/`/`sim/`/`opt/`/`alg/` sources.
