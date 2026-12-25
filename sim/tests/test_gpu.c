/* sim/tests/test_gpu.c - r021a CUDA backend kill gates (C99).
 *   G0  probes / ABI: sizeof(hyq_gpu_info) == 176 and field offsets, hyq_gpu_query / constructor contracts
 *       (on a CPU-only build this is all that runs: available == 0, every GPU constructor returns NULL)
 *   G2  FP64 parity <= 1e-12, GPU vs CPU engine of the same method: NATIVE_SV / PTM_PAULI / SUPEROP_2N noiseless over
 *       all 18 gates; noisy PTM_PAULI / SUPEROP_2N over DEPOL_FIRST / THERMAL_FIRST / DIRECT_PTM, CORRELATED / LOCAL
 *       2Q depol, CLIP / RESCALE CP floors, OVERROT_XY / Z, TWIRL_2Q (twirl_samples 0 and 4), DD_PULSE, folds
 *       {1, 3, 5}, asymmetric readout; multi-group sizes (PTM 12Q, SUPEROP 10Q)
 *   G3  PTM / SUPEROP / NATIVE_SV HYQ_COUNTS bitwise equal to the CPU engine; TRAJECTORIES bitwise deterministic
 *       across repeats, backends and batch sizes, and within 3.5 sigma of the exact SUPEROP_2N moments at 4096 shots
 *   G4  hyq_gpu__set_vram_limit_for_test -> HYQ_E_MEMORY + recovery on all four engines; live 26Q statevectors
 *       until the device is full -> HYQ_E_MEMORY, free one -> recovery (array sized from the free VRAM)
 *   R1  (r021a polemos BLOCKER-01) a compile_fn whose twirl instances differ in active qubits or layout ->
 *       HYQ_E_BACKEND on PTM_PAULI / SUPEROP_2N / TRAJECTORIES, GPU and CPU, backend still usable; the device twirl
 *       accumulator refuses a sample that does not continue the open sum (qubit count, engine, order)
 * `test_gpu memcheck` runs reduced sizes for compute-sanitizer (no live 26Q). */
#define _POSIX_C_SOURCE 200809L /* clock_gettime */
#include "hyq/gpu.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../src/sim_gpu_iface.h" /* R1 drives the device accumulator directly */

int hyq_gpu__set_vram_limit_for_test(hyq_backend *b, uint64_t bytes);
int hyq_sim__debug_counts(const hyq_backend *b, int32_t out[4]);

#define PI 3.14159265358979323846
#define NPMAX 24
#define NPAIRMAX (NPMAX * (NPMAX - 1) / 2)
#define NPAR 3

static int g_fail = 0; static long g_checks = 0; static int g_memcheck = 0;
#define CHECK(c, ...) do { ++g_checks; if (!(c)) { ++g_fail; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint64_t rs = 0x2545f4914f6cdd1dULL;
static uint64_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }
static double urand(void) { return (double)(rnd() >> 11) / 9007199254740992.0; }
static int irand(int n) { return (int)(rnd() % (uint64_t)n); }
static double now_s(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + 1e-9 * (double)t.tv_nsec; }

/* ------------------------------------------------------------------ mock compiler (test_sim.c's, np <= 24 qubits) */
typedef struct {
    int np, perm[NPMAX], twirl, f1q, vrz;
    size_t cap;
    int32_t *gate, *q0, *q1, *ab, *ptr, *idx, layout[NPMAX];
    uint32_t *fl;
    double *idle, *coef, *off;
    size_t nops; int32_t nang, nterm;
    hyq_native nat;
} mock_t;
static void mock_init(mock_t *m, int np, int permute) {
    int i;
    memset(m, 0, sizeof(*m));
    m->np = np; m->cap = 1 << 16;
    m->gate = malloc(m->cap * sizeof(int32_t)); m->q0 = malloc(m->cap * sizeof(int32_t)); m->q1 = malloc(m->cap * sizeof(int32_t));
    m->ab = malloc(m->cap * sizeof(int32_t)); m->fl = malloc(m->cap * sizeof(uint32_t)); m->idle = malloc(2 * m->cap * sizeof(double));
    m->ptr = malloc((3 * m->cap + 1) * sizeof(int32_t)); m->idx = malloc(3 * m->cap * sizeof(int32_t));
    m->coef = malloc(3 * m->cap * sizeof(double)); m->off = malloc(3 * m->cap * sizeof(double));
    for (i = 0; i < np; ++i) m->perm[i] = permute ? np - 1 - i : i;
    m->f1q = 1; m->vrz = 1;
}
static void mock_free(mock_t *m) {
    free(m->gate); free(m->q0); free(m->q1); free(m->ab); free(m->fl); free(m->idle); free(m->ptr); free(m->idx); free(m->coef); free(m->off);
}
static int is2q(int32_t g) { return g == HYQ_CX || g == HYQ_CZ || g == HYQ_ECR || g == HYQ_SWAP || g == HYQ_RZZ; }
static int nang(int32_t g) { return g == HYQ_U3 ? 3 : g == HYQ_PRX ? 2 : (g == HYQ_RX || g == HYQ_RY || g == HYQ_RZ || g == HYQ_RZZ) ? 1 : 0; }
static void mock_emit(mock_t *m, int32_t g, int32_t q0, int32_t q1, const hyq_angle *a, const double *sgn, int perm3, uint32_t fl, double idl) {
    size_t i = m->nops++; int k, na = nang(g);
    m->gate[i] = g; m->q0[i] = q0; m->q1[i] = q1; m->fl[i] = fl; m->idle[2 * i] = idl; m->idle[2 * i + 1] = is2q(g) ? idl * 0.7 : 0.0;
    m->ab[i] = na ? m->nang : -1;
    for (k = 0; k < na; ++k) {
        const hyq_angle *src = &a[perm3 && k ? 3 - k : k];
        m->off[m->nang] = sgn[k] * src->shift;
        if (src->param >= 0) { m->idx[m->nterm] = src->param; m->coef[m->nterm] = sgn[k] * src->scale; ++m->nterm; }
        ++m->nang; m->ptr[m->nang] = m->nterm;
    }
}
static int mock_cb(void *self, const hyq_circuit *body, const hyq_circuit *tail, int32_t fold, uint64_t inst, const hyq_native **out) {
    mock_t *m = (mock_t *)self; int pass, r, k; size_t i;
    (void)inst;
    m->nops = 0; m->nang = 0; m->nterm = 0; m->ptr[0] = 0;
    for (pass = 0; pass < 2; ++pass) {
        const hyq_circuit *c = pass ? tail : body;
        if (!c) continue;
        for (i = 0; i < c->nops; ++i) {
            const hyq_op *o = &c->ops[i];
            int32_t g = o->gate, q0 = m->perm[o->q[0]], q1 = is2q(g) ? m->perm[o->q[1]] : -1;
            const double one[3] = {1, 1, 1}, neg[3] = {-1, -1, -1}, prxs[3] = {-1, 1, 1};
            uint32_t fl = (m->twirl && is2q(g) && g != HYQ_RZZ) ? HYQ_OP_FLAG_TWIRL_2Q : 0u;
            double idl = 0.25 * (double)((i * 7 + 3 + (size_t)pass) % 5);
            int foldable = is2q(g) || (m->f1q && !(g == HYQ_RZ && m->vrz));
            if (g == HYQ_PAULI_ROT) return HYQ_E_UNSUPPORTED;
            if (m->nops + (size_t)fold + 2 >= m->cap) return HYQ_E_BUDGET;
            mock_emit(m, g, q0, q1, o->a, one, 0, fl | ((i % 3 == 1) ? HYQ_OP_FLAG_DD_PULSE : 0u), idl);
            if (fold > 1 && foldable)
                for (r = 0; r < (fold - 1) / 2; ++r) {
                    switch (g) {
                        case HYQ_S: mock_emit(m, HYQ_SDG, q0, q1, o->a, one, 0, fl | HYQ_OP_FLAG_FOLDED, 0); break;
                        case HYQ_SDG: mock_emit(m, HYQ_S, q0, q1, o->a, one, 0, fl | HYQ_OP_FLAG_FOLDED, 0); break;
                        case HYQ_SX: { hyq_angle a[3]; memset(a, 0, sizeof(a)); a[0].param = -1; a[0].shift = -PI / 2;
                            mock_emit(m, HYQ_RX, q0, q1, a, one, 0, fl | HYQ_OP_FLAG_FOLDED, 0); break; }
                        case HYQ_RX: case HYQ_RY: case HYQ_RZ: case HYQ_RZZ: mock_emit(m, g, q0, q1, o->a, neg, 0, fl | HYQ_OP_FLAG_FOLDED, 0); break;
                        case HYQ_PRX: mock_emit(m, g, q0, q1, o->a, prxs, 0, fl | HYQ_OP_FLAG_FOLDED, 0); break;
                        case HYQ_U3: mock_emit(m, g, q0, q1, o->a, neg, 1, fl | HYQ_OP_FLAG_FOLDED, 0); break;
                        default: mock_emit(m, g, q0, q1, o->a, one, 0, fl | HYQ_OP_FLAG_FOLDED, 0);
                    }
                    mock_emit(m, g, q0, q1, o->a, one, 0, fl | HYQ_OP_FLAG_FOLDED, 0);
                }
        }
    }
    for (k = 0; k < body->nqubits; ++k) m->layout[k] = m->perm[k];
    m->nat.nphysical = m->np; m->nat.nlogical = body->nqubits; m->nat.nparams = body->nparams; m->nat.nangles = m->nang;
    m->nat.nops = m->nops; m->nat.gate = m->gate; m->nat.q0 = m->q0; m->nat.q1 = m->q1; m->nat.ang_base = m->ab;
    m->nat.op_flags = m->fl; m->nat.idle_before = m->idle; m->nat.ptr = m->ptr; m->nat.idx = m->idx; m->nat.coef = m->coef;
    m->nat.off = m->off; m->nat.layout = m->layout;
    *out = &m->nat;
    return HYQ_OK;
}

