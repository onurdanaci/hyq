// qising: context, BQM / HUBO intermediate representation, QUBO <-> Ising
// conversion, topology hash and Rosenberg quadratization.
#include "qising_internal.hpp"

#include <algorithm>
#include <map>
#include <memory>
#include <numeric>
#include <utility>

using namespace qisingi;

namespace {

// Canonical 64-bit topology hash over (n, row_ptr, col_ind): no coefficient
// magnitudes and no heap addresses (Trap #49), so it is stable across runs,
// processes and hosts and survives qising_bqm_update_linear_and_offset.
uint64_t topo_hash(int32_t n, const std::vector<int64_t> &rp, const std::vector<int32_t> &ci) {
    uint64_t h = mix64(0x7169736e67ULL ^ (uint64_t)(uint32_t)n);  // "qisng"
    auto put = [&h](uint64_t v) { h = mix64(h ^ (v + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2))); };
    for (int64_t v : rp) put((uint64_t)v);
    put(0xfeedULL);
    for (int32_t v : ci) put((uint64_t)(uint32_t)v);
    return h;
}

struct Coup {
    int32_t i, j;
    double v;
};

// Merge duplicate (i < j) couplers with compensated sums in a platform
// independent order (stable sort on the key, then the input order).
void merge_couplers(std::vector<Coup> &c, std::vector<int32_t> &urow, std::vector<int32_t> &ucol,
                    std::vector<double> &uval) {
    std::stable_sort(c.begin(), c.end(), [](const Coup &a, const Coup &b) {
        return a.i < b.i || (a.i == b.i && a.j < b.j);
    });
    urow.clear();
    ucol.clear();
    uval.clear();
    size_t k = 0;
    while (k < c.size()) {
        size_t e = k;
        KSum s;
        while (e < c.size() && c[e].i == c[k].i && c[e].j == c[k].j) s.add(c[e++].v);
        urow.push_back(c[k].i);
        ucol.push_back(c[k].j);
        uval.push_back(s.value());
        k = e;
    }
}

int32_t check_coo(qising_context_t *ctx, int32_t n, const double *lin, int64_t n_terms, const int32_t *row,
                  const int32_t *col, const double *val, double offset, qising_bqm_t **out) {
    if (!ctx) return QISING_E_ARG;
    if (!out) return fail(ctx, QISING_E_ARG, "qising: out is NULL");
    *out = nullptr;
    if (n < 0 || n > kMaxVars) return fail(ctx, QISING_E_ARG, "qising: n_vars outside [0, (INT32_MAX-2)/2]");
    if (n_terms < 0) return fail(ctx, QISING_E_ARG, "qising: n_terms < 0");
    if (n_terms > 0 && (!row || !col || !val)) return fail(ctx, QISING_E_ARG, "qising: NULL coupler array");
    if (!is_finite(offset)) return fail(ctx, QISING_E_ARG, "qising: non-finite offset");
    if (lin)
        for (int32_t i = 0; i < n; ++i)
            if (!is_finite(lin[i])) {
                set_err(ctx, "qising: non-finite linear bias at %d", (int)i);
                return QISING_E_ARG;
            }
    for (int64_t k = 0; k < n_terms; ++k) {
        if (row[k] < 0 || row[k] >= n || col[k] < 0 || col[k] >= n) {
            set_err(ctx, "qising: coupler %lld index out of range", (long long)k);
            return QISING_E_ARG;
        }
        if (!is_finite(val[k])) {
            set_err(ctx, "qising: non-finite coupler value at %lld", (long long)k);
            return QISING_E_ARG;
        }
    }
    return QISING_OK;
}

// Binary-domain merged data -> canonical spin model.
//   q x_i                 = q/2 + (q/2) s_i
//   Q x_i x_j (i < j)     = Q/4 (1 + s_i + s_j + s_i s_j)
int32_t qubo_to_canonical(qising_context_t *ctx, int32_t n, const std::vector<KSum> &qlin,
                          const std::vector<int32_t> &urow, const std::vector<int32_t> &ucol,
                          const std::vector<double> &qval, KSum off, qising_bqm_t **out) {
    std::vector<KSum> hs((size_t)n);
    for (int32_t i = 0; i < n; ++i) {
        double q = qlin[(size_t)i].value();
        hs[(size_t)i].add(0.5 * q);
        off.add(0.5 * q);
    }
    std::vector<double> jv(qval.size());
    for (size_t k = 0; k < qval.size(); ++k) {
        double q4 = 0.25 * qval[k];
        jv[k] = q4;
        hs[(size_t)urow[k]].add(q4);
        hs[(size_t)ucol[k]].add(q4);
        off.add(q4);
    }
    std::vector<double> h((size_t)n);
    for (int32_t i = 0; i < n; ++i) h[(size_t)i] = hs[(size_t)i].value();
    std::vector<int32_t> r(urow), c(ucol);
    return bqm_from_canonical(ctx, n, QISING_VARTYPE_BINARY, std::move(h), std::move(r), std::move(c),
                              std::move(jv), off.value(), out);
}

