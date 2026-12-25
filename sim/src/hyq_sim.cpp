// sim/src/hyq_sim.cpp - libhyq_sim: PTM_PAULI (4^n real Pauli-Liouville, k-qubit cache blocked, 8-wide outer SIMD),
// DENSITY_MAT (unfused 2^n x 2^n Kraus/superoperator referee), SUPEROP_2N (AOT-fused k-rail cache-blocked vec(rho),
// sim/src/superop_2n.hpp, r013) and NATIVE_SV (noiseless statevector).
//
// Two deliberately independent noise derivations (the r003 kill gate compares them to <= 1e-12):
//   PTM_PAULI   : closed-form composed (u, d, c) table of _shared/noise-math.md section 1, Pauli-basis PTMs,
//                 exact Pauli twirl = diag(diag(N)), monomial (kind 2) composition for folded Clifford 2Q runs.
//   DENSITY_MAT : separate relaxation (identity-first Kraus set) and depolarizing Kraus channels composed in the
//                 requested order as computational-basis superoperators; Pauli twirl by brute-force averaging the
//                 superoperator over all 16 two-qubit Pauli conjugations; DIRECT_PTM via the PTM -> superop map.
#include "hyq/sim.h"
#include "sim_gpu_iface.h"  // r021a: private POD interface to the CUDA engine (gpu_kernels.cu / gpu_stub.c)
#ifdef HYQ_SIM_GPU_GLUE
#include "hyq/gpu.h"  // GPU constructors; only builds that link gpu_kernels.o or gpu_stub.o define HYQ_SIM_GPU_GLUE
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <array>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <exception>
#include <new>
#include <string>
#include <map>
#include <vector>
#ifdef _OPENMP
#include <omp.h>
#endif

