// Matrix-free superoperator engine: evolves vec(rho) (column-major, 4^n amplitudes) in place.
//
//   build:  g++ -O3 -march=native -ffast-math -fopenmp -shared -fPIC superop_engine.cpp -o libsuperop.so
//
// A "rail" q is the bit pair (q, q+n) = (row bit, column bit) of rho. Two kinds of operation:
//   one rail :  a 4x4 superoperator S, e.g. noise * (U* x U), already fused offline
//   two rails:  a 4x4 unitary U, applied as U on the row bits and conj(U) on the column bits
// What it does beyond a gate-by-gate loop:
//   1. scheduling: pulls together operations on at most k rails, moving only past disjoint rails
//   2. cache blocking: loads a 4^k block once, applies the whole group in cache, stores it once
//   3. SIMD across 8 blocks, so every target qubit vectorises equally well
//   4. Hermiticity: only blocks with row <= column are computed, the rest is mirrored in tiles
#include <omp.h>
#include <algorithm>
#include <cstdint>
#include <vector>

typedef double vd __attribute__((vector_size(64)));
constexpr int W = 8;
struct Op { int nr, r[2]; const double* m; };

static inline uint64_t deposit(uint64_t x, const std::vector<int>& pos) {
    uint64_t y = 0;
    for (size_t b = 0; b < pos.size(); ++b) y |= ((x >> b) & 1ull) << pos[b];
    return y;
}

// 4x4 complex matrix (row-major, interleaved) on local bits b0 (low) and b1 (high)
static void apply4(vd* re, vd* im, int nbits, int b0, int b1, const double* m, double sgn) {
    const uint64_t t0 = 1ull << b0, t1 = 1ull << b1;
    const uint64_t lo = std::min(t0, t1), hi = std::max(t0, t1), N = 1ull << nbits;
    int perm[4] = {-1, -1, -1, -1}; bool is_perm = true;       // CNOT, SWAP, X...: move data only
    for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) {
        double a = m[2 * (4 * i + j)], b = m[2 * (4 * i + j) + 1];
        if (a == 0 && b == 0) continue;
        if (a == 1 && b == 0 && perm[i] < 0) perm[i] = j; else is_perm = false;
    }
    for (uint64_t h = 0; h < N; h += 2 * hi) for (uint64_t k = h; k < h + hi; k += 2 * lo) for (uint64_t i = k; i < k + lo; ++i) {
        const uint64_t p[4] = {i, i + t0, i + t1, i + t0 + t1};
        const vd r[4] = {re[p[0]], re[p[1]], re[p[2]], re[p[3]]}, s[4] = {im[p[0]], im[p[1]], im[p[2]], im[p[3]]};
        if (is_perm) { for (int a = 0; a < 4; ++a) if (perm[a] != a) { re[p[a]] = r[perm[a]]; im[p[a]] = s[perm[a]]; } continue; }
        for (int a = 0; a < 4; ++a) {
            const double* c = m + 8 * a;
            re[p[a]] = c[0] * r[0] + c[2] * r[1] + c[4] * r[2] + c[6] * r[3] - sgn * (c[1] * s[0] + c[3] * s[1] + c[5] * s[2] + c[7] * s[3]);
            im[p[a]] = c[0] * s[0] + c[2] * s[1] + c[4] * s[2] + c[6] * s[3] + sgn * (c[1] * r[0] + c[3] * r[1] + c[5] * r[2] + c[7] * r[3]);
        }
    }
}

