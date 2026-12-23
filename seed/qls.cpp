// Variational solver for the nodal equations of a water network, called from inside EPANET's Newton loop.
//
//   1. classical: eliminate easy nodes exactly (few neighbours, or almost rigidly coupled), then strongest couplings
//      first until the core fits on nq qubits
//   2. quantum:   VQLS on the Jacobi-scaled core. A and b never enter a circuit: the 2^nq settings (one per XOR mask m)
//                 give every <i|rho|i^m>, and both terms of the cost are sums over those numbers
//   3. classical: safeguarded refinement, x += alpha*y with the best alpha, so a rough answer can only help
//   4. classical: back-substitute the eliminated nodes
//
//   build:  done by qls.py, for Linux and macOS
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <random>
#include <set>
#include <vector>
struct Job;
extern "C" void nc_zprobs(Job*, const double*, double*);
typedef std::vector<double> Vec;

struct Qls {
    int nq, D, np, ncz; std::vector<Job*> jobs; std::vector<int> layout; Vec ru, rd;  // jobs[m] = ansatz + basis change of mask m
    int max_deg = 2, iters = 40, max_refine = 40, train = 1, starts = 30, recycle = 0; double strong = .9, inner_tol = .3, refine_tol = 1e-6, shots = 0; bool undo_readout = false, purify = true;
    std::mt19937_64 rng{1};
    long nsolve = 0, ncore = 0, ninner = 0, ncirc = 0, nfail = 0; int maxcore = 0, maxrules = 0; double shots_used = 0, worst = 0, quality = 0, kappa = 0;

