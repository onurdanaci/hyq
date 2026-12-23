// Density-matrix evolution in the Pauli basis: state r_P = Tr(P rho), 4^n REAL numbers, in place.
//
//   build:  g++ -O3 -march=native -ffast-math -fopenmp -shared -fPIC pauli_engine.cpp -o libpauli.so
//
// Qubit q is base-4 digit q of the index (I,X,Y,Z = 0,1,2,3). Operation kinds:
//   1: one qubit, 4x4 real transfer matrix (any gates and any noise, already fused offline)
//   2: two qubits, monomial: out[i] = coef[i] * in[src[i]]  (Clifford gate + Pauli noise, folded or not)
//   3: two qubits, dense 16x16 real transfer matrix (anything else)
// Same scheduling, cache blocking and SIMD-across-blocks as superop_engine.cpp, but rho being Hermitian
// is automatic here (real numbers), so half the memory and no mirror pass.
#include <algorithm>
#include <cstdint>
#include <cmath>
#include <vector>

typedef double vd __attribute__((vector_size(64)));
constexpr int W = 8;
struct Op { int kind, q[2]; const double* m; };             // m: 16 values, 16 src + 16 coef, or 256 values

static void one(vd* x, uint64_t N, uint64_t s, const double* m) {
    const bool tp = m[0] == 1 && m[1] == 0 && m[2] == 0 && m[3] == 0;
    for (uint64_t h = 0; h < N; h += 4 * s) for (uint64_t i = h; i < h + s; ++i) {
        const vd a = x[i], b = x[i + s], c = x[i + 2 * s], d = x[i + 3 * s];
        if (!tp) x[i] = m[0] * a + m[1] * b + m[2] * c + m[3] * d;
        for (int r = 1; r < 4; ++r) x[i + r * s] = m[4 * r] * a + m[4 * r + 1] * b + m[4 * r + 2] * c + m[4 * r + 3] * d;
    }
}
template <bool Mono> static void two(vd* x, uint64_t N, uint64_t s0, uint64_t s1, const double* m) {
    const uint64_t lo = std::min(s0, s1), hi = std::max(s0, s1);
    uint64_t off[16]; int src[16]; for (int i = 0; i < 16; ++i) { off[i] = (i & 3) * s0 + (i >> 2) * s1; if (Mono) src[i] = (int)m[i]; }
    for (uint64_t h = 0; h < N; h += 4 * hi) for (uint64_t k = h; k < h + hi; k += 4 * lo) for (uint64_t i = k; i < k + lo; ++i) {
        vd t[16]; for (int a = 0; a < 16; ++a) t[a] = x[i + off[a]];
        for (int a = 0; a < 16; ++a) {
            if (Mono) x[i + off[a]] = m[16 + a] * t[src[a]];
            else { vd z = m[16 * a] * t[0]; for (int b = 1; b < 16; ++b) z += m[16 * a + b] * t[b]; x[i + off[a]] = z; }
        }
    }
}

static uint64_t deposit4(uint64_t x, const std::vector<int>& pos) {
    uint64_t y = 0; for (size_t b = 0; b < pos.size(); ++b) y |= ((x >> 2 * b) & 3ull) << 2 * pos[b]; return y;
}

static void run_group(double* v, int n, const std::vector<Op>& ops, const std::vector<int>& act) {
    const int k = (int)act.size(); std::vector<int> out; std::vector<uint64_t> st(n, 0);
    for (int q = 0; q < n; ++q) if (std::find(act.begin(), act.end(), q) == act.end()) out.push_back(q);
    for (int i = 0; i < k; ++i) st[act[i]] = 1ull << 2 * i;
    const uint64_t K = 1ull << 2 * k, O = 1ull << 2 * (n - k); std::vector<uint64_t> in(K);
    for (uint64_t i = 0; i < K; ++i) in[i] = deposit4(i, act);
#pragma omp parallel
    {
        std::vector<vd> x(K);
#pragma omp for schedule(static)
        for (uint64_t o = 0; o < O; o += W) {
            const int w = (int)std::min<uint64_t>(W, O - o); uint64_t b[W]; for (int l = 0; l < W; ++l) b[l] = deposit4(o + (l < w ? l : 0), out);
            for (uint64_t i = 0; i < K; ++i) { double* p = (double*)&x[i]; for (int l = 0; l < W; ++l) p[l] = v[in[i] | b[l]]; }
            for (const Op& g : ops) {
                if (g.kind == 1) one(x.data(), K, st[g.q[0]], g.m);
                else if (g.kind == 2) two<true>(x.data(), K, st[g.q[0]], st[g.q[1]], g.m);
                else two<false>(x.data(), K, st[g.q[0]], st[g.q[1]], g.m);
            }
            for (uint64_t i = 0; i < K; ++i) { const double* p = (double*)&x[i]; for (int l = 0; l < w; ++l) v[in[i] | b[l]] = p[l]; }
        }
    }
}

// mats: 256 doubles per operation. Returns the number of passes over memory.
extern "C" int pauli_run(double* v, int n, int nops, const int* kind, const int* qs, const double* mats, int kmax) {
    std::vector<Op> todo; for (int i = 0; i < nops; ++i) todo.push_back({kind[i], {qs[2 * i], qs[2 * i + 1]}, mats + 256 * (size_t)i});
    const int k = std::max(std::min(kmax, n), std::min(2, n)); int passes = 0;
    while (!todo.empty()) {
        std::vector<Op> now, later; std::vector<char> blocked(n, 0), used(n, 0); int cnt = 0;
        for (const Op& g : todo) {
            const int nr = g.kind == 1 ? 1 : 2; bool ok = true; int add = 0;
            for (int i = 0; i < nr; ++i) { ok &= !blocked[g.q[i]]; add += !used[g.q[i]]; }
            if (ok && cnt + add <= k) { for (int i = 0; i < nr; ++i) used[g.q[i]] = 1; cnt += add; now.push_back(g); }
            else { for (int i = 0; i < nr; ++i) blocked[g.q[i]] = 1; later.push_back(g); }
        }
        for (int q = n - 1; q >= 0 && cnt < k; --q) if (!used[q]) { used[q] = 1; ++cnt; }
        std::vector<int> act; for (int q = 0; q < n; ++q) if (used[q]) act.push_back(q);
        run_group(v, n, now, act); todo.swap(later); ++passes;
    }
    return passes;
}