static void run_group(double* v, int n, const std::vector<Op>& ops, std::vector<int> act) {
    const int k = (int)act.size(), o = n - k;
    std::vector<int> out, loc(n, -1);
    for (int q = 0; q < n; ++q) if (std::find(act.begin(), act.end(), q) == act.end()) out.push_back(q);
    for (int i = 0; i < k; ++i) loc[act[i]] = i;
    const uint64_t K = 1ull << k, B = K * K, O = 1ull << o;
    std::vector<uint64_t> in(K), ou(O);
    for (uint64_t i = 0; i < K; ++i) in[i] = deposit(i, act);
    for (uint64_t i = 0; i < O; ++i) ou[i] = deposit(i, out);
#pragma omp parallel
    {
        std::vector<vd> re(B), im(B);
#pragma omp for schedule(dynamic, 1)
        for (int64_t C_ = (int64_t)O - 1; C_ >= 0; --C_) {        // longest columns first
            const uint64_t C = C_;
            for (uint64_t R0 = 0; R0 <= C; R0 += W) {
                const int w = (int)std::min<uint64_t>(W, C - R0 + 1);
                uint64_t R[W]; for (int l = 0; l < W; ++l) R[l] = ou[R0 + (l < w ? l : 0)];
                for (uint64_t c = 0; c < K; ++c) { const uint64_t col = (ou[C] | in[c]) << n;
                    for (uint64_t r = 0; r < K; ++r) { double *x = (double*)&re[c * K + r], *y = (double*)&im[c * K + r];
                        for (int l = 0; l < W; ++l) { const double* z = v + 2 * (col | in[r] | R[l]); x[l] = z[0]; y[l] = z[1]; } } }
                for (const Op& g : ops) {
                    const int a = loc[g.r[0]];
                    if (g.nr == 1) apply4(re.data(), im.data(), 2 * k, a, a + k, g.m, 1.);
                    else { const int b = loc[g.r[1]];
                        apply4(re.data(), im.data(), 2 * k, a, b, g.m, 1.);
                        apply4(re.data(), im.data(), 2 * k, a + k, b + k, g.m, -1.); }
                }
                for (uint64_t c = 0; c < K; ++c) { const uint64_t col = (ou[C] | in[c]) << n;
                    for (uint64_t r = 0; r < K; ++r) { const double *x = (double*)&re[c * K + r], *y = (double*)&im[c * K + r];
                        for (int l = 0; l < w; ++l) { double* z = v + 2 * (col | in[r] | R[l]); z[0] = x[l]; z[1] = y[l]; } } }
            }
        }
    }
    if (o == 0) return;
    // Mirror the computed half, rho[c][r] = conj(rho[r][c]), in small tiles so that whole cache lines are used.
    const uint64_t N = 1ull << n, Q = 16; std::vector<uint64_t> id(N);
    for (uint64_t i = 0; i < O; ++i) for (uint64_t j = 0; j < K; ++j) id[ou[i] | in[j]] = i;
#pragma omp parallel for schedule(dynamic, 1)
    for (uint64_t J = 0; J < N; J += Q) for (uint64_t I = 0; I <= J; I += Q)
        for (uint64_t c = J; c < std::min(J + Q, N); ++c) for (uint64_t r = I; r < std::min(I + Q, c); ++r) {
            double *a = v + 2 * ((c << n) | r), *b = v + 2 * ((r << n) | c);
            if (id[r] > id[c]) std::swap(a, b);                  // a was computed, b is its mirror
            b[0] = a[0]; b[1] = -a[1];
        }
}

// returns the number of passes over memory
extern "C" int superop_run(double* v, int n, int nops, const int* nr, const int* rails, const double* mats, int kmax) {
    std::vector<Op> todo; for (int i = 0; i < nops; ++i) todo.push_back({nr[i], {rails[2 * i], rails[2 * i + 1]}, mats + 32 * i});
    const int k = std::max(std::min(kmax, n), std::min(2, n)); int passes = 0;
    while (!todo.empty()) {
        std::vector<Op> now, later; std::vector<char> blocked(n, 0), used(n, 0); int cnt = 0;
        for (const Op& g : todo) {
            bool ok = true; int add = 0;
            for (int i = 0; i < g.nr; ++i) { ok &= !blocked[g.r[i]]; add += !used[g.r[i]]; }
            if (ok && cnt + add <= k) { for (int i = 0; i < g.nr; ++i) used[g.r[i]] = 1; cnt += add; now.push_back(g); }
            else { for (int i = 0; i < g.nr; ++i) blocked[g.r[i]] = 1; later.push_back(g); }
        }
        for (int q = n - 1; q >= 0 && cnt < k; --q) if (!used[q]) { used[q] = 1; ++cnt; }   // pad with high rails: keeps low bits contiguous
        std::vector<int> act; for (int q = 0; q < n; ++q) if (used[q]) act.push_back(q);
        run_group(v, n, now, act); todo.swap(later); ++passes;
    }
    return passes;
}