/* ------------------------------------------------------------------ synthetic all-to-all device (test_sim.c's dev_build) */
typedef struct {
    double T1[NPMAX], T2[NPMAX], T2s[NPMAX], eps1[NPMAX], t1[NPMAX], ru[NPMAX], rd[NPMAX], f[NPMAX];
    double eps2[NPAIRMAX], t2[NPAIRMAX], g1[NPMAX * 16], g2[NPAIRMAX * 256];
    int32_t pairs[2 * NPAIRMAX];
    hyq_hardware hw;
} gdev_t;
static gdev_t g_dev;
static void ptm_mul4(const double *a, const double *b, double *r) { int i, j, k; for (i = 0; i < 4; ++i) for (j = 0; j < 4; ++j) { double s = 0; for (k = 0; k < 4; ++k) s += a[i * 4 + k] * b[k * 4 + j]; r[i * 4 + j] = s; } }
static void gst1(double *R, double gam, double lam, double phi) {
    double AD[16] = {0}, D[16] = {0}, Z[16] = {0}, T[16];
    AD[0] = 1; AD[5] = sqrt(1 - gam); AD[10] = sqrt(1 - gam); AD[12] = gam; AD[15] = 1 - gam;
    D[0] = 1; D[5] = D[10] = D[15] = lam;
    Z[0] = 1; Z[15] = 1; Z[5] = cos(phi); Z[6] = -sin(phi); Z[9] = sin(phi); Z[10] = cos(phi);
    ptm_mul4(AD, D, T); ptm_mul4(Z, T, R);
}
static void dev_build(gdev_t *d, int np, int subfloor) {
    int i, j, e = 0;
    memset(d, 0, sizeof(*d));
    for (i = 0; i < np; ++i) {
        d->T1[i] = 20.0 + 7.0 * (i % 5) + 0.3 * i; d->T2[i] = 1.4 * d->T1[i] - 3.0 * (i % 5); d->T2s[i] = 0.6 * d->T2[i];
        d->t1[i] = 0.4 + 0.05 * (i % 5); d->eps1[i] = 1.0e-2 + 1e-3 * (i % 5);
        d->ru[i] = 0.01 + 0.006 * (i % 5); d->rd[i] = 0.03 - 0.004 * (i % 5); d->f[i] = 4.8 + 0.1 * (i % 5);
        gst1(&d->g1[16 * i], 0.01 + 0.003 * (i % 5), 0.985 - 0.002 * (i % 5), 0.03 * (i % 5 + 1));
    }
    if (subfloor) { d->eps1[1] = 1e-5; d->eps1[np - 1] = 2e-5; }
    for (i = 0; i < np; ++i) for (j = i + 1; j < np; ++j) {
        double A[16], B[16]; int a, b;
        if ((i + j) & 1) { d->pairs[2 * e] = j; d->pairs[2 * e + 1] = i; } else { d->pairs[2 * e] = i; d->pairs[2 * e + 1] = j; }
        d->t2[e] = 1.5 + 0.1 * (e % 10); d->eps2[e] = 0.09 + 0.004 * (e % 10);
        if (subfloor && e == 3) d->eps2[e] = 1e-4;
        gst1(A, 0.02 + 0.002 * (e % 10), 0.97, 0.05); gst1(B, 0.015, 0.96 - 0.002 * (e % 10), -0.04);
        for (a = 0; a < 16; ++a) for (b = 0; b < 16; ++b) {
            double v = A[(a & 3) * 4 + (b & 3)] * B[(a >> 2) * 4 + (b >> 2)];
            if (a != 0) v *= 0.95;
            d->g2[256 * e + a * 16 + b] = v;
        }
        ++e;
    }
    snprintf(d->hw.device_name, sizeof(d->hw.device_name), "synthetic_full%d", np);
    d->hw.nqubits = np; d->hw.npairs = e; d->hw.native_mask = 0x1ffffu; d->hw.virtual_rz = 1;
    d->hw.temperature_k = 0.06; d->hw.freq_ghz = d->f;
    d->hw.T1 = d->T1; d->hw.T2 = d->T2; d->hw.T2star = d->T2s; d->hw.eps1 = d->eps1; d->hw.t1 = d->t1;
    d->hw.ro_u = d->ru; d->hw.ro_d = d->rd; d->hw.pairs = d->pairs; d->hw.eps2 = d->eps2; d->hw.t2 = d->t2;
    d->hw.gst_ptm1 = d->g1; d->hw.gst_ptm2 = d->g2;
}

