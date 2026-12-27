// Minor embedding and the EXT_PHYSICAL_QPU pipeline (r024d).
//
//   embed (Cai-Macready-Roy, deterministic, cached per (topology, hardware))
//   -> physical model: h_i / |C_i| per chain qubit, J_ij / #couplers(C_i, C_j)
//      per inter-chain coupler, -J_chain,i on every intra-chain coupler with
//      J_chain,i = max(kappa sqrt(sum_j J_ij^2), 0.5 |h_i|) (1.0 when both are
//      0 and |C_i| >= 2)
//   -> autoscale into the (possibly asymmetric) h_range / j_range
//   -> the registered callback, on the caller thread, outside any OpenMP region
//      or lock
//   -> majority vote per chain; 50/50 ties resolved in ascending logical index
//      by the exact logical energy change (keyed RNG on an exact 0.0 field);
//      chain_break_fraction = broken chains / (reads * n).
// Reported energies are always recomputed on the logical (E_0, h, J) by the
// caller (qising_sample_bqm).
//
// CMR: every logical vertex v gets a connected chain grown as the union of
// cheapest node-weighted paths from a root qubit to the chains of its
// embedded neighbours. A qubit used by k other chains costs alpha^k,
// saturated at 1e150 so that path sums stay finite (no Inf - Inf = NaN in
// Dijkstra). Rounds re-embed every vertex in a keyed random order until no
// qubit is shared, then continue while the (max chain, total qubits) pair
// improves.

#include "qising_internal.hpp"

#include <algorithm>
#include <queue>

using namespace qisingi;

namespace {

constexpr double kWeightCap = 1e150;
constexpr uint64_t TAG_EMBED = 0x656d626564ULL;  // "embed"
constexpr uint64_t TAG_TIE = 0x746965ULL;        // "tie"

struct SplitMix {
    uint64_t s;
    explicit SplitMix(uint64_t seed) : s(seed) {}
    uint64_t next() { return mix64(s += 0x9e3779b97f4a7c15ULL); }
    uint64_t below(uint64_t n) { return n ? next() % n : 0; }
};

bool active(const qising_hardware_graph_t *g, int32_t q) { return !g->qubit_active || g->qubit_active[q] != 0; }

// Deduplicated (u < v) edges between active qubits, sorted.
std::vector<std::pair<int32_t, int32_t>> active_edges(const qising_hardware_graph_t *g) {
    std::vector<std::pair<int32_t, int32_t>> e;
    e.reserve((size_t)g->num_edges);
    for (int32_t k = 0; k < g->num_edges; ++k) {
        int32_t u = g->edges[2 * (size_t)k], v = g->edges[2 * (size_t)k + 1];
        if (!active(g, u) || !active(g, v)) continue;
        if (u > v) std::swap(u, v);
        e.emplace_back(u, v);
    }
    std::sort(e.begin(), e.end());
    e.erase(std::unique(e.begin(), e.end()), e.end());
    return e;
}

uint64_t hw_hash_of(const qising_hardware_graph_t *g, const std::vector<std::pair<int32_t, int32_t>> &e) {
    if (g->hardware_id_hash != 0) return g->hardware_id_hash;
    uint64_t h = mix64(0x68775f6869ULL ^ (uint64_t)(uint32_t)g->num_qubits);
    auto put = [&h](uint64_t v) { h = mix64(h ^ (v + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2))); };
    put((uint64_t)(uint32_t)g->topology_family);
    for (int32_t q = 0; q < g->num_qubits; ++q) put(active(g, q) ? 1u : 0u);
    for (const auto &p : e) put(((uint64_t)(uint32_t)p.first << 32) | (uint32_t)p.second);
    return h == 0 ? 1 : h;
}

class Cmr {
public:
    Cmr(int32_t n, int32_t N, std::vector<std::vector<int32_t>> ladj, std::vector<std::vector<int32_t>> padj,
        std::vector<int32_t> qubits, uint64_t seed)
        : n_(n), N_(N), ladj_(std::move(ladj)), padj_(std::move(padj)), qubits_(std::move(qubits)), rng_(seed),
          chain_((size_t)n), occ_((size_t)N, 0), mark_((size_t)N, 0) {
        alpha_ = std::max(2.0, (double)qubits_.size());
    }

