// Large neighbourhood search over a spin model: greedy local incumbent, then
// rounds of (grow a frustrated / high gain neighbourhood, fold the complement
// into h~ and E~_0 via the presolve reduction, solve the sub-model with the qising samplers, splice back
// when the exact full energy does not rise), and one final 1-flip polish.
#include "solvers_internal.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <memory>
#include <numeric>
#include <queue>

using namespace qisingi;

namespace {

constexpr uint64_t TAG_LNS = 0x4c4e535345415243ULL;

// Local fields F_i = h_i + sum_l J_il s_l, compensated (multi-scale J).
void fields(const qising_bqm_t *b, const int8_t *s, double *F) {
    for (int32_t i = 0; i < b->n; ++i) {
        KSum f;
        f.add(b->h[(size_t)i]);
        for (int64_t k = b->rp[(size_t)i]; k < b->rp[(size_t)i + 1]; ++k) f.add(b->cv[(size_t)k] * s[b->ci[(size_t)k]]);
        F[i] = f.value();
    }
}

// 1-flip first-improvement descent: flip any spin with s_i F_i > 0 until none
// is left. The incremental field updates can drift on multi-scale J, so every
// sweep that ends without a move is re-verified on exactly recomputed fields.
void descend(const qising_bqm_t *b, int8_t *s, double *F) {
    for (int pass = 0; pass < 64; ++pass) {
        bool moved = true;
        while (moved) {
            moved = false;
            for (int32_t i = 0; i < b->n; ++i) {
                if (s[i] * F[i] > 0.0) {  // dE = -2 s_i F_i < 0
                    const double ds = -2.0 * s[i];
                    s[i] = (int8_t)-s[i];
                    for (int64_t k = b->rp[(size_t)i]; k < b->rp[(size_t)i + 1]; ++k) F[b->ci[(size_t)k]] += b->cv[(size_t)k] * ds;
                    moved = true;
                }
            }
        }
        fields(b, s, F);  // exact re-verification
        bool stable = true;
        for (int32_t i = 0; i < b->n && stable; ++i) stable = !(s[i] * F[i] > 0.0);
        if (stable) return;
    }
}

// Offset-free energy of a spin model (the sub-models share the folded offset,
// so comparing these is exact where offset + E would round, e.g. at 1e18).
double energy_free(const qising_bqm_t *b, const int8_t *s) {
    KSum e;
    for (int32_t i = 0; i < b->n; ++i) e.add(b->h[(size_t)i] * (double)s[i]);
    for (size_t k = 0; k < b->uval.size(); ++k) e.add(b->uval[k] * (double)(s[b->urow[k]] * s[b->ucol[k]]));
    return e.value();
}

struct Cand {
    double cost;
    uint64_t key;
    int32_t v;
    bool operator<(const Cand &o) const {  // min-heap on (cost, key)
        return cost > o.cost || (cost == o.cost && key > o.key);
    }
};

}  // namespace

