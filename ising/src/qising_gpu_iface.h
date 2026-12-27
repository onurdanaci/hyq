/* Internal C interface between the host library and the GPU backends.
 * gpu_stub.c implements it when the library is built without CUDA
 * (USE_CUDA=0); gpu_ising.cu (r024c) replaces it. Hidden symbols only. */
#ifndef QISING_GPU_IFACE_H
#define QISING_GPU_IFACE_H

#include "qising/core.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Read-only view of a canonical spin model (symmetric CSR + linear part). */
typedef struct qisingi_model_view {
    int32_t        n;
    int32_t        reserved;
    const int64_t *row_ptr;   /* n + 1 */
    const int32_t *col_ind;   /* row_ptr[n] */
    const double  *values;    /* row_ptr[n] */
    const double  *h;         /* n */
    double         offset;
} qisingi_model_view;

/* Samples num_reads spin rows into spins_out (num_reads * n). Returns a
 * QISING_* status; on failure writes a message into err (errlen bytes). */
int32_t qisingi_gpu_sample(const qisingi_model_view *model,
                           const qising_sample_options_t *opts,
                           uint64_t vram_limit_bytes, int8_t *spins_out,
                           uint32_t *flags_out, double *accept_rate_out,
                           char *err, size_t errlen);

/* Factored linear-solver model (r024c, factored_cuda_sb = 1): spin (p, a) for
 * p < n, a < bits_per_var; J_{pa,qb} = M_pq w_a w_b for (p,a) != (q,b) (hollow
 * diagonal), linear field h_{pa} (n * bits_per_var). M is symmetric, full CSR. */
typedef struct qisingi_factored_view {
    int32_t        n;
    int32_t        bits_per_var;
    const int64_t *row_ptr;   /* n + 1 */
    const int32_t *col_ind;
    const double  *values;
    const double  *w;         /* bits_per_var weights */
    const double  *h;         /* n * bits_per_var */
} qisingi_factored_view;

/* CUDA_BSB / CUDA_DSB on the factored model (OPTIMIZE; greedy_polish runs the
 * factored 1-flip descent on the host): spins_out
 * receives num_reads * n * bits_per_var spins. */
int32_t qisingi_gpu_sample_factored(const qisingi_factored_view *model,
                                    const qising_sample_options_t *opts,
                                    uint64_t vram_limit_bytes, int8_t *spins_out,
                                    uint32_t *flags_out, char *err, size_t errlen);

/* Test hook: runs `steps` SB steps (dsb 0/1, FP32 or FP64) on exactly one of
 * explicit_model / factored and writes the final positions to x_out: N spins
 * per replica column-major (N * num_replicas), then num_replicas aux values. */
int32_t qisingi_gpu_sb_trajectory(const qisingi_model_view *explicit_model,
                                  const qisingi_factored_view *factored, int32_t dsb,
                                  int32_t fp64, int32_t num_replicas, int32_t steps,
                                  uint64_t seed, double *x_out, char *err, size_t errlen);

/* Fills *info (struct_size already validated by the caller). */
int32_t qisingi_gpu_probe(qising_gpu_info_t *info);

#ifdef __cplusplus
}
#endif

#endif /* QISING_GPU_IFACE_H */
