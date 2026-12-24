/* include/hyq/gpu.h - additive CUDA GPU backend of libhyq_sim (r021a). Not part of the frozen HYQ_ABI = 3 set:
 * adds only new symbols, changes no existing struct or function. On a CPU-only build (macOS, HYQ_CUDA=0, no nvcc)
 * every entry point still links: hyq_gpu_available() returns 0, hyq_gpu_query(0, ...) reports available = 0 and the
 * two constructors return NULL.
 *
 * The GPU backends are ordinary hyq_backend vtables (abi = HYQ_ABI): they keep the CPU simulator's validation,
 * calibration, compile cache, readout model, Sampler and honesty flags on the host and run only the state evolution
 * (and its small readouts) on the device. Same seed => same keyed shot draws as the CPU engines.
 *   noiseless: HYQ_SIM_NATIVE_SV (1..26 qubits), HYQ_SIM_PTM_PAULI (1..13), HYQ_SIM_SUPEROP_2N (1..13)
 *   noisy    : HYQ_SIM_PTM_PAULI (1..13 active), HYQ_SIM_SUPEROP_2N (1..13 active), HYQ_SIM_TRAJECTORIES (1..24 active)
 * A request that does not fit the device's free memory (minus a 128 MiB reserve) fails with HYQ_E_MEMORY and the
 * backend stays usable. */
#ifndef HYQ_GPU_H
#define HYQ_GPU_H

#include "sim.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    size_t   struct_size;       /* sizeof(hyq_gpu_info) == 176 on LP64 (0 is accepted on input) */
    int32_t  available;         /* 1 if CUDA is compiled in and device_id is usable, else 0 */
    int32_t  device_count;      /* >= 0 (0 on a CPU-only build) */
    int32_t  device_id;
    int32_t  compute_major;
    int32_t  compute_minor;
    int32_t  reserved;          /* explicit LP64 pad at offset 28 (always 0) */
    uint64_t total_vram_bytes;  /* offset 32 */
    uint64_t free_vram_bytes;   /* offset 40 */
    char     name[128];         /* offset 48, NUL-terminated */
} hyq_gpu_info;

/* 1 if at least one CUDA device is usable by this build, else 0 */
int32_t hyq_gpu_available(void);

/* HYQ_E_ARG: out == NULL, out->struct_size not in {0, sizeof(hyq_gpu_info)}, device_id < 0, or device_id >=
 * device_count when device_count > 0. With no device, device_id == 0 zeroes *out (available = 0) and returns HYQ_OK.
 * The caller's current CUDA device is restored. */
int hyq_gpu_query(int32_t device_id, hyq_gpu_info *out);

/* NULL on a CPU-only build, a bad device_id, or an unsupported method / argument */
hyq_backend *hyq_sim_gpu_noiseless_new(int32_t method, int32_t device_id, uint64_t seed);
hyq_backend *hyq_sim_gpu_noisy_new(const hyq_hardware *hw, const hyq_sim_options *opts,
                                   hyq_compile_fn compile_cb, void *compiler,
                                   int32_t device_id, uint64_t seed);

#ifdef __cplusplus
}
#endif

#endif /* HYQ_GPU_H */