namespace {

typedef std::complex<double> cd;
typedef std::vector<cd> CM;      // dense complex matrix, row-major
typedef std::vector<double> RM;  // dense real matrix, row-major
const double PI = 3.14159265358979323846;
const double HF_OVER_KB = 0.047992430733662212;  // h * 1e9 / kB  [K / GHz], SI 2019 exact
const int MAX_PTM_Q = 13, MAX_DM_Q = 11, MAX_SV_Q = 26, MAX_SUPEROP_Q = 13;  // SUPEROP_2N: 4^13 complex = 1 GiB
const int MAX_TRAJ_Q = 24;  // TRAJECTORIES: 2 statevectors per thread, 256 MiB each at 24Q

// ------------------------------------------------------------------ RNG (keyed SplitMix64)
uint64_t smix(uint64_t x) {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}
uint64_t key4(uint64_t seed, uint64_t a, uint64_t b, uint64_t c) { return smix(smix(smix(smix(seed) ^ a) ^ b) ^ c); }
// domain-separated 6-input key (distinct RNG streams can never collide through bit packing)
uint64_t key6(uint64_t seed, uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e) { return key4(key4(seed, a, b, c), d, e, 0x6b65793655ULL); }
// per-item shot cap shared by quote() and run(): keeps the O(shots) sampling loops bounded and keyed draw
// indices k < 2^32 (r003 polemos P04)
const uint64_t MAX_SHOTS = 1ull << 32;
double u01(uint64_t k) { return (double)(k >> 11) * (1.0 / 9007199254740992.0); }

// ------------------------------------------------------------------ small matrices
CM cm_mul(const CM &a, const CM &b, int d) {
    CM r((size_t)d * d, cd(0, 0));
    for (int i = 0; i < d; ++i)
        for (int k = 0; k < d; ++k) {
            const cd x = a[(size_t)i * d + k];
            if (x == cd(0, 0)) continue;
            for (int j = 0; j < d; ++j) r[(size_t)i * d + j] += x * b[(size_t)k * d + j];
        }
    return r;
}
CM cm_dag(const CM &a, int d) {
    CM r((size_t)d * d);
    for (int i = 0; i < d; ++i) for (int j = 0; j < d; ++j) r[(size_t)j * d + i] = std::conj(a[(size_t)i * d + j]);
    return r;
}
CM cm_id(int d) { CM r((size_t)d * d, cd(0, 0)); for (int i = 0; i < d; ++i) r[(size_t)i * d + i] = 1.0; return r; }
// 2x2 (x) 2x2 -> 4x4 with `first` acting on local bit 0
CM cm_kron(const CM &first, const CM &second) {
    CM r(16);
    for (int r1 = 0; r1 < 2; ++r1) for (int r0 = 0; r0 < 2; ++r0) for (int c1 = 0; c1 < 2; ++c1) for (int c0 = 0; c0 < 2; ++c0)
        r[(size_t)(r1 * 2 + r0) * 4 + (c1 * 2 + c0)] = second[r1 * 2 + c1] * first[r0 * 2 + c0];
    return r;
}
RM rm_mul(const RM &a, const RM &b, int d) {
    RM r((size_t)d * d, 0.0);
    for (int i = 0; i < d; ++i)
        for (int k = 0; k < d; ++k) {
            const double x = a[(size_t)i * d + k];
            if (x == 0.0) continue;
            for (int j = 0; j < d; ++j) r[(size_t)i * d + j] += x * b[(size_t)k * d + j];
        }
    return r;
}
RM rm_id(int d) { RM r((size_t)d * d, 0.0); for (int i = 0; i < d; ++i) r[(size_t)i * d + i] = 1.0; return r; }
// 4x4 (x) 4x4 Pauli-basis kron: digit of `first` is the low base-4 digit
RM rm_kron4(const RM &first, const RM &second) {
    RM r(256);
    for (int a1 = 0; a1 < 4; ++a1) for (int a0 = 0; a0 < 4; ++a0) for (int b1 = 0; b1 < 4; ++b1) for (int b0 = 0; b0 < 4; ++b0)
        r[(size_t)(a0 + 4 * a1) * 16 + (b0 + 4 * b1)] = first[a0 * 4 + b0] * second[a1 * 4 + b1];
    return r;
}

CM pauli1(int a) {
    switch (a) {
        case 1: return CM{0, 1, 1, 0};
        case 2: return CM{0, cd(0, -1), cd(0, 1), 0};
        case 3: return CM{1, 0, 0, -1};
        default: return CM{1, 0, 0, 1};
    }
}
CM pauli_k(int k, int a) { return k == 1 ? pauli1(a) : cm_kron(pauli1(a & 3), pauli1(a >> 2)); }

CM m_rx(double t) { double c = std::cos(t / 2), s = std::sin(t / 2); return CM{c, cd(0, -s), cd(0, -s), c}; }
CM m_ry(double t) { double c = std::cos(t / 2), s = std::sin(t / 2); return CM{c, -s, s, c}; }
CM m_rz(double t) { return CM{std::polar(1.0, -t / 2), 0, 0, std::polar(1.0, t / 2)}; }

// unitary of a hyq gate; k = 1 or 2 (local bit 0 = q[0])
CM gate_unitary(int32_t g, const double *a, int &k) {
    const double r2 = 0.70710678118654752440;
    k = 1;
    switch (g) {
        case HYQ_H: return CM{r2, r2, r2, -r2};
        case HYQ_X: return pauli1(1);
        case HYQ_Y: return pauli1(2);
        case HYQ_Z: return pauli1(3);
        case HYQ_S: return CM{1, 0, 0, cd(0, 1)};
        case HYQ_SDG: return CM{1, 0, 0, cd(0, -1)};
        case HYQ_SX: return CM{cd(0.5, 0.5), cd(0.5, -0.5), cd(0.5, -0.5), cd(0.5, 0.5)};
        case HYQ_RX: return m_rx(a[0]);
        case HYQ_RY: return m_ry(a[0]);
        case HYQ_RZ: return m_rz(a[0]);
        case HYQ_PRX: return cm_mul(m_rz(a[1]), cm_mul(m_rx(a[0]), m_rz(-a[1]), 2), 2);
        case HYQ_U3: return cm_mul(m_rz(a[1]), cm_mul(m_ry(a[0]), m_rz(a[2]), 2), 2);
        default: break;
    }
    k = 2;
    CM U(16, cd(0, 0));
    switch (g) {
        case HYQ_CX: U[0] = 1; U[2 * 4 + 2] = 1; U[3 * 4 + 1] = 1; U[1 * 4 + 3] = 1; break;
        case HYQ_CZ: U[0] = 1; U[5] = 1; U[10] = 1; U[15] = -1; break;
        case HYQ_SWAP: U[0] = 1; U[1 * 4 + 2] = 1; U[2 * 4 + 1] = 1; U[15] = 1; break;
        case HYQ_ECR: {
            CM A = cm_kron(pauli1(1), pauli1(0)), B = cm_kron(pauli1(2), pauli1(1));
            for (int i = 0; i < 16; ++i) U[i] = r2 * (A[i] - B[i]);
            break;
        }
        case HYQ_RZZ:
            for (int i = 0; i < 4; ++i) {
                const int par = (i & 1) ^ (i >> 1);
                U[i * 5] = std::polar(1.0, par ? a[0] / 2 : -a[0] / 2);
            }
            break;
        default: U = cm_id(4);
    }
    return U;
}

// Pauli transfer matrix R[a][b] = Tr(P_a E(P_b)) / d
RM ptm_of_kraus(const std::vector<CM> &K, int k) {
    const int d = 1 << k, d2 = d * d;
    RM R((size_t)d2 * d2, 0.0);
    std::vector<CM> P(d2);
    for (int a = 0; a < d2; ++a) P[a] = pauli_k(k, a);
    for (int b = 0; b < d2; ++b) {
        CM M((size_t)d * d, cd(0, 0));
        for (const CM &k1 : K) {
            CM t = cm_mul(cm_mul(k1, P[b], d), cm_dag(k1, d), d);
            for (size_t i = 0; i < M.size(); ++i) M[i] += t[i];
        }
        for (int a = 0; a < d2; ++a) {
            cd tr = 0;
            for (int i = 0; i < d; ++i) for (int j = 0; j < d; ++j) tr += P[a][(size_t)i * d + j] * M[(size_t)j * d + i];
            R[(size_t)a * d2 + b] = tr.real() / d;
        }
    }
    return R;
}
RM ptm_of_unitary(const CM &U, int k) { return ptm_of_kraus(std::vector<CM>{U}, k); }

bool monomial(const RM &R, double *srcf, double *coef) {
    for (int i = 0; i < 16; ++i) {
        int nz = -1;
        for (int j = 0; j < 16; ++j) {
            const double v = R[(size_t)i * 16 + j];
            if (std::fabs(v) > 1e-12) { if (nz >= 0) return false; nz = j; }
        }
        if (nz < 0) return false;
        srcf[i] = nz; coef[i] = R[(size_t)i * 16 + nz];
    }
    return true;
}

// ------------------------------------------------------------------ noise math
// composed 1Q channel (noise-math.md section 1); p = depolarizing strength
void composed_udc(double tau, double T1, double T2, double pe, double p, int order, double &u, double &d, double &c) {
    const double oma = -std::expm1(-tau / T1), b = std::exp(-tau / T2), a = 1.0 - oma, lam = 1.0 - p;
    if (order == HYQ_NOISE_THERMAL_FIRST) {
        u = lam * pe * oma + p / 2; d = lam * (1 - pe) * oma + p / 2;
    } else {
        u = pe * oma + a * p / 2; d = (1 - pe) * oma + a * p / 2;
    }
    c = lam * b;
}
RM ptm_udc(double u, double d, double c) {
    RM R(16, 0.0);
    R[0] = 1; R[5] = c; R[10] = c; R[12] = d - u; R[15] = 1 - u - d;
    return R;
}
// identity-first Kraus set of the relaxation-only channel (p = 0). With A = 1-u, D = 1-d, c = 1-omc and
// dac = a - c^2 >= 0 (a = exp(-tau/T1)), both A*D - c^2 = dac + u*d and s = A + D - 2c = omc^2 + dac are sums of
// non-negative terms: no cancellation even at T2 == 2*T1 or for short durations (r003 polemos P01).
std::vector<CM> kraus_relax(double u, double d, double dac, double omc) {
    const double s = omc * omc + dac, num = dac + u * d;
    std::vector<CM> K;
    if (s < 1e-300) { K.push_back(cm_id(2)); return K; }
    const double k0 = std::sqrt(num / s), rs = std::sqrt(s);
    K.push_back(CM{k0, 0, 0, k0});
    K.push_back(CM{(omc - u) / rs, 0, 0, (d - omc) / rs});
    if (u > 0) K.push_back(CM{0, 0, std::sqrt(u), 0});
    if (d > 0) K.push_back(CM{0, std::sqrt(d), 0, 0});
    return K;
}
std::vector<CM> kraus_depol(int k, double p) {
    const int d2 = 1 << (2 * k);
    std::vector<CM> K;
    K.push_back(pauli_k(k, 0));
    for (cd &x : K[0]) x *= std::sqrt(std::max(0.0, 1.0 - p * (d2 - 1) / d2));
    if (p != 0.0)
        for (int a = 1; a < d2; ++a) {
            CM P = pauli_k(k, a);
            for (cd &x : P) x *= std::sqrt(p / d2);
            K.push_back(P);
        }
    return K;
}
// computational-basis superoperator of a Kraus set on k qubits; local index r + (c << k) for rho[r][c]
CM superop_of_kraus(const std::vector<CM> &K, int k) {
    const int d = 1 << k, D = d * d;
    CM S((size_t)D * D, cd(0, 0));
    for (const CM &k1 : K)
        for (int r = 0; r < d; ++r) for (int c = 0; c < d; ++c) for (int r2 = 0; r2 < d; ++r2) for (int c2 = 0; c2 < d; ++c2)
            S[(size_t)(r + (c << k)) * D + (r2 + (c2 << k))] += k1[(size_t)r * d + r2] * std::conj(k1[(size_t)c * d + c2]);
    return S;
}
CM superop_of_ptm(const RM &R, int k) {
    const int d = 1 << k, d2 = d * d, D = d2;
    std::vector<CM> P(d2);
    for (int a = 0; a < d2; ++a) P[a] = pauli_k(k, a);
    CM S((size_t)D * D, cd(0, 0));
    for (int a = 0; a < d2; ++a) for (int b = 0; b < d2; ++b) {
        const double w = R[(size_t)a * d2 + b] / d;
        if (w == 0.0) continue;
        for (int r = 0; r < d; ++r) for (int c = 0; c < d; ++c) {
            const cd pa = P[a][(size_t)r * d + c];
            if (pa == cd(0, 0)) continue;
            for (int r2 = 0; r2 < d; ++r2) for (int c2 = 0; c2 < d; ++c2)
                S[(size_t)(r + (c << k)) * D + (r2 + (c2 << k))] += w * pa * std::conj(P[b][(size_t)r2 * d + c2]);
        }
    }
    return S;
}
// brute-force two-qubit Pauli twirl: (1/16) sum_P W_P S W_P, W_P = superop of conjugation by P
CM twirl_superop(const CM &S) {
    CM T(256, cd(0, 0));
    for (int a = 0; a < 16; ++a) {
        CM W = superop_of_kraus(std::vector<CM>{pauli_k(2, a)}, 2);
        CM t = cm_mul(cm_mul(W, S, 16), W, 16);
        for (int i = 0; i < 256; ++i) T[i] += t[i] / 16.0;
    }
    return T;
}

// smallest eigenvalue of a Hermitian matrix via cyclic Jacobi on the real-symmetric embedding [[Re,-Im],[Im,Re]]
double min_eig_herm(const CM &H, int n) {
    const int m = 2 * n;
    std::vector<double> A((size_t)m * m);
    for (int i = 0; i < n; ++i) for (int j = 0; j < n; ++j) {
        const cd h = H[(size_t)i * n + j];
        A[(size_t)i * m + j] = h.real(); A[(size_t)(i + n) * m + (j + n)] = h.real();
        A[(size_t)i * m + (j + n)] = -h.imag(); A[(size_t)(i + n) * m + j] = h.imag();
    }
    for (int sweep = 0; sweep < 100; ++sweep) {
        double off = 0;
        for (int p = 0; p < m; ++p) for (int q = p + 1; q < m; ++q) off += A[(size_t)p * m + q] * A[(size_t)p * m + q];
        if (off < 1e-30) break;
        for (int p = 0; p < m; ++p) for (int q = p + 1; q < m; ++q) {
            const double apq = A[(size_t)p * m + q];
            if (std::fabs(apq) < 1e-300) continue;
            const double th = (A[(size_t)q * m + q] - A[(size_t)p * m + p]) / (2 * apq);
            const double t = (th >= 0 ? 1.0 : -1.0) / (std::fabs(th) + std::sqrt(th * th + 1));
            const double cs = 1 / std::sqrt(t * t + 1), sn = t * cs;
            for (int k = 0; k < m; ++k) {
                const double akp = A[(size_t)k * m + p], akq = A[(size_t)k * m + q];
                A[(size_t)k * m + p] = cs * akp - sn * akq; A[(size_t)k * m + q] = sn * akp + cs * akq;
            }
            for (int k = 0; k < m; ++k) {
                const double apk = A[(size_t)p * m + k], aqk = A[(size_t)q * m + k];
                A[(size_t)p * m + k] = cs * apk - sn * aqk; A[(size_t)q * m + k] = sn * apk + cs * aqk;
            }
        }
    }
    double mn = A[0];
    for (int i = 1; i < m; ++i) mn = std::min(mn, A[(size_t)i * m + i]);
    return mn;
}
// Choi matrix (input (x) output) of a PTM on k qubits: J = (1/d) sum_ab R_ab P_b^T (x) P_a
double ptm_min_choi_eig(const RM &R, int k) {
    const int d = 1 << k, d2 = d * d;
    CM J((size_t)d2 * d2, cd(0, 0));
    for (int a = 0; a < d2; ++a) for (int b = 0; b < d2; ++b) {
        const double w = R[(size_t)a * d2 + b] / d;
        if (w == 0.0) continue;
        CM Pa = pauli_k(k, a), Pb = pauli_k(k, b);
        for (int i = 0; i < d; ++i) for (int j = 0; j < d; ++j) for (int o = 0; o < d; ++o) for (int o2 = 0; o2 < d; ++o2)
            J[(size_t)(i * d + o) * d2 + (j * d + o2)] += w * Pb[(size_t)j * d + i] * Pa[(size_t)o * d + o2];
    }
    return min_eig_herm(J, d2);
}

// ------------------------------------------------------------------ bound op (engine input)
struct BOp {
    int32_t gate, l0, l1, p0, p1;  // local and physical qubits
    double a[3];
    uint32_t flags;
    double idle[2];
    uint64_t x, z;                 // PAULI_ROT masks (local bits, SV only)
};
bool is2q(int32_t g) { return g == HYQ_CX || g == HYQ_CZ || g == HYQ_ECR || g == HYQ_SWAP || g == HYQ_RZZ; }
int nang(int32_t g) {
    switch (g) {
        case HYQ_RX: case HYQ_RY: case HYQ_RZ: case HYQ_RZZ: case HYQ_PAULI_ROT: return 1;
        case HYQ_PRX: return 2;
        case HYQ_U3: return 3;
        default: return 0;
    }
}

// ------------------------------------------------------------------ PTM engine (seed/pauli_engine.cpp, blocked + SIMD)
typedef double vd __attribute__((vector_size(64)));
struct alignas(64) VD { vd v; };
const int W = 8;
struct POp { int kind, q[2]; std::vector<double> m; };  // kind 1: 16; kind 2: 16 src + 16 coef; kind 3: 256

void k_one(VD *x, uint64_t N, uint64_t s, const double *m) {
    const bool tp = m[0] == 1 && m[1] == 0 && m[2] == 0 && m[3] == 0;
    for (uint64_t h = 0; h < N; h += 4 * s)
        for (uint64_t i = h; i < h + s; ++i) {
            const vd a = x[i].v, b = x[i + s].v, c = x[i + 2 * s].v, d = x[i + 3 * s].v;
            if (!tp) x[i].v = m[0] * a + m[1] * b + m[2] * c + m[3] * d;
            for (int r = 1; r < 4; ++r) x[i + r * s].v = m[4 * r] * a + m[4 * r + 1] * b + m[4 * r + 2] * c + m[4 * r + 3] * d;
        }
}
template <bool Mono> void k_two(VD *x, uint64_t N, uint64_t s0, uint64_t s1, const double *m) {
    const uint64_t lo = std::min(s0, s1), hi = std::max(s0, s1);
    uint64_t off[16]; int src[16];
    for (int i = 0; i < 16; ++i) { off[i] = (uint64_t)(i & 3) * s0 + (uint64_t)(i >> 2) * s1; src[i] = Mono ? (int)m[i] : 0; }
    for (uint64_t h = 0; h < N; h += 4 * hi)
        for (uint64_t k = h; k < h + hi; k += 4 * lo)
            for (uint64_t i = k; i < k + lo; ++i) {
                vd t[16];
                for (int a = 0; a < 16; ++a) t[a] = x[i + off[a]].v;
                for (int a = 0; a < 16; ++a) {
                    if (Mono) x[i + off[a]].v = m[16 + a] * t[src[a]];
                    else { vd z = m[16 * a] * t[0]; for (int b = 1; b < 16; ++b) z += m[16 * a + b] * t[b]; x[i + off[a]].v = z; }
                }
            }
}
uint64_t deposit4(uint64_t x, const std::vector<int> &pos) {
    uint64_t y = 0;
    for (size_t b = 0; b < pos.size(); ++b) y |= ((x >> 2 * b) & 3ull) << 2 * pos[b];
    return y;
}
void run_group(double *v, int n, const std::vector<const POp *> &ops, const std::vector<int> &act, int nthreads) {
    const int k = (int)act.size();
    std::vector<int> out; std::vector<uint64_t> st(n, 0);
    for (int q = 0; q < n; ++q) if (std::find(act.begin(), act.end(), q) == act.end()) out.push_back(q);
    for (int i = 0; i < k; ++i) st[act[i]] = 1ull << 2 * i;
    const uint64_t K = 1ull << 2 * k, O = 1ull << 2 * (n - k);
    std::vector<uint64_t> in(K);
    for (uint64_t i = 0; i < K; ++i) in[i] = deposit4(i, act);
    (void)nthreads;
#ifdef _OPENMP
    const int nt = nthreads > 0 ? nthreads : omp_get_max_threads();
#pragma omp parallel num_threads(nt)
#endif
    {
        std::vector<VD> x(K);
        const long long OB = (long long)((O + W - 1) / W);
#ifdef _OPENMP
#pragma omp for schedule(static)
#endif
        for (long long ob = 0; ob < OB; ++ob) {
            const uint64_t o = (uint64_t)ob * W;
            const int w = (int)std::min<uint64_t>(W, O - o);
            uint64_t b[W];
            for (int l = 0; l < W; ++l) b[l] = deposit4(o + (uint64_t)(l < w ? l : 0), out);
            for (uint64_t i = 0; i < K; ++i) for (int l = 0; l < W; ++l) x[i].v[l] = v[in[i] | b[l]];
            for (const POp *g : ops) {
                if (g->kind == 1) k_one(x.data(), K, st[g->q[0]], g->m.data());
                else if (g->kind == 2) k_two<true>(x.data(), K, st[g->q[0]], st[g->q[1]], g->m.data());
                else k_two<false>(x.data(), K, st[g->q[0]], st[g->q[1]], g->m.data());
            }
            for (uint64_t i = 0; i < K; ++i) for (int l = 0; l < w; ++l) v[in[i] | b[l]] = x[i].v[l];
        }
    }
}
int ptm_run(double *v, int n, const std::vector<POp> &all, int kmax, int nthreads) {
    std::vector<const POp *> todo;
    for (const POp &g : all) todo.push_back(&g);
    const int k = std::max(std::min(kmax, n), std::min(2, n));
    int passes = 0;
    while (!todo.empty()) {
        std::vector<const POp *> now, later;
        std::vector<char> blocked(n, 0), used(n, 0);
        int cnt = 0;
        for (const POp *g : todo) {
            const int nr = g->kind == 1 ? 1 : 2; bool ok = true; int add = 0;
            for (int i = 0; i < nr; ++i) { ok = ok && !blocked[g->q[i]]; add += !used[g->q[i]]; }
            if (ok && cnt + add <= k) { for (int i = 0; i < nr; ++i) used[g->q[i]] = 1; cnt += add; now.push_back(g); }
            else { for (int i = 0; i < nr; ++i) blocked[g->q[i]] = 1; later.push_back(g); }
        }
        for (int q = n - 1; q >= 0 && cnt < k; --q) if (!used[q]) { used[q] = 1; ++cnt; }
        std::vector<int> act;
        for (int q = 0; q < n; ++q) if (used[q]) act.push_back(q);
        run_group(v, n, now, act, nthreads);
        todo.swap(later);
        ++passes;
    }
    return passes;
}

// ------------------------------------------------------------------ statevector-style dense kernel (SV and vec(rho))
void apply_dense(cd *v, int nbits, int k, const int *qs, const CM &M) {
    const int d = 1 << k;
    std::vector<uint64_t> off(d);
    uint64_t mask = 0;
    for (int i = 0; i < d; ++i) {
        uint64_t o = 0;
        for (int j = 0; j < k; ++j) if ((i >> j) & 1) o |= 1ull << qs[j];
        off[i] = o;
    }
    for (int j = 0; j < k; ++j) mask |= 1ull << qs[j];
    const uint64_t N = 1ull << nbits;
    std::vector<cd> t(d);
    for (uint64_t b = 0; b < N; ++b) {
        if (b & mask) continue;
        for (int i = 0; i < d; ++i) t[i] = v[b | off[i]];
        for (int i = 0; i < d; ++i) {
            cd s = 0;
            for (int j = 0; j < d; ++j) s += M[(size_t)i * d + j] * t[j];
            v[b | off[i]] = s;
        }
    }
}
int popc(uint64_t x) { int c = 0; while (x) { x &= x - 1; ++c; } return c; }
cd ipow(int k) { static const cd t[4] = {cd(1, 0), cd(0, 1), cd(-1, 0), cd(0, -1)}; return t[k & 3]; }
// exp(-i t/2 P) on a statevector, P = i^{|x&z|} X^x Z^z
void sv_pauli_rot(cd *v, int n, uint64_t x, uint64_t z, double t) {
    const uint64_t N = 1ull << n;
    const cd ph = ipow(popc(x & z));
    const double c = std::cos(t / 2), s = std::sin(t / 2);
    if (x == 0) {
        for (uint64_t b = 0; b < N; ++b) v[b] *= cd(c, 0) - cd(0, s) * ph * (double)((popc(z & b) & 1) ? -1 : 1);
        return;
    }
    const int hb = 63 - __builtin_clzll(x);
    for (uint64_t b = 0; b < N; ++b) {
        if ((b >> hb) & 1) continue;
        const uint64_t b2 = b ^ x;
        const cd pb = ph * (double)((popc(z & b) & 1) ? -1 : 1);    // P|b>  = pb |b2>
        const cd pb2 = ph * (double)((popc(z & b2) & 1) ? -1 : 1);  // P|b2> = pb2 |b>
        const cd vb = v[b], vb2 = v[b2];
        v[b] = c * vb - cd(0, s) * pb2 * vb2;
        v[b2] = c * vb2 - cd(0, s) * pb * vb;
    }
}

// ------------------------------------------------------------------ calibration
struct QCal { double pe, T1, T2, T2s, t1, p1, kap1, ru, rd; RM N1; };
struct PCal { int q0, q1; double t2, lam2, lamL, kap2; RM N16; };

// ------------------------------------------------------------------ compiled plan (noisy)
struct Plan {
    bool valid = false;
    uint64_t id = 0, has_tail = 0, tail_id = 0, inst = 0;
    int32_t fold = 0, nq = 0, np = 0;
    size_t nops_b = 0, nops_t = 0;
    int32_t nphys = 0, nlog = 0, nparams = 0;
    std::vector<int32_t> gate, q0, q1, ab, ptr, idx, layout;
    std::vector<uint32_t> flags;
    std::vector<double> idle, coef, off;
    std::vector<int> act, loc;
    uint64_t n2q = 0;
};

struct Impl {
    bool noisy = false;
    int32_t method = 0, nthreads = 0;
    uint64_t seed = 0;
    hyq_sim_options o;
    // hardware
    int32_t nq = 0, npairs = 0, vrz = 0;
    std::vector<int32_t> pairs;
    std::vector<QCal> qc;
    std::vector<PCal> pc;
    std::vector<double> gst1, gst2;
    RM V;  // over-rotation PTM
    CM Vu;
    hyq_compile_fn cb = nullptr;
    void *compiler = nullptr;
    std::string calib;  // sticky calibration error
    std::string err;
    std::vector<Plan> cache;
    size_t cache_next = 0;
    // reply storage
    std::vector<hyq_result> res;
    std::vector<std::vector<double>> mean, var, state;
    std::vector<std::vector<uint64_t>> keys, counts;
    hyq_reply reply;
    int32_t dbg[4] = {0, 0, 0, 0};
    hyq_gpu_ctx *gpu = nullptr;  // r021a: set only by hyq_sim_gpu_*_new; the state evolution then runs on the device
    Impl() = default;
    Impl(const Impl &) = delete;
    Impl &operator=(const Impl &) = delete;
    ~Impl() {
#ifdef HYQ_SIM_GPU_GLUE
        if (gpu) hyq_gpu_ctx_destroy(gpu);
#endif
    }
};
struct Sim { hyq_backend base; Impl *impl; };
static_assert(offsetof(Sim, base) == 0, "hyq_backend must sit at offset 0");

int fail(Impl *s, int code, const std::string &m) { s->err = m; return code; }
// a failed device call deep inside an engine: unwound to v_run / v_quote, reported with the device's message
struct GpuFail { int code; std::string msg; };
#ifdef HYQ_SIM_GPU_GLUE
void gchk(hyq_gpu_ctx *g, int rc) {
    if (rc < 0) throw GpuFail{rc, std::string("GPU: ") + hyq_gpu_ctx_error(g)};
}
#endif

int32_t pair_index(const Impl *s, int32_t a, int32_t b, bool *rev) {
    for (int32_t e = 0; e < s->npairs; ++e) {
        if (s->pairs[2 * e] == a && s->pairs[2 * e + 1] == b) { *rev = false; return e; }
        if (s->pairs[2 * e] == b && s->pairs[2 * e + 1] == a) { *rev = true; return e; }
    }
    return -1;
}
RM swap_digits16(const RM &R) {
    RM T(256);
    for (int a = 0; a < 16; ++a) for (int b = 0; b < 16; ++b) {
        const int as = (a >> 2) | ((a & 3) << 2), bs = (b >> 2) | ((b & 3) << 2);
        T[(size_t)as * 16 + bs] = R[(size_t)a * 16 + b];
    }
    return T;
}

// ------------------------------------------------------------------ circuit validation & binding
int check_circuit(Impl *s, const hyq_circuit *c, int maxq) {
    if (!c || c->nqubits < 1 || c->nqubits > maxq || c->nparams < 0 || (c->nops > 0 && !c->ops))
        return fail(s, HYQ_E_ARG, "nqubits must be in 1.." + std::to_string(maxq));
    for (size_t i = 0; i < c->nops; ++i) {
        const hyq_op &o = c->ops[i];
        if (o.gate < HYQ_H || o.gate > HYQ_PAULI_ROT) return fail(s, HYQ_E_ARG, "unknown gate id");
        if (o.gate == HYQ_PAULI_ROT) {
            if (c->nqubits < 64 && ((o.x | o.z) >> c->nqubits)) return fail(s, HYQ_E_ARG, "PAULI_ROT support out of range");
        } else {
            if (o.q[0] < 0 || o.q[0] >= c->nqubits) return fail(s, HYQ_E_ARG, "qubit out of range");
            if (is2q(o.gate) && (o.q[1] < 0 || o.q[1] >= c->nqubits || o.q[1] == o.q[0])) return fail(s, HYQ_E_ARG, "2Q qubit out of range");
        }
        for (int k = 0; k < nang(o.gate); ++k) {
            if (o.a[k].param >= c->nparams) return fail(s, HYQ_E_ARG, "angle param >= nparams");
            if (!std::isfinite(o.a[k].scale) || !std::isfinite(o.a[k].shift)) return fail(s, HYQ_E_ARG, "non-finite angle scale/shift");
        }
    }
    return HYQ_OK;
}
double bind_angle(const hyq_angle &a, const double *theta) { return (a.param >= 0 ? a.scale * theta[a.param] : 0.0) + a.shift; }

// logical circuit -> bound ops; lower PAULI_ROT for PTM / DM (basis change + CX ladder + RZ)
void push_g(std::vector<BOp> &out, int32_t g, int32_t q0, int32_t q1, double a0) {
    BOp b; std::memset(&b, 0, sizeof(b));
    b.gate = g; b.l0 = b.p0 = q0; b.l1 = b.p1 = q1; b.a[0] = a0;
    out.push_back(b);
}
void bind_logical(const hyq_circuit *c, const double *theta, bool lower_prot, std::vector<BOp> &out) {
    for (size_t i = 0; i < c->nops; ++i) {
        const hyq_op &o = c->ops[i];
        BOp b; std::memset(&b, 0, sizeof(b));
        b.gate = o.gate; b.l0 = b.p0 = o.q[0]; b.l1 = b.p1 = is2q(o.gate) ? o.q[1] : -1;
        for (int k = 0; k < nang(o.gate); ++k) b.a[k] = bind_angle(o.a[k], theta);
        if (o.gate == HYQ_PAULI_ROT) {
            b.x = o.x; b.z = o.z; b.l0 = b.p0 = 0;
            if (!lower_prot) { out.push_back(b); continue; }
            std::vector<int32_t> sup;
            for (int q = 0; q < c->nqubits && q < 64; ++q) if (((o.x | o.z) >> q) & 1ull) sup.push_back(q);
            if (sup.empty()) continue;
            for (int32_t q : sup) {
                const bool xb = (o.x >> q) & 1ull, zb = (o.z >> q) & 1ull;
                if (xb && !zb) push_g(out, HYQ_H, q, -1, 0);
                else if (xb && zb) { push_g(out, HYQ_SDG, q, -1, 0); push_g(out, HYQ_H, q, -1, 0); }
            }
            for (size_t k = 0; k + 1 < sup.size(); ++k) push_g(out, HYQ_CX, sup[k], sup[k + 1], 0);
            push_g(out, HYQ_RZ, sup.back(), -1, b.a[0]);
            for (size_t k = sup.size() - 1; k-- > 0;) push_g(out, HYQ_CX, sup[k], sup[k + 1], 0);
            for (int32_t q : sup) {
                const bool xb = (o.x >> q) & 1ull, zb = (o.z >> q) & 1ull;
                if (xb && !zb) push_g(out, HYQ_H, q, -1, 0);
                else if (xb && zb) { push_g(out, HYQ_H, q, -1, 0); push_g(out, HYQ_S, q, -1, 0); }
            }
            continue;
        }
        out.push_back(b);
    }
}

// ------------------------------------------------------------------ engines over bound ops
struct State {
    int kind = 0;  // HYQ_SIM_PTM_PAULI, DENSITY_MAT, SUPEROP_2N (same vec(rho) layout as DENSITY_MAT), NATIVE_SV
    int n = 0;
    std::vector<double> r;
    std::vector<cd> v;
    hyq_gpu_ctx *g = nullptr;  // r021a: the state lives on this device (r / v stay empty)
    std::map<uint64_t, double> zc;  // r021a: batched device Z-string expectations of this state (gpu_prefetch_z)
};

// --- PTM build (fusion) ---
void ptm_build(Impl *s, const std::vector<BOp> &ops, int n, bool noisy, bool twirl_exact, std::vector<POp> &out) {
    const bool fuse = !noisy || s->o.fuse_superops == 1;
    std::vector<RM> pend(n, rm_id(4));
    std::vector<char> has(n, 0);
    std::vector<int> last(n, -1);
    auto flush = [&](int w) {
        if (!has[w]) return;
        POp p; p.kind = 1; p.q[0] = w; p.q[1] = -1; p.m = pend[w];
        out.push_back(p); last[w] = (int)out.size() - 1;
        pend[w] = rm_id(4); has[w] = 0;
    };
    auto add1 = [&](int w, const RM &R) {
        pend[w] = rm_mul(R, pend[w], 4); has[w] = 1;
        if (!fuse) flush(w);
    };
    for (const BOp &b : ops) {
        const bool two = is2q(b.gate);
        if (noisy)
            for (int w = 0; w < (two ? 2 : 1); ++w) {
                const double tau = b.idle[w];
                if (tau > 0) {
                    const QCal &q = s->qc[w ? b.p1 : b.p0];
                    const double t2e = (b.flags & HYQ_OP_FLAG_DD_PULSE) ? q.T2 : q.T2s;
                    double u, d, c; composed_udc(tau, q.T1, t2e, q.pe, 0.0, HYQ_NOISE_DEPOL_FIRST, u, d, c);
                    add1(w ? b.l1 : b.l0, ptm_udc(u, d, c));
                }
            }
        int k; CM U = gate_unitary(b.gate, b.a, k);
        if (!two) {
            RM R = ptm_of_unitary(U, 1);
            if (noisy && !(b.gate == HYQ_RZ && s->vrz)) {
                if (s->o.overrot_axis != HYQ_OVERROT_NONE) R = rm_mul(s->V, R, 4);
                R = rm_mul(s->qc[b.p0].N1, R, 4);
            }
            add1(b.l0, R);
            continue;
        }
        flush(b.l0); flush(b.l1);
        RM G = ptm_of_unitary(U, 2), M = G;
        bool mono = false;
        if (noisy) {
            bool rev = false; const int32_t e = pair_index(s, b.p0, b.p1, &rev);
            RM N = rev ? swap_digits16(s->pc[e].N16) : s->pc[e].N16;
            if (twirl_exact && (b.flags & HYQ_OP_FLAG_TWIRL_2Q)) {
                RM Nd(256, 0.0);
                for (int i = 0; i < 16; ++i) Nd[(size_t)i * 17] = N[(size_t)i * 17];
                N = Nd;
            }
            M = rm_mul(N, G, 16);
        }
        double srcf[16], coef[16];
        mono = monomial(M, srcf, coef);
        POp p; p.q[0] = b.l0; p.q[1] = b.l1;
        if (mono) {
            const int j = last[b.l0];
            if (fuse && (!noisy || s->o.twirl_samples == 0) && j >= 0 && j == last[b.l1] && out[j].kind == 2 &&
                out[j].q[0] == b.l0 && out[j].q[1] == b.l1) {
                std::vector<double> &m = out[j].m;
                double ns[16], nc[16];
                for (int i = 0; i < 16; ++i) { const int si = (int)srcf[i]; ns[i] = m[si]; nc[i] = coef[i] * m[16 + si]; }
                for (int i = 0; i < 16; ++i) { m[i] = ns[i]; m[16 + i] = nc[i]; }
                continue;
            }
            p.kind = 2; p.m.assign(32, 0.0);
            for (int i = 0; i < 16; ++i) { p.m[i] = srcf[i]; p.m[16 + i] = coef[i]; }
        } else {
            p.kind = 3; p.m = M;
        }
        out.push_back(p); last[b.l0] = last[b.l1] = (int)out.size() - 1;
    }
    for (int w = 0; w < n; ++w) flush(w);
}

// --- density matrix (unfused referee) ---
void dm_unitary(std::vector<cd> &v, int n, const CM &U, int k, const int *qs) {
    const int d = 1 << k;
    CM Uc((size_t)d * d);
    for (size_t i = 0; i < Uc.size(); ++i) Uc[i] = std::conj(U[i]);
    int cq[2] = {qs[0] + n, k > 1 ? qs[1] + n : 0};
    apply_dense(v.data(), 2 * n, k, qs, U);
    apply_dense(v.data(), 2 * n, k, cq, Uc);
}
void dm_superop(std::vector<cd> &v, int n, const CM &S, int k, const int *qs) {
    int all[4];
    for (int j = 0; j < k; ++j) { all[j] = qs[j]; all[k + j] = qs[j] + n; }
    apply_dense(v.data(), 2 * n, 2 * k, all, S);
}
CM embed_kraus_2q(const CM &K1, int wire) { return wire == 0 ? cm_kron(K1, cm_id(2)) : cm_kron(cm_id(2), K1); }
std::vector<CM> embed_set(const std::vector<CM> &K, int wire) { std::vector<CM> r; for (const CM &k : K) r.push_back(embed_kraus_2q(k, wire)); return r; }

// relaxation-only parameters for duration tau; dac = exp(-tau/T1) - exp(-2 tau/t2) >= 0 (0 if t2 > 2 T1)
void relax_params(const QCal &q, double tau, double t2, double &u, double &d, double &dac, double &omc) {
    const double oma = -std::expm1(-tau / q.T1);
    omc = -std::expm1(-tau / t2);
    u = q.pe * oma; d = (1 - q.pe) * oma;
    // exp(-tau/T1) * (1 - exp(-tau (2/t2 - 1/T1))): the exponent is <= 0, so nothing overflows (r003 re-audit W2-1)
    const double rd = 2.0 / t2 - 1.0 / q.T1;
    dac = rd > 0.0 ? -std::exp(-tau / q.T1) * std::expm1(-tau * rd) : 0.0;
}

void dm_run(Impl *s, const std::vector<BOp> &ops, int n, bool noisy, bool twirl_exact, std::vector<cd> &v) {
    for (const BOp &b : ops) {
        const bool two = is2q(b.gate);
        if (noisy)
            for (int w = 0; w < (two ? 2 : 1); ++w) {
                const double tau = b.idle[w];
                if (tau > 0) {
                    const QCal &q = s->qc[w ? b.p1 : b.p0];
                    double u, d, c, omc; relax_params(q, tau, (b.flags & HYQ_OP_FLAG_DD_PULSE) ? q.T2 : q.T2s, u, d, c, omc);
                    int qq = w ? b.l1 : b.l0;
                    dm_superop(v, n, superop_of_kraus(kraus_relax(u, d, c, omc), 1), 1, &qq);
                }
            }
        int k; CM U = gate_unitary(b.gate, b.a, k);
        int qs[2] = {b.l0, b.l1};
        dm_unitary(v, n, U, k, qs);
        if (!noisy) continue;
        if (!two) {
            if (b.gate == HYQ_RZ && s->vrz) continue;
            const QCal &q = s->qc[b.p0];
            if (s->o.overrot_axis != HYQ_OVERROT_NONE) dm_unitary(v, n, s->Vu, 1, qs);
            CM S;
            if (s->o.noise_order == HYQ_NOISE_DIRECT_PTM) {
                RM R(s->gst1.begin() + 16 * (size_t)b.p0, s->gst1.begin() + 16 * (size_t)(b.p0 + 1));
                S = superop_of_ptm(R, 1);
            } else {
                double u, d, c, omc; relax_params(q, q.kap1 * q.t1, q.T2, u, d, c, omc);
                CM Sr = superop_of_kraus(kraus_relax(u, d, c, omc), 1), Sd = superop_of_kraus(kraus_depol(1, q.p1), 1);
                S = s->o.noise_order == HYQ_NOISE_THERMAL_FIRST ? cm_mul(Sd, Sr, 4) : cm_mul(Sr, Sd, 4);
            }
            dm_superop(v, n, S, 1, qs);
            continue;
        }
        bool rev = false; const int32_t e = pair_index(s, b.p0, b.p1, &rev);
        const PCal &p = s->pc[e];
        CM S;
        if (s->o.noise_order == HYQ_NOISE_DIRECT_PTM) {
            RM R(s->gst2.begin() + 256 * (size_t)e, s->gst2.begin() + 256 * (size_t)(e + 1));
            S = superop_of_ptm(rev ? swap_digits16(R) : R, 2);
        } else {
            // wires in op orientation: local wire 0 = b.p0
            const QCal &q0 = s->qc[b.p0], &q1 = s->qc[b.p1];
            double u0, d0, c0, w0, u1, d1, c1, w1;
            relax_params(q0, p.kap2 * p.t2, q0.T2, u0, d0, c0, w0);
            relax_params(q1, p.kap2 * p.t2, q1.T2, u1, d1, c1, w1);
            CM R0 = superop_of_kraus(embed_set(kraus_relax(u0, d0, c0, w0), 0), 2);
            CM R1 = superop_of_kraus(embed_set(kraus_relax(u1, d1, c1, w1), 1), 2);
            CM Rr = cm_mul(R1, R0, 16);
            CM D;
            if (s->o.two_q_noise_model == HYQ_2Q_LOCAL_DEPOL) {
                const double pl = 1.0 - p.lamL;
                D = cm_mul(superop_of_kraus(embed_set(kraus_depol(1, pl), 1), 2), superop_of_kraus(embed_set(kraus_depol(1, pl), 0), 2), 16);
            } else {
                D = superop_of_kraus(kraus_depol(2, 1.0 - p.lam2), 2);
            }
            S = s->o.noise_order == HYQ_NOISE_THERMAL_FIRST ? cm_mul(D, Rr, 16) : cm_mul(Rr, D, 16);
        }
        if (twirl_exact && (b.flags & HYQ_OP_FLAG_TWIRL_2Q)) S = twirl_superop(S);
        dm_superop(v, n, S, 2, qs);
    }
}

// --- 2n-qubit superoperator engine (r013) ---
#include "superop_2n.hpp"

bool is_rho(int kind) { return kind == HYQ_SIM_DENSITY_MAT || kind == HYQ_SIM_SUPEROP_2N; }

void sv_run(const std::vector<BOp> &ops, int n, std::vector<cd> &v) {
    for (const BOp &b : ops) {
        if (b.gate == HYQ_PAULI_ROT) { sv_pauli_rot(v.data(), n, b.x, b.z, b.a[0]); continue; }
        int k; CM U = gate_unitary(b.gate, b.a, k);
        int qs[2] = {b.l0, b.l1};
        apply_dense(v.data(), n, k, qs, U);
    }
}

// expectation of Pauli (local masks) in the state
double expect(const State &st, uint64_t x, uint64_t z) {
#ifdef HYQ_SIM_GPU_GLUE
    if (st.g) {
        if (x == 0) { const auto f = st.zc.find(z); if (f != st.zc.end()) return f->second; }
        double val = 0.0; gchk(st.g, hyq_gpu_expect(st.g, x, z, &val)); return val;
    }
#endif
    if (st.kind == HYQ_SIM_PTM_PAULI) {
        uint64_t idx = 0;
        for (int l = 0; l < st.n; ++l) {
            const int xb = (x >> l) & 1, zb = (z >> l) & 1;
            const uint64_t dgt = xb && zb ? 2 : xb ? 1 : zb ? 3 : 0;
            idx |= dgt << (2 * l);
        }
        return st.r[idx];
    }
    const cd ph = ipow(popc(x & z));
    const uint64_t N = 1ull << st.n;
    cd acc = 0;
    for (uint64_t c = 0; c < N; ++c) {
        const double sg = (popc(z & c) & 1) ? -1.0 : 1.0;
        if (is_rho(st.kind)) acc += sg * st.v[c + ((c ^ x) << st.n)];                          // rho[c][c^x]
        else acc += std::conj(st.v[c ^ x]) * sg * st.v[c];
    }
    return (ph * acc).real();
}

// ------------------------------------------------------------------ per-item evaluation
struct Ctx {
    int nl = 0;                      // logical qubits
    std::vector<int> lmap;           // logical -> local
    std::vector<double> g, h, ru, rd;  // readout per logical
};

// readout-dressed <P>: qubits with h == 0 always stay in the expanded support T (weight g); only the "free"
// qubits (h != 0) are enumerated, 2^free subsets instead of 2^|supp| (r003 polemos #7)
// calls f(w, lx, lz) for every readout-expanded local Pauli of (x, z) with weight w != 0, in a fixed order
template <class F> bool ro_expand(const Ctx &cx, uint64_t x, uint64_t z, F f) {
    const uint64_t S = x | z;
    std::vector<int> fr;
    uint64_t must = 0;
    double wm = 1.0;
    for (int k = 0; k < cx.nl; ++k) {
        if (!((S >> k) & 1ull)) continue;
        if (cx.h[k] == 0.0) { must |= 1ull << k; wm *= cx.g[k]; } else fr.push_back(k);
    }
    const int m = (int)fr.size();
    if (m >= 63) return false;  // unreachable: readout-dressed simulation is limited to <= 26 qubits
    for (uint64_t t = 0; t < (1ull << m); ++t) {
        uint64_t T = must; double w = wm;
        for (int j = 0; j < m; ++j) {
            if ((t >> j) & 1) { T |= 1ull << fr[j]; w *= cx.g[fr[j]]; }
            else w *= cx.h[fr[j]];
        }
        if (w == 0.0) continue;
        uint64_t lx = 0, lz = 0;
        for (int k = 0; k < cx.nl; ++k) if ((T >> k) & 1ull) {
            if ((x >> k) & 1ull) lx |= 1ull << cx.lmap[k];
            if ((z >> k) & 1ull) lz |= 1ull << cx.lmap[k];
        }
        f(w, lx, lz);
    }
    return true;
}
double expect_ro(const State &st, const Ctx &cx, uint64_t x, uint64_t z) {
    double tot = 0.0;
    if (!ro_expand(cx, x, z, [&](double w, uint64_t lx, uint64_t lz) { tot += w * expect(st, lx, lz); })) return std::nan("");
    return tot;
}
#ifdef HYQ_SIM_GPU_GLUE
// r021a: every Z-only string an AVERAGES item will ask expect() for, in batched device passes (32 strings per read of
// the state) instead of one full-state reduction per string
void gpu_prefetch_z(State &st, const Ctx &cx, const hyq_item &it) {
    st.zc.clear();
    if (!st.g || (st.kind != HYQ_SIM_NATIVE_SV && st.kind != HYQ_SIM_SUPEROP_2N)) return;
    std::vector<uint64_t> zs;
    for (size_t j = 0; j < it.nobs; ++j)
        for (size_t t = 0; t < it.obs[j].nterms; ++t) {
            const hyq_pauli &p = it.obs[j].terms[t];
            if (p.x) continue;
            ro_expand(cx, 0, p.z, [&](double, uint64_t, uint64_t lz) { if (st.zc.emplace(lz, 0.0).second) zs.push_back(lz); });
        }
    if (zs.empty()) return;
    std::vector<double> val(zs.size());
    gchk(st.g, hyq_gpu_expect_z(st.g, zs.data(), zs.size(), val.data()));
    for (size_t j = 0; j < zs.size(); ++j) st.zc[zs[j]] = val[j];
}
#endif

std::vector<double> probs_ro(const State &st, const Ctx &cx) {
    const int nl = cx.nl;
    const uint64_t L = 1ull << nl;
    std::vector<double> p(L, 0.0);
    std::vector<double> gv;  // r021a: device readout (<= 2^13 doubles) replacing st.r / the diagonal of st.v
    if (st.kind == HYQ_SIM_PTM_PAULI) {
        std::vector<double> val(L);
        std::vector<uint64_t> gix;
        for (uint64_t sub = 0; sub < L; ++sub) {
            uint64_t idx = 0;
            for (int k = 0; k < nl; ++k) if ((sub >> k) & 1ull) idx |= 3ull << (2 * cx.lmap[k]);
            if (st.g) gix.push_back(idx); else val[sub] = st.r[idx];
        }
#ifdef HYQ_SIM_GPU_GLUE
        if (st.g) gchk(st.g, hyq_gpu_gather(st.g, gix.data(), gix.size(), val.data()));
#endif
        for (int k = 0; k < nl; ++k) {
            const uint64_t bit = 1ull << k;
            for (uint64_t sub = 0; sub < L; ++sub) if (sub & bit) val[sub] = cx.g[k] * val[sub] + cx.h[k] * val[sub ^ bit];
        }
        for (uint64_t len = 1; len < L; len <<= 1)
            for (uint64_t i = 0; i < L; i += 2 * len)
                for (uint64_t j = i; j < i + len; ++j) { const double a = val[j], b = val[j + len]; val[j] = a + b; val[j + len] = a - b; }
        for (uint64_t b = 0; b < L; ++b) p[b] = val[b] / (double)L;
        return p;
    }
    const uint64_t N = 1ull << st.n;
    if (st.g) {
        if (!is_rho(st.kind)) throw GpuFail{HYQ_E_BACKEND, "GPU NATIVE_SV outcomes are drawn by the device sampler"};
#ifdef HYQ_SIM_GPU_GLUE
        std::vector<uint64_t> gix(N);
        for (uint64_t c = 0; c < N; ++c) gix[c] = c;
        gv.resize(N);
        gchk(st.g, hyq_gpu_gather(st.g, gix.data(), N, gv.data()));
#endif
    }
    for (uint64_t c = 0; c < N; ++c) {
        const double pc = st.g ? gv[c] : is_rho(st.kind) ? st.v[c + (c << st.n)].real() : std::norm(st.v[c]);
        uint64_t b = 0;
        for (int k = 0; k < nl; ++k) if ((c >> cx.lmap[k]) & 1ull) b |= 1ull << k;
        p[b] += pc;
    }
    for (int k = 0; k < nl; ++k) {
        const uint64_t bit = 1ull << k;
        if (cx.ru[k] == 0.0 && cx.rd[k] == 0.0) continue;
        for (uint64_t b = 0; b < L; ++b) if (!(b & bit)) {
            const double p0 = p[b], p1 = p[b | bit];
            p[b] = (1 - cx.ru[k]) * p0 + cx.rd[k] * p1;
            p[b | bit] = cx.ru[k] * p0 + (1 - cx.rd[k]) * p1;
        }
    }
    return p;
}

struct Sampler {
    std::vector<double> cdf;
    explicit Sampler(const std::vector<double> &p) : cdf(p.size()) {
        double acc = 0;
        for (size_t i = 0; i < p.size(); ++i) { acc += std::max(0.0, p[i]); cdf[i] = acc; }
        for (double &c : cdf) c /= acc > 0 ? acc : 1.0;
    }
    uint64_t draw(double u) const {
        size_t i = (size_t)(std::upper_bound(cdf.begin(), cdf.end(), u) - cdf.begin());
        return i >= cdf.size() ? cdf.size() - 1 : i;
    }
};

// ------------------------------------------------------------------ request validation
int check_item(Impl *s, const hyq_item &it, int maxq) {
    int st = check_circuit(s, it.circuit, maxq);
    if (st < 0) return st;
    if (it.circuit->nparams > 0 && !it.theta) return fail(s, HYQ_E_ARG, "theta is NULL");
    for (int32_t k = 0; k < it.circuit->nparams; ++k)
        if (!std::isfinite(it.theta[k])) return fail(s, HYQ_E_ARG, "non-finite theta");
    if (it.tail) {
        if (it.tail->nparams != 0 || it.tail->nqubits != it.circuit->nqubits) return fail(s, HYQ_E_ARG, "tail must be parameter-free with circuit->nqubits");
        if ((st = check_circuit(s, it.tail, maxq)) < 0) return st;
    }
    if (it.fold < 1 || (it.fold & 1) == 0) return fail(s, HYQ_E_ARG, "fold=" + std::to_string(it.fold) + " must be positive odd");
    if (it.kind != HYQ_AVERAGES && it.kind != HYQ_COUNTS && it.kind != HYQ_EXACT_STATE)
        return fail(s, HYQ_E_UNSUPPORTED, "unsupported request kind " + std::to_string(it.kind));
    if (s->method == HYQ_SIM_TRAJECTORIES && it.shots == 0) return fail(s, HYQ_E_UNSUPPORTED, "HYQ_SIM_TRAJECTORIES samples trajectories: shots == 0 (exact moments) is unsupported");
    if (it.kind == HYQ_COUNTS && it.shots == 0) return fail(s, HYQ_E_ARG, "HYQ_COUNTS requires shots > 0");
    if (it.shots > MAX_SHOTS) return fail(s, HYQ_E_ARG, "shots=" + std::to_string(it.shots) + " exceeds the per-item cap 2^32");
    if (it.kind == HYQ_EXACT_STATE && s->noisy) return fail(s, HYQ_E_UNSUPPORTED, "HYQ_EXACT_STATE is unavailable on a noisy simulator");
    if (it.kind == HYQ_EXACT_STATE && s->method != HYQ_SIM_NATIVE_SV) return fail(s, HYQ_E_UNSUPPORTED, "HYQ_EXACT_STATE requires HYQ_SIM_NATIVE_SV");
    if (it.kind == HYQ_AVERAGES) {
        if (it.nobs > 0 && !it.obs) return fail(s, HYQ_E_ARG, "obs is NULL");
        for (size_t j = 0; j < it.nobs; ++j) {
            const hyq_observable &ob = it.obs[j];
            if (ob.nterms > 0 && !ob.terms) return fail(s, HYQ_E_ARG, "observable terms NULL");
            for (size_t t = 0; t < ob.nterms; ++t) {
                const uint64_t sup = ob.terms[t].x | ob.terms[t].z;
                if (it.circuit->nqubits < 64 && (sup >> it.circuit->nqubits)) {
                    char b[96]; std::snprintf(b, sizeof(b), "observable Pauli support 0x%llx out of range for %d qubits", (unsigned long long)sup, (int)it.circuit->nqubits);
                    return fail(s, HYQ_E_ARG, b);
                }
                if (!std::isfinite(ob.terms[t].coeff)) return fail(s, HYQ_E_ARG, "non-finite observable coefficient");
            }
        }
    }
    return HYQ_OK;
}

uint64_t count2q_logical(const hyq_circuit *c) {
    uint64_t n = 0;
    if (!c) return 0;
    for (size_t i = 0; i < c->nops; ++i) {
        const hyq_op &o = c->ops[i];
        if (is2q(o.gate)) ++n;
        else if (o.gate == HYQ_PAULI_ROT) { const int w = popc(o.x | o.z); if (w > 1) n += 2 * (uint64_t)(w - 1); }
    }
    return n;
}

// ------------------------------------------------------------------ noisy plan (compile + cache)
int get_plan(Impl *s, const hyq_item &it, uint64_t inst, const Plan **out) {
    const hyq_circuit *b = it.circuit, *t = it.tail;
    for (const Plan &p : s->cache)
        if (p.valid && p.id == b->id && p.has_tail == (t ? 1u : 0u) && p.tail_id == (t ? t->id : 0) && p.fold == it.fold && p.inst == inst &&
            p.nq == b->nqubits && p.np == b->nparams && p.nops_b == b->nops && p.nops_t == (t ? t->nops : 0)) { *out = &p; return HYQ_OK; }
    const hyq_native *nat = nullptr;
    const int st = s->cb(s->compiler, b, t, it.fold, inst, &nat);
    if (st < 0 || !nat) return fail(s, st < 0 ? st : HYQ_E_BACKEND, "compile_cb failed (" + std::to_string(st) + ")");
    // validate compiled output against the calibrated device
    if (nat->nphysical < 1 || nat->nphysical > s->nq || nat->nlogical != b->nqubits || nat->nlogical > nat->nphysical ||
        nat->nparams != b->nparams || !nat->layout || nat->nangles < 0)
        return fail(s, HYQ_E_BACKEND, "compiled native shape mismatch");
    if (nat->nops > 0 && (!nat->gate || !nat->q0 || !nat->q1 || !nat->ang_base || !nat->op_flags)) return fail(s, HYQ_E_BACKEND, "compiled native arrays NULL");
    Plan p;
    p.valid = true; p.id = b->id; p.has_tail = t ? 1 : 0; p.tail_id = t ? t->id : 0; p.fold = it.fold; p.inst = inst;
    p.nq = b->nqubits; p.np = b->nparams; p.nops_b = b->nops; p.nops_t = t ? t->nops : 0;
    p.nphys = nat->nphysical; p.nlog = nat->nlogical; p.nparams = nat->nparams;
    const size_t n = nat->nops;
    p.gate.assign(nat->gate, nat->gate + n); p.q0.assign(nat->q0, nat->q0 + n); p.q1.assign(nat->q1, nat->q1 + n);
    p.ab.assign(nat->ang_base, nat->ang_base + n); p.flags.assign(nat->op_flags, nat->op_flags + n);
    p.idle.assign(2 * n, 0.0);
    if (nat->idle_before) p.idle.assign(nat->idle_before, nat->idle_before + 2 * n);
    if (nat->nangles > 0) {
        if (!nat->ptr || !nat->off) return fail(s, HYQ_E_BACKEND, "compiled native angle arrays NULL");
        p.ptr.assign(nat->ptr, nat->ptr + nat->nangles + 1); p.off.assign(nat->off, nat->off + nat->nangles);
        // CSR shape: ptr[0] == 0 and non-decreasing (r003 polemos P05)
        if (p.ptr[0] != 0) return fail(s, HYQ_E_BACKEND, "compiled native CSR ptr[0] != 0");
        for (size_t a = 0; a + 1 < p.ptr.size(); ++a)
            if (p.ptr[a + 1] < p.ptr[a]) return fail(s, HYQ_E_BACKEND, "compiled native CSR ptr not monotone");
        const int32_t nt = p.ptr.back();
        if (nt > 0 && (!nat->idx || !nat->coef)) return fail(s, HYQ_E_BACKEND, "compiled native CSR invalid");
        p.idx.assign(nat->idx, nat->idx + nt); p.coef.assign(nat->coef, nat->coef + nt);
        for (int32_t k : p.idx) if (k < 0 || k >= p.nparams) return fail(s, HYQ_E_BACKEND, "compiled native param index out of range");
        for (double v : p.off) if (!std::isfinite(v)) return fail(s, HYQ_E_BACKEND, "compiled native angle offset non-finite");
        for (double v : p.coef) if (!std::isfinite(v)) return fail(s, HYQ_E_BACKEND, "compiled native angle coefficient non-finite");
    } else p.ptr.assign(1, 0);
    p.layout.assign(nat->layout, nat->layout + nat->nlogical);
    std::vector<char> used(p.nphys, 0);
    for (size_t i = 0; i < n; ++i) {
        const int32_t g = p.gate[i];
        if (g < HYQ_H || g >= HYQ_PAULI_ROT) return fail(s, HYQ_E_BACKEND, "compiled native has a non-native gate");
        if (p.q0[i] < 0 || p.q0[i] >= p.nphys) return fail(s, HYQ_E_BACKEND, "compiled native qubit out of range");
        used[p.q0[i]] = 1;
        if (is2q(g)) {
            bool rev;
            if (p.q1[i] < 0 || p.q1[i] >= p.nphys || pair_index(s, p.q0[i], p.q1[i], &rev) < 0)
                return fail(s, HYQ_E_BACKEND, "compiled 2Q op on an uncalibrated pair");
            used[p.q1[i]] = 1; ++p.n2q;
        }
        const int na = nang(g);
        if (na > 0 && (p.ab[i] < 0 || p.ab[i] > nat->nangles - na)) return fail(s, HYQ_E_BACKEND, "compiled native ang_base out of range");  // no int32 overflow (W2-2)
        if (!std::isfinite(p.idle[2 * i]) || !std::isfinite(p.idle[2 * i + 1]) || p.idle[2 * i] < 0 || p.idle[2 * i + 1] < 0)
            return fail(s, HYQ_E_BACKEND, "compiled native idle_before invalid");
    }
    {
        std::vector<char> seen(p.nphys, 0);  // the layout must be injective (distinct physical qubits)
        for (int32_t l : p.layout) {
            if (l < 0 || l >= p.nphys) return fail(s, HYQ_E_BACKEND, "compiled layout out of range");
            if (seen[l]) return fail(s, HYQ_E_BACKEND, "compiled layout not injective (physical qubit " + std::to_string(l) + " repeated)");
            seen[l] = 1; used[l] = 1;
        }
    }
    p.loc.assign(p.nphys, -1);
    for (int32_t q = 0; q < p.nphys; ++q) if (used[q]) { p.loc[q] = (int)p.act.size(); p.act.push_back(q); }
    const int lim = s->method == HYQ_SIM_DENSITY_MAT ? MAX_DM_Q : s->method == HYQ_SIM_SUPEROP_2N ? MAX_SUPEROP_Q
                  : s->method == HYQ_SIM_TRAJECTORIES ? MAX_TRAJ_Q : MAX_PTM_Q;
    if ((int)p.act.size() > lim) return fail(s, HYQ_E_UNSUPPORTED, "too many active qubits for this method (" + std::to_string(p.act.size()) + ")");
    if (s->cache.size() < 64) { s->cache.push_back(std::move(p)); *out = &s->cache.back(); }
    else { s->cache[s->cache_next] = std::move(p); *out = &s->cache[s->cache_next]; s->cache_next = (s->cache_next + 1) % 64; }
    return HYQ_OK;
}

void bind_plan(const Plan &p, const double *theta, std::vector<BOp> &out) {
    out.clear();
    for (size_t i = 0; i < p.gate.size(); ++i) {
        BOp b; std::memset(&b, 0, sizeof(b));
        b.gate = p.gate[i]; b.p0 = p.q0[i]; b.l0 = p.loc[b.p0];
        b.p1 = is2q(b.gate) ? p.q1[i] : -1; b.l1 = b.p1 >= 0 ? p.loc[b.p1] : -1;
        b.flags = p.flags[i]; b.idle[0] = p.idle[2 * i]; b.idle[1] = p.idle[2 * i + 1];
        for (int k = 0; k < nang(b.gate); ++k) {
            const int32_t ai = p.ab[i] + k;
            double v = p.off[ai];
            for (int32_t t = p.ptr[ai]; t < p.ptr[ai + 1]; ++t) v += p.coef[t] * theta[p.idx[t]];
            b.a[k] = v;
        }
        out.push_back(b);
    }
}

// twirl instance keyed on (seed, request id, item index, circuit, tail, fold, sample): every request draws fresh
// twirls (traps.md #8), and quote() / run() of the same request compile the same instances
// r021a polemos BLOCKER-01: every twirl instance of an item must compile onto the same active physical qubits and the
// same logical layout as instance 0, else the per-instance states (or trajectory plans) would be summed in misaligned
// bases, and the instance-0-sized accumulators overrun. A compile_fn that varies them is rejected with HYQ_E_BACKEND.
struct TwirlShape {
    std::vector<int> act;
    std::vector<int32_t> layout;
    void take(const Plan &p) { act = p.act; layout = p.layout; }
    bool same(const Plan &p) const { return p.act == act && p.layout == layout; }
};
const char *const TWIRL_SHAPE_MSG = "twirl instances disagree on the active qubits or the layout";
uint64_t twirl_inst(const Impl *s, uint64_t req_id, size_t item_idx, const hyq_item &it, int32_t sample) {
    const uint64_t h = key4(s->seed ^ 0x7717u, it.circuit->id, (it.tail ? it.tail->id : 0) ^ ((uint64_t)it.fold << 48), (uint64_t)sample);
    return 1 + (key4(h, req_id, (uint64_t)item_idx, 0x7177u) & 0x7fffffffffffffffULL);
}

#ifdef HYQ_SIM_GPU_GLUE
// ------------------------------------------------------------------ r021a: device engines over the host-built plans
// NATIVE_SV: the CPU sv_run op list (gate_unitary matrices, PAULI_ROT unlowered), fused below
// NATIVE_SV on the device with host-side gate fusion. A dense full-state pass at 26Q is FP64-throughput bound on
// consumer GPUs (1/64-rate FP64) while a diagonal pass is memory bound, so the plan minimises dense passes: every 1Q
// gate is held as a pending 2x2 per qubit and multiplied into the next 2Q unitary on that qubit (U * (Pa (x) Pb));
// a diagonal 2Q gate (CZ, RZZ, ...) keeps its diagonal form by pushing a non-diagonal pending back into the previous
// dense op on that qubit when there is one (every op emitted since acts on other qubits, so the product commutes);
// consecutive 2Q gates on the same pair merge; a Pauli rotation flushes the pendings on its support; leftovers flush at
// the end. The device takes a diagonal fast path for exact-zero off-diagonals. Amplitudes match the unfused CPU engine
// to rounding (G2 <= 1e-12).
void gpu_sv(Impl *s, const std::vector<BOp> &ops, int n) {
    typedef std::complex<double> cd;
    std::vector<hyq_gpu_svop> g;
    g.reserve(ops.size());
    std::vector<std::array<cd, 4>> pend((size_t)n);
    std::vector<char> has((size_t)n, 0);
    std::vector<long> last((size_t)n, -1);  // index in g of the last op touching each qubit
    auto put = [](hyq_gpu_svop &o, const cd *m, int cnt) {
        for (int x = 0; x < cnt; ++x) { o.m[2 * x] = m[x].real(); o.m[2 * x + 1] = m[x].imag(); }
    };
    auto get = [](const hyq_gpu_svop &o, cd *m, int cnt) { for (int x = 0; x < cnt; ++x) m[x] = cd(o.m[2 * x], o.m[2 * x + 1]); };
    auto diag4 = [](const cd *m) {
        for (int r = 0; r < 4; ++r) for (int c = 0; c < 4; ++c) if (r != c && m[4 * r + c] != cd(0)) return false;
        return true;
    };
    auto diag2 = [](const cd *m) { return m[1] == cd(0) && m[2] == cd(0); };
    auto mul4 = [](const cd *A, const cd *B, cd *R) {
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 4; ++c) {
                cd acc = 0;
                for (int t = 0; t < 4; ++t) acc += A[4 * r + t] * B[4 * t + c];
                R[4 * r + c] = acc;
            }
    };
    auto mul2 = [](const cd *A, const cd *B, cd *R) {  // R = A * B (2x2), R may alias neither
        for (int r = 0; r < 2; ++r) for (int c = 0; c < 2; ++c) R[2 * r + c] = A[2 * r] * B[c] + A[2 * r + 1] * B[2 + c];
    };
    // 4x4 of P acting on index bit `slot` (0: q0, 1: q1) of a 2Q op
    auto lift = [](const cd *P, int slot, cd *K) {
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 4; ++c) {
                const int rs = slot ? r >> 1 : r & 1, cs = slot ? c >> 1 : c & 1, ro = slot ? r & 1 : r >> 1, co = slot ? c & 1 : c >> 1;
                K[4 * r + c] = ro == co ? P[2 * rs + cs] : cd(0);
            }
    };
    auto flush = [&](int q) {
        if (!has[(size_t)q]) return;
        hyq_gpu_svop o; std::memset(&o, 0, sizeof(o));
        o.k = 1; o.q0 = q; o.q1 = -1; put(o, pend[(size_t)q].data(), 4);
        last[(size_t)q] = (long)g.size();
        g.push_back(o); has[(size_t)q] = 0;
    };
    // fold the pending 2x2 on q into the previous op touching q, if that op is a dense matrix op
    auto push_back_pending = [&](int q) {
        const long ix = last[(size_t)q];
        if (ix < 0) return false;
        hyq_gpu_svop &o = g[(size_t)ix];
        const cd *P = pend[(size_t)q].data();
        if (o.k == 1) {
            cd G[4], R[4]; get(o, G, 4);
            mul2(P, G, R); put(o, R, 4);
        } else if (o.k == 2) {
            cd G[16], K[16], R[16]; get(o, G, 16);
            if (diag4(G)) return false;
            lift(P, o.q0 == q ? 0 : 1, K); mul4(K, G, R); put(o, R, 16);
        } else return false;
        has[(size_t)q] = 0;
        return true;
    };
    for (const BOp &b : ops) {
        if (b.gate == HYQ_PAULI_ROT) {
            for (int q = 0; q < n; ++q) if (((b.x | b.z) >> q) & 1ull) flush(q);
            hyq_gpu_svop o; std::memset(&o, 0, sizeof(o));
            o.k = 0; o.x = b.x; o.z = b.z; o.m[0] = b.a[0]; o.q0 = o.q1 = -1;
            for (int q = 0; q < n; ++q) if (((b.x | b.z) >> q) & 1ull) last[(size_t)q] = (long)g.size();
            g.push_back(o);
            continue;
        }
        int k; const CM U = gate_unitary(b.gate, b.a, k);
        if (k == 1) {
            std::array<cd, 4> &P = pend[(size_t)b.l0];
            if (!has[(size_t)b.l0]) { for (int x = 0; x < 4; ++x) P[x] = U[(size_t)x]; has[(size_t)b.l0] = 1; continue; }
            const std::array<cd, 4> Q = P;
            mul2(U.data(), Q.data(), P.data());
            continue;
        }
        const int a = b.l0, c1 = b.l1;
        if (diag4(U.data()))
            for (const int q : {a, c1})
                if (has[(size_t)q] && !diag2(pend[(size_t)q].data())) push_back_pending(q);
        // 2Q on index j = bit(l0) + 2 bit(l1): M = U * (P_l0 (x) P_l1)
        static const cd I2[4] = {cd(1), cd(0), cd(0), cd(1)};
        const cd *Pa = has[(size_t)a] ? pend[(size_t)a].data() : I2, *Pb = has[(size_t)c1] ? pend[(size_t)c1].data() : I2;
        cd K[16], M[16];
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 4; ++c) K[4 * r + c] = Pa[2 * (r & 1) + (c & 1)] * Pb[2 * (r >> 1) + (c >> 1)];
        mul4(U.data(), K, M);
        has[(size_t)a] = has[(size_t)c1] = 0;
        if (!g.empty() && g.back().k == 2 && ((g.back().q0 == a && g.back().q1 == c1) || (g.back().q0 == c1 && g.back().q1 == a))) {
            cd L[16], R[16];
            get(g.back(), L, 16);
            if (g.back().q0 == c1) {  // re-express the previous 4x4 in this gate's (l0, l1) index order
                static const int sw[4] = {0, 2, 1, 3};
                cd T[16];
                for (int r = 0; r < 4; ++r) for (int c = 0; c < 4; ++c) T[4 * r + c] = L[4 * sw[r] + sw[c]];
                for (int x = 0; x < 16; ++x) L[x] = T[x];
            }
            mul4(M, L, R);
            hyq_gpu_svop &o = g.back();
            o.q0 = a; o.q1 = c1; put(o, R, 16);
            continue;
        }
        hyq_gpu_svop o; std::memset(&o, 0, sizeof(o));
        o.k = 2; o.q0 = a; o.q1 = c1; put(o, M, 16);
        last[(size_t)a] = last[(size_t)c1] = (long)g.size();
        g.push_back(o);
    }
    for (int q = 0; q < n; ++q) flush(q);
    // pair each diagonal 2Q op with the nearest dense 2Q pass on disjoint qubits it commutes to (every op in between
    // acts on other qubits): one FP64-bound pass instead of that pass plus a memory-bound one
    const size_t G = g.size();
    std::vector<char> dead(G, 0);
    auto touch = [&](size_t j) {
        const hyq_gpu_svop &o = g[j];
        if (o.k == 0) return o.x | o.z;
        uint64_t m = 1ull << o.q0;
        if (o.k >= 2) m |= 1ull << o.q1;
        if (o.k == 3) m |= (1ull << o.p0) | (1ull << o.p1);
        return m;
    };
    auto kind2 = [&](size_t j) {  // 0: other, 1: diagonal 2Q, 2: dense 2Q (unpaired)
        if (g[j].k != 2) return 0;
        cd M[16]; get(g[j], M, 16);
        return diag4(M) ? 1 : 2;
    };
    for (size_t i = 0; i < G; ++i) {
        if (kind2(i) != 1) continue;
        const uint64_t dm = touch(i);
        long tgt = -1;
        for (long j = (long)i - 1, steps = 0; j >= 0 && steps < 64; --j) {
            if (dead[(size_t)j]) continue;
            ++steps;
            if (touch((size_t)j) & dm) break;
            if (kind2((size_t)j) == 2) { tgt = j; break; }
        }
        for (size_t j = i + 1, steps = 0; tgt < 0 && j < G && steps < 64; ++j) {
            if (dead[j]) continue;
            ++steps;
            if (touch(j) & dm) break;
            if (kind2(j) == 2) { tgt = (long)j; break; }
        }
        if (tgt < 0) continue;
        hyq_gpu_svop &t = g[(size_t)tgt];
        t.k = 3; t.p0 = g[i].q0; t.p1 = g[i].q1;
        for (int j = 0; j < 4; ++j) { t.d[2 * j] = g[i].m[10 * j]; t.d[2 * j + 1] = g[i].m[10 * j + 1]; }
        dead[i] = 1;
    }
    std::vector<hyq_gpu_svop> fused;
    fused.reserve(G);
    for (size_t j = 0; j < G; ++j) if (!dead[j]) fused.push_back(g[j]);
    gchk(s->gpu, hyq_gpu_sv_run(s->gpu, n, fused.data(), fused.size()));
}
// PTM_PAULI: the fused ptm_build list, run on the device; dbg = {kind 1, kind 2, kind 3, device passes}
void gpu_ptm(Impl *s, const std::vector<POp> &pops, int n) {
    std::vector<hyq_gpu_pop> g(pops.size());
    std::vector<double> md;
    for (size_t i = 0; i < pops.size(); ++i) {
        const POp &p = pops[i];
        g[i].kind = p.kind; g[i].q0 = p.q[0]; g[i].q1 = p.kind == 1 ? -1 : p.q[1]; g[i].pad = 0; g[i].off = (int64_t)md.size();
        md.insert(md.end(), p.m.begin(), p.m.end());
    }
    int32_t passes = 0;
    gchk(s->gpu, hyq_gpu_ptm_run(s->gpu, n, g.data(), g.size(), md.data(), md.size(), &passes));
    s->dbg[0] = s->dbg[1] = s->dbg[2] = 0; for (const POp &q : pops) ++s->dbg[q.kind - 1]; s->dbg[3] = passes;
}
// SUPEROP_2N: so_build + so_compress on the host (same CSR as the CPU engine), run on the device
void gpu_so(Impl *s, const std::vector<BOp> &ops, int n, bool noisy, bool twirl_exact) {
    std::vector<SProto> protos;
    so_build(s, ops, n, noisy, twirl_exact, protos);
    std::vector<SOp> sops;
    sops.reserve(protos.size());
    for (const SProto &p : protos) sops.push_back(so_compress(p));
    std::vector<hyq_gpu_sop> g(sops.size());
    std::vector<uint8_t> src;
    std::vector<double> re, im;
    for (size_t i = 0; i < sops.size(); ++i) {
        const SOp &o = sops[i];
        hyq_gpu_sop &d = g[i];
        std::memset(&d, 0, sizeof(d));
        d.nr = o.nr; d.q0 = o.q[0]; d.q1 = o.nr == 2 ? o.q[1] : -1;
        d.flags = (o.real ? HYQ_GPU_SOP_REAL : 0) | (o.perm ? HYQ_GPU_SOP_PERM : 0);
        for (int x = 0; x < 17; ++x) d.rp[x] = o.rp[x];
        d.off = (int64_t)src.size();
        src.insert(src.end(), o.src.begin(), o.src.end());
        re.insert(re.end(), o.re.begin(), o.re.end());
        im.insert(im.end(), o.im.begin(), o.im.end());
    }
    int32_t passes = 0;
    gchk(s->gpu, hyq_gpu_superop_run(s->gpu, n, g.data(), g.size(), src.data(), re.data(), im.data(), src.size(), &passes));
    s->dbg[0] = s->dbg[1] = s->dbg[2] = 0;
    for (const SOp &o : sops) {
        if (o.nr == 1) ++s->dbg[0];
        else { ++s->dbg[1]; s->dbg[2] += (int32_t)o.src.size(); }
    }
    s->dbg[3] = passes;
}
#endif