    // Ansatz: RY on every qubit, then CZ gates on alternating bonds, each followed by RY on its two qubits. One bond at a
    // time matters: with full CZ layers on a 3-qubit line, <Y0 Y2> is conserved and most solutions are unreachable at any depth.
    Vec ansatz(const Vec& th) const {
        Vec v(D, 0.); v[0] = 1; int k = 0;
        auto ry = [&](int q) { const double c = cos(th[k] / 2), s = sin(th[k] / 2); ++k; for (int i = 0; i < D; ++i) if (!(i >> q & 1)) { const double a = v[i], b = v[i | 1 << q]; v[i] = c * a - s * b; v[i | 1 << q] = s * a + c * b; } };
        for (int q = 0; q < nq; ++q) ry(q);
        for (int g = 0, par = 0; g < ncz; par ^= 1) for (int q = par; q + 1 < nq && g < ncz; q += 2, ++g) { for (int i = 0; i < D; ++i) if ((i >> q & 3) == 3) v[i] = -v[i]; ry(q); ry(q + 1); }
        return v;
    }
    // Real part of the density matrix, estimated from all 2^nq measurement settings
    Vec tomography(const Vec& th) {
        Vec rho(D * D, 0.), p(D), q(D);
        for (int m = 0; m < D; ++m) {
            nc_zprobs(jobs[m], th.data(), p.data()); ++ncirc;
            for (int z = 0; z < D; ++z) { int y = 0; for (int v = 0; v < nq; ++v) y |= (z >> layout[m * nq + v] & 1) << v; q[y] = std::max(p[z], 0.); }   // physical -> virtual bits
            if (shots > 0) { double left = 1; long n = (long)shots; shots_used += shots;           // multinomial, drawn as a chain of binomials
                for (int z = 0; z < D; ++z) { const double f = left > 1e-15 ? std::min(1., q[z] / left) : 0; const long k = n > 0 && f > 0 ? std::binomial_distribution<long>(n, f)(rng) : 0; left -= q[z]; n -= k; q[z] = k / shots; } }
            if (undo_readout) for (int v = 0; v < nq; ++v) { const double u = ru[layout[m * nq + v]], d = rd[layout[m * nq + v]], det = 1 - u - d;
                for (int z = 0; z < D; ++z) if (!(z >> v & 1)) { const double a = q[z], b = q[z | 1 << v]; q[z] = ((1 - d) * a - d * b) / det; q[z | 1 << v] = ((1 - u) * b - u * a) / det; } }
            if (m == 0) { for (int i = 0; i < D; ++i) rho[i * D + i] = q[i]; continue; }
            const int piv = m & -m;
            for (int i = 0; i < D; ++i) if (!(i & piv)) { const int j = i ^ m; rho[i * D + j] = rho[j * D + i] = (q[i] - q[i | piv]) / 2; }
        }
        return rho;
    }
    static Vec leading(Vec A, int n, double* kappa = nullptr) {              // leading eigenvector (and condition number), cyclic Jacobi rotations
        Vec V(n * n, 0.); for (int i = 0; i < n; ++i) V[i * n + i] = 1;
        for (int s = 0; s < 30; ++s) { double off = 0; for (int p = 0; p < n; ++p) for (int q = p + 1; q < n; ++q) { const double g = A[p * n + q]; off += g * g; if (fabs(g) < 1e-300) continue;
                const double t0 = (A[q * n + q] - A[p * n + p]) / (2 * g), t = (t0 >= 0 ? 1 : -1) / (fabs(t0) + sqrt(1 + t0 * t0)), c = 1 / sqrt(1 + t * t), u = t * c;
                for (int k = 0; k < n; ++k) { const double a = A[k * n + p], b = A[k * n + q]; A[k * n + p] = c * a - u * b; A[k * n + q] = u * a + c * b; }
                for (int k = 0; k < n; ++k) { const double a = A[p * n + k], b = A[q * n + k]; A[p * n + k] = c * a - u * b; A[q * n + k] = u * a + c * b; }
                for (int k = 0; k < n; ++k) { const double a = V[k * n + p], b = V[k * n + q]; V[k * n + p] = c * a - u * b; V[k * n + q] = u * a + c * b; } }
            if (off < 1e-26) break; }
        int m = 0, l = 0; for (int i = 1; i < n; ++i) { if (A[i * n + i] > A[m * n + m]) m = i; if (A[i * n + i] < A[l * n + l]) l = i; } if (kappa) *kappa = A[m * n + m] / A[l * n + l];
        Vec v(n); for (int k = 0; k < n; ++k) v[k] = V[k * n + m]; return v;
    }
    // State read from the device: the largest eigenvector of the measured matrix drops most incoherent noise
    Vec measure(const Vec& th) {
        const Vec R = tomography(th); if (purify) return leading(R, D);
        Vec y(D); int m = 0; for (int i = 1; i < D; ++i) if (R[i * D + i] > R[m * D + m]) m = i;
        for (int i = 0; i < D; ++i) y[i] = (R[m * D + i] < 0 ? -1 : 1) * sqrt(std::max(R[i * D + i], 0.));
        return y;
    }
    // One VQLS run for A y ~ b (b normalised, padded to D): minimise 1 - <b|A rho A|b> / Tr(rho A^2), the squared relative
    // residual at the best scale, by damped Gauss-Newton. A turn by pi/2 gives dv/dtheta = (v(+pi/2) - cos(pi/4) v) / (2 sin(pi/4)),
    // so the same code works on measured states. train: 0 = all states measured on the device, 1 = angles trained on the exact
    // ansatz state and only the final state measured, 2 = no training (random angles, a control)
    Vec vqls(const Vec& A, const Vec& b) {
        auto mul = [&](const Vec& v) { Vec w(D, 0.); for (int i = 0; i < D; ++i) for (int j = 0; j < D; ++j) w[i] += A[i * D + j] * v[j]; return w; };
        auto cost = [&](const Vec& v) { const Vec w = mul(v); double p = 0, q = 0; for (int i = 0; i < D; ++i) { p += w[i] * b[i]; q += w[i] * w[i]; } return 1 - p * p / q; };
        auto state = [&](const Vec& t) { return train ? ansatz(t) : measure(t); };
        ++ninner; std::uniform_real_distribution<double> U(-M_PI, M_PI); const double tol = inner_tol * inner_tol; Vec best, best_th; double best_c = 1e300;
        for (int start = 0; start < (train == 2 ? 1 : starts) && best_c > tol; ++start) {
            Vec th(np); for (double& t : th) t = U(rng);
            Vec v = state(th); double c = cost(v), lam = .1; int fails = 0;
            for (int it = 0; train != 2 && it < iters && c > tol && fails < 6; ++it) {
                const Vec w = mul(v); double ww = 0, bw = 0; for (int i = 0; i < D; ++i) { ww += w[i] * w[i]; bw += w[i] * b[i]; }
                const double al = bw / ww; std::vector<Vec> J(np);                      // residual b - al*A*v, the scale al projected out
                for (int k = 0; k < np; ++k) { Vec t = th; t[k] += M_PI / 2; Vec p = state(t); double o = 0; for (int i = 0; i < D; ++i) o += p[i] * v[i];
                    for (int i = 0; i < D; ++i) p[i] = ((o < 0 ? -p[i] : p[i]) - M_SQRT1_2 * v[i]) * M_SQRT1_2;
                    J[k] = mul(p); double z = 0; for (int i = 0; i < D; ++i) z += J[k][i] * w[i]; for (int i = 0; i < D; ++i) J[k][i] = al * (J[k][i] - z / ww * w[i]); }
                Vec H(np * np), g(np, 0.); for (int k = 0; k < np; ++k) { for (int i = 0; i < D; ++i) g[k] += J[k][i] * (b[i] - al * w[i]); for (int l = 0; l < np; ++l) { double z = 0; for (int i = 0; i < D; ++i) z += J[k][i] * J[l][i]; H[k * np + l] = z; } }
                const double c0 = c; for (int tries = 0; tries < 5; ++tries) {
                    Vec M = H, d = g; double tr = 0; for (int k = 0; k < np; ++k) tr += H[k * np + k]; for (int k = 0; k < np; ++k) M[k * np + k] += lam * (H[k * np + k] + 1e-3 * tr / np + 1e-14);
                    for (int k = 0; k < np; ++k) for (int r = k + 1; r < np; ++r) { const double f = M[r * np + k] / M[k * np + k]; for (int l = k; l < np; ++l) M[r * np + l] -= f * M[k * np + l]; d[r] -= f * d[k]; }
                    for (int k = np - 1; k >= 0; --k) { for (int l = k + 1; l < np; ++l) d[k] -= M[k * np + l] * d[l]; d[k] /= M[k * np + k]; }
                    Vec t = th; for (int k = 0; k < np; ++k) t[k] += std::max(-1.5, std::min(1.5, d[k])); Vec p = state(t); const double cn = cost(p);
                    if (cn < c) { th = t; v = p; c = cn; lam = std::max(lam / 5, 1e-7); break; }
                    lam *= 6; }
                fails = c > .97 * c0 ? fails + 1 : 0;
            }
            if (c < best_c) { best_c = c; best_th = th; best = v; }
        }
        return train ? measure(best_th) : best;
    }