/* ------------------------------------------------------------------ circuits, observables, runners */
static hyq_angle ang(int32_t p, double sc, double sh) { hyq_angle a; a.param = p; a.reserved = 0; a.scale = sc; a.shift = sh; return a; }
static hyq_angle rang(void) { int p = irand(NPAR + 1) - 1; return ang(p, p >= 0 ? urand() * 3 - 1.5 : 0, urand() * 2 * PI - PI); }
static size_t rand_circ(hyq_op *ops, int depth, int nq, int allow_prot) {
    size_t n = 0; int i;
    for (i = 0; i < depth; ++i) {
        hyq_op o; int32_t g = irand(allow_prot ? 18 : 17), a = irand(nq), b;
        if (nq < 2 && is2q(g)) g = HYQ_U3;
        b = nq > 1 ? (a + 1 + irand(nq - 1)) % nq : 0;
        memset(&o, 0, sizeof(o));
        o.gate = g; o.q[0] = a; o.q[1] = is2q(g) ? b : 0;
        o.a[0] = rang(); o.a[1] = rang(); o.a[2] = rang();
        if (g == HYQ_PAULI_ROT) { uint64_t mk = nq >= 64 ? ~0ull : ((1ull << nq) - 1); do { o.x = rnd() & mk; o.z = rnd() & mk; } while (!(o.x | o.z)); }
        ops[n++] = o;
    }
    return n;
}
#define NOBS 30
static hyq_pauli g_terms[NOBS][2];
static hyq_observable g_obs[NOBS];
/* obs j < 2^nq (<= 16): Z-strings z = j (Walsh basis of the outcome distribution); then random 2-term Paulis */
static void build_obs(int nq, int qwc) {
    int j; uint64_t mk = (1ull << nq) - 1;
    for (j = 0; j < NOBS; ++j) {
        g_obs[j].terms = g_terms[j];
        if (j < 16 && j < (1 << nq)) { g_terms[j][0].x = 0; g_terms[j][0].z = (uint64_t)j; g_terms[j][0].coeff = 1.0; g_obs[j].nterms = 1; continue; }
        if (qwc) { g_terms[j][0].x = 0; g_terms[j][0].z = rnd() & mk; g_terms[j][0].coeff = urand() * 2 - 1; g_obs[j].nterms = 1; continue; }
        g_terms[j][0].x = rnd() & mk; g_terms[j][0].z = rnd() & mk; g_terms[j][0].coeff = urand() * 2 - 1;
        g_terms[j][1].x = 0; g_terms[j][1].z = rnd() & mk; g_terms[j][1].coeff = 0.5;
        g_obs[j].nterms = 2;
    }
}
static int run_avg(hyq_backend *b, const hyq_circuit *c, const hyq_circuit *tail, const double *th, int32_t fold, uint64_t shots, uint64_t rid,
                   double *mean, double *var, size_t nobs, uint32_t *flags) {
    hyq_item it; hyq_request rq; const hyq_reply *rp = NULL; int s; size_t j;
    memset(&it, 0, sizeof(it)); memset(&rq, 0, sizeof(rq));
    it.circuit = c; it.theta = th; it.tail = tail; it.kind = HYQ_AVERAGES; it.fold = fold; it.shots = shots; it.nobs = nobs; it.obs = g_obs;
    rq.id = rid; rq.nitems = 1; rq.items = &it;
    s = b->run(b->self, &rq, &rp);
    if (s < 0) return s;
    if (rp->results[0].status < 0) return rp->results[0].status;
    for (j = 0; j < nobs; ++j) { mean[j] = rp->results[0].mean[j]; if (var) var[j] = rp->results[0].var[j]; }
    if (flags) *flags = rp->results[0].flags;
    return 0;
}
#define KMAX 65536
static int run_counts(hyq_backend *b, const hyq_circuit *c, const double *th, int32_t fold, uint64_t shots, uint64_t rid, uint64_t *keys, uint64_t *cnt, size_t *nk) {
    hyq_item it; hyq_request rq; const hyq_reply *rp = NULL; int s; size_t j;
    memset(&it, 0, sizeof(it)); memset(&rq, 0, sizeof(rq));
    it.circuit = c; it.theta = th; it.kind = HYQ_COUNTS; it.fold = fold; it.shots = shots;
    rq.id = rid; rq.nitems = 1; rq.items = &it;
    s = b->run(b->self, &rq, &rp);
    if (s < 0) return s;
    if (rp->results[0].status < 0) return rp->results[0].status;
    *nk = rp->results[0].nkeys;
    if (*nk > KMAX) return -100;
    for (j = 0; j < *nk; ++j) { keys[j] = rp->results[0].keys[j]; cnt[j] = rp->results[0].counts[j]; }
    return 0;
}
static int run_state(hyq_backend *b, const hyq_circuit *c, const double *th, double *st, size_t nd) {
    hyq_item it; hyq_request rq; const hyq_reply *rp = NULL; int s;
    memset(&it, 0, sizeof(it)); memset(&rq, 0, sizeof(rq));
    it.circuit = c; it.theta = th; it.kind = HYQ_EXACT_STATE; it.fold = 1;
    rq.id = 3; rq.nitems = 1; rq.items = &it;
    s = b->run(b->self, &rq, &rp);
    if (s < 0) return s;
    if (rp->results[0].status < 0) return rp->results[0].status;
    memcpy(st, rp->results[0].state, nd * sizeof(double));
    return 0;
}
static hyq_backend *gpu_noisy(const hyq_sim_options *o, mock_t *m) { return hyq_sim_gpu_noisy_new(&g_dev.hw, o, mock_cb, m, 0, 5); }
static hyq_backend *cpu_noisy(const hyq_sim_options *o, mock_t *m) { return hyq_sim_noisy_new(&g_dev.hw, o, mock_cb, m, 5); }

/* ------------------------------------------------------------------ G0: probes and contracts */
static int test_probe(void) {
    hyq_gpu_info inf; int avail, s; hyq_sim_options o;
    CHECK(sizeof(hyq_gpu_info) == 176, "sizeof(hyq_gpu_info) = %u", (unsigned)sizeof(hyq_gpu_info));
    CHECK(offsetof(hyq_gpu_info, reserved) == 28 && offsetof(hyq_gpu_info, total_vram_bytes) == 32 &&
          offsetof(hyq_gpu_info, free_vram_bytes) == 40 && offsetof(hyq_gpu_info, name) == 48, "hyq_gpu_info offsets");
    CHECK(hyq_gpu_query(0, NULL) == HYQ_E_ARG, "NULL out");
    memset(&inf, 0, sizeof(inf)); inf.struct_size = 99;
    CHECK(hyq_gpu_query(0, &inf) == HYQ_E_ARG, "bad struct_size");
    memset(&inf, 0, sizeof(inf));
    CHECK(hyq_gpu_query(-1, &inf) == HYQ_E_ARG, "device_id < 0");
    avail = hyq_gpu_available();
    memset(&inf, 0xab, sizeof(inf)); inf.struct_size = sizeof(inf);
    s = hyq_gpu_query(0, &inf);
    CHECK(s == HYQ_OK && inf.struct_size == sizeof(inf) && inf.available == avail && inf.reserved == 0, "query(0): %d avail %d/%d", s, inf.available, avail);
    hyq_sim_options_init(&o);
    if (!avail) {
        CHECK(inf.device_count == 0 && inf.total_vram_bytes == 0 && inf.name[0] == 0, "CPU-only query zeroes the info");
        CHECK(hyq_gpu_query(1, &inf) == HYQ_E_ARG, "CPU-only: device 1 is E_ARG");
        CHECK(hyq_sim_gpu_noiseless_new(HYQ_SIM_NATIVE_SV, 0, 1) == NULL, "CPU-only: noiseless ctor NULL");
        dev_build(&g_dev, 5, 0);
        o.method = HYQ_SIM_PTM_PAULI;
        {
            mock_t m; mock_init(&m, 5, 1);
            CHECK(gpu_noisy(&o, &m) == NULL, "CPU-only: noisy ctor NULL");
            mock_free(&m);
        }
        printf("G0 CPU-only build: hyq_gpu_available() == 0, query/ctor contracts hold; GPU gates G2-G4 skipped\n");
        return 0;
    }
    printf("G0 device 0: %s, sm_%d%d, %.0f MiB total, %.0f MiB free, %d device(s)\n", inf.name, inf.compute_major, inf.compute_minor,
           (double)inf.total_vram_bytes / 1048576.0, (double)inf.free_vram_bytes / 1048576.0, inf.device_count);
    CHECK(inf.device_count >= 1 && inf.device_id == 0 && inf.compute_major >= 1 && inf.name[0] && inf.total_vram_bytes >= inf.free_vram_bytes, "device info");
    { hyq_gpu_info z; memset(&z, 0, sizeof(z)); CHECK(hyq_gpu_query(inf.device_count, &z) == HYQ_E_ARG, "query(device_count) is E_ARG"); }
    { hyq_gpu_info z; memset(&z, 0, sizeof(z)); CHECK(hyq_gpu_query(0, &z) == HYQ_OK && z.struct_size == sizeof(z), "struct_size 0 accepted"); }
    CHECK(hyq_sim_gpu_noiseless_new(HYQ_SIM_DENSITY_MAT, 0, 1) == NULL, "noiseless DENSITY_MAT rejected");
    CHECK(hyq_sim_gpu_noiseless_new(HYQ_SIM_TRAJECTORIES, 0, 1) == NULL, "noiseless TRAJECTORIES rejected");
    CHECK(hyq_sim_gpu_noiseless_new(HYQ_SIM_NATIVE_SV, -1, 1) == NULL, "device -1 rejected");
    CHECK(hyq_sim_gpu_noiseless_new(HYQ_SIM_NATIVE_SV, inf.device_count, 1) == NULL, "device_count rejected");
    dev_build(&g_dev, 5, 0);
    {
        mock_t m; hyq_backend *b; mock_init(&m, 5, 1);
        o.method = HYQ_SIM_DENSITY_MAT; CHECK(gpu_noisy(&o, &m) == NULL, "noisy DENSITY_MAT rejected");
        o.method = HYQ_SIM_NATIVE_SV; CHECK(gpu_noisy(&o, &m) == NULL, "noisy NATIVE_SV rejected");
        o.method = HYQ_SIM_PTM_PAULI; CHECK(hyq_sim_gpu_noisy_new(&g_dev.hw, &o, mock_cb, &m, -1, 5) == NULL, "noisy device -1 rejected");
        o.struct_size = 3; CHECK(gpu_noisy(&o, &m) == NULL, "noisy bad struct_size rejected");
        hyq_sim_options_init(&o); o.method = HYQ_SIM_TRAJECTORIES;
        b = gpu_noisy(&o, &m);
        CHECK(b != NULL && b->abi == HYQ_ABI, "noisy TRAJECTORIES accepted");
        if (b) {
            CHECK(hyq_gpu__set_vram_limit_for_test(b, 0) == HYQ_OK, "vram hook on a GPU backend");
            b->destroy(b->self);
        }
        b = hyq_sim_noiseless_new(HYQ_SIM_PTM_PAULI, 0, 1);
        CHECK(b && hyq_gpu__set_vram_limit_for_test(b, 1) == HYQ_E_UNSUPPORTED, "vram hook refuses a CPU backend");
        if (b) b->destroy(b->self);
        mock_free(&m);
    }
    return 1;
}