// simulate one item into State (+ context)
int simulate(Impl *s, uint64_t req_id, size_t item_idx, const hyq_item &it, State &st, Ctx &cx) {
    const hyq_circuit *c = it.circuit;
    if (!s->noisy) {
        std::vector<BOp> ops;
        const bool lower = s->method != HYQ_SIM_NATIVE_SV;
        bind_logical(c, it.theta, lower, ops);
        if (it.tail) bind_logical(it.tail, nullptr, lower, ops);
        const int n = c->nqubits;
        st.kind = s->method; st.n = n;
        if (s->gpu) {
#ifdef HYQ_SIM_GPU_GLUE
            st.g = s->gpu;
            if (s->method == HYQ_SIM_NATIVE_SV) gpu_sv(s, ops, n);
            else if (s->method == HYQ_SIM_SUPEROP_2N) gpu_so(s, ops, n, false, false);
            else { std::vector<POp> pops; ptm_build(s, ops, n, false, false, pops); gpu_ptm(s, pops, n); }
#endif
        }
        else if (s->method == HYQ_SIM_NATIVE_SV) { st.v.assign(1ull << n, cd(0, 0)); st.v[0] = 1; sv_run(ops, n, st.v); }
        else if (s->method == HYQ_SIM_DENSITY_MAT) { st.v.assign(1ull << (2 * n), cd(0, 0)); st.v[0] = 1; dm_run(s, ops, n, false, false, st.v); }
        else if (s->method == HYQ_SIM_SUPEROP_2N) { st.v.assign(1ull << (2 * n), cd(0, 0)); st.v[0] = 1; so_simulate(s, ops, n, false, false, st.v); }
        else {
            std::vector<POp> pops; ptm_build(s, ops, n, false, false, pops);
            st.r.assign(1ull << (2 * n), 0.0);
            for (uint64_t i = 0; i < st.r.size(); ++i) { bool zi = true; for (int l = 0; l < n; ++l) { const uint64_t dg = (i >> (2 * l)) & 3; if (dg == 1 || dg == 2) { zi = false; break; } } if (zi) st.r[i] = 1.0; }
            const int passes = ptm_run(st.r.data(), n, pops, s->o.cache_block_qubits, s->nthreads);
            s->dbg[0] = s->dbg[1] = s->dbg[2] = 0; for (const POp &q : pops) ++s->dbg[q.kind - 1]; s->dbg[3] = passes;
        }
        cx.nl = n; cx.lmap.resize(n); cx.g.assign(n, 1.0); cx.h.assign(n, 0.0); cx.ru.assign(n, 0.0); cx.rd.assign(n, 0.0);
        for (int k = 0; k < n; ++k) cx.lmap[k] = k;
        return HYQ_OK;
    }
    const int ns = s->o.twirl_samples > 0 ? s->o.twirl_samples : 1;
    const bool exact = s->o.twirl_samples == 0;
    TwirlShape tws;
    for (int smp = 0; smp < ns; ++smp) {
        const Plan *p = nullptr;
        const int rc = get_plan(s, it, exact ? 0 : twirl_inst(s, req_id, item_idx, it, smp), &p);
        if (rc < 0) return rc;
        if (smp == 0) tws.take(*p);
        else if (!tws.same(*p)) return fail(s, HYQ_E_BACKEND, TWIRL_SHAPE_MSG);  // before any state is touched
        std::vector<BOp> ops; bind_plan(*p, it.theta, ops);
        const int n = (int)p->act.size();
        if (s->gpu) {
#ifdef HYQ_SIM_GPU_GLUE
            // the device keeps the running twirl sum (hyq_gpu_accumulate: same elementwise sum / ns as below)
            if (s->method == HYQ_SIM_SUPEROP_2N) gpu_so(s, ops, n, true, exact);
            else { std::vector<POp> pops; ptm_build(s, ops, n, true, exact, pops); gpu_ptm(s, pops, n); }
            if (ns > 1) gchk(s->gpu, hyq_gpu_accumulate(s->gpu, smp, ns));
            if (smp == 0) { st.kind = s->method; st.n = n; st.g = s->gpu; }
#endif
        } else {
            State one; one.kind = s->method; one.n = n;
            if (s->method == HYQ_SIM_DENSITY_MAT) { one.v.assign(1ull << (2 * n), cd(0, 0)); one.v[0] = 1; dm_run(s, ops, n, true, exact, one.v); }
            else if (s->method == HYQ_SIM_SUPEROP_2N) { one.v.assign(1ull << (2 * n), cd(0, 0)); one.v[0] = 1; so_simulate(s, ops, n, true, exact, one.v); }
            else {
                std::vector<POp> pops; ptm_build(s, ops, n, true, exact, pops);
                one.r.assign(1ull << (2 * n), 0.0);
                for (uint64_t i = 0; i < one.r.size(); ++i) { bool zi = true; for (int l = 0; l < n; ++l) { const uint64_t dg = (i >> (2 * l)) & 3; if (dg == 1 || dg == 2) { zi = false; break; } } if (zi) one.r[i] = 1.0; }
                const int passes = ptm_run(one.r.data(), n, pops, s->o.cache_block_qubits, s->nthreads);
                s->dbg[0] = s->dbg[1] = s->dbg[2] = 0; for (const POp &q : pops) ++s->dbg[q.kind - 1]; s->dbg[3] = passes;
            }
            if (smp == 0) st = std::move(one);  // no 1 GiB copy at 13Q
            else if (is_rho(one.kind)) for (size_t i = 0; i < st.v.size(); ++i) st.v[i] += one.v[i];
            else for (size_t i = 0; i < st.r.size(); ++i) st.r[i] += one.r[i];
        }
        if (smp == 0) {
            cx.nl = p->nlog; cx.lmap.resize(p->nlog); cx.g.resize(p->nlog); cx.h.resize(p->nlog); cx.ru.resize(p->nlog); cx.rd.resize(p->nlog);
            for (int k = 0; k < p->nlog; ++k) {
                const int32_t ph = p->layout[k];
                cx.lmap[k] = p->loc[ph];
                cx.ru[k] = s->qc[ph].ru; cx.rd[k] = s->qc[ph].rd;
                cx.g[k] = 1 - cx.ru[k] - cx.rd[k]; cx.h[k] = cx.rd[k] - cx.ru[k];
            }
        }
    }
    if (ns > 1 && !s->gpu) {
        if (is_rho(st.kind)) for (cd &x : st.v) x /= (double)ns;
        else for (double &x : st.r) x /= (double)ns;
    }
    return HYQ_OK;
}

