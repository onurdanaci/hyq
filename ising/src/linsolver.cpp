// Ising linear solver: discrete trust-region refinement x <- x + delta S u
// with u on a B-bit spin grid, the J of the encoded quadratic assembled once
// per solve and only h / E_0 updated per outer step.
//
//   SPD     : f(x) = 1/2 x^T A x - b^T x   (M = A, rho = r; no A^T A)
//   GENERAL : f(x) = 1/2 ||A x - b||^2      (M = A^T A, rho = A^T r)
//   f(x + delta S u) - f(x) = delta^2 (1/2 u^T (S M S) u - u^T (S rho) / delta)
#include "solvers_internal.hpp"
#include "qising_gpu_iface.h"

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <memory>
#include <numeric>

using namespace qisingi;

struct qising_linsolver {
    qising_context_t *ctx = nullptr;
    qising_linsolve_options_t o{};
    int analyzed = 0;
    CsrPattern P;
    int32_t nspins = 0;
    int64_t ncoup = 0;
    uint64_t topo = 0;
};

namespace {

constexpr uint64_t TAG_LINSOLVE = 0x4c494e534f4c5645ULL;

int32_t check_bits(qising_context_t *ctx, int32_t enc, int32_t B) {
    if (enc == QISING_ENC_BALANCED_BINARY) {
        if (B < 2 || B > 53) return fail(ctx, QISING_E_ARG, "qising: BALANCED_BINARY needs 2 <= bits_per_var <= 53");
    } else if (enc == QISING_ENC_EQUAL_WEIGHT) {
        if (B < 1) return fail(ctx, QISING_E_ARG, "qising: EQUAL_WEIGHT needs bits_per_var >= 1");
    } else {
        return fail(ctx, QISING_E_ARG, "qising: unknown encoding");
    }
    return QISING_OK;
}

void weights(int32_t enc, int32_t B, double &c, std::vector<double> &w) {
    w.assign((size_t)B, 0.0);
    if (enc == QISING_ENC_BALANCED_BINARY) {
        c = -std::ldexp(1.0, -B);
        w[0] = -0.5;
        for (int32_t a = 1; a < B; ++a) w[(size_t)a] = std::ldexp(1.0, -(a + 1));
    } else {
        c = 0.0;
        for (int32_t a = 0; a < B; ++a) w[(size_t)a] = 1.0 / (double)B;
    }
}

// Basic CSR checks for the square encode helpers (duplicates are allowed).
int32_t check_square(qising_context_t *ctx, int32_t n, const int64_t *rp, const int32_t *ci, const double *v,
                     const double *rho, double delta) {
    if (n < 1 || n > kMaxVars) return fail(ctx, QISING_E_ARG, "qising: n outside [1, (INT32_MAX-2)/2]");
    if (!rp || !rho) return fail(ctx, QISING_E_ARG, "qising: NULL argument");
    if (rp[0] != 0) return fail(ctx, QISING_E_ARG, "qising: row_ptr[0] != 0");
    for (int32_t p = 0; p < n; ++p)
        if (rp[p + 1] < rp[p]) return fail(ctx, QISING_E_ARG, "qising: row_ptr decreases");
    if (rp[n] > 0 && (!ci || !v)) return fail(ctx, QISING_E_ARG, "qising: NULL argument");
    for (int64_t k = 0; k < rp[n]; ++k) {
        if (ci[k] < 0 || ci[k] >= n) return fail(ctx, QISING_E_ARG, "qising: column index out of range");
        if (!is_finite(v[k])) return fail(ctx, QISING_E_ARG, "qising: non-finite matrix value");
    }
    for (int32_t p = 0; p < n; ++p)
        if (!is_finite(rho[p])) return fail(ctx, QISING_E_ARG, "qising: non-finite rho");
    if (!is_finite(delta) || !(delta > 0.0)) return fail(ctx, QISING_E_ARG, "qising: delta must be finite and > 0");
    return QISING_OK;
}

// h_{pB+a} = w_a (c * rowsym_p - rho_p / delta)
// E_0 = 1/2 c^2 sum M + 1/2 (sum_a w_a^2) sum_p M_pp - c sum_p rho_p / delta
int32_t rhs_terms(qising_context_t *ctx, int32_t n, const int64_t *rp, const int32_t *ci, const double *v,
                  const double *rho, double delta, int32_t enc, int32_t B, std::vector<double> &h, double &e0) {
    double c = 0.0;
    std::vector<double> w;
    weights(enc, B, c, w);
    std::vector<KSum> row((size_t)n), col((size_t)n);
    KSum tot, diag, rsum, w2;
    for (int32_t p = 0; p < n; ++p)
        for (int64_t k = rp[p]; k < rp[p + 1]; ++k) {
            row[(size_t)p].add(v[k]);
            col[(size_t)ci[k]].add(v[k]);
            tot.add(v[k]);
            if (ci[k] == p) diag.add(v[k]);
        }
    for (int32_t a = 0; a < B; ++a) w2.add(w[(size_t)a] * w[(size_t)a]);
    h.assign((size_t)n * (size_t)B, 0.0);
    for (int32_t p = 0; p < n; ++p) {
        const double rd = rho[p] / delta;
        if (!is_finite(rd)) return fail(ctx, QISING_E_NUMERIC, "qising: rho / delta overflowed");
        rsum.add(rd);
        const double sym = 0.5 * row[(size_t)p].value() + 0.5 * col[(size_t)p].value();
        const double lin = c * sym - rd;
        for (int32_t a = 0; a < B; ++a) h[(size_t)p * (size_t)B + (size_t)a] = w[(size_t)a] * lin;
    }
    KSum e;
    e.add(0.5 * c * c * tot.value());
    e.add(0.5 * w2.value() * diag.value());
    e.add(-c * rsum.value());
    e0 = e.value();
    if (!is_finite(e0)) return fail(ctx, QISING_E_NUMERIC, "qising: encoded offset overflowed");
    for (double x : h)
        if (!is_finite(x)) return fail(ctx, QISING_E_NUMERIC, "qising: encoded field overflowed");
    return QISING_OK;
}

int32_t encode(qising_context_t *ctx, int32_t n, const int64_t *rp, const int32_t *ci, const double *v,
               const double *rho, double delta, int32_t enc, int32_t B, qising_bqm_t **out) {
    int32_t st = check_bits(ctx, enc, B);
    if (st != QISING_OK) return st;
    st = check_square(ctx, n, rp, ci, v, rho, delta);
    if (st != QISING_OK) return st;
    if ((int64_t)n * (int64_t)B > (int64_t)kMaxVars) return fail(ctx, QISING_E_MEMORY, "qising: n * bits_per_var too large");
    double c = 0.0;
    std::vector<double> w;
    weights(enc, B, c, w);
    const uint64_t BB = (uint64_t)B * (uint64_t)B, intra = (uint64_t)B * (uint64_t)(B - 1) / 2;
    uint64_t terms = 0;
    for (int32_t p = 0; p < n; ++p)
        for (int64_t k = rp[p]; k < rp[p + 1]; ++k) {
            const uint64_t add = ci[k] == p ? intra : BB;
            if (terms > (uint64_t)INT64_MAX / 4 - add) return fail(ctx, QISING_E_MEMORY, "qising: encoded coupler count overflows");
            terms += add;
        }
    size_t bytes = 0;
    if (!mul_ok((size_t)terms, 2 * sizeof(int32_t) + sizeof(double), &bytes))
        return fail(ctx, QISING_E_MEMORY, "qising: encoded coupler count overflows");
    std::vector<int32_t> row, col;
    std::vector<double> jv;
    row.reserve((size_t)terms);
    col.reserve((size_t)terms);
    jv.reserve((size_t)terms);
    for (int32_t p = 0; p < n; ++p)
        for (int64_t k = rp[p]; k < rp[p + 1]; ++k) {
            const int32_t q = ci[k];
            if (q == p) {
                for (int32_t a = 0; a < B; ++a)
                    for (int32_t b = a + 1; b < B; ++b) {
                        row.push_back(p * B + a);
                        col.push_back(p * B + b);
                        jv.push_back(v[k] * w[(size_t)a] * w[(size_t)b]);
                    }
            } else {
                // stored entry (p, q) contributes 1/2 M_pq to the u_p u_q coupler;
                // its mirror (q, p) adds the other half when present
                for (int32_t a = 0; a < B; ++a)
                    for (int32_t b = 0; b < B; ++b) {
                        row.push_back(p * B + a);
                        col.push_back(q * B + b);
                        jv.push_back(0.5 * v[k] * w[(size_t)a] * w[(size_t)b]);
                    }
            }
        }
    std::vector<double> h;
    double e0 = 0.0;
    st = rhs_terms(ctx, n, rp, ci, v, rho, delta, enc, B, h, e0);
    if (st != QISING_OK) return st;
    return qising_bqm_create_ising_coo(ctx, n * B, h.data(), (int64_t)terms, row.data(), col.data(), jv.data(), e0, out);
}

int32_t reencode(qising_context_t *ctx, qising_bqm_t *bqm, int32_t n, const int64_t *rp, const int32_t *ci,
                 const double *v, const double *rho, double delta, int32_t enc, int32_t B) {
    int32_t st = check_bits(ctx, enc, B);
    if (st != QISING_OK) return st;
    st = check_square(ctx, n, rp, ci, v, rho, delta);
    if (st != QISING_OK) return st;
    if (!bqm) return fail(ctx, QISING_E_ARG, "qising: bqm is NULL");
    if ((int64_t)bqm->n != (int64_t)n * (int64_t)B) return fail(ctx, QISING_E_ARG, "qising: bqm size != n * bits_per_var");
    std::vector<double> h;
    double e0 = 0.0;
    st = rhs_terms(ctx, n, rp, ci, v, rho, delta, enc, B, h, e0);
    if (st != QISING_OK) return st;
    st = qising_bqm_update_linear_and_offset(bqm, h.data(), e0);
    if (st != QISING_OK) return fail(ctx, st, "qising: update_linear_and_offset failed");
    return QISING_OK;
}

void decode(int32_t enc, int32_t B, int32_t n, const int8_t *s, double *u) {
    double c = 0.0;
    std::vector<double> w;
    if (n <= 0) return;
    if (enc == QISING_ENC_BALANCED_BINARY) weights(enc, B, c, w);  // EQUAL_WEIGHT needs no table (B may be huge)
    for (int32_t p = 0; p < n; ++p) {
        const int8_t *sp = s + (size_t)p * (size_t)B;
        if (enc == QISING_ENC_BALANCED_BINARY) {
            double x = c;  // dyadic with B <= 53 bits: exact
            for (int32_t a = 0; a < B; ++a) x += w[(size_t)a] * (double)sp[a];
            u[p] = x;
        } else {
            int64_t t = 0;
            for (int32_t a = 0; a < B; ++a) t += sp[a];
            u[p] = (double)t / (double)B;
        }
    }
}

// The step used most of the box (||u||_inf >= 3/4): the correction probably
// did not fit, so the box grows instead of shrinking.
bool saturated(const double *u, int32_t n) {
    for (int32_t p = 0; p < n; ++p)
        if (std::fabs(u[p]) >= 0.75) return true;
    return false;
}

int32_t check_opts(qising_context_t *ctx, const qising_linsolve_options_t &o) {
    if (!size_ok(&o)) return fail(ctx, QISING_E_ARG, "qising: linsolve options struct_size mismatch");
    if (!size_ok(&o.inner_sample_opts) || o.inner_sample_opts.reserved != 0)
        return fail(ctx, QISING_E_ARG, "qising: inner_sample_opts struct_size / reserved invalid");
    if (o.matrix_type != QISING_MATRIX_GENERAL && o.matrix_type != QISING_MATRIX_SPD)
        return fail(ctx, QISING_E_ARG, "qising: unknown matrix_type");
    if (o.precond < QISING_PRECOND_NONE || o.precond > QISING_PRECOND_IC0) return fail(ctx, QISING_E_ARG, "qising: unknown precond");
    int32_t st = check_bits(ctx, o.encoding, o.bits_per_var);
    if (st != QISING_OK) return st;
    if (o.max_outer_iters < 1) return fail(ctx, QISING_E_ARG, "qising: max_outer_iters < 1");
    if ((o.use_line_search != 0 && o.use_line_search != 1) || (o.factored_cuda_sb != 0 && o.factored_cuda_sb != 1) ||
        o.reserved != 0)
        return fail(ctx, QISING_E_ARG, "qising: use_line_search / factored_cuda_sb must be 0 or 1, reserved 0");
    if (!is_finite(o.rel_tol) || o.rel_tol < 0.0 || !is_finite(o.atol) || o.atol < 0.0)
        return fail(ctx, QISING_E_ARG, "qising: rel_tol / atol must be finite and >= 0");
    return QISING_OK;
}

int exp2_of(double m) {  // m > 0: m = f 2^e with f in [0.5, 1)
    int e = 0;
    (void)std::frexp(m, &e);
    return e;
}

struct BqmDel {
    void operator()(qising_bqm_t *b) const { qising_bqm_destroy(b); }
};
struct SetDel {
    void operator()(qising_sampleset_t *s) const { qising_sampleset_free(s); }
};

}  // namespace

