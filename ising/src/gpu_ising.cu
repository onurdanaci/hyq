// CUDA backends of the sibling qising library (r024c; sm_86, QISING_ABI = 1).
//
//   CUDA_BSB / CUDA_DSB  simulated bifurcation (ballistic / discrete), FP32
//                        dynamics, FP64 energies (host). The linear field h is
//                        homogenized into one auxiliary spin per replica, so the
//                        CSR is never rebuilt; output spins are gauge-fixed by
//                        s_i = sgn(x_aux) sgn(x_i).
//   factored SB          (linear solver, factored_cuda_sb = 1) contracts
//                        U = W phi(X) per variable, runs cusparseSpMM Y = M U and
//                        subtracts the self term M_pp w_a^2 phi(x_pa) in the
//                        fused update, so it matches the explicit hollow J.
//   CUDA_PT              graph-colored parallel tempering: Welsh-Powell classes,
//                        keyed Philox-4x32-10 (seed, sweep, replica, vertex), cached
//                        local fields with a deterministic per-color pull update,
//                        beta-index (zero-copy) replica swaps every 10 sweeps.
//
// Every launch, copy and library call runs on one non-blocking stream (the
// caller's opts->cuda_stream or our own), never on the legacy stream 0; the
// caller's current device is saved and restored. A pre-flight VRAM guard
// (cudaMemGetInfo + cusparseSpMM_bufferSize, overflow-checked) returns
// QISING_E_MEMORY before any allocation. Hidden symbols only.
#include <cublas_v2.h>
#include <cuda_runtime.h>
#include <cusparse.h>

#include "qising/core.h"
#include "qising/solvers.h"
#include "qising_gpu_iface.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <new>
#include <vector>

