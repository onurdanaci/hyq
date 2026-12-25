// sim/src/gpu_kernels.cu - CUDA FP64 device engine of the r021a GPU backend (built by nvcc when HYQ_CUDA resolves
// to 1; gpu_stub.c replaces it on CPU-only builds). Implements sim/src/sim_gpu_iface.h and the public probes of
// include/hyq/gpu.h. No noise math lives here: the host (hyq_sim.cpp) hands over fused operator lists.
//
//   NATIVE_SV    one kernel per op over 2^n amplitudes; sampling = fixed-order chunk sums (1024 amplitudes per
//                chunk) + a single-block deterministic inclusive scan + per-shot binary search over the chunk CDF.
//   PTM_PAULI    greedy k <= 6 qubit groups (padded with the lowest unused qubits, ascending), one CUDA block per
//                outer index loads its 4^k block into shared memory, applies the whole group, stores it once.
//   SUPEROP_2N   greedy k <= 5 rail groups; only blocks with outer row <= outer column are computed (one block per
//                (R <= C) pair), then the other half is mirrored rho[r][c] = conj(rho[c][r]) through 32 x 32
//                shared-memory tiles and the diagonal's imaginary part is zeroed (Hermiticity, as the CPU engine).
//   TRAJECTORIES batches of B statevectors in lock-step from the batch's first event op (a noise-free walker
//                supplies the shared prefix), host-identical keyed SplitMix64 draws on the device, lazy per-wire 2x2
//                pendings, non-unitary jumps flushed at once (r014 BLOCKER-01). Every reduction runs in a fixed
//                order, so a trajectory's result depends only on its keys: never on B, the free memory, or timing.
#include "hyq/gpu.h"
#include "sim_gpu_iface.h"

#include <cuda_runtime.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <new>
#include <string>
#include <vector>

