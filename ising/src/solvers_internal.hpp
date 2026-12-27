// Internal CSR workspace, preconditioners and FP64 Krylov reference shared by
// linsolver.cpp, krylov_ref.cpp and discrete_ls.cpp. Not part of the ABI.
#ifndef QISING_SOLVERS_INTERNAL_HPP
#define QISING_SOLVERS_INTERNAL_HPP

#include "qising/solvers.h"
#include "qising_internal.hpp"

#include <vector>

namespace qisingi {

// Validated CSR pattern of A plus everything symbolic the solvers need.
struct CsrPattern {
    int32_t nr = 0, nc = 0;
    std::vector<int64_t> rp;    // nr + 1
    std::vector<int32_t> ci;    // nnz
    // transpose: column p of A as a row of A^T; tmap[k] = position in A
    std::vector<int64_t> trp;
    std::vector<int32_t> tci;
    std::vector<int64_t> tmap;
    // M: the symmetric nc x nc operator of the quadratic model, full storage,
    // sorted rows, diagonal always present. SPD: pattern(A) U pattern(A^T) U
    // diag; GENERAL: pattern(A^T A).
    std::vector<int64_t> mrp;
    std::vector<int32_t> mci;
    std::vector<int64_t> mdiag;  // position of (p, p) in row p
    int64_t nnz() const { return rp.empty() ? 0 : rp[(size_t)nr]; }
};

// Validates (rp, ci) and fills rp, ci, trp, tci, tmap.
int32_t csr_load_pattern(qising_context_t *ctx, int32_t nr, int32_t nc,
                         const int64_t *row_ptr, const int32_t *col_ind, CsrPattern &P);
// Fills mrp, mci, mdiag for matrix_type.
int32_t csr_build_m_pattern(qising_context_t *ctx, int32_t matrix_type, CsrPattern &P);
// Numeric M on the cached pattern from the values of A (compensated sums).
// SPD: M = (A + A^T) / 2; GENERAL: M = A^T A. Returns E_NUMERIC on overflow.
int32_t csr_numeric_m(qising_context_t *ctx, int32_t matrix_type, const CsrPattern &P,
                      const double *a, std::vector<double> &mv);

// y = A x, y = A^T x, y = M x.
void spmv(const CsrPattern &P, const double *a, const double *x, double *y);
void spmv_t(const CsrPattern &P, const double *a, const double *x, double *y);
void spmv_m(const CsrPattern &P, const double *mv, const double *x, double *y);

// Scale-safe vector norms and dot product.
double nrm2(const double *x, size_t n);
double nrm_inf(const double *x, size_t n);
double dot(const double *x, const double *y, size_t n);

// Preconditioner on M: NONE, JACOBI (1 / diag) or IC(0) with Manteuffel
// shifts alpha = 1e-3 * 2^j (j = 0..6) and a Jacobi fallback.
struct Precond {
    int32_t kind = QISING_PRECOND_NONE;  // effective kind after fallback
    bool shifted = false;                // IC(0) broke down at least once
    std::vector<double> dinv;            // Jacobi
    std::vector<double> lv;              // IC(0) factor on the lower M pattern
    std::vector<int64_t> lrp;
    std::vector<int32_t> lci;
    std::vector<int64_t> ldiag;
    size_t n = 0;                        // system size (set by build for every kind)
    // Builds the requested preconditioner; E_NUMERIC on a diagonal <= 0.
    int32_t build(qising_context_t *ctx, int32_t requested, const CsrPattern &P,
                  const std::vector<double> &mv);
    void apply(const double *r, double *z) const;
};

// FP64 PCG (SPD) / preconditioned CGLS (GENERAL) on the scaled system.
// tol_abs is the absolute residual target in the same scaled units.
struct KrylovResult {
    int32_t iters = 0;
    int32_t converged = 0;
    double  rnorm = 0.0;
};
int32_t krylov_solve(qising_context_t *ctx, int32_t matrix_type, const CsrPattern &P,
                     const double *a, const Precond &M, const double *b, double *x,
                     int32_t max_iters, double tol_abs, double rel_tol,
                     KrylovResult &res);

}  // namespace qisingi

#endif  // QISING_SOLVERS_INTERNAL_HPP
