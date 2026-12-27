// Internal C++17 definitions shared by the qising translation units.
// Not installed, not part of the ABI.
#ifndef QISING_INTERNAL_HPP
#define QISING_INTERNAL_HPP

#include "qising/core.h"
#include "qising_gpu_iface.h"

#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
#include <memory>
#include <new>
#include <utility>
#include <vector>

#if defined(__GNUC__) || defined(__clang__)
#define QISING_EXPORT __attribute__((visibility("default")))
#else
#define QISING_EXPORT
#endif

// The LP64 layouts are part of the ABI (py/qising checks them with ctypes).
#if UINTPTR_MAX == 0xffffffffffffffffULL
static_assert(sizeof(qising_sample_options_t) == 152, "sample options LP64 layout");
static_assert(sizeof(qising_hw_schedule_t) == 56, "hw schedule LP64 layout");
static_assert(sizeof(qising_hardware_graph_t) == 80, "hardware graph LP64 layout");
static_assert(sizeof(qising_gpu_info_t) == 304, "gpu info LP64 layout");
static_assert(sizeof(qising_sampleset_t) == 80, "sampleset LP64 layout");
#endif

// Minor embedding (r024d): chain of logical variable i = cq[cptr[i] .. cptr[i+1]),
// ascending physical indices. Owned by the context cache; never freed before
// the context, so a returned pointer stays valid for the context's lifetime.
struct qising_embedding {
    uint64_t topo_hash = 0, hw_hash = 0;
    int32_t  n_logical = 0, n_phys = 0;
    int64_t  n_couplers = 0;   // logical couplers (checked on a cache hit)
    int32_t  max_chain = 0, qubits_used = 0;
    std::vector<int64_t> cptr;
    std::vector<int32_t> cq;
};

struct qising_context {
    char     err[512];
    // embedding cache keyed on (topology_hash, hardware_id_hash) only
    std::map<std::pair<uint64_t, uint64_t>, qising_embedding *> emb_index;
    std::vector<std::unique_ptr<qising_embedding>> emb_store;
    uint64_t emb_calls = 0, emb_hits = 0;
    uint64_t vram_limit = 0;
    qising_physical_qpu_fn qpu_fn = nullptr;
    void    *qpu_user = nullptr;
    int      has_graph = 0;
    qising_hardware_graph_t graph{};
    std::vector<int32_t> graph_edges;
    std::vector<uint8_t> graph_active;
    // registered graph, indexed once at registration (Carbon r024d RA-6): sorted
    // deduplicated active edges and the hardware hash of the embedding cache key
    std::vector<std::pair<int32_t, int32_t>> graph_aedges;
    uint64_t graph_hw = 0;
    qising_hw_schedule_t sched{};
    std::vector<double> sched_t, sched_s;
    qising_context() { err[0] = '\0'; }
};

// Canonical spin-domain model: upper COO (row < col, lexicographically sorted,
// duplicates merged) plus the symmetric CSR built from it.
struct qising_bqm {
    int32_t n = 0;
    int32_t vartype = QISING_VARTYPE_SPIN;  // domain the caller created it in
    double  offset = 0.0;
    std::vector<double>  h;
    std::vector<int32_t> urow, ucol;
    std::vector<double>  uval;
    std::vector<int64_t> rp;    // n + 1
    std::vector<int32_t> ci;    // 2 * ncoup
    std::vector<double>  cv;    // 2 * ncoup
    uint64_t topo_hash = 0;
    double   max_abs = 0.0;     // max(|h|, |J|)
};

struct qising_hubo {
    int32_t n = 0;
    int32_t vartype = QISING_VARTYPE_SPIN;
    double  offset = 0.0;
    std::vector<int64_t> tp;     // n_terms + 1
    std::vector<int32_t> tv;     // sorted, unique per term, degree >= 1
    std::vector<double>  coef;
    std::vector<int64_t> inc_ptr;   // n + 1: terms containing each var
    std::vector<int64_t> inc_term;
    int32_t max_degree = 0;
    double  max_abs = 0.0;
};