namespace {

const int TPB = 256;
const int PTM_K = 6;                         // 4^6 doubles = 32 KiB shared per block
const int SO_K = 5;                          // 2 x 4^5 doubles = 16 KiB shared per block
const uint64_t SV_CH = 1024;                 // amplitudes per SV sampling chunk
const int RED_PER = 16;                      // elements per thread in fixed-order reductions
const uint64_t RED_CH = (uint64_t)TPB * RED_PER;
const uint64_t RESERVE = HYQ_GPU_RESERVE_BYTES;
enum { HYQ_GPU_ST_NONE = 0, HYQ_GPU_ST_SV = 1, HYQ_GPU_ST_PTM = 2, HYQ_GPU_ST_RHO = 3 };  // kind of the context's state

// ------------------------------------------------------------------ complex / RNG helpers (host and device)
struct C2 { double r, i; };
__host__ __device__ inline C2 mk(double r, double i) { C2 c; c.r = r; c.i = i; return c; }
__host__ __device__ inline C2 operator*(C2 a, C2 b) { return mk(a.r * b.r - a.i * b.i, a.r * b.i + a.i * b.r); }
__host__ __device__ inline C2 operator+(C2 a, C2 b) { return mk(a.r + b.r, a.i + b.i); }
__host__ __device__ inline C2 operator-(C2 a, C2 b) { return mk(a.r - b.r, a.i - b.i); }
__host__ __device__ inline C2 operator*(double s, C2 a) { return mk(a.r * s, a.i * s); }
__host__ __device__ inline C2 conjc(C2 a) { return mk(a.r, -a.i); }
__host__ __device__ inline bool nz(C2 a) { return a.r != 0.0 || a.i != 0.0; }
__device__ inline C2 ld(const double2 *v, uint64_t i) { const double2 x = v[i]; return mk(x.x, x.y); }
__device__ inline void sto(double2 *v, uint64_t i, C2 a) { v[i] = make_double2(a.r, a.i); }

__host__ __device__ inline uint64_t smix(uint64_t x) {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}
__host__ __device__ inline uint64_t key4(uint64_t s, uint64_t a, uint64_t b, uint64_t c) { return smix(smix(smix(smix(s) ^ a) ^ b) ^ c); }
__host__ __device__ inline uint64_t key6(uint64_t s, uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e) {
    return key4(key4(s, a, b, c), d, e, 0x6b65793655ULL);
}
__host__ __device__ inline double u01(uint64_t k) { return (double)(k >> 11) * (1.0 / 9007199254740992.0); }
__host__ __device__ inline int popc(uint64_t x) {
#ifdef __CUDA_ARCH__
    return __popcll(x);
#else
    return __builtin_popcountll(x);
#endif
}
__host__ __device__ inline C2 ipow(int k) {
    switch (k & 3) {
        case 0: return mk(1, 0);
        case 1: return mk(0, 1);
        case 2: return mk(-1, 0);
        default: return mk(0, -1);
    }
}
__host__ __device__ inline uint64_t ins0(uint64_t x, int p) { return ((x >> p) << (p + 1)) | (x & ((1ull << p) - 1)); }
__host__ __device__ inline uint64_t ins00(uint64_t x, int p) { return ((x >> p) << (p + 2)) | (x & ((1ull << p) - 1)); }

inline unsigned nblk(uint64_t m) { return (unsigned)((m + TPB - 1) / TPB); }
inline uint64_t cdiv(uint64_t a, uint64_t b) { return (a + b - 1) / b; }

// fixed-order block sum (blockDim.x == TPB)
__device__ double bsum(double v, double *sh) {
    const int t = threadIdx.x;
    sh[t] = v;
    __syncthreads();
    for (int s = TPB / 2; s > 0; s >>= 1) {
        if (t < s) sh[t] += sh[t + s];
        __syncthreads();
    }
    const double r = sh[0];
    __syncthreads();
    return r;
}

struct Buf { void *p = nullptr; size_t cap = 0; };
struct M2 { double m[8]; };
struct M4 { double m[32]; };

// ================================================================== NATIVE_SV kernels
__global__ void k_sv_init(double2 *v, uint64_t N) {
    const uint64_t i = (uint64_t)blockIdx.x * TPB + threadIdx.x;
    if (i < N) v[i] = make_double2(i == 0 ? 1.0 : 0.0, 0.0);
}
__global__ void k_sv_1q(double2 *v, uint64_t half, int q, M2 M) {
    const uint64_t i = (uint64_t)blockIdx.x * TPB + threadIdx.x;
    if (i >= half) return;
    const uint64_t s = 1ull << q, b = ins0(i, q);
    const C2 t0 = ld(v, b), t1 = ld(v, b + s);
    sto(v, b, mk(M.m[0], M.m[1]) * t0 + mk(M.m[2], M.m[3]) * t1);
    sto(v, b + s, mk(M.m[4], M.m[5]) * t0 + mk(M.m[6], M.m[7]) * t1);
}
__global__ void k_sv_2q(double2 *v, uint64_t quarter, int q0, int q1, M4 M) {
    const uint64_t i = (uint64_t)blockIdx.x * TPB + threadIdx.x;
    if (i >= quarter) return;
    const int lo = q0 < q1 ? q0 : q1, hi = q0 < q1 ? q1 : q0;
    const uint64_t b = ins0(ins0(i, lo), hi);
    const uint64_t off[4] = {0, 1ull << q0, 1ull << q1, (1ull << q0) | (1ull << q1)};
    C2 t[4];
    for (int j = 0; j < 4; ++j) t[j] = ld(v, b | off[j]);
    for (int r = 0; r < 4; ++r) {
        C2 s = mk(M.m[8 * r], M.m[8 * r + 1]) * t[0];
        for (int j = 1; j < 4; ++j) s = s + mk(M.m[8 * r + 2 * j], M.m[8 * r + 2 * j + 1]) * t[j];
        sto(v, b | off[r], s);
    }
}
// dense 2Q on (q0, q1) and a disjoint diagonal on (p0, p1) in one pass: the diagonal's traffic hides under the FP64 work
struct D4 { double m[8]; };
__global__ void k_sv_2q_dg(double2 *v, uint64_t quarter, int q0, int q1, M4 M, int p0, int p1, D4 D) {
    const uint64_t i = (uint64_t)blockIdx.x * TPB + threadIdx.x;
    if (i >= quarter) return;
    const int lo = q0 < q1 ? q0 : q1, hi = q0 < q1 ? q1 : q0;
    const uint64_t b = ins0(ins0(i, lo), hi);
    const int jd = (int)((b >> p0) & 1ull) | ((int)((b >> p1) & 1ull) << 1);  /* p0, p1 bits are the same for all 4 */
    const C2 f = mk(D.m[2 * jd], D.m[2 * jd + 1]);
    const uint64_t off[4] = {0, 1ull << q0, 1ull << q1, (1ull << q0) | (1ull << q1)};
    C2 t[4];
    for (int j = 0; j < 4; ++j) t[j] = f * ld(v, b | off[j]);
    for (int r = 0; r < 4; ++r) {
        C2 s = mk(M.m[8 * r], M.m[8 * r + 1]) * t[0];
        for (int j = 1; j < 4; ++j) s = s + mk(M.m[8 * r + 2 * j], M.m[8 * r + 2 * j + 1]) * t[j];
        sto(v, b | off[r], s);
    }
}
// diagonal fast paths (exact zero off-diagonals): one complex multiply per amplitude, memory-bound instead of FP64-bound
__global__ void k_sv_1q_diag(double2 *v, uint64_t N, int q, C2 d0, C2 d1) {
    const uint64_t i = (uint64_t)blockIdx.x * TPB + threadIdx.x;
    if (i >= N) return;
    sto(v, i, (((i >> q) & 1ull) ? d1 : d0) * ld(v, i));
}
__global__ void k_sv_2q_diag(double2 *v, uint64_t N, int q0, int q1, M4 M) {
    const uint64_t i = (uint64_t)blockIdx.x * TPB + threadIdx.x;
    if (i >= N) return;
    const int j = (int)((i >> q0) & 1ull) | ((int)((i >> q1) & 1ull) << 1);
    sto(v, i, mk(M.m[10 * j], M.m[10 * j + 1]) * ld(v, i));
}
// exp(-i t/2 P), the CPU sv_pauli_rot formulas term by term
__global__ void k_sv_prot_diag(double2 *v, uint64_t N, uint64_t z, double c, double s, C2 ph) {
    const uint64_t b = (uint64_t)blockIdx.x * TPB + threadIdx.x;
    if (b >= N) return;
    const double sg = (popc(z & b) & 1) ? -1.0 : 1.0;
    const C2 f = mk(c, 0) - sg * (mk(0, s) * ph);
    sto(v, b, ld(v, b) * f);
}
__global__ void k_sv_prot(double2 *v, uint64_t half, uint64_t x, uint64_t z, int hb, double c, double s, C2 ph) {
    const uint64_t i = (uint64_t)blockIdx.x * TPB + threadIdx.x;
    if (i >= half) return;
    const uint64_t b = ins0(i, hb), b2 = b ^ x;
    const C2 pb = ((popc(z & b) & 1) ? -1.0 : 1.0) * ph, pb2 = ((popc(z & b2) & 1) ? -1.0 : 1.0) * ph;
    const C2 vb = ld(v, b), vb2 = ld(v, b2);
    sto(v, b, c * vb - (mk(0, s) * pb2) * vb2);
    sto(v, b2, c * vb2 - (mk(0, s) * pb) * vb);
}
__global__ void k_sv_csum(const double2 *v, uint64_t N, double *cs) {
    __shared__ double sh[TPB];
    const uint64_t base = (uint64_t)blockIdx.x * SV_CH;
    double a = 0.0;
    for (int j = 0; j < (int)(SV_CH / TPB); ++j) {
        const uint64_t e = base + threadIdx.x + (uint64_t)j * TPB;
        if (e < N) { const double2 x = v[e]; a += x.x * x.x + x.y * x.y; }
    }
    const double r = bsum(a, sh);
    if (threadIdx.x == 0) cs[blockIdx.x] = r;
}
// single block of 1024 threads: deterministic inclusive scan
__global__ void k_scan(double *a, uint64_t m) {
    __shared__ double sh[1024];
    const int t = threadIdx.x;
    const uint64_t seg = (m + 1023) / 1024, s0 = (uint64_t)t * seg, s1 = s0 + seg < m ? s0 + seg : m;
    double s = 0.0;
    for (uint64_t e = s0; e < s1; ++e) s += a[e];
    sh[t] = s;
    __syncthreads();
    if (t == 0)
        for (int k = 1; k < 1024; ++k) sh[k] += sh[k - 1];
    __syncthreads();
    double run = t ? sh[t - 1] : 0.0;
    for (uint64_t e = s0; e < s1; ++e) { run += a[e]; a[e] = run; }
}
// shot j: first index whose cumulative probability / total exceeds u (the CPU Sampler's upper_bound)
__global__ void k_sv_sample(const double2 *v, uint64_t N, const double *cp, uint64_t nch, uint64_t seed, uint64_t req,
                            uint64_t item, uint64_t j0, uint64_t cnt, unsigned long long *out) {
    const uint64_t j = (uint64_t)blockIdx.x * TPB + threadIdx.x;
    if (j >= cnt) return;
    const double u = u01(key4(seed, req, item, j0 + j)), tot = cp[nch - 1];
    uint64_t res = N - 1;
    if (tot > 0.0) {
        uint64_t lo = 0, hi = nch;
        while (lo < hi) {
            const uint64_t mid = (lo + hi) / 2;
            if (cp[mid] / tot > u) hi = mid; else lo = mid + 1;
        }
        if (lo < nch) {
            double run = lo ? cp[lo - 1] : 0.0;
            const uint64_t e0 = lo * SV_CH, e1 = e0 + SV_CH < N ? e0 + SV_CH : N;
            int64_t last = -1;
            bool found = false;
            for (uint64_t e = e0; e < e1; ++e) {
                const double2 x = v[e];
                const double p = x.x * x.x + x.y * x.y;
                if (p > 0.0) {
                    last = (int64_t)e; run += p;
                    if (run / tot > u) { res = e; found = true; break; }
                }
            }
            if (!found && last >= 0) res = (uint64_t)last;
        }
    }
    out[j] = res;
}

// ================================================================== PTM_PAULI kernels
struct GHead { int k, nops, op0, lowc; int act[16]; int out[16]; };
struct GOpP { int kind, a, b, pad; long long off; };

__global__ void k_ptm_init(double *r, uint64_t N4) {
    const uint64_t i = (uint64_t)blockIdx.x * TPB + threadIdx.x;
    if (i < N4) r[i] = ((i ^ (i >> 1)) & 0x5555555555555555ULL) ? 0.0 : 1.0;  // every digit in {I, Z}
}
__device__ inline uint64_t dep4(uint64_t s, int k, const int *pos) {
    uint64_t y = 0;
    for (int j = 0; j < k; ++j) y |= ((s >> (2 * j)) & 3ull) << (2 * pos[j]);
    return y;
}
__global__ void k_ptm_group(double *r, const GHead *hp, const GOpP *ops, const double *mat, int n) {
    extern __shared__ double sh[];
    __shared__ GHead H;
    if (threadIdx.x == 0) H = *hp;
    __syncthreads();
    const int k = H.k;
    const uint64_t K = 1ull << (2 * k);
    const uint64_t base = dep4(blockIdx.x, n - k, H.out);
    for (uint64_t s = threadIdx.x; s < K; s += TPB) sh[s] = r[base | (H.lowc ? s : dep4(s, k, H.act))];
    __syncthreads();
    for (int o = 0; o < H.nops; ++o) {
        const GOpP g = ops[H.op0 + o];
        const double *m = mat + g.off;
        if (g.kind == 1) {
            const int p = 2 * g.a;
            const uint64_t s = 1ull << p, G = K >> 2;
            const bool tp = m[0] == 1 && m[1] == 0 && m[2] == 0 && m[3] == 0;
            for (uint64_t t = threadIdx.x; t < G; t += TPB) {
                const uint64_t i = ins00(t, p);
                const double a = sh[i], b = sh[i + s], c = sh[i + 2 * s], d = sh[i + 3 * s];
                if (!tp) sh[i] = m[0] * a + m[1] * b + m[2] * c + m[3] * d;
                for (int q = 1; q < 4; ++q) sh[i + q * s] = m[4 * q] * a + m[4 * q + 1] * b + m[4 * q + 2] * c + m[4 * q + 3] * d;
            }
        } else {
            const int pa = 2 * g.a, pb = 2 * g.b, plo = pa < pb ? pa : pb, phi = pa < pb ? pb : pa;
            const uint64_t s0 = 1ull << pa, s1 = 1ull << pb, G = K >> 4;
            for (uint64_t t = threadIdx.x; t < G; t += TPB) {
                const uint64_t i = ins00(ins00(t, plo), phi);
                double x[16];
                for (int a = 0; a < 16; ++a) x[a] = sh[i + (uint64_t)(a & 3) * s0 + (uint64_t)(a >> 2) * s1];
                for (int a = 0; a < 16; ++a) {
                    double z;
                    if (g.kind == 2) z = m[16 + a] * x[(int)m[a]];
                    else { z = m[16 * a] * x[0]; for (int b = 1; b < 16; ++b) z += m[16 * a + b] * x[b]; }
                    sh[i + (uint64_t)(a & 3) * s0 + (uint64_t)(a >> 2) * s1] = z;
                }
            }
        }
        __syncthreads();
    }
    for (uint64_t s = threadIdx.x; s < K; s += TPB) r[base | (H.lowc ? s : dep4(s, k, H.act))] = sh[s];
}

// ================================================================== SUPEROP_2N kernels
struct SHead { int k, nops, op0, lowc; int act[16]; int out[16]; };
struct SOpD { int nb, flags; int ps[4]; int off[16]; int rp[17]; int pad; long long nz; };

__device__ inline uint64_t dep1(uint64_t s, int k, const int *pos) {
    uint64_t y = 0;
    for (int j = 0; j < k; ++j) y |= ((s >> j) & 1ull) << pos[j];
    return y;
}
__global__ void k_so_init(double2 *v, uint64_t M) {
    const uint64_t i = (uint64_t)blockIdx.x * TPB + threadIdx.x;
    if (i < M) v[i] = make_double2(i == 0 ? 1.0 : 0.0, 0.0);
}
// one block per (outer row block R <= outer column block C)
__global__ void k_so_group(double2 *v, const SHead *hp, const SOpD *ops, const unsigned char *src, const double *mre,
                           const double *mim, int n) {
    extern __shared__ double sh[];
    __shared__ SHead H;
    if (threadIdx.x == 0) H = *hp;
    __syncthreads();
    const int k = H.k;
    const uint64_t K = 1ull << k, KK = K * K;
    double *sr = sh, *si = sh + KK;
    const uint64_t p = blockIdx.x;
    uint64_t C = (uint64_t)((sqrt(8.0 * (double)p + 1.0) - 1.0) / 2.0);
    while (C * (C + 1) / 2 > p) --C;
    while ((C + 1) * (C + 2) / 2 <= p) ++C;
    const uint64_t R = p - C * (C + 1) / 2;
    const uint64_t oR = dep1(R, n - k, H.out), oC = dep1(C, n - k, H.out);
    for (uint64_t s = threadIdx.x; s < KK; s += TPB) {
        const uint64_t rr = s & (K - 1), cc = s >> k;
        const uint64_t ir = H.lowc ? rr : dep1(rr, k, H.act), ic = H.lowc ? cc : dep1(cc, k, H.act);
        const double2 x = v[((oC | ic) << n) | oR | ir];
        sr[s] = x.x; si[s] = x.y;
    }
    __syncthreads();
    for (int o = 0; o < H.nops; ++o) {
        const SOpD *g = ops + H.op0 + o;
        const int NB = g->nb, D = 1 << NB;
        const bool real = (g->flags & HYQ_GPU_SOP_REAL) != 0, perm = (g->flags & HYQ_GPU_SOP_PERM) != 0;
        const unsigned char *gs = src + g->nz;
        const double *gr = mre + g->nz, *gi = mim + g->nz;
        const uint64_t G = KK >> NB;
        for (uint64_t j = threadIdx.x; j < G; j += TPB) {
            uint64_t base = j;
            for (int t = 0; t < NB; ++t) base = ins0(base, g->ps[t]);
            double tr[16], ti[16];
            for (int s = 0; s < D; ++s) { tr[s] = sr[base + g->off[s]]; ti[s] = si[base + g->off[s]]; }
            for (int d = 0; d < D; ++d) {
                double ar, ai;
                if (perm) { ar = tr[gs[d]]; ai = ti[gs[d]]; }
                else {
                    ar = 0.0; ai = 0.0;
                    for (int e = g->rp[d]; e < g->rp[d + 1]; ++e) {
                        const double a = tr[gs[e]], b = ti[gs[e]];
                        if (real) { ar += gr[e] * a; ai += gr[e] * b; }
                        else { ar += gr[e] * a - gi[e] * b; ai += gr[e] * b + gi[e] * a; }
                    }
                }
                sr[base + g->off[d]] = ar; si[base + g->off[d]] = ai;
            }
        }
        __syncthreads();
    }
    for (uint64_t s = threadIdx.x; s < KK; s += TPB) {
        const uint64_t rr = s & (K - 1), cc = s >> k;
        const uint64_t ir = H.lowc ? rr : dep1(rr, k, H.act), ic = H.lowc ? cc : dep1(cc, k, H.act);
        v[((oC | ic) << n) | oR | ir] = make_double2(sr[s], si[s]);
    }
}
// rho[r][c] = conj(rho[c][r]) wherever outer(r) > outer(c) (the half the group kernel skipped); block (32, 8)
__global__ void k_so_mirror(double2 *v, int n, uint64_t om) {
    __shared__ double2 tile[32][33];
    const uint64_t N = 1ull << n, R0 = (uint64_t)blockIdx.x * 32, C0 = (uint64_t)blockIdx.y * 32;
    const int tx = threadIdx.x;
    for (int i = threadIdx.y; i < 32; i += 8) {
        const uint64_t r = R0 + i, c = C0 + tx;
        if (r < N && c < N && (r & om) > (c & om)) tile[i][tx] = v[c + (r << n)];
    }
    __syncthreads();
    for (int i = threadIdx.y; i < 32; i += 8) {
        const uint64_t r = R0 + tx, c = C0 + i;
        if (r < N && c < N && (r & om) > (c & om)) { const double2 a = tile[tx][i]; v[r + (c << n)] = make_double2(a.x, -a.y); }
    }
}
__global__ void k_so_diag(double2 *v, int n) {
    const uint64_t c = (uint64_t)blockIdx.x * TPB + threadIdx.x;
    if (c < (1ull << n)) v[c + (c << n)].y = 0.0;
}

// ================================================================== shared readout kernels
__global__ void k_add(double *a, const double *b, uint64_t m) {
    const uint64_t i = (uint64_t)blockIdx.x * TPB + threadIdx.x;
    if (i < m) a[i] += b[i];
}
__global__ void k_div(double *a, uint64_t m, double d) {
    const uint64_t i = (uint64_t)blockIdx.x * TPB + threadIdx.x;
    if (i < m) a[i] /= d;
}
// partial sums of sum_c (-1)^|z&c| conj(v[c^x]) v[c] (SV) or sum_c (-1)^|z&c| rho[c][c^x] (vec rho)
__global__ void k_exp_part(const double2 *v, int n, int rho, uint64_t x, uint64_t z, double *part) {
    __shared__ double sh[TPB];
    const uint64_t N = 1ull << n;
    double ar = 0.0, ai = 0.0;
    for (int j = 0; j < RED_PER; ++j) {
        const uint64_t e = (uint64_t)blockIdx.x * RED_CH + threadIdx.x + (uint64_t)j * TPB;
        if (e >= N) break;
        const double sg = (popc(z & e) & 1) ? -1.0 : 1.0;
        if (rho) { const double2 a = v[e + ((e ^ x) << n)]; ar += sg * a.x; ai += sg * a.y; }
        else { const C2 t = (sg * conjc(ld(v, e ^ x))) * ld(v, e); ar += t.r; ai += t.i; }
    }
    const double r1 = bsum(ar, sh), r2 = bsum(ai, sh);
    if (threadIdx.x == 0) { part[2 * blockIdx.x] = r1; part[2 * blockIdx.x + 1] = r2; }
}
// batched Z-only expectations: TZ strings per pass, part[t * nb + block]
#define TZ 32
__global__ void k_expz_part(const double2 *v, int n, int rho, const unsigned long long *zs, int T, uint64_t nb, double *part) {
    __shared__ double sh[TPB];
    __shared__ unsigned long long zz[TZ];
    if (threadIdx.x < T) zz[threadIdx.x] = zs[threadIdx.x];
    __syncthreads();
    const uint64_t N = 1ull << n;
    double acc[TZ];
    for (int t = 0; t < TZ; ++t) acc[t] = 0.0;
    for (int j = 0; j < RED_PER; ++j) {
        const uint64_t e = (uint64_t)blockIdx.x * RED_CH + threadIdx.x + (uint64_t)j * TPB;
        if (e >= N) break;
        const double2 a = rho ? v[e + (e << n)] : v[e];
        const double p = rho ? a.x : a.x * a.x + a.y * a.y;
        for (int t = 0; t < TZ; ++t)
            if (t < T) acc[t] += (popc(zz[t] & e) & 1) ? -p : p;
    }
    for (int t = 0; t < T; ++t) {
        const double r = bsum(acc[t], sh);
        if (threadIdx.x == 0) part[(uint64_t)t * nb + blockIdx.x] = r;
    }
}
__global__ void k_partz_fin(const double *part, uint64_t nb, double *out) {
    __shared__ double sh[TPB];
    const double *pp = part + (uint64_t)blockIdx.x * nb;
    const uint64_t seg = (nb + TPB - 1) / TPB, s0 = (uint64_t)threadIdx.x * seg, s1 = s0 + seg < nb ? s0 + seg : nb;
    double a = 0.0;
    for (uint64_t e = s0; e < s1; ++e) a += pp[e];
    const double r = bsum(a, sh);
    if (threadIdx.x == 0) out[blockIdx.x] = r;
}
__global__ void k_part_fin(const double *part, uint64_t nb, double *out) {
    __shared__ double sh[TPB];
    const uint64_t seg = (nb + TPB - 1) / TPB, s0 = (uint64_t)threadIdx.x * seg, s1 = s0 + seg < nb ? s0 + seg : nb;
    double a = 0.0, b = 0.0;
    for (uint64_t e = s0; e < s1; ++e) { a += part[2 * e]; b += part[2 * e + 1]; }
    const double r1 = bsum(a, sh), r2 = bsum(b, sh);
    if (threadIdx.x == 0) { out[0] = r1; out[1] = r2; }
}
__global__ void k_gather(const double *r, const unsigned long long *idx, uint64_t m, double *out) {
    const uint64_t j = (uint64_t)blockIdx.x * TPB + threadIdx.x;
    if (j < m) out[j] = r[idx[j]];
}
__global__ void k_gather_diag(const double2 *v, int n, const unsigned long long *idx, uint64_t m, double *out) {
    const uint64_t j = (uint64_t)blockIdx.x * TPB + threadIdx.x;
    if (j < m) out[j] = v[idx[j] + (idx[j] << n)].x;
}

// ================================================================== TRAJECTORIES kernels
struct TjDev {
    double2 *sv, *pend, *F;
    int *pid, *flag, *mono;
    unsigned long long *t;
    double *part, *epart, *eout;
    int n, npairs;
    uint64_t N, nchmax;
    uint64_t seed, req, item;
    const hyq_gpu_top *ops;
    const double2 *kp;
    const unsigned long long *px, *pz;
};
__constant__ double c_pauli[4][8] = {{1, 0, 0, 0, 0, 0, 1, 0}, {0, 0, 1, 0, 1, 0, 0, 0}, {0, 0, 0, -1, 0, 1, 0, 0},
                                     {1, 0, 0, 0, 0, 0, -1, 0}};

__device__ inline double tjd(const TjDev &d, uint64_t t, uint64_t op, uint64_t sub) {
    return u01(key6(d.seed ^ HYQ_GPU_TJ_NOISE, d.req, d.item, t, op, sub));
}
__device__ inline void m2mul(const C2 *A, const C2 *B, C2 *Cm) {
    Cm[0] = A[0] * B[0] + A[1] * B[2]; Cm[1] = A[0] * B[1] + A[1] * B[3];
    Cm[2] = A[2] * B[0] + A[3] * B[2]; Cm[3] = A[2] * B[1] + A[3] * B[3];
}
__device__ inline void pget(const TjDev &d, int slot, int q, C2 *P) {
    for (int k = 0; k < 4; ++k) P[k] = ld(d.pend, ((uint64_t)slot * d.n + q) * 4 + k);
}
__device__ inline void pset(const TjDev &d, int slot, int q, const C2 *P) {
    for (int k = 0; k < 4; ++k) sto(d.pend, ((uint64_t)slot * d.n + q) * 4 + k, P[k]);
}
__device__ inline void preset(const TjDev &d, int slot, int q) {
    const C2 I[4] = {mk(1, 0), mk(0, 0), mk(0, 0), mk(1, 0)};
    pset(d, slot, q, I);
    d.pid[(uint64_t)slot * d.n + q] = 1;
}
__device__ inline void fold(const TjDev &d, int slot, int q, const C2 *G) {
    C2 P[4], T[4];
    pget(d, slot, q, P);
    m2mul(G, P, T);
    pset(d, slot, q, T);
    d.pid[(uint64_t)slot * d.n + q] = 0;
}
// mono / column structure of the slot's 4x4 matrix (the CPU tj_apply2 test)
__device__ inline void set_mono(const TjDev &d, int slot, const C2 *M) {
    int col[4] = {-1, -1, -1, -1};
    bool mono = true;
    for (int r = 0; r < 4 && mono; ++r) {
        col[r] = -1;
        for (int c = 0; c < 4; ++c)
            if (nz(M[r * 4 + c])) { if (col[r] >= 0) { mono = false; break; } col[r] = c; }
        if (col[r] < 0) mono = false;
    }
    int *m = d.mono + 5 * (uint64_t)slot;
    m[0] = mono ? 1 : 0;
    for (int r = 0; r < 4; ++r) m[1 + r] = col[r];
}
// reduced 2x2 of wire q with its pending applied: P rho P^dagger
__device__ inline void rho1p(const TjDev &d, int slot, int q, const C2 *r, C2 *rp) {
    if (d.pid[(uint64_t)slot * d.n + q]) { for (int k = 0; k < 4; ++k) rp[k] = r[k]; return; }
    C2 P[4];
    pget(d, slot, q, P);
    const C2 Pd[4] = {conjc(P[0]), conjc(P[2]), conjc(P[1]), conjc(P[3])};
    C2 t1[4];
    m2mul(P, r, t1);
    m2mul(t1, Pd, rp);
}

__global__ void k_tj_init(TjDev d, int slot) {
    const uint64_t i = (uint64_t)blockIdx.x * TPB + threadIdx.x;
    if (i < d.N) d.sv[(uint64_t)slot * d.N + i] = make_double2(i == 0 ? 1.0 : 0.0, 0.0);
    if (blockIdx.x == 0 && (int)threadIdx.x < d.n) preset(d, slot, threadIdx.x);
}
__global__ void k_tj_copy(TjDev d, int from, int s0) {
    const int slot = s0 + blockIdx.y;
    const uint64_t i = (uint64_t)blockIdx.x * TPB + threadIdx.x;
    if (i < d.N) d.sv[(uint64_t)slot * d.N + i] = d.sv[(uint64_t)from * d.N + i];
    if (blockIdx.x == 0 && (int)threadIdx.x < d.n) {
        const int q = threadIdx.x;
        C2 P[4];
        pget(d, from, q, P);
        pset(d, slot, q, P);
        d.pid[(uint64_t)slot * d.n + q] = d.pid[(uint64_t)from * d.n + q];
    }
}
__global__ void k_tj_fold(TjDev d, int s0, int ns, int q, M2 G) {
    const int j = blockIdx.x * TPB + threadIdx.x;
    if (j >= ns) return;
    const C2 g[4] = {mk(G.m[0], G.m[1]), mk(G.m[2], G.m[3]), mk(G.m[4], G.m[5]), mk(G.m[6], G.m[7])};
    fold(d, s0 + j, q, g);
}
// 2Q gate: M = U (P1 (x) P0) absorbs both pendings (or U itself when both are the identity)
__global__ void k_tj_g2prep(TjDev d, int s0, int ns, int opg) {
    const int j = blockIdx.x * TPB + threadIdx.x;
    if (j >= ns) return;
    const int slot = s0 + j;
    const hyq_gpu_top &op = d.ops[opg];
    const int l0 = op.l0, l1 = op.l1;
    C2 U[16], M[16];
    for (int x = 0; x < 16; ++x) U[x] = mk(op.U[2 * x], op.U[2 * x + 1]);
    if (d.pid[(uint64_t)slot * d.n + l0] && d.pid[(uint64_t)slot * d.n + l1]) {
        for (int x = 0; x < 16; ++x) M[x] = U[x];
    } else {
        C2 P0[4], P1[4], K[16];
        pget(d, slot, l0, P0);
        pget(d, slot, l1, P1);
        for (int r1 = 0; r1 < 2; ++r1) for (int r0 = 0; r0 < 2; ++r0) for (int c1 = 0; c1 < 2; ++c1) for (int c0 = 0; c0 < 2; ++c0)
            K[(r1 * 2 + r0) * 4 + (c1 * 2 + c0)] = P1[r1 * 2 + c1] * P0[r0 * 2 + c0];
        for (int r = 0; r < 4; ++r) for (int c = 0; c < 4; ++c) {
            C2 acc = mk(0, 0);
            for (int k = 0; k < 4; ++k) acc = acc + U[r * 4 + k] * K[k * 4 + c];
            M[r * 4 + c] = acc;
        }
        preset(d, slot, l0);
        preset(d, slot, l1);
    }
    for (int x = 0; x < 16; ++x) sto(d.F, (uint64_t)slot * 16 + x, M[x]);
    set_mono(d, slot, M);
    d.flag[slot] = 1;
}
__global__ void k_tj_apply2(TjDev d, int s0, int l0, int l1) {
    const int slot = s0 + blockIdx.y;
    if (!d.flag[slot]) return;
    const uint64_t i = (uint64_t)blockIdx.x * TPB + threadIdx.x;
    if (i >= (d.N >> 2)) return;
    const int lo = l0 < l1 ? l0 : l1, hi = l0 < l1 ? l1 : l0;
    const uint64_t b = ins0(ins0(i, lo), hi), ta = 1ull << l0, tb = 1ull << l1;
    const uint64_t off[4] = {0, ta, tb, ta + tb};
    const int *mo = d.mono + 5 * (uint64_t)slot;
    const double2 *Mp = d.F + (uint64_t)slot * 16;
    double2 *v = d.sv + (uint64_t)slot * d.N;
    double xr[4], xi[4];
    for (int c = 0; c < 4; ++c) { const double2 z = v[b + off[c]]; xr[c] = z.x; xi[c] = z.y; }
    for (int r = 0; r < 4; ++r) {
        if (mo[0]) {
            const int c = mo[1 + r];
            const double2 a = Mp[r * 4 + c];
            v[b + off[r]] = make_double2(a.x * xr[c] - a.y * xi[c], a.x * xi[c] + a.y * xr[c]);
        } else {
            double sr = 0, si = 0;
            for (int c = 0; c < 4; ++c) { const double2 a = Mp[r * 4 + c]; sr += a.x * xr[c] - a.y * xi[c]; si += a.x * xi[c] + a.y * xr[c]; }
            v[b + off[r]] = make_double2(sr, si);
        }
    }
}
__global__ void k_tj_apply1(TjDev d, int s0, int q) {
    const int slot = s0 + blockIdx.y;
    if (!d.flag[slot]) return;
    const uint64_t i = (uint64_t)blockIdx.x * TPB + threadIdx.x;
    if (i >= (d.N >> 1)) return;
    const double2 *Mp = d.F + (uint64_t)slot * 16;
    const double a0 = Mp[0].x, b0 = Mp[0].y, a1 = Mp[1].x, b1 = Mp[1].y, a2 = Mp[2].x, b2 = Mp[2].y, a3 = Mp[3].x, b3 = Mp[3].y;
    const uint64_t s = 1ull << q, b = ins0(i, q);
    double2 *v = d.sv + (uint64_t)slot * d.N;
    const double2 x = v[b], y = v[b + s];
    v[b] = make_double2(a0 * x.x - b0 * x.y + a1 * y.x - b1 * y.y, a0 * x.y + b0 * x.x + a1 * y.y + b1 * y.x);
    v[b + s] = make_double2(a2 * x.x - b2 * x.y + a3 * y.x - b3 * y.y, a2 * x.y + b2 * x.x + a3 * y.y + b3 * y.x);
}
// partial reduced 2x2 (r00, r11, Re, Im of x conj(y)) of wire q; which >= 0: only when the channel draw fires
__global__ void k_tj_r1part(TjDev d, int s0, int opg, int opi, int q, int which, int sub) {
    __shared__ double sh[TPB];
    const int slot = s0 + blockIdx.y;
    if (which >= 0) {
        const hyq_gpu_tchan &c = which < 2 ? d.ops[opg].idle[which] : d.ops[opg].ch[which - 2];
        if (!c.on || tjd(d, d.t[slot], opi, sub) < c.w) return;
    }
    const uint64_t half = d.N >> 1, s = 1ull << q;
    const double2 *v = d.sv + (uint64_t)slot * d.N;
    double r00 = 0, r11 = 0, cr = 0, ci = 0;
    for (int j = 0; j < RED_PER; ++j) {
        const uint64_t e = (uint64_t)blockIdx.x * RED_CH + threadIdx.x + (uint64_t)j * TPB;
        if (e >= half) break;
        const uint64_t i = ins0(e, q);
        const double2 x = v[i], y = v[i + s];
        r00 += x.x * x.x + x.y * x.y; r11 += y.x * y.x + y.y * y.y;
        cr += x.x * y.x + x.y * y.y; ci += x.y * y.x - x.x * y.y;
    }
    double *o = d.part + ((uint64_t)slot * d.nchmax + blockIdx.x) * 32;
    const double a = bsum(r00, sh), b = bsum(r11, sh), c = bsum(cr, sh), e = bsum(ci, sh);
    if (threadIdx.x == 0) { o[0] = a; o[1] = b; o[2] = c; o[3] = e; }
}
__device__ inline void r1sum(const TjDev &d, int slot, uint64_t nch, C2 *r) {
    double r00 = 0, r11 = 0, cr = 0, ci = 0;
    for (uint64_t ch = 0; ch < nch; ++ch) {
        const double *o = d.part + ((uint64_t)slot * d.nchmax + ch) * 32;
        r00 += o[0]; r11 += o[1]; cr += o[2]; ci += o[3];
    }
    r[0] = mk(r00, 0); r[1] = mk(cr, ci); r[2] = mk(cr, -ci); r[3] = mk(r11, 0);
}
// identity-first channel (the CPU tj_chan): pick K1 / K2 / K3, F = K / sqrt(p) * pending, flush it
__global__ void k_tj_chan_dec(TjDev d, int s0, int ns, int opg, int opi, int q, int which, int sub, uint64_t nch) {
    const int j = blockIdx.x * TPB + threadIdx.x;
    if (j >= ns) return;
    const int slot = s0 + j;
    d.flag[slot] = 0;
    const hyq_gpu_tchan &c = which < 2 ? d.ops[opg].idle[which] : d.ops[opg].ch[which - 2];
    const double u = tjd(d, d.t[slot], opi, sub);
    if (!c.on || u < c.w) return;
    C2 r[4], rp[4];
    r1sum(d, slot, nch, r);
    rho1p(d, slot, q, r, rp);
    const double N0 = fmax(0.0, rp[0].r), N1 = fmax(0.0, rp[3].r);
    const double p[3] = {c.k10 * c.k10 * N0 + c.k11 * c.k11 * N1, c.u * N0, c.d * N1};
    const double tot = p[0] + p[1] + p[2];
    if (!(tot > 0.0)) return;
    const double x = fmin(1.0, (u - c.w) / (1.0 - c.w)) * tot;
    int k = 0;
    if (x >= p[0]) k = x >= p[0] + p[1] ? 2 : 1;
    while (p[k] <= 0.0) k = (k + 2) % 3;
    C2 M[4] = {mk(0, 0), mk(0, 0), mk(0, 0), mk(0, 0)};
    const double sc = 1.0 / sqrt(p[k]);
    if (k == 0) { M[0] = mk(c.k10 * sc, 0); M[3] = mk(c.k11 * sc, 0); }
    else if (k == 1) M[2] = mk(sqrt(c.u) * sc, 0);
    else M[1] = mk(sqrt(c.d) * sc, 0);
    C2 P[4], Fm[4];
    pget(d, slot, q, P);
    m2mul(M, P, Fm);
    for (int x2 = 0; x2 < 4; ++x2) sto(d.F, (uint64_t)slot * 16 + x2, Fm[x2]);
    preset(d, slot, q);
    d.flag[slot] = 1;
}
__global__ void k_tj_pauli(TjDev d, int s0, int ns, int opg, int opi) {
    const int j = blockIdx.x * TPB + threadIdx.x;
    if (j >= ns) return;
    const int slot = s0 + j;
    const hyq_gpu_top &op = d.ops[opg];
    if (!op.pz_on) return;
    const double u = tjd(d, d.t[slot], opi, 4);
    if (u < op.pz_cum[0]) return;
    int b = 1;
    while (b < 15 && u >= op.pz_cum[b]) ++b;
    C2 G[4];
    if (b & 3) { for (int k = 0; k < 4; ++k) G[k] = mk(c_pauli[b & 3][2 * k], c_pauli[b & 3][2 * k + 1]); fold(d, slot, op.l0, G); }
    if (b >> 2) { for (int k = 0; k < 4; ++k) G[k] = mk(c_pauli[b >> 2][2 * k], c_pauli[b >> 2][2 * k + 1]); fold(d, slot, op.l1, G); }
}
// state-dependent Kraus choice (the CPU tj_kraus), dim dd = 2 or 4, reduced matrix r (dd x dd)
__device__ inline int kraus_pick(const TjDev &d, const hyq_gpu_top &op, const C2 *r, double u, double *pk) {
    const int dd = op.kr_d, m = op.kr_m;
    double p[16], tot = 0.0;
    for (int jj = 0; jj < m; ++jj) {
        const double2 *K = d.kp + op.kr_off + (uint64_t)jj * dd * dd;
        double acc = 0.0;
        for (int o = 0; o < dd; ++o) {
            C2 row = mk(0, 0);
            for (int i = 0; i < dd; ++i) {
                C2 ri = mk(0, 0);
                for (int k = 0; k < dd; ++k) ri = ri + r[i * dd + k] * conjc(ld(K, o * dd + k));
                row = row + ld(K, o * dd + i) * ri;
            }
            acc += row.r;
        }
        p[jj] = fmax(0.0, acc); tot += p[jj];
    }
    if (!(tot > 0.0)) return -1;
    const double x = u * tot;
    int k = 0; double run = p[0];
    while (k + 1 < m && (x >= run || p[k] <= 0.0)) run += p[++k];
    while (p[k] <= 0.0 && k > 0) --k;
    *pk = p[k];
    return k;
}
__global__ void k_tj_kr1_dec(TjDev d, int s0, int ns, int opg, int opi, uint64_t nch) {
    const int j = blockIdx.x * TPB + threadIdx.x;
    if (j >= ns) return;
    const int slot = s0 + j;
    d.flag[slot] = 0;
    const hyq_gpu_top &op = d.ops[opg];
    C2 r[4], rp[4];
    r1sum(d, slot, nch, r);
    rho1p(d, slot, op.l0, r, rp);
    double pk = 0.0;
    const int k = kraus_pick(d, op, rp, tjd(d, d.t[slot], opi, 2), &pk);
    if (k < 0) return;
    const double sc = 1.0 / sqrt(pk);
    const double2 *K = d.kp + op.kr_off + (uint64_t)k * 4;
    C2 M[4], P[4], Fm[4];
    for (int x = 0; x < 4; ++x) M[x] = sc * ld(K, x);
    pget(d, slot, op.l0, P);
    m2mul(M, P, Fm);
    for (int x = 0; x < 4; ++x) sto(d.F, (uint64_t)slot * 16 + x, Fm[x]);
    preset(d, slot, op.l0);
    d.flag[slot] = 1;
}
// partial reduced 4x4 of wires (l0 = local bit 0, l1 = bit 1): psi_x conj(psi_y)
__global__ void k_tj_r2part(TjDev d, int s0, int l0, int l1) {
    __shared__ double sh[TPB];
    const int slot = s0 + blockIdx.y;
    const uint64_t quarter = d.N >> 2, ta = 1ull << l0, tb = 1ull << l1;
    const int lo = l0 < l1 ? l0 : l1, hi = l0 < l1 ? l1 : l0;
    const uint64_t off[4] = {0, ta, tb, ta + tb};
    const double2 *v = d.sv + (uint64_t)slot * d.N;
    double ar[16], ai[16];
    for (int x = 0; x < 16; ++x) { ar[x] = 0; ai[x] = 0; }
    for (int j = 0; j < RED_PER; ++j) {
        const uint64_t e = (uint64_t)blockIdx.x * RED_CH + threadIdx.x + (uint64_t)j * TPB;
        if (e >= quarter) break;
        const uint64_t b = ins0(ins0(e, lo), hi);
        double xr[4], xi[4];
        for (int c = 0; c < 4; ++c) { const double2 z = v[b + off[c]]; xr[c] = z.x; xi[c] = z.y; }
        for (int x = 0; x < 4; ++x) for (int y = 0; y < 4; ++y) {
            ar[x * 4 + y] += xr[x] * xr[y] + xi[x] * xi[y]; ai[x * 4 + y] += xi[x] * xr[y] - xr[x] * xi[y];
        }
    }
    double *o = d.part + ((uint64_t)slot * d.nchmax + blockIdx.x) * 32;
    for (int x = 0; x < 16; ++x) {
        const double a = bsum(ar[x], sh), b = bsum(ai[x], sh);
        if (threadIdx.x == 0) { o[2 * x] = a; o[2 * x + 1] = b; }
    }
}
__global__ void k_tj_kr2_dec(TjDev d, int s0, int ns, int opg, int opi, uint64_t nch) {
    const int j = blockIdx.x * TPB + threadIdx.x;
    if (j >= ns) return;
    const int slot = s0 + j;
    d.flag[slot] = 0;
    const hyq_gpu_top &op = d.ops[opg];
    double a[32];
    for (int x = 0; x < 32; ++x) a[x] = 0.0;
    for (uint64_t ch = 0; ch < nch; ++ch) {
        const double *o = d.part + ((uint64_t)slot * d.nchmax + ch) * 32;
        for (int x = 0; x < 32; ++x) a[x] += o[x];
    }
    C2 r[16];
    for (int x = 0; x < 16; ++x) r[x] = mk(a[2 * x], a[2 * x + 1]);
    double pk = 0.0;
    const int k = kraus_pick(d, op, r, tjd(d, d.t[slot], opi, 2), &pk);
    if (k < 0) return;
    const double sc = 1.0 / sqrt(pk);
    const double2 *K = d.kp + op.kr_off + (uint64_t)k * 16;
    C2 M[16];
    for (int x = 0; x < 16; ++x) { M[x] = sc * ld(K, x); sto(d.F, (uint64_t)slot * 16 + x, M[x]); }
    set_mono(d, slot, M);
    d.flag[slot] = 1;
}
__global__ void k_tj_flushprep(TjDev d, int s0, int ns, int q) {
    const int j = blockIdx.x * TPB + threadIdx.x;
    if (j >= ns) return;
    const int slot = s0 + j;
    if (d.pid[(uint64_t)slot * d.n + q]) { d.flag[slot] = 0; return; }
    C2 P[4];
    pget(d, slot, q, P);
    for (int x = 0; x < 4; ++x) sto(d.F, (uint64_t)slot * 16 + x, P[x]);
    preset(d, slot, q);
    d.flag[slot] = 1;
}
__global__ void k_tj_psum(TjDev d, int s0) {
    __shared__ double sh[TPB];
    const int slot = s0 + blockIdx.y;
    const double2 *v = d.sv + (uint64_t)slot * d.N;
    double a = 0.0;
    for (int j = 0; j < RED_PER; ++j) {
        const uint64_t e = (uint64_t)blockIdx.x * RED_CH + threadIdx.x + (uint64_t)j * TPB;
        if (e >= d.N) break;
        const double2 x = v[e];
        a += x.x * x.x + x.y * x.y;
    }
    const double r = bsum(a, sh);
    if (threadIdx.x == 0) d.part[((uint64_t)slot * d.nchmax + blockIdx.x) * 32] = r;
}
// measurement of slot slotmap[j] with the trajectory's TJ_MEAS draw (the CPU tj_draw_sv walk, chunk-skipping)
__global__ void k_tj_draw(TjDev d, uint64_t cnt, const int *slotmap, const unsigned long long *tl, unsigned long long *out,
                          uint64_t nch) {
    const uint64_t j = (uint64_t)blockIdx.x * TPB + threadIdx.x;
    if (j >= cnt) return;
    const int slot = slotmap[j];
    const double um = u01(key6(d.seed ^ HYQ_GPU_TJ_MEAS, d.req, d.item, tl[j], 0, 0));
    const double2 *v = d.sv + (uint64_t)slot * d.N;
    double tot = 0.0;
    for (uint64_t ch = 0; ch < nch; ++ch) tot += d.part[((uint64_t)slot * d.nchmax + ch) * 32];
    const double x = um * tot;
    double run = 0.0;
    int64_t lastch = -1;
    for (uint64_t ch = 0; ch < nch; ++ch) {
        const double cs = d.part[((uint64_t)slot * d.nchmax + ch) * 32];
        if (cs > 0.0) lastch = (int64_t)ch;
        if (x < run + cs) {
            const uint64_t e1 = (ch + 1) * RED_CH < d.N ? (ch + 1) * RED_CH : d.N;
            for (uint64_t e = ch * RED_CH; e < e1; ++e) {
                const double2 a = v[e];
                const double pc = a.x * a.x + a.y * a.y;
                if (pc > 0.0) { run += pc; if (x < run) { out[j] = e; return; } }
            }
        } else run += cs;
    }
    uint64_t last = 0;
    if (lastch >= 0) {
        const uint64_t e1 = ((uint64_t)lastch + 1) * RED_CH < d.N ? ((uint64_t)lastch + 1) * RED_CH : d.N;
        for (uint64_t e = (uint64_t)lastch * RED_CH; e < e1; ++e) { const double2 a = v[e]; if (a.x * a.x + a.y * a.y > 0.0) last = e; }
    }
    out[j] = last;
}
__global__ void k_tj_epart(TjDev d, int s0) {
    __shared__ double sh[TPB];
    const int slot = s0 + blockIdx.y, p = blockIdx.z;
    const uint64_t x = d.px[p], z = d.pz[p];
    const double2 *v = d.sv + (uint64_t)slot * d.N;
    double ar = 0.0, ai = 0.0;
    for (int j = 0; j < RED_PER; ++j) {
        const uint64_t c = (uint64_t)blockIdx.x * RED_CH + threadIdx.x + (uint64_t)j * TPB;
        if (c >= d.N) break;
        const double sg = (popc(z & c) & 1) ? -1.0 : 1.0;
        const double2 a = v[c ^ x], b = v[c];
        ar += sg * (a.x * b.x + a.y * b.y); ai += sg * (a.x * b.y - a.y * b.x);
    }
    const double r1 = bsum(ar, sh), r2 = bsum(ai, sh);
    if (threadIdx.x == 0) {
        double *o = d.epart + (((uint64_t)slot * d.npairs + p) * d.nchmax + blockIdx.x) * 2;
        o[0] = r1; o[1] = r2;
    }
}
__global__ void k_tj_efin(TjDev d, int s0, int ns, uint64_t nch) {
    const uint64_t j = (uint64_t)blockIdx.x * TPB + threadIdx.x;
    if (j >= (uint64_t)ns * d.npairs) return;
    const int slot = s0 + (int)(j / d.npairs), p = (int)(j % d.npairs);
    double ar = 0.0, ai = 0.0;
    for (uint64_t ch = 0; ch < nch; ++ch) {
        const double *o = d.epart + (((uint64_t)slot * d.npairs + p) * d.nchmax + ch) * 2;
        ar += o[0]; ai += o[1];
    }
    const C2 ph = ipow(popc(d.px[p] & d.pz[p]));
    d.eout[(uint64_t)slot * d.npairs + p] = ph.r * ar - ph.i * ai;
}
// first op with a non-identity event of each trajectory (draws only, the CPU tj_event)
__global__ void k_tj_prescan(const hyq_gpu_top *ops, const long long *poff, int nplans, uint64_t seed, uint64_t req,
                             uint64_t item, uint64_t cnt, const unsigned long long *tl, unsigned int *fout) {
    const uint64_t j = (uint64_t)blockIdx.x * TPB + threadIdx.x;
    if (j >= cnt) return;
    const uint64_t t = tl[j];
    const int p = (int)(t % (uint64_t)nplans);
    const long long i0 = poff[p], nops = poff[p + 1] - i0;
    unsigned int f = (unsigned int)nops;
    for (long long i = 0; i < nops; ++i) {
        const hyq_gpu_top &o = ops[i0 + i];
        bool ev = o.kr_m > 0;
        for (int w = 0; w < 2 && !ev; ++w)
            if (o.idle[w].on && u01(key6(seed ^ HYQ_GPU_TJ_NOISE, req, item, t, (uint64_t)i, (uint64_t)w)) >= o.idle[w].w) ev = true;
        if (!ev && o.ch[0].on && u01(key6(seed ^ HYQ_GPU_TJ_NOISE, req, item, t, (uint64_t)i, 2)) >= o.ch[0].w) ev = true;
        if (!ev && o.ch[1].on && u01(key6(seed ^ HYQ_GPU_TJ_NOISE, req, item, t, (uint64_t)i, 3)) >= o.ch[1].w) ev = true;
        if (!ev && o.pz_on && u01(key6(seed ^ HYQ_GPU_TJ_NOISE, req, item, t, (uint64_t)i, 4)) >= o.pz_cum[0]) ev = true;
        if (ev) { f = (unsigned int)i; break; }
    }
    fout[j] = f;
}

struct DevGuard {
    int prev = -1;
    bool ok = false;
    explicit DevGuard(int d) {
        if (cudaGetDevice(&prev) != cudaSuccess) { cudaGetLastError(); prev = -1; }
        ok = cudaSetDevice(d) == cudaSuccess;
        if (!ok) cudaGetLastError();
    }
    ~DevGuard() {
        if (prev >= 0 && cudaSetDevice(prev) != cudaSuccess) cudaGetLastError();
    }
};

}  // namespace

