// One call from Python, everything else here: hardware config -> library of noisy native gates ->
// fused plan per fold -> bind angles -> evolve -> energy, readout, shot noise -> ZNE -> SPSA.
//
//   build:  g++ -std=c++17 -O3 -march=native -ffast-math -fopenmp -shared -fPIC noisy_core.cpp -o libnoisycore.so
//
// State: r_P = Tr(P rho), base-4 digit q of the index = Pauli on qubit q (I,X,Y,Z = 0,1,2,3).
#include "pauli_engine.cpp"
#include <array>
#include <cmath>
#include <complex>
#include <cstring>
#include <random>
#include <stdexcept>
#include <string>

typedef std::array<double, 16> M4;
typedef std::array<double, 256> M16;
static const double PI = 3.14159265358979323846;

extern "C" {
struct Hardware {                       // times in microseconds, errors are average gate infidelities
    int n; const double *T1, *T2, *T2star, *eps1, *t1, *ro_u, *ro_d;      // ro_u = P(read 1 | 0), ro_d = P(read 0 | 1)
    int npairs; const int* pairs; const double *eps2, *t2;
};
struct Circuit {                        // native gates; angle a = off[a] + sum coef[k]*theta[idx[k]], k in ptr[a]..ptr[a+1]
    int nops; const int *kind, *q0, *q1, *ang;                            // kind: 0 RZ (virtual), 1 SX, 2 X, 3 CZ, 4 CX, 5 PRX(theta, phi)
    int nang; const int *ptr, *idx; const double *coef, *off; int nparams;
};
struct Observable { int nterms, nq; const signed char* paulis; const double* c; const int* layout; };  // layout[virtual] = physical
struct Options {
    int noise, twirl, correlated, idle, dd, readout, ro_mitigate, clip, fold1q;   // switches
    int nfold, fold[8], zne;                                              // zne: 0 none, 1 exponential, 2 Richardson
    double shots; int blk;                                                // total shots per energy (0 = exact), cache block
};
}

// ------------------------------------------------------------------ small matrices and channels
static M4 eye4() { M4 m{}; for (int i = 0; i < 4; ++i) m[5 * i] = 1; return m; }
static M4 mul(const M4& a, const M4& b) { M4 r{}; for (int i = 0; i < 4; ++i) for (int k = 0; k < 4; ++k) for (int j = 0; j < 4; ++j) r[4 * i + j] += a[4 * i + k] * b[4 * k + j]; return r; }
static M16 mul(const M16& a, const M16& b) { M16 r{}; for (int i = 0; i < 16; ++i) for (int k = 0; k < 16; ++k) if (a[16 * i + k] != 0) for (int j = 0; j < 16; ++j) r[16 * i + j] += a[16 * i + k] * b[16 * k + j]; return r; }
static M16 kron(const M4& hi, const M4& lo) { M16 r{}; for (int i = 0; i < 16; ++i) for (int j = 0; j < 16; ++j) r[16 * i + j] = hi[4 * (i >> 2) + (j >> 2)] * lo[4 * (i & 3) + (j & 3)]; return r; }
static M4 rz(double t) { M4 m = eye4(); m[5] = m[10] = cos(t); m[6] = -sin(t); m[9] = sin(t); return m; }
static M4 rx(double t) { M4 m = eye4(); m[10] = m[15] = cos(t); m[11] = -sin(t); m[14] = sin(t); return m; }

// relaxation after depolarizing of strength 1-lam, zero temperature (Aer's order)
static M4 relax(double t, double T1, double T2, double lam) {
    if (!(T2 > 0 && T2 <= 2 * T1 * (1 + 1e-12))) throw std::runtime_error("need 0 < T2 <= 2*T1");
    M4 m{}; m[0] = 1; m[5] = m[10] = lam * exp(-t / T2); m[12] = 1 - exp(-t / T1); m[15] = lam * exp(-t / T1); return m;
}
static double str(double t, double T1, double T2) { return exp(-t / T1) + 2 * exp(-t / T2); }

