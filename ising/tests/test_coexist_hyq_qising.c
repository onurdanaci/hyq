/* r024c gate 5: libhyq.so (GpuNoiselessSim) and libqising.so (CUDA_DSB) live in
 * one process and run concurrently on the same GPU.
 *
 * Zero compile-time coupling: neither hyq nor qising headers are included.
 * Both libraries are dlopen'ed (RTLD_LOCAL) and driven through hand-mirrored
 * ABI structs, whose layout is cross-checked at run time (qising writes
 * struct_size; hyq reports its ABI number).
 *
 *   usage: test_coexist_hyq_qising /path/libhyq.so /path/libqising.so      */
#include <dlfcn.h>
#include <math.h>
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* ---- hyq ABI 3 mirror (include/hyq/core.h) ------------------------------------------------ */
typedef struct {
    int32_t param, reserved;
    double scale, shift;
} m_angle;
typedef struct {
    int32_t gate, q[2], reserved;
    m_angle a[3];
    uint64_t x, z;
} m_op;
typedef struct {
    uint64_t id;
    int32_t nqubits, nparams;
    size_t nops;
    const m_op *ops;
} m_circuit;
typedef struct {
    const m_circuit *circuit;
    const double *theta;
    const m_circuit *tail;
    int32_t kind, fold;
    uint64_t shots;
    size_t nobs;
    const void *obs;
} m_item;
typedef struct {
    uint64_t id;
    size_t nitems;
    const m_item *items;
} m_request;
typedef struct {
    int32_t status;
    uint32_t flags;
    const double *mean, *var;
    size_t nkeys;
    const uint64_t *keys, *counts;
    const double *state;
} m_result;
typedef struct {
    uint64_t circuits, shots, two_qubit_gates;
    double seconds;
} m_cost;
typedef struct {
    uint64_t request_id;
    size_t nitems;
    const m_result *results;
    m_cost cost;
} m_reply;
typedef struct {
    uint32_t abi;
    void *self;
    int (*run)(void *self, const m_request *req, const m_reply **out);
    const char *(*error)(void *self);
    void (*destroy)(void *self);
    int (*quote)(void *self, const m_request *req, m_cost *out);
} m_backend;
enum { M_HYQ_H = 0, M_HYQ_CX = 12, M_HYQ_EXACT_STATE = 3, M_HYQ_SIM_NATIVE_SV = 1 };

/* ---- qising ABI 1 mirror (include/qising/core.h) ------------------------------------------- */
typedef struct {
    size_t struct_size;
    int32_t backend, mode, num_reads, num_sweeps;
    uint64_t seed;
    double beta_min, beta_max, beta, gamma, gamma_start, gamma_end, penalty_safety, chain_kappa;
    int32_t trotter_slices, use_presolve, greedy_polish, tabu_tenure, tabu_restarts, num_threads, burn_in_sweeps, thin_sweeps,
        num_chains, auto_scale, pt_num_replicas, reserved;
    void *cuda_stream;
} m_qopts;
typedef struct {
    int32_t num_reads, num_vars, vartype, backend, mode, vars_fixed_presolve;
    uint32_t flags;
    int32_t reserved;
    int8_t *samples;
    double *energies;
    double min_energy, chain_break_fraction, mean_accept_rate, wall_time_sec;
} m_qset;
enum { M_QISING_CUDA_DSB = 4, M_QISING_FLAG_FP32 = 1 << 4 };

typedef m_backend *(*hyq_new_fn)(int32_t method, int32_t device_id, uint64_t seed);
static hyq_new_fn hyq_new;
static int32_t (*q_ctx_create)(void **);
static void (*q_ctx_destroy)(void *);
static const char *(*q_last_error)(const void *);
static int32_t (*q_bqm_create)(void *, int32_t, const double *, int64_t, const int32_t *, const int32_t *, const double *, double,
                               void **);
static void (*q_bqm_destroy)(void *);
static void (*q_opts_init)(m_qopts *);
static int32_t (*q_sample)(void *, const void *, const m_qopts *, m_qset **);
static void (*q_set_free)(m_qset *);

enum { ITERS = 12, NQ = 12, NS = 96 };
static int hyq_fail = 0, q_fail = 0, hyq_done = 0, q_done = 0;

