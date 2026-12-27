/* CPU-only build (USE_CUDA=0): the CUDA backends report QISING_E_UNSUPPORTED
 * and the probe reports no device. Pure C99. */
#include "qising_gpu_iface.h"

#include <stdio.h>
#include <string.h>

int32_t qisingi_gpu_sample(const qisingi_model_view *model,
                           const qising_sample_options_t *opts,
                           uint64_t vram_limit_bytes, int8_t *spins_out,
                           uint32_t *flags_out, double *accept_rate_out,
                           char *err, size_t errlen) {
    int32_t backend = opts ? opts->backend : -1;
    (void)model;
    (void)vram_limit_bytes;
    (void)spins_out;
    if (flags_out) *flags_out = 0u;
    if (accept_rate_out) *accept_rate_out = 0.0;
    if (err && errlen > 0) {
        (void)snprintf(err, errlen,
                       "qising: CUDA backend %d unavailable (library built with USE_CUDA=0)",
                       (int)backend);
    }
    return QISING_E_UNSUPPORTED;
}

int32_t qisingi_gpu_probe(qising_gpu_info_t *info) {
    size_t sz = sizeof(*info);
    memset(info, 0, sz);
    info->struct_size = sz;
    info->available = 0;
    return QISING_OK;
}

static int32_t stub_unsupported(char *err, size_t errlen, const char *what) {
    if (err && errlen > 0)
        (void)snprintf(err, errlen, "qising: %s unavailable (library built with USE_CUDA=0)", what);
    return QISING_E_UNSUPPORTED;
}

int32_t qisingi_gpu_sample_factored(const qisingi_factored_view *model,
                                    const qising_sample_options_t *opts,
                                    uint64_t vram_limit_bytes, int8_t *spins_out,
                                    uint32_t *flags_out, char *err, size_t errlen) {
    (void)model;
    (void)opts;
    (void)vram_limit_bytes;
    (void)spins_out;
    if (flags_out) *flags_out = 0u;
    return stub_unsupported(err, errlen, "factored CUDA bifurcation (factored_cuda_sb)");
}

int32_t qisingi_gpu_sb_trajectory(const qisingi_model_view *explicit_model,
                                  const qisingi_factored_view *factored, int32_t dsb,
                                  int32_t fp64, int32_t num_replicas, int32_t steps,
                                  uint64_t seed, double *x_out, char *err, size_t errlen) {
    (void)explicit_model;
    (void)factored;
    (void)dsb;
    (void)fp64;
    (void)num_replicas;
    (void)steps;
    (void)seed;
    (void)x_out;
    return stub_unsupported(err, errlen, "CUDA SB trajectory");
}