int32_t sample_to_spins(int32_t n, int32_t vartype, const int8_t *sample, std::vector<int8_t> &s) {
    if (vartype != QISING_VARTYPE_SPIN && vartype != QISING_VARTYPE_BINARY) return QISING_E_ARG;
    if (n > 0 && !sample) return QISING_E_ARG;
    s.resize((size_t)n);
    for (int32_t i = 0; i < n; ++i) {
        int8_t v = sample[i];
        if (vartype == QISING_VARTYPE_SPIN) {
            if (v != 1 && v != -1) return QISING_E_ARG;
            s[(size_t)i] = v;
        } else {
            if (v != 0 && v != 1) return QISING_E_ARG;
            s[(size_t)i] = (int8_t)(2 * v - 1);
        }
    }
    return QISING_OK;
}

}  // namespace

// ---- canonical builder & energies ---------------------------------------------
namespace qisingi {

int32_t bqm_from_canonical(qising_context_t *ctx, int32_t n, int32_t vartype, std::vector<double> &&h,
                           std::vector<int32_t> &&urow, std::vector<int32_t> &&ucol, std::vector<double> &&uval,
                           double offset, qising_bqm_t **out) {
    *out = nullptr;
    if (!is_finite(offset)) return fail(ctx, QISING_E_NUMERIC, "qising: offset overflowed to a non-finite value");
    double mh = 0.0, mj = 0.0;
    for (double v : h) {
        if (!is_finite(v)) return fail(ctx, QISING_E_NUMERIC, "qising: linear bias overflowed");
        mh = std::max(mh, std::fabs(v));
    }
    for (double v : uval) {
        if (!is_finite(v)) return fail(ctx, QISING_E_NUMERIC, "qising: coupler overflowed");
        mj = std::max(mj, std::fabs(v));
    }
    qising_bqm *b = new qising_bqm();
    b->n = n;
    b->vartype = vartype;
    b->offset = offset;
    b->h = std::move(h);
    b->urow = std::move(urow);
    b->ucol = std::move(ucol);
    b->uval = std::move(uval);
    b->max_abs = std::max(mh, mj);
    // symmetric CSR (columns ascending within a row because the COO is sorted)
    size_t m = b->uval.size();
    std::vector<int64_t> deg((size_t)n + 1, 0);
    for (size_t k = 0; k < m; ++k) {
        deg[(size_t)b->urow[k] + 1]++;
        deg[(size_t)b->ucol[k] + 1]++;
    }
    for (int32_t i = 0; i < n; ++i) deg[(size_t)i + 1] += deg[(size_t)i];
    b->rp = deg;
    b->ci.assign(2 * m, 0);
    b->cv.assign(2 * m, 0.0);
    std::vector<int64_t> pos(deg.begin(), deg.end() - 1);
    // lower-triangle neighbours (j < i) first, then upper (j > i): ascending.
    for (size_t k = 0; k < m; ++k) {  // entries (row=ucol, col=urow): j = urow < i = ucol
        int32_t i = b->ucol[k];
        b->ci[(size_t)pos[(size_t)i]] = b->urow[k];
        b->cv[(size_t)pos[(size_t)i]++] = b->uval[k];
    }
    for (size_t k = 0; k < m; ++k) {
        int32_t i = b->urow[k];
        b->ci[(size_t)pos[(size_t)i]] = b->ucol[k];
        b->cv[(size_t)pos[(size_t)i]++] = b->uval[k];
    }
    b->topo_hash = topo_hash(n, b->rp, b->ci);
    *out = b;
    return QISING_OK;
}

// Energies: terms below 2^900 are summed as they are (exact for subnormals,
// no flush of a 1e-200 field next to an unrelated 1e200 coupler). Only when
// max(|c|, |E_0|) = f 2^e has e > 960 are the terms >= 2^900 summed in units
// of 2^(e-960) and scaled back once (exact powers of two), so a partial sum
// can overflow only when the energy itself does (-1e308 - 1e308 + 1e308 stays
// -1e308), and the result is +-Inf exactly when the true energy exceeds FP64.
namespace {
struct ESum {
    int ex = 0;
    KSum hi, lo;
    ESum(double max_abs, double offset) {
        const double m = std::max(max_abs, std::fabs(offset));
        int e = 0;
        if (m > 0.0 && std::isfinite(m)) (void)std::frexp(m, &e);
        ex = e > 960 ? e - 960 : 0;
    }
    void add(double t) {
        if (ex > 0 && std::fabs(t) >= 0x1p900) hi.add(std::ldexp(t, -ex));
        else lo.add(t);
    }
    double value() const { return ex > 0 ? std::ldexp(hi.value(), ex) + lo.value() : lo.value(); }
};
}  // namespace

double bqm_energy_spins(const qising_bqm_t *b, const int8_t *s) {
    ESum e(b->max_abs, b->offset);
    e.add(b->offset);
    for (int32_t i = 0; i < b->n; ++i) e.add(b->h[(size_t)i] * (double)s[i]);
    for (size_t k = 0; k < b->uval.size(); ++k) e.add(b->uval[k] * (double)(s[b->urow[k]] * s[b->ucol[k]]));
    return e.value();
}

double hubo_energy_spins(const qising_hubo_t *hb, const int8_t *s) {
    ESum e(hb->max_abs, hb->offset);
    e.add(hb->offset);
    size_t nt = hb->coef.size();
    for (size_t t = 0; t < nt; ++t) {
        double p = 1.0;
        for (int64_t k = hb->tp[t]; k < hb->tp[t + 1]; ++k) {
            int8_t v = s[hb->tv[(size_t)k]];
            if (hb->vartype == QISING_VARTYPE_BINARY) {
                if (v < 0) {
                    p = 0.0;
                    break;
                }
            } else {
                p *= (double)v;
            }
        }
        e.add(hb->coef[t] * p);
    }
    return e.value();
}

}  // namespace qisingi