static void *hyq_thread(void *arg) {
    m_op ops[NQ];
    m_circuit circ;
    m_item item;
    m_request req;
    int k, it;
    m_backend *be = hyq_new(M_HYQ_SIM_NATIVE_SV, 0, 7);
    (void)arg;
    if (!be || be->abi != 3) {
        printf("FAIL hyq: GPU noiseless backend unavailable or ABI != 3\n");
        hyq_fail = 1;
        return NULL;
    }
    memset(ops, 0, sizeof ops);
    ops[0].gate = M_HYQ_H;
    ops[0].q[0] = 0;
    ops[0].q[1] = -1;
    for (k = 1; k < NQ; ++k) { /* GHZ chain */
        ops[k].gate = M_HYQ_CX;
        ops[k].q[0] = k - 1;
        ops[k].q[1] = k;
    }
    for (k = 0; k < NQ; ++k) ops[k].a[0].param = ops[k].a[1].param = ops[k].a[2].param = -1;
    memset(&circ, 0, sizeof circ);
    circ.id = 0x6e5a5ULL;
    circ.nqubits = NQ;
    circ.nops = NQ;
    circ.ops = ops;
    memset(&item, 0, sizeof item);
    item.circuit = &circ;
    item.kind = M_HYQ_EXACT_STATE;
    item.fold = 1;
    memset(&req, 0, sizeof req);
    req.nitems = 1;
    req.items = &item;
    for (it = 0; it < ITERS; ++it) {
        const m_reply *rep = NULL;
        double dev = 0.0;
        size_t i, dim = (size_t)1 << NQ;
        req.id = (uint64_t)it + 1;
        if (be->run(be->self, &req, &rep) < 0 || !rep || rep->nitems != 1 || rep->results[0].status < 0 ||
            !rep->results[0].state) {
            printf("FAIL hyq: run %d: %s\n", it, be->error(be->self));
            hyq_fail = 1;
            break;
        }
        for (i = 0; i < dim; ++i) {
            const double re = rep->results[0].state[2 * i], im = rep->results[0].state[2 * i + 1];
            const double want = (i == 0 || i == dim - 1) ? sqrt(0.5) : 0.0;
            dev = fmax(dev, fabs(re - want) + fabs(im));
        }
        if (dev > 1e-12) {
            printf("FAIL hyq: GHZ-%d amplitudes off by %.3e\n", NQ, dev);
            hyq_fail = 1;
            break;
        }
        ++hyq_done;
    }
    be->destroy(be->self);
    return NULL;
}

static void *qising_thread(void *arg) {
    void *ctx = NULL, *b = NULL;
    int32_t r[NS], c[NS];
    double j[NS], h[NS];
    m_qopts o;
    int k, it;
    (void)arg;
    if (q_ctx_create(&ctx) != 0) {
        q_fail = 1;
        return NULL;
    }
    for (k = 0; k < NS; ++k) { /* ferromagnetic ring: exact ground energy -NS */
        r[k] = k;
        c[k] = (k + 1) % NS;
        j[k] = -1.0;
        h[k] = 0.0;
    }
    if (q_bqm_create(ctx, NS, h, NS, r, c, j, 0.0, &b) != 0) {
        printf("FAIL qising: bqm create: %s\n", q_last_error(ctx));
        q_fail = 1;
        q_ctx_destroy(ctx);
        return NULL;
    }
    q_opts_init(&o);
    if (o.struct_size != sizeof(m_qopts)) {
        printf("FAIL qising: options mirror %zu bytes != library %zu\n", sizeof(m_qopts), o.struct_size);
        q_fail = 1;
    }
    o.backend = M_QISING_CUDA_DSB;
    o.num_reads = 32;
    o.num_sweeps = 800;
    for (it = 0; it < ITERS && !q_fail; ++it) {
        m_qset *s = NULL;
        o.seed = (uint64_t)it;
        if (q_sample(ctx, b, &o, &s) != 0 || !s) {
            printf("FAIL qising: CUDA_DSB run %d: %s\n", it, q_last_error(ctx));
            q_fail = 1;
            break;
        }
        if (s->min_energy != -(double)NS || !(s->flags & M_QISING_FLAG_FP32)) {
            printf("FAIL qising: ring ground %.3f != %d (flags %#x)\n", s->min_energy, -NS, s->flags);
            q_fail = 1;
        }
        q_set_free(s);
        ++q_done;
    }
    q_bqm_destroy(b);
    q_ctx_destroy(ctx);
    return NULL;
}

#define SYM(lib, var, name)                                    \
    do {                                                       \
        *(void **)(&var) = dlsym(lib, name);                   \
        if (!var) {                                            \
            printf("FAIL dlsym %s: %s\n", name, dlerror());    \
            return 1;                                          \
        }                                                      \
    } while (0)

int main(int argc, char **argv) {
    void *lh, *lq;
    pthread_t t1, t2;
    if (argc != 3) {
        fprintf(stderr, "usage: %s libhyq.so libqising.so\n", argv[0]);
        return 2;
    }
    lh = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    lq = dlopen(argv[2], RTLD_NOW | RTLD_LOCAL);
    if (!lh || !lq) {
        printf("FAIL dlopen: %s\n", dlerror());
        return 1;
    }
    SYM(lh, hyq_new, "hyq_sim_gpu_noiseless_new");
    SYM(lq, q_ctx_create, "qising_context_create");
    SYM(lq, q_ctx_destroy, "qising_context_destroy");
    SYM(lq, q_last_error, "qising_context_last_error");
    SYM(lq, q_bqm_create, "qising_bqm_create_ising_coo");
    SYM(lq, q_bqm_destroy, "qising_bqm_destroy");
    SYM(lq, q_opts_init, "qising_sample_options_init");
    SYM(lq, q_sample, "qising_sample_bqm");
    SYM(lq, q_set_free, "qising_sampleset_free");
    alarm(300); /* a stream deadlock kills the test instead of hanging it */
    pthread_create(&t1, NULL, hyq_thread, NULL);
    pthread_create(&t2, NULL, qising_thread, NULL);
    pthread_join(t1, NULL);
    pthread_join(t2, NULL);
    printf("coexist: hyq GHZ-%d exact state %d/%d ok, qising CUDA_DSB ring-%d ground %d/%d ok (concurrent threads)\n", NQ,
           hyq_done, ITERS, NS, q_done, ITERS);
    dlclose(lq);
    dlclose(lh);
    if (hyq_fail || q_fail || hyq_done != ITERS || q_done != ITERS) {
        printf("test_coexist_hyq_qising: FAIL\n");
        return 1;
    }
    printf("test_coexist_hyq_qising: pass\n");
    return 0;
}