// ------------------------------------------------------------------ cost / quote
int cost_of(Impl *s, const hyq_request *req, hyq_cost *cost) {
    std::memset(cost, 0, sizeof(*cost));
    if (!req || (req->nitems > 0 && !req->items)) return fail(s, HYQ_E_ARG, "NULL request");
    if (!s->calib.empty()) return fail(s, HYQ_E_CALIBRATION, s->calib);
    const int maxq = s->noisy ? s->nq : s->method == HYQ_SIM_NATIVE_SV ? MAX_SV_Q : s->method == HYQ_SIM_DENSITY_MAT ? MAX_DM_Q
                   : s->method == HYQ_SIM_SUPEROP_2N ? MAX_SUPEROP_Q : MAX_PTM_Q;
    for (size_t i = 0; i < req->nitems; ++i) {
        const hyq_item &it = req->items[i];
        int st = check_item(s, it, maxq);
        if (st < 0) return st;
        if (cost->shots > UINT64_MAX - it.shots) return fail(s, HYQ_E_ARG, "total shots overflow");
        cost->shots += it.shots;
        if (s->noisy) {
            // honesty rule #4: every sampled twirl instance is a separately compiled and executed circuit
            const int ns = s->o.twirl_samples > 0 ? s->o.twirl_samples : 1;
            TwirlShape tws;
            for (int smp = 0; smp < ns; ++smp) {
                const Plan *p = nullptr;
                st = get_plan(s, it, s->o.twirl_samples == 0 ? 0 : twirl_inst(s, req->id, i, it, smp), &p);
                if (st < 0) return st;
                if (smp == 0) tws.take(*p);
                else if (!tws.same(*p)) return fail(s, HYQ_E_BACKEND, TWIRL_SHAPE_MSG);
                cost->two_qubit_gates += p->n2q;
            }
            cost->circuits += (uint64_t)ns;
        } else {
            cost->two_qubit_gates += (count2q_logical(it.circuit) + count2q_logical(it.tail)) * (uint64_t)it.fold;
            cost->circuits += 1;
        }
    }
    return HYQ_OK;
}