// ---- version, inits ----------------------------------------------------------------
// One hardware-graph validator for the callback registration and
// qising_embedding_find_or_cache (Carbon r024d RA-5a).
int32_t qisingi::check_hardware_graph(qising_context_t *ctx, const qising_hardware_graph_t *graph) {
    if (!graph || !size_ok(graph)) return fail(ctx, QISING_E_ARG, "qising: invalid hardware graph struct");
    if (graph->num_qubits < 0 || graph->num_qubits > kMaxVars || graph->num_edges < 0)
        return fail(ctx, QISING_E_ARG, "qising: hardware graph sizes out of range");
    if (graph->num_edges > 0 && !graph->edges) return fail(ctx, QISING_E_ARG, "qising: hardware graph edges NULL");
    if (graph->topology_family < 0 || graph->topology_family > 3 || graph->reserved != 0)
        return fail(ctx, QISING_E_ARG, "qising: hardware graph topology_family / reserved invalid");
    for (int k = 0; k < 2; ++k)
        if (!is_finite(graph->h_range[k]) || !is_finite(graph->j_range[k]))
            return fail(ctx, QISING_E_ARG, "qising: non-finite hardware range");
    if (!(graph->h_range[0] < 0.0 && graph->h_range[1] > 0.0 && graph->j_range[0] < 0.0 && graph->j_range[1] > 0.0))
        return fail(ctx, QISING_E_ARG, "qising: hardware ranges must satisfy lo < 0 < hi");
    for (int32_t e = 0; e < graph->num_edges; ++e) {
        int32_t u = graph->edges[2 * (size_t)e], v = graph->edges[2 * (size_t)e + 1];
        if (u < 0 || v < 0 || u >= graph->num_qubits || v >= graph->num_qubits || u == v)
            return fail(ctx, QISING_E_ARG, "qising: hardware edge endpoint invalid");
    }
    return QISING_OK;
}

