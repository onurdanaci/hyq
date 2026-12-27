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
