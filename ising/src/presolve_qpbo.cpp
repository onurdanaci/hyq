// qising: Boros-Hammer-Sun roof-duality (QPBO) presolve.
//
// Implication network on V = {S, T} u {v_i, vbar_i}. Node lit(i, -1) is the
// literal [s_i = -1] (the brief's v_i), lit(i, +1) the literal [s_i = +1]
// (vbar_i); comp(u) = u ^ 1 and comp(S) = T. Writing the Ising function as a
// posiform with non-negative coefficients
//     h_i s_i       = 2|h_i| [s_i = sgn(h_i)]                    - |h_i|
//     J s_i s_j<0   = 2|J| ([s_i=+][s_j=-] + [s_i=-][s_j=+])       - |J|
//     J s_i s_j>0   = 2|J| ([s_i=+][s_j=+] + [s_i=-][s_j=-])       - |J|
// a term a [l_u][l_v] gives the skew-symmetric arc pair l_u -> comp(l_v),
// l_v -> comp(l_u) with capacity a/2 each, and a linear term a [l] the pair
// l -> T, S -> comp(l). Hence h_i > 0: S -> v_i, vbar_i -> T; h_i < 0:
// v_i -> T, S -> vbar_i; J < 0: v_i <-> v_j, vbar_i <-> vbar_j; J > 0:
// vbar_i <-> v_j, v_i <-> vbar_j (capacities |h_i|, |J_ij| scaled per
// connected component by the power of two that puts the component's max at
// [2^959, 2^960): exact, finite for subnormal and 1e308 models, and no term
// of an unrelated component is flushed; see qpbo_fix).
//
// After Dinic's max flow the residual is symmetrised,
//     c_sym(u -> w) = (c_f(u -> w) + c_f(comp(w) -> comp(u))) / 2,
// which is again a maximum flow with an exactly skew-symmetric residual.
// Literals reachable from S are strongly persistent; then the strongly
// connected components of the remaining residual graph are assigned in
// reverse topological order (Tarjan's completion order), skipping
// self-complementary components (weak persistency).
//
// Rounding noise is judged per arc: an arc is open when its residual exceeds
// 64 * DBL_EPSILON times its own capacity (never a global threshold, which
// would erase O(1) arcs next to a 1e15 field). Residuals in (0, threshold]
// are "dust" of unknown sign. A literal is fixed strongly only if it is
// reachable with dust closed and its complement is unreachable with dust
// open (reachability is monotone, so this holds for every reading of the
// dust); the weak stage skips every component in which dust touches a free
// literal or leaves a free literal S-reachable.
#include "qising_internal.hpp"

#include <algorithm>
#include <cfloat>
#include <memory>

namespace qisingi {
namespace {

struct Net {
    int32_t N = 0;
    std::vector<int32_t> to;
    std::vector<double> res;
    std::vector<int64_t> mirror;
    std::vector<double> thr;            // per-arc noise threshold: 64 eps * capacity
    std::vector<int64_t> adj_ptr, adj;  // CSR of edge ids per tail node