// --- statevector quantum trajectories (r014) ---
#include "trajectories.hpp"

// histogram of `shots` keyed Z-basis outcomes, u = u01(key4(seed, request id, item, shot)) as in the CPU Sampler path
void z_hist(Impl *s, const State &st, const Ctx &cx, uint64_t req_id, size_t i, uint64_t shots, std::map<uint64_t, uint64_t> &hist) {
#ifdef HYQ_SIM_GPU_GLUE
    if (st.g && st.kind == HYQ_SIM_NATIVE_SV) {  // noiseless SV: identity layout, no readout error, device CDF
        gchk(st.g, hyq_gpu_sv_sample_prepare(st.g));
        const uint64_t CH = 1ull << 20;
        std::vector<uint64_t> buf((size_t)std::min(shots, CH));
        for (uint64_t j0 = 0; j0 < shots; j0 += CH) {
            const uint64_t cnt = std::min(CH, shots - j0);
            gchk(st.g, hyq_gpu_sv_sample_chunk(st.g, s->seed, req_id, (uint64_t)i, j0, cnt, buf.data()));
            for (uint64_t k = 0; k < cnt; ++k) ++hist[buf[(size_t)k]];
        }
        return;
    }
#endif
    Sampler sm(probs_ro(st, cx));
    for (uint64_t j = 0; j < shots; ++j) ++hist[sm.draw(u01(key4(s->seed, req_id, i, j)))];
}

