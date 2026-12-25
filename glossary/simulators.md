# Simulators (`sim.h`)

Source: [sim.h](../include/hyq/sim.h). Companion chapters: [wiki/03 — Noise Physics & CP](../wiki/03-noise-physics-and-cp.md) · [wiki/04 — Simulators (SV, PTM, Superop, Traj)](../wiki/04-simulators-sv-ptm-superop-traj.md).

AOT gate/channel-fused classical simulators (native, Scaluq, Qulacs, PTM, 2n-superoperator, density matrix, trajectories).

## 1. Simulator Methods (`HYQ_SIM_*`)

| Name | Value | State Size (bytes) | Description & Compiled Limits (`libhyq_sim`) |
|---|---:|---|---|
| `HYQ_SIM_NATIVE_SV` | `1` | `16 * 2^n` (complex128) | Pre-fused plain C / OpenMP statevector. Noiseless only (`hyq_sim_noisy_new` returns `NULL`); `MAX_SV_Q = 26`; only `libhyq_sim` method supporting `HYQ_EXACT_STATE` (alongside `core.h`'s `hyq_ref_statevector_new`, `HYQ_REF_MAX_QUBITS = 16`, `HYQ_REF_MAX_SHOTS = 2^30`). |
| `HYQ_SIM_SCALUQ_SV` | `2` | `16 * 2^n` (reserved) | Reserved/deferred adapter enum slot (unmodified Scaluq 0.2.0 C statevector); both constructors currently return `NULL`. |
| `HYQ_SIM_QULACS_SV` | `3` | `16 * 2^n` (reserved) | Reserved/deferred adapter enum slot (unmodified Qulacs 0.6.14 C++ statevector); both constructors currently return `NULL`. |
| `HYQ_SIM_PTM_PAULI` | `4` | `8 * 4^n` (real double) | `4^n` real Pauli-Liouville (`k`-qubit cache blocked + 8-wide outer SIMD). Noiseless & noisy; `MAX_PTM_Q = 13`. |
| `HYQ_SIM_SUPEROP_2N` | `5` | `16 * 4^n` (complex128) | `2n`-qubit complex `vec(rho)` (`k`-rail cache blocked + Hermitian mirror). Noiseless & noisy; `MAX_SUPEROP_Q = 13` ($4^{13}$ complex $= 1\text{ GiB}$). |
| `HYQ_SIM_DENSITY_MAT` | `6` | `16 * 4^n` (complex128) | `2^n x 2^n` complex density matrix referee. Noiseless & noisy; `MAX_DM_Q = 11`. |
| `HYQ_SIM_TRAJECTORIES` | `7` | `16 * 2^n` / thread | Noisy only (`hyq_sim_noiseless_new` returns `NULL`); requires `shots > 0` (`shots == 0` returns `HYQ_E_UNSUPPORTED`); `MAX_TRAJ_Q = 24` (`1..24Q`, serving as the `> 13Q` noisy engine). |

```python
from hyq import Compiler, Hardware, NoisySim, _abi, run
hw = Hardware.from_json("hardware_configs/ibmq-ourense-2019-09-29")
with Compiler(hw) as comp, \
     NoisySim(hw, comp, method=_abi.HYQ_SIM_PTM_PAULI, cp_policy=_abi.HYQ_CP_CLIP_AER) as sim:
    rep = run(alg, sim)
```

## 2. Noise & Calibration Policy Enums

### Noise Ordering (`HYQ_NOISE_*`)

| Name | Value | Convention |
|---|---:|---|
| `HYQ_NOISE_DEPOL_FIRST` | `1` | `E_relax o E_depol` (Qiskit Aer `>= 0.2.0` default; `hyq_sim_options` default) |
| `HYQ_NOISE_THERMAL_FIRST` | `2` | `E_depol o E_relax` (Cirq / relaxation-first convention) |
| `HYQ_NOISE_DIRECT_PTM` | `3` | Use empirical `gst_ptm1` / `gst_ptm2` tables directly |

### Two-Qubit Noise Model (`HYQ_2Q_*`)

| Name | Value | Formula (from `sim.h`) |
|---|---:|---|
| `HYQ_2Q_CORRELATED_DEPOL` | `1` | 15-Pauli correlated 2Q depol: $p_2 = 1 - \frac{5(3 - 4\varepsilon_2)}{(1+s_j)(1+s_k)-1}$ (default) |
| `HYQ_2Q_LOCAL_DEPOL` | `2` | Factorized per-wire channels solving $(1 + \lambda s_j)(1 + \lambda s_k) = 16 - 20\varepsilon_2$ |

### Completely-Positive Policy (`HYQ_CP_*`)

Controls behavior when reported gate infidelity `eps` is below the `T1`/`T2` relaxation floor (`L > 1`, e.g. `ibmq_ourense` Q1/Q4):

| Name | Value | Behavior |
|---|---:|---|
| `HYQ_CP_STRICT` | `0` | Return `HYQ_E_CALIBRATION` naming offending qubit/pair (default) |
| `HYQ_CP_CLIP_AER` | `1` | Cap `T2 <= 2*T1` and set `p = 0` (`L = 1`), matching Qiskit Aer (misses `eps`) |
| `HYQ_CP_RESCALE_TIME` | `2` | Shorten effective relaxation time so `T1`/`T2` alone hits `eps` exactly |

### Coherent Over-Rotation Study Knob (`HYQ_OVERROT_*`)

| Name | Value | Formula (from `sim.h`) |
|---|---:|---|
| `HYQ_OVERROT_NONE` | `0` | Disabled |
| `HYQ_OVERROT_XY` | `1` | $1 - p = \frac{3(1 - 2\varepsilon)}{b + (a + b)\cos(\delta)}$ |
| `HYQ_OVERROT_Z` | `2` | $1 - p = \frac{3(1 - 2\varepsilon)}{a + 2b\cos(\delta)}$ |

## 3. Options Struct & Constructors

### `hyq_sim_options` (LP64: `64` bytes)

| Field | Type | Default (`hyq_sim_options_init`) & Notes |
|---|---|---|
| `struct_size` | `size_t` | Initialized by `hyq_sim_options_init` |
| `method` | `int32_t` | `HYQ_SIM_PTM_PAULI` (`4`) |
| `noise_order` | `int32_t` | `HYQ_NOISE_DEPOL_FIRST` (`1`) |
| `two_q_noise_model` | `int32_t` | `HYQ_2Q_CORRELATED_DEPOL` (`1`) |
| `cp_policy` | `int32_t` | `HYQ_CP_STRICT` (`0`) |
| `fuse_superops` | `int32_t` | `1` => AOT `4x4` wire fusion & monomial/`16x16` lowering |
| `cache_block_qubits` | `int32_t` | `6` (valid `1..10`): `k`-qubit L2 cache blocking group size |
| `twirl_samples` | `int32_t` | `0` => exact diagonalized 15-rate Pauli PTM; `> 0` => finite twirl draws |
| `analytic_shots` | `int32_t` | `0` => real bitstring draws; `1` => moment shortcut + `HYQ_FLAG_SYNTHETIC_SHOTS` |
| `overrot_axis` | `int32_t` | `HYQ_OVERROT_NONE` (`0`) coherent residual study knob |
| `overrot_angle_rad` | `double` | `0.0`: systematic coherent over-rotation angle `delta` absorbed offline |
| `nthreads` | `int32_t` | `0` => OpenMP default |

Per-item shot cap in `libhyq_sim`: `MAX_SHOTS = 2^32`.

### Functions (`sim.h`)

```c
void         hyq_sim_options_init(hyq_sim_options *opts);
hyq_backend *hyq_sim_noiseless_new(int32_t method, int32_t nthreads, uint64_t seed);
hyq_backend *hyq_sim_noisy_new(const hyq_hardware *hw, const hyq_sim_options *opts,
                               hyq_compile_fn compile_cb, void *compiler, uint64_t seed);
```

## 4. Additive CUDA GPU Backend (`gpu.h`, `r021a`)

Source: [gpu.h](../include/hyq/gpu.h). Companion chapter: [wiki/08 — GPU Acceleration & Benchmarks](../wiki/08-gpu-acceleration-and-benchmarks.md).

Adds only new symbols without modifying the frozen `HYQ_ABI = 3` headers. On CPU-only builds (`macOS` / `HYQ_CUDA=0` / no `nvcc`), all entry points link via `sim/src/gpu_stub.c`: `hyq_gpu_available()` returns `0`, `hyq_gpu_query(0, ...)` zeroes `*out` (`available = 0`) and returns `HYQ_OK`, and both constructors return `NULL`.

- **Supported engines:** noiseless `{NATIVE_SV 1..26Q, PTM_PAULI 1..13Q, SUPEROP_2N 1..13Q}`; noisy `{PTM_PAULI 1..13Q active, SUPEROP_2N 1..13Q active, TRAJECTORIES 1..24Q active}`.
- **VRAM safety guard:** every allocation checks live free VRAM minus a **`128 MiB` reserve**; insufficient memory fails cleanly with `HYQ_E_MEMORY` (`-6`) and leaves the backend usable.
- **Cross-twirl guard ([Trap #50](../_shared/traps.md)):** host enforces `act == act0 && layout == layout0` across all `twirl_samples`, and multi-call GPU accumulators self-validate `(engine_kind, nqubits, nsamples, prev_sample + 1, byte_capacity)` before launch.

### `hyq_gpu_info` (LP64: `176` bytes)

| Field | Type | Offset / Notes |
|---|---|---|
| `struct_size` | `size_t` | `sizeof(hyq_gpu_info) == 176` (`0` accepted on input) |
| `available` | `int32_t` | `1` if CUDA compiled in and `device_id` usable, else `0` |
| `device_count` | `int32_t` | `>= 0` (`0` on CPU-only build) |
| `device_id` | `int32_t` | Requested device index |
| `compute_major`, `compute_minor` | `int32_t` | CUDA compute capability (e.g. `8`, `6` for `sm_86`) |
| `reserved` | `int32_t` | Explicit LP64 pad at offset `28` (always `0`) |
| `total_vram_bytes` | `uint64_t` | Offset `32` |
| `free_vram_bytes` | `uint64_t` | Offset `40` |
| `name` | `char[128]` | Offset `48`, NUL-terminated |

### Functions (`gpu.h`)

```c
int32_t      hyq_gpu_available(void);
int          hyq_gpu_query(int32_t device_id, hyq_gpu_info *out);
hyq_backend *hyq_sim_gpu_noiseless_new(int32_t method, int32_t device_id, uint64_t seed);
hyq_backend *hyq_sim_gpu_noisy_new(const hyq_hardware *hw, const hyq_sim_options *opts,
                                   hyq_compile_fn compile_cb, void *compiler,
                                   int32_t device_id, uint64_t seed);
```