struct hyq_gpu_ctx {
    int dev = 0;
    cudaStream_t st = nullptr;
    Buf main, acc, scr, aux, opsb, matb, srcb, reb, imb, red;  // states and per-call tables
    Buf tops, tkp, tpx, tpz, tpo, trj, taux;                   // trajectory tables and batch workspace
    size_t total = 0;
    uint64_t limit = 0;
    int kind = 0, n = 0;
    // the running twirl sum in acc (r021a polemos BLOCKER-01): what smp == 0 sized it for and the last sample added;
    // kind == 0 means no sum is open. A later sample must match all of it before anything touches acc.
    struct { int kind = 0, n = 0, ns = 0, smp = -1; uint64_t m = 0; } accst;
    bool sv_cdf = false;
    uint64_t sv_nch = 0;
    std::string err;
    struct {
        bool ready = false;
        int n = 0, nplans = 0, mode = 0;
        uint64_t seed = 0, req = 0, item = 0;
        size_t npairs = 0;
        std::vector<hyq_gpu_top> ops;
        std::vector<long long> off;
        std::vector<int32_t> rot;
    } tj;
};

namespace {

int gfail(hyq_gpu_ctx *g, int code, const std::string &m) { g->err = m; return code; }
int cufail(hyq_gpu_ctx *g, cudaError_t e, const char *what) {
    cudaGetLastError();  // clear a non-sticky error so the context stays usable
    g->kind = 0;
    g->accst.kind = 0;
    return gfail(g, e == cudaErrorMemoryAllocation ? HYQ_E_MEMORY : HYQ_E_BACKEND,
                 std::string("CUDA ") + what + ": " + cudaGetErrorString(e));
}
#define CK(call, what) do { const cudaError_t e_ = (call); if (e_ != cudaSuccess) return cufail(g, e_, what); } while (0)
#define CKL(what) CK(cudaGetLastError(), what)
#define RC(x) do { const int rc_ = (x); if (rc_ < 0) return rc_; } while (0)

std::string mib(uint64_t b) { char t[32]; std::snprintf(t, sizeof(t), "%.1f MiB", (double)b / 1048576.0); return t; }

// grow-only persistent buffer under the VRAM guard (live free memory or the test budget, minus the reserve)
int grow(hyq_gpu_ctx *g, Buf &b, size_t bytes, const char *what) {
    if (bytes == 0) bytes = 256;
    if (b.cap >= bytes) return HYQ_OK;
    const uint64_t others = g->total - b.cap;
    if (g->limit) {
        if (others + bytes + RESERVE > g->limit)
            return gfail(g, HYQ_E_MEMORY, std::string("HYQ_E_MEMORY: ") + what + " needs " + mib(bytes) + ", test VRAM budget " +
                                              mib(g->limit) + " holds " + mib(others) + " (+ 128 MiB reserve)");
    } else {
        size_t fr = 0, tot = 0;
        const cudaError_t e = cudaMemGetInfo(&fr, &tot);
        if (e != cudaSuccess) return cufail(g, e, "cudaMemGetInfo");
        if ((uint64_t)bytes + RESERVE > (uint64_t)fr + b.cap)
            return gfail(g, HYQ_E_MEMORY, std::string("HYQ_E_MEMORY: ") + what + " needs " + mib(bytes) + ", device has " +
                                              mib((uint64_t)fr + b.cap) + " free (128 MiB reserve)");
    }
    if (b.p) { cudaFree(b.p); b.p = nullptr; g->total -= b.cap; b.cap = 0; }
    void *p = nullptr;
    const cudaError_t e = cudaMalloc(&p, bytes);
    if (e != cudaSuccess) {
        cudaGetLastError();
        return gfail(g, HYQ_E_MEMORY, std::string("HYQ_E_MEMORY: cudaMalloc of ") + mib(bytes) + " for " + what + " failed");
    }
    b.p = p; b.cap = bytes; g->total += bytes;
    return HYQ_OK;
}
int upload(hyq_gpu_ctx *g, Buf &b, const void *src, size_t bytes, const char *what) {
    RC(grow(g, b, bytes, what));
    if (bytes) CK(cudaMemcpyAsync(b.p, src, bytes, cudaMemcpyHostToDevice, g->st), what);
    return HYQ_OK;
}
int download(hyq_gpu_ctx *g, void *dst, const void *src, size_t bytes, const char *what) {
    if (bytes) CK(cudaMemcpyAsync(dst, src, bytes, cudaMemcpyDeviceToHost, g->st), what);
    CK(cudaStreamSynchronize(g->st), what);
    return HYQ_OK;
}

M2 m2_of(const double *m) { M2 r; for (int i = 0; i < 8; ++i) r.m[i] = m[i]; return r; }
M4 m4_of(const double *m) { M4 r; for (int i = 0; i < 32; ++i) r.m[i] = m[i]; return r; }

// greedy grouping shared by PTM (digits) and SUPEROP (rails): ops move only past disjoint qubits, k_eff <= k,
// padded with the lowest unused qubits ascending (coalescing rule)
struct Grp { std::vector<int> act, out, ops; };
std::vector<Grp> group_ops(int n, int k, size_t nops, const int *nr, const int *q0, const int *q1) {
    std::vector<int> todo(nops);
    for (size_t i = 0; i < nops; ++i) todo[i] = (int)i;
    std::vector<Grp> out;
    while (!todo.empty()) {
        std::vector<int> now, later;
        std::vector<char> blocked(n, 0), used(n, 0);
        int cnt = 0;
        for (int i : todo) {
            const int qs[2] = {q0[i], q1[i]};
            bool ok = true; int add = 0;
            for (int j = 0; j < nr[i]; ++j) { ok = ok && !blocked[qs[j]]; add += !used[qs[j]]; }
            if (ok && cnt + add <= k) { for (int j = 0; j < nr[i]; ++j) used[qs[j]] = 1; cnt += add; now.push_back(i); }
            else { for (int j = 0; j < nr[i]; ++j) blocked[qs[j]] = 1; later.push_back(i); }
        }
        for (int q = 0; q < n && cnt < k; ++q) if (!used[q]) { used[q] = 1; ++cnt; }  // lowest first
        Grp gr;
        for (int q = 0; q < n; ++q) (used[q] ? gr.act : gr.out).push_back(q);
        gr.ops = now;
        out.push_back(gr);
        todo.swap(later);
    }
    return out;
}

int check_ctx(hyq_gpu_ctx *g) {
    if (!g) return HYQ_E_ARG;
    return HYQ_OK;
}

}  // namespace