#ifdef HYQ_SIM_GPU_GLUE
static_assert(TJ_NOISE == HYQ_GPU_TJ_NOISE && TJ_MEAS == HYQ_GPU_TJ_MEAS, "trajectory key domains must match the device");
static_assert(TJ_CHUNK <= 4096, "hyq_gpu_traj_chunk takes at most 4096 trajectories");
hyq_gpu_tchan tchan_pod(const TChan &c) {
    hyq_gpu_tchan o;
    std::memset(&o, 0, sizeof(o));
    o.on = c.on ? 1 : 0; o.w = c.w; o.k10 = c.k10; o.k11 = c.k11; o.u = c.u; o.d = c.d;
    return o;
}
// HYQ_SIM_TRAJECTORIES on the device: the host builds plans, channels, QWC rotations, Pauli expansions and does every
// keyed post-measurement step (readout flips, Bernoulli draws, Welford / histogram reduction) exactly as traj_item
int gpu_traj_item(Impl *s, uint64_t req_id, size_t ii, const hyq_item &it, hyq_result &r) {
    TJob J; J.s = s;
    J.key0.seed = s->seed; J.key0.req = req_id; J.key0.item = ii; J.key0.t = 0;
    J.ns = s->o.twirl_samples > 0 ? s->o.twirl_samples : 1;
    const bool exact = s->o.twirl_samples == 0;
    std::map<int64_t, TKraus> kc;
    J.plans.resize((size_t)J.ns);
    TwirlShape tws;
    for (int smp = 0; smp < J.ns; ++smp) {
        const Plan *p = nullptr;
        const int rc = get_plan(s, it, exact ? 0 : twirl_inst(s, req_id, ii, it, smp), &p);
        if (rc < 0) return rc;
        if (smp == 0) tws.take(*p);
        else if (!tws.same(*p)) return fail(s, HYQ_E_BACKEND, TWIRL_SHAPE_MSG);
        std::vector<BOp> ops; bind_plan(*p, it.theta, ops);
        const int n = (int)p->act.size();
        if (smp == 0) {
            J.n = n;
            Ctx &cx = J.cx;
            cx.nl = p->nlog; cx.lmap.resize(p->nlog); cx.g.resize(p->nlog); cx.h.resize(p->nlog); cx.ru.resize(p->nlog); cx.rd.resize(p->nlog);
            for (int k = 0; k < p->nlog; ++k) {
                const int32_t ph = p->layout[k];
                cx.lmap[k] = p->loc[ph];
                cx.ru[k] = s->qc[ph].ru; cx.rd[k] = s->qc[ph].rd;
                cx.g[k] = 1 - cx.ru[k] - cx.rd[k]; cx.h[k] = cx.rd[k] - cx.ru[k];
            }
        } else if (n != J.n) return fail(s, HYQ_E_BACKEND, "twirl instances disagree on the active qubit count");
        traj_build(s, ops, exact, kc, J.plans[(size_t)smp]);
    }
    if (J.n > MAX_TRAJ_Q) return fail(s, HYQ_E_UNSUPPORTED, "too many active qubits for HYQ_SIM_TRAJECTORIES");
    for (int q = 0; q < MAX_TRAJ_Q; ++q) J.rot[q] = 0;
    if (it.kind == HYQ_AVERAGES) {
        J.nobs = it.nobs;
        J.cid.assign(J.nobs, 0.0);
        std::vector<int> letter((size_t)J.cx.nl, 0);
        bool qwc = true;
        for (size_t j = 0; j < it.nobs; ++j)
            for (size_t t = 0; t < it.obs[j].nterms; ++t) {
                const hyq_pauli &pt = it.obs[j].terms[t];
                if (!(pt.x | pt.z)) { J.cid[j] += pt.coeff; continue; }
                J.tx.push_back(pt.x); J.tz.push_back(pt.z); J.tc.push_back(pt.coeff); J.tobs.push_back(j);
                for (int k = 0; k < J.cx.nl; ++k) {
                    const int xb = (int)((pt.x >> k) & 1ull), zb = (int)((pt.z >> k) & 1ull);
                    const int L = xb && zb ? 2 : xb ? 1 : zb ? 3 : 0;
                    if (!L) continue;
                    if (letter[(size_t)k] && letter[(size_t)k] != L) qwc = false;
                    letter[(size_t)k] = L;
                }
            }
        J.mode = s->o.analytic_shots == 1 ? 2 : qwc ? 0 : 1;
        if (J.mode == 0)
            for (int k = 0; k < J.cx.nl; ++k) J.rot[J.cx.lmap[k]] = letter[(size_t)k] == 1 ? 1 : letter[(size_t)k] == 2 ? 2 : 0;
    }
    const uint64_t shots = it.shots, chunk = std::min<uint64_t>(shots, TJ_CHUNK);
    const size_t nv = J.mode == 2 ? 2 * J.nobs : J.nobs;
    const bool skip = it.kind == HYQ_AVERAGES && J.nobs == 0;
    // readout-dressed <P_a> = sum_w w <P(lx, lz)> (the tj_expect_ro expansion, in its order): unique pairs on the device
    std::vector<uint64_t> px, pz;
    std::vector<std::vector<std::pair<double, size_t>>> tw(J.tc.size());
    if (J.mode != 0) {
        std::map<std::pair<uint64_t, uint64_t>, size_t> pidx;
        for (size_t a = 0; a < J.tc.size(); ++a) {
            const uint64_t x = J.tx[a], z = J.tz[a], S = x | z;
            std::vector<int> fr;
            uint64_t must = 0;
            double wm = 1.0;
            for (int k = 0; k < J.cx.nl; ++k) {
                if (!((S >> k) & 1ull)) continue;
                if (J.cx.h[k] == 0.0) { must |= 1ull << k; wm *= J.cx.g[k]; } else fr.push_back(k);
            }
            const int m = (int)fr.size();
            if (m >= 20) return fail(s, HYQ_E_UNSUPPORTED, "GPU TRAJECTORIES: readout expansion of a Pauli term exceeds 2^20 subsets");
            for (uint64_t t = 0; t < (1ull << m); ++t) {
                uint64_t T = must; double w = wm;
                for (int j = 0; j < m; ++j) {
                    if ((t >> j) & 1) { T |= 1ull << fr[j]; w *= J.cx.g[fr[j]]; }
                    else w *= J.cx.h[fr[j]];
                }
                if (w == 0.0) continue;
                uint64_t lx = 0, lz = 0;
                for (int k = 0; k < J.cx.nl; ++k) if ((T >> k) & 1ull) {
                    if ((x >> k) & 1ull) lx |= 1ull << J.cx.lmap[k];
                    if ((z >> k) & 1ull) lz |= 1ull << J.cx.lmap[k];
                }
                auto ins = pidx.emplace(std::make_pair(lx, lz), px.size());
                if (ins.second) { px.push_back(lx); pz.push_back(lz); }
                tw[a].push_back(std::make_pair(w, ins.first->second));
            }
        }
        if (px.size() > 65535) return fail(s, HYQ_E_UNSUPPORTED, "GPU TRAJECTORIES: more than 65535 distinct Pauli expectations");
    }
    std::map<uint64_t, uint64_t> hist;
    std::vector<double> wmean(J.nobs, 0.0), wm2(J.nobs, 0.0), wsum(J.nobs, 0.0);
    if (!skip && shots > 0) {
        std::vector<hyq_gpu_top> tops;
        std::vector<int64_t> poff(1, 0);
        std::vector<double> kpool;
        std::map<const TKraus *, int32_t> koff;
        for (const std::vector<TOp> &pl : J.plans) {
            for (const TOp &t : pl) {
                hyq_gpu_top o;
                std::memset(&o, 0, sizeof(o));
                o.two = t.two; o.l0 = t.l0; o.l1 = t.two ? t.l1 : -1; o.pauli_first = t.pauli_first ? 1 : 0;
                o.pz_on = t.pz.on ? 1 : 0;
                for (int b = 0; b < 16; ++b) o.pz_cum[b] = t.pz.cum[b];
                for (size_t x = 0; x < t.U.size() && x < 16; ++x) { o.U[2 * x] = t.U[x].real(); o.U[2 * x + 1] = t.U[x].imag(); }
                for (int w = 0; w < 2; ++w) { o.idle[w] = tchan_pod(t.idle[w]); o.ch[w] = tchan_pod(t.ch[w]); }
                if (t.kr) {
                    auto kit = koff.find(t.kr);
                    if (kit == koff.end()) {
                        kit = koff.emplace(t.kr, (int32_t)(kpool.size() / 2)).first;
                        for (const CM &K : t.kr->K) for (const cd &z : K) { kpool.push_back(z.real()); kpool.push_back(z.imag()); }
                    }
                    o.kr_d = t.kr->d; o.kr_m = (int32_t)t.kr->K.size(); o.kr_off = kit->second;
                    if (o.kr_m < 1) o.kr_d = o.kr_m = 0;  // empty Kraus set: no event possible (tj_kraus returns at once)
                }
                tops.push_back(o);
            }
            poff.push_back((int64_t)tops.size());
        }
        hyq_gpu_traj_desc dsc;
        std::memset(&dsc, 0, sizeof(dsc));
        dsc.n = J.n; dsc.nplans = J.ns; dsc.mode = J.mode;
        dsc.seed = s->seed; dsc.req = req_id; dsc.item = ii;
        dsc.ops = tops.data(); dsc.plan_off = poff.data(); dsc.kpool = kpool.data(); dsc.nk = kpool.size() / 2;
        dsc.px = px.data(); dsc.pz = pz.data(); dsc.npairs = px.size(); dsc.rot = J.rot;
        gchk(s->gpu, hyq_gpu_traj_setup(s->gpu, &dsc));
        const size_t np = px.size(), nterm = J.tc.size();
        std::vector<uint64_t> okey(J.mode == 0 ? chunk : 0);
        std::vector<double> oexp(J.mode == 0 ? 0 : std::max<size_t>(1, chunk * np)), e(nterm), vals(nv > 0 ? nv : 1);
        for (uint64_t base = 0; base < shots; base += chunk) {
            const uint64_t cnt = std::min(chunk, shots - base);
            gchk(s->gpu, hyq_gpu_traj_chunk(s->gpu, base, cnt, J.mode == 0 ? okey.data() : nullptr, J.mode == 0 ? nullptr : oexp.data()));
            if (J.mode == 0) { for (uint64_t j = 0; j < cnt; ++j) ++hist[tj_logical(J, okey[j], base + j)]; continue; }
            for (uint64_t j = 0; j < cnt; ++j) {  // sequential Welford in trajectory order
                const double *E = oexp.data() + (size_t)j * np;
                for (size_t a = 0; a < nterm; ++a) { double tot = 0.0; for (const auto &wp : tw[a]) tot += wp.first * E[wp.second]; e[a] = tot; }
                tj_values(J, base + j, e.data(), vals.data());
                const double cntd = (double)(base + j + 1);
                for (size_t o = 0; o < J.nobs; ++o) {
                    const double dlt = vals[o] - wmean[o];
                    wmean[o] += dlt / cntd;
                    wm2[o] += dlt * (vals[o] - wmean[o]);
                    if (J.mode == 2) wsum[o] += vals[J.nobs + o];
                }
            }
        }
    }
    const double sh = (double)shots;
    std::memset(&r, 0, sizeof(r));
    uint32_t fl = 0;
    if (it.kind == HYQ_COUNTS) {
        for (const auto &kv : hist) { s->keys[ii].push_back(kv.first); s->counts[ii].push_back(kv.second); }
        r.nkeys = s->keys[ii].size(); r.keys = s->keys[ii].data(); r.counts = s->counts[ii].data();
    } else {
        s->mean[ii].assign(J.nobs, 0.0); s->var[ii].assign(J.nobs, 0.0);
        for (size_t j = 0; j < J.nobs && !skip; ++j) {
            if (J.mode == 0) {  // two-pass weighted mean / variance over the sorted outcome histogram
                std::vector<double> hv; hv.reserve(hist.size());
                double sum = 0.0;
                for (const auto &kv : hist) {
                    double val = J.cid[j];
                    for (size_t a = 0; a < J.tc.size(); ++a)
                        if (J.tobs[a] == j) val += J.tc[a] * ((popc((J.tx[a] | J.tz[a]) & kv.first) & 1) ? -1.0 : 1.0);
                    hv.push_back(val); sum += (double)kv.second * val;
                }
                const double mu = sum / sh;
                double ss = 0.0; size_t q = 0;
                for (const auto &kv : hist) { const double dv = hv[q++] - mu; ss += (double)kv.second * dv * dv; }
                s->mean[ii][j] = mu;
                s->var[ii][j] = shots > 1 ? ss / (sh - 1) / sh : 0.0;
            } else {
                s->mean[ii][j] = wmean[j];
                const double between = shots > 1 ? wm2[j] / (sh - 1) / sh : 0.0;
                s->var[ii][j] = between + (J.mode == 2 ? wsum[j] / (sh * sh) : 0.0);
            }
        }
        if (J.mode != 0) fl |= HYQ_FLAG_SYNTHETIC_SHOTS;  // Honesty Rule #1: not one QPU shot per trajectory
        r.mean = s->mean[ii].data(); r.var = s->var[ii].data();
    }
    r.status = HYQ_OK; r.flags = fl;
    return HYQ_OK;
}
#endif