    int64_t add_edge(int32_t u, int32_t w, double cap, std::vector<int32_t> &tail) {
        int64_t e = (int64_t)to.size();
        to.push_back(w);
        res.push_back(cap);
        tail.push_back(u);
        to.push_back(u);
        res.push_back(0.0);
        tail.push_back(w);
        thr.push_back(64.0 * DBL_EPSILON * cap);  // pair invariant: res[e] + res[e^1] = cap
        thr.push_back(64.0 * DBL_EPSILON * cap);
        mirror.push_back(-1);
        mirror.push_back(-1);
        return e;
    }
};

}  // namespace

int32_t qpbo_fix(qising_context_t *ctx, const qising_bqm_t *b, int8_t *fixed, int32_t *n_fixed) {
    const int32_t n = b->n;
    std::fill(fixed, fixed + n, (int8_t)0);
    *n_fixed = 0;
    const double M = b->max_abs;
    if (n == 0 || M == 0.0) return QISING_OK;  // constant function: nothing to fix
    // Connected components over the nonzero couplers are independent flow
    // problems (they share only S and T), so each is scaled by its own power of
    // two, max -> [2^959, 2^960): exact, and a 1e-200 field next to an unrelated
    // 1e200 coupler keeps its value. A component whose own span still leaves a
    // nonzero coefficient below 2^-1000 after scaling (span > ~1960 bits) is
    // "unsafe": its arcs may have lost capacity, so none of its spins is fixed.
    std::vector<int32_t> comp((size_t)n);
    for (int32_t i = 0; i < n; ++i) comp[(size_t)i] = i;
    auto root = [&](int32_t x) {
        while (comp[(size_t)x] != x) x = comp[(size_t)x] = comp[(size_t)comp[(size_t)x]];
        return x;
    };
    for (size_t k = 0; k < b->uval.size(); ++k)
        if (b->uval[k] != 0.0) {
            const int32_t a = root(b->urow[k]), c = root(b->ucol[k]);
            if (a != c) comp[(size_t)std::max(a, c)] = std::min(a, c);
        }
    for (int32_t i = 0; i < n; ++i) comp[(size_t)i] = root(i);
    std::vector<double> cmax((size_t)n, 0.0);
    for (int32_t i = 0; i < n; ++i) cmax[(size_t)comp[(size_t)i]] = std::max(cmax[(size_t)comp[(size_t)i]], std::fabs(b->h[(size_t)i]));
    for (size_t k = 0; k < b->uval.size(); ++k)
        cmax[(size_t)comp[(size_t)b->urow[k]]] = std::max(cmax[(size_t)comp[(size_t)b->urow[k]]], std::fabs(b->uval[k]));
    std::vector<int> cshift((size_t)n, 0);
    std::vector<uint8_t> unsafe((size_t)n, 0);
    for (int32_t i = 0; i < n; ++i)
        if (comp[(size_t)i] == i && cmax[(size_t)i] > 0.0) {
            int e = 0;
            (void)std::frexp(cmax[(size_t)i], &e);
            cshift[(size_t)i] = 960 - e;
        }
    auto scaled = [&](int32_t var, double v) {
        const int32_t c = comp[(size_t)var];
        const double w = std::ldexp(v, cshift[(size_t)c]);
        if (v != 0.0 && !(std::fabs(w) >= 0x1p-1000)) unsafe[(size_t)c] = 1;
        return w;
    };
    const int32_t S = 2 * n, T = 2 * n + 1;
    auto lit = [](int32_t i, int s) { return 2 * i + (s > 0 ? 0 : 1); };

    Net g;
    g.N = 2 * n + 2;
    std::vector<int32_t> tail;
    size_t est = 4 * (size_t)n + 8 * b->uval.size();
    g.to.reserve(est);
    g.res.reserve(est);
    g.mirror.reserve(est);
    tail.reserve(est);
    auto arc_pair = [&](int32_t u, int32_t w, double cap) {  // u -> w and comp(w) -> comp(u)
        int64_t e0 = g.add_edge(u, w, cap, tail);
        int64_t e1 = g.add_edge(w ^ 1, u ^ 1, cap, tail);
        g.mirror[(size_t)e0] = e1;
        g.mirror[(size_t)e1] = e0;
        g.mirror[(size_t)(e0 ^ 1)] = e1 ^ 1;
        g.mirror[(size_t)(e1 ^ 1)] = e0 ^ 1;
    };
    auto term2 = [&](int32_t lu, int32_t lv, double cap) { arc_pair(lu, lv ^ 1, cap); };
    for (int32_t i = 0; i < n; ++i) {
        double h = scaled(i, b->h[(size_t)i]);
        if (h > 0.0) arc_pair(lit(i, +1), T, h);        // [s_i=+]: v̄_i -> T, S -> v_i
        else if (h < 0.0) arc_pair(lit(i, -1), T, -h);  // [s_i=-]: v_i -> T, S -> v̄_i
    }
    for (size_t k = 0; k < b->uval.size(); ++k) {
        int32_t i = b->urow[k], j = b->ucol[k];
        double J = scaled(i, b->uval[k]);
        if (J < 0.0) {
            term2(lit(i, +1), lit(j, -1), -J);
            term2(lit(i, -1), lit(j, +1), -J);
        } else if (J > 0.0) {
            term2(lit(i, +1), lit(j, +1), J);
            term2(lit(i, -1), lit(j, -1), J);
        }
    }
    const int64_t E = (int64_t)g.to.size();
    g.adj_ptr.assign((size_t)g.N + 1, 0);
    for (int64_t e = 0; e < E; ++e) g.adj_ptr[(size_t)tail[(size_t)e] + 1]++;
    for (int32_t u = 0; u < g.N; ++u) g.adj_ptr[(size_t)u + 1] += g.adj_ptr[(size_t)u];
    g.adj.assign((size_t)E, 0);
    {
        std::vector<int64_t> pos(g.adj_ptr.begin(), g.adj_ptr.end() - 1);
        for (int64_t e = 0; e < E; ++e) g.adj[(size_t)pos[(size_t)tail[(size_t)e]]++] = e;
    }

    // ---- Dinic ----
    std::vector<int32_t> level((size_t)g.N), queue((size_t)g.N);
    std::vector<int64_t> it((size_t)g.N), path;
    path.reserve((size_t)g.N);
    for (;;) {
        std::fill(level.begin(), level.end(), -1);
        int32_t qh = 0, qt = 0;
        level[(size_t)S] = 0;
        queue[(size_t)qt++] = S;
        while (qh < qt) {
            int32_t u = queue[(size_t)qh++];
            for (int64_t a = g.adj_ptr[(size_t)u]; a < g.adj_ptr[(size_t)u + 1]; ++a) {
                int64_t e = g.adj[(size_t)a];
                int32_t w = g.to[(size_t)e];
                if (g.res[(size_t)e] > g.thr[(size_t)e] && level[(size_t)w] < 0) {
                    level[(size_t)w] = level[(size_t)u] + 1;
                    queue[(size_t)qt++] = w;
                }
            }
        }
        if (level[(size_t)T] < 0) break;
        for (int32_t u = 0; u < g.N; ++u) it[(size_t)u] = g.adj_ptr[(size_t)u];
        // iterative blocking-flow DFS with current-arc pointers
        path.clear();
        int32_t u = S;
        for (;;) {
            if (u == T) {
                double f = INFINITY;
                for (int64_t e : path) f = std::min(f, g.res[(size_t)e]);
                for (int64_t e : path) {
                    g.res[(size_t)e] -= f;
                    g.res[(size_t)(e ^ 1)] += f;
                }
                path.clear();
                u = S;
                continue;
            }
            bool adv = false;
            for (; it[(size_t)u] < g.adj_ptr[(size_t)u + 1]; ++it[(size_t)u]) {
                int64_t e = g.adj[(size_t)it[(size_t)u]];
                int32_t w = g.to[(size_t)e];
                if (g.res[(size_t)e] > g.thr[(size_t)e] && level[(size_t)w] == level[(size_t)u] + 1) {
                    path.push_back(e);
                    u = w;
                    adv = true;
                    break;
                }
            }
            if (adv) continue;
            if (u == S) break;
            level[(size_t)u] = -1;  // dead end
            int64_t e = path.back();
            path.pop_back();
            u = g.to[(size_t)(e ^ 1)];
            ++it[(size_t)u];
        }
    }

    // ---- symmetrised residual ----
    std::vector<double> rs((size_t)E);
    for (int64_t e = 0; e < E; ++e) rs[(size_t)e] = 0.5 * (g.res[(size_t)e] + g.res[(size_t)g.mirror[(size_t)e]]);

    // symmetrised threshold (mirror arcs carry equal capacities)
    auto open_arc = [&](int64_t e) { return rs[(size_t)e] > std::max(g.thr[(size_t)e], g.thr[(size_t)g.mirror[(size_t)e]]); };
    auto dust_arc = [&](int64_t e) { return rs[(size_t)e] > 0.0 && !open_arc(e); };
    // strong persistency: reachable from S with dust closed (R) / open (R')
    auto reach = [&](bool with_dust, std::vector<uint8_t> &seen) {
        seen.assign((size_t)g.N, 0);
        int32_t qh = 0, qt = 0;
        seen[(size_t)S] = 1;
        queue[(size_t)qt++] = S;
        while (qh < qt) {
            int32_t x = queue[(size_t)qh++];
            for (int64_t a = g.adj_ptr[(size_t)x]; a < g.adj_ptr[(size_t)x + 1]; ++a) {
                int64_t e = g.adj[(size_t)a];
                int32_t w = g.to[(size_t)e];
                if ((open_arc(e) || (with_dust && dust_arc(e))) && !seen[(size_t)w]) {
                    seen[(size_t)w] = 1;
                    queue[(size_t)qt++] = w;
                }
            }
        }
    };
    std::vector<uint8_t> seen, seen_d;
    reach(false, seen);
    reach(true, seen_d);
    int32_t nf = 0;
    for (int32_t i = 0; i < n; ++i) {
        const int32_t lp = lit(i, +1), lm = lit(i, -1);
        if (unsafe[(size_t)comp[(size_t)i]]) continue;
        if (seen[(size_t)lp] && !seen_d[(size_t)lm]) {
            fixed[i] = (int8_t)1;
            ++nf;
        } else if (seen[(size_t)lm] && !seen_d[(size_t)lp]) {
            fixed[i] = (int8_t)-1;
            ++nf;
        }
    }

    // weak persistency: Tarjan SCC on the remaining literals (SCCs never cross
    // components). The SCC rule needs the free literals cut off from S and T:
    // a component with a free literal in R' (S-reachable once dust opens: a
    // dust arc left the strong stage undecided) or with dust among its free
    // literals has an uncertain residual order and is skipped, as are unsafe
    // components.
    std::vector<uint8_t> skip(unsafe);
    for (int32_t x = 0; x < 2 * n; ++x)
        if (fixed[x >> 1] == 0 && seen_d[(size_t)x]) skip[(size_t)comp[(size_t)(x >> 1)]] = 1;
    auto free_lit = [&](int32_t x) { return x < 2 * n && fixed[x >> 1] == 0; };
    for (int64_t e = 0; e < E; ++e)
        if (dust_arc(e) && free_lit(tail[(size_t)e]) && free_lit(g.to[(size_t)e]))
            skip[(size_t)comp[(size_t)(tail[(size_t)e] >> 1)]] = 1;
    auto active = [&](int32_t x) { return free_lit(x) && !skip[(size_t)comp[(size_t)(x >> 1)]]; };
    std::vector<int32_t> idx((size_t)g.N, -1), low((size_t)g.N, 0), stk, comp_nodes;
    std::vector<uint8_t> on((size_t)g.N, 0);
    std::vector<int32_t> cs_node;     // call stack nodes
    std::vector<int64_t> cs_arc;      // next arc position per call-stack frame
    std::vector<int8_t> weak((size_t)n, 0);
    int32_t counter = 0;
    for (int32_t root = 0; root < 2 * n; ++root) {
        if (!active(root) || idx[(size_t)root] >= 0) continue;
        cs_node.push_back(root);
        cs_arc.push_back(g.adj_ptr[(size_t)root]);
        idx[(size_t)root] = low[(size_t)root] = counter++;
        stk.push_back(root);
        on[(size_t)root] = 1;
        while (!cs_node.empty()) {
            int32_t x = cs_node.back();
            int64_t &a = cs_arc.back();
            bool pushed = false;
            for (; a < g.adj_ptr[(size_t)x + 1]; ++a) {
                int64_t e = g.adj[(size_t)a];
                int32_t w = g.to[(size_t)e];
                if (!open_arc(e) || !active(w)) continue;
                if (idx[(size_t)w] < 0) {
                    idx[(size_t)w] = low[(size_t)w] = counter++;
                    stk.push_back(w);
                    on[(size_t)w] = 1;
                    ++a;
                    cs_node.push_back(w);
                    cs_arc.push_back(g.adj_ptr[(size_t)w]);
                    pushed = true;
                    break;
                } else if (on[(size_t)w]) {
                    low[(size_t)x] = std::min(low[(size_t)x], idx[(size_t)w]);
                }
            }
            if (pushed) continue;
            // x finished
            if (low[(size_t)x] == idx[(size_t)x]) {
                comp_nodes.clear();
                int32_t w;
                do {
                    w = stk.back();
                    stk.pop_back();
                    on[(size_t)w] = 0;
                    comp_nodes.push_back(w);
                } while (w != x);
                // components complete in reverse topological order (sinks first)
                bool selfcomp = false, assigned = false;
                for (int32_t y : comp_nodes) {
                    if (weak[(size_t)(y >> 1)] != 0) assigned = true;
                }
                if (!assigned) {
                    std::sort(comp_nodes.begin(), comp_nodes.end());
                    for (size_t q = 1; q < comp_nodes.size(); ++q)
                        if ((comp_nodes[q] >> 1) == (comp_nodes[q - 1] >> 1)) selfcomp = true;
                    if (!selfcomp)
                        for (int32_t y : comp_nodes) weak[(size_t)(y >> 1)] = (y & 1) ? (int8_t)-1 : (int8_t)1;
                }
            }
            cs_node.pop_back();
            cs_arc.pop_back();
            if (!cs_node.empty()) {
                int32_t p = cs_node.back();
                low[(size_t)p] = std::min(low[(size_t)p], low[(size_t)x]);
            }
        }
    }
    for (int32_t i = 0; i < n; ++i)
        if (fixed[i] == 0 && weak[(size_t)i] != 0) {
            fixed[i] = weak[(size_t)i];
            ++nf;
        }
    *n_fixed = nf;
    (void)ctx;
    return QISING_OK;
}

int32_t qpbo_reduce(qising_context_t *ctx, const qising_bqm_t *b, const int8_t *fixed, qising_bqm_t **reduced,
                    int32_t *free_index) {
    const int32_t n = b->n;
    int32_t nr = 0;
    for (int32_t i = 0; i < n; ++i) free_index[i] = fixed[i] ? -1 : nr++;
    KSum off;
    off.add(b->offset);
    std::vector<KSum> hs((size_t)nr);
    for (int32_t i = 0; i < n; ++i) {
        if (fixed[i]) off.add(b->h[(size_t)i] * (double)fixed[i]);
        else hs[(size_t)free_index[i]].add(b->h[(size_t)i]);
    }
    std::vector<int32_t> ur, uc;
    std::vector<double> uv;
    for (size_t k = 0; k < b->uval.size(); ++k) {
        int32_t i = b->urow[k], j = b->ucol[k];
        double J = b->uval[k];
        if (fixed[i] && fixed[j]) off.add(J * (double)(fixed[i] * fixed[j]));  // each pair once
        else if (fixed[i]) hs[(size_t)free_index[j]].add(J * (double)fixed[i]);
        else if (fixed[j]) hs[(size_t)free_index[i]].add(J * (double)fixed[j]);
        else {
            ur.push_back(free_index[i]);  // monotone relabelling keeps the order
            uc.push_back(free_index[j]);
            uv.push_back(J);
        }
    }
    std::vector<double> h((size_t)nr);
    for (int32_t r = 0; r < nr; ++r) h[(size_t)r] = hs[(size_t)r].value();
    return bqm_from_canonical(ctx, nr, b->vartype, std::move(h), std::move(ur), std::move(uc), std::move(uv),
                              off.value(), reduced);
}

}  // namespace qisingi