extern "C" {

QISING_EXPORT int32_t qising_abi_version(void) { return QISING_ABI; }

QISING_EXPORT void qising_sample_options_init(qising_sample_options_t *o) {
    if (!o) return;
    std::memset(o, 0, sizeof *o);
    o->struct_size = sizeof *o;
    o->backend = QISING_BACKEND_CPU_SA;
    o->mode = QISING_MODE_OPTIMIZE;
    o->num_reads = 10;
    o->num_sweeps = 1000;
    o->seed = 0;
    o->beta_min = 0.0;
    o->beta_max = 0.0;
    o->beta = 1.0;
    o->gamma = 1.0;
    o->gamma_start = 0.0;
    o->gamma_end = 0.0;
    o->penalty_safety = 1.25;
    o->chain_kappa = 1.0;
    o->trotter_slices = 16;
    o->use_presolve = 0;
    o->greedy_polish = 1;
    o->tabu_tenure = 0;
    o->tabu_restarts = 4;
    o->num_threads = 0;
    o->burn_in_sweeps = 256;
    o->thin_sweeps = 4;
    o->num_chains = 0;
    o->auto_scale = 1;
    o->pt_num_replicas = 0;
    o->reserved = 0;
    o->cuda_stream = nullptr;
}

QISING_EXPORT void qising_hw_schedule_init(qising_hw_schedule_t *s) {
    if (!s) return;
    std::memset(s, 0, sizeof *s);
    s->struct_size = sizeof *s;
    s->annealing_time_us = 20.0;
    s->programming_thermalization_us = 1000.0;
    s->readout_thermalization_us = 0.0;
}

QISING_EXPORT void qising_hardware_graph_init(qising_hardware_graph_t *g) {
    if (!g) return;
    std::memset(g, 0, sizeof *g);
    g->struct_size = sizeof *g;
    g->h_range[0] = -4.0;
    g->h_range[1] = 4.0;
    g->j_range[0] = -1.0;
    g->j_range[1] = 1.0;
}

QISING_EXPORT void qising_gpu_info_init(qising_gpu_info_t *info) {
    if (!info) return;
    std::memset(info, 0, sizeof *info);
    info->struct_size = sizeof *info;
}

QISING_EXPORT int32_t qising_gpu_probe(qising_gpu_info_t *info) {
    if (!info || !size_ok(info)) return QISING_E_ARG;
    return qisingi_gpu_probe(info);
}

// ---- context ---------------------------------------------------------------------------
QISING_EXPORT int32_t qising_context_create(qising_context_t **out) {
    if (!out) return QISING_E_ARG;
    *out = nullptr;
    qising_context *c = new (std::nothrow) qising_context();
    if (!c) return QISING_E_MEMORY;
    *out = c;
    return QISING_OK;
}

QISING_EXPORT void qising_context_destroy(qising_context_t *ctx) { delete ctx; }

QISING_EXPORT const char *qising_context_last_error(const qising_context_t *ctx) {
    if (!ctx) return "qising: NULL context";
    return ctx->err;
}

QISING_EXPORT int32_t qising_context_set_vram_limit(qising_context_t *ctx, uint64_t bytes) {
    if (!ctx) return QISING_E_ARG;
    ctx->vram_limit = bytes;
    return QISING_OK;
}

QISING_EXPORT int32_t qising_context_set_physical_qpu_callback(qising_context_t *ctx, qising_physical_qpu_fn fn,
                                                               void *user, const qising_hardware_graph_t *graph,
                                                               const qising_hw_schedule_t *sched) {
    if (!ctx) return QISING_E_ARG;
    QISING_TRY
    if (!fn) {
        ctx->qpu_fn = nullptr;
        ctx->qpu_user = nullptr;
        ctx->has_graph = 0;
        ctx->graph_edges.clear();
        ctx->graph_active.clear();
        ctx->graph_aedges.clear();
        ctx->graph_hw = 0;
        ctx->sched_t.clear();
        ctx->sched_s.clear();
        return QISING_OK;
    }
    {
        const int32_t gst = qisingi::check_hardware_graph(ctx, graph);
        if (gst != QISING_OK) return gst;
    }
    std::vector<double> st, ss;
    qising_hw_schedule_t sc;
    qising_hw_schedule_init(&sc);
    if (sched) {
        if (!size_ok(sched) || sched->num_points < 0 || sched->reserved != 0)
            return fail(ctx, QISING_E_ARG, "qising: invalid schedule struct");
        if (sched->num_points > 0 && (!sched->time_us || !sched->s_frac))
            return fail(ctx, QISING_E_ARG, "qising: schedule arrays NULL");
        for (int32_t p = 0; p < sched->num_points; ++p) {
            double t = sched->time_us[p], s = sched->s_frac[p];
            if (!is_finite(t) || !is_finite(s) || t < 0.0 || s < 0.0 || s > 1.0 ||
                (p > 0 && t < sched->time_us[p - 1]))
                return fail(ctx, QISING_E_ARG, "qising: schedule point invalid");
            st.push_back(t);
            ss.push_back(s);
        }
        const double d[3] = {sched->annealing_time_us, sched->programming_thermalization_us,
                             sched->readout_thermalization_us};
        for (double x : d)
            if (!is_finite(x) || x < 0.0) return fail(ctx, QISING_E_ARG, "qising: schedule duration invalid");
        sc = *sched;
        sc.struct_size = sizeof sc;
    }
    ctx->graph_edges.assign(graph->edges, graph->edges + 2 * (size_t)graph->num_edges);
    if (graph->qubit_active) ctx->graph_active.assign(graph->qubit_active, graph->qubit_active + graph->num_qubits);
    else ctx->graph_active.clear();
    ctx->graph = *graph;
    ctx->graph.struct_size = sizeof ctx->graph;
    ctx->graph.edges = ctx->graph_edges.empty() ? nullptr : ctx->graph_edges.data();
    ctx->graph.qubit_active = ctx->graph_active.empty() ? nullptr : ctx->graph_active.data();
    qisingi::graph_index(&ctx->graph, ctx->graph_aedges, ctx->graph_hw);
    ctx->sched_t = std::move(st);
    ctx->sched_s = std::move(ss);
    ctx->sched = sc;
    ctx->sched.time_us = ctx->sched_t.empty() ? nullptr : ctx->sched_t.data();
    ctx->sched.s_frac = ctx->sched_s.empty() ? nullptr : ctx->sched_s.data();
    ctx->has_graph = 1;
    ctx->qpu_fn = fn;
    ctx->qpu_user = user;
    return QISING_OK;
    QISING_CATCH(ctx)
}

// ---- BQM -----------------------------------------------------------------------------------
QISING_EXPORT int32_t qising_bqm_create_ising_coo(qising_context_t *ctx, int32_t n_vars, const double *h,
                                                  int64_t n_terms, const int32_t *row, const int32_t *col,
                                                  const double *j, double offset, qising_bqm_t **out) {
    int32_t st = check_coo(ctx, n_vars, h, n_terms, row, col, j, offset, out);
    if (st != QISING_OK) return st;
    QISING_TRY
    KSum off;
    off.add(offset);
    std::vector<Coup> c;
    c.reserve((size_t)n_terms);
    for (int64_t k = 0; k < n_terms; ++k) {
        if (row[k] == col[k]) off.add(j[k]);  // s_i^2 = 1
        else c.push_back({std::min(row[k], col[k]), std::max(row[k], col[k]), j[k]});
    }
    std::vector<int32_t> ur, uc;
    std::vector<double> uv;
    merge_couplers(c, ur, uc, uv);
    std::vector<double> hv((size_t)n_vars, 0.0);
    if (h) std::copy(h, h + n_vars, hv.begin());
    return bqm_from_canonical(ctx, n_vars, QISING_VARTYPE_SPIN, std::move(hv), std::move(ur), std::move(uc),
                              std::move(uv), off.value(), out);
    QISING_CATCH(ctx)
}

QISING_EXPORT int32_t qising_bqm_create_qubo_coo(qising_context_t *ctx, int32_t n_vars, const double *q_linear,
                                                 int64_t n_terms, const int32_t *row, const int32_t *col,
                                                 const double *q, double offset, qising_bqm_t **out) {
    int32_t st = check_coo(ctx, n_vars, q_linear, n_terms, row, col, q, offset, out);
    if (st != QISING_OK) return st;
    QISING_TRY
    std::vector<KSum> lin((size_t)n_vars);
    if (q_linear)
        for (int32_t i = 0; i < n_vars; ++i) lin[(size_t)i].add(q_linear[i]);
    std::vector<Coup> c;
    c.reserve((size_t)n_terms);
    for (int64_t k = 0; k < n_terms; ++k) {
        if (row[k] == col[k]) lin[(size_t)row[k]].add(q[k]);  // x_i^2 = x_i
        else c.push_back({std::min(row[k], col[k]), std::max(row[k], col[k]), q[k]});
    }
    std::vector<int32_t> ur, uc;
    std::vector<double> uv;
    merge_couplers(c, ur, uc, uv);
    KSum off;
    off.add(offset);
    return qubo_to_canonical(ctx, n_vars, lin, ur, uc, uv, off, out);
    QISING_CATCH(ctx)
}

QISING_EXPORT int32_t qising_bqm_update_linear_and_offset(qising_bqm_t *bqm, const double *h, double offset) {
    if (!bqm || !is_finite(offset)) return QISING_E_ARG;
    double mh = 0.0;
    if (h) {
        for (int32_t i = 0; i < bqm->n; ++i) {
            if (!is_finite(h[i])) return QISING_E_ARG;
            mh = std::max(mh, std::fabs(h[i]));
        }
        std::copy(h, h + bqm->n, bqm->h.begin());
    } else {
        for (double v : bqm->h) mh = std::max(mh, std::fabs(v));
    }
    double mj = 0.0;
    for (double v : bqm->uval) mj = std::max(mj, std::fabs(v));
    bqm->offset = offset;
    bqm->max_abs = std::max(mh, mj);
    return QISING_OK;
}

QISING_EXPORT int32_t qising_bqm_eval_energy(const qising_bqm_t *bqm, int32_t vartype, const int8_t *sample,
                                             double *energy_out) {
    if (!bqm || !energy_out) return QISING_E_ARG;
    QISING_TRY
    std::vector<int8_t> s;
    int32_t st = sample_to_spins(bqm->n, vartype, sample, s);
    if (st != QISING_OK) return st;
    *energy_out = bqm_energy_spins(bqm, s.data());
    return is_finite(*energy_out) ? QISING_OK : QISING_E_NUMERIC;  // energy overflows FP64
    QISING_CATCH(nullptr)
}

QISING_EXPORT int32_t qising_bqm_get_info(const qising_bqm_t *bqm, int32_t *n_vars, int64_t *n_couplers,
                                          double *offset, uint64_t *topology_hash, int32_t *vartype) {
    if (!bqm) return QISING_E_ARG;
    if (n_vars) *n_vars = bqm->n;
    if (n_couplers) *n_couplers = (int64_t)bqm->uval.size();
    if (offset) *offset = bqm->offset;
    if (topology_hash) *topology_hash = bqm->topo_hash;
    if (vartype) *vartype = bqm->vartype;
    return QISING_OK;
}

QISING_EXPORT int32_t qising_bqm_export_ising(const qising_bqm_t *bqm, double *h, int32_t *row, int32_t *col,
                                              double *j, double *offset) {
    if (!bqm) return QISING_E_ARG;
    if (h) std::copy(bqm->h.begin(), bqm->h.end(), h);
    if (row) std::copy(bqm->urow.begin(), bqm->urow.end(), row);
    if (col) std::copy(bqm->ucol.begin(), bqm->ucol.end(), col);
    if (j) std::copy(bqm->uval.begin(), bqm->uval.end(), j);
    if (offset) *offset = bqm->offset;
    return QISING_OK;
}

// Spin -> binary:  h s = 2h x - h ;  J s_i s_j = 4J x_i x_j - 2J x_i - 2J x_j + J.
QISING_EXPORT int32_t qising_bqm_export_qubo(const qising_bqm_t *bqm, double *q_linear, int32_t *row, int32_t *col,
                                             double *q, double *offset) {
    if (!bqm) return QISING_E_ARG;
    QISING_TRY
    std::vector<KSum> lin((size_t)bqm->n);
    KSum off;
    off.add(bqm->offset);
    for (int32_t i = 0; i < bqm->n; ++i) {
        lin[(size_t)i].add(2.0 * bqm->h[(size_t)i]);
        off.add(-bqm->h[(size_t)i]);
    }
    for (size_t k = 0; k < bqm->uval.size(); ++k) {
        double jv = bqm->uval[k];
        lin[(size_t)bqm->urow[k]].add(-2.0 * jv);
        lin[(size_t)bqm->ucol[k]].add(-2.0 * jv);
        off.add(jv);
        if (!is_finite(4.0 * jv)) return QISING_E_NUMERIC;  // binary coefficient overflows
    }
    for (int32_t i = 0; i < bqm->n; ++i)
        if (!is_finite(lin[(size_t)i].value())) return QISING_E_NUMERIC;
    if (!is_finite(off.value())) return QISING_E_NUMERIC;
    if (q)
        for (size_t k = 0; k < bqm->uval.size(); ++k) q[k] = 4.0 * bqm->uval[k];
    if (q_linear)
        for (int32_t i = 0; i < bqm->n; ++i) q_linear[i] = lin[(size_t)i].value();
    if (row) std::copy(bqm->urow.begin(), bqm->urow.end(), row);
    if (col) std::copy(bqm->ucol.begin(), bqm->ucol.end(), col);
    if (offset) *offset = off.value();
    return QISING_OK;
    QISING_CATCH(nullptr)
}

QISING_EXPORT void qising_bqm_destroy(qising_bqm_t *bqm) { delete bqm; }

// ---- HUBO ----------------------------------------------------------------------------------
QISING_EXPORT int32_t qising_hubo_create(qising_context_t *ctx, int32_t n_vars, int32_t vartype, int64_t n_terms,
                                         const int64_t *term_ptr, const int32_t *term_vars, const double *coeffs,
                                         double offset, qising_hubo_t **out) {
    if (!ctx) return QISING_E_ARG;
    if (!out) return fail(ctx, QISING_E_ARG, "qising: out is NULL");
    *out = nullptr;
    if (n_vars < 0 || n_vars > kMaxVars) return fail(ctx, QISING_E_ARG, "qising: n_vars outside [0, (INT32_MAX-2)/2]");
    if (vartype != QISING_VARTYPE_SPIN && vartype != QISING_VARTYPE_BINARY)
        return fail(ctx, QISING_E_ARG, "qising: vartype must be SPIN or BINARY");
    if (n_terms < 0) return fail(ctx, QISING_E_ARG, "qising: n_terms < 0");
    if (!is_finite(offset)) return fail(ctx, QISING_E_ARG, "qising: non-finite offset");
    if (n_terms > 0 && (!term_ptr || !coeffs)) return fail(ctx, QISING_E_ARG, "qising: NULL term arrays");
    if (n_terms > 0) {
        if (term_ptr[0] != 0) return fail(ctx, QISING_E_ARG, "qising: term_ptr[0] must be 0");
        for (int64_t t = 0; t < n_terms; ++t)
            if (term_ptr[t + 1] < term_ptr[t]) return fail(ctx, QISING_E_ARG, "qising: term_ptr not monotone");
        if (term_ptr[n_terms] > 0 && !term_vars) return fail(ctx, QISING_E_ARG, "qising: term_vars NULL");
    }
    QISING_TRY
    KSum off;
    off.add(offset);
    struct Term {
        std::vector<int32_t> v;
        double c;
    };
    std::vector<Term> terms;
    terms.reserve((size_t)n_terms);
    std::vector<int32_t> tmp;
    for (int64_t t = 0; t < n_terms; ++t) {
        if (!is_finite(coeffs[t])) {
            set_err(ctx, "qising: non-finite coefficient at term %lld", (long long)t);
            return QISING_E_ARG;
        }
        tmp.assign(term_vars + term_ptr[t], term_vars + term_ptr[t + 1]);
        for (int32_t v : tmp)
            if (v < 0 || v >= n_vars) {
                set_err(ctx, "qising: term %lld variable out of range", (long long)t);
                return QISING_E_ARG;
            }
        std::sort(tmp.begin(), tmp.end());
        std::vector<int32_t> red;
        for (size_t a = 0; a < tmp.size();) {
            size_t b = a;
            while (b < tmp.size() && tmp[b] == tmp[a]) ++b;
            size_t mult = b - a;
            // x^k = x (binary); s^k = s for odd k, 1 for even k (spin)
            if (vartype == QISING_VARTYPE_BINARY || (mult & 1u)) red.push_back(tmp[a]);
            a = b;
        }
        if (red.empty()) off.add(coeffs[t]);
        else terms.push_back({std::move(red), coeffs[t]});
    }
    std::stable_sort(terms.begin(), terms.end(), [](const Term &a, const Term &b) { return a.v < b.v; });
    qising_hubo *hb = new qising_hubo();
    std::unique_ptr<qising_hubo> guard(hb);
    hb->n = n_vars;
    hb->vartype = vartype;
    hb->tp.push_back(0);
    for (size_t a = 0; a < terms.size();) {
        size_t b = a;
        KSum s;
        while (b < terms.size() && terms[b].v == terms[a].v) s.add(terms[b++].c);
        double cv = s.value();
        if (!is_finite(cv)) return fail(ctx, QISING_E_NUMERIC, "qising: merged coefficient overflowed");
        hb->tv.insert(hb->tv.end(), terms[a].v.begin(), terms[a].v.end());
        hb->tp.push_back((int64_t)hb->tv.size());
        hb->coef.push_back(cv);
        hb->max_degree = std::max(hb->max_degree, (int32_t)terms[a].v.size());
        hb->max_abs = std::max(hb->max_abs, std::fabs(cv));
        a = b;
    }
    hb->offset = off.value();
    if (!is_finite(hb->offset)) return fail(ctx, QISING_E_NUMERIC, "qising: offset overflowed");
    // incidence lists
    hb->inc_ptr.assign((size_t)n_vars + 1, 0);
    for (int32_t v : hb->tv) hb->inc_ptr[(size_t)v + 1]++;
    for (int32_t i = 0; i < n_vars; ++i) hb->inc_ptr[(size_t)i + 1] += hb->inc_ptr[(size_t)i];
    hb->inc_term.assign(hb->tv.size(), 0);
    std::vector<int64_t> pos(hb->inc_ptr.begin(), hb->inc_ptr.end() - 1);
    for (size_t t = 0; t < hb->coef.size(); ++t)
        for (int64_t k = hb->tp[t]; k < hb->tp[t + 1]; ++k)
            hb->inc_term[(size_t)pos[(size_t)hb->tv[(size_t)k]]++] = (int64_t)t;
    *out = guard.release();
    return QISING_OK;
    QISING_CATCH(ctx)
}

QISING_EXPORT int32_t qising_hubo_eval_energy(const qising_hubo_t *hubo, int32_t vartype, const int8_t *sample,
                                              double *energy_out) {
    if (!hubo || !energy_out) return QISING_E_ARG;
    QISING_TRY
    std::vector<int8_t> s;
    int32_t st = sample_to_spins(hubo->n, vartype, sample, s);
    if (st != QISING_OK) return st;
    *energy_out = hubo_energy_spins(hubo, s.data());
    return is_finite(*energy_out) ? QISING_OK : QISING_E_NUMERIC;  // energy overflows FP64
    QISING_CATCH(nullptr)
}

QISING_EXPORT void qising_hubo_destroy(qising_hubo_t *hubo) { delete hubo; }

QISING_EXPORT int32_t qising_hubo_to_bqm_rosenberg(qising_context_t *ctx, const qising_hubo_t *hubo,
                                                   double penalty_safety, qising_bqm_t **out, int32_t *n_aux_out) {
    if (!ctx) return QISING_E_ARG;
    if (!hubo || !out) return fail(ctx, QISING_E_ARG, "qising: NULL hubo / out");
    *out = nullptr;
    if (!is_finite(penalty_safety) || !(penalty_safety > 0.0))
        return fail(ctx, QISING_E_ARG, "qising: penalty_safety must be finite and > 0");
    QISING_TRY
    int32_t n_aux = 0;
    int32_t st = hubo_rosenberg(ctx, hubo, penalty_safety, out, &n_aux);
    if (st == QISING_OK && n_aux_out) *n_aux_out = n_aux;
    return st;
    QISING_CATCH(ctx)
}

// qising_embedding_find_or_cache: minorminer_embed.cpp (r024d)


}  // extern "C"