static M16 ptm2(bool cx) {              // CZ, or CX with the first (low) qubit as control
    typedef std::complex<double> C; const C P[4][4] = {{1, 0, 0, 1}, {0, 1, 1, 0}, {0, C(0, -1), C(0, 1), 0}, {1, 0, 0, -1}};
    int p[4] = {0, 1, 2, 3}; double s[4] = {1, 1, 1, 1}; if (cx) std::swap(p[1], p[3]); else s[3] = -1;      // U|j> = s_j |p_j>
    M16 R{}; for (int a = 0; a < 16; ++a) for (int b = 0; b < 16; ++b) { C t = 0;
        for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j)       // Tr(Pa U Pb U^dag) / 4
            t += P[a >> 2][2 * (p[j] >> 1) + (p[i] >> 1)] * P[a & 3][2 * (p[j] & 1) + (p[i] & 1)] * s[i] * s[j] * P[b >> 2][2 * (i >> 1) + (j >> 1)] * P[b & 3][2 * (i & 1) + (j & 1)];
        R[16 * a + b] = std::round(t.real() / 4 * 1e12) / 1e12; }
    return R;
}

struct Factor { int type; int ang; double sgn; M4 m; };                 // type 0 constant, 1 RZ(sgn*angle), 2 RX(sgn*angle)
struct Block { int q; std::vector<Factor> f; };                          // later factors act later
struct Step { int block, a, b, kind; std::vector<double> m; };           // block >= 0: one-qubit block, else fixed two-qubit gate

struct Job {
    Hardware h; Options o; int n, nparams; std::string err;
    std::vector<int> akind, aq0, aq1, aang, ptr, idx; std::vector<double> coef, off;
    std::vector<Block> blocks[8]; std::vector<Step> steps[8];
    double c0 = 0; std::vector<uint64_t> tix; std::vector<double> tc; std::vector<std::vector<int>> groups; std::vector<double> gw;
    std::vector<double> r, mats, ang; std::vector<int> kinds, qs;
    std::vector<double> T1, T2, T2s, e1, t1, ru, rd, e2, t2; std::vector<int> pairs;

    int pair_index(int a, int b) const { for (int i = 0; i < h.npairs; ++i) if ((pairs[2 * i] == a && pairs[2 * i + 1] == b) || (pairs[2 * i] == b && pairs[2 * i + 1] == a)) return i;
        throw std::runtime_error("two-qubit gate on uncoupled pair " + std::to_string(a) + "," + std::to_string(b)); }

    // ---- the library of noisy native gates
    M4 noise1(int q) const {
        const double s = str(t1[q], T1[q], T2[q]); double lam = 3 * (1 - 2 * e1[q]) / s;
        if (lam > 1 + 1e-12) { if (!o.clip) throw std::runtime_error("one-qubit error of qubit " + std::to_string(q) + " is below its T1/T2 floor"); lam = 1; }
        return relax(t1[q], T1[q], T2[q], std::min(lam, 1.));
    }
    M16 noise2(int a, int b, int p) const {
        const double sa = str(t2[p], T1[a], T2[a]), sb = str(t2[p], T1[b], T2[b]), e = e2[p]; double lam;
        if (o.correlated) lam = 5 * (3 - 4 * e) / ((1 + sa) * (1 + sb) - 1);
        else lam = (-(sa + sb) + sqrt((sa + sb) * (sa + sb) + 4 * sa * sb * (15 - 20 * e))) / (2 * sa * sb);
        if (lam > 1 + 1e-12) { if (!o.clip) throw std::runtime_error("two-qubit error of pair " + std::to_string(a) + "," + std::to_string(b) + " is below its T1/T2 floor"); lam = 1; }
        lam = std::min(lam, 1.);
        if (!o.correlated) return kron(relax(t2[p], T1[b], T2[b], lam), relax(t2[p], T1[a], T2[a], lam));
        M16 D{}; D[0] = 1; for (int i = 1; i < 16; ++i) D[17 * i] = lam;
        return mul(kron(relax(t2[p], T1[b], T2[b], 1), relax(t2[p], T1[a], T2[a], 1)), D);
    }
    Step gate2(int kind, int a, int b, int fold) const {                  // noisy, twirled, folded: one fixed matrix
        const M16 G = ptm2(kind == 4); M16 N{}; for (int i = 0; i < 16; ++i) N[17 * i] = 1;
        const int p = pair_index(a, b);
        if (o.noise) { N = noise2(a, b, p); if (o.twirl) for (int i = 0; i < 16; ++i) for (int j = 0; j < 16; ++j) if (i != j) N[16 * i + j] = 0; }
        const M16 A = mul(N, G); M16 M = A; for (int f = 1; f < fold; ++f) M = mul(A, M);           // CZ and CX are self-inverse
        Step s{-1, a, b, 2, {}}; std::vector<double> mono(32);
        for (int i = 0; i < 16; ++i) { int c = 0; for (int j = 0; j < 16; ++j) if (fabs(M[16 * i + j]) > 1e-15) { ++c; mono[i] = j; mono[16 + i] = M[16 * i + j]; } if (c > 1) s.kind = 3; }
        s.m = s.kind == 2 ? mono : std::vector<double>(M.begin(), M.end()); return s;
    }

