// Shared CSR workspace, Jacobi / IC(0) preconditioners and the FP64 Krylov
// reference (QISING_BACKEND_REF_KRYLOV_FP64): PCG for SPD, preconditioned
// CGLS for GENERAL. Both stop with E_NUMERIC on non-positive curvature.
#include "solvers_internal.hpp"

#include <algorithm>
#include <cfloat>

namespace qisingi {

int32_t csr_load_pattern(qising_context_t *ctx, int32_t nr, int32_t nc, const int64_t *row_ptr,
                         const int32_t *col_ind, CsrPattern &P) {
    if (nr < 1 || nc < 1 || nr > kMaxVars || nc > kMaxVars)
        return fail(ctx, QISING_E_ARG, "qising: n_rows / n_cols outside [1, (INT32_MAX-2)/2]");
    if (!row_ptr) return fail(ctx, QISING_E_ARG, "qising: row_ptr is NULL");
    if (row_ptr[0] != 0) return fail(ctx, QISING_E_ARG, "qising: row_ptr[0] != 0");
    for (int32_t i = 0; i < nr; ++i)
        if (row_ptr[i + 1] < row_ptr[i]) return fail(ctx, QISING_E_ARG, "qising: row_ptr decreases");
    const int64_t nnz = row_ptr[nr];
    if (nnz > 0 && !col_ind) return fail(ctx, QISING_E_ARG, "qising: col_ind is NULL");
    if ((uint64_t)nnz > (uint64_t)nr * (uint64_t)nc) return fail(ctx, QISING_E_ARG, "qising: nnz exceeds n_rows * n_cols");
    P.nr = nr;
    P.nc = nc;
    P.rp.assign(row_ptr, row_ptr + nr + 1);
    P.ci.assign(col_ind, col_ind + nnz);
    std::vector<int32_t> mark((size_t)nc, -1);
    for (int32_t i = 0; i < nr; ++i)
        for (int64_t k = P.rp[i]; k < P.rp[i + 1]; ++k) {
            int32_t c = P.ci[(size_t)k];
            if (c < 0 || c >= nc) return fail(ctx, QISING_E_ARG, "qising: column index out of range");
            if (mark[(size_t)c] == i) return fail(ctx, QISING_E_ARG, "qising: duplicate column index within a row");
            mark[(size_t)c] = i;
        }
    // transpose (rows of A^T in increasing original row order)
    P.trp.assign((size_t)nc + 1, 0);
    for (int64_t k = 0; k < nnz; ++k) ++P.trp[(size_t)P.ci[(size_t)k] + 1];
    for (int32_t c = 0; c < nc; ++c) P.trp[(size_t)c + 1] += P.trp[(size_t)c];
    P.tci.assign((size_t)nnz, 0);
    P.tmap.assign((size_t)nnz, 0);
    std::vector<int64_t> fill(P.trp.begin(), P.trp.end() - 1);
    for (int32_t i = 0; i < nr; ++i)
        for (int64_t k = P.rp[i]; k < P.rp[i + 1]; ++k) {
            int64_t d = fill[(size_t)P.ci[(size_t)k]]++;
            P.tci[(size_t)d] = i;
            P.tmap[(size_t)d] = k;
        }
    P.mrp.clear();
    P.mci.clear();
    P.mdiag.clear();
    return QISING_OK;
}

int32_t csr_build_m_pattern(qising_context_t *ctx, int32_t matrix_type, CsrPattern &P) {
    const int32_t n = P.nc;
    if (matrix_type == QISING_MATRIX_SPD && P.nr != P.nc)
        return fail(ctx, QISING_E_ARG, "qising: SPD needs a square matrix");
    std::vector<int32_t> mark((size_t)n, -1), row;
    P.mrp.assign((size_t)n + 1, 0);
    P.mci.clear();
    P.mdiag.assign((size_t)n, 0);
    for (int32_t p = 0; p < n; ++p) {
        row.clear();
        auto add = [&](int32_t q) {
            if (mark[(size_t)q] != p) {
                mark[(size_t)q] = p;
                row.push_back(q);
            }
        };
        add(p);
        if (matrix_type == QISING_MATRIX_SPD) {
            for (int64_t k = P.rp[p]; k < P.rp[p + 1]; ++k) add(P.ci[(size_t)k]);
            for (int64_t k = P.trp[p]; k < P.trp[p + 1]; ++k) add(P.tci[(size_t)k]);
        } else {
            for (int64_t k = P.trp[p]; k < P.trp[p + 1]; ++k) {
                const int32_t i = P.tci[(size_t)k];
                for (int64_t t = P.rp[i]; t < P.rp[i + 1]; ++t) add(P.ci[(size_t)t]);
            }
        }
        std::sort(row.begin(), row.end());
        for (size_t t = 0; t < row.size(); ++t) {
            if (row[t] == p) P.mdiag[(size_t)p] = (int64_t)P.mci.size();
            P.mci.push_back(row[t]);
        }
        P.mrp[(size_t)p + 1] = (int64_t)P.mci.size();
    }
    return QISING_OK;
}

int32_t csr_numeric_m(qising_context_t *ctx, int32_t matrix_type, const CsrPattern &P, const double *a,
                      std::vector<double> &mv) {
    const int32_t n = P.nc;
    mv.assign(P.mci.size(), 0.0);
    std::vector<int64_t> pos((size_t)n, -1);
    std::vector<KSum> acc;
    for (int32_t p = 0; p < n; ++p) {
        const int64_t b0 = P.mrp[p], b1 = P.mrp[p + 1];
        for (int64_t k = b0; k < b1; ++k) pos[(size_t)P.mci[(size_t)k]] = k - b0;
        acc.assign((size_t)(b1 - b0), KSum{});
        if (matrix_type == QISING_MATRIX_SPD) {
            for (int64_t k = P.rp[p]; k < P.rp[p + 1]; ++k) acc[(size_t)pos[(size_t)P.ci[(size_t)k]]].add(0.5 * a[k]);
            for (int64_t k = P.trp[p]; k < P.trp[p + 1]; ++k)
                acc[(size_t)pos[(size_t)P.tci[(size_t)k]]].add(0.5 * a[P.tmap[(size_t)k]]);
        } else {
            for (int64_t k = P.trp[p]; k < P.trp[p + 1]; ++k) {
                const int32_t i = P.tci[(size_t)k];
                const double aip = a[P.tmap[(size_t)k]];
                for (int64_t t = P.rp[i]; t < P.rp[i + 1]; ++t) acc[(size_t)pos[(size_t)P.ci[(size_t)t]]].add(aip * a[t]);
            }
        }
        for (int64_t k = b0; k < b1; ++k) {
            const double v = acc[(size_t)(k - b0)].value();
            if (!is_finite(v)) return fail(ctx, QISING_E_NUMERIC, "qising: quadratic operator overflowed");
            mv[(size_t)k] = v;
        }
    }
    return QISING_OK;
}

void spmv(const CsrPattern &P, const double *a, const double *x, double *y) {
    for (int32_t i = 0; i < P.nr; ++i) {
        double s = 0.0;
        for (int64_t k = P.rp[i]; k < P.rp[i + 1]; ++k) s += a[k] * x[P.ci[(size_t)k]];
        y[i] = s;
    }
}

void spmv_t(const CsrPattern &P, const double *a, const double *x, double *y) {
    for (int32_t p = 0; p < P.nc; ++p) {
        double s = 0.0;
        for (int64_t k = P.trp[p]; k < P.trp[p + 1]; ++k) s += a[P.tmap[(size_t)k]] * x[P.tci[(size_t)k]];
        y[p] = s;
    }
}

void spmv_m(const CsrPattern &P, const double *mv, const double *x, double *y) {
    for (int32_t p = 0; p < P.nc; ++p) {
        double s = 0.0;
        for (int64_t k = P.mrp[p]; k < P.mrp[p + 1]; ++k) s += mv[k] * x[P.mci[(size_t)k]];
        y[p] = s;
    }
}

// NaN propagates (std::max(0, NaN) would swallow it, Trap #32).
double nrm_inf(const double *x, size_t n) {
    double m = 0.0;
    for (size_t i = 0; i < n; ++i) {
        const double a = std::fabs(x[i]);
        if (a > m || a != a) m = a;
        if (m != m) return m;
    }
    return m;
}

// Scaled by max |x| so that neither 1e+200 nor 1e-200 entries overflow or
// underflow the sum of squares (Trap #30).
double nrm2(const double *x, size_t n) {
    const double m = nrm_inf(x, n);
    if (!(m > 0.0) || !is_finite(m)) return m;
    double s = 0.0;
    for (size_t i = 0; i < n; ++i) {
        const double t = x[i] / m;
        s += t * t;
    }
    return m * std::sqrt(s);
}

double dot(const double *x, const double *y, size_t n) {
    double s = 0.0;
    for (size_t i = 0; i < n; ++i) s += x[i] * y[i];
    return s;
}

namespace {

// Zero fill incomplete Cholesky of (M + alpha diag(M)) on the lower pattern.
bool ic0_factor(const Precond &pc, const CsrPattern &P, const std::vector<double> &mv, double alpha,
                std::vector<double> &lv) {
    const int32_t n = P.nc;
    lv.assign(pc.lci.size(), 0.0);
    for (int32_t i = 0; i < n; ++i) {
        // load row i of M (lower part, sorted) into lv; earlier rows hold L
        int64_t t = pc.lrp[i];
        for (int64_t k = P.mrp[i]; k < P.mrp[i + 1] && P.mci[(size_t)k] <= i; ++k) lv[(size_t)t++] = mv[(size_t)k];
        lv[(size_t)pc.ldiag[(size_t)i]] *= (1.0 + alpha);
        for (int64_t k = pc.lrp[i]; k < pc.lrp[i + 1]; ++k) {
            const int32_t j = pc.lci[(size_t)k];
            // s = sum_{m < j} L_im L_jm over the common pattern (sorted merge)
            KSum s;
            int64_t a = pc.lrp[i], b = pc.lrp[j];
            const int64_t ae = k, be = pc.ldiag[(size_t)j];
            while (a < ae && b < be) {
                const int32_t ca = pc.lci[(size_t)a], cb = pc.lci[(size_t)b];
                if (ca == cb) {
                    s.add(lv[(size_t)a] * lv[(size_t)b]);
                    ++a;
                    ++b;
                } else if (ca < cb) {
                    ++a;
                } else {
                    ++b;
                }
            }
            if (j < i) {
                lv[(size_t)k] = (lv[(size_t)k] - s.value()) / lv[(size_t)pc.ldiag[(size_t)j]];
            } else {
                const double rad = lv[(size_t)k] - s.value();
                if (!is_finite(rad) || !(rad > 0.0)) return false;  // test before sqrt (Trap #32)
                lv[(size_t)k] = std::sqrt(rad);
            }
            if (!is_finite(lv[(size_t)k])) return false;
        }
    }
    return true;
}

}  // namespace

int32_t Precond::build(qising_context_t *ctx, int32_t requested, const CsrPattern &P, const std::vector<double> &mv) {
    const int32_t n = P.nc;
    this->n = (size_t)n;
    kind = QISING_PRECOND_NONE;
    shifted = false;
    for (int32_t p = 0; p < n; ++p) {
        const double d = mv[(size_t)P.mdiag[(size_t)p]];
        if (!is_finite(d) || !(d > 0.0))
            return fail(ctx, QISING_E_NUMERIC, "qising: non-positive diagonal (matrix is not SPD / A has a zero column)");
    }
    if (requested == QISING_PRECOND_NONE) return QISING_OK;
    dinv.assign((size_t)n, 0.0);
    for (int32_t p = 0; p < n; ++p) dinv[(size_t)p] = 1.0 / mv[(size_t)P.mdiag[(size_t)p]];
    kind = QISING_PRECOND_JACOBI;
    if (requested == QISING_PRECOND_JACOBI) return QISING_OK;
    lrp.assign((size_t)n + 1, 0);
    lci.clear();
    ldiag.assign((size_t)n, 0);
    for (int32_t i = 0; i < n; ++i) {
        for (int64_t k = P.mrp[i]; k < P.mrp[i + 1] && P.mci[(size_t)k] <= i; ++k) {
            if (P.mci[(size_t)k] == i) ldiag[(size_t)i] = (int64_t)lci.size();
            lci.push_back(P.mci[(size_t)k]);
        }
        lrp[(size_t)i + 1] = (int64_t)lci.size();
    }
    double alpha = 0.0;
    for (int attempt = 0; attempt <= 7; ++attempt) {
        if (ic0_factor(*this, P, mv, alpha, lv)) {
            kind = QISING_PRECOND_IC0;
            return QISING_OK;
        }
        shifted = true;  // Manteuffel: A + alpha diag(A), alpha = 1e-3 * 2^j, j = 0..6
        alpha = (attempt == 0) ? 1e-3 : 2.0 * alpha;
    }
    lv.clear();
    kind = QISING_PRECOND_JACOBI;  // fallback after 6 doublings
    return QISING_OK;
}

void Precond::apply(const double *r, double *z) const {
    if (kind == QISING_PRECOND_NONE) {
        for (size_t i = 0; i < n; ++i) z[i] = r[i];
        return;
    }
    if (kind == QISING_PRECOND_JACOBI) {
        for (size_t i = 0; i < n; ++i) z[i] = r[i] * dinv[i];
        return;
    }
    // L y = r
    for (size_t i = 0; i < n; ++i) {
        double s = r[i];
        for (int64_t k = lrp[i]; k < ldiag[i]; ++k) s -= lv[(size_t)k] * z[lci[(size_t)k]];
        z[i] = s / lv[(size_t)ldiag[i]];
    }
    // L^T z = y (in place, column sweep over the rows of L)
    for (size_t ii = n; ii-- > 0;) {
        z[ii] /= lv[(size_t)ldiag[ii]];
        const double zi = z[ii];
        for (int64_t k = lrp[ii]; k < ldiag[ii]; ++k) z[lci[(size_t)k]] -= lv[(size_t)k] * zi;
    }
}

int32_t krylov_solve(qising_context_t *ctx, int32_t matrix_type, const CsrPattern &P, const double *a,
                     const Precond &M, const double *b, double *x, int32_t max_iters, double tol_abs,
                     double rel_tol, KrylovResult &res) {
    const size_t nr = (size_t)P.nr, nc = (size_t)P.nc;
    const bool spd = matrix_type == QISING_MATRIX_SPD;
    std::vector<double> r(nr), q(nr), s(nc), z(nc), p(nc), ax(nr);
    res = KrylovResult{};
    auto true_residual = [&]() {
        spmv(P, a, x, ax.data());
        for (size_t i = 0; i < nr; ++i) r[i] = b[i] - ax[i];
    };
    true_residual();
    double ls_tol = 0.0;  // GENERAL: ||A^T r|| <= rel_tol ||A^T b|| (least squares optimum)
    if (!spd) {
        spmv_t(P, a, b, s.data());
        ls_tol = rel_tol * nrm2(s.data(), nc);
    }
    auto grad = [&]() {  // s = r (SPD) or A^T r (GENERAL)
        if (spd) std::copy(r.begin(), r.end(), s.begin());
        else spmv_t(P, a, r.data(), s.data());
    };
    // GENERAL: also the Paige-Saunders backward-error test ||A^T r|| <=
    // rel_tol ||A||_F ||r|| (covers A^T b = 0)
    const double afro = nrm2(a, (size_t)P.nnz());
    auto done = [&]() {
        const double rn = nrm2(r.data(), nr);
        if (rn <= tol_abs) return true;
        if (spd) return false;
        const double gn = nrm2(s.data(), nc);
        return gn <= ls_tol || gn <= rel_tol * afro * rn;
    };
    grad();
    if (!is_finite(nrm_inf(r.data(), nr)) || !is_finite(nrm_inf(s.data(), nc)))
        return fail(ctx, QISING_E_NUMERIC, "qising: Krylov residual is not finite");
    if (done() || nrm_inf(s.data(), nc) == 0.0) {  // s = 0: exact (A^T r = 0 / r = 0)
        res.converged = 1;
        res.rnorm = nrm2(r.data(), nr);
        return QISING_OK;
    }
    // rz = s^T z and the curvature are carried in units of sc^2, sc = max|s| /
    // max|p|, so neither underflows when tolerances ask for machine precision.
    auto sdot = [](const double *u, const double *v, size_t len, double su, double sv) {
        double t = 0.0;
        for (size_t i = 0; i < len; ++i) t += (u[i] / su) * (v[i] / sv);
        return t;
    };
    M.apply(s.data(), z.data());
    p = z;
    double sm = nrm_inf(s.data(), nc);
    double rz = sdot(s.data(), z.data(), nc, sm, sm);  // true rz = rz * sm^2
    double strue = sm;                                  // max|s| at the last true residual
    for (int32_t it = 1; it <= max_iters; ++it) {
        if (!is_finite(rz) || !(rz > 0.0)) return fail(ctx, QISING_E_NUMERIC, "qising: preconditioner is not positive definite");
        spmv(P, a, p.data(), q.data());
        const double pm = nrm_inf(p.data(), nc);
        if (!is_finite(pm)) return fail(ctx, QISING_E_NUMERIC, "qising: Krylov direction is not finite");
        if (pm == 0.0) break;  // the direction vanished: nothing left to do at FP64
        const double curv = spd ? sdot(p.data(), q.data(), nc, pm, pm) : sdot(q.data(), q.data(), nr, pm, pm);  // x pm^2
        if (!is_finite(curv) || !(curv > 0.0))
            return fail(ctx, QISING_E_NUMERIC, "qising: non-positive curvature p^T A p <= 0 (matrix is not SPD / rank deficient)");
        const double ratio = sm / pm;
        const double alpha = rz / curv * ratio * ratio;
        for (size_t i = 0; i < nc; ++i) x[i] += alpha * p[i];
        for (size_t i = 0; i < nr; ++i) r[i] -= alpha * q[i];
        res.iters = it;
        grad();
        if (done()) {  // residual replacement: confirm on the true residual
            true_residual();
            grad();
            if (done()) {
                res.converged = 1;
                break;
            }
        }
        double smn = nrm_inf(s.data(), nc);
        if (!is_finite(smn)) return fail(ctx, QISING_E_NUMERIC, "qising: Krylov residual is not finite");
        bool restart = false;
        if (smn < 1e-8 * strue) {  // recursive residual far below the true one: replace it
            true_residual();
            grad();
            smn = nrm_inf(s.data(), nc);
            if (!(smn < 0.5 * strue)) break;  // stagnation at the attainable FP64 accuracy
            strue = smn;
            restart = true;
        }
        if (smn == 0.0) {  // exact solution reached
            true_residual();
            res.converged = 1;  // s = r (SPD) or A^T r (GENERAL) vanishes exactly
            break;
        }
        M.apply(s.data(), z.data());
        const double rzn = sdot(s.data(), z.data(), nc, smn, smn);
        const double g = smn / sm;
        const double beta = restart ? 0.0 : rzn / rz * g * g;
        rz = rzn;
        sm = smn;
        for (size_t i = 0; i < nc; ++i) p[i] = z[i] + beta * p[i];
    }
    for (size_t i = 0; i < nc; ++i)
        if (!is_finite(x[i])) return fail(ctx, QISING_E_NUMERIC, "qising: Krylov iterate overflowed");
    true_residual();
    res.rnorm = nrm2(r.data(), nr);
    return QISING_OK;
}

}  // namespace qisingi