extern "C" {

QISING_EXPORT void qising_linsolve_options_init(qising_linsolve_options_t *o) {
    if (!o) return;
    std::memset(o, 0, sizeof *o);
    o->struct_size = sizeof *o;
    qising_sample_options_init(&o->inner_sample_opts);
    o->matrix_type = QISING_MATRIX_GENERAL;
    o->precond = QISING_PRECOND_JACOBI;
    o->encoding = QISING_ENC_BALANCED_BINARY;
    o->bits_per_var = 8;
    o->max_outer_iters = 20;
    o->use_line_search = 0;
    o->factored_cuda_sb = 0;
    o->rel_tol = 1e-10;
    o->atol = 0.0;
}

QISING_EXPORT void qising_linsolve_stats_init(qising_linsolve_stats_t *s) {
    if (!s) return;
    std::memset(s, 0, sizeof *s);
    s->struct_size = sizeof *s;
}

QISING_EXPORT int32_t qising_linsolve_encode_bqm(qising_context_t *ctx, int32_t n, const int64_t *row_ptr,
                                                 const int32_t *col_ind, const double *values, const double *rho,
                                                 double delta, int32_t encoding, int32_t bits_per_var,
                                                 qising_bqm_t **out) {
    if (!ctx) return QISING_E_ARG;
    if (!out) return fail(ctx, QISING_E_ARG, "qising: out is NULL");
    *out = nullptr;
    QISING_TRY
    return encode(ctx, n, row_ptr, col_ind, values, rho, delta, encoding, bits_per_var, out);
    QISING_CATCH(ctx)
}

QISING_EXPORT int32_t qising_linsolve_reencode_rhs(qising_context_t *ctx, qising_bqm_t *bqm, int32_t n,
                                                   const int64_t *row_ptr, const int32_t *col_ind,
                                                   const double *values, const double *rho, double delta,
                                                   int32_t encoding, int32_t bits_per_var) {
    if (!ctx) return QISING_E_ARG;
    QISING_TRY
    return reencode(ctx, bqm, n, row_ptr, col_ind, values, rho, delta, encoding, bits_per_var);
    QISING_CATCH(ctx)
}

QISING_EXPORT int32_t qising_linsolve_decode(int32_t encoding, int32_t bits_per_var, int32_t n, const int8_t *spins,
                                             double *u_out) {
    if (check_bits(nullptr, encoding, bits_per_var) != QISING_OK) return QISING_E_ARG;
    if (n < 0 || (int64_t)n * (int64_t)bits_per_var > (int64_t)kMaxVars) return QISING_E_ARG;
    if (n == 0) return QISING_OK;  // nothing to decode (no allocation)
    if (!spins || !u_out) return QISING_E_ARG;
    for (int64_t k = 0; k < (int64_t)n * bits_per_var; ++k)
        if (spins[k] != 1 && spins[k] != -1) return QISING_E_ARG;
    QISING_TRY
    decode(encoding, bits_per_var, n, spins, u_out);
    return QISING_OK;
    QISING_CATCH(nullptr)
}

QISING_EXPORT int32_t qising_linsolver_create(qising_context_t *ctx, const qising_linsolve_options_t *opts,
                                              qising_linsolver_t **out) {
    if (!ctx) return QISING_E_ARG;
    if (!out) return fail(ctx, QISING_E_ARG, "qising: out is NULL");
    *out = nullptr;
    QISING_TRY
    qising_linsolve_options_t o;
    if (opts) {
        o = *opts;
    } else {
        qising_linsolve_options_init(&o);
    }
    int32_t st = check_opts(ctx, o);
    if (st != QISING_OK) return st;
    o.struct_size = sizeof o;
    o.inner_sample_opts.struct_size = sizeof o.inner_sample_opts;
    auto s = std::make_unique<qising_linsolver>();
    s->ctx = ctx;
    s->o = o;
    *out = s.release();
    return QISING_OK;
    QISING_CATCH(ctx)
}

QISING_EXPORT void qising_linsolver_destroy(qising_linsolver_t *solver) { delete solver; }

QISING_EXPORT int32_t qising_linsolver_analyze_csr(qising_linsolver_t *s, int32_t n_rows, int32_t n_cols,
                                                   const int64_t *row_ptr, const int32_t *col_ind) {
    if (!s) return QISING_E_ARG;
    qising_context_t *ctx = s->ctx;
    QISING_TRY
    s->analyzed = 0;
    CsrPattern P;
    int32_t st = csr_load_pattern(ctx, n_rows, n_cols, row_ptr, col_ind, P);
    if (st != QISING_OK) return st;
    st = csr_build_m_pattern(ctx, s->o.matrix_type, P);
    if (st != QISING_OK) return st;
    s->nspins = 0;
    s->ncoup = 0;
    s->topo = 0;
    if (s->o.factored_cuda_sb) {
        // factored CUDA SB (r024c): J is never assembled; count its couplers
        const int32_t B = s->o.bits_per_var;
        if ((int64_t)n_cols * (int64_t)B > (int64_t)kMaxVars)
            return fail(ctx, QISING_E_MEMORY, "qising: n_cols * bits_per_var too large");
        int64_t nc_ = 0;
        for (int32_t p = 0; p < n_cols; ++p)
            for (int64_t k = P.mrp[(size_t)p]; k < P.mrp[(size_t)p + 1]; ++k)
                nc_ += P.mci[(size_t)k] > p ? (int64_t)B * B : (P.mci[(size_t)k] == p ? (int64_t)B * (B - 1) / 2 : 0);
        s->nspins = n_cols * B;
        s->ncoup = nc_;
    } else if (s->o.inner_sample_opts.backend != QISING_BACKEND_REF_KRYLOV_FP64) {
        // encoded topology of the pattern (unit values; zeros are kept by the
        // merge, so the solve-time model has exactly this topology)
        const int32_t B = s->o.bits_per_var;
        if ((int64_t)n_cols * (int64_t)B > (int64_t)kMaxVars)
            return fail(ctx, QISING_E_MEMORY, "qising: n_cols * bits_per_var too large");
        std::vector<double> ones(P.mci.size(), 1.0), zero((size_t)n_cols, 0.0);
        qising_bqm_t *raw = nullptr;
        st = encode(ctx, n_cols, P.mrp.data(), P.mci.data(), ones.data(), zero.data(), 1.0, s->o.encoding, B, &raw);
        if (st != QISING_OK) return st;
        std::unique_ptr<qising_bqm_t, BqmDel> pat(raw);
        int32_t nv = 0;
        qising_bqm_get_info(pat.get(), &nv, &s->ncoup, nullptr, &s->topo, nullptr);
        s->nspins = nv;
        if (s->o.inner_sample_opts.backend == QISING_BACKEND_EXT_PHYSICAL_QPU) {
            // r024d: embed the encoded topology once at analyse time; every
            // outer step's model has exactly this topology and hits the cache
            if (!ctx->qpu_fn)
                return fail(ctx, QISING_E_UNSUPPORTED, "qising: EXT_PHYSICAL_QPU needs a registered physical QPU callback");
            const qising_embedding_t *emb = nullptr;
            st = qising_embedding_find_or_cache(ctx, pat.get(), nullptr, &emb);
            if (st != QISING_OK) return st;
        }
    }
    s->P = std::move(P);
    s->analyzed = 1;
    return QISING_OK;
    QISING_CATCH(ctx)
}

QISING_EXPORT int32_t qising_linsolver_get_topology(const qising_linsolver_t *s, int32_t *num_logical_spins,
                                                    int64_t *num_couplers, uint64_t *topology_hash) {
    if (!s || !s->analyzed) return QISING_E_ARG;
    if (num_logical_spins) *num_logical_spins = s->nspins;
    if (num_couplers) *num_couplers = s->ncoup;
    if (topology_hash) *topology_hash = s->topo;
    return QISING_OK;
}

QISING_EXPORT int32_t qising_linsolver_solve_csr(qising_linsolver_t *s, const double *values, const double *b,
                                                 double *x_inout, int32_t use_initial_guess,
                                                 qising_linsolve_stats_t *stats_out) {
    if (!s) return QISING_E_ARG;
    qising_context_t *ctx = s->ctx;
    if (stats_out && !size_ok(stats_out)) return fail(ctx, QISING_E_ARG, "qising: linsolve stats struct_size mismatch");
    const auto t0 = std::chrono::steady_clock::now();
    qising_linsolve_stats_t st_loc;
    qising_linsolve_stats_init(&st_loc);
    auto finish = [&](int32_t rc) {
        st_loc.wall_time_sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        if (rc < 0) st_loc.status = rc;
        if (stats_out) *stats_out = st_loc;
        return rc;
    };
    QISING_TRY
    if (!s->analyzed) return finish(fail(ctx, QISING_E_ARG, "qising: call qising_linsolver_analyze_csr first"));
    if (use_initial_guess != 0 && use_initial_guess != 1) return finish(fail(ctx, QISING_E_ARG, "qising: use_initial_guess must be 0 or 1"));
    const qising_linsolve_options_t &o = s->o;
    if (o.factored_cuda_sb && o.inner_sample_opts.backend != QISING_BACKEND_CUDA_BSB &&
        o.inner_sample_opts.backend != QISING_BACKEND_CUDA_DSB)
        return finish(fail(ctx, QISING_E_UNSUPPORTED, "qising: factored_cuda_sb needs inner backend CUDA_BSB or CUDA_DSB"));
    const CsrPattern &P = s->P;
    const size_t nr = (size_t)P.nr, nc = (size_t)P.nc, nnz = (size_t)P.nnz();
    if ((nnz && !values) || !b || !x_inout) return finish(fail(ctx, QISING_E_ARG, "qising: NULL argument"));
    for (size_t k = 0; k < nnz; ++k)
        if (!is_finite(values[k])) return finish(fail(ctx, QISING_E_ARG, "qising: non-finite matrix value"));
    for (size_t i = 0; i < nr; ++i)
        if (!is_finite(b[i])) return finish(fail(ctx, QISING_E_ARG, "qising: non-finite b"));
    if (use_initial_guess)
        for (size_t i = 0; i < nc; ++i)
            if (!is_finite(x_inout[i])) return finish(fail(ctx, QISING_E_ARG, "qising: non-finite initial guess"));
    const bool spd = o.matrix_type == QISING_MATRIX_SPD;
    const bool krylov = o.inner_sample_opts.backend == QISING_BACKEND_REF_KRYLOV_FP64;
    st_loc.num_logical_spins = krylov ? 0 : s->nspins;
    st_loc.num_couplers = krylov ? 0 : s->ncoup;

    // ---- power-of-two scaling (exact): A / 2^ea, columns / 2^cs_j (GENERAL with a
    // preconditioner: equilibrated before A^T A is formed, Trap #26), b / 2^eb.
    // Internal unknown y with x_j = y_j 2^(eb - ea - cs_j).
    const double amax = nnz ? nrm_inf(values, nnz) : 0.0;
    if (!(amax > 0.0)) return finish(fail(ctx, QISING_E_NUMERIC, "qising: matrix is zero"));
    const int ea = exp2_of(amax);
    std::vector<double> a(nnz);
    for (size_t k = 0; k < nnz; ++k) a[k] = std::ldexp(values[k], -ea);
    std::vector<int> cs(nc, 0);
    if (!spd && o.precond != QISING_PRECOND_NONE) {
        std::vector<double> cmax(nc, 0.0);
        for (int32_t p = 0; p < P.nr; ++p)
            for (int64_t k = P.rp[p]; k < P.rp[p + 1]; ++k)
                cmax[(size_t)P.ci[(size_t)k]] = std::max(cmax[(size_t)P.ci[(size_t)k]], std::fabs(a[(size_t)k]));
        for (size_t j = 0; j < nc; ++j)
            if (cmax[j] > 0.0) cs[j] = exp2_of(cmax[j]);
        for (int32_t p = 0; p < P.nr; ++p)
            for (int64_t k = P.rp[p]; k < P.rp[p + 1]; ++k) a[(size_t)k] = std::ldexp(a[(size_t)k], -cs[(size_t)P.ci[(size_t)k]]);
    }
    // ---- matrix validation first (also for b = 0)
    std::vector<double> mv;
    int32_t rc = csr_numeric_m(ctx, o.matrix_type, P, a.data(), mv);
    if (rc != QISING_OK) return finish(rc);
    if (spd) {  // symmetry: |A_pq - A_qp| <= 1e-12 max|A|  (scaled max is in [0.5, 1))
        for (int32_t p = 0; p < P.nr; ++p)
            for (int64_t k = P.rp[p]; k < P.rp[p + 1]; ++k) {
                const int32_t q = P.ci[(size_t)k];
                // M_pq = (A_pq + A_qp) / 2, so |A_pq - M_pq| = |A_pq - A_qp| / 2
                int64_t lo = P.mrp[p], hi = P.mrp[p + 1];
                const int64_t at = std::lower_bound(P.mci.begin() + lo, P.mci.begin() + hi, q) - P.mci.begin();
                if (std::fabs(a[k] - mv[(size_t)at]) > 0.5e-12)
                    return finish(fail(ctx, QISING_E_ARG, "qising: SPD matrix_type but A is not symmetric"));
            }
    }
    Precond pc;
    const int32_t req = krylov ? o.precond : (o.precond == QISING_PRECOND_NONE ? QISING_PRECOND_NONE : QISING_PRECOND_JACOBI);
    rc = pc.build(ctx, req, P, mv);  // also rejects a non-positive diagonal with E_NUMERIC
    if (rc != QISING_OK) return finish(rc);
    if (krylov) st_loc.flags |= QISING_FLAG_EXACT_REF | (pc.shifted ? QISING_FLAG_IC0_SHIFTED : 0u);

    // ---- warm start (Carbon RE-AUDIT #1 R1): a finite caller x0 is never
    // discarded for being "worse than zero"; it is dropped only when it cannot
    // be represented at the solve scale (x or A x overflows), and then only
    // after the curvature test on x0 in its own exponent frame.
    // Internal unknown x_j = x0_j 2^(ea + cs_j - eb) in ONE ldexp (no
    // intermediate underflow).
    const double bmax = nrm_inf(b, nr);
    const bool has_x0 = use_initial_guess && nc > 0 && nrm_inf(x_inout, nc) > 0.0;
    int eb = 0;
    if (bmax > 0.0) {
        eb = exp2_of(bmax);
    } else if (has_x0) {  // b = 0: scale by the largest |a_k x0_j| (exponent arithmetic)
        bool any = false;
        for (int32_t i = 0; i < P.nr; ++i)
            for (int64_t k = P.rp[i]; k < P.rp[i + 1]; ++k) {
                const int32_t j = P.ci[(size_t)k];
                if (a[(size_t)k] == 0.0 || x_inout[j] == 0.0) continue;
                const int e = exp2_of(std::fabs(a[(size_t)k])) + exp2_of(std::fabs(x_inout[j])) + ea + cs[(size_t)j];
                eb = any ? std::max(eb, e) : e;
                any = true;
            }
    } else {  // b = 0 and no warm start: x = 0 exactly
        std::fill(x_inout, x_inout + nc, 0.0);
        st_loc.status = 0;
        st_loc.rel_residual = 0.0;
        return finish(QISING_OK);
    }
    std::vector<double> bh(nr), x(nc, 0.0), axw(nr);
    for (size_t i = 0; i < nr; ++i) bh[i] = std::ldexp(b[i], -eb);
    if (has_x0) {
        bool ok = true;
        for (size_t j = 0; j < nc && ok; ++j) {
            if (!is_finite(x_inout[j])) return finish(fail(ctx, QISING_E_ARG, "qising: initial guess is not finite"));
            x[j] = std::ldexp(x_inout[j], ea + cs[j] - eb);
            ok = is_finite(x[j]);
        }
        if (ok) {
            spmv(P, a.data(), x.data(), axw.data());
            ok = is_finite(nrm_inf(axw.data(), nr));
        }
        if (!ok) {  // x0 overflows the solve scale: test its curvature where it lives, then start from 0
            int ex = 0;
            (void)std::frexp(nrm_inf(x_inout, nc), &ex);
            std::vector<double> xE(nc), axE(nr);
            int emx = INT32_MIN;
            for (size_t j = 0; j < nc; ++j) emx = std::max(emx, ea + cs[j]);
            for (size_t j = 0; j < nc; ++j) xE[j] = std::ldexp(x_inout[j], -ex + (ea + cs[j] - emx));
            spmv(P, a.data(), xE.data(), axE.data());
            const double curv = spd ? dot(xE.data(), axE.data(), nc) : dot(axE.data(), axE.data(), nr);
            if (spd && !(curv > 0.0))
                return finish(fail(ctx, QISING_E_NUMERIC, "qising: x0^T A x0 <= 0 (matrix is not SPD)"));
            std::fill(x.begin(), x.end(), 0.0);
        }
    }
    const double bnorm = nrm2(bh.data(), nr);
    std::vector<double> r(nr), ax(nr);
    auto residual = [&](const std::vector<double> &xx, std::vector<double> &rr) {
        spmv(P, a.data(), xx.data(), ax.data());
        for (size_t i = 0; i < nr; ++i) rr[i] = bh[i] - ax[i];
    };
    residual(x, r);
    const double r0norm = nrm2(r.data(), nr);
    if (!is_finite(r0norm)) return finish(fail(ctx, QISING_E_NUMERIC, "qising: initial residual is not finite"));
    // b = 0: converge relative to the initial residual of the warm start
    const double tol_abs = std::ldexp(o.atol, -eb) + o.rel_tol * (bnorm > 0.0 ? bnorm : r0norm);
    if (bnorm == 0.0 && r0norm == 0.0) {  // b = 0 and A x0 = 0 with x0 != 0
        if (spd) return finish(fail(ctx, QISING_E_NUMERIC, "qising: A x0 = 0 with x0 != 0 (matrix is not SPD)"));
        st_loc.status = 0;  // x0 in ker(A) is a least-squares solution of b = 0: kept as given
        st_loc.rel_residual = 0.0;
        return finish(QISING_OK);
    }
    auto rel_of = [&](double rn) { return bnorm > 0.0 ? rn / bnorm : (r0norm > 0.0 ? rn / r0norm : 0.0); };
    auto unscale = [&]() -> int32_t {  // x_inout is written only if every entry is finite
        for (size_t i = 0; i < nc; ++i)
            if (!is_finite(std::ldexp(x[i], eb - ea - cs[i])))
                return fail(ctx, QISING_E_NUMERIC, "qising: solution overflows the caller's scale");
        for (size_t i = 0; i < nc; ++i) x_inout[i] = std::ldexp(x[i], eb - ea - cs[i]);
        return QISING_OK;
    };

    if (krylov) {  // ---- QISING_BACKEND_REF_KRYLOV_FP64
        KrylovResult kr;
        rc = krylov_solve(ctx, o.matrix_type, P, a.data(), pc, bh.data(), x.data(), o.max_outer_iters, tol_abs,
                          o.rel_tol, kr);
        st_loc.outer_iters = kr.iters;
        if (rc != QISING_OK) return finish(rc);
        st_loc.status = kr.converged ? 0 : 1;
        st_loc.rel_residual = rel_of(kr.rnorm);
        st_loc.mean_accept_rate = 1.0;
        return finish(unscale());
    }

    // ---- Ising path: Jacobi equilibration S (or identity), M~ = S M S / sigma
    std::vector<double> S(nc, 1.0);
    if (pc.kind != QISING_PRECOND_NONE)
        for (size_t p = 0; p < nc; ++p) S[p] = 1.0 / std::sqrt(mv[(size_t)P.mdiag[p]]);
    std::vector<double> mt(mv.size());
    for (int32_t p = 0; p < P.nc; ++p)
        for (int64_t k = P.mrp[p]; k < P.mrp[p + 1]; ++k)
            mt[(size_t)k] = S[(size_t)p] * mv[(size_t)k] * S[(size_t)P.mci[(size_t)k]];
    const double mtmax = nrm_inf(mt.data(), mt.size());
    const int es = exp2_of(mtmax);
    std::vector<double> mq(mt.size());
    for (size_t k = 0; k < mt.size(); ++k) mq[k] = std::ldexp(mt[k], -es);
    const double smax = nrm_inf(S.data(), nc);

    std::vector<double> rho(nc), g(nc), t(nc), mtv(nc), rq(nc);
    auto make_rho = [&](const std::vector<double> &rr) {
        if (spd) std::copy(rr.begin(), rr.end(), rho.begin());
        else spmv_t(P, a.data(), rr.data(), rho.data());
    };
    // LS optimum test for GENERAL: ||A^T r|| <= rel_tol max(||A^T b||, ||A^T r0||)
    double ls_tol = 0.0;
    if (!spd) {
        std::vector<double> atb(nc), atr(nc);
        spmv_t(P, a.data(), bh.data(), atb.data());
        spmv_t(P, a.data(), r.data(), atr.data());
        ls_tol = o.rel_tol * std::max(nrm2(atb.data(), nc), nrm2(atr.data(), nc));
    }
    double rnorm = r0norm;
    std::vector<double> sr(nr);
    auto snorm_of = [&](const std::vector<double> &rr) {
        for (size_t i = 0; i < nr; ++i) sr[i] = S[i] * rr[i];  // SPD: nr == nc
        return nrm2(sr.data(), nr);
    };
    double snorm = spd ? snorm_of(r) : 0.0;
    // GENERAL also stops at the FP64 least-squares floor ||A^T r|| <=
    // 64 eps ||A||_F ||r|| (Paige-Saunders with the roundoff level, never
    // rel_tol: Carbon RE-AUDIT #1 R2), which covers an unattainable ls_tol.
    const double afro = nrm2(a.data(), nnz);
    auto converged = [&]() {
        if (rnorm <= tol_abs) return true;
        if (spd) return false;
        const double gn = nrm2(rho.data(), nc);
        return gn <= ls_tol || gn <= 64.0 * DBL_EPSILON * afro * rnorm;
    };
    make_rho(r);
    if (converged()) {  // zero RHS / exact initial guess: no division by ||r||
        st_loc.status = 0;
        st_loc.outer_iters = 0;
        st_loc.rel_residual = bnorm > 0.0 ? rel_of(rnorm) : 0.0;
        return finish(unscale());
    }
    // Cauchy estimate of the step size along g = S rho (y = S^-1 x space)
    auto cauchy = [&](double &out) -> int32_t {
        for (size_t p = 0; p < nc; ++p) {
            g[p] = S[p] * rho[p];
            t[p] = S[p] * g[p];
        }
        spmv_m(P, mv.data(), t.data(), mtv.data());
        const double curv = dot(t.data(), mtv.data(), nc);
        if (!is_finite(curv) || !(curv > 0.0))
            return fail(ctx, QISING_E_NUMERIC, "qising: non-positive curvature g^T M g <= 0 (matrix is not SPD)");
        out = dot(g.data(), g.data(), nc) / curv * nrm_inf(g.data(), nc);
        return QISING_OK;
    };
    double cest = 0.0;
    rc = cauchy(cest);
    if (rc != QISING_OK) return finish(rc);
    std::vector<double> beff(nc);
    if (spd) std::copy(bh.begin(), bh.end(), beff.begin());
    else spmv_t(P, a.data(), bh.data(), beff.data());
    for (size_t p = 0; p < nc; ++p) beff[p] *= S[p];
    double delta = std::max(cest, o.rel_tol * nrm_inf(beff.data(), nc));
    if (!is_finite(delta) || !(delta > 0.0)) return finish(fail(ctx, QISING_E_NUMERIC, "qising: initial box is not finite"));

    const int32_t B = o.bits_per_var;
    auto scaled_rho = [&]() {
        for (size_t p = 0; p < nc; ++p) rq[p] = std::ldexp(S[p] * rho[p], -es);
    };
    scaled_rho();
    qising_sample_options_t so = o.inner_sample_opts;
    const bool fact = o.factored_cuda_sb != 0;
    std::unique_ptr<qising_bqm_t, BqmDel> bqm(nullptr);
    // factored CUDA SB: J_{pa,qb} = sym(M)_pq w_a w_b is applied as W^T M W on the
    // device; only h (n B) is rebuilt per step
    std::vector<double> fw, fsym, fh, fmu;
    std::vector<int8_t> fspins;
    qisingi_factored_view fv{};
    if (fact) {
        if (so.num_reads < 1 || so.num_sweeps < 1 || so.mode != QISING_MODE_OPTIMIZE)
            return finish(fail(ctx, QISING_E_ARG, "qising: factored_cuda_sb needs num_reads >= 1, num_sweeps >= 1, OPTIMIZE"));
        double cw = 0.0;
        weights(o.encoding, B, cw, fw);
        fsym.resize(mq.size());
        for (int32_t p = 0; p < P.nc; ++p)
            for (int64_t k = P.mrp[(size_t)p]; k < P.mrp[(size_t)p + 1]; ++k) {
                const int32_t q = P.mci[(size_t)k];
                int64_t kk = -1;
                for (int64_t t2 = P.mrp[(size_t)q]; t2 < P.mrp[(size_t)q + 1]; ++t2)
                    if (P.mci[(size_t)t2] == p) {
                        kk = t2;
                        break;
                    }
                if (kk < 0) return finish(fail(ctx, QISING_E_BACKEND, "qising: factored M pattern is not symmetric"));
                fsym[(size_t)k] = 0.5 * mq[(size_t)k] + 0.5 * mq[(size_t)kk];
            }
        size_t cells = 0;
        if (!mul_ok((size_t)o.inner_sample_opts.num_reads, (size_t)P.nc * (size_t)B, &cells))
            return finish(fail(ctx, QISING_E_MEMORY, "qising: size overflow"));
        fspins.resize(cells);
        fmu.resize(nc);
        fv.n = P.nc;
        fv.bits_per_var = B;
        fv.row_ptr = P.mrp.data();
        fv.col_ind = P.mci.data();
        fv.values = fsym.data();
        fv.w = fw.data();
    } else {
        qising_bqm_t *raw = nullptr;
        rc = encode(ctx, P.nc, P.mrp.data(), P.mci.data(), mq.data(), rq.data(), delta, o.encoding, B, &raw);
        if (rc != QISING_OK) return finish(rc);
        bqm.reset(raw);  // J assembled once per solve
    }

    const uint64_t seed0 = so.seed;
    std::vector<double> u(nc), d(nc), ad(nr), xn(nc), rn(nr), best_x(nc), best_r(nr), best_u(nc);
    // subspace acceleration (Carbon RE-AUDIT #1 R2.b12_is): the sampled steps
    // are kept as an energy-orthonormal basis Q (h(u,v) = u^T A v for SPD,
    // (Au)^T (Av) for GENERAL; at most min(n,8), oldest evicted; 8 keeps the equal-budget random-spin control 1e4x behind the sampler), and the
    // quadratic is minimized exactly in FP64 over x + span(Q): x += sum_j
    // (q_j^T rho) q_j. For exact steepest-descent proposals this is CG, so
    // ill-conditioned systems no longer crawl at the Cauchy scale. The sampler
    // still proposes every new direction; the subspace step is taken only if
    // it lowers the objective below the sampled step's.
    const size_t mq_max = std::min<size_t>(nc, 8);
    std::vector<std::vector<double>> qb, aqb;  // basis and its images A q
    std::vector<double> best_d(nc), best_ad(nr), dsub(nc), adsub(nr);
    auto hdot = [&](const double *u, const double *au, const double *av) {
        return spd ? dot(u, av, nc) : dot(au, av, nr);
    };
    int32_t accepted = 0, k = 0;
    bool conv = false, collapsed = false;
    for (k = 0; k < o.max_outer_iters; ++k) {
        if (k > 0 && !fact) {
            rc = reencode(ctx, bqm.get(), P.nc, P.mrp.data(), P.mci.data(), mq.data(), rq.data(), delta, o.encoding, B);
            if (rc != QISING_OK) return finish(rc);
        }
        so.seed = mix64(seed0 ^ mix64((uint64_t)k + TAG_LINSOLVE));
        std::unique_ptr<qising_sampleset_t, SetDel> set(nullptr);
        const int8_t *samples = nullptr;
        int32_t num_reads = 0, num_vars = 0;
        if (fact) {
            double e0 = 0.0;
            rc = rhs_terms(ctx, P.nc, P.mrp.data(), P.mci.data(), mq.data(), rq.data(), delta, o.encoding, B, fh, e0);
            if (rc != QISING_OK) return finish(rc);
            fv.h = fh.data();
            uint32_t fl = 0;
            rc = qisingi_gpu_sample_factored(&fv, &so, ctx->vram_limit, fspins.data(), &fl, ctx->err, sizeof ctx->err);
            if (rc != QISING_OK) return finish(rc);
            st_loc.flags |= fl;
            samples = fspins.data();
            num_reads = so.num_reads;
            num_vars = P.nc * B;
            // lowest encoded energy, E(s) = 1/2 u^T M u - (rho/delta)^T u, in FP64
            double emin = HUGE_VAL;
            for (int32_t j = 0; j < num_reads; ++j) {
                decode(o.encoding, B, P.nc, samples + (size_t)j * (size_t)num_vars, u.data());
                spmv_m(P, mq.data(), u.data(), fmu.data());
                KSum e;
                for (size_t p = 0; p < nc; ++p) {
                    e.add(0.5 * u[p] * fmu[p]);
                    e.add(-(rq[p] / delta) * u[p]);
                }
                emin = std::min(emin, e.value());
            }
            st_loc.min_ising_energy = emin;
        } else {
            qising_sampleset_t *set_raw = nullptr;
            rc = qising_sample_bqm(ctx, bqm.get(), &so, &set_raw);
            if (rc != QISING_OK) return finish(rc);
            set.reset(set_raw);
            st_loc.flags |= set->flags;
            st_loc.min_ising_energy = set->min_energy;
            samples = set->samples;
            num_reads = set->num_reads;
            num_vars = set->num_vars;
        }
        // candidates: every read, judged by the exact FP64 objective change
        double best_df = 0.0;
        bool have = false;
        for (int32_t j = 0; j < num_reads; ++j) {
            decode(o.encoding, B, P.nc, samples + (size_t)j * (size_t)num_vars, u.data());
            bool nonzero = false;
            for (size_t p = 0; p < nc; ++p) {
                d[p] = delta * S[p] * u[p];
                nonzero = nonzero || d[p] != 0.0;
            }
            if (!nonzero) continue;
            spmv(P, a.data(), d.data(), ad.data());
            double curv = spd ? dot(d.data(), ad.data(), nc) : dot(ad.data(), ad.data(), nr);
            if (!spd && curv == 0.0) continue;  // d in ker(A): no change of ||A x - b|| (m < n)
            if (!is_finite(curv) || !(curv > 0.0))
                return finish(fail(ctx, QISING_E_NUMERIC, "qising: non-positive curvature d^T A d <= 0 (matrix is not SPD / rank deficient)"));
            if (o.use_line_search) {
                const double slope = dot(d.data(), rho.data(), nc);
                const double tau = slope / curv;
                if (!is_finite(tau) || !(tau > 0.0)) continue;
                for (size_t p = 0; p < nc; ++p) d[p] *= tau;
                for (size_t i = 0; i < nr; ++i) ad[i] *= tau;
                curv *= tau * tau;
            }
            for (size_t p = 0; p < nc; ++p) xn[p] = x[p] + d[p];
            residual(xn, rn);  // recomputed directly, never updated recursively
            // SPD: the equilibrated residual ||S r|| must not increase (this is
            // ||r|| up to a constant when diag(A) is constant)
            if (spd && snorm_of(rn) > snorm) continue;
            // exact change of the quadratic, f(x+d) - f(x) = -d^T rho + 1/2 curv,
            // free of the cancellation in 1/2 (||r_new||^2 - ||r||^2)
            KSum ks;
            for (size_t p = 0; p < nc; ++p) ks.add(-d[p] * rho[p]);
            ks.add(0.5 * curv);
            double df = ks.value();
            if (!is_finite(df) || !(df < 0.0)) continue;
            if (!have || df < best_df) {
                have = true;
                best_df = df;
                best_x = xn;
                best_r = rn;
                best_u = u;
                best_d = d;
                best_ad = ad;
            }
        }
        if (have) {
            // orthonormalize the sampled step against Q (twice, for stability)
            std::vector<double> qn(best_d), aqn(best_ad);
            const double h0 = hdot(qn.data(), aqn.data(), aqn.data());
            for (int pass = 0; pass < 2; ++pass)
                for (size_t j = 0; j < qb.size(); ++j) {
                    const double c = hdot(qn.data(), aqn.data(), aqb[j].data());
                    for (size_t p = 0; p < nc; ++p) qn[p] -= c * qb[j][p];
                    for (size_t i = 0; i < nr; ++i) aqn[i] -= c * aqb[j][i];
                }
            const double hn = hdot(qn.data(), aqn.data(), aqn.data());
            if (is_finite(hn) && is_finite(h0) && hn > 1e-12 * h0 && hn > 0.0) {
                const double sc = 1.0 / std::sqrt(hn);
                for (double &v : qn) v *= sc;
                for (double &v : aqn) v *= sc;
                if (qb.size() == mq_max) {
                    qb.erase(qb.begin());
                    aqb.erase(aqb.begin());
                }
                qb.push_back(std::move(qn));
                aqb.push_back(std::move(aqn));
            }
            if (qb.size() > 1) {
                std::fill(dsub.begin(), dsub.end(), 0.0);
                std::fill(adsub.begin(), adsub.end(), 0.0);
                for (size_t j = 0; j < qb.size(); ++j) {
                    const double c = dot(qb[j].data(), rho.data(), nc);
                    for (size_t p = 0; p < nc; ++p) dsub[p] += c * qb[j][p];
                    for (size_t i = 0; i < nr; ++i) adsub[i] += c * aqb[j][i];
                }
                bool ok = true;
                for (size_t p = 0; ok && p < nc; ++p) {
                    xn[p] = x[p] + dsub[p];
                    ok = is_finite(xn[p]);
                }
                if (ok) {
                    residual(xn, rn);
                    ok = !(spd && snorm_of(rn) > snorm);
                }
                if (ok) {
                    spmv(P, a.data(), dsub.data(), adsub.data());  // exact image, not the accumulated one
                    const double curv = hdot(dsub.data(), adsub.data(), adsub.data());
                    KSum ks;
                    for (size_t p = 0; p < nc; ++p) ks.add(-dsub[p] * rho[p]);
                    ks.add(0.5 * curv);
                    const double df = ks.value();
                    if (is_finite(curv) && curv > 0.0 && is_finite(df) && df < best_df) {
                        best_df = df;
                        best_x = xn;
                        best_r = rn;
                    }
                }
            }
        }
        if (have) {
            ++accepted;
            x.swap(best_x);
            r.swap(best_r);
            rnorm = nrm2(r.data(), nr);
            if (!is_finite(rnorm)) return finish(fail(ctx, QISING_E_NUMERIC, "qising: residual is not finite"));
            if (spd) snorm = snorm_of(r);
            make_rho(r);
            if (converged()) {
                conv = true;
                ++k;
                break;
            }
            rc = cauchy(cest);
            if (rc != QISING_OK) return finish(rc);
            if (saturated(best_u.data(), P.nc)) {
                delta *= 2.0;  // the correction did not fit in the box
            } else {           // shrink towards the new Cauchy scale, at most 2^(B-2) at once
                delta = std::min(delta, std::max(4.0 * cest, std::ldexp(delta, 2 - B)));
            }
        } else {
            delta *= 0.5;  // reject: halve the trust box
        }
        if (!(delta * smax > DBL_EPSILON * 0x1.0p-8 * nrm_inf(x.data(), nc)) || !(delta > 1e-300)) {
            collapsed = true;  // the box can no longer move x
            ++k;
            break;
        }
        scaled_rho();
    }
    (void)collapsed;
    st_loc.outer_iters = k;
    st_loc.status = conv ? 0 : 1;
    st_loc.rel_residual = rel_of(rnorm);
    st_loc.final_box_delta = delta;
    st_loc.mean_accept_rate = k > 0 ? (double)accepted / (double)k : 0.0;
    if (o.use_line_search) st_loc.flags |= QISING_FLAG_LINE_SEARCH;
    return finish(unscale());
    QISING_CATCH(ctx)
}

}  // extern "C"