    int solve(int n, const int* ptr, const int* row, const double* val, const double* rhs, double* x) {
        ++nsolve; std::vector<std::map<int, double>> A(n); Vec d(n), b(rhs, rhs + n);                     // off-diagonal rows and diagonal
        for (int j = 0; j < n; ++j) for (int k = ptr[j]; k < ptr[j + 1]; ++k) if (row[k] == j) d[j] = val[k]; else if (val[k] != 0) A[row[k]][j] = val[k];
        std::vector<char> alive(n, 1); std::vector<int> order; std::set<std::pair<int, int>> byd; for (int i = 0; i < n; ++i) byd.insert({(int)A[i].size(), i});
        int left = n; bool forced = false;                                                                  // ---- 1. exact elimination
        while (left > 0) { int pick = byd.begin()->second;
            if (forced && left <= D) break;
            if (forced || byd.begin()->first > max_deg) { double bs = 0; int pi = -1, pj = -1; for (int i = 0; i < n; ++i) if (alive[i]) for (auto& e : A[i]) if (e.first > i) { const double c = fabs(e.second) / sqrt(d[i] * d[e.first]); if (c > bs) { bs = c; pi = i; pj = e.first; } }
                if (!forced && bs <= strong) { maxrules = std::max(maxrules, left); if (left <= D) break; forced = true; }
                // One end of the strongest coupling goes: the survivors are weakly coupled, which keeps the core well conditioned
                auto pull = [&](int i) { double t = 0; for (auto& e : A[i]) t += fabs(e.second) / sqrt(d[i] * d[e.first]); return t; };
                if (pi >= 0) pick = forced ? (pull(pi) >= pull(pj) ? pi : pj) : (A[pi].size() <= A[pj].size() ? pi : pj); }
            if (!(d[pick] > 0)) return 1;
            byd.erase({(int)A[pick].size(), pick}); std::vector<std::pair<int, double>> nb(A[pick].begin(), A[pick].end());
            for (auto& e : nb) { byd.erase({(int)A[e.first].size(), e.first}); A[e.first].erase(pick); }
            for (size_t i = 0; i < nb.size(); ++i) { const double f = nb[i].second / d[pick]; const int p = nb[i].first; b[p] -= f * b[pick]; d[p] -= f * nb[i].second; for (size_t j = 0; j < nb.size(); ++j) if (j != i) A[p][nb[j].first] -= f * nb[j].second; }
            for (auto& e : nb) byd.insert({(int)A[e.first].size(), e.first});
            alive[pick] = 0; order.push_back(pick); --left; }
        std::vector<int> core; for (int i = 0; i < n; ++i) if (alive[i]) core.push_back(i); const int m = (int)core.size(); maxcore = std::max(maxcore, m);
        if (m) { ++ncore; Vec S(D * D, 0.), r(D, 0.), sol(D, 0.), sc(m); for (int i = 0; i < D; ++i) S[i * D + i] = 1;     // ---- 2. scaled core, padded with 1
            for (int i = 0; i < m; ++i) { if (!(d[core[i]] > 0)) return 1; sc[i] = 1 / sqrt(d[core[i]]); }
            for (int i = 0; i < m; ++i) { r[i] = b[core[i]] * sc[i]; for (int j = 0; j < m; ++j) if (j != i) { auto it = A[core[i]].find(core[j]); S[i * D + j] = it == A[core[i]].end() ? 0 : it->second * sc[i] * sc[j]; } }
            { double k = 0; leading(S, D, &k); kappa = std::max(kappa, k); }
            const double r0 = norm(r); std::vector<Vec> Y, W; int bad = 0;
            for (int it = 0; it < max_refine && r0 > 0 && norm(r) > refine_tol * r0; ++it) {                                // ---- 3. safeguarded refinement
                const double nr = norm(r); Vec u(D); for (int i = 0; i < D; ++i) u[i] = r[i] / nr;
                Vec y = vqls(S, u), w(D, 0.); for (int i = m; i < D; ++i) y[i] = 0;
                for (int i = 0; i < D; ++i) for (int j = 0; j < D; ++j) w[i] += S[i * D + j] * y[j];
                { double p = 0, q = 0; for (int i = 0; i < D; ++i) { p += w[i] * u[i]; q += w[i] * w[i]; } quality += sqrt(std::max(0., 1 - p * p / q)); }
                for (int pass = 0; pass < 2; ++pass) for (size_t k = 0; k < W.size(); ++k) { double p = 0; for (int i = 0; i < D; ++i) p += w[i] * W[k][i]; for (int i = 0; i < D; ++i) { w[i] -= p * W[k][i]; y[i] -= p * Y[k][i]; } }
                const double nw = norm(w); if (!(nw > 1e-12)) { if (++bad > 5) break; continue; }
                double al = 0; for (int i = 0; i < D; ++i) { w[i] /= nw; y[i] /= nw; al += w[i] * r[i]; }
                for (int i = 0; i < D; ++i) { sol[i] += al * y[i]; r[i] -= al * w[i]; }
                if (recycle) { Y.push_back(y); W.push_back(w); if ((int)W.size() >= m) { Y.clear(); W.clear(); } }        // best combination of all earlier answers
            }
            if (r0 > 0) { const double w = norm(r) / r0; worst = std::max(worst, w); if (w > refine_tol) ++nfail; }
            for (int i = 0; i < m; ++i) x[core[i]] = sol[i] * sc[i]; }
        for (int k = (int)order.size() - 1; k >= 0; --k) { const int p = order[k]; double s = b[p]; for (auto& e : A[p]) s -= e.second * x[e.first]; x[p] = s / d[p]; }                                             // ---- 4.
        return 0;
    }
    static double norm(const Vec& v) { double s = 0; for (double a : v) s += a * a; return sqrt(s); }
};