// ================================================================== public probes (include/hyq/gpu.h)
extern "C" {

int32_t hyq_gpu_dev_count(void) {
    int c = 0;
    if (cudaGetDeviceCount(&c) != cudaSuccess) { cudaGetLastError(); return 0; }
    return c > 0 ? c : 0;
}

int32_t hyq_gpu_available(void) { return hyq_gpu_dev_count() > 0 ? 1 : 0; }

int hyq_gpu_query(int32_t device_id, hyq_gpu_info *out) {
    if (!out || (out->struct_size != 0 && out->struct_size != sizeof(hyq_gpu_info)) || device_id < 0) return HYQ_E_ARG;
    const int32_t cnt = hyq_gpu_dev_count();
    if (cnt == 0) {
        if (device_id > 0) return HYQ_E_ARG;
        std::memset(out, 0, sizeof(*out));
        out->struct_size = sizeof(hyq_gpu_info);
        return HYQ_OK;
    }
    if (device_id >= cnt) return HYQ_E_ARG;
    DevGuard dg(device_id);
    if (!dg.ok) return HYQ_E_BACKEND;
    cudaDeviceProp pr;
    if (cudaGetDeviceProperties(&pr, device_id) != cudaSuccess) { cudaGetLastError(); return HYQ_E_BACKEND; }
    size_t fr = 0, tot = 0;
    if (cudaMemGetInfo(&fr, &tot) != cudaSuccess) { cudaGetLastError(); return HYQ_E_BACKEND; }
    std::memset(out, 0, sizeof(*out));
    out->struct_size = sizeof(hyq_gpu_info);
    out->available = 1;
    out->device_count = cnt;
    out->device_id = device_id;
    out->compute_major = pr.major;
    out->compute_minor = pr.minor;
    out->total_vram_bytes = tot;
    out->free_vram_bytes = fr;
    std::memcpy(out->name, pr.name, strnlen(pr.name, sizeof(out->name) - 1));  // *out is zeroed: NUL-terminated
    return HYQ_OK;
}

// ================================================================== context
int hyq_gpu_ctx_create(int32_t device_id, hyq_gpu_ctx **out) {
    if (!out) return HYQ_E_ARG;
    *out = nullptr;
    const int32_t cnt = hyq_gpu_dev_count();
    if (cnt == 0) return HYQ_E_UNSUPPORTED;
    if (device_id < 0 || device_id >= cnt) return HYQ_E_ARG;
    hyq_gpu_ctx *g = new (std::nothrow) hyq_gpu_ctx;
    if (!g) return HYQ_E_MEMORY;
    g->dev = device_id;
    DevGuard dg(device_id);
    if (!dg.ok || cudaStreamCreateWithFlags(&g->st, cudaStreamNonBlocking) != cudaSuccess) {
        cudaGetLastError();
        delete g;
        return HYQ_E_BACKEND;
    }
    *out = g;
    return HYQ_OK;
}

void hyq_gpu_ctx_destroy(hyq_gpu_ctx *g) {
    if (!g) return;
    {
        DevGuard dg(g->dev);
        Buf *all[] = {&g->main, &g->acc, &g->scr, &g->aux, &g->opsb, &g->matb, &g->srcb, &g->reb, &g->imb, &g->red,
                      &g->tops, &g->tkp, &g->tpx, &g->tpz, &g->tpo, &g->trj, &g->taux};
        if (g->st) cudaStreamSynchronize(g->st);
        for (Buf *b : all) if (b->p) cudaFree(b->p);
        if (g->st) cudaStreamDestroy(g->st);
        cudaGetLastError();
    }
    delete g;
}

void hyq_gpu_ctx_set_vram_limit(hyq_gpu_ctx *g, uint64_t bytes) { if (g) g->limit = bytes; }
const char *hyq_gpu_ctx_error(const hyq_gpu_ctx *g) { return g ? g->err.c_str() : "null GPU context"; }

// ================================================================== NATIVE_SV
int hyq_gpu_sv_run(hyq_gpu_ctx *g, int32_t n, const hyq_gpu_svop *ops, size_t nops) {
    RC(check_ctx(g));
    if (n < 1 || n > HYQ_GPU_MAX_SV_Q || (nops > 0 && !ops)) return gfail(g, HYQ_E_ARG, "sv_run: bad arguments");
    DevGuard dg(g->dev);
    g->kind = HYQ_GPU_ST_NONE; g->sv_cdf = false;
    const uint64_t N = 1ull << n;
    RC(grow(g, g->main, N * sizeof(double2), "NATIVE_SV state"));
    double2 *v = static_cast<double2 *>(g->main.p);
    k_sv_init<<<nblk(N), TPB, 0, g->st>>>(v, N);
    CKL("k_sv_init");
    for (size_t i = 0; i < nops; ++i) {
        const hyq_gpu_svop &o = ops[i];
        if (o.k == 1) {
            if (o.q0 < 0 || o.q0 >= n) return gfail(g, HYQ_E_ARG, "sv_run: qubit out of range");
            if (o.m[2] == 0 && o.m[3] == 0 && o.m[4] == 0 && o.m[5] == 0)
                k_sv_1q_diag<<<nblk(N), TPB, 0, g->st>>>(v, N, o.q0, mk(o.m[0], o.m[1]), mk(o.m[6], o.m[7]));
            else k_sv_1q<<<nblk(N >> 1), TPB, 0, g->st>>>(v, N >> 1, o.q0, m2_of(o.m));
        } else if (o.k == 2) {
            if (n < 2 || o.q0 < 0 || o.q0 >= n || o.q1 < 0 || o.q1 >= n || o.q0 == o.q1) return gfail(g, HYQ_E_ARG, "sv_run: 2Q qubits out of range");
            bool diag = true;
            for (int r = 0; r < 4 && diag; ++r)
                for (int c = 0; c < 4; ++c)
                    if (r != c && (o.m[8 * r + 2 * c] != 0 || o.m[8 * r + 2 * c + 1] != 0)) { diag = false; break; }
            if (diag) k_sv_2q_diag<<<nblk(N), TPB, 0, g->st>>>(v, N, o.q0, o.q1, m4_of(o.m));
            else k_sv_2q<<<nblk(N >> 2), TPB, 0, g->st>>>(v, N >> 2, o.q0, o.q1, m4_of(o.m));
        } else if (o.k == 3) {
            if (n < 4 || o.q0 < 0 || o.q0 >= n || o.q1 < 0 || o.q1 >= n || o.q0 == o.q1 || o.p0 < 0 || o.p0 >= n || o.p1 < 0 ||
                o.p1 >= n || o.p0 == o.p1 || o.p0 == o.q0 || o.p0 == o.q1 || o.p1 == o.q0 || o.p1 == o.q1)
                return gfail(g, HYQ_E_ARG, "sv_run: fused op qubits out of range");
            D4 dd; for (int x = 0; x < 8; ++x) dd.m[x] = o.d[x];
            k_sv_2q_dg<<<nblk(N >> 2), TPB, 0, g->st>>>(v, N >> 2, o.q0, o.q1, m4_of(o.m), o.p0, o.p1, dd);
        } else if (o.k == 0) {
            if (n < 64 && ((o.x | o.z) >> n)) return gfail(g, HYQ_E_ARG, "sv_run: Pauli support out of range");
            const C2 ph = ipow(popc(o.x & o.z));
            const double c = std::cos(o.m[0] / 2), s = std::sin(o.m[0] / 2);
            if (o.x == 0) k_sv_prot_diag<<<nblk(N), TPB, 0, g->st>>>(v, N, o.z, c, s, ph);
            else k_sv_prot<<<nblk(N >> 1), TPB, 0, g->st>>>(v, N >> 1, o.x, o.z, 63 - __builtin_clzll(o.x), c, s, ph);
        } else return gfail(g, HYQ_E_ARG, "sv_run: bad op kind");
        CKL("NATIVE_SV op");
    }
    g->kind = HYQ_GPU_ST_SV; g->n = n;
    return HYQ_OK;
}

int hyq_gpu_sv_sample_prepare(hyq_gpu_ctx *g) {
    RC(check_ctx(g));
    if (g->kind != HYQ_GPU_ST_SV) return gfail(g, HYQ_E_ARG, "sv_sample_prepare: no SV state");
    DevGuard dg(g->dev);
    const uint64_t N = 1ull << g->n, nch = cdiv(N, SV_CH);
    RC(grow(g, g->scr, nch * sizeof(double), "SV sampling CDF"));
    double *cs = static_cast<double *>(g->scr.p);
    k_sv_csum<<<(unsigned)nch, TPB, 0, g->st>>>(static_cast<const double2 *>(g->main.p), N, cs);
    CKL("k_sv_csum");
    k_scan<<<1, 1024, 0, g->st>>>(cs, nch);
    CKL("k_scan");
    g->sv_nch = nch; g->sv_cdf = true;
    return HYQ_OK;
}

int hyq_gpu_sv_sample_chunk(hyq_gpu_ctx *g, uint64_t seed, uint64_t req, uint64_t item, uint64_t j0, uint64_t cnt,
                            uint64_t *out) {
    RC(check_ctx(g));
    if (!g->sv_cdf || g->kind != HYQ_GPU_ST_SV) return gfail(g, HYQ_E_ARG, "sv_sample_chunk: CDF not prepared");
    if (cnt == 0) return HYQ_OK;
    if (!out) return gfail(g, HYQ_E_ARG, "sv_sample_chunk: NULL out");
    DevGuard dg(g->dev);
    RC(grow(g, g->aux, cnt * sizeof(unsigned long long), "SV sample buffer"));
    k_sv_sample<<<nblk(cnt), TPB, 0, g->st>>>(static_cast<const double2 *>(g->main.p), 1ull << g->n, static_cast<const double *>(g->scr.p),
                                              g->sv_nch, seed, req, item, j0, cnt, static_cast<unsigned long long *>(g->aux.p));
    CKL("k_sv_sample");
    return download(g, out, g->aux.p, cnt * sizeof(uint64_t), "SV samples D2H");
}

int hyq_gpu_state_download(hyq_gpu_ctx *g, double *out, size_t ndoubles) {
    RC(check_ctx(g));
    if (g->kind == HYQ_GPU_ST_NONE || !out) return gfail(g, HYQ_E_ARG, "state_download: no state");
    const uint64_t need = g->kind == HYQ_GPU_ST_SV ? 2ull << g->n : g->kind == HYQ_GPU_ST_PTM ? 1ull << (2 * g->n) : 2ull << (2 * g->n);
    if (ndoubles != need) return gfail(g, HYQ_E_ARG, "state_download: size mismatch");
    DevGuard dg(g->dev);
    return download(g, out, g->main.p, need * sizeof(double), "state D2H");
}

// ================================================================== PTM_PAULI
int hyq_gpu_ptm_run(hyq_gpu_ctx *g, int32_t n, const hyq_gpu_pop *ops, size_t nops, const double *mdata, size_t nm,
                    int32_t *passes) {
    RC(check_ctx(g));
    if (n < 1 || n > HYQ_GPU_MAX_PTM_Q || (nops > 0 && (!ops || !mdata))) return gfail(g, HYQ_E_ARG, "ptm_run: bad arguments");
    std::vector<int> nr(nops), q0(nops), q1(nops);
    for (size_t i = 0; i < nops; ++i) {
        const hyq_gpu_pop &o = ops[i];
        const size_t len = o.kind == 1 ? 16 : o.kind == 2 ? 32 : o.kind == 3 ? 256 : 0;
        if (!len || o.off < 0 || (size_t)o.off + len > nm || o.q0 < 0 || o.q0 >= n) return gfail(g, HYQ_E_ARG, "ptm_run: bad op");
        if (o.kind != 1 && (o.q1 < 0 || o.q1 >= n || o.q1 == o.q0)) return gfail(g, HYQ_E_ARG, "ptm_run: bad 2Q op");
        if (o.kind == 2)
            for (int a = 0; a < 16; ++a) { const double sf = mdata[o.off + a]; if (!(sf >= 0 && sf <= 15) || sf != (double)(int)sf) return gfail(g, HYQ_E_ARG, "ptm_run: bad monomial source"); }
        nr[i] = o.kind == 1 ? 1 : 2; q0[i] = o.q0; q1[i] = o.kind == 1 ? -1 : o.q1;
    }
    DevGuard dg(g->dev);
    g->kind = HYQ_GPU_ST_NONE;
    const uint64_t N4 = 1ull << (2 * n);
    RC(grow(g, g->main, N4 * sizeof(double), "PTM_PAULI state"));
    double *r = static_cast<double *>(g->main.p);
    k_ptm_init<<<nblk(N4), TPB, 0, g->st>>>(r, N4);
    CKL("k_ptm_init");
    const int k = std::min(PTM_K, n);
    const std::vector<Grp> grs = group_ops(n, k, nops, nr.data(), q0.data(), q1.data());
    std::vector<GHead> hd(grs.size());
    std::vector<GOpP> go;
    for (size_t gi = 0; gi < grs.size(); ++gi) {
        const Grp &gr = grs[gi];
        GHead &h = hd[gi];
        std::memset(&h, 0, sizeof(h));
        h.k = (int)gr.act.size(); h.nops = (int)gr.ops.size(); h.op0 = (int)go.size(); h.lowc = 1;
        std::vector<int> loc(n, -1);
        for (int j = 0; j < h.k; ++j) { h.act[j] = gr.act[j]; loc[gr.act[j]] = j; if (gr.act[j] != j) h.lowc = 0; }
        for (size_t j = 0; j < gr.out.size(); ++j) h.out[j] = gr.out[j];
        for (int i : gr.ops) {
            GOpP o; o.kind = ops[i].kind; o.a = loc[ops[i].q0]; o.b = ops[i].kind == 1 ? 0 : loc[ops[i].q1]; o.pad = 0; o.off = ops[i].off;
            go.push_back(o);
        }
    }
    RC(upload(g, g->opsb, hd.data(), hd.size() * sizeof(GHead), "PTM group table"));
    RC(upload(g, g->aux, go.data(), go.size() * sizeof(GOpP), "PTM op table"));
    RC(upload(g, g->matb, mdata, nm * sizeof(double), "PTM matrices"));
    for (size_t gi = 0; gi < hd.size(); ++gi) {
        const int kk = hd[gi].k;
        const uint64_t O = 1ull << (2 * (n - kk));
        k_ptm_group<<<(unsigned)O, TPB, (size_t)(1ull << (2 * kk)) * sizeof(double), g->st>>>(
            r, static_cast<const GHead *>(g->opsb.p) + gi, static_cast<const GOpP *>(g->aux.p), static_cast<const double *>(g->matb.p), n);
        CKL("k_ptm_group");
    }
    CK(cudaStreamSynchronize(g->st), "PTM_PAULI run");
    if (passes) *passes = (int32_t)hd.size();
    g->kind = HYQ_GPU_ST_PTM; g->n = n;
    return HYQ_OK;
}

// ================================================================== SUPEROP_2N
int hyq_gpu_superop_run(hyq_gpu_ctx *g, int32_t n, const hyq_gpu_sop *ops, size_t nops, const uint8_t *src,
                        const double *re, const double *im, size_t nnz, int32_t *passes) {
    RC(check_ctx(g));
    if (n < 1 || n > HYQ_GPU_MAX_SO_Q || (nops > 0 && !ops) || (nnz > 0 && (!src || !re || !im)))
        return gfail(g, HYQ_E_ARG, "superop_run: bad arguments");
    std::vector<int> nr(nops), q0(nops), q1(nops);
    for (size_t i = 0; i < nops; ++i) {
        const hyq_gpu_sop &o = ops[i];
        const int D = o.nr == 1 ? 4 : o.nr == 2 ? 16 : 0;
        if (!D || o.off < 0 || o.q0 < 0 || o.q0 >= n || (o.nr == 2 && (o.q1 < 0 || o.q1 >= n || o.q1 == o.q0)))
            return gfail(g, HYQ_E_ARG, "superop_run: bad op");
        if (o.rp[0] != 0) return gfail(g, HYQ_E_ARG, "superop_run: bad CSR");
        for (int d = 0; d < D; ++d) if (o.rp[d + 1] < o.rp[d]) return gfail(g, HYQ_E_ARG, "superop_run: bad CSR");
        if ((size_t)o.off + (size_t)o.rp[D] > nnz) return gfail(g, HYQ_E_ARG, "superop_run: CSR beyond nnz");
        for (int e = 0; e < o.rp[D]; ++e) if (src[o.off + e] >= D) return gfail(g, HYQ_E_ARG, "superop_run: CSR source out of range");
        if ((o.flags & HYQ_GPU_SOP_PERM) && o.rp[D] != D) return gfail(g, HYQ_E_ARG, "superop_run: permutation flag on a non-permutation");
        nr[i] = o.nr; q0[i] = o.q0; q1[i] = o.nr == 2 ? o.q1 : -1;
    }
    DevGuard dg(g->dev);
    g->kind = HYQ_GPU_ST_NONE;
    const uint64_t N = 1ull << n, M = N * N;
    RC(grow(g, g->main, M * sizeof(double2), "SUPEROP_2N state"));
    double2 *v = static_cast<double2 *>(g->main.p);
    k_so_init<<<nblk(M), TPB, 0, g->st>>>(v, M);
    CKL("k_so_init");
    const int k = std::min(SO_K, n);
    const std::vector<Grp> grs = group_ops(n, k, nops, nr.data(), q0.data(), q1.data());
    std::vector<SHead> hd(grs.size());
    std::vector<SOpD> so;
    std::vector<uint64_t> oms(grs.size());
    for (size_t gi = 0; gi < grs.size(); ++gi) {
        const Grp &gr = grs[gi];
        SHead &h = hd[gi];
        std::memset(&h, 0, sizeof(h));
        h.k = (int)gr.act.size(); h.nops = (int)gr.ops.size(); h.op0 = (int)so.size(); h.lowc = 1;
        std::vector<int> loc(n, -1);
        for (int j = 0; j < h.k; ++j) { h.act[j] = gr.act[j]; loc[gr.act[j]] = j; if (gr.act[j] != j) h.lowc = 0; }
        uint64_t om = 0;
        for (size_t j = 0; j < gr.out.size(); ++j) { h.out[j] = gr.out[j]; om |= 1ull << gr.out[j]; }
        oms[gi] = om;
        const int kk = h.k;
        for (int i : gr.ops) {
            const hyq_gpu_sop &o = ops[i];
            SOpD d;
            std::memset(&d, 0, sizeof(d));
            int pos[4], nb;
            if (o.nr == 1) { const int a = loc[o.q0]; pos[0] = a; pos[1] = a + kk; nb = 2; }
            else { const int a = loc[o.q0], b = loc[o.q1]; pos[0] = a; pos[1] = b; pos[2] = a + kk; pos[3] = b + kk; nb = 4; }
            d.nb = nb; d.flags = o.flags;
            for (int s = 0; s < (1 << nb); ++s) {
                int f = 0;
                for (int t = 0; t < nb; ++t) if ((s >> t) & 1) f |= 1 << pos[t];
                d.off[s] = f;
            }
            for (int t = 0; t < nb; ++t) d.ps[t] = pos[t];
            std::sort(d.ps, d.ps + nb);
            for (int x = 0; x < 17; ++x) d.rp[x] = x <= (1 << nb) ? o.rp[x] : 0;
            d.nz = o.off;
            so.push_back(d);
        }
    }
    RC(upload(g, g->opsb, hd.data(), hd.size() * sizeof(SHead), "SUPEROP group table"));
    RC(upload(g, g->aux, so.data(), so.size() * sizeof(SOpD), "SUPEROP op table"));
    RC(upload(g, g->srcb, src, nnz, "SUPEROP CSR sources"));
    RC(upload(g, g->reb, re, nnz * sizeof(double), "SUPEROP CSR values"));
    RC(upload(g, g->imb, im, nnz * sizeof(double), "SUPEROP CSR values"));
    for (size_t gi = 0; gi < hd.size(); ++gi) {
        const int kk = hd[gi].k;
        const uint64_t O = 1ull << (n - kk), npair = O * (O + 1) / 2;
        k_so_group<<<(unsigned)npair, TPB, 2 * (size_t)(1ull << (2 * kk)) * sizeof(double), g->st>>>(
            v, static_cast<const SHead *>(g->opsb.p) + gi, static_cast<const SOpD *>(g->aux.p), static_cast<const unsigned char *>(g->srcb.p),
            static_cast<const double *>(g->reb.p), static_cast<const double *>(g->imb.p), n);
        CKL("k_so_group");
        if (O > 1) {
            const unsigned t = (unsigned)cdiv(N, 32);
            k_so_mirror<<<dim3(t, t), dim3(32, 8), 0, g->st>>>(v, n, oms[gi]);
            CKL("k_so_mirror");
        }
        k_so_diag<<<nblk(N), TPB, 0, g->st>>>(v, n);
        CKL("k_so_diag");
    }
    CK(cudaStreamSynchronize(g->st), "SUPEROP_2N run");
    if (passes) *passes = (int32_t)hd.size();
    g->kind = HYQ_GPU_ST_RHO; g->n = n;
    return HYQ_OK;
}

int hyq_gpu_accumulate(hyq_gpu_ctx *g, int32_t smp, int32_t ns) {
    RC(check_ctx(g));
    if ((g->kind != HYQ_GPU_ST_PTM && g->kind != HYQ_GPU_ST_RHO) || ns < 1 || smp < 0 || smp >= ns) return gfail(g, HYQ_E_ARG, "accumulate: bad arguments");
    if (ns == 1) return HYQ_OK;
    DevGuard dg(g->dev);
    const uint64_t m = g->kind == HYQ_GPU_ST_PTM ? 1ull << (2 * g->n) : 2ull << (2 * g->n);
    const int kind = g->kind, n = g->n;
    if (g->main.cap < m * sizeof(double)) { g->accst.kind = 0; return gfail(g, HYQ_E_ARG, "accumulate: state buffer smaller than the state"); }
    if (smp == 0) {
        g->accst.kind = 0;
        RC(grow(g, g->acc, m * sizeof(double), "twirl accumulator"));
        CK(cudaMemcpyAsync(g->acc.p, g->main.p, m * sizeof(double), cudaMemcpyDeviceToDevice, g->st), "accumulate copy");
        g->accst.kind = kind; g->accst.n = n; g->accst.ns = ns; g->accst.smp = 0; g->accst.m = m;
    } else {
        if (g->accst.kind != kind || g->accst.n != n || g->accst.ns != ns || g->accst.smp != smp - 1 || g->accst.m != m ||
            !g->acc.p || g->acc.cap < m * sizeof(double)) {
            g->accst.kind = 0;
            return gfail(g, HYQ_E_ARG, "accumulate: twirl sample does not continue the open sum (engine, qubit count, "
                                       "sample count and order must match sample 0)");
        }
        k_add<<<nblk(m), TPB, 0, g->st>>>(static_cast<double *>(g->acc.p), static_cast<const double *>(g->main.p), m);
        CKL("k_add");
        g->accst.smp = smp;
    }
    if (smp == ns - 1) {
        k_div<<<nblk(m), TPB, 0, g->st>>>(static_cast<double *>(g->acc.p), m, (double)ns);
        CKL("k_div");
        std::swap(g->main, g->acc);
        g->accst.kind = 0;
    }
    CK(cudaStreamSynchronize(g->st), "accumulate");
    g->kind = kind; g->n = n;
    return HYQ_OK;
}

int hyq_gpu_expect(hyq_gpu_ctx *g, uint64_t x, uint64_t z, double *out) {
    RC(check_ctx(g));
    if (!out || g->kind == HYQ_GPU_ST_NONE) return gfail(g, HYQ_E_ARG, "expect: no state");
    const int n = g->n;
    if (n < 64 && ((x | z) >> n)) return gfail(g, HYQ_E_ARG, "expect: Pauli support out of range");
    DevGuard dg(g->dev);
    if (g->kind == HYQ_GPU_ST_PTM) {
        uint64_t idx = 0;
        for (int l = 0; l < n; ++l) {
            const int xb = (x >> l) & 1, zb = (z >> l) & 1;
            const uint64_t dgt = xb && zb ? 2 : xb ? 1 : zb ? 3 : 0;
            idx |= dgt << (2 * l);
        }
        return download(g, out, static_cast<const double *>(g->main.p) + idx, sizeof(double), "PTM expect D2H");
    }
    const uint64_t N = 1ull << n, nb = cdiv(N, RED_CH);
    RC(grow(g, g->red, (2 * nb + 2) * sizeof(double), "expectation partials"));
    double *part = static_cast<double *>(g->red.p);
    k_exp_part<<<(unsigned)nb, TPB, 0, g->st>>>(static_cast<const double2 *>(g->main.p), n, g->kind == HYQ_GPU_ST_RHO, x, z, part);
    CKL("k_exp_part");
    k_part_fin<<<1, TPB, 0, g->st>>>(part, nb, part + 2 * nb);
    CKL("k_part_fin");
    double acc[2];
    RC(download(g, acc, part + 2 * nb, sizeof(acc), "expect D2H"));
    const C2 ph = ipow(popc(x & z));
    *out = ph.r * acc[0] - ph.i * acc[1];
    return HYQ_OK;
}

int hyq_gpu_expect_z(hyq_gpu_ctx *g, const uint64_t *z, size_t m, double *out) {
    RC(check_ctx(g));
    if (m == 0) return HYQ_OK;
    if (!z || !out || (g->kind != HYQ_GPU_ST_SV && g->kind != HYQ_GPU_ST_RHO)) return gfail(g, HYQ_E_ARG, "expect_z: bad arguments");
    const int n = g->n;
    for (size_t j = 0; j < m; ++j) if (n < 64 && (z[j] >> n)) return gfail(g, HYQ_E_ARG, "expect_z: Pauli support out of range");
    DevGuard dg(g->dev);
    const uint64_t N = 1ull << n, nb = cdiv(N, RED_CH);
    RC(grow(g, g->red, (TZ * nb + 2 * TZ) * sizeof(double), "Z expectation partials"));
    double *part = static_cast<double *>(g->red.p), *res = part + TZ * nb;
    unsigned long long *dz = reinterpret_cast<unsigned long long *>(res + TZ);
    for (size_t j0 = 0; j0 < m; j0 += TZ) {
        const int T = (int)(m - j0 < TZ ? m - j0 : TZ);
        CK(cudaMemcpyAsync(dz, z + j0, (size_t)T * sizeof(uint64_t), cudaMemcpyHostToDevice, g->st), "expect_z H2D");
        k_expz_part<<<(unsigned)nb, TPB, 0, g->st>>>(static_cast<const double2 *>(g->main.p), n, g->kind == HYQ_GPU_ST_RHO, dz, T, nb, part);
        CKL("k_expz_part");
        k_partz_fin<<<(unsigned)T, TPB, 0, g->st>>>(part, nb, res);
        CKL("k_partz_fin");
        RC(download(g, out + j0, res, (size_t)T * sizeof(double), "expect_z D2H"));
    }
    return HYQ_OK;
}

int hyq_gpu_gather(hyq_gpu_ctx *g, const uint64_t *idx, size_t m, double *out) {
    RC(check_ctx(g));
    if (m == 0) return HYQ_OK;
    if (!idx || !out || m > 8192 || (g->kind != HYQ_GPU_ST_PTM && g->kind != HYQ_GPU_ST_RHO)) return gfail(g, HYQ_E_ARG, "gather: bad arguments");
    const uint64_t lim = g->kind == HYQ_GPU_ST_PTM ? 1ull << (2 * g->n) : 1ull << g->n;
    for (size_t j = 0; j < m; ++j) if (idx[j] >= lim) return gfail(g, HYQ_E_ARG, "gather: index out of range");
    DevGuard dg(g->dev);
    RC(grow(g, g->red, m * 2 * sizeof(double), "gather buffer"));
    unsigned long long *di = static_cast<unsigned long long *>(g->red.p);
    double *dout = static_cast<double *>(g->red.p) + m;
    CK(cudaMemcpyAsync(di, idx, m * sizeof(uint64_t), cudaMemcpyHostToDevice, g->st), "gather H2D");
    if (g->kind == HYQ_GPU_ST_PTM) k_gather<<<nblk(m), TPB, 0, g->st>>>(static_cast<const double *>(g->main.p), di, m, dout);
    else k_gather_diag<<<nblk(m), TPB, 0, g->st>>>(static_cast<const double2 *>(g->main.p), g->n, di, m, dout);
    CKL("k_gather");
    return download(g, out, dout, m * sizeof(double), "gather D2H");
}

// ================================================================== TRAJECTORIES
int hyq_gpu_traj_setup(hyq_gpu_ctx *g, const hyq_gpu_traj_desc *d) {
    RC(check_ctx(g));
    g->tj.ready = false;
    if (!d || d->n < 1 || d->n > HYQ_GPU_MAX_TRAJ_Q || d->nplans < 1 || d->mode < 0 || d->mode > 2 || !d->plan_off)
        return gfail(g, HYQ_E_ARG, "traj_setup: bad arguments");
    if (d->plan_off[0] != 0) return gfail(g, HYQ_E_ARG, "traj_setup: plan_off[0] != 0");
    for (int p = 0; p < d->nplans; ++p) if (d->plan_off[p + 1] < d->plan_off[p]) return gfail(g, HYQ_E_ARG, "traj_setup: plan_off not monotone");
    const size_t nops = (size_t)d->plan_off[d->nplans];
    if (nops > 0 && !d->ops) return gfail(g, HYQ_E_ARG, "traj_setup: NULL ops");
    if (d->mode != 0 && d->npairs > 0 && (!d->px || !d->pz)) return gfail(g, HYQ_E_ARG, "traj_setup: NULL Pauli pairs");
    if (d->mode == 0 && !d->rot) return gfail(g, HYQ_E_ARG, "traj_setup: NULL rot");
    for (size_t i = 0; i < nops; ++i) {
        const hyq_gpu_top &o = d->ops[i];
        if (o.l0 < 0 || o.l0 >= d->n || (o.two && (d->n < 2 || o.l1 < 0 || o.l1 >= d->n || o.l1 == o.l0))) return gfail(g, HYQ_E_ARG, "traj_setup: bad op wires");
        if (o.kr_m > 0) {
            if ((o.kr_d != 2 && o.kr_d != 4) || (o.kr_d == 4) != (o.two != 0) || o.kr_m > 16 || o.kr_off < 0 ||
                (size_t)o.kr_off + (size_t)o.kr_m * o.kr_d * o.kr_d > d->nk || !d->kpool)
                return gfail(g, HYQ_E_ARG, "traj_setup: bad Kraus set");
        }
    }
    if (d->mode != 0 && d->npairs > 65535) return gfail(g, HYQ_E_ARG, "traj_setup: more than 65535 Pauli pairs");
    if (d->mode != 0) for (size_t p = 0; p < d->npairs; ++p) if (d->n < 64 && ((d->px[p] | d->pz[p]) >> d->n)) return gfail(g, HYQ_E_ARG, "traj_setup: Pauli pair out of range");
    DevGuard dg(g->dev);
    g->tj.n = d->n; g->tj.nplans = d->nplans; g->tj.mode = d->mode;
    g->tj.seed = d->seed; g->tj.req = d->req; g->tj.item = d->item;
    g->tj.npairs = d->mode != 0 ? d->npairs : 0;
    g->tj.ops.assign(d->ops, d->ops + nops);
    g->tj.off.assign(d->plan_off, d->plan_off + d->nplans + 1);
    g->tj.rot.assign(d->n, 0);
    if (d->mode == 0) g->tj.rot.assign(d->rot, d->rot + d->n);
    RC(upload(g, g->tops, g->tj.ops.data(), nops * sizeof(hyq_gpu_top), "trajectory op table"));
    RC(upload(g, g->tpo, g->tj.off.data(), g->tj.off.size() * sizeof(long long), "trajectory plan offsets"));
    RC(upload(g, g->tkp, d->kpool, d->nk * 2 * sizeof(double), "trajectory Kraus pool"));
    if (g->tj.npairs) {
        RC(upload(g, g->tpx, d->px, d->npairs * sizeof(uint64_t), "trajectory Pauli pairs"));
        RC(upload(g, g->tpz, d->pz, d->npairs * sizeof(uint64_t), "trajectory Pauli pairs"));
    }
    CK(cudaStreamSynchronize(g->st), "traj_setup");
    g->tj.ready = true;
    return HYQ_OK;
}

}  // extern "C"