// ---- Rosenberg quadratization ----------------------------------------------------------
namespace qisingi {

int32_t hubo_rosenberg(qising_context_t *ctx, const qising_hubo_t *hb, double safety, qising_bqm_t **out,
                       int32_t *n_aux) {
    using Key = std::vector<int32_t>;
    std::map<Key, KSum> T;  // binary-domain monomials (degree >= 1)
    KSum off;
    off.add(hb->offset);
    const size_t nt = hb->coef.size();
    for (size_t t = 0; t < nt; ++t) {
        Key v(hb->tv.begin() + hb->tp[t], hb->tv.begin() + hb->tp[t + 1]);
        double c = hb->coef[t];
        if (hb->vartype == QISING_VARTYPE_BINARY) {
            T[v].add(c);
            continue;
        }
        // prod_j s_j = prod_j (2 x_j - 1) = sum_S 2^|S| (-1)^(d-|S|) prod_{j in S} x_j
        const size_t d = v.size();
        if (d > 24) return fail(ctx, QISING_E_UNSUPPORTED, "qising: spin HUBO term degree > 24 cannot be expanded");
        for (uint32_t mask = 0; mask < (1u << d); ++mask) {
            Key sub;
            for (size_t a = 0; a < d; ++a)
                if (mask & (1u << a)) sub.push_back(v[a]);
            double w = std::ldexp(c, (int)sub.size());
            if ((d - sub.size()) & 1u) w = -w;
            if (sub.empty()) off.add(w);
            else T[sub].add(w);
        }
    }
    // Reference scale for eps: largest |c| over the binary-domain monomials.
    double cref = 0.0;
    for (auto &kv : T) cref = std::max(cref, std::fabs(kv.second.value()));
    int32_t ntot = hb->n;
    for (;;) {
        std::map<std::pair<int32_t, int32_t>, int64_t> cnt;
        for (auto &kv : T)
            if (kv.first.size() >= 3)
                for (size_t a = 0; a < kv.first.size(); ++a)
                    for (size_t b = a + 1; b < kv.first.size(); ++b) cnt[{kv.first[a], kv.first[b]}]++;
        if (cnt.empty()) break;
        std::pair<int32_t, int32_t> best{-1, -1};
        int64_t bc = -1;
        for (auto &kv : cnt)
            if (kv.second > bc) {
                bc = kv.second;
                best = kv.first;
            }
        if (ntot >= kMaxVars) return fail(ctx, QISING_E_MEMORY, "qising: quadratization exceeds the variable limit");
        const int32_t u = best.first, w = best.second, y = ntot++;
        std::map<Key, KSum> T2;
        KSum abs_sum;
        for (auto &kv : T) {
            const Key &k = kv.first;
            if (k.size() >= 3 && std::binary_search(k.begin(), k.end(), u) && std::binary_search(k.begin(), k.end(), w)) {
                Key nk;
                for (int32_t v : k)
                    if (v != u && v != w) nk.push_back(v);
                nk.push_back(y);  // y is the largest index: still sorted
                abs_sum.add(std::fabs(kv.second.value()));
                T2[nk].add(kv.second.value());
            } else {
                T2[k].add(kv.second.value());
            }
        }
        double S = abs_sum.value();
        double eps = std::ldexp(std::max(S, cref > 0.0 ? cref : 1.0), -30);
        double L = safety * S + eps;  // never zero
        if (!is_finite(L)) return fail(ctx, QISING_E_NUMERIC, "qising: Rosenberg penalty overflowed");
        // L (x_u x_w - 2 x_u y - 2 x_w y + 3 y)
        T2[Key{u, w}].add(L);
        T2[Key{u, y}].add(-2.0 * L);
        T2[Key{w, y}].add(-2.0 * L);
        T2[Key{y}].add(3.0 * L);
        T.swap(T2);
    }
    std::vector<KSum> lin((size_t)ntot);
    std::vector<int32_t> ur, uc;
    std::vector<double> uv;
    for (auto &kv : T) {  // map order: (i < j) pairs come out sorted
        double c = kv.second.value();
        if (kv.first.size() == 1) lin[(size_t)kv.first[0]].add(c);
        else {
            ur.push_back(kv.first[0]);
            uc.push_back(kv.first[1]);
            uv.push_back(c);
        }
    }
    // keep the canonical (row, col) order
    std::vector<size_t> idx(uv.size());
    std::iota(idx.begin(), idx.end(), 0);
    std::stable_sort(idx.begin(), idx.end(), [&](size_t a, size_t b) {
        return ur[a] < ur[b] || (ur[a] == ur[b] && uc[a] < uc[b]);
    });
    std::vector<int32_t> r2(uv.size()), c2(uv.size());
    std::vector<double> v2(uv.size());
    for (size_t k = 0; k < idx.size(); ++k) {
        r2[k] = ur[idx[k]];
        c2[k] = uc[idx[k]];
        v2[k] = uv[idx[k]];
    }
    *n_aux = ntot - hb->n;
    return qubo_to_canonical(ctx, ntot, lin, r2, c2, v2, off, out);
}

}  // namespace qisingi