    // Returns true and fills the chains on success.
    bool run(std::vector<std::vector<int32_t>> &best) {
        constexpr int kTries = 4, kRounds = 96, kPatience = 8;
        for (int t = 0; t < kTries; ++t) {
            for (auto &c : chain_) c.clear();
            std::fill(occ_.begin(), occ_.end(), 0);
            std::vector<int32_t> order((size_t)n_);
            for (int32_t i = 0; i < n_; ++i) order[(size_t)i] = i;
            shuffle(order);
            for (int32_t v : order) embed_vertex(v);
            bool have = false;
            std::pair<int32_t, int64_t> best_score{0, 0};
            int stale = 0;
            for (int r = 0; r < kRounds; ++r) {
                if (overlap_free()) {
                    const auto sc = score();
                    if (!have || sc < best_score) {
                        have = true;
                        best_score = sc;
                        best = chain_;
                        stale = 0;
                    } else if (++stale >= kPatience) {
                        break;
                    }
                }
                shuffle(order);
                for (int32_t v : order) embed_vertex(v);
            }
            if (!have && overlap_free()) {
                have = true;
                best = chain_;
            }
            if (have) return true;
        }
        return false;
    }

private:
    int32_t n_, N_;
    std::vector<std::vector<int32_t>> ladj_, padj_;
    std::vector<int32_t> qubits_;  // active qubits, ascending
    SplitMix rng_;
    std::vector<std::vector<int32_t>> chain_;
    std::vector<int32_t> occ_;
    std::vector<uint8_t> mark_;
    double alpha_ = 2.0;
    std::vector<std::vector<double>> dist_;
    std::vector<std::vector<int32_t>> par_;

    void shuffle(std::vector<int32_t> &v) {
        for (size_t i = v.size(); i > 1; --i) std::swap(v[i - 1], v[(size_t)rng_.below(i)]);
    }
    double weight(int32_t q) const {
        const int32_t k = occ_[(size_t)q];
        if (k == 0) return 1.0;
        const double w = std::pow(alpha_, (double)k);
        return std::isfinite(w) && w < kWeightCap ? w : kWeightCap;
    }
    bool overlap_free() const {
        for (int32_t q : qubits_)
            if (occ_[(size_t)q] > 1) return false;
        for (const auto &c : chain_)
            if (c.empty()) return false;
        return true;
    }
    std::pair<int32_t, int64_t> score() const {
        int32_t mx = 0;
        int64_t tot = 0;
        for (const auto &c : chain_) {
            mx = std::max(mx, (int32_t)c.size());
            tot += (int64_t)c.size();
        }
        return {mx, tot};
    }
    // multi-source node-weighted Dijkstra from chain(u): dist 0 on the chain,
    // dist(q) = min over neighbours p of dist(p) + w(q)
    void dijkstra(const std::vector<int32_t> &src, std::vector<double> &d, std::vector<int32_t> &par) {
        d.assign((size_t)N_, INFINITY);
        par.assign((size_t)N_, -1);
        using E = std::pair<double, int32_t>;
        std::priority_queue<E, std::vector<E>, std::greater<E>> pq;
        for (int32_t q : src) {
            d[(size_t)q] = 0.0;
            pq.push({0.0, q});
        }
        while (!pq.empty()) {
            const E e = pq.top();
            pq.pop();
            if (e.first > d[(size_t)e.second]) continue;
            for (int32_t nb : padj_[(size_t)e.second]) {
                const double nd = e.first + weight(nb);
                if (nd < d[(size_t)nb]) {
                    d[(size_t)nb] = nd;
                    par[(size_t)nb] = e.second;
                    pq.push({nd, nb});
                }
            }
        }
    }
    void embed_vertex(int32_t v) {
        for (int32_t q : chain_[(size_t)v]) --occ_[(size_t)q];
        chain_[(size_t)v].clear();
        std::vector<int32_t> nb;
        for (int32_t u : ladj_[(size_t)v])
            if (!chain_[(size_t)u].empty()) nb.push_back(u);
        int32_t root = -1;
        if (nb.empty()) {  // cheapest qubit, keyed random among ties
            double bw = INFINITY;
            uint64_t ties = 0;
            for (int32_t q : qubits_) {
                const double w = weight(q);
                if (w < bw) {
                    bw = w;
                    root = q;
                    ties = 1;
                } else if (w == bw && rng_.below(++ties) == 0) {
                    root = q;
                }
            }
            if (root < 0) return;
            chain_[(size_t)v].push_back(root);
            ++occ_[(size_t)root];
            return;
        }
        dist_.resize(nb.size());
        par_.resize(nb.size());
        for (size_t k = 0; k < nb.size(); ++k) dijkstra(chain_[(size_t)nb[k]], dist_[k], par_[k]);
        double bc = INFINITY;
        uint64_t ties = 0;
        for (int32_t q : qubits_) {
            const double w = weight(q);
            double c = w;
            bool ok = true;
            for (size_t k = 0; k < nb.size() && ok; ++k) {
                const double d = dist_[k][(size_t)q];
                if (!std::isfinite(d)) ok = false;
                else if (d > 0.0) c += d - w;  // path cost excluding q itself
            }
            if (!ok) continue;
            if (c < bc) {
                bc = c;
                root = q;
                ties = 1;
            } else if (c == bc && rng_.below(++ties) == 0) {
                root = q;
            }
        }
        if (root < 0) return;  // neighbours unreachable (disconnected hardware)
        std::vector<int32_t> &ch = chain_[(size_t)v];
        auto add = [&](int32_t q) {
            if (!mark_[(size_t)q]) {
                mark_[(size_t)q] = 1;
                ch.push_back(q);
            }
        };
        add(root);
        for (size_t k = 0; k < nb.size(); ++k) {
            int32_t t = root;
            while (dist_[k][(size_t)t] > 0.0) {  // stop on the neighbour chain
                add(t);
                t = par_[k][(size_t)t];
            }
        }
        for (int32_t q : ch) {
            mark_[(size_t)q] = 0;
            ++occ_[(size_t)q];
        }
        std::sort(ch.begin(), ch.end());
    }
};