namespace {

size_t al256(size_t b) { return (b + 255) & ~(size_t)255; }

struct TjRun {
    hyq_gpu_ctx *g;
    TjDev d;
    int B;
    uint64_t nchA, nchP, nchQ;
};

int tj_gate(TjRun &R, int s0, int ns, long long opg) {
    hyq_gpu_ctx *g = R.g;
    const hyq_gpu_top &op = g->tj.ops[(size_t)opg];
    if (!op.two) {
        k_tj_fold<<<nblk(ns), TPB, 0, g->st>>>(R.d, s0, ns, op.l0, m2_of(op.U));
        CKL("k_tj_fold");
        return HYQ_OK;
    }
    k_tj_g2prep<<<nblk(ns), TPB, 0, g->st>>>(R.d, s0, ns, (int)opg);
    CKL("k_tj_g2prep");
    k_tj_apply2<<<dim3(nblk(R.d.N >> 2), ns), TPB, 0, g->st>>>(R.d, s0, op.l0, op.l1);
    CKL("k_tj_apply2");
    return HYQ_OK;
}
int tj_chan(TjRun &R, int s0, int ns, long long opg, int opi, int q, int which, int sub) {
    hyq_gpu_ctx *g = R.g;
    k_tj_r1part<<<dim3((unsigned)R.nchP, ns), TPB, 0, g->st>>>(R.d, s0, (int)opg, opi, q, which, sub);
    CKL("k_tj_r1part");
    k_tj_chan_dec<<<nblk(ns), TPB, 0, g->st>>>(R.d, s0, ns, (int)opg, opi, q, which, sub, R.nchP);
    CKL("k_tj_chan_dec");
    k_tj_apply1<<<dim3(nblk(R.d.N >> 1), ns), TPB, 0, g->st>>>(R.d, s0, q);
    CKL("k_tj_apply1");
    return HYQ_OK;
}
// one noisy op (the CPU tj_op order): idle relaxation per wire, gate, then gate noise
int tj_op(TjRun &R, int s0, int ns, long long opg, int opi) {
    hyq_gpu_ctx *g = R.g;
    const hyq_gpu_top &op = g->tj.ops[(size_t)opg];
    if (op.idle[0].on) RC(tj_chan(R, s0, ns, opg, opi, op.l0, 0, 0));
    if (op.two && op.idle[1].on) RC(tj_chan(R, s0, ns, opg, opi, op.l1, 1, 1));
    RC(tj_gate(R, s0, ns, opg));
    if (op.kr_m > 0) {
        if (op.kr_d == 2) {
            k_tj_r1part<<<dim3((unsigned)R.nchP, ns), TPB, 0, g->st>>>(R.d, s0, (int)opg, opi, op.l0, -1, 2);
            CKL("k_tj_r1part");
            k_tj_kr1_dec<<<nblk(ns), TPB, 0, g->st>>>(R.d, s0, ns, (int)opg, opi, R.nchP);
            CKL("k_tj_kr1_dec");
            k_tj_apply1<<<dim3(nblk(R.d.N >> 1), ns), TPB, 0, g->st>>>(R.d, s0, op.l0);
            CKL("k_tj_apply1");
        } else {
            k_tj_r2part<<<dim3((unsigned)R.nchQ, ns), TPB, 0, g->st>>>(R.d, s0, op.l0, op.l1);
            CKL("k_tj_r2part");
            k_tj_kr2_dec<<<nblk(ns), TPB, 0, g->st>>>(R.d, s0, ns, (int)opg, opi, R.nchQ);
            CKL("k_tj_kr2_dec");
            k_tj_apply2<<<dim3(nblk(R.d.N >> 2), ns), TPB, 0, g->st>>>(R.d, s0, op.l0, op.l1);
            CKL("k_tj_apply2");
        }
        return HYQ_OK;
    }
    if (op.pz_on && op.pauli_first) { k_tj_pauli<<<nblk(ns), TPB, 0, g->st>>>(R.d, s0, ns, (int)opg, opi); CKL("k_tj_pauli"); }
    if (op.ch[0].on) RC(tj_chan(R, s0, ns, opg, opi, op.l0, 2, 2));
    if (op.two && op.ch[1].on) RC(tj_chan(R, s0, ns, opg, opi, op.l1, 3, 3));
    if (op.pz_on && !op.pauli_first) { k_tj_pauli<<<nblk(ns), TPB, 0, g->st>>>(R.d, s0, ns, (int)opg, opi); CKL("k_tj_pauli"); }
    return HYQ_OK;
}
// measurement basis change (mode 0) and flush of every pending product
int tj_finalize(TjRun &R, int s0, int ns) {
    hyq_gpu_ctx *g = R.g;
    const double rs2 = 0.70710678118654752440;
    if (g->tj.mode == 0) {
        const double H[8] = {rs2, 0, rs2, 0, rs2, 0, -rs2, 0}, HS[8] = {rs2, 0, 0, -rs2, rs2, 0, 0, rs2};
        for (int q = 0; q < g->tj.n; ++q)
            if (g->tj.rot[q]) { k_tj_fold<<<nblk(ns), TPB, 0, g->st>>>(R.d, s0, ns, q, m2_of(g->tj.rot[q] == 1 ? H : HS)); CKL("k_tj_fold"); }
    }
    for (int q = 0; q < g->tj.n; ++q) {
        k_tj_flushprep<<<nblk(ns), TPB, 0, g->st>>>(R.d, s0, ns, q);
        CKL("k_tj_flushprep");
        k_tj_apply1<<<dim3(nblk(R.d.N >> 1), ns), TPB, 0, g->st>>>(R.d, s0, q);
        CKL("k_tj_apply1");
    }
    return HYQ_OK;
}

}  // namespace