    // ---- fuse everything between two-qubit gates, once per fold
    void build(int fi) {
        const int fold = o.fold[fi]; auto& B = blocks[fi]; auto& S = steps[fi]; std::vector<std::vector<Factor>> pend(n); std::vector<double> clock(n, 0); std::vector<char> touched(n, 0);
        auto add = [&](int q, Factor f) { auto& v = pend[q]; if (f.type == 0 && !v.empty() && v.back().type == 0) v.back().m = mul(f.m, v.back().m); else v.push_back(f); };
        auto con = [&](int q, const M4& m) { add(q, {0, 0, 0, m}); };
        auto idle = [&](int q, double t) {
            if (!o.noise || !o.idle || t <= 1e-9 || !touched[q]) return;   // still in |0>: relaxation does nothing
            if (o.dd && t >= 2 * t1[q]) { con(q, relax(t - 2 * t1[q], T1[q], T2[q], 1)); con(q, noise1(q)); con(q, noise1(q)); }  // two pulses, slow noise echoed
            else con(q, relax(t, T1[q], T2s[q], 1));                       // no pulses: T2*
        };
        auto flush = [&](int q) { if (pend[q].empty()) return; S.push_back({(int)B.size(), q, 0, 1, {}}); B.push_back({q, pend[q]}); pend[q].clear(); };
        for (size_t i = 0; i < akind.size(); ++i) {
            const int k = akind[i], a = aq0[i], b = aq1[i];
            if (k == 0) { add(a, {1, aang[i], 1, {}}); continue; }        // virtual: no time, no noise
            if (k == 1 || k == 2 || k == 5) {
                const int reps = o.fold1q ? fold : 1;                      // G (G^dag G)^m, noise after every pulse
                for (int f = 0; f < reps; ++f) { const double s = f % 2 ? -1 : 1;
                    if (k == 5) { add(a, {1, aang[i] + 1, -1, {}}); add(a, {2, aang[i], s, {}}); add(a, {1, aang[i] + 1, 1, {}}); }
                    else con(a, rx(s * (k == 1 ? PI / 2 : PI)));
                    if (o.noise) con(a, noise1(a)); }
                clock[a] += reps * t1[a]; touched[a] = 1; continue;
            }
            const double t0 = std::max(clock[a], clock[b]); idle(a, t0 - clock[a]); idle(b, t0 - clock[b]); flush(a); flush(b);
            S.push_back(gate2(k, a, b, fold)); clock[a] = clock[b] = t0 + fold * t2[pair_index(a, b)]; touched[a] = touched[b] = 1;
        }
        const double end = *std::max_element(clock.begin(), clock.end());
        for (int q = 0; q < n; ++q) {
            idle(q, end - clock[q]);
            if (o.readout) { const double f = 1 - ru[q] - rd[q], g = o.ro_mitigate ? 0 : rd[q] - ru[q];            // mitigation assumes twirled readout
                M4 m{}; m[0] = 1; for (int i = 1; i < 4; ++i) { m[5 * i] = f; m[4 * i] = g; } con(q, m); }        // same map for X, Y, Z: the basis is rotated first
            flush(q);
        }
    }