// Full validity check: disjoint non-empty connected chains on active qubits and
// at least one physical coupler for every logical coupler.
bool valid_embedding(const qising_bqm_t *b, const std::vector<std::vector<int32_t>> &ch,
                     const std::vector<std::vector<int32_t>> &padj, int32_t N) {
    std::vector<int32_t> owner((size_t)N, -1);
    for (size_t i = 0; i < ch.size(); ++i) {
        if (ch[i].empty()) return false;
        for (int32_t q : ch[i]) {
            if (owner[(size_t)q] >= 0) return false;
            owner[(size_t)q] = (int32_t)i;
        }
    }
    for (size_t i = 0; i < ch.size(); ++i) {  // connectivity by BFS inside the chain
        std::vector<int32_t> st{ch[i][0]};
        std::vector<uint8_t> seen((size_t)N, 0);
        seen[(size_t)ch[i][0]] = 1;
        size_t cnt = 1;
        while (!st.empty()) {
            const int32_t q = st.back();
            st.pop_back();
            for (int32_t r : padj[(size_t)q])
                if (!seen[(size_t)r] && owner[(size_t)r] == (int32_t)i) {
                    seen[(size_t)r] = 1;
                    ++cnt;
                    st.push_back(r);
                }
        }
        if (cnt != ch[i].size()) return false;
    }
    for (size_t k = 0; k < b->urow.size(); ++k) {
        const int32_t i = b->urow[k], j = b->ucol[k];
        bool hit = false;
        for (int32_t q : ch[(size_t)i]) {
            for (int32_t r : padj[(size_t)q])
                if (owner[(size_t)r] == j) {
                    hit = true;
                    break;
                }
            if (hit) break;
        }
        if (!hit) return false;
    }
    return true;
}

}  // namespace