extern "C" {

int hyq_gpu_traj_chunk(hyq_gpu_ctx *g, uint64_t base, uint64_t cnt, uint64_t *okey, double *oexp) {
    RC(check_ctx(g));
    if (!g->tj.ready) return gfail(g, HYQ_E_ARG, "traj_chunk: not set up");
    if (cnt < 1 || cnt > 4096 || (g->tj.mode == 0 && !okey) || (g->tj.mode != 0 && g->tj.npairs > 0 && !oexp))
        return gfail(g, HYQ_E_ARG, "traj_chunk: bad arguments");
    DevGuard dg(g->dev);
    const int n = g->tj.n, mode = g->tj.mode, nplans = g->tj.nplans;
    const size_t npairs = g->tj.npairs;
    const uint64_t N = 1ull << n;
    TjRun R;
    R.g = g;
    R.nchA = cdiv(N, RED_CH);
    R.nchP = std::max<uint64_t>(1, cdiv(N >> 1, RED_CH));
    R.nchQ = std::max<uint64_t>(1, cdiv(N >> 2, RED_CH));
    // small per-chunk tables: trajectory ids, first-event positions, slot map, outcomes
    const size_t aux_b = al256(cnt * 8) + al256(cnt * 4) + al256(cnt * 4) + al256(cnt * 8);
    RC(grow(g, g->taux, aux_b, "trajectory chunk tables"));
    char *ab = static_cast<char *>(g->taux.p);
    unsigned long long *d_tl = reinterpret_cast<unsigned long long *>(ab);
    unsigned int *d_f = reinterpret_cast<unsigned int *>(ab + al256(cnt * 8));
    int *d_sm = reinterpret_cast<int *>(ab + al256(cnt * 8) + al256(cnt * 4));
    unsigned long long *d_out = reinterpret_cast<unsigned long long *>(ab + al256(cnt * 8) + 2 * al256(cnt * 4));
    std::vector<unsigned long long> tl(cnt);
    for (uint64_t j = 0; j < cnt; ++j) tl[j] = base + j;
    CK(cudaMemcpyAsync(d_tl, tl.data(), cnt * 8, cudaMemcpyHostToDevice, g->st), "traj ids H2D");
    k_tj_prescan<<<nblk(cnt), TPB, 0, g->st>>>(static_cast<const hyq_gpu_top *>(g->tops.p), static_cast<const long long *>(g->tpo.p),
                                               nplans, g->tj.seed, g->tj.req, g->tj.item, cnt, d_tl, d_f);
    CKL("k_tj_prescan");
    std::vector<unsigned int> f(cnt);
    RC(download(g, f.data(), d_f, cnt * 4, "first-event D2H"));
    std::vector<uint32_t> ord(cnt);
    for (uint64_t j = 0; j < cnt; ++j) ord[j] = (uint32_t)j;
    std::sort(ord.begin(), ord.end(), [&](uint32_t a, uint32_t b) {
        const uint64_t pa = (base + a) % (uint64_t)nplans, pb = (base + b) % (uint64_t)nplans;
        if (pa != pb) return pa < pb;
        if (f[a] != f[b]) return f[a] < f[b];
        return a < b;
    });
    // batch size B from the live free memory (or the test budget); slot B is the walker
    const size_t per = al256(N * 16) + al256((size_t)n * 64) + al256((size_t)n * 4) + al256(256) + al256(4) + al256(20) + al256(8) +
                       al256(R.nchA * 32 * 8) + (mode ? al256(npairs * R.nchA * 16) + al256(npairs * 8) : 0) + 11 * 256;
    uint64_t avail;
    if (g->limit) avail = g->limit > g->total - g->trj.cap + RESERVE ? g->limit - (g->total - g->trj.cap) - RESERVE : 0;
    else {
        size_t fr = 0, tot = 0;
        CK(cudaMemGetInfo(&fr, &tot), "cudaMemGetInfo");
        avail = (uint64_t)fr + g->trj.cap > RESERVE ? (uint64_t)fr + g->trj.cap - RESERVE : 0;
    }
    const uint64_t slots_fit = avail / per;
    if (slots_fit < 2)
        return gfail(g, HYQ_E_MEMORY, "HYQ_E_MEMORY: TRAJECTORIES at " + std::to_string(n) + " qubits needs " + mib(2 * per) +
                                          " (one trajectory + walker), " + mib(avail) + " available after the 128 MiB reserve");
    const int B = (int)std::min<uint64_t>(std::min<uint64_t>(HYQ_GPU_MAX_BATCH, cnt), slots_fit - 1);
    const size_t S = (size_t)B + 1;
    size_t o = 0;
    const size_t o_sv = o; o += al256(S * N * 16);
    const size_t o_pend = o; o += al256(S * n * 64);
    const size_t o_pid = o; o += al256(S * n * 4);
    const size_t o_F = o; o += al256(S * 256);
    const size_t o_flag = o; o += al256(S * 4);
    const size_t o_mono = o; o += al256(S * 20);
    const size_t o_t = o; o += al256(S * 8);
    const size_t o_part = o; o += al256(S * R.nchA * 32 * 8);
    const size_t o_ep = o; o += mode ? al256(S * npairs * R.nchA * 16) : 0;
    const size_t o_eo = o; o += mode ? al256(S * npairs * 8) : 0;
    RC(grow(g, g->trj, o, "trajectory batch"));
    char *tb = static_cast<char *>(g->trj.p);
    TjDev &d = R.d;
    d.sv = reinterpret_cast<double2 *>(tb + o_sv); d.pend = reinterpret_cast<double2 *>(tb + o_pend);
    d.pid = reinterpret_cast<int *>(tb + o_pid); d.F = reinterpret_cast<double2 *>(tb + o_F);
    d.flag = reinterpret_cast<int *>(tb + o_flag); d.mono = reinterpret_cast<int *>(tb + o_mono);
    d.t = reinterpret_cast<unsigned long long *>(tb + o_t); d.part = reinterpret_cast<double *>(tb + o_part);
    d.epart = mode ? reinterpret_cast<double *>(tb + o_ep) : nullptr; d.eout = mode ? reinterpret_cast<double *>(tb + o_eo) : nullptr;
    d.n = n; d.npairs = (int)npairs; d.N = N; d.nchmax = R.nchA;
    d.seed = g->tj.seed; d.req = g->tj.req; d.item = g->tj.item;
    d.ops = static_cast<const hyq_gpu_top *>(g->tops.p);
    d.kp = static_cast<const double2 *>(g->tkp.p);
    d.px = static_cast<const unsigned long long *>(g->tpx.p); d.pz = static_cast<const unsigned long long *>(g->tpz.p);
    R.B = B;
    CK(cudaMemsetAsync(d.flag, 0, S * 4, g->st), "flag reset");
    const int W = B;  // walker slot
    std::vector<int> sm(cnt);
    std::vector<unsigned long long> tsel(cnt), res(cnt);
    std::vector<double> ex;
    // measure slots (slotmap) for the trajectories listed in tsel[0..m): mode 0 outcomes, mode != 0 expectations
    auto measure_mode0 = [&](int s0, int ns, size_t m) -> int {
        k_tj_psum<<<dim3((unsigned)R.nchA, ns), TPB, 0, g->st>>>(d, s0);
        CKL("k_tj_psum");
        CK(cudaMemcpyAsync(d_sm, sm.data(), m * 4, cudaMemcpyHostToDevice, g->st), "slot map H2D");
        CK(cudaMemcpyAsync(d_tl, tsel.data(), m * 8, cudaMemcpyHostToDevice, g->st), "traj ids H2D");
        k_tj_draw<<<nblk(m), TPB, 0, g->st>>>(d, m, d_sm, d_tl, d_out, R.nchA);
        CKL("k_tj_draw");
        return download(g, res.data(), d_out, m * 8, "outcomes D2H");
    };
    auto measure_exp = [&](int s0, int ns) -> int {
        if (!npairs) return HYQ_OK;
        k_tj_epart<<<dim3((unsigned)R.nchA, ns, (unsigned)npairs), TPB, 0, g->st>>>(d, s0);
        CKL("k_tj_epart");
        k_tj_efin<<<nblk((uint64_t)ns * npairs), TPB, 0, g->st>>>(d, s0, ns, R.nchA);
        CKL("k_tj_efin");
        ex.resize((size_t)ns * npairs);
        return download(g, ex.data(), d.eout + (size_t)s0 * npairs, ex.size() * sizeof(double), "expectations D2H");
    };
    size_t pos = 0;
    while (pos < cnt) {
        const int p = (int)((base + ord[pos]) % (uint64_t)nplans);
        size_t end = pos;
        while (end < cnt && (int)((base + ord[end]) % (uint64_t)nplans) == p) ++end;
        const long long og0 = g->tj.off[p];
        const unsigned nops = (unsigned)(g->tj.off[p + 1] - og0);
        size_t e1 = pos;
        while (e1 < end && f[ord[e1]] < nops) ++e1;
        k_tj_init<<<nblk(N), TPB, 0, g->st>>>(d, W);
        CKL("k_tj_init");
        unsigned wpos = 0;
        for (size_t b0 = pos; b0 < e1; b0 += (size_t)B) {
            const int nb = (int)std::min<size_t>((size_t)B, e1 - b0);
            const unsigned ff = f[ord[b0]];
            for (; wpos < ff; ++wpos) RC(tj_gate(R, W, 1, og0 + wpos));
            k_tj_copy<<<dim3(nblk(N), nb), TPB, 0, g->st>>>(d, W, 0);
            CKL("k_tj_copy");
            for (int k = 0; k < nb; ++k) tsel[k] = base + ord[b0 + k];
            CK(cudaMemcpyAsync(d.t, tsel.data(), (size_t)nb * 8, cudaMemcpyHostToDevice, g->st), "slot ids H2D");
            for (unsigned i = ff; i < nops; ++i) RC(tj_op(R, 0, nb, og0 + i, (int)i));
            RC(tj_finalize(R, 0, nb));
            if (mode == 0) {
                for (int k = 0; k < nb; ++k) sm[k] = k;
                RC(measure_mode0(0, nb, (size_t)nb));
                for (int k = 0; k < nb; ++k) okey[ord[b0 + k]] = res[k];
            } else {
                RC(measure_exp(0, nb));
                for (int k = 0; k < nb; ++k)
                    for (size_t a = 0; a < npairs; ++a) oexp[(size_t)ord[b0 + k] * npairs + a] = ex[(size_t)k * npairs + a];
            }
        }
        if (e1 < end) {  // event-free trajectories share the walker's final state
            for (; wpos < nops; ++wpos) RC(tj_gate(R, W, 1, og0 + wpos));
            RC(tj_finalize(R, W, 1));
            const size_t m = end - e1;
            if (mode == 0) {
                for (size_t k = 0; k < m; ++k) { sm[k] = W; tsel[k] = base + ord[e1 + k]; }
                RC(measure_mode0(W, 1, m));
                for (size_t k = 0; k < m; ++k) okey[ord[e1 + k]] = res[k];
            } else {
                RC(measure_exp(W, 1));
                for (size_t k = 0; k < m; ++k)
                    for (size_t a = 0; a < npairs; ++a) oexp[(size_t)ord[e1 + k] * npairs + a] = ex[a];
            }
        }
        pos = end;
    }
    CK(cudaStreamSynchronize(g->st), "traj_chunk");
    return HYQ_OK;
}

}  // extern "C"
