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

/* Fills *info (struct_size already validated by the caller). */
int32_t qisingi_gpu_probe(qising_gpu_info_t *info);

#ifdef __cplusplus
}
#endif

#endif /* QISING_GPU_IFACE_H */