using namespace qisingi;

extern "C" QISING_EXPORT int32_t qising_bqm_presolve_qpbo(qising_context_t *ctx, const qising_bqm_t *bqm,
                                                          int8_t *fixed_out, int32_t *n_fixed_out,
                                                          qising_bqm_t **reduced_out, int32_t *free_index_out) {
    if (!ctx) return QISING_E_ARG;
    if (!bqm) return fail(ctx, QISING_E_ARG, "qising: bqm is NULL");
    if (reduced_out) *reduced_out = nullptr;
    QISING_TRY
    std::vector<int8_t> fx((size_t)bqm->n);
    int32_t nf = 0;
    int32_t st = qpbo_fix(ctx, bqm, fx.data(), &nf);
    if (st != QISING_OK) return st;
    if (fixed_out) std::copy(fx.begin(), fx.end(), fixed_out);
    if (n_fixed_out) *n_fixed_out = nf;
    if (reduced_out || free_index_out) {
        std::vector<int32_t> fi((size_t)bqm->n);
        qising_bqm_t *red = nullptr;
        st = qpbo_reduce(ctx, bqm, fx.data(), &red, fi.data());
        if (st != QISING_OK) return st;
        if (free_index_out) std::copy(fi.begin(), fi.end(), free_index_out);
        if (reduced_out) *reduced_out = red;
        else qising_bqm_destroy(red);
    }
    return QISING_OK;
    QISING_CATCH(ctx)
}