namespace qisingi {

constexpr int32_t kMaxVars = (INT32_MAX - 2) / 2;

inline void set_err(qising_context_t *ctx, const char *fmt, ...)
#if defined(__GNUC__) || defined(__clang__)
    __attribute__((format(printf, 2, 3)))
#endif
    ;
inline void set_err(qising_context_t *ctx, const char *fmt, ...) {
    if (!ctx) return;
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(ctx->err, sizeof ctx->err, fmt, ap);
    va_end(ap);
}

inline int32_t fail(qising_context_t *ctx, int32_t code, const char *msg) {
    set_err(ctx, "%s", msg);
    return code;
}

// a * b without size_t overflow.
inline bool mul_ok(size_t a, size_t b, size_t *out) {
    if (a != 0 && b > SIZE_MAX / a) return false;
    *out = a * b;
    return true;
}

// ---- SplitMix64 keyed RNG -------------------------------------------------
inline uint64_t mix64(uint64_t z) {
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

struct Rng {
    uint64_t state;
    // Stream keyed on (seed, stream id, purpose tag): independent of threads.
    Rng(uint64_t seed, uint64_t stream, uint64_t tag) {
        state = mix64(seed ^ mix64(stream + 0x9e3779b97f4a7c15ULL) ^ mix64(tag * 0xd1b54a32d192ed03ULL + 1));
    }
    uint64_t next() {
        uint64_t z = (state += 0x9e3779b97f4a7c15ULL);
        return mix64(z);
    }
    double uniform() { return (double)(next() >> 11) * 0x1.0p-53; }  // [0, 1)
    int8_t spin() { return (next() >> 63) ? (int8_t)1 : (int8_t)-1; }
    uint64_t below(uint64_t m) { return m ? next() % m : 0; }
};

// Neumaier compensated sum: keeps E_0 and energies accurate to ~1 ulp. An
// overflow (or a non-finite term) is sticky: value() then returns the +-Inf /
// NaN instead of the NaN that (Inf - Inf) in the compensation would produce.
struct KSum {
    double s = 0.0, c = 0.0;
    void add(double x) {
        double t = s + x;
        if (!std::isfinite(t)) {
            s = t;
            c = 0.0;
            return;
        }
        if (std::fabs(s) >= std::fabs(x)) c += (s - t) + x;
        else c += (x - t) + s;
        s = t;
    }
    double value() const { return std::isfinite(s) ? s + c : s; }
};

inline bool is_finite(double x) { return std::isfinite(x) != 0; }

// Validates struct_size in {0, sizeof(T)}.
template <class T>
inline bool size_ok(const T *p) {
    return p->struct_size == 0 || p->struct_size == sizeof(T);
}

// Build a model from already merged canonical data (used by presolve,
// quadratization and the solvers). Takes ownership of the vectors.
int32_t bqm_from_canonical(qising_context_t *ctx, int32_t n, int32_t vartype,
                           std::vector<double> &&h, std::vector<int32_t> &&urow,
                           std::vector<int32_t> &&ucol, std::vector<double> &&uval,
                           double offset, qising_bqm_t **out);

// r024d: cached embedding for (bqm topology, graph or the registered graph)
int32_t check_hardware_graph(qising_context_t *ctx, const qising_hardware_graph_t *graph);
void graph_index(const qising_hardware_graph_t *g, std::vector<std::pair<int32_t, int32_t>> &edges, uint64_t &hw);
int32_t check_sample_options(qising_context_t *ctx, const qising_sample_options_t *opts);
int32_t embedding_lookup(qising_context_t *ctx, const qising_bqm_t *bqm, const qising_hardware_graph_t *graph,
                         const qising_embedding **out);
// r024d: embed -> chain strengths -> autoscale -> registered callback ->
// majority / energy-tie unembed. spins: num_reads * n (+-1), unpolished.
int32_t ext_sample(qising_context_t *ctx, const qising_bqm_t *bqm, const qising_sample_options_t &o, int8_t *spins,
                   uint32_t *flags, double *chain_break_fraction);

// Exact energy of a spin configuration (+-1) on the canonical model.
double bqm_energy_spins(const qising_bqm_t *b, const int8_t *s);
double hubo_energy_spins(const qising_hubo_t *hb, const int8_t *s);

// QPBO roof duality on the canonical model: fixed[i] in {-1, 0, +1}.
int32_t qpbo_fix(qising_context_t *ctx, const qising_bqm_t *b, int8_t *fixed,
                 int32_t *n_fixed);
// Fold fixed spins into a reduced model over the free ones.
int32_t qpbo_reduce(qising_context_t *ctx, const qising_bqm_t *b, const int8_t *fixed,
                    qising_bqm_t **reduced, int32_t *free_index);

// Rosenberg quadratization with a binary-domain result.
int32_t hubo_rosenberg(qising_context_t *ctx, const qising_hubo_t *hb, double safety,
                       qising_bqm_t **out, int32_t *n_aux);

}  // namespace qisingi

#define QISING_TRY try {
#define QISING_CATCH(ctx)                                                       \
    }                                                                           \
    catch (const std::bad_alloc &) {                                            \
        return qisingi::fail((ctx), QISING_E_MEMORY, "qising: out of memory");  \
    }                                                                           \
    catch (...) {                                                               \
        return qisingi::fail((ctx), QISING_E_BACKEND, "qising: internal error"); \
    }

#endif  // QISING_INTERNAL_HPP