/* ------------------------------------------------------------------ G2: noiseless parity (+ G3 counts) */
static uint64_t K1[KMAX], C1[KMAX], K2[KMAX], C2[KMAX];
static void test_noiseless(void) {
    static const int methods[3] = {HYQ_SIM_NATIVE_SV, HYQ_SIM_PTM_PAULI, HYQ_SIM_SUPEROP_2N};
    static const char *mname[3] = {"NATIVE_SV", "PTM_PAULI", "SUPEROP_2N"};
    static hyq_op ops[256], tops[16];
    double th[NPAR] = {0.41, -0.93, 1.77}, ma[NOBS], mb[NOBS];
    int mi, ni, rep;
    for (mi = 0; mi < 3; ++mi) {
        static const int nsz[3][7] = {{1, 2, 3, 5, 8, 12, 16}, {1, 2, 3, 5, 7, 9, 12}, {1, 2, 3, 5, 6, 8, 10}};
        double worst = 0; int nrun = 0, cnt_ok = 1;
        hyq_backend *bg = hyq_sim_gpu_noiseless_new(methods[mi], 0, 7), *bc = hyq_sim_noiseless_new(methods[mi], 0, 7);
        CHECK(bg && bc, "noiseless ctor %s", mname[mi]);
        if (!bg || !bc) continue;
        for (ni = 0; ni < 7; ++ni) {
            const int n = nsz[mi][ni];
            if (g_memcheck && n > 6) continue;
            build_obs(n, 0);
            for (rep = 0; rep < 3; ++rep) {
                hyq_circuit c, t; int j, s1, s2; size_t na, nb;
                c.id = 1000 + 31 * (uint64_t)n + (uint64_t)rep + 100 * (uint64_t)mi; c.nqubits = n; c.nparams = NPAR; c.ops = ops;
                c.nops = rand_circ(ops, n > 10 ? 40 : 60, n, 1);
                t.id = 77 + (uint64_t)rep; t.nqubits = n; t.nparams = 0; t.ops = tops;
                { size_t k; t.nops = rand_circ(tops, 6, n, 1); for (k = 0; k < t.nops; ++k) { int z; for (z = 0; z < 3; ++z) if (tops[k].a[z].param >= 0) tops[k].a[z].param = -1; } }
                s1 = run_avg(bg, &c, rep == 1 ? &t : NULL, th, 1, 0, 9, ma, NULL, NOBS, NULL);
                s2 = run_avg(bc, &c, rep == 1 ? &t : NULL, th, 1, 0, 9, mb, NULL, NOBS, NULL);
                CHECK(s1 == 0 && s2 == 0, "%s n=%d run %d %d (%s)", mname[mi], n, s1, s2, bg->error(bg->self));
                if (s1 || s2) continue;
                ++nrun;
                for (j = 0; j < NOBS; ++j) {
                    const double e = fabs(ma[j] - mb[j]);
                    if (e > worst) worst = e;
                    CHECK(e <= 1e-12, "%s n=%d obs %d |GPU-CPU| = %.3e", mname[mi], n, j, e);
                }
                if (methods[mi] == HYQ_SIM_NATIVE_SV && n <= 16) {
                    const size_t nd = (size_t)2 << n; double *sa = malloc(nd * sizeof(double)), *sb = malloc(nd * sizeof(double)); size_t k;
                    s1 = run_state(bg, &c, th, sa, nd); s2 = run_state(bc, &c, th, sb, nd);
                    CHECK(s1 == 0 && s2 == 0, "EXACT_STATE n=%d: %d %d", n, s1, s2);
                    if (!s1 && !s2) for (k = 0; k < nd; ++k) { const double e = fabs(sa[k] - sb[k]); if (e > worst) worst = e; if (e > 1e-12) { CHECK(0, "state n=%d |d|=%.3e at %u", n, e, (unsigned)k); break; } }
                    free(sa); free(sb);
                }
                if (n <= 13) {  /* G3: keyed counts bitwise equal to the CPU engine */
                    s1 = run_counts(bg, &c, th, 1, 3000, 21 + (uint64_t)rep, K1, C1, &na);
                    s2 = run_counts(bc, &c, th, 1, 3000, 21 + (uint64_t)rep, K2, C2, &nb);
                    CHECK(s1 == 0 && s2 == 0, "%s counts n=%d: %d %d", mname[mi], n, s1, s2);
                    if (!s1 && !s2) {
                        const int eq = na == nb && !memcmp(K1, K2, na * 8) && !memcmp(C1, C2, na * 8);
                        if (!eq) cnt_ok = 0;
                        CHECK(eq, "%s n=%d counts differ from the CPU engine (%u vs %u keys)", mname[mi], n, (unsigned)na, (unsigned)nb);
                    }
                }
            }
        }
        if (methods[mi] == HYQ_SIM_PTM_PAULI) { int32_t dc[4]; hyq_sim__debug_counts(bg, dc); printf("  (last GPU PTM plan: %d/%d/%d ops, %d device passes)\n", dc[0], dc[1], dc[2], dc[3]); }
        printf("G2 noiseless %-10s GPU vs CPU: %d circuits x %d obs (+ tails, all 18 gates), worst |d| = %.3e; G3 counts bitwise %s\n",
               mname[mi], nrun, NOBS, worst, cnt_ok ? "equal" : "DIFFER");
        bg->destroy(bg->self); bc->destroy(bc->self);
    }
}

