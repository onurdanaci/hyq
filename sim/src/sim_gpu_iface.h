/* sim/src/sim_gpu_iface.h - private pure-C99 POD interface between the host simulator (hyq_sim.cpp, g++/clang++)
 * and the device engine (gpu_kernels.cu under nvcc, or gpu_stub.c on CPU-only builds). Nothing C++ crosses it:
 * only fixed-layout structs, pointers and sizes, so the three compilers can never disagree on a layout.
 *
 * The host keeps all noise math (calibration, Plan, ptm_build, so_build / so_compress, traj_build, readout, Sampler,
 * honesty flags). The device receives the already-fused operator lists, evolves one state (or a batch of
 * trajectories), and returns only small readouts: PTM / SUPEROP <= 2^13 doubles (64 KiB) per call, SV samples in
 * caller-sized chunks. Every entry returns HYQ_OK (0) or a negative hyq status; the context stays usable after any
 * failure (sticky CUDA errors are cleared), and hyq_gpu_ctx_error() describes the last one.
 *
 * Memory: the context owns persistent device buffers (main state, twirl accumulator, scratch, op tables, stream)
 * reused across calls. Before every growth it checks the live free memory (cudaMemGetInfo) - or the test budget set
 * by hyq_gpu_ctx_set_vram_limit - and keeps HYQ_GPU_RESERVE_BYTES free; a shortfall returns HYQ_E_MEMORY.
 * Group padding rule: an active k-qubit group is padded with the lowest unused qubits, ascending (q = 0, 1, ...), so
 * a block's inner index runs over the lowest address bits (coalesced 128-byte warp loads). */
#ifndef HYQ_SIM_GPU_IFACE_H
#define HYQ_SIM_GPU_IFACE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif
/* internal to libhyq: the entry points are never exported from the shared library (polemos NON-BLOCKING-02);
 * only functions are marked, so the POD types keep default visibility for the C++ / CUDA code that embeds them */
#if defined(__GNUC__)
#define HYQ_GPU_INTERNAL __attribute__((visibility("hidden")))
#else
#define HYQ_GPU_INTERNAL
#endif

#define HYQ_GPU_RESERVE_BYTES (128ull << 20)
#define HYQ_GPU_MAX_SV_Q 26     /* 2^26 complex = 1024 MiB */
#define HYQ_GPU_MAX_PTM_Q 13    /* 4^13 real    =  512 MiB */
#define HYQ_GPU_MAX_SO_Q 13     /* 4^13 complex = 1024 MiB */
#define HYQ_GPU_MAX_TRAJ_Q 24   /* 2^24 complex =  256 MiB per trajectory */
#define HYQ_GPU_MAX_BATCH 256
/* trajectory key domains: must equal TJ_NOISE / TJ_MEAS of sim/src/trajectories.hpp (static_assert in hyq_sim.cpp) */
#define HYQ_GPU_TJ_NOISE 0x7a1e5eedULL
#define HYQ_GPU_TJ_MEAS 0x7a1e3ea5ULL

typedef struct hyq_gpu_ctx hyq_gpu_ctx;

/* ---- devices ---- */
HYQ_GPU_INTERNAL int32_t hyq_gpu_dev_count(void); /* 0 on a CPU-only build or with no usable device */
/* binds device_id, creates the stream; HYQ_E_UNSUPPORTED on a CPU-only build, HYQ_E_ARG for a bad id */
HYQ_GPU_INTERNAL int hyq_gpu_ctx_create(int32_t device_id, hyq_gpu_ctx **out);
HYQ_GPU_INTERNAL void hyq_gpu_ctx_destroy(hyq_gpu_ctx *g);
/* test budget: total device bytes this context may hold (0 = use the live free memory) */
HYQ_GPU_INTERNAL void hyq_gpu_ctx_set_vram_limit(hyq_gpu_ctx *g, uint64_t bytes);
HYQ_GPU_INTERNAL const char *hyq_gpu_ctx_error(const hyq_gpu_ctx *g);

/* ---- NATIVE_SV: 2^n complex amplitudes ---- */
typedef struct {
    int32_t k;      /* 1: 2x2 on q0; 2: 4x4 with matrix index bit 0 = q0, bit 1 = q1; 0: exp(-i t/2 P), P = i^|x&z| X^x Z^z;
                       3: the k == 2 op on (q0, q1) and, in the same pass, diag(d) on (p0, p1), disjoint from (q0, q1) */
    int32_t q0, q1, pad;
    uint64_t x, z;  /* k == 0 only */
    double m[32];   /* row-major complex as (re, im) pairs; k == 0: m[0] = t */
    int32_t p0, p1; /* k == 3: diagonal index bit 0 = p0, bit 1 = p1 */
    double d[8];    /* k == 3: the 4 diagonal entries as (re, im) pairs */
} hyq_gpu_svop;
HYQ_GPU_INTERNAL int hyq_gpu_sv_run(hyq_gpu_ctx *g, int32_t n, const hyq_gpu_svop *ops, size_t nops);
/* builds the chunked CDF of |amp|^2 of the current SV state (deterministic fixed-order sums) */
HYQ_GPU_INTERNAL int hyq_gpu_sv_sample_prepare(hyq_gpu_ctx *g);
/* out[j] = outcome of shot j0 + j, drawn with u = u01(key4(seed, req, item, j0 + j)) by binary search over the CDF */
HYQ_GPU_INTERNAL int hyq_gpu_sv_sample_chunk(hyq_gpu_ctx *g, uint64_t seed, uint64_t req, uint64_t item, uint64_t j0, uint64_t cnt,
                            uint64_t *out);