namespace qisingi {

void graph_index(const qising_hardware_graph_t *g, std::vector<std::pair<int32_t, int32_t>> &edges, uint64_t &hw) {
    edges = active_edges(g);
    hw = hw_hash_of(g, edges);
}

int32_t embedding_lookup(qising_context_t *ctx, const qising_bqm_t *b, const qising_hardware_graph_t *graph,
                         const qising_embedding **out) {
    *out = nullptr;
    if (!graph) {
        if (!ctx->has_graph)
            return fail(ctx, QISING_E_ARG, "qising: no hardware graph given and none registered with the QPU callback");
        graph = &ctx->graph;
    } else {
        const int32_t st = qisingi::check_hardware_graph(ctx, graph);
        if (st != QISING_OK) return st;
    }
    std::vector<std::pair<int32_t, int32_t>> own_edges;
    uint64_t hw = ctx->graph_hw;
    if (graph != &ctx->graph) qisingi::graph_index(graph, own_edges, hw);  // caller graph: indexed per call
    const auto &edges = graph == &ctx->graph ? ctx->graph_aedges : own_edges;
    const auto key = std::make_pair(b->topo_hash, hw);
    const auto it = ctx->emb_index.find(key);
    if (it != ctx->emb_index.end()) {
        const qising_embedding *e = it->second;
        if (e->n_logical == b->n && e->n_couplers == (int64_t)b->urow.size() && e->n_phys == graph->num_qubits) {
            ++ctx->emb_hits;
            *out = e;
            return QISING_OK;
        }
    }
    const int32_t n = b->n, N = graph->num_qubits;
    std::vector<std::vector<int32_t>> ladj((size_t)n), padj((size_t)N);
    for (size_t k = 0; k < b->urow.size(); ++k) {
        ladj[(size_t)b->urow[k]].push_back(b->ucol[k]);
        ladj[(size_t)b->ucol[k]].push_back(b->urow[k]);
    }
    for (const auto &p : edges) {
        padj[(size_t)p.first].push_back(p.second);
        padj[(size_t)p.second].push_back(p.first);
    }
    std::vector<int32_t> qubits;
    for (int32_t q = 0; q < N; ++q)
        if (active(graph, q)) qubits.push_back(q);
    if ((int64_t)qubits.size() < (int64_t)n)
        return fail(ctx, QISING_E_EMBED, "qising: fewer active qubits than logical variables");
    std::vector<std::vector<int32_t>> chains;
    if (n > 0) {
        Cmr cmr(n, N, ladj, padj, qubits, mix64(b->topo_hash ^ mix64(hw ^ TAG_EMBED)));
        if (!cmr.run(chains) || !valid_embedding(b, chains, padj, N))
            return fail(ctx, QISING_E_EMBED, "qising: no minor embedding found (Cai-Macready-Roy, 4 tries)");
    }
    auto e = std::unique_ptr<qising_embedding>(new qising_embedding);
    e->topo_hash = b->topo_hash;
    e->hw_hash = hw;
    e->n_logical = n;
    e->n_phys = N;
    e->n_couplers = (int64_t)b->urow.size();
    e->cptr.assign((size_t)n + 1, 0);
    for (int32_t i = 0; i < n; ++i) {
        e->cptr[(size_t)i + 1] = e->cptr[(size_t)i] + (int64_t)chains[(size_t)i].size();
        e->cq.insert(e->cq.end(), chains[(size_t)i].begin(), chains[(size_t)i].end());
        e->max_chain = std::max(e->max_chain, (int32_t)chains[(size_t)i].size());
    }
    e->qubits_used = (int32_t)e->cq.size();
    ++ctx->emb_calls;
    qising_embedding *raw = e.get();
    ctx->emb_store.push_back(std::move(e));
    ctx->emb_index[key] = raw;  // a replaced entry stays alive in emb_store
    *out = raw;
    return QISING_OK;
}

int32_t ext_sample(qising_context_t *ctx, const qising_bqm_t *b, const qising_sample_options_t &o, int8_t *spins,
                   uint32_t *flags, double *cbf) {
    *flags = 0;
    *cbf = 0.0;
    if (!ctx->qpu_fn || !ctx->has_graph)
        return fail(ctx, QISING_E_UNSUPPORTED, "qising: EXT_PHYSICAL_QPU needs a registered physical QPU callback");
    const int32_t n = b->n;
    const size_t R = (size_t)o.num_reads;
    if (n == 0) {
        *flags = QISING_FLAG_EMBEDDED;
        return QISING_OK;
    }
    const qising_embedding *emb = nullptr;
    int32_t st = embedding_lookup(ctx, b, nullptr, &emb);
    if (st != QISING_OK) return st;
    const qising_hardware_graph_t &g = ctx->graph;
    const int32_t N = g.num_qubits;
    std::vector<int32_t> owner((size_t)N, -1);
    for (int32_t i = 0; i < n; ++i)
        for (int64_t k = emb->cptr[(size_t)i]; k < emb->cptr[(size_t)i + 1]; ++k) owner[(size_t)emb->cq[(size_t)k]] = i;
    // physical couplers: intra-chain and inter-chain hardware edges
    const auto &edges = ctx->graph_aedges;  // indexed at registration
    std::map<std::pair<int32_t, int32_t>, int32_t> npair;  // logical (i < j) -> # physical couplers
    for (const auto &p : edges) {
        int32_t i = owner[(size_t)p.first], j = owner[(size_t)p.second];
        if (i < 0 || j < 0 || i == j) continue;
        if (i > j) std::swap(i, j);
        ++npair[{i, j}];
    }
    // auto_scale = 1: work in units where max |h|, |J| is in [0.5, 1) (an exact
    // power of two, Carbon r024d RA-2), so the chain-strength norm, its floor
    // and the autoscale factor never over- or underflow; the final s maps back.
    // auto_scale = 0: caller units (they must already fit the ranges).
    int sh = 0;
    if (o.auto_scale && b->max_abs > 0.0 && std::isfinite(b->max_abs)) (void)std::frexp(b->max_abs, &sh);
    auto nz = [&](double x) { return std::ldexp(x, -sh); };
    std::map<std::pair<int32_t, int32_t>, double> jlog;
    std::vector<double> vmax((size_t)n, 0.0), ssq((size_t)n, 0.0);
    for (size_t k = 0; k < b->urow.size(); ++k) {
        const int32_t i = b->urow[k], j = b->ucol[k];
        const double v = nz(b->uval[k]);
        jlog[{i, j}] = v;
        vmax[(size_t)i] = std::max(vmax[(size_t)i], std::fabs(v));
        vmax[(size_t)j] = std::max(vmax[(size_t)j], std::fabs(v));
    }
    for (size_t k = 0; k < b->urow.size(); ++k) {  // scaled 2-norm: vmax sqrt(sum (v / vmax)^2)
        const int32_t i = b->urow[k], j = b->ucol[k];
        const double v = nz(b->uval[k]);
        if (vmax[(size_t)i] > 0.0) ssq[(size_t)i] += (v / vmax[(size_t)i]) * (v / vmax[(size_t)i]);
        if (vmax[(size_t)j] > 0.0) ssq[(size_t)j] += (v / vmax[(size_t)j]) * (v / vmax[(size_t)j]);
    }
    // floor for a chain with no field and no coupler: 1 in the normalized units;
    // in caller units 1, or the largest ferromagnetic coupler the range allows
    const double cfloor = o.auto_scale ? 1.0 : std::min(1.0, -g.j_range[0]);
    std::vector<double> jc((size_t)n);
    for (int32_t i = 0; i < n; ++i) {
        const int64_t len = emb->cptr[(size_t)i + 1] - emb->cptr[(size_t)i];
        const double norm = vmax[(size_t)i] * std::sqrt(ssq[(size_t)i]);
        double c = std::max(o.chain_kappa * norm, 0.5 * std::fabs(nz(b->h[(size_t)i])));
        if (!(c > 0.0) && len >= 2) c = cfloor;
        if (!is_finite(c)) return fail(ctx, QISING_E_NUMERIC, "qising: chain strength overflowed");
        jc[(size_t)i] = c;
    }
    std::vector<double> hp((size_t)N, 0.0), jp;
    std::vector<int32_t> uv;
    for (int32_t i = 0; i < n; ++i) {
        const int64_t a = emb->cptr[(size_t)i], z = emb->cptr[(size_t)i + 1];
        for (int64_t k = a; k < z; ++k) hp[(size_t)emb->cq[(size_t)k]] = nz(b->h[(size_t)i]) / (double)(z - a);
    }
    for (const auto &p : edges) {
        int32_t i = owner[(size_t)p.first], j = owner[(size_t)p.second];
        if (i < 0 || j < 0) continue;
        double v;
        if (i == j) {
            v = -jc[(size_t)i];
        } else {
            if (i > j) std::swap(i, j);
            const auto f = jlog.find({i, j});
            if (f == jlog.end() || f->second == 0.0) continue;
            v = f->second / (double)npair[{i, j}];
        }
        uv.push_back(p.first);
        uv.push_back(p.second);
        jp.push_back(v);
    }
    // autoscale into the (asymmetric) ranges: the largest s with every s c in range,
    // carried as an exact pair s = sm 2^se (sm in [0.5, 1)) so a range as wide as
    // 1e308 cannot overflow it to +Inf (Carbon r024d RA1-2)
    bool have_s = false;
    double sm = 0.0;
    int se = 0;
    auto lim = [&](double c, const double *rg) {
        if (c == 0.0) return;
        const double r = c > 0.0 ? rg[1] : rg[0];  // same sign as c, nonzero by validation
        int er = 0, ec = 0;
        const double mr = std::frexp(std::fabs(r), &er), mc = std::frexp(std::fabs(c), &ec);
        int eq = 0;
        const double mq = std::frexp(mr / mc, &eq);
        const int e = er - ec + eq;
        if (!have_s || e < se || (e == se && mq < sm)) sm = mq, se = e, have_s = true;
    };
    for (double c : hp) lim(c, g.h_range);
    for (double c : jp) lim(c, g.j_range);
    // s c can round one ULP past the range edge: clamp nonzero entries into it
    auto put = [&](double &c, const double *rg) {
        if (c == 0.0) return;
        c = std::min(std::max(std::ldexp(c * sm, se), rg[0]), rg[1]);
    };
    if (o.auto_scale) {
        if (have_s) {
            for (double &c : hp) put(c, g.h_range);
            for (double &c : jp) put(c, g.j_range);
            // flagged when the overall caller -> physical factor 2^-sh s is not exactly 1
            if (!(sm == 0.5 && se - sh == 1)) *flags |= QISING_FLAG_AUTOSCALED;
        }
    } else if (have_s && se < 1) {  // s < 1 (sh = 0 here): out of range
        return fail(ctx, QISING_E_ARG, "qising: physical coefficients exceed h_range / j_range (set auto_scale = 1)");
    }
    for (double c : hp)
        if (!is_finite(c)) return fail(ctx, QISING_E_NUMERIC, "qising: physical bias not finite");
    for (double c : jp)
        if (!is_finite(c)) return fail(ctx, QISING_E_NUMERIC, "qising: physical coupler not finite");
    size_t cells = 0;
    if (!mul_ok(R, (size_t)N, &cells)) return fail(ctx, QISING_E_MEMORY, "qising: num_reads * num_qubits overflows");
    std::vector<int8_t> phys(cells, 0);
    // the callback: caller thread, no OpenMP region, no lock held
    st = ctx->qpu_fn(ctx->qpu_user, N, hp.data(), (int32_t)jp.size(), uv.empty() ? nullptr : uv.data(),
                     jp.empty() ? nullptr : jp.data(), &ctx->sched, o.num_reads, o.seed, phys.data());
    if (st != QISING_OK) {
        set_err(ctx, "qising: physical QPU callback returned %d", (int)st);
        return st < 0 ? st : QISING_E_BACKEND;
    }
    for (int32_t q : emb->cq)
        for (size_t r = 0; r < R; ++r) {
            const int8_t x = phys[r * (size_t)N + (size_t)q];
            if (x != 1 && x != -1) return fail(ctx, QISING_E_BACKEND, "qising: physical QPU returned a spin other than +-1");
        }
    // unembed
    uint64_t broken = 0;
    std::vector<uint8_t> tie((size_t)n);
    // per-spin exponent window of the tie-break field: shift spin i's terms only
    // when its own largest term exceeds 2^960 (Carbon r024d RA1-NB1)
    std::vector<int> tsh((size_t)n, 0);
    for (int32_t i = 0; i < n; ++i) {
        double mx = std::fabs(b->h[(size_t)i]);
        for (int64_t e = b->rp[(size_t)i]; e < b->rp[(size_t)i + 1]; ++e) mx = std::max(mx, std::fabs(b->cv[(size_t)e]));
        int ex = 0;
        if (mx > 0.0 && std::isfinite(mx)) (void)std::frexp(mx, &ex);
        tsh[(size_t)i] = ex > 960 ? ex - 960 : 0;
    }
    for (size_t r = 0; r < R; ++r) {
        const int8_t *ph = phys.data() + r * (size_t)N;
        int8_t *ls = spins + r * (size_t)n;
        for (int32_t i = 0; i < n; ++i) {
            int64_t plus = 0, minus = 0;
            for (int64_t k = emb->cptr[(size_t)i]; k < emb->cptr[(size_t)i + 1]; ++k)
                (ph[emb->cq[(size_t)k]] > 0 ? plus : minus) += 1;
            if (plus && minus) ++broken;
            tie[(size_t)i] = plus == minus;
            ls[i] = plus > minus ? 1 : (minus > plus ? -1 : 0);
        }
        for (int32_t i = 0; i < n; ++i) {  // ascending: decided spins only
            if (!tie[(size_t)i]) continue;
            // local field in the exponent window of the samplers (max |coef| <= 2^960)
            // so 1e308-scale terms cancel instead of overflowing (Carbon r024d RA-2)
            KSum f;
            const int ti = tsh[(size_t)i];
            f.add(std::ldexp(b->h[(size_t)i], -ti));
            for (int64_t e = b->rp[(size_t)i]; e < b->rp[(size_t)i + 1]; ++e)
                f.add(std::ldexp(b->cv[(size_t)e], -ti) * ls[b->ci[(size_t)e]]);
            const double fv = f.value();
            if (fv > 0.0) ls[i] = -1;
            else if (fv < 0.0) ls[i] = 1;
            else ls[i] = (mix64(o.seed ^ mix64(((uint64_t)r << 32) ^ (uint64_t)(uint32_t)i ^ TAG_TIE)) & 1u) ? 1 : -1;
        }
    }
    *cbf = (double)broken / ((double)R * (double)n);
    *flags |= QISING_FLAG_EMBEDDED;
    return QISING_OK;
}

}  // namespace qisingi