/* ------------------------------------------------------------------ G2: noisy parity sweep (+ G3 counts) */
static void test_noisy_sweep(void) {
    static const int orders[3] = {HYQ_NOISE_DEPOL_FIRST, HYQ_NOISE_THERMAL_FIRST, HYQ_NOISE_DIRECT_PTM};
    static const int models[2] = {HYQ_2Q_CORRELATED_DEPOL, HYQ_2Q_LOCAL_DEPOL};
    static const int cps[2] = {HYQ_CP_CLIP_AER, HYQ_CP_RESCALE_TIME};
    static const int folds[3] = {1, 3, 5};
    static const int methods[2] = {HYQ_SIM_PTM_PAULI, HYQ_SIM_SUPEROP_2N};
    static hyq_op ops[64];
    double th[NPAR] = {0.37, -1.2, 2.05}, ma[NOBS], mb[NOBS], worst = 0;
    int oi, mi, ci, ov, tw, ts, fi, me, sub, ncfg = 0, nsticky = 0, ncnt = 0, cnt_ok = 1;
    mock_t m; mock_init(&m, 5, 1);
    for (sub = 0; sub < 2; ++sub) {
        dev_build(&g_dev, 5, sub);
        build_obs(4, 0);
        for (oi = 0; oi < 3; ++oi) for (mi = 0; mi < 2; ++mi) for (ci = 0; ci < 2; ++ci) for (ov = 0; ov < 3; ++ov) for (tw = 0; tw < 2; ++tw)
            for (ts = 0; ts < (tw ? 2 : 1); ++ts) for (me = 0; me < 2; ++me) {
                hyq_sim_options o; hyq_backend *bg, *bc; hyq_circuit c;
                if (oi == 2 && (mi || ci)) continue;
                if (g_memcheck && (ncfg % 6)) { ++ncfg; continue; }
                hyq_sim_options_init(&o);
                o.method = methods[me]; o.noise_order = orders[oi]; o.two_q_noise_model = models[mi]; o.cp_policy = cps[ci];
                o.overrot_axis = ov; o.overrot_angle_rad = ov ? 0.07 : 0.0; o.twirl_samples = ts ? 4 : 0;
                o.fuse_superops = (ncfg % 7 == 3) ? 0 : 1;
                m.twirl = tw;
                bg = gpu_noisy(&o, &m); bc = cpu_noisy(&o, &m);
                CHECK(bg && bc, "noisy ctor cfg %d", ncfg);
                if (!bg || !bc) { if (bg) bg->destroy(bg->self); if (bc) bc->destroy(bc->self); continue; }
                ++ncfg;
                c.id = 5000 + (uint64_t)ncfg; c.nqubits = 4; c.nparams = NPAR; c.ops = ops; c.nops = rand_circ(ops, 14, 4, 0);
                for (fi = 0; fi < 3; ++fi) {
                    const int s1 = run_avg(bg, &c, NULL, th, folds[fi], 0, 11, ma, NULL, NOBS, NULL);
                    const int s2 = run_avg(bc, &c, NULL, th, folds[fi], 0, 11, mb, NULL, NOBS, NULL);
                    int j;
                    CHECK(s1 == s2, "cfg %d fold %d status GPU %d CPU %d (%s | %s)", ncfg, folds[fi], s1, s2, bg->error(bg->self), bc->error(bc->self));
                    if (s1 == HYQ_E_CALIBRATION && s2 == HYQ_E_CALIBRATION) { ++nsticky; break; }
                    if (s1 || s2) continue;
                    for (j = 0; j < NOBS; ++j) {
                        const double e = fabs(ma[j] - mb[j]);
                        if (e > worst) worst = e;
                        CHECK(e <= 1e-12, "noisy %s |GPU-CPU| = %.3e obs %d order=%d 2q=%d cp=%d ovr=%d tw=%d ts=%d fold=%d",
                              me ? "SUPEROP" : "PTM", e, j, o.noise_order, o.two_q_noise_model, o.cp_policy, ov, tw, o.twirl_samples, folds[fi]);
                    }
                    if (fi == 1) {  /* G3: counts with readout error, bitwise */
                        size_t na, nb;
                        const int c1 = run_counts(bg, &c, th, 3, 4000, 33, K1, C1, &na), c2 = run_counts(bc, &c, th, 3, 4000, 33, K2, C2, &nb);
                        CHECK(c1 == 0 && c2 == 0, "noisy counts %d %d", c1, c2);
                        if (!c1 && !c2) {
                            const int eq = na == nb && !memcmp(K1, K2, na * 8) && !memcmp(C1, C2, na * 8);
                            ++ncnt; if (!eq) cnt_ok = 0;
                            CHECK(eq, "noisy %s counts differ from CPU (cfg %d)", me ? "SUPEROP" : "PTM", ncfg);
                        }
                    }
                }
                bg->destroy(bg->self); bc->destroy(bc->self);
            }
    }
    printf("G2 noisy PTM_PAULI + SUPEROP_2N GPU vs CPU: %d configs x fold{1,3,5} x %d obs, worst |d| = %.3e (%d sticky -7 matched); "
           "G3 %d noisy COUNTS runs bitwise %s\n", ncfg, NOBS, worst, nsticky, ncnt, cnt_ok ? "equal" : "DIFFER");
    mock_free(&m);
}

/* multi-group sizes: more active qubits than one device group (PTM k = 6, SUPEROP k = 5) */
static void test_noisy_large(void) {
    static hyq_op ops[256];
    double th[NPAR] = {0.11, 0.52, -0.73}, ma[NOBS], mb[NOBS];
    const int npt = g_memcheck ? 7 : 12, nso = g_memcheck ? 6 : 10;
    int pass;
    mock_t m; mock_init(&m, 12, 0);
    dev_build(&g_dev, 12, 0);
    for (pass = 0; pass < 4; ++pass) {
        hyq_sim_options o; hyq_backend *bg, *bc; hyq_circuit c; int fi, n; double worst = 0;
        hyq_sim_options_init(&o);
        o.method = pass < 2 ? HYQ_SIM_PTM_PAULI : HYQ_SIM_SUPEROP_2N;
        n = pass < 2 ? npt : nso;
        o.noise_order = (pass & 1) ? HYQ_NOISE_DIRECT_PTM : HYQ_NOISE_DEPOL_FIRST; o.overrot_axis = (pass & 1) ? HYQ_OVERROT_Z : HYQ_OVERROT_NONE;
        o.overrot_angle_rad = 0.05; o.twirl_samples = (pass & 1) ? 2 : 0;
        m.twirl = 1;
        build_obs(n, 0);
        bg = gpu_noisy(&o, &m); bc = cpu_noisy(&o, &m);
        CHECK(bg && bc, "large ctor");
        if (!bg || !bc) continue;
        c.id = 7000 + (uint64_t)pass; c.nqubits = n; c.nparams = NPAR; c.ops = ops; c.nops = rand_circ(ops, 3 * n, n, 0);
        for (fi = 1; fi <= 5; fi += 4) {
            const int s1 = run_avg(bg, &c, NULL, th, fi, 0, 4, ma, NULL, NOBS, NULL), s2 = run_avg(bc, &c, NULL, th, fi, 0, 4, mb, NULL, NOBS, NULL);
            int j;
            CHECK(s1 == 0 && s2 == 0, "large %d: %d %d (%s)", pass, s1, s2, bg->error(bg->self));
            if (s1 || s2) continue;
            for (j = 0; j < NOBS; ++j) { const double e = fabs(ma[j] - mb[j]); if (e > worst) worst = e; CHECK(e <= 1e-12, "large %s n=%d fold %d obs %d |d| = %.3e", pass < 2 ? "PTM" : "SO", n, fi, j, e); }
        }
        {
            int32_t dc[4]; hyq_sim__debug_counts(bg, dc);
            printf("G2 noisy %-10s %2dQ (%s, twirl_samples %d) GPU vs CPU fold{1,5}: worst |d| = %.3e, %d device passes\n",
                   pass < 2 ? "PTM_PAULI" : "SUPEROP_2N", n, (pass & 1) ? "DIRECT_PTM+OVERROT_Z" : "DEPOL_FIRST", o.twirl_samples, worst, dc[3]);
        }
        bg->destroy(bg->self); bc->destroy(bc->self);
    }
    mock_free(&m);
}