/* copies the whole current state (SV: 2 * 2^n doubles) */
HYQ_GPU_INTERNAL int hyq_gpu_state_download(hyq_gpu_ctx *g, double *out, size_t ndoubles);

/* ---- PTM_PAULI: 4^n real Pauli-Liouville vector, digit of qubit q at bits (2q, 2q + 1) ---- */
typedef struct {
    int32_t kind;   /* 1: 4x4 on q0 (16 doubles); 2: monomial on (q0 = digit 0, q1 = digit 1): 16 src + 16 coef; 3: 16x16 */
    int32_t q0, q1, pad;
    int64_t off;    /* first double in mdata */
} hyq_gpu_pop;
HYQ_GPU_INTERNAL int hyq_gpu_ptm_run(hyq_gpu_ctx *g, int32_t n, const hyq_gpu_pop *ops, size_t nops, const double *mdata, size_t nm,
                    int32_t *passes);

/* ---- SUPEROP_2N: 4^n complex vec(rho), rho[r][c] at r + (c << n) ---- */
#define HYQ_GPU_SOP_REAL 1
#define HYQ_GPU_SOP_PERM 2
typedef struct {
    int32_t nr, q0, q1, flags;  /* nr rails (1: 4x4, 2: 16x16 local superoperator), flags HYQ_GPU_SOP_* */
    int32_t rp[17];             /* CSR row pointers into the op's nonzeros */
    int32_t pad;
    int64_t off;                /* first nonzero in src / re / im */
} hyq_gpu_sop;
HYQ_GPU_INTERNAL int hyq_gpu_superop_run(hyq_gpu_ctx *g, int32_t n, const hyq_gpu_sop *ops, size_t nops, const uint8_t *src,
                        const double *re, const double *im, size_t nnz, int32_t *passes);

/* twirl-sample average of the PTM / SUPEROP state: smp 0 keeps the state, later samples are summed; the last one
 * (smp == ns - 1, ns > 1) divides by ns - the CPU's st = s0; st += s1 ...; st /= ns, elementwise */
HYQ_GPU_INTERNAL int hyq_gpu_accumulate(hyq_gpu_ctx *g, int32_t smp, int32_t ns);

/* ---- readouts of the current state ---- */
/* PTM: r[index of the Pauli string (x, z)]; SV / SUPEROP: Re(i^|x&z| sum_c (-1)^|z&c| ...) as the CPU expect() */
HYQ_GPU_INTERNAL int hyq_gpu_expect(hyq_gpu_ctx *g, uint64_t x, uint64_t z, double *out);
/* SV / SUPEROP, Z-only strings: out[j] = sum_c (-1)^|z[j]&c| p(c), up to 32 strings per read pass (fixed-order sums) */
HYQ_GPU_INTERNAL int hyq_gpu_expect_z(hyq_gpu_ctx *g, const uint64_t *z, size_t m, double *out);
/* PTM: out[j] = r[idx[j]]; SUPEROP: out[j] = Re rho[idx[j]][idx[j]]; m <= 8192 */
HYQ_GPU_INTERNAL int hyq_gpu_gather(hyq_gpu_ctx *g, const uint64_t *idx, size_t m, double *out);

/* ---- TRAJECTORIES: batches of 2^n statevectors ---- */
typedef struct { int32_t on, pad; double w, k10, k11, u, d; } hyq_gpu_tchan;
typedef struct {
    int32_t two, l0, l1, pauli_first;
    int32_t pz_on, kr_d, kr_m, kr_off;  /* DIRECT_PTM Kraus set: kr_m matrices kr_d x kr_d at complex kpool[kr_off] */
    double U[32];                       /* 2x2 (1Q) or 4x4 (2Q, bit 0 = l0) row-major complex */
    double pz_cum[16];
    hyq_gpu_tchan idle[2], ch[2];
} hyq_gpu_top;
typedef struct {
    int32_t n, nplans, mode;            /* mode 0: outcome per trajectory; 1 / 2: Pauli expectations per trajectory */
    int32_t pad;
    uint64_t seed, req, item;           /* trajectory t draws key6(seed ^ domain, req, item, t, op, sub) */
    const hyq_gpu_top *ops;             /* all plans back to back */
    const int64_t *plan_off;            /* nplans + 1 offsets into ops */
    const double *kpool;                /* Kraus matrices, complex (re, im) */
    size_t nk;                          /* complex entries in kpool */
    const uint64_t *px, *pz;            /* mode != 0: Pauli pairs (local masks) to evaluate on every trajectory */
    size_t npairs;
    const int32_t *rot;                 /* mode 0: per-wire basis change before measurement (0 none, 1 H, 2 H Sdg) */
} hyq_gpu_traj_desc;
HYQ_GPU_INTERNAL int hyq_gpu_traj_setup(hyq_gpu_ctx *g, const hyq_gpu_traj_desc *d);
/* trajectories t = base .. base + cnt - 1 (cnt <= 4096), t uses plan t % nplans. mode 0: okey[j] = sampled basis index
 * (before readout flips); mode != 0: oexp[j * npairs + p] = <P_p> on trajectory base + j */
HYQ_GPU_INTERNAL int hyq_gpu_traj_chunk(hyq_gpu_ctx *g, uint64_t base, uint64_t cnt, uint64_t *okey, double *oexp);

#ifdef __cplusplus
}
#endif

#endif /* HYQ_SIM_GPU_IFACE_H */