namespace {

// ---- errors ------------------------------------------------------------------------
struct Err {
    char *buf;
    size_t len;
    int32_t set(int32_t code, const char *fmt, ...) {
        if (buf && len > 0) {
            va_list ap;
            va_start(ap, fmt);
            (void)std::vsnprintf(buf, len, fmt, ap);
            va_end(ap);
        }
        return code;
    }
};

#define QG_CUDA(call)                                                                                    \
    do {                                                                                                 \
        cudaError_t e_ = (call);                                                                         \
        if (e_ != cudaSuccess) {                                                                         \
            (void)cudaGetLastError();                                                                    \
            return er.set(e_ == cudaErrorMemoryAllocation ? QISING_E_MEMORY : QISING_E_BACKEND,          \
                          "qising: CUDA %s failed: %s", #call, cudaGetErrorString(e_));                  \
        }                                                                                                \
    } while (0)
#define QG_SPARSE(call)                                                                                  \
    do {                                                                                                 \
        cusparseStatus_t e_ = (call);                                                                    \
        if (e_ != CUSPARSE_STATUS_SUCCESS)                                                               \
            return er.set(e_ == CUSPARSE_STATUS_ALLOC_FAILED ? QISING_E_MEMORY : QISING_E_BACKEND,       \
                          "qising: cuSPARSE %s failed: %s", #call, cusparseGetErrorString(e_));          \
    } while (0)
#define QG_BLAS(call)                                                                                    \
    do {                                                                                                 \
        cublasStatus_t e_ = (call);                                                                      \
        if (e_ != CUBLAS_STATUS_SUCCESS)                                                                 \
            return er.set(e_ == CUBLAS_STATUS_ALLOC_FAILED ? QISING_E_MEMORY : QISING_E_BACKEND,         \
                          "qising: cuBLAS %s failed (status %d)", #call, (int)e_);                       \
    } while (0)
#define QG_TRY(expr)                    \
    do {                                \
        int32_t s_ = (expr);            \
        if (s_ != QISING_OK) return s_; \
    } while (0)

// ---- overflow-checked byte budget ---------------------------------------------------------
struct Budget {
    uint64_t total = 0;
    bool overflow = false;
    void add(uint64_t count, uint64_t elem) {
        if (overflow) return;
        if (elem != 0 && count > UINT64_MAX / elem) {
            overflow = true;
            return;
        }
        const uint64_t b = count * elem + 256;  // + allocation alignment slack
        if (b < count * elem || total > UINT64_MAX - b) {
            overflow = true;
            return;
        }
        total += b;
    }
};

constexpr uint64_t kReserve = 128ull << 20;  // headroom left to the driver / other users

int32_t vram_check(Err &er, const Budget &bud, uint64_t limit) {
    if (bud.overflow) return er.set(QISING_E_MEMORY, "qising: device memory size overflows");
    size_t fr = 0, tot = 0;
    QG_CUDA(cudaMemGetInfo(&fr, &tot));
    const uint64_t avail = (uint64_t)fr > kReserve ? (uint64_t)fr - kReserve : 0;
    const uint64_t cap = limit ? std::min<uint64_t>(avail, limit) : avail;
    if (bud.total > cap)
        return er.set(QISING_E_MEMORY,
                      "qising: CUDA job needs %llu bytes > budget %llu (free %llu - 128 MiB reserve, vram limit %llu)",
                      (unsigned long long)bud.total, (unsigned long long)cap, (unsigned long long)fr,
                      (unsigned long long)limit);
    return QISING_OK;
}

// ---- device / stream / library handles (RAII) -----------------------------------------------
struct Session {
    int prev_dev = -1;
    bool own_stream = false;
    cudaStream_t stream = nullptr;
    cusparseHandle_t sp = nullptr;
    cublasHandle_t bl = nullptr;
    std::vector<void *> blocks;
    ~Session() {
        if (stream) (void)cudaStreamSynchronize(stream);
        for (void *p : blocks) (void)cudaFree(p);
        if (bl) (void)cublasDestroy(bl);
        if (sp) (void)cusparseDestroy(sp);
        if (own_stream && stream) (void)cudaStreamDestroy(stream);
        (void)cudaGetLastError();
        if (prev_dev >= 0) (void)cudaSetDevice(prev_dev);
    }
    int32_t open(Err &er, void *caller_stream, bool libs) {
        int count = 0;
        cudaError_t e = cudaGetDeviceCount(&count);
        if (e != cudaSuccess || count == 0) {
            (void)cudaGetLastError();
            return er.set(QISING_E_UNSUPPORTED, "qising: no usable CUDA device (%s)",
                          e == cudaSuccess ? "device count 0" : cudaGetErrorString(e));
        }
        QG_CUDA(cudaGetDevice(&prev_dev));
        QG_CUDA(cudaSetDevice(prev_dev));  // run on the caller's current device; restored on exit
        if (caller_stream) {
            stream = (cudaStream_t)caller_stream;
        } else {
            QG_CUDA(cudaStreamCreateWithFlags(&stream, cudaStreamNonBlocking));
            own_stream = true;
        }
        if (libs) {
            QG_SPARSE(cusparseCreate(&sp));
            QG_SPARSE(cusparseSetStream(sp, stream));
            QG_BLAS(cublasCreate(&bl));
            QG_BLAS(cublasSetStream(bl, stream));
            QG_BLAS(cublasSetPointerMode(bl, CUBLAS_POINTER_MODE_HOST));
        }
        return QISING_OK;
    }
    template <class T>
    int32_t alloc(Err &er, T **p, uint64_t count) {
        *p = nullptr;
        if (count == 0) count = 1;
        void *q = nullptr;
        QG_CUDA(cudaMalloc(&q, (size_t)(count * sizeof(T))));
        blocks.push_back(q);
        *p = (T *)q;
        return QISING_OK;
    }
    template <class T>
    int32_t upload(Err &er, T **p, const T *host, uint64_t count) {
        QG_TRY(alloc(er, p, count));
        if (count) QG_CUDA(cudaMemcpyAsync(*p, host, (size_t)(count * sizeof(T)), cudaMemcpyHostToDevice, stream));
        return QISING_OK;
    }
};

// ---- Philox-4x32-10 -------------------------------------------------------------------------
__host__ __device__ inline void philox(uint32_t c[4], uint32_t k0, uint32_t k1) {
    for (int r = 0; r < 10; ++r) {
        const uint64_t p0 = (uint64_t)0xD2511F53u * c[0], p1 = (uint64_t)0xCD9E8D57u * c[2];
        const uint32_t n0 = (uint32_t)(p1 >> 32) ^ c[1] ^ k0, n2 = (uint32_t)(p0 >> 32) ^ c[3] ^ k1;
        c[1] = (uint32_t)p1;
        c[3] = (uint32_t)p0;
        c[0] = n0;
        c[2] = n2;
        k0 += 0x9E3779B9u;
        k1 += 0xBB67AE85u;
    }
}
// uniform [0, 1) with 53 bits from the keyed counter (a, b, c, tag)
__host__ __device__ inline double philox_u01(uint64_t seed, uint32_t a, uint32_t b, uint32_t c, uint32_t tag) {
    uint32_t ctr[4] = {a, b, c, tag};
    philox(ctr, (uint32_t)seed, (uint32_t)(seed >> 32));
    return ((double)(ctr[0] >> 5) * 67108864.0 + (double)(ctr[1] >> 6)) * (1.0 / 9007199254740992.0);
}
constexpr uint32_t TAG_SB_X = 0x53425831u, TAG_SB_Y = 0x53425932u, TAG_PT_FLIP = 0x50544631u,
                   TAG_PT_SWAP = 0x50545332u, TAG_PT_INIT = 0x50544933u;

inline uint64_t mix64h(uint64_t z) {
    z += 0x9e3779b97f4a7c15ULL;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

// ---- host model (normalized by a power of two; exact) ---------------------------------------
struct HostModel {        // explicit spin model, symmetric full CSR
    int32_t n = 0;
    std::vector<int32_t> rp, ci;
    std::vector<double> v, h;
};
struct HostFactored {     // J_{pa,qb} = M_pq w_a w_b (hollow), h_{pa}
    int32_t n = 0, B = 0;
    std::vector<int32_t> rp, ci;
    std::vector<double> v, diag, w, h;
};

int exp2_of(double m) {
    int e = 0;
    if (m > 0.0) (void)std::frexp(m, &e);
    return e;
}

// Exponent window of the CPU samplers (samplers_cpu.cpp scale_exp): shift
// only when max |coef| = f 2^e leaves e in [-960, 960], so FP64 dynamics keep
// every coefficient of a multi-scale model (Carbon r024c RA-C5).
int window_exp(double m) {
    int e = 0;
    if (m > 0.0 && std::isfinite(m)) (void)std::frexp(m, &e);
    return e > 960 ? e - 960 : (e < -960 ? e + 960 : 0);
}

// window = false: normalize max |coef| into [0.5, 1) (FP32 SB dynamics).
// window = true: the FP64 window above (CUDA_PT, host polish). *shift = the
// power of two removed (model = 2^shift * H).
int32_t load_model(Err &er, const qisingi_model_view *m, HostModel &H, bool window = false, int *shift = nullptr) {
    if (!m || m->n < 0) return er.set(QISING_E_ARG, "qising: bad model view");
    const int64_t nnz = m->n ? m->row_ptr[m->n] : 0;
    if (nnz > INT32_MAX) return er.set(QISING_E_UNSUPPORTED, "qising: CUDA backends need < 2^31 couplers");
    H.n = m->n;
    H.rp.resize((size_t)m->n + 1);
    for (int32_t i = 0; i <= m->n; ++i) H.rp[(size_t)i] = m->n ? (int32_t)m->row_ptr[i] : 0;
    H.ci.assign(m->col_ind, m->col_ind + nnz);
    H.v.assign(m->values, m->values + nnz);
    H.h.assign(m->h, m->h + m->n);
    double mx = 0.0;
    for (double x : H.v) mx = std::max(mx, std::fabs(x));
    for (double x : H.h) mx = std::max(mx, std::fabs(x));
    const int e = window ? window_exp(mx) : exp2_of(mx);
    if (shift) *shift = e;
    for (double &x : H.v) x = std::ldexp(x, -e);
    for (double &x : H.h) x = std::ldexp(x, -e);
    return QISING_OK;
}

int32_t load_factored(Err &er, const qisingi_factored_view *f, HostFactored &H) {
    if (!f || f->n < 1 || f->bits_per_var < 1 || !f->row_ptr || !f->w || !f->h)
        return er.set(QISING_E_ARG, "qising: bad factored view");
    const int64_t nnz = f->row_ptr[f->n];
    if (nnz > INT32_MAX || (int64_t)f->n * f->bits_per_var > INT32_MAX - 1)
        return er.set(QISING_E_UNSUPPORTED, "qising: factored model too large for 32-bit indices");
    H.n = f->n;
    H.B = f->bits_per_var;
    H.rp.resize((size_t)f->n + 1);
    for (int32_t i = 0; i <= f->n; ++i) H.rp[(size_t)i] = (int32_t)f->row_ptr[i];
    H.ci.assign(f->col_ind, f->col_ind + nnz);
    H.v.assign(f->values, f->values + nnz);
    H.w.assign(f->w, f->w + f->bits_per_var);
    H.h.assign(f->h, f->h + (size_t)f->n * (size_t)f->bits_per_var);
    H.diag.assign((size_t)f->n, 0.0);
    for (int32_t p = 0; p < f->n; ++p)
        for (int32_t k = H.rp[(size_t)p]; k < H.rp[(size_t)p + 1]; ++k)
            if (H.ci[(size_t)k] == p) H.diag[(size_t)p] += H.v[(size_t)k];
    // One power of two for M (couplers scale as M w w) and the field h, taken
    // from the HOLLOW couplers exactly as load_model sees the explicit J
    // (Carbon r024c RA-C4): off-diagonal M_pq w_a w_b, and M_pp w_a w_b with
    // a != b. The self-terms M_pp w_a^2 are cancelled by Diag in the kernel;
    // when no hollow coupler exists they are dropped (J = 0 exactly), and
    // otherwise they are kept within 2^100 of the scale so FP32 never
    // overflows while cancelling them.
    double w1 = 0.0, w2 = 0.0, mo = 0.0, md = 0.0, mh = 0.0;  // two largest |w|
    for (double x : H.w) {
        const double a = std::fabs(x);
        if (a > w1) w2 = w1, w1 = a;
        else if (a > w2) w2 = a;
    }
    for (int32_t p = 0; p < H.n; ++p)
        for (int32_t k = H.rp[(size_t)p]; k < H.rp[(size_t)p + 1]; ++k)
            if (H.ci[(size_t)k] != p) mo = std::max(mo, std::fabs(H.v[(size_t)k]));
    for (double x : H.diag) md = std::max(md, std::fabs(x));
    for (double x : H.h) mh = std::max(mh, std::fabs(x));
    const double mj = std::max(mo * w1 * w1, md * w1 * w2);  // hollow max |J|
    if (mj == 0.0) {
        std::fill(H.v.begin(), H.v.end(), 0.0);
        std::fill(H.diag.begin(), H.diag.end(), 0.0);
    }
    const double mself = mj == 0.0 ? 0.0 : md * w1 * w1;
    const int e = exp2_of(std::max(std::max(mj, mh), std::ldexp(mself, -100)));
    for (double &x : H.v) x = std::ldexp(x, -e);
    for (double &x : H.diag) x = std::ldexp(x, -e);
    for (double &x : H.h) x = std::ldexp(x, -e);
    return QISING_OK;
}

// ---- host operator-norm estimate of J_hom (12 power steps, FP64) ------------------------------
// J_hom = [[J, h], [h^T, 0]] acting on (v_spins, v_aux).
template <class Apply>
double spectral_c0(int64_t N, uint64_t seed, Apply apply) {
    std::vector<double> v((size_t)N + 1), w((size_t)N + 1);
    for (int64_t i = 0; i <= N; ++i) v[(size_t)i] = (double)(mix64h(seed ^ mix64h((uint64_t)i + 77)) >> 11) * 0x1.0p-53 * 2.0 - 1.0;
    auto nrm = [](const std::vector<double> &x) {
        double s = 0.0;
        for (double a : x) s += a * a;
        return std::sqrt(s);
    };
    double nv = nrm(v);
    if (!(nv > 0.0)) return 0.0;
    for (double &a : v) a /= nv;
    double sigma = 0.0;
    for (int it = 0; it < 12; ++it) {
        apply(v.data(), w.data());
        const double nw = nrm(w);
        if (!(nw > 0.0)) return 0.0;  // ||J_hom v|| == 0: no couplings at all
        sigma = nw;                   // ||J_hom v|| / ||v|| with ||v|| == 1
        for (int64_t i = 0; i <= N; ++i) v[(size_t)i] = w[(size_t)i] / nw;
    }
    apply(v.data(), w.data());
    sigma = nrm(w);  // ||J_hom v^(12)||_2 / ||v^(12)||_2, never the Rayleigh quotient
    if (!(sigma > 0.0)) return 0.0;
    return 0.5 / std::max(sigma, 1e-12);
}

double c0_explicit(const HostModel &H, uint64_t seed) {
    const int32_t N = H.n;
    return spectral_c0(N, seed, [&](const double *x, double *y) {
        double aux = 0.0;
        for (int32_t i = 0; i < N; ++i) {
            double s = H.h[(size_t)i] * x[N];
            for (int32_t k = H.rp[(size_t)i]; k < H.rp[(size_t)i + 1]; ++k) s += H.v[(size_t)k] * x[H.ci[(size_t)k]];
            y[i] = s;
            aux += H.h[(size_t)i] * x[i];
        }
        y[N] = aux;
    });
}

double c0_factored(const HostFactored &H, uint64_t seed) {
    const int32_t n = H.n, B = H.B;
    const int64_t N = (int64_t)n * B;
    std::vector<double> U((size_t)n), Y((size_t)n);
    return spectral_c0(N, seed, [&](const double *x, double *y) {
        for (int32_t p = 0; p < n; ++p) {
            double s = 0.0;
            for (int32_t a = 0; a < B; ++a) s += H.w[(size_t)a] * x[(size_t)p * B + a];
            U[(size_t)p] = s;
        }
        for (int32_t p = 0; p < n; ++p) {
            double s = 0.0;
            for (int32_t k = H.rp[(size_t)p]; k < H.rp[(size_t)p + 1]; ++k) s += H.v[(size_t)k] * U[(size_t)H.ci[(size_t)k]];
            Y[(size_t)p] = s;
        }
        double aux = 0.0;
        for (int32_t p = 0; p < n; ++p)
            for (int32_t a = 0; a < B; ++a) {
                const size_t i = (size_t)p * B + a;
                const double wa = H.w[(size_t)a];
                y[i] = wa * Y[(size_t)p] - H.diag[(size_t)p] * wa * wa * x[i] + H.h[i] * x[N];
                aux += H.h[i] * x[i];
            }
        y[N] = aux;
    });
}

// ---- SB kernels -----------------------------------------------------------------------------
template <class T>
__device__ inline T phi_of(T x, int dsb) {
    return dsb ? (x >= T(0) ? T(1) : T(-1)) : x;
}

template <class T>
__global__ void sb_init(T *X, T *Y, T *Phi, int64_t N, int64_t R, uint64_t seed, int dsb) {
    const int64_t t = (int64_t)blockIdx.x * blockDim.x + threadIdx.x;
    if (t >= (N + 1) * R) return;
    const int64_t r = t / (N + 1), i = t % (N + 1);  // i == N: auxiliary spin
    const T x = (T)(0.2 * (philox_u01(seed, (uint32_t)i, (uint32_t)r, (uint32_t)(i >> 32), TAG_SB_X) - 0.5));
    const T y = (T)(0.2 * (philox_u01(seed, (uint32_t)i, (uint32_t)r, (uint32_t)(i >> 32), TAG_SB_Y) - 0.5));
    const int64_t j = i < N ? r * N + i : N * R + r;  // spins column-major, aux block after
    X[j] = x;
    Y[j] = y;
    Phi[j] = phi_of(x, dsb);
}

template <class T>
__device__ inline void sb_move(T &x, T &y, T force, T c0, T dt, T a0, T at) {
    y += dt * (-(a0 - at) * x + c0 * force);
    x += dt * a0 * y;
    if (x > T(1)) {
        x = T(1);
        y = T(0);
    } else if (x < T(-1)) {
        x = T(-1);
        y = T(0);
    }
}

// explicit: force_i = -(sum_j J_ij phi_j + h_i phi_aux) (minimization)
template <class T>
__global__ void sb_update_explicit(T *X, T *Y, T *Phi, const T *JPhi, const T *H, const T *PhiAuxOld, int64_t N, int64_t R,
                                   T c0, T dt, T a0, T at, int dsb) {
    const int64_t t = (int64_t)blockIdx.x * blockDim.x + threadIdx.x;
    if (t >= N * R) return;
    const int64_t r = t / N, i = t % N;
    T x = X[t], y = Y[t];
    const T force = -(JPhi[t] + H[i] * PhiAuxOld[r]);
    sb_move(x, y, force, c0, dt, a0, at);
    X[t] = x;
    Y[t] = y;
    Phi[t] = phi_of(x, dsb);
}

// factored: thread per (p, r): force_pa = -(w_a (M U)_p - M_pp w_a^2 phi_pa + h_pa phi_aux);
// writes the next U_p = sum_a w_a phi_pa.
template <class T>
__global__ void sb_update_factored(T *X, T *Y, T *Phi, T *U, const T *MU, const T *H, const T *W, const T *Diag,
                                   const T *PhiAuxOld, int64_t n, int64_t B, int64_t R, T c0, T dt, T a0, T at, int dsb) {
    const int64_t t = (int64_t)blockIdx.x * blockDim.x + threadIdx.x;
    if (t >= n * R) return;
    const int64_t r = t / n, p = t % n, N = n * B;
    const T mu = MU[t], d = Diag[p], pa = PhiAuxOld[r];
    T u = T(0);
    for (int64_t a = 0; a < B; ++a) {
        const int64_t j = r * N + p * B + a;
        const T wa = W[a];
        T x = X[j], y = Y[j];
        const T force = -(wa * mu - d * wa * wa * Phi[j] + H[p * B + a] * pa);
        sb_move(x, y, force, c0, dt, a0, at);
        X[j] = x;
        Y[j] = y;
        const T ph = phi_of(x, dsb);
        Phi[j] = ph;
        u += wa * ph;
    }
    U[t] = u;
}

template <class T>
__global__ void sb_contract_U(const T *Phi, const T *W, T *U, int64_t n, int64_t B, int64_t R) {
    const int64_t t = (int64_t)blockIdx.x * blockDim.x + threadIdx.x;
    if (t >= n * R) return;
    const int64_t r = t / n, p = t % n, N = n * B;
    T u = T(0);
    for (int64_t a = 0; a < B; ++a) u += W[a] * Phi[r * N + p * B + a];
    U[t] = u;
}

// auxiliary spin: force_aux = -sum_i h_i phi_i (G computed from the old Phi)
template <class T>
__global__ void sb_update_aux(T *Xa, T *Ya, T *PhiAuxNew, const T *G, int64_t R, T c0, T dt, T a0, T at, int dsb) {
    const int64_t r = (int64_t)blockIdx.x * blockDim.x + threadIdx.x;
    if (r >= R) return;
    T x = Xa[r], y = Ya[r];
    sb_move(x, y, -G[r], c0, dt, a0, at);
    Xa[r] = x;
    Ya[r] = y;
    PhiAuxNew[r] = phi_of(x, dsb);
}

template <class T>
struct CudaType;
template <>
struct CudaType<float> {
    static constexpr cudaDataType_t v = CUDA_R_32F;
};
template <>
struct CudaType<double> {
    static constexpr cudaDataType_t v = CUDA_R_64F;
};

inline cublasStatus_t gemv_t(cublasHandle_t h, int m, int n, const float *A, const float *x, float *y) {
    const float one = 1.0f, zero = 0.0f;
    return cublasSgemv(h, CUBLAS_OP_T, m, n, &one, A, m, x, 1, &zero, y, 1);
}
inline cublasStatus_t gemv_t(cublasHandle_t h, int m, int n, const double *A, const double *x, double *y) {
    const double one = 1.0, zero = 0.0;
    return cublasDgemv(h, CUBLAS_OP_T, m, n, &one, A, m, x, 1, &zero, y, 1);
}

struct SpmmGuard {
    cusparseSpMatDescr_t A = nullptr;
    cusparseDnMatDescr_t Bm = nullptr, Cm = nullptr;
    ~SpmmGuard() {
        if (A) (void)cusparseDestroySpMat(A);
        if (Bm) (void)cusparseDestroyDnMat(Bm);
        if (Cm) (void)cusparseDestroyDnMat(Cm);
    }
};

constexpr cusparseSpMMAlg_t kSpmmAlg = CUSPARSE_SPMM_CSR_ALG1;  // bitwise deterministic

struct SBRun {
    int dsb = 1;
    int64_t R = 1;
    int32_t steps = 1000;
    uint64_t seed = 0;
    void *stream = nullptr;
    uint64_t vram_limit = 0;
};

inline unsigned grid_of(int64_t work) { return (unsigned)((work + 255) / 256); }

// Runs SB; x_out (optional) receives the final positions (N spins per replica,
// column-major, then R aux values); spins_out (optional) receives gauge-fixed
// spins row-major (R x N).
template <class T>
int32_t run_sb(Err &er, const HostModel *E, const HostFactored *F, const SBRun &cfg, double *x_out, int8_t *spins_out) {
    const bool fact = F != nullptr;
    const int64_t n = fact ? F->n : E->n, B = fact ? F->B : 1, N = fact ? n * B : n, R = cfg.R;
    const int64_t nnz = fact ? (int64_t)F->ci.size() : (int64_t)E->ci.size();
    if (N < 1 || R < 1) return er.set(QISING_E_ARG, "qising: empty SB problem");
    if ((N + 1) * R > (int64_t)INT32_MAX) return er.set(QISING_E_UNSUPPORTED, "qising: SB state exceeds 2^31 entries");
    const double c0d = fact ? c0_factored(*F, cfg.seed) : c0_explicit(*E, cfg.seed);
    // Host staging buffers of async copies outlive the Session, whose
    // destructor synchronizes the stream (Carbon r024c RA-C6): declared first.
    const std::vector<double> &vv0 = fact ? F->v : E->v, &hh0 = fact ? F->h : E->h;
    std::vector<T> tv(vv0.begin(), vv0.end()), th(hh0.begin(), hh0.end()), tw, td, hx;
    if (fact) {
        tw.assign(F->w.begin(), F->w.end());
        td.assign(F->diag.begin(), F->diag.end());
    }
    Session S;
    QG_TRY(S.open(er, cfg.stream, true));
    // ---- pre-flight budget (before any allocation)
    const int64_t m = fact ? n : N;  // rows of the sparse operator
    Budget bud;
    bud.add((uint64_t)m + 1, 4);
    bud.add((uint64_t)nnz, 4);
    bud.add((uint64_t)nnz, sizeof(T));
    bud.add((uint64_t)N, sizeof(T));                // h
    bud.add((uint64_t)(N + 1) * (uint64_t)R, 3 * sizeof(T));  // X, Y, Phi (+ aux)
    bud.add((uint64_t)m * (uint64_t)R, sizeof(T));  // SpMM output
    bud.add((uint64_t)R, 3 * sizeof(T));            // G, Phi_aux double buffer
    if (fact) {
        bud.add((uint64_t)n * (uint64_t)R, sizeof(T));  // U
        bud.add((uint64_t)B + (uint64_t)n, sizeof(T));  // w, diag
    }
    size_t spbuf = 0;
    SpmmGuard g;
    const cudaDataType_t ty = CudaType<T>::v;
    const T one = T(1), zero = T(0);
    {   // cusparseSpMM_bufferSize on descriptors whose data pointers are not yet allocated
        QG_SPARSE(cusparseCreateCsr(&g.A, m, m, nnz, nullptr, nullptr, nullptr, CUSPARSE_INDEX_32I, CUSPARSE_INDEX_32I,
                                    CUSPARSE_INDEX_BASE_ZERO, ty));
        QG_SPARSE(cusparseCreateDnMat(&g.Bm, m, R, m, nullptr, ty, CUSPARSE_ORDER_COL));
        QG_SPARSE(cusparseCreateDnMat(&g.Cm, m, R, m, nullptr, ty, CUSPARSE_ORDER_COL));
        QG_SPARSE(cusparseSpMM_bufferSize(S.sp, CUSPARSE_OPERATION_NON_TRANSPOSE, CUSPARSE_OPERATION_NON_TRANSPOSE, &one, g.A,
                                          g.Bm, &zero, g.Cm, ty, kSpmmAlg, &spbuf));
        bud.add((uint64_t)spbuf, 1);
    }
    QG_TRY(vram_check(er, bud, cfg.vram_limit));
    // ---- upload (operator values cast to T after the exact power-of-two normalization)
    const std::vector<int32_t> &rp = fact ? F->rp : E->rp, &ci = fact ? F->ci : E->ci;
    int32_t *drp = nullptr, *dci = nullptr;
    T *dv = nullptr, *dh = nullptr, *dX = nullptr, *dY = nullptr, *dP = nullptr, *dOut = nullptr, *dG = nullptr, *dPa2 = nullptr;
    T *dU = nullptr, *dW = nullptr, *dD = nullptr;
    QG_TRY(S.upload(er, &drp, rp.data(), (uint64_t)m + 1));
    QG_TRY(S.upload(er, &dci, ci.data(), (uint64_t)nnz));
    QG_TRY(S.upload(er, &dv, tv.data(), (uint64_t)nnz));
    QG_TRY(S.upload(er, &dh, th.data(), (uint64_t)N));
    QG_TRY(S.alloc(er, &dX, (uint64_t)(N + 1) * R));
    QG_TRY(S.alloc(er, &dY, (uint64_t)(N + 1) * R));
    QG_TRY(S.alloc(er, &dP, (uint64_t)(N + 1) * R));
    QG_TRY(S.alloc(er, &dOut, (uint64_t)m * R));
    QG_TRY(S.alloc(er, &dG, (uint64_t)R));
    QG_TRY(S.alloc(er, &dPa2, (uint64_t)R));
    if (fact) {
        QG_TRY(S.alloc(er, &dU, (uint64_t)n * R));
        QG_TRY(S.upload(er, &dW, tw.data(), (uint64_t)B));
        QG_TRY(S.upload(er, &dD, td.data(), (uint64_t)n));
    }
    void *dbuf = nullptr;
    if (spbuf) {
        QG_TRY(S.alloc(er, (char **)&dbuf, (uint64_t)spbuf));
    }
    QG_SPARSE(cusparseCsrSetPointers(g.A, drp, dci, dv));
    QG_SPARSE(cusparseDnMatSetValues(g.Bm, fact ? (void *)dU : (void *)dP));
    QG_SPARSE(cusparseDnMatSetValues(g.Cm, dOut));
    T *dXa = dX + N * R, *dYa = dY + N * R, *dPa = dP + N * R;
    sb_init<T><<<grid_of((N + 1) * R), 256, 0, S.stream>>>(dX, dY, dP, N, R, cfg.seed, cfg.dsb);
    QG_CUDA(cudaGetLastError());
    if (fact) {
        sb_contract_U<T><<<grid_of(n * R), 256, 0, S.stream>>>(dP, dW, dU, n, B, R);
        QG_CUDA(cudaGetLastError());
    }
    const T c0 = (T)c0d, dt = (T)0.5, a0 = (T)1;
    T *pa_old = dPa, *pa_new = dPa2;
    for (int32_t t = 0; t < cfg.steps; ++t) {
        const T at = (T)((double)t / (double)cfg.steps);
        QG_BLAS(gemv_t(S.bl, (int)N, (int)R, dP, dh, dG));  // G_r = sum_i h_i phi_ir (old phi)
        QG_SPARSE(cusparseSpMM(S.sp, CUSPARSE_OPERATION_NON_TRANSPOSE, CUSPARSE_OPERATION_NON_TRANSPOSE, &one, g.A, g.Bm,
                               &zero, g.Cm, ty, kSpmmAlg, dbuf));
        if (fact)
            sb_update_factored<T><<<grid_of(n * R), 256, 0, S.stream>>>(dX, dY, dP, dU, dOut, dh, dW, dD, pa_old, n, B, R, c0,
                                                                        dt, a0, at, cfg.dsb);
        else
            sb_update_explicit<T><<<grid_of(N * R), 256, 0, S.stream>>>(dX, dY, dP, dOut, dh, pa_old, N, R, c0, dt, a0, at,
                                                                        cfg.dsb);
        QG_CUDA(cudaGetLastError());
        sb_update_aux<T><<<grid_of(R), 256, 0, S.stream>>>(dXa, dYa, pa_new, dG, R, c0, dt, a0, at, cfg.dsb);
        QG_CUDA(cudaGetLastError());
        std::swap(pa_old, pa_new);
    }
    hx.resize((size_t)((N + 1) * R));
    QG_CUDA(cudaMemcpyAsync(hx.data(), dX, hx.size() * sizeof(T), cudaMemcpyDeviceToHost, S.stream));
    QG_CUDA(cudaStreamSynchronize(S.stream));
    if (x_out)
        for (size_t k = 0; k < hx.size(); ++k) x_out[k] = (double)hx[k];
    if (spins_out)
        for (int64_t r = 0; r < R; ++r) {
            const int8_t g0 = hx[(size_t)(N * R + r)] >= T(0) ? 1 : -1;
            for (int64_t i = 0; i < N; ++i)
                spins_out[r * N + i] = (int8_t)(g0 * (hx[(size_t)(r * N + i)] >= T(0) ? 1 : -1));
        }
    return QISING_OK;
}

// ---- host 1-flip polish (OPTIMIZE only), exact fields re-verified --------------------------------
void polish(const HostModel &H, int8_t *s) {
    const int32_t n = H.n;
    std::vector<double> F((size_t)n);
    auto fields = [&]() {
        for (int32_t i = 0; i < n; ++i) {
            double f = H.h[(size_t)i], c = 0.0;  // compensated (Kahan)
            for (int32_t k = H.rp[(size_t)i]; k < H.rp[(size_t)i + 1]; ++k) {
                const double y = H.v[(size_t)k] * s[H.ci[(size_t)k]] - c, t = f + y;
                c = (t - f) - y;
                f = t;
            }
            F[(size_t)i] = f;
        }
    };
    for (int pass = 0; pass < 64; ++pass) {
        fields();
        bool moved = false;
        for (int32_t i = 0; i < n; ++i)
            if (s[i] * F[(size_t)i] > 0.0) {  // dE = -2 s_i F_i < 0
                const double ds = -2.0 * s[i];
                s[i] = (int8_t)-s[i];
                for (int32_t k = H.rp[(size_t)i]; k < H.rp[(size_t)i + 1]; ++k) F[(size_t)H.ci[(size_t)k]] += H.v[(size_t)k] * ds;
                moved = true;
            }
        if (!moved) return;
    }
}

// factored form of the same descent: F_pa = h_pa + w_a (M W s)_p - M_pp w_a^2 s_pa
void polish_factored(const HostFactored &H, int8_t *s) {
    const int32_t n = H.n, B = H.B;
    std::vector<double> u((size_t)n), mu((size_t)n);
    auto refresh = [&]() {
        for (int32_t p = 0; p < n; ++p) {
            double t = 0.0;
            for (int32_t a = 0; a < B; ++a) t += H.w[(size_t)a] * s[(size_t)p * B + a];
            u[(size_t)p] = t;
        }
        for (int32_t p = 0; p < n; ++p) {
            double t = 0.0, c = 0.0;  // compensated
            for (int32_t k = H.rp[(size_t)p]; k < H.rp[(size_t)p + 1]; ++k) {
                const double y = H.v[(size_t)k] * u[(size_t)H.ci[(size_t)k]] - c, z = t + y;
                c = (z - t) - y;
                t = z;
            }
            mu[(size_t)p] = t;
        }
    };
    for (int pass = 0; pass < 64; ++pass) {
        refresh();
        bool moved = false;
        for (int32_t p = 0; p < n; ++p)
            for (int32_t a = 0; a < B; ++a) {
                const size_t i = (size_t)p * B + a;
                const double wa = H.w[(size_t)a];
                const double F = H.h[i] + wa * mu[(size_t)p] - H.diag[(size_t)p] * wa * wa * s[i];
                if (s[i] * F > 0.0) {  // dE = -2 s F < 0: flip, then update (M u) along column p
                    const double du = -2.0 * wa * s[i];
                    s[i] = (int8_t)-s[i];
                    u[(size_t)p] += du;
                    for (int32_t k = H.rp[(size_t)p]; k < H.rp[(size_t)p + 1]; ++k)
                        mu[(size_t)H.ci[(size_t)k]] += H.v[(size_t)k] * du;  // M symmetric: column p = row p
                    moved = true;
                }
            }
        if (!moved) return;
    }
}

// ---- CUDA_PT ------------------------------------------------------------------------------------
__global__ void pt_init(int8_t *s, int64_t n, int64_t M, uint64_t seed) {
    const int64_t t = (int64_t)blockIdx.x * blockDim.x + threadIdx.x;
    if (t >= n * M) return;
    const int64_t m = t / n, i = t % n;
    s[t] = philox_u01(seed, (uint32_t)i, (uint32_t)m, (uint32_t)(i >> 32), TAG_PT_INIT) < 0.5 ? (int8_t)-1 : (int8_t)1;
}

// exact local fields F = h + J s (fixed CSR order)
__global__ void pt_fields(const int8_t *s, double *F, const int32_t *rp, const int32_t *ci, const double *v, const double *h,
                          int64_t n, int64_t M) {
    const int64_t t = (int64_t)blockIdx.x * blockDim.x + threadIdx.x;
    if (t >= n * M) return;
    const int64_t m = t / n, i = t % n;
    const int8_t *sm = s + m * n;
    double f = h[i];
    for (int32_t k = rp[i]; k < rp[i + 1]; ++k) f += v[k] * sm[ci[k]];
    F[t] = f;
}

// Heat-bath (Glauber) on one color class: dE = -2 s_i F_i, flip with
// probability 1 / (1 + exp(beta dE)). A color class is an independent set,
// so this is an exact Gibbs update. Unlike Metropolis it stays aperiodic when
// beta dE underflows to 0 (flip probability 1/2: the uniform limit, Carbon
// r024c RA-C1) and gives 0 when beta dE = +Inf; never NaN.
__global__ void pt_sweep_color(int8_t *s, const double *F, uint8_t *flag, const int32_t *verts, int64_t nv, int64_t n,
                               int64_t M, const int32_t *tinv, const double *bm, const int32_t *be, uint64_t seed,
                               uint32_t sweep, unsigned long long *acc) {
    const int64_t t = (int64_t)blockIdx.x * blockDim.x + threadIdx.x;
    if (t >= nv * M) return;
    const int64_t m = t / nv, i = verts[t % nv], j = m * n + i;
    const double dE = -2.0 * s[j] * F[j];
    const int32_t r = tinv[m];
    const double x = ldexp(bm[r] * dE, be[r]);  // beta dE in [-Inf, +Inf], exact pair product
    const bool ok = philox_u01(seed, sweep, (uint32_t)m, (uint32_t)i, TAG_PT_FLIP) < 1.0 / (1.0 + exp(x));
    flag[j] = ok ? 1 : 0;
    if (ok) {
        s[j] = (int8_t)-s[j];
        atomicAdd(acc, 1ull);  // integer count: order-independent
    }
}

// deterministic pull: F_j += sum over neighbors k in this color that flipped of 2 J_jk s_k
__global__ void pt_pull(double *F, const int8_t *s, const uint8_t *flag, const int32_t *prp, const int32_t *pci,
                        const double *pv, int64_t n, int64_t M) {
    const int64_t t = (int64_t)blockIdx.x * blockDim.x + threadIdx.x;
    if (t >= n * M) return;
    const int64_t m = t / n, jv = t % n;
    const int32_t a = prp[jv], b = prp[jv + 1];
    if (a == b) return;
    const int8_t *sm = s + m * n;
    const uint8_t *fm = flag + m * n;
    double d = 0.0;
    for (int32_t k = a; k < b; ++k)
        if (fm[pci[k]]) d += 2.0 * pv[k] * sm[pci[k]];
    F[t] += d;
}

// E_m = 1/2 sum_i s_i (F_i + h_i), one block per replica, fixed-order tree
__global__ void pt_energy(const int8_t *s, const double *F, const double *h, double *E, int64_t n) {
    __shared__ double red[256];
    const int64_t m = blockIdx.x;
    double acc = 0.0;
    for (int64_t i = threadIdx.x; i < n; i += blockDim.x) acc += 0.5 * s[m * n + i] * (F[m * n + i] + h[i]);
    red[threadIdx.x] = acc;
    __syncthreads();
    for (int w = blockDim.x / 2; w > 0; w >>= 1) {
        if ((int)threadIdx.x < w) red[threadIdx.x] += red[threadIdx.x + w];
        __syncthreads();
    }
    if (threadIdx.x == 0) E[m] = red[0];
}

// one thread per chain: even/odd neighbour swaps of beta indices (spins never move)
__global__ void pt_swap(int32_t *tmap, int32_t *tinv, const double *E, const double *dm, const int32_t *de, int64_t C, int64_t Rt,
                        uint64_t seed, uint32_t round, unsigned long long *acc) {
    const int64_t c = (int64_t)blockIdx.x * blockDim.x + threadIdx.x;
    if (c >= C) return;
    for (int64_t k = round & 1; k + 1 < Rt; k += 2) {
        const int32_t a = tmap[c * Rt + k], b = tmap[c * Rt + k + 1];
        const double x = ldexp(dm[k] * (E[a] - E[b]), de[k]);  // (beta_k - beta_{k+1}) (E_a - E_b)
        if (x >= 0.0 || philox_u01(seed, round, (uint32_t)c, (uint32_t)k, TAG_PT_SWAP) < exp(x)) {
            tmap[c * Rt + k] = b;
            tmap[c * Rt + k + 1] = a;
            tinv[b] = (int32_t)k;  // b now holds temperature k, a holds k + 1
            tinv[a] = (int32_t)(k + 1);
            atomicAdd(acc, 1ull);
        }
    }
}

// copy the coldest replica of every chain into sample slot `idx`
__global__ void pt_collect(int8_t *out, const int8_t *s, const int32_t *tmap, int64_t n, int64_t C, int64_t Rt, int64_t idx,
                           int64_t reads) {
    const int64_t t = (int64_t)blockIdx.x * blockDim.x + threadIdx.x;
    if (t >= n * C) return;
    const int64_t c = t / n, i = t % n, row = idx * C + c;
    if (row >= reads) return;
    const int32_t slot = tmap[c * Rt + Rt - 1];
    out[row * n + i] = s[(int64_t)slot * n + i];
}

// OPTIMIZE: keep the lowest-energy replica state seen per chain
__global__ void pt_best(int8_t *best, double *bestE, const int8_t *s, const double *E, int64_t n, int64_t Rt) {
    __shared__ int32_t pick;
    const int64_t c = blockIdx.x;
    if (threadIdx.x == 0) {
        int32_t arg = -1;
        double e = bestE[c];
        for (int64_t k = 0; k < Rt; ++k)
            if (E[c * Rt + k] < e) {
                e = E[c * Rt + k];
                arg = (int32_t)(c * Rt + k);
            }
        pick = arg;
        if (arg >= 0) bestE[c] = e;
    }
    __syncthreads();
    if (pick < 0) return;
    for (int64_t i = threadIdx.x; i < n; i += blockDim.x) best[c * n + i] = s[(int64_t)pick * n + i];
}

// Welsh-Powell greedy coloring (degree-descending, smallest free color)
void welsh_powell(const HostModel &H, std::vector<int32_t> &color, int32_t &ncol) {
    const int32_t n = H.n;
    std::vector<int32_t> ord((size_t)n);
    for (int32_t i = 0; i < n; ++i) ord[(size_t)i] = i;
    std::stable_sort(ord.begin(), ord.end(), [&](int32_t a, int32_t b) {
        return H.rp[(size_t)a + 1] - H.rp[(size_t)a] > H.rp[(size_t)b + 1] - H.rp[(size_t)b];
    });
    color.assign((size_t)n, -1);
    ncol = 0;
    std::vector<int32_t> mark;
    for (int32_t i : ord) {
        mark.assign((size_t)ncol + 1, 0);
        for (int32_t k = H.rp[(size_t)i]; k < H.rp[(size_t)i + 1]; ++k) {
            const int32_t c = color[(size_t)H.ci[(size_t)k]];
            if (c >= 0 && H.ci[(size_t)k] != i) mark[(size_t)c] = 1;
        }
        int32_t c = 0;
        while (mark[(size_t)c]) ++c;
        color[(size_t)i] = c;
        ncol = std::max(ncol, c + 1);
    }
}

// host |dE| calibration (64 random states), as the CPU samplers
// A non-negative inverse temperature m 2^e (m in [0.5, 1), or m = 0) that is
// never clamped to the double range (Carbon r024c RA-C1): the kernels form
// beta dE as ldexp(m dE, e), which is 0 (uniform), finite, or +Inf (uphill
// rejected) but never NaN. Mirrors Temp in samplers_cpu.cpp.
struct PB {
    double m = 0.0;
    int e = 0;
    static PB of(double x, int sh) {  // x 2^sh, x >= 0 finite
        PB t;
        if (!(x > 0.0) || !std::isfinite(x)) return t;
        int ex = 0;
        t.m = std::frexp(x, &ex);
        t.e = ex + sh;
        return t;
    }
    bool zero() const { return m == 0.0; }
    double log2v() const { return std::log2(m) + (double)e; }
    bool less(const PB &o) const {
        if (zero() || o.zero()) return zero() && !o.zero();
        return e != o.e ? e < o.e : m < o.m;
    }
};
inline PB pb_inv(double num, double q) {  // num / q without overflow, q > 0 finite
    int eq = 0;
    const double mq = std::frexp(q, &eq);
    return PB::of(num / mq, -eq);
}

void pt_calibrate(const HostModel &H, uint64_t seed, PB &hot, PB &cold) {
    const int32_t n = H.n;
    std::vector<double> d;
    std::vector<int8_t> s((size_t)n);
    double scale = 0.0;
    for (double x : H.v) scale = std::max(scale, std::fabs(x));
    for (double x : H.h) scale = std::max(scale, std::fabs(x));
    for (int st = 0; st < 64; ++st) {
        for (int32_t i = 0; i < n; ++i) s[(size_t)i] = (mix64h(seed ^ mix64h(((uint64_t)st << 32) + (uint64_t)i)) & 1) ? 1 : -1;
        for (int32_t i = 0; i < n; ++i) {
            double f = H.h[(size_t)i];
            for (int32_t k = H.rp[(size_t)i]; k < H.rp[(size_t)i + 1]; ++k) f += H.v[(size_t)k] * s[(size_t)H.ci[(size_t)k]];
            const double a = std::fabs(2.0 * f);
            if (a > 1e-12 * scale) d.push_back(a);
        }
    }
    if (d.empty()) {
        hot = cold = scale > 0.0 ? pb_inv(1.0, 2.0 * scale) : PB::of(1.0, 0);
        return;
    }
    std::sort(d.begin(), d.end());
    hot = pb_inv(std::log(2.0), d[(size_t)(0.95 * (double)(d.size() - 1))]);
    cold = pb_inv(std::log(100.0), d[(size_t)(0.05 * (double)(d.size() - 1))]);
}

int32_t run_pt(Err &er, const HostModel &H, int escale, const qising_sample_options_t &o, uint64_t vram_limit,
               int8_t *spins_out, double *rate_out) {
    const bool dist = o.mode == QISING_MODE_SAMPLE_DIST;
    const int64_t n = H.n, reads = o.num_reads;
    const int64_t Rt = o.pt_num_replicas > 0 ? o.pt_num_replicas : (n <= 64 ? 8 : (n <= 1024 ? 16 : 24));
    // SAMPLE_DIST: never more chains than reads (as the CPU PT); OPTIMIZE: one chain per read
    const int64_t C = dist ? std::min<int64_t>(o.num_chains > 0 ? o.num_chains : 64, std::max<int64_t>(reads, 1)) : reads;
    // n * C * Rt <= INT32_MAX, checked by division before any product (Carbon r024c RA-C2)
    if (C < 1 || Rt < 1 || Rt > (int64_t)INT32_MAX / C || n > (int64_t)INT32_MAX / (C * Rt))
        return er.set(QISING_E_UNSUPPORTED, "qising: CUDA_PT state exceeds 2^31 spins");
    const int64_t M = C * Rt;
    // ---- beta ladder in the model units (model = 2^escale H, so beta_H = beta 2^escale),
    // geometric in log2 space, as (mantissa, exponent) pairs: finite and monotonic for any scale
    PB hot, cold;
    const uint64_t seed = o.seed;
    pt_calibrate(H, seed, hot, cold);
    PB blo, bhi;
    if (dist) {
        bhi = PB::of(o.beta, escale);
        blo = o.beta_min > 0.0 ? PB::of(o.beta_min, escale) : hot;
        if (bhi.less(blo)) blo = bhi;
    } else {
        blo = o.beta_min > 0.0 ? PB::of(o.beta_min, escale) : hot;
        bhi = o.beta_max > 0.0 ? PB::of(o.beta_max, escale) : cold;
        if (bhi.less(blo)) std::swap(blo, bhi);
    }
    std::vector<PB> lad((size_t)Rt);
    for (int64_t k = 0; k < Rt; ++k) {
        if (k == Rt - 1) {
            lad[(size_t)k] = bhi;  // the sampled temperature is exact
        } else if (k == 0) {
            lad[(size_t)k] = blo;
        } else if (blo.zero() || bhi.zero()) {
            lad[(size_t)k] = blo;
        } else {
            const double a = blo.log2v(), b = bhi.log2v(), L = a + (double)k / (double)(Rt - 1) * (b - a);
            const double fl = std::floor(L);
            lad[(size_t)k] = PB::of(std::exp2(L - fl), (int)fl);
        }
    }
    // per replica: beta_k = bm 2^be; per neighbour pair: beta_k - beta_{k+1} = dm 2^de (dm <= 0)
    std::vector<double> bm((size_t)Rt), dm((size_t)std::max<int64_t>(Rt - 1, 1), 0.0);
    std::vector<int32_t> be((size_t)Rt), de(dm.size(), 0);
    for (int64_t k = 0; k < Rt; ++k) bm[(size_t)k] = lad[(size_t)k].m, be[(size_t)k] = lad[(size_t)k].e;
    for (int64_t k = 0; k + 1 < Rt; ++k) {
        const PB &x = lad[(size_t)k], &y = lad[(size_t)k + 1];
        if (y.zero()) continue;  // both zero: no difference
        dm[(size_t)k] = (x.zero() ? 0.0 : std::ldexp(x.m, x.e - y.e)) - y.m;
        de[(size_t)k] = y.e;
    }
    // ---- coloring and per-color pull CSRs
    std::vector<int32_t> color;
    int32_t ncol = 0;
    welsh_powell(H, color, ncol);
    std::vector<int32_t> verts, voff((size_t)ncol + 1, 0);
    for (int32_t c = 0; c < ncol; ++c) {
        voff[(size_t)c] = (int32_t)verts.size();
        for (int32_t i = 0; i < (int32_t)n; ++i)
            if (color[(size_t)i] == c) verts.push_back(i);
    }
    voff[(size_t)ncol] = (int32_t)verts.size();
    std::vector<int32_t> prp((size_t)ncol * ((size_t)n + 1)), pci;
    std::vector<double> pv;
    for (int32_t c = 0; c < ncol; ++c) {
        int32_t *rp = prp.data() + (size_t)c * ((size_t)n + 1);
        for (int32_t jv = 0; jv < (int32_t)n; ++jv) {
            rp[jv] = (int32_t)pci.size();
            for (int32_t k = H.rp[(size_t)jv]; k < H.rp[(size_t)jv + 1]; ++k)
                if (color[(size_t)H.ci[(size_t)k]] == c && H.ci[(size_t)k] != jv) {
                    pci.push_back(H.ci[(size_t)k]);
                    pv.push_back(H.v[(size_t)k]);
                }
        }
        rp[n] = (int32_t)pci.size();
    }
    for (int32_t i = 0; i < (int32_t)n; ++i)
        for (int32_t k = H.rp[(size_t)i]; k < H.rp[(size_t)i + 1]; ++k)
            if (H.ci[(size_t)k] == i && H.v[(size_t)k] != 0.0)
                return er.set(QISING_E_ARG, "qising: spin model has a diagonal coupler");
    const int64_t nnz = (int64_t)H.ci.size();
    // Host staging buffers of async copies outlive the Session, whose
    // destructor synchronizes the stream (Carbon r024c RA-C6): declared first.
    std::vector<int32_t> tinv((size_t)M), tmap((size_t)M);
    for (int64_t m = 0; m < M; ++m) tinv[(size_t)m] = (int32_t)(m % Rt), tmap[(size_t)m] = (int32_t)m;
    std::vector<double> inf((size_t)C, HUGE_VAL);
    unsigned long long acc[2] = {0, 0};
    Session S;
    QG_TRY(S.open(er, o.cuda_stream, false));
    Budget bud;
    bud.add((uint64_t)n + 1, 4);
    bud.add((uint64_t)nnz, 12);
    bud.add((uint64_t)n, 8);
    bud.add((uint64_t)prp.size() + pci.size(), 4);
    bud.add((uint64_t)pv.size(), 8);
    bud.add((uint64_t)verts.size(), 4);
    bud.add((uint64_t)n * (uint64_t)M, 1 + 8 + 1);  // spins, fields, flags
    bud.add((uint64_t)M, 8 + 4 + 4);                 // energies, tinv, tmap
    bud.add((uint64_t)Rt, 8 + 4);                   // beta pairs
    bud.add((uint64_t)dm.size(), 8 + 4);            // swap-difference pairs
    bud.add((uint64_t)reads * (uint64_t)n, 1);      // output / best states
    bud.add((uint64_t)C, 8);
    bud.add(2, 8);
    QG_TRY(vram_check(er, bud, vram_limit));
    int32_t *drp, *dci, *dprp, *dpci, *dverts, *dtinv, *dtmap, *dbe, *dde;
    double *dv, *dh, *dpv, *dF, *dE, *dbm, *ddm, *dbestE;
    int8_t *ds, *dout;
    uint8_t *dflag;
    unsigned long long *dacc;
    QG_TRY(S.upload(er, &drp, H.rp.data(), (uint64_t)n + 1));
    QG_TRY(S.upload(er, &dci, H.ci.data(), (uint64_t)nnz));
    QG_TRY(S.upload(er, &dv, H.v.data(), (uint64_t)nnz));
    QG_TRY(S.upload(er, &dh, H.h.data(), (uint64_t)n));
    QG_TRY(S.upload(er, &dprp, prp.data(), (uint64_t)prp.size()));
    QG_TRY(S.upload(er, &dpci, pci.data(), (uint64_t)pci.size()));
    QG_TRY(S.upload(er, &dpv, pv.data(), (uint64_t)pv.size()));
    QG_TRY(S.upload(er, &dverts, verts.data(), (uint64_t)verts.size()));
    QG_TRY(S.upload(er, &dbm, bm.data(), (uint64_t)Rt));
    QG_TRY(S.upload(er, &dbe, be.data(), (uint64_t)Rt));
    QG_TRY(S.upload(er, &ddm, dm.data(), (uint64_t)dm.size()));
    QG_TRY(S.upload(er, &dde, de.data(), (uint64_t)de.size()));
    QG_TRY(S.upload(er, &dtinv, tinv.data(), (uint64_t)M));
    QG_TRY(S.upload(er, &dtmap, tmap.data(), (uint64_t)M));
    QG_TRY(S.alloc(er, &ds, (uint64_t)n * M));
    QG_TRY(S.alloc(er, &dF, (uint64_t)n * M));
    QG_TRY(S.alloc(er, &dflag, (uint64_t)n * M));
    QG_TRY(S.alloc(er, &dE, (uint64_t)M));
    QG_TRY(S.alloc(er, &dout, (uint64_t)reads * (uint64_t)n));
    QG_TRY(S.alloc(er, &dbestE, (uint64_t)C));
    QG_TRY(S.alloc(er, &dacc, 2));
    QG_CUDA(cudaMemsetAsync(dacc, 0, 2 * sizeof(unsigned long long), S.stream));
    QG_CUDA(cudaMemsetAsync(dflag, 0, (size_t)(n * M), S.stream));
    QG_CUDA(cudaMemcpyAsync(dbestE, inf.data(), (size_t)C * 8, cudaMemcpyHostToDevice, S.stream));
    pt_init<<<grid_of(n * M), 256, 0, S.stream>>>(ds, n, M, seed);
    pt_fields<<<grid_of(n * M), 256, 0, S.stream>>>(ds, dF, drp, dci, dv, dh, n, M);
    QG_CUDA(cudaGetLastError());
    const int64_t per_chain = (reads + C - 1) / C;
    const int64_t total = dist ? (int64_t)o.burn_in_sweeps + (int64_t)o.thin_sweeps * per_chain : (int64_t)o.num_sweeps;
    if (total > (int64_t)UINT32_MAX) return er.set(QISING_E_ARG, "qising: CUDA_PT sweep count exceeds 2^32");
    uint32_t round = 0;
    int64_t collected = 0;
    auto energy_round = [&]() -> int32_t {
        pt_fields<<<grid_of(n * M), 256, 0, S.stream>>>(ds, dF, drp, dci, dv, dh, n, M);  // refresh the cache exactly
        pt_energy<<<(unsigned)M, 256, 0, S.stream>>>(ds, dF, dh, dE, n);
        QG_CUDA(cudaGetLastError());
        return QISING_OK;
    };
    for (int64_t sw = 0; sw < total; ++sw) {
        for (int32_t c = 0; c < ncol; ++c) {
            const int64_t nv = voff[(size_t)c + 1] - voff[(size_t)c];
            if (nv == 0) continue;
            pt_sweep_color<<<grid_of(nv * M), 256, 0, S.stream>>>(ds, dF, dflag, dverts + voff[(size_t)c], nv, n, M, dtinv, dbm, dbe,
                                                                  seed, (uint32_t)sw, dacc);
            pt_pull<<<grid_of(n * M), 256, 0, S.stream>>>(dF, ds, dflag, dprp + (size_t)c * ((size_t)n + 1), dpci, dpv, n, M);
        }
        QG_CUDA(cudaGetLastError());
        if ((sw + 1) % 10 == 0 || sw + 1 == total) {
            QG_TRY(energy_round());
            if (!dist) pt_best<<<(unsigned)C, 128, 0, S.stream>>>(dout, dbestE, ds, dE, n, Rt);
            if (Rt > 1) pt_swap<<<grid_of(C), 256, 0, S.stream>>>(dtmap, dtinv, dE, ddm, dde, C, Rt, seed, round++, dacc + 1);
            QG_CUDA(cudaGetLastError());
        }
        if (dist && sw + 1 > o.burn_in_sweeps && (sw + 1 - o.burn_in_sweeps) % o.thin_sweeps == 0 && collected < per_chain) {
            pt_collect<<<grid_of(n * C), 256, 0, S.stream>>>(dout, ds, dtmap, n, C, Rt, collected, reads);
            QG_CUDA(cudaGetLastError());
            ++collected;
        }
    }
    QG_CUDA(cudaMemcpyAsync(spins_out, dout, (size_t)(reads * n), cudaMemcpyDeviceToHost, S.stream));
    QG_CUDA(cudaMemcpyAsync(acc, dacc, sizeof acc, cudaMemcpyDeviceToHost, S.stream));
    QG_CUDA(cudaStreamSynchronize(S.stream));
    const double attempts = (double)total * (double)n * (double)M;
    if (rate_out) *rate_out = attempts > 0.0 ? (double)acc[0] / attempts : 0.0;
    return QISING_OK;
}

}  // namespace

extern "C" {

int32_t qisingi_gpu_sample(const qisingi_model_view *model, const qising_sample_options_t *opts, uint64_t vram_limit_bytes,
                           int8_t *spins_out, uint32_t *flags_out, double *accept_rate_out, char *err, size_t errlen) {
    Err er{err, errlen};
    if (flags_out) *flags_out = 0u;
    if (accept_rate_out) *accept_rate_out = 0.0;
    if (!model || !opts || (!spins_out && model->n > 0 && opts->num_reads > 0))
        return er.set(QISING_E_ARG, "qising: NULL argument");
    try {
        const qising_sample_options_t &o = *opts;
        const bool pt = o.backend == QISING_BACKEND_CUDA_PT;
        if (!pt && o.backend != QISING_BACKEND_CUDA_BSB && o.backend != QISING_BACKEND_CUDA_DSB)
            return er.set(QISING_E_UNSUPPORTED, "qising: backend %d is not a CUDA sampler", (int)o.backend);
        if (!pt && o.mode != QISING_MODE_OPTIMIZE)
            return er.set(QISING_E_UNSUPPORTED,
                          "qising: CUDA_BSB / CUDA_DSB are optimizers; use CUDA_PT or a CPU backend for SAMPLE_DIST");
        // An empty model (e.g. fully fixed by presolve) still needs the device and
        // the VRAM budget of the job's per-read state (Carbon r024c RA-C3).
        if (model->n == 0 || o.num_reads == 0) {
            int cnt = 0;
            if (cudaGetDeviceCount(&cnt) != cudaSuccess || cnt < 1)
                return er.set(QISING_E_UNSUPPORTED, "qising: no CUDA device available");
            Budget bud;
            bud.add(1, 4);  // row pointer
            if (pt) {
                const int64_t Rt = o.pt_num_replicas > 0 ? o.pt_num_replicas : 8;
                bud.add((uint64_t)Rt, 8 + 4 + 8 + 4 + 8 + 4 + 4);  // pairs, energies, tinv, tmap
                bud.add(2, 8);
            } else {
                bud.add((uint64_t)o.num_reads, 6 * sizeof(float));  // aux X, Y, Phi; G, Phi_aux
            }
            return vram_check(er, bud, vram_limit_bytes);
        }
        HostModel H, Hw;  // H: [0.5, 1) normalized (FP32 SB); Hw: FP64 window (PT, polish)
        int shift = 0;
        QG_TRY(load_model(er, model, Hw, true, &shift));
        if (pt) {
            QG_TRY(run_pt(er, Hw, shift, o, vram_limit_bytes, spins_out, accept_rate_out));
            if (o.mode == QISING_MODE_OPTIMIZE && o.greedy_polish)
                for (int32_t r = 0; r < o.num_reads; ++r) polish(Hw, spins_out + (size_t)r * (size_t)Hw.n);
            return QISING_OK;
        }
        QG_TRY(load_model(er, model, H));
        SBRun cfg;
        cfg.dsb = o.backend == QISING_BACKEND_CUDA_DSB;
        cfg.R = o.num_reads;
        cfg.steps = o.num_sweeps;
        cfg.seed = o.seed;
        cfg.stream = o.cuda_stream;
        cfg.vram_limit = vram_limit_bytes;
        QG_TRY(run_sb<float>(er, &H, nullptr, cfg, nullptr, spins_out));
        if (o.greedy_polish)  // FP64 polish on the window copy: no multi-scale flush (RA-C5)
            for (int32_t r = 0; r < o.num_reads; ++r) polish(Hw, spins_out + (size_t)r * (size_t)Hw.n);
        if (flags_out) *flags_out = QISING_FLAG_FP32_DYNAMICS;
        return QISING_OK;
    } catch (const std::bad_alloc &) {
        return er.set(QISING_E_MEMORY, "qising: host allocation failed");
    } catch (...) {
        return er.set(QISING_E_BACKEND, "qising: internal CUDA backend failure");
    }
}

int32_t qisingi_gpu_sample_factored(const qisingi_factored_view *f, const qising_sample_options_t *opts,
                                    uint64_t vram_limit_bytes, int8_t *spins_out, uint32_t *flags_out, char *err,
                                    size_t errlen) {
    Err er{err, errlen};
    if (flags_out) *flags_out = 0u;
    if (!f || !opts || !spins_out) return er.set(QISING_E_ARG, "qising: NULL argument");
    try {
        const qising_sample_options_t &o = *opts;
        if (o.backend != QISING_BACKEND_CUDA_BSB && o.backend != QISING_BACKEND_CUDA_DSB)
            return er.set(QISING_E_ARG, "qising: factored_cuda_sb needs inner backend CUDA_BSB or CUDA_DSB");
        HostFactored H;
        QG_TRY(load_factored(er, f, H));
        SBRun cfg;
        cfg.dsb = o.backend == QISING_BACKEND_CUDA_DSB;
        cfg.R = o.num_reads;
        cfg.steps = o.num_sweeps;
        cfg.seed = o.seed;
        cfg.stream = o.cuda_stream;
        cfg.vram_limit = vram_limit_bytes;
        QG_TRY(run_sb<float>(er, nullptr, &H, cfg, nullptr, spins_out));
        if (o.greedy_polish)  // same contract as the explicit CUDA path (OPTIMIZE)
            for (int32_t r = 0; r < o.num_reads; ++r) polish_factored(H, spins_out + (size_t)r * (size_t)H.n * (size_t)H.B);
        if (flags_out) *flags_out = QISING_FLAG_FP32_DYNAMICS;
        return QISING_OK;
    } catch (const std::bad_alloc &) {
        return er.set(QISING_E_MEMORY, "qising: host allocation failed");
    } catch (...) {
        return er.set(QISING_E_BACKEND, "qising: internal CUDA backend failure");
    }
}

int32_t qisingi_gpu_sb_trajectory(const qisingi_model_view *explicit_model, const qisingi_factored_view *factored,
                                  int32_t dsb, int32_t fp64, int32_t num_replicas, int32_t steps, uint64_t seed,
                                  double *x_out, char *err, size_t errlen) {
    Err er{err, errlen};
    if ((!explicit_model) == (!factored) || !x_out || num_replicas < 1 || steps < 0)
        return er.set(QISING_E_ARG, "qising: bad trajectory arguments");
    try {
        SBRun cfg;
        cfg.dsb = dsb ? 1 : 0;
        cfg.R = num_replicas;
        cfg.steps = steps;
        cfg.seed = seed;
        HostModel E;
        HostFactored F;
        // no normalization here: both representations must see identical coefficients
        if (explicit_model) {
            const int64_t nnz = explicit_model->row_ptr[explicit_model->n];
            E.n = explicit_model->n;
            E.rp.resize((size_t)E.n + 1);
            for (int32_t i = 0; i <= E.n; ++i) E.rp[(size_t)i] = (int32_t)explicit_model->row_ptr[i];
            E.ci.assign(explicit_model->col_ind, explicit_model->col_ind + nnz);
            E.v.assign(explicit_model->values, explicit_model->values + nnz);
            E.h.assign(explicit_model->h, explicit_model->h + E.n);
        } else {
            F.n = factored->n;
            F.B = factored->bits_per_var;
            const int64_t nnz = factored->row_ptr[F.n];
            F.rp.resize((size_t)F.n + 1);
            for (int32_t i = 0; i <= F.n; ++i) F.rp[(size_t)i] = (int32_t)factored->row_ptr[i];
            F.ci.assign(factored->col_ind, factored->col_ind + nnz);
            F.v.assign(factored->values, factored->values + nnz);
            F.w.assign(factored->w, factored->w + F.B);
            F.h.assign(factored->h, factored->h + (size_t)F.n * (size_t)F.B);
            F.diag.assign((size_t)F.n, 0.0);
            for (int32_t p = 0; p < F.n; ++p)
                for (int32_t k = F.rp[(size_t)p]; k < F.rp[(size_t)p + 1]; ++k)
                    if (F.ci[(size_t)k] == p) F.diag[(size_t)p] += F.v[(size_t)k];
        }
        const HostModel *pe = explicit_model ? &E : nullptr;
        const HostFactored *pf = explicit_model ? nullptr : &F;
        return fp64 ? run_sb<double>(er, pe, pf, cfg, x_out, nullptr) : run_sb<float>(er, pe, pf, cfg, x_out, nullptr);
    } catch (const std::bad_alloc &) {
        return er.set(QISING_E_MEMORY, "qising: host allocation failed");
    } catch (...) {
        return er.set(QISING_E_BACKEND, "qising: internal CUDA backend failure");
    }
}

int32_t qisingi_gpu_probe(qising_gpu_info_t *info) {
    const size_t sz = sizeof(*info);
    std::memset(info, 0, sz);
    info->struct_size = sz;
    int count = 0;
    if (cudaGetDeviceCount(&count) != cudaSuccess || count == 0) {
        (void)cudaGetLastError();
        return QISING_OK;
    }
    int dev = 0;
    if (cudaGetDevice(&dev) != cudaSuccess) {
        (void)cudaGetLastError();
        return QISING_OK;
    }
    cudaDeviceProp p;
    if (cudaGetDeviceProperties(&p, dev) != cudaSuccess) {
        (void)cudaGetLastError();
        return QISING_OK;
    }
    size_t fr = 0, tot = 0;
    if (cudaMemGetInfo(&fr, &tot) != cudaSuccess) {
        (void)cudaGetLastError();
        fr = 0;
        tot = (size_t)p.totalGlobalMem;
    }
    info->available = 1;
    info->device_count = count;
    info->device_id = dev;
    info->cc_major = p.major;
    info->cc_minor = p.minor;
    info->total_vram_bytes = (uint64_t)tot;
    info->free_vram_bytes = (uint64_t)fr;
    std::snprintf(info->name, sizeof info->name, "%s", p.name);
    return QISING_OK;
}

}  // extern "C"
