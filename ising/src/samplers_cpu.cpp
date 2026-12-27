// qising: deterministic CPU samplers (CPU_SA, CPU_TABU, CPU_SQA_PIMC) and the
// qising_sample_bqm / qising_sample_hubo dispatch.
//
// Determinism: every read (OPTIMIZE) or Markov chain (SAMPLE_DIST) owns a
// SplitMix64 stream keyed on (seed, first read id, purpose tag); OpenMP only
// distributes whole reads/chains, so outputs are bitwise identical for any
// thread count. Reported energies are recomputed exactly in FP64 on the
// caller's model (including E_0), never taken from incremental bookkeeping.
#include "qising_internal.hpp"

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cstdlib>
#include <memory>

#ifdef _OPENMP
#include <omp.h>
#define QISING_PRAGMA(x) _Pragma(#x)
#else
#define QISING_PRAGMA(x)
#endif

using namespace qisingi;

namespace {

enum : uint64_t { TAG_CAL = 1, TAG_SA = 2, TAG_SA_DIST = 3, TAG_TABU = 4, TAG_SQA = 5, TAG_SQA_DIST = 6 };

// ---- energy models -------------------------------------------------------------------
// Spins are int8 +-1; F is a per-configuration local-field cache (BQM only).
// The dynamics run on a copy scaled by 2^-sh: sh = 0 unless max(|h|, |J|) =
// f 2^e leaves the window e in [-960, 960], and then the max is moved to the
// window edge (exact powers of two). Every Metropolis / tabu decision is the
// one of the unscaled model, fields and energy differences stay finite for
// 1e308 and normal for subnormal models, and nothing is flushed for ordinary
// multi-scale models (a 1e-200 field next to a 1e200 coupler keeps its value).
// Temperatures and transverse fields are mapped into these units as Temp
// values (below). energy() is the offset-free scaled energy used for internal
// comparisons only; the reported energies are recomputed on the caller's model.
inline int scale_exp(double m) {
    int e = 0;
    if (m > 0.0 && std::isfinite(m)) (void)std::frexp(m, &e);
    return e > 960 ? e - 960 : (e < -960 ? e + 960 : 0);
}

// A positive temperature-like factor m 2^e (m in [0.5, 1)) that is never
// clamped: beta * dE is formed as ldexp(m dE, e) when 2^e is out of range,
// else as v * dE with v = m 2^e (identical bits, the common fast path).
struct Temp {
    double m = 0.0, v = 0.0;
    int e = 0;
    bool fast = true;
    static Temp of(double x, int sh) {  // x 2^sh, x >= 0 finite
        Temp t;
        if (!(x > 0.0)) return t;
        int ex = 0;
        t.m = std::frexp(x, &ex);
        t.e = ex + sh;
        t.fast = t.e > -1000 && t.e < 1000;
        t.v = t.fast ? std::ldexp(t.m, t.e) : 0.0;
        return t;
    }
    static Temp from_log2(double L) {
        const double fl = std::floor(L);
        return of(std::exp2(L - fl), (int)fl);
    }
    bool zero() const { return m == 0.0; }
    double mul(double d) const { return fast ? v * d : std::ldexp(m * d, e); }
    double log2v() const { return std::log2(m) + (double)e; }
    Temp div(double P) const { return zero() ? *this : of(m / P, e); }
    bool less(const Temp &o) const {
        if (zero() || o.zero()) return zero() && !o.zero();
        return e != o.e ? e < o.e : m < o.m;
    }
};

struct BqmModel {
    const qising_bqm_t *b;
    int e = 0;
    std::vector<double> h, cv, uv;
    double mx = 0.0;
    explicit BqmModel(const qising_bqm_t *bb) : b(bb), e(scale_exp(bb->max_abs)) {
        h.resize(b->h.size());
        cv.resize(b->cv.size());
        uv.resize(b->uval.size());
        for (size_t i = 0; i < h.size(); ++i) h[i] = std::ldexp(b->h[i], -e);
        for (size_t k = 0; k < cv.size(); ++k) cv[k] = std::ldexp(b->cv[k], -e);
        for (size_t k = 0; k < uv.size(); ++k) uv[k] = std::ldexp(b->uval[k], -e);
        mx = std::ldexp(b->max_abs, -e);
    }
    int32_t n() const { return b->n; }
    int exp2() const { return e; }
    double scale() const { return mx; }
    void init(const int8_t *s, double *F) const {
        for (int32_t i = 0; i < b->n; ++i) {
            double f = h[(size_t)i];
            for (int64_t k = b->rp[(size_t)i]; k < b->rp[(size_t)i + 1]; ++k)
                f += cv[(size_t)k] * (double)s[b->ci[(size_t)k]];
            F[i] = f;  // F_i = h_i + sum_l J_il s_l
        }
    }
    double delta(const int8_t *s, const double *F, int32_t i) const { return -2.0 * (double)s[i] * F[i]; }
    void flip(int8_t *s, double *F, int32_t i) const {  // O(deg) local-field update
        s[i] = (int8_t)-s[i];
        const double t = 2.0 * (double)s[i];
        for (int64_t k = b->rp[(size_t)i]; k < b->rp[(size_t)i + 1]; ++k) F[b->ci[(size_t)k]] += t * cv[(size_t)k];
    }
    double energy(const int8_t *s) const {
        KSum en;
        for (int32_t i = 0; i < b->n; ++i) en.add(h[(size_t)i] * (double)s[i]);
        for (size_t k = 0; k < uv.size(); ++k) en.add(uv[k] * (double)(s[b->urow[k]] * s[b->ucol[k]]));
        return en.value();
    }
};

// Native k-local hypergraph model (no quadratization): used in SAMPLE_DIST.
struct HuboModel {
    const qising_hubo_t *hb;
    int e = 0;
    std::vector<double> coef;
    double mx = 0.0;
    explicit HuboModel(const qising_hubo_t *h) : hb(h), e(scale_exp(h->max_abs)) {
        coef.resize(hb->coef.size());
        for (size_t t = 0; t < coef.size(); ++t) coef[t] = std::ldexp(hb->coef[t], -e);
        mx = std::ldexp(hb->max_abs, -e);
    }
    int32_t n() const { return hb->n; }
    int exp2() const { return e; }
    double scale() const { return mx; }
    void init(const int8_t *, double *) const {}
    double delta(const int8_t *s, const double *, int32_t i) const {
        double d = 0.0;
        for (int64_t a = hb->inc_ptr[(size_t)i]; a < hb->inc_ptr[(size_t)i + 1]; ++a) {
            const size_t t = (size_t)hb->inc_term[(size_t)a];
            const double c = coef[t];
            if (hb->vartype == QISING_VARTYPE_SPIN) {
                double p = 1.0;
                for (int64_t k = hb->tp[t]; k < hb->tp[t + 1]; ++k) p *= (double)s[hb->tv[(size_t)k]];
                d += -2.0 * c * p;
            } else {  // binary: x_i' - x_i = -s_i
                bool on = true;
                for (int64_t k = hb->tp[t]; k < hb->tp[t + 1]; ++k) {
                    int32_t j = hb->tv[(size_t)k];
                    if (j != i && s[j] < 0) {
                        on = false;
                        break;
                    }
                }
                if (on) d += -c * (double)s[i];
            }
        }
        return d;
    }
    void flip(int8_t *s, double *, int32_t i) const { s[i] = (int8_t)-s[i]; }
    double energy(const int8_t *s) const {
        KSum en;
        for (size_t t = 0; t < coef.size(); ++t) {
            double p = 1.0;
            for (int64_t k = hb->tp[t]; k < hb->tp[t + 1]; ++k) {
                const int8_t v = s[hb->tv[(size_t)k]];
                if (hb->vartype == QISING_VARTYPE_BINARY) {
                    if (v < 0) {
                        p = 0.0;
                        break;
                    }
                } else {
                    p *= (double)v;
                }
            }
            en.add(coef[t] * p);
        }
        return en.value();
    }
};

struct Plan {
    qising_sample_options_t o;
    int nthreads = 1;
};

int32_t validate(qising_context_t *ctx, const qising_sample_options_t *in, Plan &p) {
    if (in) {
        if (!size_ok(in)) return fail(ctx, QISING_E_ARG, "qising: sample options struct_size mismatch");
        p.o = *in;
        p.o.struct_size = sizeof p.o;
    } else {
        qising_sample_options_init(&p.o);
    }
    const qising_sample_options_t &o = p.o;
    if (o.backend < 0 || o.backend > QISING_BACKEND_REF_KRYLOV_FP64) return fail(ctx, QISING_E_ARG, "qising: unknown backend");
    if (o.mode != QISING_MODE_OPTIMIZE && o.mode != QISING_MODE_SAMPLE_DIST) return fail(ctx, QISING_E_ARG, "qising: unknown mode");
    if (o.num_reads < 1 || o.num_sweeps < 1) return fail(ctx, QISING_E_ARG, "qising: num_reads and num_sweeps must be >= 1");
    const double reals[] = {o.beta_min, o.beta_max, o.beta, o.gamma, o.gamma_start, o.gamma_end, o.penalty_safety, o.chain_kappa};
    for (double x : reals)
        if (!is_finite(x)) return fail(ctx, QISING_E_ARG, "qising: non-finite sample option");
    if (!(o.beta > 0.0)) return fail(ctx, QISING_E_ARG, "qising: beta must be > 0");
    if (o.gamma < 0.0 || o.gamma_end < 0.0) return fail(ctx, QISING_E_ARG, "qising: transverse fields must be >= 0");
    if (!(o.penalty_safety > 0.0)) return fail(ctx, QISING_E_ARG, "qising: penalty_safety must be > 0");
    if (!(o.chain_kappa > 0.0)) return fail(ctx, QISING_E_ARG, "qising: chain_kappa must be > 0");
    if (o.trotter_slices < 1 || o.trotter_slices > 65536) return fail(ctx, QISING_E_ARG, "qising: trotter_slices outside [1, 65536]");
    if ((o.use_presolve | 1) != 1 || (o.greedy_polish | 1) != 1 || (o.auto_scale | 1) != 1)
        return fail(ctx, QISING_E_ARG, "qising: use_presolve / greedy_polish / auto_scale must be 0 or 1");
    if (o.tabu_tenure < 0 || o.tabu_restarts < 1 || o.num_threads < 0 || o.num_threads > 4096 || o.burn_in_sweeps < 0 ||
        o.thin_sweeps < 1 || o.num_chains < 0 || o.pt_num_replicas < 0)
        return fail(ctx, QISING_E_ARG, "qising: integer sample option out of range");
    if (o.reserved != 0) return fail(ctx, QISING_E_ARG, "qising: reserved must be 0");
#ifdef _OPENMP
    p.nthreads = o.num_threads > 0 ? o.num_threads : omp_get_max_threads();
#else
    p.nthreads = 1;
#endif
    return QISING_OK;
}

// Auto beta ladder: 64 random states, nonzero |dE| of single flips;
// beta_min = ln 2 / q95 (hot: big moves accepted half the time),
// beta_max = ln 100 / q05 (cold: small uphill moves accepted 1%).
template <class Model>
void calibrate(const Model &m, uint64_t seed, Temp &bmin, Temp &bmax, bool have_min, bool have_max) {
    const int32_t n = m.n();
    std::vector<double> d;
    const double floor_ = 1e-12 * m.scale();
    if (n > 0) {
        std::vector<int8_t> s((size_t)n);
        std::vector<double> F((size_t)n);
        const int32_t K = std::min<int32_t>(n, 1024);
        for (int st = 0; st < 64; ++st) {
            Rng rng(seed, (uint64_t)st, TAG_CAL);
            for (int32_t i = 0; i < n; ++i) s[(size_t)i] = rng.spin();
            m.init(s.data(), F.data());
            for (int32_t q = 0; q < K; ++q) {
                int32_t i = (K == n) ? q : (int32_t)rng.below((uint64_t)n);
                double a = std::fabs(m.delta(s.data(), F.data(), i));
                if (a > floor_) d.push_back(a);
            }
        }
    }
    auto inv = [](double num, double q) {  // num / q as a Temp (q may be subnormal)
        int eq = 0;
        const double mq = std::frexp(q, &eq);
        return Temp::of(num / mq, -eq);
    };
    Temp lo, hi;
    if (!d.empty()) {
        std::sort(d.begin(), d.end());
        double q05 = d[(size_t)(0.05 * (double)(d.size() - 1))];
        double q95 = d[(size_t)(0.95 * (double)(d.size() - 1))];
        lo = inv(std::log(2.0), q95);
        hi = inv(std::log(100.0), q05);
    } else {  // flat landscape: beta ~ 1 / max coefficient
        lo = hi = m.scale() > 0.0 ? inv(1.0, 2.0 * m.scale()) : Temp::of(1.0, 0);
    }
    if (!have_min) bmin = lo;
    if (!have_max) bmax = hi;
    if (bmax.less(bmin)) std::swap(bmin, bmax);
}

// Geometric ladder bmin (f = 0) .. bmax (f = 1); in log2 space when either
// end is outside the fast range or the ratio overflows (e.g. 1e-200 .. 1e200).
inline Temp ladder(const Temp &bmin, const Temp &bmax, double f) {
    if (bmin.fast && bmax.fast && !bmin.zero()) {
        const double ratio = bmax.v / bmin.v;
        if (std::isfinite(ratio)) return Temp::of(bmin.v * std::pow(ratio, f), 0);
    }
    if (bmin.zero() || bmax.zero()) return f < 1.0 ? bmin : bmax;
    const double a = bmin.log2v(), b = bmax.log2v();
    return Temp::from_log2(a + f * (b - a));
}

template <class Model>
inline bool metropolis(const Model &m, int8_t *s, double *F, int32_t i, const Temp &beta, Rng &rng) {
    double d = m.delta(s, F, i);
    if (d <= 0.0 || rng.uniform() < std::exp(-beta.mul(d))) {
        m.flip(s, F, i);
        return true;
    }
    return false;
}

template <class Model>
void greedy_polish(const Model &m, int8_t *s, double *F) {
    const int32_t n = m.n();
    m.init(s, F);
    for (int pass = 0; pass < 1000; ++pass) {
        bool improved = false;
        for (int32_t i = 0; i < n; ++i)
            if (m.delta(s, F, i) < 0.0) {
                m.flip(s, F, i);
                improved = true;
            }
        if (!improved) break;
    }
}

struct Acc {
    uint64_t acc = 0, att = 0;
};

// ---- CPU_SA -----------------------------------------------------------------------------
template <class Model>
void sa_read(const Model &m, const Plan &p, const Temp &bmin, const Temp &bmax, uint64_t r, int8_t *out, Acc &a) {
    const int32_t n = m.n();
    std::vector<int8_t> s((size_t)n);
    std::vector<double> F((size_t)n);
    Rng rng(p.o.seed, r, TAG_SA);
    for (int32_t i = 0; i < n; ++i) s[(size_t)i] = rng.spin();
    m.init(s.data(), F.data());
    const int32_t K = p.o.num_sweeps;
    for (int32_t k = 0; k < K; ++k) {
        const Temp beta = K == 1 ? bmax : ladder(bmin, bmax, (double)k / (double)(K - 1));
        for (int32_t i = 0; i < n; ++i) a.acc += metropolis(m, s.data(), F.data(), i, beta, rng);
        a.att += (uint64_t)n;
    }
    if (p.o.greedy_polish) greedy_polish(m, s.data(), F.data());  // OPTIMIZE only (caller)
    std::copy(s.begin(), s.end(), out);
}

template <class Model>
void sa_chain(const Model &m, const Plan &p, const Temp &beta, uint64_t r0, uint64_t r1, int8_t *out, Acc &a) {
    const int32_t n = m.n();
    std::vector<int8_t> s((size_t)n);
    std::vector<double> F((size_t)n);
    Rng rng(p.o.seed, r0, TAG_SA_DIST);
    for (int32_t i = 0; i < n; ++i) s[(size_t)i] = rng.spin();
    m.init(s.data(), F.data());
    auto sweep = [&]() {
        for (int32_t i = 0; i < n; ++i) a.acc += metropolis(m, s.data(), F.data(), i, beta, rng);
        a.att += (uint64_t)n;
    };
    for (int32_t k = 0; k < p.o.burn_in_sweeps; ++k) sweep();
    for (uint64_t r = r0; r < r1; ++r) {
        for (int32_t k = 0; k < p.o.thin_sweeps; ++k) sweep();
        std::copy(s.begin(), s.end(), out + (size_t)(r - r0) * (size_t)n);
    }
}

// ---- CPU_TABU (MST2-style multistart tabu, OPTIMIZE only) -------------------------------
void tabu_read(const BqmModel &m, const Plan &p, uint64_t r, int8_t *out, Acc &a) {
    const int32_t n = m.n();
    std::vector<int8_t> s((size_t)n), best((size_t)n);
    std::vector<double> F((size_t)n);
    std::vector<int64_t> until((size_t)n);
    Rng rng(p.o.seed, r, TAG_TABU);
    const int32_t tenure = p.o.tabu_tenure > 0 ? p.o.tabu_tenure : std::max(1, std::min(20, n / 4));
    const double tol = 1e-13 * m.scale();
    double Ebest = INFINITY;
    for (int32_t rs = 0; rs < p.o.tabu_restarts; ++rs) {
        if (rs == 0) {
            for (int32_t i = 0; i < n; ++i) s[(size_t)i] = rng.spin();
        } else {  // restart from the elite solution with a random kick
            s = best;
            int32_t kick = std::max(1, n / 10);
            for (int32_t q = 0; q < kick; ++q) {
                int32_t i = (int32_t)rng.below((uint64_t)n);
                s[(size_t)i] = (int8_t)-s[(size_t)i];
            }
        }
        m.init(s.data(), F.data());
        double E = m.energy(s.data());
        if (E < Ebest) {
            Ebest = E;
            best = s;
        }
        std::fill(until.begin(), until.end(), 0);
        for (int64_t it = 1; it <= p.o.num_sweeps; ++it) {
            const int32_t off = (int32_t)rng.below((uint64_t)n);
            int32_t bi = -1;
            double bd = INFINITY;
            for (int32_t q = 0; q < n; ++q) {
                int32_t i = off + q;
                if (i >= n) i -= n;
                double d = m.delta(s.data(), F.data(), i);
                bool allowed = until[(size_t)i] <= it || E + d < Ebest - tol;  // aspiration
                if (allowed && d < bd) {
                    bd = d;
                    bi = i;
                }
            }
            ++a.att;
            if (bi < 0) break;
            m.flip(s.data(), F.data(), bi);
            ++a.acc;
            E += bd;
            until[(size_t)bi] = it + tenure;
            if (E < Ebest - tol) {
                Ebest = E;
                best = s;
            }
        }
    }
    s = best;
    if (p.o.greedy_polish) greedy_polish(m, s.data(), F.data());
    std::copy(s.begin(), s.end(), out);
}

// ---- CPU_SQA_PIMC --------------------------------------------------------------------------
// P Trotter slices with periodic imaginary-time coupling K = -ln tanh(beta G / P) / 2.
// Per spin, bonds between aligned neighbouring slices are placed with
// p_bond = 1 - tanh(x) = 2 / (exp(2x) + 1), x = beta G / P (exactly 1 at G = 0,
// no ln tanh singularity); each resulting worldline segment is flipped with the
// Metropolis probability of its classical energy change at beta / P.
template <class Model>
struct Pimc {
    const Model &m;
    int32_t n, P;
    std::vector<int8_t> s;   // P * n
    std::vector<double> F;   // P * n
    std::vector<uint8_t> bond;
    Pimc(const Model &mm, int32_t PP) : m(mm), n(mm.n()), P(PP), s((size_t)PP * (size_t)mm.n()), F((size_t)PP * (size_t)mm.n()), bond((size_t)PP) {}
    int8_t *sl(int32_t t) { return s.data() + (size_t)t * (size_t)n; }
    double *fl(int32_t t) { return F.data() + (size_t)t * (size_t)n; }
    void init_random(Rng &rng) {
        for (int32_t t = 0; t < P; ++t) {
            for (int32_t i = 0; i < n; ++i) sl(t)[i] = rng.spin();
            m.init(sl(t), fl(t));
        }
    }
    void sweep(const Temp &beta, const Temp &gamma, Rng &rng, Acc &a) {
        if (P == 1) {  // K_perp = 0: plain classical Metropolis at beta
            for (int32_t i = 0; i < n; ++i) a.acc += metropolis(m, sl(0), fl(0), i, beta, rng);
            a.att += (uint64_t)n;
            return;
        }
        const Temp bp = beta.div((double)P);
        // x = beta Gamma / P is unit-free: formed from the factored values
        const double x = gamma.zero() || beta.zero() ? 0.0 : std::ldexp(beta.m * gamma.m / (double)P, beta.e + gamma.e);
        const double pb = 2.0 / (std::exp(2.0 * x) + 1.0);  // exp overflow -> 0
        for (int32_t i = 0; i < n; ++i) {
            int32_t t0 = -1;
            for (int32_t t = 0; t < P; ++t) {
                int32_t u = t + 1 == P ? 0 : t + 1;
                bool b = sl(t)[i] == sl(u)[i] && rng.uniform() < pb;
                bond[(size_t)t] = b;
                if (!b && t0 < 0) t0 = t;
            }
            auto flip_seg = [&](int32_t start, int32_t len) {
                double d = 0.0;
                for (int32_t q = 0, t = start; q < len; ++q, t = (t + 1 == P ? 0 : t + 1)) d += m.delta(sl(t), fl(t), i);
                ++a.att;
                if (d <= 0.0 || rng.uniform() < std::exp(-bp.mul(d))) {
                    for (int32_t q = 0, t = start; q < len; ++q, t = (t + 1 == P ? 0 : t + 1)) m.flip(sl(t), fl(t), i);
                    ++a.acc;
                }
            };
            if (t0 < 0) {  // closed worldline: one cluster
                flip_seg(0, P);
                continue;
            }
            int32_t t = t0 + 1 == P ? 0 : t0 + 1, covered = 0;
            while (covered < P) {
                int32_t start = t, len = 1;
                while (bond[(size_t)t]) {
                    t = t + 1 == P ? 0 : t + 1;
                    ++len;
                }
                flip_seg(start, len);
                covered += len;
                t = t + 1 == P ? 0 : t + 1;
            }
        }
    }
};

// Gamma schedule g0 (f = 0) -> g1 (f = 1): the linear form on the fast path,
// else the convex combination in the larger exponent (never Inf - Inf).
inline Temp gamma_at(const Temp &g0, const Temp &g1, double f) {
    if (g0.fast && g1.fast) {
        const double v = g0.v + (g1.v - g0.v) * f;
        if (std::isfinite(v)) return Temp::of(v, 0);
    }
    const int E = g0.zero() ? g1.e : (g1.zero() ? g0.e : std::max(g0.e, g1.e));
    const double a = g0.zero() ? 0.0 : std::ldexp(g0.m, g0.e - E), b = g1.zero() ? 0.0 : std::ldexp(g1.m, g1.e - E);
    return Temp::of((1.0 - f) * a + f * b, E);
}

template <class Model>
void sqa_read(const Model &m, const Plan &p, const Temp &beta, const Temp &g0, const Temp &g1, uint64_t r, int8_t *out,
              Acc &a) {
    const int32_t n = m.n(), P = p.o.trotter_slices;
    Pimc<Model> w(m, P);
    Rng rng(p.o.seed, r, TAG_SQA);
    w.init_random(rng);
    const int32_t K = p.o.num_sweeps;
    for (int32_t k = 0; k < K; ++k) {
        double f = K == 1 ? 1.0 : (double)k / (double)(K - 1);
        w.sweep(beta, gamma_at(g0, g1, f), rng, a);
    }
    // OPTIMIZE read-out: the lowest classical energy over slices
    int32_t bt = 0;
    double be = INFINITY;
    for (int32_t t = 0; t < P; ++t) {
        double e = m.energy(w.sl(t));
        if (e < be) {
            be = e;
            bt = t;
        }
    }
    std::vector<int8_t> s(w.sl(bt), w.sl(bt) + n);
    std::vector<double> F((size_t)n);
    if (p.o.greedy_polish) greedy_polish(m, s.data(), F.data());
    std::copy(s.begin(), s.end(), out);
}

template <class Model>
void sqa_chain(const Model &m, const Plan &p, const Temp &beta, const Temp &gamma, uint64_t r0, uint64_t r1, int8_t *out,
               Acc &a) {
    const int32_t n = m.n();
    Pimc<Model> w(m, p.o.trotter_slices);
    Rng rng(p.o.seed, r0, TAG_SQA_DIST);
    w.init_random(rng);
    for (int32_t k = 0; k < p.o.burn_in_sweeps; ++k) w.sweep(beta, gamma, rng, a);
    for (uint64_t r = r0; r < r1; ++r) {
        for (int32_t k = 0; k < p.o.thin_sweeps; ++k) w.sweep(beta, gamma, rng, a);
        std::copy(w.sl(0), w.sl(0) + n, out + (size_t)(r - r0) * (size_t)n);  // fixed slice tau = 0
    }
}

// ---- driver ----------------------------------------------------------------------------------
// Runs the selected CPU backend on `m` and writes num_reads * n spins.
template <class Model>
int32_t run_cpu(qising_context_t *ctx, const Model &m, const Plan &p, int8_t *spins, double *accept_rate) {
    const int32_t n = m.n();
    const qising_sample_options_t &o = p.o;
    const uint64_t R = (uint64_t)o.num_reads;
    *accept_rate = 0.0;
    if (n == 0) return QISING_OK;  // nothing to sample (e.g. everything presolved)
    const bool dist = o.mode == QISING_MODE_SAMPLE_DIST;
    if (dist && o.backend == QISING_BACKEND_CPU_TABU)
        return fail(ctx, QISING_E_UNSUPPORTED, "qising: CPU_TABU is an optimizer; SAMPLE_DIST needs CPU_SA or CPU_SQA_PIMC");
    Plan q = p;
    if (dist) q.o.greedy_polish = 0;  // mode-gated: never polish distribution samples
    // temperatures (x 2^sh) and transverse fields (x 2^-sh) in model units, exact
    const int sh = m.exp2();
    const Temp beta = Temp::of(o.beta, sh), gamma = Temp::of(o.gamma, -sh);
    const bool hmin = o.beta_min > 0.0, hmax = o.beta_max > 0.0;
    Temp bmin = hmin ? Temp::of(o.beta_min, sh) : Temp(), bmax = hmax ? Temp::of(o.beta_max, sh) : Temp();
    if (!dist && (o.backend == QISING_BACKEND_CPU_SA || o.backend == QISING_BACKEND_CPU_SQA_PIMC) && (!hmin || !hmax))
        calibrate(m, o.seed, bmin, bmax, hmin, hmax);
    Temp g0 = o.gamma_start > 0.0 ? Temp::of(o.gamma_start, -sh) : Temp::of(2.0 * m.scale(), 0);
    if (g0.zero()) g0 = Temp::of(1.0, 0);
    const Temp g1 = Temp::of(o.gamma_end, -sh);
    // work units: reads (OPTIMIZE) or chains (SAMPLE_DIST)
    uint64_t units = R;
    if (dist) {
        uint64_t c = o.num_chains > 0 ? (uint64_t)o.num_chains : std::min<uint64_t>(R, 64);
        units = std::min(c, R);
    }
    std::vector<Acc> acc((size_t)units);
    int failed = 0;
    const int64_t U = (int64_t)units;
    const int nth = p.nthreads;
    (void)nth;
    QISING_PRAGMA(omp parallel for schedule(static) num_threads(nth))
    for (int64_t u = 0; u < U; ++u) {
        try {
            const uint64_t r0 = dist ? (uint64_t)u * R / units : (uint64_t)u;
            const uint64_t r1 = dist ? (uint64_t)(u + 1) * R / units : (uint64_t)u + 1;
            int8_t *out = spins + (size_t)r0 * (size_t)n;
            Acc &a = acc[(size_t)u];
            switch (o.backend) {
            case QISING_BACKEND_CPU_SA:
                if (dist) sa_chain(m, q, beta, r0, r1, out, a);
                else sa_read(m, q, bmin, bmax, r0, out, a);
                break;
            case QISING_BACKEND_CPU_SQA_PIMC:
                if (dist) sqa_chain(m, q, beta, gamma, r0, r1, out, a);
                else sqa_read(m, q, bmax, g0, g1, r0, out, a);
                break;
            default:
                break;  // CPU_TABU handled by run_tabu
            }
        } catch (...) {
            QISING_PRAGMA(omp atomic write)
            failed = 1;
        }
    }
    if (failed) return fail(ctx, QISING_E_MEMORY, "qising: allocation failed inside a sampler");
    uint64_t A = 0, T = 0;
    for (const Acc &a : acc) {
        A += a.acc;
        T += a.att;
    }
    *accept_rate = T ? (double)A / (double)T : 0.0;
    return QISING_OK;
}

int32_t run_tabu(qising_context_t *ctx, const BqmModel &m, const Plan &p, int8_t *spins, double *accept_rate) {
    const int32_t n = m.n();
    *accept_rate = 0.0;
    if (n == 0) return QISING_OK;
    const int64_t R = p.o.num_reads;
    std::vector<Acc> acc((size_t)R);
    int failed = 0;
    const int nth = p.nthreads;
    (void)nth;
    QISING_PRAGMA(omp parallel for schedule(static) num_threads(nth))
    for (int64_t r = 0; r < R; ++r) {
        try {
            tabu_read(m, p, (uint64_t)r, spins + (size_t)r * (size_t)n, acc[(size_t)r]);
        } catch (...) {
            QISING_PRAGMA(omp atomic write)
            failed = 1;
        }
    }
    if (failed) return fail(ctx, QISING_E_MEMORY, "qising: allocation failed inside tabu search");
    uint64_t A = 0, T = 0;
    for (const Acc &a : acc) {
        A += a.acc;
        T += a.att;
    }
    *accept_rate = T ? (double)A / (double)T : 0.0;
    return QISING_OK;
}

int32_t run_bqm_cpu(qising_context_t *ctx, const qising_bqm_t *b, const Plan &p, int8_t *spins, double *rate) {
    BqmModel m(b);
    if (p.o.backend == QISING_BACKEND_CPU_TABU) {
        if (p.o.mode == QISING_MODE_SAMPLE_DIST)
            return fail(ctx, QISING_E_UNSUPPORTED, "qising: CPU_TABU is an optimizer; SAMPLE_DIST needs CPU_SA or CPU_SQA_PIMC");
        return run_tabu(ctx, m, p, spins, rate);
    }
    return run_cpu(ctx, m, p, spins, rate);
}

struct SetGuard {
    qising_sampleset_t *s = nullptr;
    ~SetGuard() { qising_sampleset_free(s); }
};

int32_t alloc_set(qising_context_t *ctx, int32_t reads, int32_t n, SetGuard &g) {
    size_t cells = 0;
    if (!mul_ok((size_t)reads, (size_t)n, &cells)) return fail(ctx, QISING_E_MEMORY, "qising: num_reads * n_vars overflows");
    qising_sampleset_t *s = (qising_sampleset_t *)std::calloc(1, sizeof *s);
    if (!s) return fail(ctx, QISING_E_MEMORY, "qising: out of memory");
    g.s = s;
    s->num_reads = reads;
    s->num_vars = n;
    s->samples = cells ? (int8_t *)std::malloc(cells) : nullptr;
    s->energies = (double *)std::calloc((size_t)reads, sizeof(double));
    if ((cells && !s->samples) || !s->energies) return fail(ctx, QISING_E_MEMORY, "qising: out of memory");
    return QISING_OK;
}

void finish_set(qising_sampleset_t *s, int32_t vartype, const qising_sample_options_t &o,
                std::chrono::steady_clock::time_point t0) {
    s->vartype = vartype;
    s->backend = o.backend;
    s->mode = o.mode;
    const size_t n = (size_t)s->num_vars;
    if (vartype == QISING_VARTYPE_BINARY)
        for (size_t k = 0; k < (size_t)s->num_reads * n; ++k) s->samples[k] = (int8_t)((s->samples[k] + 1) / 2);
    double mn = INFINITY;
    for (int32_t r = 0; r < s->num_reads; ++r) mn = std::min(mn, s->energies[r]);
    s->min_energy = mn;
    s->chain_break_fraction = 0.0;
    s->wall_time_sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

int32_t backend_gate(qising_context_t *ctx, int32_t backend) {
    switch (backend) {
    case QISING_BACKEND_CPU_SA:
    case QISING_BACKEND_CPU_TABU:
    case QISING_BACKEND_CPU_SQA_PIMC:
        return QISING_OK;
    case QISING_BACKEND_EXT_PHYSICAL_QPU:  // r024d: embedded on the registered physical QPU callback
        if (!ctx->qpu_fn || !ctx->has_graph)   // checked before any presolve short-circuit (Carbon r024d RA-5b)
            return fail(ctx, QISING_E_UNSUPPORTED, "qising: EXT_PHYSICAL_QPU needs a registered physical QPU callback");
        return 2;
    case QISING_BACKEND_REF_KRYLOV_FP64:
        return fail(ctx, QISING_E_UNSUPPORTED, "qising: REF_KRYLOV_FP64 is a linear-solver backend, not a sampler");
    default:
        return 1;  // CUDA backends: dispatched by the caller
    }
}

}  // namespace

// Full validation of sampler options without sampling: lets callers with an
// early exit (LNS with max_lns_iters = 0) reject what qising_sample_bqm would
// (Carbon r024d RA-5c).
int32_t qisingi::check_sample_options(qising_context_t *ctx, const qising_sample_options_t *opts) {
    Plan p;
    const int32_t st = validate(ctx, opts, p);
    if (st != QISING_OK) return st;
    const int32_t gate = backend_gate(ctx, p.o.backend);
    return gate < 0 ? gate : QISING_OK;
}

extern "C" {

QISING_EXPORT void qising_sampleset_free(qising_sampleset_t *set) {
    if (!set) return;
    std::free(set->samples);
    std::free(set->energies);
    std::free(set);
}

QISING_EXPORT int32_t qising_sample_bqm(qising_context_t *ctx, const qising_bqm_t *bqm,
                                        const qising_sample_options_t *opts, qising_sampleset_t **out) {
    if (!ctx) return QISING_E_ARG;
    if (!out) return fail(ctx, QISING_E_ARG, "qising: out is NULL");
    *out = nullptr;
    if (!bqm) return fail(ctx, QISING_E_ARG, "qising: bqm is NULL");
    QISING_TRY
    const auto t0 = std::chrono::steady_clock::now();
    Plan p;
    int32_t st = validate(ctx, opts, p);
    if (st != QISING_OK) return st;
    const qising_sample_options_t &o = p.o;
    SetGuard g;
    st = alloc_set(ctx, o.num_reads, bqm->n, g);
    if (st != QISING_OK) return st;
    qising_sampleset_t *S = g.s;
    const int32_t n = bqm->n;
    const size_t R = (size_t)o.num_reads;
    int32_t gate = backend_gate(ctx, o.backend);
    if (gate < 0) return gate;
    // CUDA backends (r024c): same presolve / energy contract as the CPU samplers
    auto run_gpu = [&](const qising_bqm_t *m, int8_t *spins, double *rate) -> int32_t {
        qisingi_model_view v{m->n, 0, m->rp.data(), m->ci.data(), m->cv.data(), m->h.data(), m->offset};
        uint32_t fl = 0;
        const int32_t rc = qisingi_gpu_sample(&v, &o, ctx->vram_limit, spins, &fl, rate, ctx->err, sizeof ctx->err);
        S->flags |= fl;
        return rc;
    };
    // r024d EXT_PHYSICAL_QPU: unembedded reads, then the OPTIMIZE-only polish
    double ext_cbf = 0.0;
    auto run_dev = [&](const qising_bqm_t *m, int8_t *spins, double *rate) -> int32_t {
        if (gate != 2) return run_gpu(m, spins, rate);
        uint32_t fl = 0;
        const int32_t rc = ext_sample(ctx, m, o, spins, &fl, &ext_cbf);
        S->flags |= fl;
        *rate = 0.0;
        if (rc == QISING_OK && o.mode == QISING_MODE_OPTIMIZE && o.greedy_polish && m->n > 0) {
            BqmModel bm(m);
            std::vector<double> F((size_t)m->n);
            for (size_t r = 0; r < R; ++r) greedy_polish(bm, spins + r * (size_t)m->n, F.data());
        }
        return rc;
    };
    if (gate >= 1 && !(o.mode == QISING_MODE_OPTIMIZE && o.use_presolve)) {
        double rate = 0.0;
        st = run_dev(bqm, S->samples, &rate);
        if (st != QISING_OK) return st;
        S->mean_accept_rate = rate;
    } else if (o.mode == QISING_MODE_OPTIMIZE && o.use_presolve) {
        std::vector<int8_t> fx((size_t)n);
        std::vector<int32_t> fi((size_t)n);
        int32_t nf = 0;
        st = qpbo_fix(ctx, bqm, fx.data(), &nf);
        if (st != QISING_OK) return st;
        qising_bqm_t *red_raw = nullptr;
        st = qpbo_reduce(ctx, bqm, fx.data(), &red_raw, fi.data());
        if (st != QISING_OK) return st;
        std::unique_ptr<qising_bqm, void (*)(qising_bqm_t *)> red(red_raw, qising_bqm_destroy);
        const int32_t nr = red->n;
        std::vector<int8_t> sub;
        size_t cells = 0;
        if (!mul_ok(R, (size_t)nr, &cells)) return fail(ctx, QISING_E_MEMORY, "qising: size overflow");
        sub.resize(cells);
        double rate = 0.0;
        // nr == 0: no sweeps, except that a CUDA backend still checks the device,
        // its options and the VRAM budget (Carbon r024c RA-C3: never report a
        // CUDA backend that did not run its checks)
        st = gate == 1 ? run_dev(red.get(), sub.data(), &rate)
             : nr == 0 ? QISING_OK
             : gate == 2 ? run_dev(red.get(), sub.data(), &rate)
                         : run_bqm_cpu(ctx, red.get(), p, sub.data(), &rate);
        if (st != QISING_OK) return st;
        for (size_t r = 0; r < R; ++r)
            for (int32_t i = 0; i < n; ++i)
                S->samples[r * (size_t)n + (size_t)i] =
                    fx[(size_t)i] ? fx[(size_t)i] : sub[r * (size_t)nr + (size_t)fi[(size_t)i]];
        S->flags |= QISING_FLAG_PRESOLVED;
        S->vars_fixed_presolve = nf;
        S->mean_accept_rate = rate;
    } else {  // SAMPLE_DIST always bypasses presolve
        double rate = 0.0;
        st = run_bqm_cpu(ctx, bqm, p, S->samples, &rate);
        if (st != QISING_OK) return st;
        S->vars_fixed_presolve = 0;
        S->mean_accept_rate = rate;
    }
    for (size_t r = 0; r < R; ++r) {
        S->energies[r] = bqm_energy_spins(bqm, S->samples + r * (size_t)n);
        if (!is_finite(S->energies[r])) return fail(ctx, QISING_E_NUMERIC, "qising: sample energy overflows FP64");
    }
    finish_set(S, bqm->vartype, o, t0);
    S->chain_break_fraction = ext_cbf;
    *out = S;
    g.s = nullptr;
    return QISING_OK;
    QISING_CATCH(ctx)
}

QISING_EXPORT int32_t qising_sample_hubo(qising_context_t *ctx, const qising_hubo_t *hubo,
                                         const qising_sample_options_t *opts, qising_sampleset_t **out) {
    if (!ctx) return QISING_E_ARG;
    if (!out) return fail(ctx, QISING_E_ARG, "qising: out is NULL");
    *out = nullptr;
    if (!hubo) return fail(ctx, QISING_E_ARG, "qising: hubo is NULL");
    QISING_TRY
    const auto t0 = std::chrono::steady_clock::now();
    Plan p;
    int32_t st = validate(ctx, opts, p);
    if (st != QISING_OK) return st;
    const qising_sample_options_t &o = p.o;
    int32_t gate = backend_gate(ctx, o.backend);
    if (gate < 0) return gate;
    // CUDA and EXT run the quadratized model, so OPTIMIZE only (Carbon r024c RA-C9);
    // SAMPLE_DIST needs the native k-local energy of a CPU sampler
    if (gate == 1 && o.mode == QISING_MODE_SAMPLE_DIST)
        return fail(ctx, QISING_E_UNSUPPORTED, "qising: CUDA backends sample HUBOs in OPTIMIZE (quadratized) only");
    if (gate == 2 && o.mode == QISING_MODE_SAMPLE_DIST)
        return fail(ctx, QISING_E_UNSUPPORTED, "qising: EXT_PHYSICAL_QPU samples HUBOs in OPTIMIZE (quadratized) only");
    double inner_cbf = 0.0;
    SetGuard g;
    st = alloc_set(ctx, o.num_reads, hubo->n, g);
    if (st != QISING_OK) return st;
    qising_sampleset_t *S = g.s;
    const int32_t n = hubo->n;
    const size_t R = (size_t)o.num_reads;
    HuboModel hm(hubo);
    if (o.mode == QISING_MODE_SAMPLE_DIST) {
        // native k-local energy, no quadratization, no presolve, no polish
        double rate = 0.0;
        if (o.backend == QISING_BACKEND_CPU_TABU)
            return fail(ctx, QISING_E_UNSUPPORTED, "qising: CPU_TABU is an optimizer; SAMPLE_DIST needs CPU_SA or CPU_SQA_PIMC");
        st = run_cpu(ctx, hm, p, S->samples, &rate);
        if (st != QISING_OK) return st;
        S->mean_accept_rate = rate;
    } else {
        qising_bqm_t *qb_raw = nullptr;
        int32_t n_aux = 0;
        st = hubo_rosenberg(ctx, hubo, o.penalty_safety, &qb_raw, &n_aux);
        if (st != QISING_OK) return st;
        std::unique_ptr<qising_bqm, void (*)(qising_bqm_t *)> qb(qb_raw, qising_bqm_destroy);
        qising_sampleset_t *inner = nullptr;
        Plan pi = p;
        pi.o.greedy_polish = 0;  // polish natively on the HUBO below
        st = qising_sample_bqm(ctx, qb.get(), &pi.o, &inner);
        if (st != QISING_OK) return st;
        std::unique_ptr<qising_sampleset_t, void (*)(qising_sampleset_t *)> ig(inner, qising_sampleset_free);
        const size_t nq = (size_t)qb->n;
        std::vector<double> F((size_t)n);
        for (size_t r = 0; r < R; ++r) {
            int8_t *dst = S->samples + r * (size_t)n;
            for (int32_t i = 0; i < n; ++i) dst[i] = (int8_t)(2 * inner->samples[r * nq + (size_t)i] - 1);  // binary -> spin
            if (o.greedy_polish) greedy_polish(hm, dst, F.data());
        }
        S->flags = inner->flags | (n_aux > 0 ? QISING_FLAG_QUADRATIZED : 0u);
        if (inner->flags & QISING_FLAG_PRESOLVED) {
            // report presolve fixings among the original variables only
            std::vector<int8_t> fx(nq);
            int32_t nf = 0, cnt = 0;
            st = qpbo_fix(ctx, qb.get(), fx.data(), &nf);
            if (st != QISING_OK) return st;
            for (int32_t i = 0; i < n; ++i) cnt += fx[(size_t)i] != 0;
            S->vars_fixed_presolve = cnt;
        }
        S->mean_accept_rate = inner->mean_accept_rate;
        inner_cbf = inner->chain_break_fraction;
    }
    for (size_t r = 0; r < R; ++r) {
        S->energies[r] = hubo_energy_spins(hubo, S->samples + r * (size_t)n);
        if (!is_finite(S->energies[r])) return fail(ctx, QISING_E_NUMERIC, "qising: sample energy overflows FP64");
    }
    finish_set(S, hubo->vartype, o, t0);
    S->chain_break_fraction = inner_cbf;
    *out = S;
    g.s = nullptr;
    return QISING_OK;
    QISING_CATCH(ctx)
}

}  // extern "C"