extern "C" {
struct QlsOptions { int max_deg, iters, max_refine, train, starts, recycle, undo_readout, purify; double strong, inner_tol, refine_tol, shots; long long seed; };
Qls* qls_new(int nq, int ncz, void* const* jobs, const int* layout, int nphys, const double* ru, const double* rd) { Qls* q = new Qls; q->nq = nq; q->D = 1 << nq; q->ncz = ncz; q->np = nq + 2 * ncz; for (int i = 0; i < q->D; ++i) q->jobs.push_back((Job*)jobs[i]); q->layout.assign(layout, layout + nq * q->D); q->ru.assign(ru, ru + nphys); q->rd.assign(rd, rd + nphys); return q; }
void qls_free(Qls* q) { delete q; }
void qls_set(Qls* q, const QlsOptions* o) { q->max_deg = o->max_deg; q->strong = o->strong; q->iters = o->iters; q->inner_tol = o->inner_tol; q->refine_tol = o->refine_tol; q->max_refine = o->max_refine; q->train = o->train; q->starts = o->starts; q->recycle = o->recycle; q->shots = o->shots; q->undo_readout = o->undo_readout; q->purify = o->purify; q->rng.seed(o->seed); }
void qls_stats(Qls* q, double* o) { const double v[] = {(double)q->nsolve, (double)q->ncore, (double)q->maxrules, (double)q->maxcore, (double)q->ninner, (double)q->ncirc, q->shots_used, (double)q->nfail, q->worst, q->ninner ? q->quality / q->ninner : 0, q->kappa}; std::copy(v, v + 11, o); q->nsolve = q->ncore = q->ninner = q->ncirc = q->nfail = 0; q->maxcore = q->maxrules = 0; q->shots_used = q->worst = q->quality = q->kappa = 0; }
// Matches EPANET's EN_LinearSolver: pass this function and the Qls* as context.
int qls_callback(int n, const int* ptr, const int* row, const double* val, const double* rhs, double* x, void* ctx) { return ((Qls*)ctx)->solve(n, ptr, row, val, rhs, x); }
void qls_ansatz(Qls* q, const double* th, double* v) { const Vec r = q->ansatz(Vec(th, th + q->np)); std::copy(r.begin(), r.end(), v); }
void qls_tomography(Qls* q, const double* th, double* rho) { const Vec r = q->tomography(Vec(th, th + q->np)); std::copy(r.begin(), r.end(), rho); }
}