    Job(const Hardware& H, const Circuit& C, const Observable& O, const Options& o_) : h(H), o(o_), n(H.n), nparams(C.nparams) {
        auto cp = [&](const double* p, int k) { return std::vector<double>(p, p + k); };
        T1 = cp(H.T1, n); T2 = cp(H.T2, n); T2s = cp(H.T2star, n); e1 = cp(H.eps1, n); t1 = cp(H.t1, n); ru = cp(H.ro_u, n); rd = cp(H.ro_d, n); e2 = cp(H.eps2, H.npairs); t2 = cp(H.t2, H.npairs); pairs.assign(H.pairs, H.pairs + 2 * H.npairs);
        akind.assign(C.kind, C.kind + C.nops); aq0.assign(C.q0, C.q0 + C.nops); aq1.assign(C.q1, C.q1 + C.nops); aang.assign(C.ang, C.ang + C.nops);
        ptr.assign(C.ptr, C.ptr + C.nang + 1); idx.assign(C.idx, C.idx + ptr.back()); coef = cp(C.coef, ptr.back()); off = cp(C.off, C.nang); ang.resize(C.nang);
        if (n < 1 || n > 15) throw std::runtime_error("1 to 15 qubits");
        if (o.nfold < 1 || o.nfold > 8) throw std::runtime_error("1 to 8 folds"); for (int i = 0; i < o.nfold; ++i) if (o.fold[i] < 1 || o.fold[i] % 2 == 0) throw std::runtime_error("folds must be odd");
        for (int i = 0; i < C.nops; ++i) if (aq0[i] < 0 || aq0[i] >= n || ((akind[i] == 3 || akind[i] == 4) && (aq1[i] < 0 || aq1[i] >= n))) throw std::runtime_error("qubit index out of range");
        for (int i = 0; i < o.nfold; ++i) build(i);
        for (int t = 0; t < O.nterms; ++t) { uint64_t x = 0; double c = O.c[t];
            for (int q = 0; q < O.nq; ++q) { const int p = O.paulis[t * O.nq + q]; x |= (uint64_t)p << 2 * O.layout[q]; if (p && o.readout && o.ro_mitigate) c /= 1 - ru[O.layout[q]] - rd[O.layout[q]]; }
            if (x) { tix.push_back(x); tc.push_back(c); } else c0 += c; }
        std::vector<int> ord(tc.size()); for (size_t i = 0; i < ord.size(); ++i) ord[i] = i; std::stable_sort(ord.begin(), ord.end(), [&](int a, int b) { return fabs(tc[a]) > fabs(tc[b]); });
        std::vector<uint64_t> base;                                        // greedy qubit-wise commuting measurement groups
        for (int t : ord) { size_t g = 0; for (; g < base.size(); ++g) { bool ok = true; for (int q = 0; q < n && ok; ++q) { int a = base[g] >> 2 * q & 3, b = tix[t] >> 2 * q & 3; ok = !a || !b || a == b; } if (ok) break; }
            if (g == base.size()) { base.push_back(0); groups.push_back({}); gw.push_back(0); } base[g] |= tix[t]; groups[g].push_back(t); gw[g] += fabs(tc[t]); }
        r.resize(1ull << 2 * n);
    }

    void evolve(const double* th, int fi) {
        for (size_t a = 0; a < ang.size(); ++a) { double x = off[a]; for (int k = ptr[a]; k < ptr[a + 1]; ++k) x += coef[k] * th[idx[k]]; ang[a] = x; }
        const auto& S = steps[fi]; const size_t m = S.size(); mats.resize(256 * m); kinds.resize(m); qs.resize(2 * m);
        for (size_t i = 0; i < m; ++i) { double* d = &mats[256 * i]; kinds[i] = S[i].kind; qs[2 * i] = S[i].a; qs[2 * i + 1] = S[i].b;
            if (S[i].block < 0) { std::copy(S[i].m.begin(), S[i].m.end(), d); continue; }
            M4 x = eye4(); for (const Factor& f : blocks[fi][S[i].block].f) x = mul(f.type == 0 ? f.m : f.type == 1 ? rz(f.sgn * ang[f.ang]) : rx(f.sgn * ang[f.ang]), x);
            std::copy(x.begin(), x.end(), d); }
        std::fill(r.begin(), r.end(), 0.); for (uint64_t b = 0; b < 1ull << n; ++b) { uint64_t x = 0; for (int q = 0; q < n; ++q) if (b >> q & 1) x |= 3ull << 2 * q; r[x] = 1; }
        pauli_run(r.data(), n, (int)m, kinds.data(), qs.data(), mats.data(), o.blk ? o.blk : 6);
    }
    double energy() const { double e = c0; for (size_t t = 0; t < tc.size(); ++t) e += tc[t] * r[tix[t]]; return e; }
    double sigma(double shots) const {                                     // <PiPj> is one more lookup: the index is the xor
        double W = 0, v = 0; for (double w : gw) W += w;
        for (size_t g = 0; g < groups.size(); ++g) { double s = 0; const auto& G = groups[g];
            for (size_t i = 0; i < G.size(); ++i) { const double ri = r[tix[G[i]]]; s += tc[G[i]] * tc[G[i]] * (1 - ri * ri);
                for (size_t j = 0; j < i; ++j) s += 2 * tc[G[i]] * tc[G[j]] * (r[tix[G[i]] ^ tix[G[j]]] - ri * r[tix[G[j]]]); }
            v += std::max(s, 0.) / (shots * gw[g] / W); }
        return sqrt(v);
    }
    // out: [estimate, then (exact E, sigma, sampled E) per fold]
    double eval(const double* th, double* out, std::mt19937_64* rng) {
        std::vector<double> E(o.nfold); std::normal_distribution<double> N(0, 1);
        for (int i = 0; i < o.nfold; ++i) { evolve(th, i); const double e = energy(), s = o.shots > 0 ? sigma(o.shots / o.nfold) : 0; E[i] = e + (rng && s > 0 ? s * N(*rng) : 0);
            if (out) { out[1 + 3 * i] = e; out[2 + 3 * i] = s; out[3 + 3 * i] = E[i]; } }
        double z = E[0];
        if (o.zne && o.nfold > 1) { bool ok = o.zne == 1; for (double e : E) ok &= (e - c0) * (E[0] - c0) > 0;
            if (ok) { double sx = 0, sy = 0, sxx = 0, sxy = 0; const int m = o.nfold; for (int i = 0; i < m; ++i) { const double x = o.fold[i], y = log(fabs(E[i] - c0)); sx += x; sy += y; sxx += x * x; sxy += x * y; }
                const double b = (m * sxy - sx * sy) / (m * sxx - sx * sx); z = c0 + (E[0] > c0 ? 1 : -1) * exp((sy - b * sx) / m); }
            else { z = 0; for (int i = 0; i < o.nfold; ++i) { double w = 1; for (int j = 0; j < o.nfold; ++j) if (j != i) w *= o.fold[j] / double(o.fold[j] - o.fold[i]); z += w * E[i]; } } }
        if (out) out[0] = z;
        return z;
    }
};