extern "C" QISING_EXPORT int32_t qising_solve_bqm_lns(qising_context_t *ctx, const qising_bqm_t *bqm,
                                                      int32_t subproblem_size, int32_t max_lns_iters,
                                                      const qising_sample_options_t *sub_opts,
                                                      qising_sampleset_t **best_out) {
    if (!ctx) return QISING_E_ARG;
    if (!best_out) return fail(ctx, QISING_E_ARG, "qising: best_out is NULL");
    *best_out = nullptr;
    if (!bqm) return fail(ctx, QISING_E_ARG, "qising: bqm is NULL");
    if (subproblem_size < 1) return fail(ctx, QISING_E_ARG, "qising: subproblem_size < 1");
    if (max_lns_iters < 0) return fail(ctx, QISING_E_ARG, "qising: max_lns_iters < 0");
    QISING_TRY
    const auto t0 = std::chrono::steady_clock::now();
    qising_sample_options_t o;
    if (sub_opts) {
        o = *sub_opts;
        if (!size_ok(&o)) return fail(ctx, QISING_E_ARG, "qising: sample options struct_size mismatch");
    } else {
        qising_sample_options_init(&o);
    }
    {   // validated up front, also when no LNS round runs (Carbon r024d RA-5c)
        const int32_t vst = qisingi::check_sample_options(ctx, &o);
        if (vst != QISING_OK) return vst;
    }
    const int32_t n = bqm->n;
    const int32_t k = std::min(subproblem_size, std::max(n, 1));
    std::vector<int8_t> s((size_t)n), cand((size_t)n);
    std::vector<double> F((size_t)n), cost((size_t)n);
    Rng rng(o.seed, 0, TAG_LNS);
    for (int32_t i = 0; i < n; ++i) s[(size_t)i] = rng.spin();
    fields(bqm, s.data(), F.data());
    descend(bqm, s.data(), F.data());  // local incumbent
    double ebest = 0.0;
    uint32_t flags = 0;
    std::vector<int8_t> sub_old, sub_new;
    int32_t accepted = 0;
    std::vector<int32_t> loc((size_t)n, -1), sel, order((size_t)n);
    std::vector<uint8_t> in((size_t)n, 0);
    std::vector<int8_t> fixedv((size_t)n);
    for (int32_t it = 0; it < max_lns_iters && n > 0; ++it) {
        for (int32_t i = 0; i < n; ++i) cost[(size_t)i] = -2.0 * s[(size_t)i] * F[(size_t)i];  // flip cost
        // seed: one of the ceil(n/8) cheapest flips, or (1 in 4) a uniform spin
        int32_t seed_v;
        if (rng.below(4) == 0) {
            seed_v = (int32_t)rng.below((uint64_t)n);
        } else {
            std::iota(order.begin(), order.end(), 0);
            const int32_t top = std::max<int32_t>(1, (n + 7) / 8);
            std::partial_sort(order.begin(), order.begin() + top, order.end(), [&](int32_t a, int32_t b) {
                return cost[(size_t)a] < cost[(size_t)b] || (cost[(size_t)a] == cost[(size_t)b] && a < b);
            });
            seed_v = order[(size_t)rng.below((uint64_t)top)];
        }
        // best-first growth along couplers, cheapest flip first
        sel.clear();
        std::priority_queue<Cand> pq;
        pq.push({cost[(size_t)seed_v], rng.next(), seed_v});
        while ((int32_t)sel.size() < k) {
            if (pq.empty()) {  // component exhausted: restart from a uniform free spin
                int32_t v = (int32_t)rng.below((uint64_t)n);
                while (in[(size_t)v]) v = (v + 1) % n;
                pq.push({cost[(size_t)v], rng.next(), v});
            }
            const Cand c = pq.top();
            pq.pop();
            if (in[(size_t)c.v]) continue;
            in[(size_t)c.v] = 1;
            sel.push_back(c.v);
            for (int64_t e = bqm->rp[(size_t)c.v]; e < bqm->rp[(size_t)c.v + 1]; ++e) {
                const int32_t w = bqm->ci[(size_t)e];
                if (!in[(size_t)w]) pq.push({cost[(size_t)w], rng.next(), w});
            }
        }
        // fold the complement into h~ and E~_0 with the exact (gated) presolve
        // reduction: complement spins fixed at their incumbent values
        for (int32_t i = 0; i < n; ++i) fixedv[(size_t)i] = in[(size_t)i] ? (int8_t)0 : s[(size_t)i];
        for (int32_t v : sel) in[(size_t)v] = 0;
        qising_bqm_t *sub_raw = nullptr;
        int32_t st = qpbo_reduce(ctx, bqm, fixedv.data(), &sub_raw, loc.data());
        if (st != QISING_OK) return st;
        std::unique_ptr<qising_bqm_t, void (*)(qising_bqm_t *)> sub(sub_raw, qising_bqm_destroy);
        // offset-free sub-model: the folded offset + E_comp (e.g. 1e18) would
        // absorb every read's energy and tie the best-read selection (R5)
        st = qising_bqm_update_linear_and_offset(sub.get(), nullptr, 0.0);
        if (st != QISING_OK) return st;
        qising_sample_options_t so = o;
        so.seed = mix64(o.seed ^ mix64((uint64_t)it + TAG_LNS));
        // r024d: on a physical QPU every k-spin sub-model is padded with zero
        // couplers to the complete graph K_k, so all rounds share one topology
        // and one cached embedding (zeros change no energy)
        if (o.backend == QISING_BACKEND_EXT_PHYSICAL_QPU && sub->n > 1) {
            const int32_t m = sub->n;
            std::vector<int32_t> pr, pc;
            std::vector<double> pv;
            size_t q = 0;
            for (int32_t i = 0; i < m; ++i)
                for (int32_t j = i + 1; j < m; ++j) {
                    pr.push_back(i);
                    pc.push_back(j);
                    const bool have = q < sub->urow.size() && sub->urow[q] == i && sub->ucol[q] == j;
                    pv.push_back(have ? sub->uval[q++] : 0.0);
                }
            qising_bqm_t *pad_raw = nullptr;
            st = bqm_from_canonical(ctx, m, sub->vartype, std::vector<double>(sub->h), std::move(pr), std::move(pc),
                                    std::move(pv), sub->offset, &pad_raw);
            if (st != QISING_OK) return st;
            sub.reset(pad_raw);
        }
        qising_sampleset_t *set_raw = nullptr;
        st = qising_sample_bqm(ctx, sub.get(), &so, &set_raw);
        if (st != QISING_OK) return st;
        std::unique_ptr<qising_sampleset_t, void (*)(qising_sampleset_t *)> set(set_raw, qising_sampleset_free);
        flags |= set->flags;
        int32_t bj = 0;
        for (int32_t j = 1; j < set->num_reads; ++j)
            if (set->energies[j] < set->energies[bj]) bj = j;
        cand = s;
        const int8_t *ss = set->samples + (size_t)bj * (size_t)k;
        const bool bits = set->vartype == QISING_VARTYPE_BINARY;  // sub-model keeps the model's vartype
        sub_old.assign((size_t)sub->n, 0);
        sub_new.assign((size_t)sub->n, 0);
        for (int32_t i = 0; i < n; ++i)
            if (loc[(size_t)i] >= 0) {
                const int8_t x = ss[loc[(size_t)i]];
                cand[(size_t)i] = bits ? (int8_t)(2 * x - 1) : x;
                sub_old[(size_t)loc[(size_t)i]] = s[(size_t)i];
                sub_new[(size_t)loc[(size_t)i]] = cand[(size_t)i];
            }
        // splice iff the full energy does not rise: with the complement fixed this
        // is exactly the offset-free sub-model energy change
        if (energy_free(sub.get(), sub_new.data()) <= energy_free(sub.get(), sub_old.data())) {
            s.swap(cand);
            ++accepted;
            fields(bqm, s.data(), F.data());
        }
    }
    if (o.mode == QISING_MODE_OPTIMIZE && o.greedy_polish && n > 0) descend(bqm, s.data(), F.data());
    ebest = n > 0 ? bqm_energy_spins(bqm, s.data()) : bqm->offset;
    if (!is_finite(ebest)) return fail(ctx, QISING_E_NUMERIC, "qising: LNS energy overflows FP64");
    qising_sampleset_t *S = (qising_sampleset_t *)std::calloc(1, sizeof *S);
    if (!S) return fail(ctx, QISING_E_MEMORY, "qising: out of memory");
    std::unique_ptr<qising_sampleset_t, void (*)(qising_sampleset_t *)> out(S, qising_sampleset_free);
    S->num_reads = 1;
    S->num_vars = n;
    S->samples = n ? (int8_t *)std::malloc((size_t)n) : nullptr;
    S->energies = (double *)std::calloc(1, sizeof(double));
    if ((n && !S->samples) || !S->energies) return fail(ctx, QISING_E_MEMORY, "qising: out of memory");
    for (int32_t i = 0; i < n; ++i)
        S->samples[i] = bqm->vartype == QISING_VARTYPE_BINARY ? (int8_t)((s[(size_t)i] + 1) / 2) : s[(size_t)i];
    S->vartype = bqm->vartype;
    S->backend = o.backend;
    S->mode = o.mode;
    S->flags = flags;
    S->energies[0] = ebest;
    S->min_energy = ebest;
    S->mean_accept_rate = max_lns_iters > 0 ? (double)accepted / (double)max_lns_iters : 0.0;
    S->wall_time_sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    *best_out = out.release();
    return QISING_OK;
    QISING_CATCH(ctx)
}