extern "C" {

QISING_EXPORT int32_t qising_embedding_find_or_cache(qising_context_t *ctx, const qising_bqm_t *bqm,
                                                     const qising_hardware_graph_t *graph,
                                                     const qising_embedding_t **out) {
    if (!ctx) return QISING_E_ARG;
    if (!out) return fail(ctx, QISING_E_ARG, "qising: out is NULL");
    *out = nullptr;
    if (!bqm) return fail(ctx, QISING_E_ARG, "qising: bqm is NULL");
    QISING_TRY
    return embedding_lookup(ctx, bqm, graph, out);
    QISING_CATCH(ctx)
}

QISING_EXPORT int32_t qising_embedding_stats(const qising_context_t *ctx, uint64_t *embed_calls, uint64_t *cache_hits) {
    if (!ctx) return QISING_E_ARG;
    if (embed_calls) *embed_calls = ctx->emb_calls;
    if (cache_hits) *cache_hits = ctx->emb_hits;
    return QISING_OK;
}

QISING_EXPORT int32_t qising_embedding_get_info(const qising_embedding_t *e, int32_t *num_logical,
                                                int32_t *num_qubits_used, int32_t *max_chain_length) {
    if (!e) return QISING_E_ARG;
    if (num_logical) *num_logical = e->n_logical;
    if (num_qubits_used) *num_qubits_used = e->qubits_used;
    if (max_chain_length) *max_chain_length = e->max_chain;
    return QISING_OK;
}

QISING_EXPORT int32_t qising_embedding_get_chain(const qising_embedding_t *e, int32_t var, int32_t *chain_length,
                                                 const int32_t **qubits) {
    if (!e || var < 0 || var >= e->n_logical) return QISING_E_ARG;
    const int64_t a = e->cptr[(size_t)var], z = e->cptr[(size_t)var + 1];
    if (chain_length) *chain_length = (int32_t)(z - a);
    if (qubits) *qubits = e->cq.data() + a;
    return QISING_OK;
}

}  // extern "C"
