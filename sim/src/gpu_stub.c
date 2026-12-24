/* sim/src/gpu_stub.c - CPU-only implementation of the GPU interface (macOS / Apple Silicon, HYQ_CUDA=0, no nvcc,
 * and the GCC ASan build). Strict C99. Every device entry reports "no device": hyq_gpu_available() == 0,
 * hyq_gpu_query(0, ...) zeroes the info with available = 0, contexts cannot be created (so the GPU constructors in
 * hyq_sim.cpp return NULL), and the engine calls fail with HYQ_E_UNSUPPORTED if ever reached. */
#include "hyq/gpu.h"
#include "sim_gpu_iface.h"

#include <string.h>

int32_t hyq_gpu_available(void) { return 0; }

int hyq_gpu_query(int32_t device_id, hyq_gpu_info *out) {
    if (!out || (out->struct_size != 0 && out->struct_size != sizeof(hyq_gpu_info)) || device_id < 0) return HYQ_E_ARG;
    if (device_id > 0) return HYQ_E_ARG; /* device_count == 0: only id 0 is a valid (empty) query */
    memset(out, 0, sizeof(*out));
    out->struct_size = sizeof(hyq_gpu_info);
    return HYQ_OK;
}

int32_t hyq_gpu_dev_count(void) { return 0; }

int hyq_gpu_ctx_create(int32_t device_id, hyq_gpu_ctx **out) {
    (void)device_id;
    if (out) *out = NULL;
    return HYQ_E_UNSUPPORTED;
}
void hyq_gpu_ctx_destroy(hyq_gpu_ctx *g) { (void)g; }
void hyq_gpu_ctx_set_vram_limit(hyq_gpu_ctx *g, uint64_t bytes) { (void)g; (void)bytes; }
const char *hyq_gpu_ctx_error(const hyq_gpu_ctx *g) { (void)g; return "hyq was built without CUDA"; }

int hyq_gpu_sv_run(hyq_gpu_ctx *g, int32_t n, const hyq_gpu_svop *ops, size_t nops) {
    (void)g; (void)n; (void)ops; (void)nops;
    return HYQ_E_UNSUPPORTED;
}
int hyq_gpu_sv_sample_prepare(hyq_gpu_ctx *g) { (void)g; return HYQ_E_UNSUPPORTED; }
int hyq_gpu_sv_sample_chunk(hyq_gpu_ctx *g, uint64_t seed, uint64_t req, uint64_t item, uint64_t j0, uint64_t cnt,
                            uint64_t *out) {
    (void)g; (void)seed; (void)req; (void)item; (void)j0; (void)cnt; (void)out;
    return HYQ_E_UNSUPPORTED;
}
int hyq_gpu_state_download(hyq_gpu_ctx *g, double *out, size_t ndoubles) {
    (void)g; (void)out; (void)ndoubles;
    return HYQ_E_UNSUPPORTED;
}
int hyq_gpu_ptm_run(hyq_gpu_ctx *g, int32_t n, const hyq_gpu_pop *ops, size_t nops, const double *mdata, size_t nm,
                    int32_t *passes) {
    (void)g; (void)n; (void)ops; (void)nops; (void)mdata; (void)nm; (void)passes;
    return HYQ_E_UNSUPPORTED;
}
int hyq_gpu_superop_run(hyq_gpu_ctx *g, int32_t n, const hyq_gpu_sop *ops, size_t nops, const uint8_t *src,
                        const double *re, const double *im, size_t nnz, int32_t *passes) {
    (void)g; (void)n; (void)ops; (void)nops; (void)src; (void)re; (void)im; (void)nnz; (void)passes;
    return HYQ_E_UNSUPPORTED;
}
int hyq_gpu_accumulate(hyq_gpu_ctx *g, int32_t smp, int32_t ns) { (void)g; (void)smp; (void)ns; return HYQ_E_UNSUPPORTED; }
int hyq_gpu_expect(hyq_gpu_ctx *g, uint64_t x, uint64_t z, double *out) {
    (void)g; (void)x; (void)z; (void)out;
    return HYQ_E_UNSUPPORTED;
}
int hyq_gpu_expect_z(hyq_gpu_ctx *g, const uint64_t *z, size_t m, double *out) {
    (void)g; (void)z; (void)m; (void)out;
    return HYQ_E_UNSUPPORTED;
}
int hyq_gpu_gather(hyq_gpu_ctx *g, const uint64_t *idx, size_t m, double *out) {
    (void)g; (void)idx; (void)m; (void)out;
    return HYQ_E_UNSUPPORTED;
}
int hyq_gpu_traj_setup(hyq_gpu_ctx *g, const hyq_gpu_traj_desc *d) { (void)g; (void)d; return HYQ_E_UNSUPPORTED; }
int hyq_gpu_traj_chunk(hyq_gpu_ctx *g, uint64_t base, uint64_t cnt, uint64_t *okey, double *oexp) {
    (void)g; (void)base; (void)cnt; (void)okey; (void)oexp;
    return HYQ_E_UNSUPPORTED;
}