int do_run(Impl *s, const hyq_request *req, const hyq_reply **out) {
    const auto t0 = std::chrono::steady_clock::now();
    if (!out) return fail(s, HYQ_E_ARG, "NULL out");
    *out = nullptr;
    hyq_cost cost;
    int st = cost_of(s, req, &cost);
    if (st < 0) return st;
    const size_t n = req->nitems;
    s->res.assign(n, hyq_result());
    s->mean.assign(n, {}); s->var.assign(n, {}); s->state.assign(n, {}); s->keys.assign(n, {}); s->counts.assign(n, {});
    for (size_t i = 0; i < n; ++i) {
        const hyq_item &it = req->items[i];
        hyq_result &r = s->res[i];
        std::memset(&r, 0, sizeof(r));
        if (s->method == HYQ_SIM_TRAJECTORIES) {
#ifdef HYQ_SIM_GPU_GLUE
            if (s->gpu) { if ((st = gpu_traj_item(s, req->id, i, it, r)) < 0) return st; continue; }
#endif
            if ((st = traj_item(s, req->id, i, it, r)) < 0) return st;
            continue;
        }
        State stt; Ctx cx;
        if ((st = simulate(s, req->id, i, it, stt, cx)) < 0) return st;
        uint32_t fl = s->noisy ? 0u : (uint32_t)HYQ_FLAG_NOISELESS;
        if (it.kind == HYQ_EXACT_STATE) {
            if (stt.g) {
#ifdef HYQ_SIM_GPU_GLUE
                s->state[i].resize(2ull << stt.n);
                gchk(stt.g, hyq_gpu_state_download(stt.g, s->state[i].data(), s->state[i].size()));
#endif
            } else {
                s->state[i].resize(2 * stt.v.size());
                for (size_t k = 0; k < stt.v.size(); ++k) { s->state[i][2 * k] = stt.v[k].real(); s->state[i][2 * k + 1] = stt.v[k].imag(); }
            }
            r.state = s->state[i].data(); fl |= HYQ_FLAG_EXACT;
        } else if (it.kind == HYQ_COUNTS) {
            std::map<uint64_t, uint64_t> hist;  // memory O(distinct outcomes), not O(shots)
            z_hist(s, stt, cx, req->id, i, it.shots, hist);
            for (const auto &kv : hist) { s->keys[i].push_back(kv.first); s->counts[i].push_back(kv.second); }
            r.nkeys = s->keys[i].size(); r.keys = s->keys[i].data(); r.counts = s->counts[i].data();
        } else {
            s->mean[i].assign(it.nobs, 0.0); s->var[i].assign(it.nobs, 0.0);
            std::map<uint64_t, uint64_t> zhist;  // histogram of the shared per-shot Z-basis outcomes, lazily drawn
#ifdef HYQ_SIM_GPU_GLUE
            gpu_prefetch_z(stt, cx, it);
#endif
            for (size_t j = 0; j < it.nobs; ++j) {
                const hyq_observable &ob = it.obs[j];
                std::vector<double> ex(ob.nterms);
                bool diag = true;
                double m = 0.0;
                for (size_t t = 0; t < ob.nterms; ++t) {
                    ex[t] = expect_ro(stt, cx, ob.terms[t].x, ob.terms[t].z);
                    m += ob.terms[t].coeff * ex[t];
                    if (ob.terms[t].x) diag = false;
                }
                if (it.shots == 0) { s->mean[i][j] = m; continue; }
                const double sh = (double)it.shots;
                if (s->o.analytic_shots == 1 && s->noisy) {
                    double v = 0.0;
                    for (size_t t = 0; t < ob.nterms; ++t) if (ob.terms[t].x | ob.terms[t].z) v += ob.terms[t].coeff * ob.terms[t].coeff * std::max(0.0, 1 - ex[t] * ex[t]) / sh;
                    const double u1 = std::max(1e-300, u01(key6(s->seed ^ 0xA7A1u, req->id, i, j, 0, 0))), u2 = u01(key6(s->seed ^ 0xA7A1u, req->id, i, j, 1, 0));
                    s->mean[i][j] = m + std::sqrt(v) * std::sqrt(-2 * std::log(u1)) * std::cos(2 * PI * u2);
                    s->var[i][j] = v; fl |= HYQ_FLAG_SYNTHETIC_SHOTS;
                } else if (diag) {
                    if (zhist.empty()) z_hist(s, stt, cx, req->id, i, it.shots, zhist);
                    // two-pass weighted mean / variance over distinct outcomes (no sum-of-squares cancellation, P10)
                    std::vector<double> vals; vals.reserve(zhist.size());
                    double sum = 0;
                    for (const auto &kv : zhist) {
                        double val = 0;
                        for (size_t t = 0; t < ob.nterms; ++t) val += ob.terms[t].coeff * ((popc(ob.terms[t].z & kv.first) & 1) ? -1.0 : 1.0);
                        vals.push_back(val); sum += (double)kv.second * val;
                    }
                    const double mu = sum / sh;
                    double ss = 0; size_t q = 0;
                    for (const auto &kv : zhist) { const double dv = vals[q++] - mu; ss += (double)kv.second * dv * dv; }
                    s->mean[i][j] = mu;
                    s->var[i][j] = it.shots > 1 ? ss / (sh - 1) / sh : 0.0;
                } else {
                    double mu = 0, v = 0;
                    for (size_t t = 0; t < ob.nterms; ++t) {
                        const double c = ob.terms[t].coeff;
                        if (!(ob.terms[t].x | ob.terms[t].z)) { mu += c; continue; }
                        const double pp = std::min(1.0, std::max(0.0, (1 + ex[t]) / 2));
                        uint64_t plus = 0;
                        for (uint64_t k = 0; k < it.shots; ++k) plus += u01(key6(s->seed ^ 0xBE11u, req->id, i, j, t, k)) < pp;
                        const double est = (2.0 * (double)plus - sh) / sh;
                        mu += c * est; v += c * c * std::max(0.0, 1 - est * est) / sh;
                    }
                    s->mean[i][j] = mu; s->var[i][j] = v; fl |= HYQ_FLAG_SYNTHETIC_SHOTS;
                }
            }
            if (it.shots == 0) fl |= HYQ_FLAG_EXACT;
            r.mean = s->mean[i].data(); r.var = s->var[i].data();
        }
        r.status = HYQ_OK; r.flags = fl;
    }
    s->reply.request_id = req->id; s->reply.nitems = n; s->reply.results = n ? s->res.data() : nullptr;
    s->reply.cost = cost;
    s->reply.cost.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    *out = &s->reply;
    return HYQ_OK;
}

// ------------------------------------------------------------------ vtable
Impl *impl_of(void *self) { return self ? static_cast<Sim *>(self)->impl : nullptr; }
int v_run(void *self, const hyq_request *req, const hyq_reply **out) {
    Impl *s = impl_of(self);
    if (!s) return HYQ_E_ARG;
    try { return do_run(s, req, out); }
    catch (const GpuFail &e) { return fail(s, e.code, e.msg); }
    catch (const std::bad_alloc &) { return fail(s, HYQ_E_MEMORY, "out of memory"); }
    catch (const std::exception &e) { return fail(s, HYQ_E_BACKEND, std::string("exception: ") + e.what()); }
    catch (...) { return fail(s, HYQ_E_BACKEND, "unknown exception"); }
}
int v_quote(void *self, const hyq_request *req, hyq_cost *out) {
    Impl *s = impl_of(self);
    if (!s) return HYQ_E_ARG;
    if (!out) return fail(s, HYQ_E_ARG, "NULL cost out");
    try { return cost_of(s, req, out); }
    catch (const GpuFail &e) { return fail(s, e.code, e.msg); }
    catch (const std::bad_alloc &) { return fail(s, HYQ_E_MEMORY, "out of memory"); }
    catch (...) { return fail(s, HYQ_E_BACKEND, "exception in quote"); }
}
const char *v_error(void *self) { Impl *s = impl_of(self); return s ? s->err.c_str() : "null backend"; }
void v_destroy(void *self) {
    Sim *sm = static_cast<Sim *>(self);
    if (!sm) return;
    delete sm->impl;
    delete sm;
}
hyq_backend *make(Impl *impl) {
    Sim *sm = new (std::nothrow) Sim;
    if (!sm) { delete impl; return nullptr; }
    sm->impl = impl;
    sm->base.abi = HYQ_ABI; sm->base.self = sm;
    sm->base.run = v_run; sm->base.error = v_error; sm->base.destroy = v_destroy; sm->base.quote = v_quote;
    return &sm->base;
}

bool fin_pos(double x) { return std::isfinite(x) && x > 0; }