/* ------------------------------------------------------------------ G3: trajectories */
static void test_traj(void) {
    static hyq_op ops[64];
    struct { int order, model, tw, ts, analytic, qwc; } cf[] = {
        {HYQ_NOISE_DEPOL_FIRST, HYQ_2Q_CORRELATED_DEPOL, 0, 0, 0, 1}, {HYQ_NOISE_THERMAL_FIRST, HYQ_2Q_LOCAL_DEPOL, 1, 0, 0, 1},
        {HYQ_NOISE_DIRECT_PTM, HYQ_2Q_CORRELATED_DEPOL, 0, 0, 0, 1}, {HYQ_NOISE_DEPOL_FIRST, HYQ_2Q_CORRELATED_DEPOL, 1, 4, 0, 0},
        {HYQ_NOISE_DIRECT_PTM, HYQ_2Q_CORRELATED_DEPOL, 1, 0, 0, 0}, {HYQ_NOISE_THERMAL_FIRST, HYQ_2Q_CORRELATED_DEPOL, 0, 0, 1, 0},
        {HYQ_NOISE_DIRECT_PTM, HYQ_2Q_LOCAL_DEPOL, 0, 0, 1, 1}};
    const int ncf = (int)(sizeof(cf) / sizeof(cf[0]));
    const uint64_t shots = g_memcheck ? 256 : 4096;
    double th[NPAR] = {0.6, -0.4, 1.3}, mt[NOBS], vt[NOBS], mt2[NOBS], vt2[NOBS], mx[NOBS], worst_z = 0;
    int k, nobs_cmp = 0, nout = 0, det_ok = 1;
    mock_t m; mock_init(&m, 6, 1);
    dev_build(&g_dev, 6, 0);
    for (k = 0; k < ncf; ++k) {
        hyq_sim_options o; hyq_backend *bt, *bt2, *bx; hyq_circuit c; int j, s1, s2, s3; uint32_t fl = 0;
        if (g_memcheck && k > 2) break;
        hyq_sim_options_init(&o);
        o.noise_order = cf[k].order; o.two_q_noise_model = cf[k].model; o.twirl_samples = cf[k].ts; o.analytic_shots = cf[k].analytic;
        m.twirl = cf[k].tw;
        build_obs(5, cf[k].qwc);
        o.method = HYQ_SIM_TRAJECTORIES; bt = gpu_noisy(&o, &m); bt2 = gpu_noisy(&o, &m);
        o.method = HYQ_SIM_SUPEROP_2N; o.analytic_shots = 0; bx = cpu_noisy(&o, &m);
        CHECK(bt && bt2 && bx, "traj ctors cfg %d", k);
        if (!bt || !bt2 || !bx) continue;
        c.id = 8100 + (uint64_t)k; c.nqubits = 5; c.nparams = NPAR; c.ops = ops; c.nops = rand_circ(ops, 16, 5, 0);
        s1 = run_avg(bt, &c, NULL, th, 3, shots, 17, mt, vt, NOBS, &fl);
        s2 = run_avg(bt2, &c, NULL, th, 3, shots, 17, mt2, vt2, NOBS, NULL);
        s3 = run_avg(bx, &c, NULL, th, 3, 0, 17, mx, NULL, NOBS, NULL);
        CHECK(s1 == 0 && s2 == 0 && s3 == 0, "traj cfg %d: %d %d %d (%s)", k, s1, s2, s3, bt->error(bt->self));
        if (s1 || s2 || s3) { bt->destroy(bt->self); bt2->destroy(bt2->self); bx->destroy(bx->self); continue; }
        if (memcmp(mt, mt2, sizeof(mt)) || memcmp(vt, vt2, sizeof(vt))) det_ok = 0;
        CHECK(!memcmp(mt, mt2, sizeof(mt)) && !memcmp(vt, vt2, sizeof(vt)), "traj cfg %d: two GPU backends differ", k);
        s2 = run_avg(bt, &c, NULL, th, 3, shots, 17, mt2, vt2, NOBS, NULL);
        CHECK(s2 == 0 && !memcmp(mt, mt2, sizeof(mt)), "traj cfg %d: repeat differs", k);
        CHECK(((fl & HYQ_FLAG_SYNTHETIC_SHOTS) != 0) == (!cf[k].qwc || cf[k].analytic), "traj cfg %d honesty flag 0x%x", k, fl);
        for (j = 0; j < NOBS; ++j) {
            /* sigma floored at 1e-9: a constant observable (identity term) has a rounding-residue sample variance */
            const double sd = fmax(sqrt(vt[j]), 1e-9), z = fabs(mt[j] - mx[j]) / sd;
            ++nobs_cmp;
            if (z > worst_z) worst_z = z;
            if (z > 3.5) { ++nout; printf("  traj cfg %d obs %d: GPU %.6f +- %.2e vs exact %.6f (%.1f sigma)\n", k, j, mt[j], sd, mx[j], z); }
        }
        if (cf[k].qwc && !cf[k].analytic) {  /* outcome distribution: COUNTS vs the exact Walsh inversion of <Z_S> */
            size_t nk, i; int b;
            const int s4 = run_counts(bt, &c, th, 3, shots, 19, K1, C1, &nk);
            CHECK(s4 == 0, "traj counts %d", s4);
            /* only 4 Z-string qubits are in the Walsh set (obs 0..15 cover qubits 0..3): marginalize outcome bit 4 */
            if (!s4) {
                double q[16] = {0}; uint64_t tot = 0;
                for (i = 0; i < nk; ++i) { q[K1[i] & 15] += (double)C1[i]; tot += C1[i]; }
                CHECK(tot == shots, "traj counts total %llu", (unsigned long long)tot);
                for (b = 0; b < 16; ++b) {
                    int S; double pe = 0, ph = q[b] / (double)shots, sd;
                    for (S = 0; S < 16; ++S) pe += ((__builtin_popcount((unsigned)(S & b)) & 1) ? -1.0 : 1.0) * mx[S];
                    pe /= 16.0;
                    sd = sqrt(fmax(pe * (1 - pe), 1e-12) / (double)shots);
                    ++nobs_cmp;
                    if (fabs(ph - pe) / sd > worst_z) worst_z = fabs(ph - pe) / sd;
                    if (fabs(ph - pe) / sd > 3.5) { ++nout; printf("  traj cfg %d outcome %d: GPU %.6f vs exact %.6f (%.1f sigma)\n", k, b, ph, pe, fabs(ph - pe) / sd); }
                }
            }
        }
        bt->destroy(bt->self); bt2->destroy(bt2->self); bx->destroy(bx->self);
    }
    /* 3.5 sigma per comparison: allow the binomial tail of ~0.05% per comparison (at most 2 of ~300) */
    CHECK(nout <= 2, "TRAJECTORIES: %d of %d comparisons beyond 3.5 sigma", nout, nobs_cmp);
    printf("G3 TRAJECTORIES GPU (%llu shots) vs exact SUPEROP_2N: %d comparisons, worst %.2f sigma, %d beyond 3.5 sigma; "
           "deterministic across backends/repeats: %s\n", (unsigned long long)shots, nobs_cmp, worst_z, nout, det_ok ? "yes" : "NO");
    mock_free(&m);
}

/* batch-size independence: the same request under a VRAM budget that forces tiny batches is bitwise identical */
static void test_traj_batches(void) {
    static hyq_op ops[128];
    const int n = g_memcheck ? 8 : 14;
    const uint64_t shots = g_memcheck ? 64 : 600;
    double th[NPAR] = {0.2, 0.9, -1.1};
    hyq_sim_options o; hyq_backend *b; hyq_circuit c; size_t na, nb; int s1, s2;
    double ma[NOBS], mb[NOBS], va[NOBS], vb[NOBS];
    mock_t m; mock_init(&m, n, 0);
    dev_build(&g_dev, n, 0);
    hyq_sim_options_init(&o); o.method = HYQ_SIM_TRAJECTORIES; o.noise_order = HYQ_NOISE_DIRECT_PTM;
    m.twirl = 0;
    b = gpu_noisy(&o, &m);
    CHECK(b != NULL, "batch ctor");
    if (!b) { mock_free(&m); return; }
    c.id = 8800; c.nqubits = n; c.nparams = NPAR; c.ops = ops; c.nops = rand_circ(ops, 4 * n, n, 0);
    s1 = run_counts(b, &c, th, 1, shots, 5, K1, C1, &na);
    /* budget for a handful of trajectory slots (2^n * 16 B each) + 1 MiB of tables + the 128 MiB reserve */
    hyq_gpu__set_vram_limit_for_test(b, (128ull << 20) + 4 * (16ull << n) + (1ull << 20));
    s2 = run_counts(b, &c, th, 1, shots, 5, K2, C2, &nb);
    CHECK(s1 == 0 && s2 == 0, "batch runs %d %d (%s)", s1, s2, b->error(b->self));
    CHECK(s1 || s2 || (na == nb && !memcmp(K1, K2, na * 8) && !memcmp(C1, C2, na * 8)), "TRAJECTORIES counts depend on the batch size");
    build_obs(n, 0);
    hyq_gpu__set_vram_limit_for_test(b, 0);
    s1 = run_avg(b, &c, NULL, th, 1, shots, 6, ma, va, NOBS, NULL);
    hyq_gpu__set_vram_limit_for_test(b, (128ull << 20) + 4 * (16ull << n) + (1ull << 20));
    s2 = run_avg(b, &c, NULL, th, 1, shots, 6, mb, vb, NOBS, NULL);
    CHECK(s1 == 0 && s2 == 0 && !memcmp(ma, mb, sizeof(ma)) && !memcmp(va, vb, sizeof(va)), "TRAJECTORIES Bernoulli means depend on the batch size (%d %d)", s1, s2);
    printf("G3 TRAJECTORIES %dQ x %llu shots: counts and non-QWC means bitwise identical with full batches and a few-slot VRAM budget\n", n, (unsigned long long)shots);
    b->destroy(b->self);
    mock_free(&m);
}

