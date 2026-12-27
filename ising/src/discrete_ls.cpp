// Binary / L0 least squares as an exact QUBO:
//   1/2 ||A x - b||^2 + lambda ||x||_0,  x in {0,1}^n  (||x||_0 = sum x)
//   = 1/2 b^T b + sum_p (1/2 (A^T A)_pp - (A^T b)_p + lambda) x_p
//     + sum_{p<q} (A^T A)_pq x_p x_q
// sampled with the QPBO roof-duality presolve in OPTIMIZE mode.
#include "solvers_internal.hpp"

#include <memory>

using namespace qisingi;

extern "C" QISING_EXPORT int32_t qising_solve_binary_least_squares_csr(
    qising_context_t *ctx, int32_t n_rows, int32_t n_cols, const int64_t *row_ptr, const int32_t *col_ind,
    const double *values, const double *b, double l0_penalty, const qising_sample_options_t *opts,
    int8_t *x_binary_out, double *residual_norm_out, qising_sampleset_t **samples_out) {
    if (!ctx) return QISING_E_ARG;
    if (samples_out) *samples_out = nullptr;
    QISING_TRY
    if (!x_binary_out || !b) return fail(ctx, QISING_E_ARG, "qising: NULL argument");
    if (!is_finite(l0_penalty) || l0_penalty < 0.0) return fail(ctx, QISING_E_ARG, "qising: l0_penalty must be finite and >= 0");
    CsrPattern P;
    int32_t st = csr_load_pattern(ctx, n_rows, n_cols, row_ptr, col_ind, P);
    if (st != QISING_OK) return st;
    const size_t nr = (size_t)n_rows, nc = (size_t)n_cols, nnz = (size_t)P.nnz();
    if (nnz && !values) return fail(ctx, QISING_E_ARG, "qising: values is NULL");
    for (size_t k = 0; k < nnz; ++k)
        if (!is_finite(values[k])) return fail(ctx, QISING_E_ARG, "qising: non-finite matrix value");
    for (size_t i = 0; i < nr; ++i)
        if (!is_finite(b[i])) return fail(ctx, QISING_E_ARG, "qising: non-finite b");
    qising_sample_options_t o;
    if (opts) {
        o = *opts;
        if (!size_ok(&o)) return fail(ctx, QISING_E_ARG, "qising: sample options struct_size mismatch");
    } else {
        qising_sample_options_init(&o);
    }
    if (o.mode == QISING_MODE_OPTIMIZE) o.use_presolve = 1;
    // Trap #30: (A, b) are equilibrated by one power of two 2^-k (exact; x is
    // binary, so A x and b share units) and lambda by 2^-2k; the QUBO is built
    // and sampled in these units and its energies are scaled back by 2^2k.
    int k2 = 0;
    {
        const double m = std::max(nnz ? nrm_inf(values, nnz) : 0.0, nrm_inf(b, nr));
        int km = 0, el = 0;
        if (m > 0.0) (void)std::frexp(m, &km);
        k2 = km;
        if (l0_penalty > 0.0) {  // lambda scales as 2^-2k: keep it representable (Carbon RE-AUDIT #1 R4)
            (void)std::frexp(l0_penalty, &el);
            const int kl = el >= 0 ? (el + 1) / 2 : el / 2;
            k2 = std::max(km, kl);
        }
    }
    std::vector<double> av(nnz), bv(nr);
    for (size_t k = 0; k < nnz; ++k) av[k] = std::ldexp(values[k], -k2);
    for (size_t i = 0; i < nr; ++i) bv[i] = std::ldexp(b[i], -k2);
    const double lam = std::ldexp(l0_penalty, -2 * k2);
    st = csr_build_m_pattern(ctx, QISING_MATRIX_GENERAL, P);
    if (st != QISING_OK) return st;
    std::vector<double> mv;
    st = csr_numeric_m(ctx, QISING_MATRIX_GENERAL, P, av.data(), mv);  // A^T A, compensated
    if (st != QISING_OK) return st;
    std::vector<double> lin(nc);
    for (int32_t p = 0; p < n_cols; ++p) {
        KSum s;  // (A^T b)_p
        for (int64_t k = P.trp[p]; k < P.trp[p + 1]; ++k) s.add(av[P.tmap[(size_t)k]] * bv[P.tci[(size_t)k]]);
        KSum l;
        l.add(0.5 * mv[(size_t)P.mdiag[(size_t)p]]);
        l.add(-s.value());
        l.add(lam);
        lin[(size_t)p] = l.value();
        if (!is_finite(lin[(size_t)p])) return fail(ctx, QISING_E_NUMERIC, "qising: QUBO linear term overflowed");
    }
    std::vector<int32_t> row, col;
    std::vector<double> q;
    for (int32_t p = 0; p < n_cols; ++p)
        for (int64_t k = P.mrp[p]; k < P.mrp[p + 1]; ++k) {
            const int32_t c = P.mci[(size_t)k];
            if (c <= p) continue;
            row.push_back(p);
            col.push_back(c);
            q.push_back(mv[(size_t)k]);  // 1/2 (M_pq + M_qp) x_p x_q with M symmetric
        }
    KSum off;
    for (size_t i = 0; i < nr; ++i) off.add(0.5 * bv[i] * bv[i]);
    if (!is_finite(off.value())) return fail(ctx, QISING_E_NUMERIC, "qising: 1/2 ||b||^2 overflowed");
    qising_bqm_t *raw = nullptr;
    st = qising_bqm_create_qubo_coo(ctx, n_cols, lin.data(), (int64_t)q.size(), row.data(), col.data(), q.data(),
                                    off.value(), &raw);
    if (st != QISING_OK) return st;
    std::unique_ptr<qising_bqm_t, void (*)(qising_bqm_t *)> bqm(raw, qising_bqm_destroy);
    qising_sampleset_t *set_raw = nullptr;
    st = qising_sample_bqm(ctx, bqm.get(), &o, &set_raw);
    if (st != QISING_OK) return st;
    std::unique_ptr<qising_sampleset_t, void (*)(qising_sampleset_t *)> set(set_raw, qising_sampleset_free);
    for (int32_t j = 0; j < set->num_reads; ++j) {  // energies in caller units
        set->energies[j] = std::ldexp(set->energies[j], 2 * k2);
        if (!is_finite(set->energies[j])) return fail(ctx, QISING_E_NUMERIC, "qising: least-squares energy overflows FP64");
    }
    set->min_energy = std::ldexp(set->min_energy, 2 * k2);
    int32_t best = 0;
    for (int32_t j = 1; j < set->num_reads; ++j)
        if (set->energies[j] < set->energies[best]) best = j;
    const int8_t *xb = set->samples + (size_t)best * nc;  // binary domain (model vartype)
    std::copy(xb, xb + nc, x_binary_out);
    if (residual_norm_out) {
        std::vector<double> xd(nc), ax(nr);
        for (size_t p = 0; p < nc; ++p) xd[p] = (double)xb[p];
        spmv(P, values, xd.data(), ax.data());
        for (size_t i = 0; i < nr; ++i) ax[i] -= b[i];
        *residual_norm_out = nrm2(ax.data(), nr);
    }
    if (samples_out) *samples_out = set.release();
    return QISING_OK;
    QISING_CATCH(ctx)
}