// calibration: fills qc/pc; physical problems go to s->calib (sticky HYQ_E_CALIBRATION)
void calibrate(Impl *s, const hyq_hardware *hw) {
    const hyq_sim_options &o = s->o;
    std::string msg;
    auto add = [&](const std::string &m) { msg += (msg.empty() ? "" : "; ") + m; };
    char b[256];
    s->qc.resize(hw->nqubits);
    std::vector<char> bad(hw->nqubits, 1);
    for (int32_t q = 0; q < hw->nqubits; ++q) {
        QCal &c = s->qc[q];
        c.T1 = hw->T1[q]; c.T2 = hw->T2[q]; c.T2s = hw->T2star ? hw->T2star[q] : hw->T2[q];
        c.t1 = hw->t1[q]; c.ru = hw->ro_u[q]; c.rd = hw->ro_d[q]; c.kap1 = 1.0; c.p1 = 0.0; c.pe = 0.0;
        if (!fin_pos(c.T1) || !fin_pos(c.T2) || !fin_pos(c.T2s)) { std::snprintf(b, sizeof(b), "Q%d T1/T2/T2star must be finite and > 0", (int)q); add(b); continue; }
        if (c.T2 > 2 * c.T1 || c.T2s > 2 * c.T1) {
            if (o.cp_policy == HYQ_CP_CLIP_AER) { c.T2 = std::min(c.T2, 2 * c.T1); c.T2s = std::min(c.T2s, 2 * c.T1); }
            else { std::snprintf(b, sizeof(b), "Q%d T2=%g or T2star=%g exceeds 2*T1=%g", (int)q, c.T2, c.T2s, 2 * c.T1); add(b); continue; }
        }
        if (!std::isfinite(c.t1) || c.t1 < 0) { std::snprintf(b, sizeof(b), "Q%d gate duration t1 invalid", (int)q); add(b); continue; }
        if (!(c.ru >= 0 && c.ru <= 1 && c.rd >= 0 && c.rd <= 1 && c.ru + c.rd < 1)) { std::snprintf(b, sizeof(b), "Q%d readout (ro_u=%g, ro_d=%g) invalid", (int)q, c.ru, c.rd); add(b); continue; }
        if (!std::isfinite(hw->temperature_k)) { std::snprintf(b, sizeof(b), "Q%d temperature_k=%g is not finite", (int)q, hw->temperature_k); add(b); continue; }
        if (hw->temperature_k > 0 && hw->freq_ghz) {
            const double f = hw->freq_ghz[q];
            if (!fin_pos(f)) { std::snprintf(b, sizeof(b), "Q%d freq_ghz invalid", (int)q); add(b); continue; }
            const double x = HF_OVER_KB * f / hw->temperature_k;
            c.pe = x > 700 ? 0.0 : 1.0 / (1.0 + std::exp(x));
        }
        if (o.noise_order == HYQ_NOISE_DIRECT_PTM) {
            RM R(hw->gst_ptm1 + 16 * (size_t)q, hw->gst_ptm1 + 16 * (size_t)(q + 1));
            bool ok = std::fabs(R[0] - 1) < 1e-9 && std::fabs(R[1]) < 1e-9 && std::fabs(R[2]) < 1e-9 && std::fabs(R[3]) < 1e-9;
            for (double v : R) ok = ok && std::isfinite(v);
            if (!ok || ptm_min_choi_eig(R, 1) < -1e-9) { std::snprintf(b, sizeof(b), "Q%d gst_ptm1 is not CPTP", (int)q); add(b); continue; }
            c.N1 = R; bad[q] = 0;
            continue;
        }
        const double eps = hw->eps1[q];
        if (!std::isfinite(eps) || eps < 0 || eps >= 0.5) { std::snprintf(b, sizeof(b), "Q%d eps1=%g out of [0, 0.5)", (int)q, eps); add(b); continue; }
        const double cd_ = std::cos(o.overrot_angle_rad);
        auto denom = [&](double kap) {
            const double a = std::exp(-kap * c.t1 / c.T1), bb = std::exp(-kap * c.t1 / c.T2);
            return o.overrot_axis == HYQ_OVERROT_XY ? bb + (a + bb) * cd_ : o.overrot_axis == HYQ_OVERROT_Z ? a + 2 * bb * cd_ : a + 2 * bb;
        };
        // lam * D(kap) = target with lam in (0, 1] (a depolarizing p = 1 - lam in [0, 1)); D(1) <= 0 (strong
        // over-rotation) or D(1) < target leaves the relaxation floor, handled by the CP policy (r003 polemos P02)
        const double target = 3 * (1 - 2 * eps), d1 = denom(1.0);
        double lam;
        if (d1 >= target) lam = target / d1;  // target > 0, so d1 > 0 here
        else if (o.cp_policy == HYQ_CP_STRICT) {
            std::snprintf(b, sizeof(b), "Q%d eps1=%.3e below relaxation floor %.3e (CP_STRICT)", (int)q, eps, (3 - d1) / 6); add(b); continue;
        } else if (o.cp_policy == HYQ_CP_CLIP_AER) lam = 1.0;
        else {
            // D(kap) = a(kap) + w b(kap) is a sum of two exponentials and need not be monotone: take the largest
            // kap in [0, 1] with D(kap) >= target (grid scan from kap = 1 down, then bisection on the crossing)
            const int G = 4096;
            int gi = -1;
            for (int i = G; i >= 0; --i) if (denom((double)i / G) >= target) { gi = i; break; }
            if (gi < 0) { std::snprintf(b, sizeof(b), "Q%d eps1=%.3e unreachable by time rescaling", (int)q, eps); add(b); continue; }
            double lo = (double)gi / G, hi = gi == G ? lo : (double)(gi + 1) / G;
            for (int it = 0; it < 200 && hi > lo; ++it) { const double mid = 0.5 * (lo + hi); if (denom(mid) >= target) lo = mid; else hi = mid; }
            c.kap1 = lo; lam = target / denom(lo);
            if (!(lam > 0.0) || lam > 1.0) lam = std::min(1.0, std::max(lam, 0.0));
        }
        c.p1 = 1 - lam;
        double u, d, cc; composed_udc(c.kap1 * c.t1, c.T1, c.T2, c.pe, c.p1, o.noise_order, u, d, cc);
        c.N1 = ptm_udc(u, d, cc);
        bad[q] = 0;
    }
    s->pc.resize(hw->npairs);
    for (int32_t e = 0; e < hw->npairs; ++e) {
        PCal &p = s->pc[e];
        p.q0 = hw->pairs[2 * e]; p.q1 = hw->pairs[2 * e + 1]; p.t2 = hw->t2[e]; p.kap2 = 1.0; p.lam2 = 1.0; p.lamL = 1.0;
        if (bad[p.q0] || bad[p.q1]) { p.N16 = rm_id(16); continue; }  // qubit already reported
        if (!std::isfinite(p.t2) || p.t2 < 0) { std::snprintf(b, sizeof(b), "pair(%d,%d) gate duration t2 invalid", (int)p.q0, (int)p.q1); add(b); continue; }
        if (o.noise_order == HYQ_NOISE_DIRECT_PTM) {
            RM R(hw->gst_ptm2 + 256 * (size_t)e, hw->gst_ptm2 + 256 * (size_t)(e + 1));
            bool ok = std::fabs(R[0] - 1) < 1e-9;
            for (int j = 1; j < 16; ++j) ok = ok && std::fabs(R[j]) < 1e-9;
            for (double v : R) ok = ok && std::isfinite(v);
            if (!ok || ptm_min_choi_eig(R, 2) < -1e-9) { std::snprintf(b, sizeof(b), "pair(%d,%d) gst_ptm2 is not CPTP", (int)p.q0, (int)p.q1); add(b); continue; }
            p.N16 = R;
            continue;
        }
        const double eps = hw->eps2[e];
        if (!std::isfinite(eps) || eps < 0 || eps >= 0.75) { std::snprintf(b, sizeof(b), "pair(%d,%d) eps2=%g out of [0, 0.75)", (int)p.q0, (int)p.q1, eps); add(b); continue; }
        const QCal &A = s->qc[p.q0], &B = s->qc[p.q1];
        auto sj = [&](double kap, const QCal &q) { return std::exp(-kap * p.t2 / q.T1) + 2 * std::exp(-kap * p.t2 / q.T2); };
        const bool local = o.two_q_noise_model == HYQ_2Q_LOCAL_DEPOL;
        // Relaxation-only Pauli-block trace D(kap) = (1 + s0)(1 + s1) - 1; target T = 15 - 20 eps2 > 0. With
        // lam in (0, 1] the correlated model needs lam D = T and the local model (1 + lam s0)(1 + lam s1) - 1 = T,
        // both reachable iff D(kap) >= T; otherwise the CP policy decides (r003 re-audit W2-3: no 0/0 or x/0)
        const double T = 15.0 - 20.0 * eps;
        auto D_of = [&](double kap) { const double s0 = sj(kap, A), s1 = sj(kap, B); return (1 + s0) * (1 + s1) - 1; };
        auto lam_at = [&](double kap) {  // only called with D_of(kap) >= T > 0
            const double s0 = sj(kap, A), s1 = sj(kap, B);
            if (!local) return T / ((1 + s0) * (1 + s1) - 1);
            return 2.0 * T / ((s0 + s1) + std::sqrt((s0 + s1) * (s0 + s1) + 4.0 * s0 * s1 * T));  // Citardauq root
        };
        double lam;
        if (D_of(1.0) >= T) lam = std::min(1.0, lam_at(1.0));
        else if (o.cp_policy == HYQ_CP_STRICT) {
            std::snprintf(b, sizeof(b), "pair(%d,%d) eps2=%.3e below relaxation floor (CP_STRICT)", (int)p.q0, (int)p.q1, eps); add(b); continue;
        } else if (o.cp_policy == HYQ_CP_CLIP_AER) lam = 1.0;
        else {
            // D(kap) is a decreasing sum of decaying exponentials with D(0) = 15 >= T: bisect the largest reachable kap
            if (!(D_of(0.0) >= T)) { std::snprintf(b, sizeof(b), "pair(%d,%d) eps2 unreachable by time rescaling", (int)p.q0, (int)p.q1); add(b); continue; }
            double lo = 0, hi = 1;
            for (int it = 0; it < 200 && hi > lo; ++it) { const double mid = 0.5 * (lo + hi); if (D_of(mid) >= T) lo = mid; else hi = mid; }
            p.kap2 = lo; lam = std::min(1.0, lam_at(lo));
        }
        if (local) p.lamL = lam; else p.lam2 = lam;
        // Pauli-basis noise PTM in listed orientation (digit 0 = q0)
        double u0, d0, c0, u1, d1, c1;
        if (local) {
            composed_udc(p.kap2 * p.t2, A.T1, A.T2, A.pe, 1 - lam, o.noise_order, u0, d0, c0);
            composed_udc(p.kap2 * p.t2, B.T1, B.T2, B.pe, 1 - lam, o.noise_order, u1, d1, c1);
            p.N16 = rm_kron4(ptm_udc(u0, d0, c0), ptm_udc(u1, d1, c1));
        } else {
            composed_udc(p.kap2 * p.t2, A.T1, A.T2, A.pe, 0.0, o.noise_order, u0, d0, c0);
            composed_udc(p.kap2 * p.t2, B.T1, B.T2, B.pe, 0.0, o.noise_order, u1, d1, c1);
            RM R = rm_kron4(ptm_udc(u0, d0, c0), ptm_udc(u1, d1, c1)), D = rm_id(16);
            for (int i = 1; i < 16; ++i) D[(size_t)i * 17] = lam;
            p.N16 = o.noise_order == HYQ_NOISE_THERMAL_FIRST ? rm_mul(D, R, 16) : rm_mul(R, D, 16);
        }
    }
    if (!msg.empty()) s->calib = "HYQ_E_CALIBRATION: " + msg;
}

}  // namespace

// ------------------------------------------------------------------ public API
extern "C" {

void hyq_sim_options_init(hyq_sim_options *o) {
    if (!o) return;
    std::memset(o, 0, sizeof(*o));
    o->struct_size = sizeof(*o);
    o->method = HYQ_SIM_PTM_PAULI;
    o->noise_order = HYQ_NOISE_DEPOL_FIRST;
    o->two_q_noise_model = HYQ_2Q_CORRELATED_DEPOL;
    o->cp_policy = HYQ_CP_STRICT;
    o->fuse_superops = 1;
    o->cache_block_qubits = 6;
    o->twirl_samples = 0;
    o->analytic_shots = 0;
    o->overrot_axis = HYQ_OVERROT_NONE;
    o->overrot_angle_rad = 0.0;
    o->nthreads = 0;
}

hyq_backend *hyq_sim_noiseless_new(int32_t method, int32_t nthreads, uint64_t seed) {
    if (method != HYQ_SIM_NATIVE_SV && method != HYQ_SIM_PTM_PAULI && method != HYQ_SIM_DENSITY_MAT && method != HYQ_SIM_SUPEROP_2N) return nullptr;
    if (nthreads < 0) return nullptr;
    try {
        Impl *s = new Impl;
        hyq_sim_options_init(&s->o);
        s->o.method = method; s->o.nthreads = nthreads;
        s->noisy = false; s->method = method; s->nthreads = nthreads; s->seed = seed;
        std::memset(&s->reply, 0, sizeof(s->reply));
        return make(s);
    } catch (...) { return nullptr; }
}

hyq_backend *hyq_sim_noisy_new(const hyq_hardware *hw, const hyq_sim_options *o, hyq_compile_fn cb, void *compiler, uint64_t seed) {
    if (!hw || !o || !cb || o->struct_size != sizeof(hyq_sim_options)) return nullptr;
    if (o->method != HYQ_SIM_PTM_PAULI && o->method != HYQ_SIM_DENSITY_MAT && o->method != HYQ_SIM_SUPEROP_2N && o->method != HYQ_SIM_TRAJECTORIES)
        return nullptr;  // NATIVE_SV noiseless only; TRAJECTORIES noisy only; others deferred
    if (o->noise_order < HYQ_NOISE_DEPOL_FIRST || o->noise_order > HYQ_NOISE_DIRECT_PTM) return nullptr;
    if (o->two_q_noise_model != HYQ_2Q_CORRELATED_DEPOL && o->two_q_noise_model != HYQ_2Q_LOCAL_DEPOL) return nullptr;
    if (o->cp_policy < HYQ_CP_STRICT || o->cp_policy > HYQ_CP_RESCALE_TIME) return nullptr;
    if ((o->fuse_superops != 0 && o->fuse_superops != 1) || o->cache_block_qubits < 1 || o->cache_block_qubits > 10) return nullptr;
    if (o->twirl_samples < 0 || (o->analytic_shots != 0 && o->analytic_shots != 1) || o->nthreads < 0) return nullptr;
    if (o->overrot_axis < HYQ_OVERROT_NONE || o->overrot_axis > HYQ_OVERROT_Z || !std::isfinite(o->overrot_angle_rad)) return nullptr;
    if (hw->nqubits < 1 || hw->nqubits > 4096 || hw->npairs < 0 || (hw->native_mask >> HYQ_PAULI_ROT) != 0u) return nullptr;
    if (!hw->T1 || !hw->T2 || !hw->t1 || !hw->ro_u || !hw->ro_d) return nullptr;
    if (o->noise_order != HYQ_NOISE_DIRECT_PTM && !hw->eps1) return nullptr;
    if (hw->npairs > 0 && (!hw->pairs || !hw->t2 || (o->noise_order != HYQ_NOISE_DIRECT_PTM && !hw->eps2))) return nullptr;
    if (o->noise_order == HYQ_NOISE_DIRECT_PTM && (!hw->gst_ptm1 || (hw->npairs > 0 && !hw->gst_ptm2))) return nullptr;
    for (int32_t e = 0; e < hw->npairs; ++e) {
        const int32_t a = hw->pairs[2 * e], b = hw->pairs[2 * e + 1];
        if (a < 0 || b < 0 || a >= hw->nqubits || b >= hw->nqubits || a == b) return nullptr;
    }
    try {
        Impl *s = new Impl;
        s->o = *o; s->noisy = true; s->method = o->method; s->nthreads = o->nthreads; s->seed = seed;
        s->cb = cb; s->compiler = compiler;
        s->nq = hw->nqubits; s->npairs = hw->npairs; s->vrz = hw->virtual_rz ? 1 : 0;
        s->pairs.assign(hw->pairs, hw->pairs + 2 * (size_t)hw->npairs);
        if (o->noise_order == HYQ_NOISE_DIRECT_PTM) {
            s->gst1.assign(hw->gst_ptm1, hw->gst_ptm1 + 16 * (size_t)hw->nqubits);
            if (hw->npairs > 0) s->gst2.assign(hw->gst_ptm2, hw->gst_ptm2 + 256 * (size_t)hw->npairs);
        }
        s->Vu = o->overrot_axis == HYQ_OVERROT_XY ? m_rx(o->overrot_angle_rad) : m_rz(o->overrot_angle_rad);
        s->V = ptm_of_unitary(s->Vu, 1);
        std::memset(&s->reply, 0, sizeof(s->reply));
        calibrate(s, hw);
        return make(s);
    } catch (...) { return nullptr; }
}

#ifdef HYQ_SIM_GPU_GLUE
/* r021a public GPU constructors (include/hyq/gpu.h): the CPU constructor validates and calibrates exactly as for the
   CPU engine, then the backend is bound to a device context; NULL on a CPU-only build (no context can be created) */
static hyq_backend *gpu_attach(hyq_backend *b, int32_t device_id) {
    if (!b) return nullptr;
    hyq_gpu_ctx *g = nullptr;
    if (hyq_gpu_ctx_create(device_id, &g) < 0 || !g) { b->destroy(b->self); return nullptr; }
    static_cast<Sim *>(b->self)->impl->gpu = g;
    return b;
}
hyq_backend *hyq_sim_gpu_noiseless_new(int32_t method, int32_t device_id, uint64_t seed) {
    if (method != HYQ_SIM_NATIVE_SV && method != HYQ_SIM_PTM_PAULI && method != HYQ_SIM_SUPEROP_2N) return nullptr;
    if (device_id < 0 || device_id >= hyq_gpu_dev_count()) return nullptr;
    return gpu_attach(hyq_sim_noiseless_new(method, 0, seed), device_id);
}
hyq_backend *hyq_sim_gpu_noisy_new(const hyq_hardware *hw, const hyq_sim_options *opts, hyq_compile_fn compile_cb, void *compiler,
                                   int32_t device_id, uint64_t seed) {
    if (!opts || opts->struct_size != sizeof(hyq_sim_options)) return nullptr;
    if (opts->method != HYQ_SIM_PTM_PAULI && opts->method != HYQ_SIM_SUPEROP_2N && opts->method != HYQ_SIM_TRAJECTORIES) return nullptr;
    if (device_id < 0 || device_id >= hyq_gpu_dev_count()) return nullptr;
    return gpu_attach(hyq_sim_noisy_new(hw, opts, compile_cb, compiler, seed), device_id);
}
/* test-only hook (not in any public header): total device bytes this GPU backend may hold (0 = live free memory) */
int hyq_gpu__set_vram_limit_for_test(hyq_backend *b, uint64_t bytes) {
    if (!b || !b->self) return HYQ_E_ARG;
    Impl *s = static_cast<Sim *>(b->self)->impl;
    if (!s || !s->gpu) return HYQ_E_UNSUPPORTED;
    hyq_gpu_ctx_set_vram_limit(s->gpu, bytes);
    return HYQ_OK;
}
#endif

/* test-only introspection (not in the frozen headers): last PTM plan op counts {kind1, kind2, kind3, passes};
   after a SUPEROP_2N run: {1-rail ops, 2-rail ops, 2-rail nonzeros, passes} */
int hyq_sim__debug_counts(const hyq_backend *b, int32_t out[4]) {
    if (!b || !b->self || !out) return HYQ_E_ARG;
    const Impl *s = static_cast<const Sim *>(b->self)->impl;
    for (int i = 0; i < 4; ++i) out[i] = s->dbg[i];
    return HYQ_OK;
}

}  // extern "C"