/* ------------------------------------------------------------------ G4: VRAM guard */
static void test_vram(void) {
    static hyq_op ops[128];
    double th[NPAR] = {0.3, 0.2, 0.1}, ma[NOBS], mb[NOBS];
    hyq_backend *b; hyq_circuit c; int s, i;
    /* (a) the test budget on each engine: E_MEMORY, readable message, then recovery with the identical result */
    {
        static const int methods[3] = {HYQ_SIM_NATIVE_SV, HYQ_SIM_PTM_PAULI, HYQ_SIM_SUPEROP_2N};
        static const int nq[3] = {20, 10, 9};
        for (i = 0; i < 3; ++i) {
            const int n = g_memcheck ? 6 : nq[i];
            b = hyq_sim_gpu_noiseless_new(methods[i], 0, 3);
            CHECK(b != NULL, "vram ctor");
            if (!b) continue;
            build_obs(n, 0);
            c.id = 9100 + (uint64_t)i; c.nqubits = n; c.nparams = NPAR; c.ops = ops; c.nops = rand_circ(ops, 30, n, i == 0);
            CHECK(hyq_gpu__set_vram_limit_for_test(b, 64ull << 20) == HYQ_OK, "set limit");
            s = run_avg(b, &c, NULL, th, 1, 0, 1, ma, NULL, NOBS, NULL);
            CHECK(s == HYQ_E_MEMORY && strstr(b->error(b->self), "HYQ_E_MEMORY"), "engine %d under a 64 MiB budget: %d (%s)", i, s, b->error(b->self));
            hyq_gpu__set_vram_limit_for_test(b, 0);
            s = run_avg(b, &c, NULL, th, 1, 0, 1, ma, NULL, NOBS, NULL);
            CHECK(s == 0, "engine %d recovery: %d (%s)", i, s, b->error(b->self));
            s = run_avg(b, &c, NULL, th, 1, 0, 1, mb, NULL, NOBS, NULL);
            CHECK(s == 0 && !memcmp(ma, mb, sizeof(ma)), "engine %d repeat after recovery", i);
            b->destroy(b->self);
        }
        {
            hyq_sim_options o; mock_t m; mock_init(&m, 8, 0); dev_build(&g_dev, 8, 0);
            hyq_sim_options_init(&o); o.method = HYQ_SIM_TRAJECTORIES;
            b = gpu_noisy(&o, &m);
            CHECK(b != NULL, "traj vram ctor");
            if (b) {
                build_obs(8, 1);
                c.id = 9200; c.nqubits = 8; c.nparams = NPAR; c.ops = ops; c.nops = rand_circ(ops, 20, 8, 0);
                hyq_gpu__set_vram_limit_for_test(b, 100ull << 20);
                s = run_avg(b, &c, NULL, th, 1, 64, 1, ma, NULL, NOBS, NULL);
                CHECK(s == HYQ_E_MEMORY && strstr(b->error(b->self), "HYQ_E_MEMORY"), "TRAJECTORIES under a 100 MiB budget: %d (%s)", s, b->error(b->self));
                hyq_gpu__set_vram_limit_for_test(b, 0);
                s = run_avg(b, &c, NULL, th, 1, 64, 1, ma, NULL, NOBS, NULL);
                CHECK(s == 0, "TRAJECTORIES recovery: %d (%s)", s, b->error(b->self));
                b->destroy(b->self);
            }
            mock_free(&m);
        }
        printf("G4 test VRAM budget: NATIVE_SV / PTM_PAULI / SUPEROP_2N / TRAJECTORIES -> HYQ_E_MEMORY (-6), then clean recovery\n");
    }
    if (g_memcheck) return;
    /* (b) live: 26Q statevectors (1 GiB each) until the device is full, then free one and retry */
    {
        hyq_backend **bs; int nb = 0, first_fail = -1, *rc, maxb; hyq_pauli zz; hyq_observable ob; double t0, t1, mean = 0;
        hyq_op gh[26]; hyq_item it; hyq_request rq; const hyq_reply *rp; hyq_gpu_info inf;
        /* polemos MEDIUM-01: enough slots to exhaust this device (1 GiB per 26Q state, + 3), not a fixed 8 */
        memset(&inf, 0, sizeof(inf));
        if (hyq_gpu_query(0, &inf) != HYQ_OK) { CHECK(0, "query for the live test"); return; }
        maxb = (int)(inf.free_vram_bytes >> 30) + 3;
        if (maxb > 64) {
            printf("G4 live: %.1f GiB free - live 26Q exhaustion skipped (> 60 GiB); the budget test above covers HYQ_E_MEMORY\n",
                   (double)inf.free_vram_bytes / 1073741824.0);
            return;
        }
        bs = calloc((size_t)maxb, sizeof(*bs)); rc = calloc((size_t)maxb, sizeof(*rc));
        if (!bs || !rc) { free(bs); free(rc); CHECK(0, "alloc"); return; }
        for (i = 0; i < 26; ++i) { memset(&gh[i], 0, sizeof(gh[i])); gh[i].gate = i ? HYQ_CX : HYQ_H; gh[i].q[0] = i ? i - 1 : 0; gh[i].q[1] = i; }
        c.id = 9300; c.nqubits = 26; c.nparams = 0; c.ops = gh; c.nops = 26;
        zz.x = 0; zz.z = 1ull | (1ull << 25); zz.coeff = 1.0; ob.nterms = 1; ob.terms = &zz;
        memset(&it, 0, sizeof(it)); memset(&rq, 0, sizeof(rq));
        it.circuit = &c; it.kind = HYQ_AVERAGES; it.fold = 1; it.nobs = 1; it.obs = &ob;
        rq.id = 1; rq.nitems = 1; rq.items = &it;
        for (i = 0; i < maxb; ++i) {
            bs[i] = hyq_sim_gpu_noiseless_new(HYQ_SIM_NATIVE_SV, 0, 1);
            if (!bs[i]) break;
            ++nb;
            t0 = now_s();
            rc[i] = bs[i]->run(bs[i]->self, &rq, &rp);
            t1 = now_s();
            if (rc[i] == 0) { mean = rp->results[0].mean[0]; if (i == 0) printf("G4 live 26Q GHZ on the GPU: <Z0 Z25> = %.12f in %.3f s (cold)\n", mean, t1 - t0); }
            if (rc[i] < 0) { first_fail = i; break; }
            CHECK(fabs(mean - 1.0) < 1e-10, "26Q GHZ <Z0 Z25> = %.15f", mean);
        }
        CHECK(first_fail >= 1 && rc[first_fail] == HYQ_E_MEMORY && strstr(bs[first_fail]->error(bs[first_fail]->self), "HYQ_E_MEMORY"),
              "live 26Q: expected HYQ_E_MEMORY after >= 1 resident state, got backend %d rc %d", first_fail, first_fail >= 0 ? rc[first_fail] : 0);
        if (first_fail >= 1) {
            printf("G4 live: %d resident 26Q states (1 GiB each), the next one -> %d: %s\n", first_fail, rc[first_fail], bs[first_fail]->error(bs[first_fail]->self));
            bs[0]->destroy(bs[0]->self); bs[0] = NULL;
            s = bs[first_fail]->run(bs[first_fail]->self, &rq, &rp);
            CHECK(s == 0 && fabs(rp->results[0].mean[0] - 1.0) < 1e-10, "live recovery after freeing one state: %d", s);
            if (s == 0) printf("G4 live recovery: freed one state, the failed backend now runs: <Z0 Z25> = %.12f\n", rp->results[0].mean[0]);
        }
        for (i = 0; i < nb; ++i) if (bs[i]) bs[i]->destroy(bs[i]->self);
        free(bs); free(rc);
    }
}