static thread_local std::string last_error;
extern "C" {
const char* nc_error() { return last_error.c_str(); }
Job* nc_new(const Hardware* h, const Circuit* c, const Observable* o, const Options* p) { try { return new Job(*h, *c, *o, *p); } catch (std::exception& e) { last_error = e.what(); return nullptr; } }
void nc_free(Job* j) { delete j; }
int nc_info(Job* j, int* out) { out[0] = (int)j->akind.size(); out[1] = (int)j->steps[0].size(); out[2] = (int)j->groups.size(); out[3] = (int)j->tc.size(); return 0; }
double nc_eval(Job* j, const double* theta, double* out, long long seed) { std::mt19937_64 g(seed); return j->eval(theta, out, seed >= 0 ? &g : nullptr); }
const double* nc_state(Job* j, const double* theta, int fold_index) { j->evolve(theta, fold_index); return j->r.data(); }
// Outcome probabilities of measuring every qubit in Z (fold index 0, readout error included if switched on).
void nc_zprobs(Job* j, const double* theta, double* p) {
    j->evolve(theta, 0); const uint64_t D = 1ull << j->n;
    for (uint64_t b = 0; b < D; ++b) { uint64_t x = 0; for (int q = 0; q < j->n; ++q) if (b >> q & 1) x |= 3ull << 2 * q; p[b] = j->r[x] / D; }
    for (uint64_t h = 1; h < D; h *= 2) for (uint64_t i = 0; i < D; i += 2 * h) for (uint64_t k = i; k < i + h; ++k) { const double a = p[k], b = p[k + h]; p[k] = a + b; p[k + h] = a - b; }
}
// Spall's SPSA. theta is updated in place, hist gets the mean of the two evaluations of every iteration.
double nc_spsa(Job* j, double* theta, int iters, double a, double c, double A, long long seed, double* hist) {
    std::mt19937_64 g(seed); const int m = j->nparams; std::vector<double> d(m), p(m), q(m);
    for (int k = 0; k < iters; ++k) { const double ak = a / pow(k + 1 + A, .602), ck = c / pow(k + 1, .101);
        for (int i = 0; i < m; ++i) { d[i] = g() & 1 ? 1 : -1; p[i] = theta[i] + ck * d[i]; q[i] = theta[i] - ck * d[i]; }
        const double y1 = j->eval(p.data(), nullptr, &g), y2 = j->eval(q.data(), nullptr, &g), s = ak * (y1 - y2) / (2 * ck);
        for (int i = 0; i < m; ++i) theta[i] -= s * d[i];
        if (hist) hist[k] = (y1 + y2) / 2; }
    return j->eval(theta, nullptr, &g);
}
}
