/* c_gpu_bench.c - quick CPU vs CUDA GPU benchmark and parity smoke check (strict C99, public headers only).

   On CPU-only builds (macOS / HYQ_CUDA=0 / no nvcc), hyq_gpu_available() returns 0: prints a clean skip message
   and exits 0. On CUDA builds, compares HYQ_SIM_NATIVE_SV (GHZ n = 12, 16, 18) and HYQ_SIM_PTM_PAULI (GHZ n = 4)
   between CPU and GPU, checks |GPU - CPU| < 1e-12, and prints a summary table. */
#define _POSIX_C_SOURCE 199309L
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "hyq/core.h"
#include "hyq/gpu.h"

static double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + 1e-9 * (double)ts.tv_nsec;
}

static hyq_op *make_ghz_ops(int n, size_t *nops_out) {
    size_t nops = (size_t)n, idx;
    hyq_op *ops = (hyq_op *)calloc(nops, sizeof(*ops));
    int q, k;
    if (!ops) return NULL;
    for (idx = 0; idx < nops; ++idx) {
        for (k = 0; k < 3; ++k) ops[idx].a[k].param = -1;
    }
    ops[0].gate = HYQ_H;
    ops[0].q[0] = 0;
    ops[0].q[1] = -1;
    for (q = 0; q < n - 1; ++q) {
        ops[q + 1].gate = HYQ_CX;
        ops[q + 1].q[0] = q;
        ops[q + 1].q[1] = q + 1;
    }
    *nops_out = nops;
    return ops;
}

static int eval_ghz_zz(hyq_backend *be, int n, uint64_t cid, double *val_out, double *sec_out) {
    size_t nops = 0;
    hyq_op *ops = make_ghz_ops(n, &nops);
    hyq_circuit circ;
    hyq_pauli term;
    hyq_observable obs;
    hyq_item item;
    hyq_request req;
    const hyq_reply *rep = NULL;
    double t0;
    int rc;

    if (!ops) return HYQ_E_MEMORY;
    memset(&circ, 0, sizeof(circ));
    circ.id = cid;
    circ.nqubits = n;
    circ.nparams = 0;
    circ.nops = nops;
    circ.ops = ops;

    term.x = 0;
    term.z = ((uint64_t)1u << 0) | ((uint64_t)1u << (n - 1));
    term.coeff = 1.0;
    obs.nterms = 1;
    obs.terms = &term;

    memset(&item, 0, sizeof(item));
    item.circuit = &circ;
    item.kind = HYQ_AVERAGES;
    item.fold = 1;
    item.shots = 0;
    item.nobs = 1;
    item.obs = &obs;

    memset(&req, 0, sizeof(req));
    req.id = cid;
    req.nitems = 1;
    req.items = &item;

    t0 = now_sec();
    rc = be->run(be->self, &req, &rep);
    *sec_out = now_sec() - t0;
    if (rc == HYQ_OK && (!rep || rep->nitems != 1 || !rep->results || rep->results[0].status < 0 || !rep->results[0].mean)) {
        rc = (rep && rep->results && rep->results[0].status < 0) ? rep->results[0].status : HYQ_E_BACKEND;
    }
    if (rc == HYQ_OK) {
        *val_out = rep->results[0].mean[0];
    }
    free(ops);
    return rc;
}

int main(void) {
    hyq_gpu_info info;
    int rc, i;
    int sv_sizes[3] = {12, 16, 18};
    int fails = 0;

    if (!hyq_gpu_available()) {
        printf("CPU-only build; GPU benchmark skipped cleanly\n");
        return 0;
    }

    memset(&info, 0, sizeof(info));
    info.struct_size = sizeof(info);
    rc = hyq_gpu_query(0, &info);
    if (rc != HYQ_OK || !info.available) {
        fprintf(stderr, "hyq_gpu_query(0) failed (rc=%d, available=%d)\n", rc, (int)info.available);
        return 1;
    }
    printf("GPU: %s (sm_%d%d, %.0f MiB total, %.0f MiB free)\n",
           info.name, info.compute_major, info.compute_minor,
           (double)info.total_vram_bytes / (1024.0 * 1024.0),
           (double)info.free_vram_bytes / (1024.0 * 1024.0));
    printf("%-11s %4s %10s %10s %12s\n", "method", "nQ", "cpu_ms", "gpu_ms", "|GPU-CPU|");

    for (i = 0; i < 3; ++i) {
        int n = sv_sizes[i];
        hyq_backend *cpu = hyq_sim_noiseless_new(HYQ_SIM_NATIVE_SV, 0, 1);
        hyq_backend *gpu = hyq_sim_gpu_noiseless_new(HYQ_SIM_NATIVE_SV, 0, 1);
        double vc = 0.0, vg = 0.0, tc = 0.0, tg = 0.0, diff;
        if (!cpu || !gpu) {
            if (cpu) cpu->destroy(cpu->self);
            if (gpu) gpu->destroy(gpu->self);
            fprintf(stderr, "failed to allocate NATIVE_SV backends\n");
            return 1;
        }
        rc = eval_ghz_zz(cpu, n, (uint64_t)(100 + n), &vc, &tc);
        if (rc == HYQ_OK) rc = eval_ghz_zz(gpu, n, (uint64_t)(100 + n), &vg, &tg);
        cpu->destroy(cpu->self);
        gpu->destroy(gpu->self);
        if (rc != HYQ_OK) {
            fprintf(stderr, "NATIVE_SV n=%d failed (rc=%d)\n", n, rc);
            return 1;
        }
        diff = fabs(vg - vc);
        printf("%-11s %4d %10.3f %10.3f %12.2e\n", "NATIVE_SV", n, tc * 1e3, tg * 1e3, diff);
        if (diff >= 1e-12) ++fails;
    }

    {
        hyq_backend *cpu = hyq_sim_noiseless_new(HYQ_SIM_PTM_PAULI, 0, 1);
        hyq_backend *gpu = hyq_sim_gpu_noiseless_new(HYQ_SIM_PTM_PAULI, 0, 1);
        double vc = 0.0, vg = 0.0, tc = 0.0, tg = 0.0, diff;
        if (!cpu || !gpu) {
            if (cpu) cpu->destroy(cpu->self);
            if (gpu) gpu->destroy(gpu->self);
            fprintf(stderr, "failed to allocate PTM_PAULI backends\n");
            return 1;
        }
        rc = eval_ghz_zz(cpu, 4, 204u, &vc, &tc);
        if (rc == HYQ_OK) rc = eval_ghz_zz(gpu, 4, 204u, &vg, &tg);
        cpu->destroy(cpu->self);
        gpu->destroy(gpu->self);
        if (rc != HYQ_OK) {
            fprintf(stderr, "PTM_PAULI n=4 failed (rc=%d)\n", rc);
            return 1;
        }
        diff = fabs(vg - vc);
        printf("%-11s %4d %10.3f %10.3f %12.2e\n", "PTM_PAULI", 4, tc * 1e3, tg * 1e3, diff);
        if (diff >= 1e-12) ++fails;
    }

    if (fails) {
        fprintf(stderr, "FAIL: %d GPU vs CPU check(s) exceeded 1e-12\n", fails);
        return 1;
    }
    printf("PASS: all GPU vs CPU checks within 1e-12\n");
    return 0;
}