/* ------------------------------------------------------------------ R1: twirl instances must share act + layout */
typedef struct { mock_t m; int mode, have; uint64_t first; } vmock_t;  /* mode 1: extra active qubit, 2: layout swap */
static int vary_cb(void *self, const hyq_circuit *body, const hyq_circuit *tail, int32_t fold, uint64_t inst, const hyq_native **out) {
    vmock_t *v = (vmock_t *)self;
    const int s = mock_cb(&v->m, body, tail, fold, inst, out);
    if (s < 0 || !v->mode) return s;
    if (!v->have) { v->have = 1; v->first = inst; }
    if (inst == v->first) return s;
    if (v->mode == 1) {  /* a gate on a physical qubit the circuit never touches: the active set grows by one */
        hyq_angle a[3]; const double one[3] = {1, 1, 1};
        memset(a, 0, sizeof(a)); a[0].param = a[1].param = a[2].param = -1;
        mock_emit(&v->m, HYQ_X, v->m.np - 1, -1, a, one, 0, 0u, 0.0);
        v->m.nat.nops = v->m.nops; v->m.nat.nangles = v->m.nang;
    } else {             /* same active qubits, logical qubits 0 and 1 swapped */
        const int32_t t = v->m.layout[0]; v->m.layout[0] = v->m.layout[1]; v->m.layout[1] = t;
    }
    return s;
}
static void test_twirl_shape(void) {
    static hyq_op ops[64];
    static const int methods[3] = {HYQ_SIM_PTM_PAULI, HYQ_SIM_SUPEROP_2N, HYQ_SIM_TRAJECTORIES};
    double th[NPAR] = {0.4, -0.3, 0.2}, ma[NOBS];
    hyq_circuit c; int mode, mi, gpu, s, rejected = 0, recovered = 0;
    vmock_t v;
    memset(&v, 0, sizeof(v));
    mock_init(&v.m, 5, 0); v.m.twirl = 1;
    dev_build(&g_dev, 5, 0);
    build_obs(4, 1);
    c.nqubits = 4; c.nparams = NPAR; c.ops = ops; c.nops = rand_circ(ops, 16, 4, 0);
    for (mode = 1; mode <= 2; ++mode)
        for (mi = 0; mi < 3; ++mi)
            for (gpu = 0; gpu < 2; ++gpu) {
                hyq_sim_options o; hyq_backend *b;
                hyq_sim_options_init(&o); o.method = methods[mi]; o.twirl_samples = 2; o.cp_policy = HYQ_CP_CLIP_AER;
                b = gpu ? hyq_sim_gpu_noisy_new(&g_dev.hw, &o, vary_cb, &v, 0, 5) : hyq_sim_noisy_new(&g_dev.hw, &o, vary_cb, &v, 5);
                CHECK(b != NULL, "R1 ctor");
                if (!b) continue;
                v.mode = mode; v.have = 0;
                c.id = 9500 + (uint64_t)(100 * mode + 10 * mi + gpu);
                s = run_avg(b, &c, NULL, th, 1, methods[mi] == HYQ_SIM_TRAJECTORIES ? 64 : 0, 1, ma, NULL, NOBS, NULL);
                CHECK(s == HYQ_E_BACKEND && strstr(b->error(b->self), "twirl instances disagree"),
                      "R1 mode %d method %d %s: got %d (%s)", mode, methods[mi], gpu ? "GPU" : "CPU", s, b->error(b->self));
                rejected += s == HYQ_E_BACKEND;
                v.mode = 0; c.id += 50;  /* a fresh circuit id: the rejected plans stay cached under the old one */
                s = run_avg(b, &c, NULL, th, 1, methods[mi] == HYQ_SIM_TRAJECTORIES ? 64 : 0, 2, ma, NULL, NOBS, NULL);
                CHECK(s == 0, "R1 mode %d method %d %s: backend usable afterwards: %d (%s)", mode, methods[mi], gpu ? "GPU" : "CPU", s, b->error(b->self));
                recovered += s == 0;
                b->destroy(b->self);
            }
    mock_free(&v.m);
    /* the device accumulator on its own: a sample must continue the open sum, else HYQ_E_ARG before any kernel */
    {
        hyq_gpu_ctx *g = NULL; int32_t ps = 0; int ok = 0, nchk = 0;
        if (hyq_gpu_ctx_create(0, &g) != HYQ_OK || !g) { CHECK(0, "R1 ctx"); return; }
#define ACC(expect, ...) do { ++nchk; s = (__VA_ARGS__); ok += s == (expect); CHECK(s == (expect), "R1 accumulator step %d: %d (%s)", nchk, s, hyq_gpu_ctx_error(g)); } while (0)
        /* PTM 3Q sample 0, then a 4Q "sample 1": the old code added 4^4 doubles into a 4^3-double accumulator */
        ACC(HYQ_OK, hyq_gpu_ptm_run(g, 3, NULL, 0, NULL, 0, &ps)); ACC(HYQ_OK, hyq_gpu_accumulate(g, 0, 2));
        ACC(HYQ_OK, hyq_gpu_ptm_run(g, 4, NULL, 0, NULL, 0, &ps)); ACC(HYQ_E_ARG, hyq_gpu_accumulate(g, 1, 2));
        /* sample 1 with no open sum (the failure above closed it) */
        ACC(HYQ_OK, hyq_gpu_ptm_run(g, 3, NULL, 0, NULL, 0, &ps)); ACC(HYQ_E_ARG, hyq_gpu_accumulate(g, 1, 2));
        /* engine switch PTM -> SUPEROP inside a sum, and a sample-count change */
        ACC(HYQ_OK, hyq_gpu_ptm_run(g, 3, NULL, 0, NULL, 0, &ps)); ACC(HYQ_OK, hyq_gpu_accumulate(g, 0, 3));
        ACC(HYQ_OK, hyq_gpu_superop_run(g, 3, NULL, 0, NULL, NULL, NULL, 0, &ps)); ACC(HYQ_E_ARG, hyq_gpu_accumulate(g, 1, 3));
        ACC(HYQ_OK, hyq_gpu_superop_run(g, 2, NULL, 0, NULL, NULL, NULL, 0, &ps)); ACC(HYQ_OK, hyq_gpu_accumulate(g, 0, 3));
        ACC(HYQ_OK, hyq_gpu_superop_run(g, 2, NULL, 0, NULL, NULL, NULL, 0, &ps)); ACC(HYQ_E_ARG, hyq_gpu_accumulate(g, 1, 4));
        /* skipped sample (0 then 2) */
        ACC(HYQ_OK, hyq_gpu_superop_run(g, 2, NULL, 0, NULL, NULL, NULL, 0, &ps)); ACC(HYQ_OK, hyq_gpu_accumulate(g, 0, 3));
        ACC(HYQ_OK, hyq_gpu_superop_run(g, 2, NULL, 0, NULL, NULL, NULL, 0, &ps)); ACC(HYQ_E_ARG, hyq_gpu_accumulate(g, 2, 3));
        /* a well-formed 3-sample sum still works afterwards: mean of three |0><0| states is |0><0| */
        ACC(HYQ_OK, hyq_gpu_superop_run(g, 2, NULL, 0, NULL, NULL, NULL, 0, &ps)); ACC(HYQ_OK, hyq_gpu_accumulate(g, 0, 3));
        ACC(HYQ_OK, hyq_gpu_superop_run(g, 2, NULL, 0, NULL, NULL, NULL, 0, &ps)); ACC(HYQ_OK, hyq_gpu_accumulate(g, 1, 3));
        ACC(HYQ_OK, hyq_gpu_superop_run(g, 2, NULL, 0, NULL, NULL, NULL, 0, &ps)); ACC(HYQ_OK, hyq_gpu_accumulate(g, 2, 3));
        {
            double z = 0; ACC(HYQ_OK, hyq_gpu_expect(g, 0, 1, &z));
            CHECK(fabs(z - 1.0) < 1e-15, "R1 accumulated |0><0|: <Z0> = %.17g", z);
        }
#undef ACC
        hyq_gpu_ctx_destroy(g);
        printf("R1 twirl shape guard: %d/12 varying-act/layout runs -> HYQ_E_BACKEND (GPU + CPU x PTM/SUPEROP/TRAJ), %d/12 usable after; "
               "device accumulator %d/%d steps as expected\n", rejected, recovered, ok, nchk);
    }
}

int main(int argc, char **argv) {
    double t0 = now_s();
    if (argc > 1 && !strcmp(argv[1], "memcheck")) g_memcheck = 1;
    if (test_probe()) {
        test_noiseless();
        test_noisy_sweep();
        test_noisy_large();
        test_traj();
        test_traj_batches();
        test_twirl_shape();
        test_vram();
    }
    printf("test_gpu%s: %ld checks, %d failures (%.1f s)\n", g_memcheck ? " [memcheck sizes]" : "", g_checks, g_fail, now_s() - t0);
    return g_fail ? 1 : 0;
}
