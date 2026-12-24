/* sim/tests/test_sim.c - r003 kill gate for libhyq_sim (C99, through the frozen ABI only); r013 adds the
   HYQ_SIM_SUPEROP_2N gates (test_superop_*; performance gates live in bench_superop.c).
   A mock hyq_compile_fn (no compile/ dependency) maps logical gates 1:1 onto a permuted physical layout,
   folds contiguously, and tags idles / DD / TWIRL_2Q so PTM_PAULI can be checked against DENSITY_MAT. */
#include "hyq/sim.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int hyq_sim__debug_counts(const hyq_backend *b, int32_t out[4]); /* test-only hook in libhyq_sim */

#define PI 3.14159265358979323846
#define NP 5   /* physical qubits */
#define NL 4   /* logical qubits */
#define NPAR 3

static int g_fail = 0; static long g_checks = 0;
#define CHECK(c, ...) do { ++g_checks; if (!(c)) { ++g_fail; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint64_t rs = 0x9e3779b97f4a7c15ULL;
static uint64_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }
static double urand(void) { return (double)(rnd() >> 11) / 9007199254740992.0; }
static int irand(int n) { return (int)(rnd() % (uint64_t)n); }

/* ------------------------------------------------------------------ mock compiler */
typedef struct {
    int perm[NP], twirl, f1q, vrz, calls;
    uint64_t last_inst;
    size_t cap;
    int32_t *gate, *q0, *q1, *ab, *ptr, *idx, layout[NP];
    uint32_t *fl;
    double *idle, *coef, *off;
    size_t nops; int32_t nang, nterm;
    hyq_native nat;
} mock_t;

static void mock_init(mock_t *m) {
    int i;
    memset(m, 0, sizeof(*m));
    m->cap = 8192;
    m->gate = malloc(m->cap * sizeof(int32_t)); m->q0 = malloc(m->cap * sizeof(int32_t)); m->q1 = malloc(m->cap * sizeof(int32_t));
    m->ab = malloc(m->cap * sizeof(int32_t)); m->fl = malloc(m->cap * sizeof(uint32_t)); m->idle = malloc(2 * m->cap * sizeof(double));
    m->ptr = malloc((3 * m->cap + 1) * sizeof(int32_t)); m->idx = malloc(3 * m->cap * sizeof(int32_t));
    m->coef = malloc(3 * m->cap * sizeof(double)); m->off = malloc(3 * m->cap * sizeof(double));
    for (i = 0; i < NP; ++i) m->perm[i] = (i * 3 + 2) % NP; /* logical k -> physical perm[k] */
    m->f1q = 1; m->vrz = 1;
}
static void mock_free(mock_t *m) {
    free(m->gate); free(m->q0); free(m->q1); free(m->ab); free(m->fl); free(m->idle); free(m->ptr); free(m->idx); free(m->coef); free(m->off);
}
static int is2q(int32_t g) { return g == HYQ_CX || g == HYQ_CZ || g == HYQ_ECR || g == HYQ_SWAP || g == HYQ_RZZ; }
static int nang(int32_t g) { return g == HYQ_U3 ? 3 : g == HYQ_PRX ? 2 : (g == HYQ_RX || g == HYQ_RY || g == HYQ_RZ || g == HYQ_RZZ) ? 1 : 0; }

static void mock_emit(mock_t *m, int32_t g, int32_t q0, int32_t q1, const hyq_angle *a, double sgn[3], int perm3, uint32_t fl, double idl) {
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
    mock_t *m = (mock_t *)self; int pass; size_t i; int r;
    m->nops = 0; m->nang = 0; m->nterm = 0; m->ptr[0] = 0; m->calls++; m->last_inst = inst;
    for (pass = 0; pass < 2; ++pass) {
        const hyq_circuit *c = pass ? tail : body;
        if (!c) continue;
        for (i = 0; i < c->nops; ++i) {
            const hyq_op *o = &c->ops[i];
            int32_t g = o->gate, q0 = m->perm[o->q[0]], q1 = is2q(g) ? m->perm[o->q[1]] : -1;
            double one[3] = {1, 1, 1}, neg[3] = {-1, -1, -1}, prxs[3] = {-1, 1, 1};
            uint32_t fl = (m->twirl && is2q(g) && g != HYQ_RZZ) ? HYQ_OP_FLAG_TWIRL_2Q : 0u;
            double idl = 0.25 * (double)((i * 7 + 3 + (size_t)pass) % 5);
            int foldable = is2q(g) || (m->f1q && !(g == HYQ_RZ && m->vrz));
            if (g == HYQ_PAULI_ROT) return HYQ_E_UNSUPPORTED;
            mock_emit(m, g, q0, q1, o->a, one, 0, fl | ((i % 3 == 1) ? HYQ_OP_FLAG_DD_PULSE : 0u), idl);
            if (fold > 1 && foldable)
                for (r = 0; r < (fold - 1) / 2; ++r) {
                    /* inverse */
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
    {
        int k;
        for (k = 0; k < body->nqubits; ++k) m->layout[k] = m->perm[k];
        m->nat.nphysical = NP; m->nat.nlogical = body->nqubits; m->nat.nparams = body->nparams; m->nat.nangles = m->nang;
        m->nat.nops = m->nops; m->nat.gate = m->gate; m->nat.q0 = m->q0; m->nat.q1 = m->q1; m->nat.ang_base = m->ab;
        m->nat.op_flags = m->fl; m->nat.idle_before = m->idle; m->nat.ptr = m->ptr; m->nat.idx = m->idx; m->nat.coef = m->coef;
        m->nat.off = m->off; m->nat.layout = m->layout;
    }
    *out = &m->nat;
    return HYQ_OK;
}

/* ------------------------------------------------------------------ hardware */
typedef struct {
    double T1[NP], T2[NP], T2s[NP], eps1[NP], t1[NP], ru[NP], rd[NP], f[NP], eps2[16], t2[16], g1[NP * 16], g2[16 * 256];
    int32_t pairs[32];
    hyq_hardware hw;
} dev5_t;

static void ptm_mul4(const double *a, const double *b, double *r) { int i, j, k; for (i = 0; i < 4; ++i) for (j = 0; j < 4; ++j) { double s = 0; for (k = 0; k < 4; ++k) s += a[i * 4 + k] * b[k * 4 + j]; r[i * 4 + j] = s; } }
/* CPTP 1Q PTM: Z-rotation(phi) * amplitude damping(gamma) * depol(lam) */
static void gst1(double *R, double gam, double lam, double phi) {
    double AD[16] = {0}, D[16] = {0}, Z[16] = {0}, T[16];
    AD[0] = 1; AD[5] = sqrt(1 - gam); AD[10] = sqrt(1 - gam); AD[12] = gam; AD[15] = 1 - gam;
    D[0] = 1; D[5] = D[10] = D[15] = lam;
    Z[0] = 1; Z[15] = 1; Z[5] = cos(phi); Z[6] = -sin(phi); Z[9] = sin(phi); Z[10] = cos(phi);
    ptm_mul4(AD, D, T); ptm_mul4(Z, T, R);
}

static void dev_build(dev5_t *d, int subfloor) {
    int i, j, e = 0;
    memset(d, 0, sizeof(*d));
    for (i = 0; i < NP; ++i) {
        d->T1[i] = 20.0 + 7.0 * i; d->T2[i] = 1.4 * d->T1[i] - 3.0 * i; d->T2s[i] = 0.6 * d->T2[i];
        d->t1[i] = 0.4 + 0.05 * i; d->eps1[i] = 1.0e-2 + 1e-3 * i;
        d->ru[i] = 0.01 + 0.006 * i; d->rd[i] = 0.03 - 0.004 * i; d->f[i] = 4.8 + 0.1 * i;
        gst1(&d->g1[16 * i], 0.01 + 0.003 * i, 0.985 - 0.002 * i, 0.03 * (i + 1));
    }
    if (subfloor) { d->eps1[1] = 1e-5; d->eps1[4] = 2e-5; }
    for (i = 0; i < NP; ++i) for (j = i + 1; j < NP; ++j) {
        double A[16], B[16]; int a, b;
        if ((i + j) & 1) { d->pairs[2 * e] = j; d->pairs[2 * e + 1] = i; } else { d->pairs[2 * e] = i; d->pairs[2 * e + 1] = j; }
        d->t2[e] = 1.5 + 0.1 * e; d->eps2[e] = 0.09 + 0.004 * e;
        if (subfloor && e == 3) d->eps2[e] = 1e-4;
        gst1(A, 0.02 + 0.002 * e, 0.97, 0.05); gst1(B, 0.015, 0.96 - 0.002 * e, -0.04);
        for (a = 0; a < 16; ++a) for (b = 0; b < 16; ++b) {
            double v = A[(a & 3) * 4 + (b & 3)] * B[(a >> 2) * 4 + (b >> 2)];
            if (a == b && a != 0) v *= 0.95; /* extra correlated depolarizing (diagonal), CP */
            else if (a != 0) v *= 0.95;
            d->g2[256 * e + a * 16 + b] = v;
        }
        ++e;
    }
    snprintf(d->hw.device_name, sizeof(d->hw.device_name), "synthetic_full5");
    d->hw.nqubits = NP; d->hw.npairs = e; d->hw.native_mask = 0x1ffffu; d->hw.virtual_rz = 1;
    d->hw.temperature_k = 0.06; d->hw.freq_ghz = d->f;
    d->hw.T1 = d->T1; d->hw.T2 = d->T2; d->hw.T2star = d->T2s; d->hw.eps1 = d->eps1; d->hw.t1 = d->t1;
    d->hw.ro_u = d->ru; d->hw.ro_d = d->rd; d->hw.pairs = d->pairs; d->hw.eps2 = d->eps2; d->hw.t2 = d->t2;
    d->hw.gst_ptm1 = d->g1; d->hw.gst_ptm2 = d->g2;
}

/* ------------------------------------------------------------------ circuits & observables */
static hyq_angle ang(int32_t p, double sc, double sh) { hyq_angle a; a.param = p; a.reserved = 0; a.scale = sc; a.shift = sh; return a; }
static hyq_angle rang(void) { int p = irand(NPAR + 1) - 1; return ang(p, p >= 0 ? urand() * 3 - 1.5 : 0, urand() * 2 * PI - PI); }
static size_t rand_circ(hyq_op *ops, int depth, int nq, int allow_prot) {
    size_t n = 0; int i;
    for (i = 0; i < depth; ++i) {
        hyq_op o; int32_t g = irand(allow_prot ? 18 : 17), a = irand(nq), b = (a + 1 + irand(nq - 1)) % nq;
        memset(&o, 0, sizeof(o));
        o.gate = g; o.q[0] = a; o.q[1] = is2q(g) ? b : 0;
        o.a[0] = rang(); o.a[1] = rang(); o.a[2] = rang();
        if (g == HYQ_PAULI_ROT) { do { o.x = rnd() & ((1u << nq) - 1); o.z = rnd() & ((1u << nq) - 1); } while (!(o.x | o.z)); }
        ops[n++] = o;
    }
    return n;
}

#define NOBS (16 + 14)
static hyq_pauli g_terms[NOBS][2];
static hyq_observable g_obs[NOBS];
static void build_obs(int nq) {
    int j;
    for (j = 0; j < (1 << nq) && j < 16; ++j) { g_terms[j][0].x = 0; g_terms[j][0].z = (uint64_t)j; g_terms[j][0].coeff = 1.0; g_obs[j].nterms = 1; g_obs[j].terms = g_terms[j]; }
    for (; j < NOBS; ++j) {
        g_terms[j][0].x = rnd() & ((1u << nq) - 1); g_terms[j][0].z = rnd() & ((1u << nq) - 1); g_terms[j][0].coeff = urand() * 2 - 1;
        g_terms[j][1].x = 0; g_terms[j][1].z = rnd() & ((1u << nq) - 1); g_terms[j][1].coeff = 0.5;
        g_obs[j].nterms = 2; g_obs[j].terms = g_terms[j];
    }
}

static int run_avg(hyq_backend *b, const hyq_circuit *c, const hyq_circuit *tail, const double *th, int32_t fold, uint64_t shots, double *mean, size_t nobs, uint32_t *flags) {
    hyq_item it; hyq_request rq; const hyq_reply *rp = NULL; int s; size_t j;
    memset(&it, 0, sizeof(it)); memset(&rq, 0, sizeof(rq));
    it.circuit = c; it.theta = th; it.tail = tail; it.kind = HYQ_AVERAGES; it.fold = fold; it.shots = shots; it.nobs = nobs; it.obs = g_obs;
    rq.id = 11; rq.nitems = 1; rq.items = &it;
    s = b->run(b->self, &rq, &rp);
    if (s < 0) return s;
    if (rp->results[0].status < 0) return rp->results[0].status;
    for (j = 0; j < nobs; ++j) mean[j] = rp->results[0].mean[j];
    if (flags) *flags = rp->results[0].flags;
    return 0;
}

/* ------------------------------------------------------------------ chi-square p-value (regularized upper gamma) */
static double gammq(double a, double x) {
    double gln = lgamma(a);
    if (x < a + 1) { double ap = a, sum = 1.0 / a, del = sum; int n; for (n = 0; n < 1000; ++n) { ap += 1; del *= x / ap; sum += del; if (fabs(del) < fabs(sum) * 1e-15) break; }
        return 1.0 - sum * exp(-x + a * log(x) - gln); }
    { double b = x + 1 - a, c = 1e300, d = 1 / b, h = d; int i; for (i = 1; i < 1000; ++i) { double an = -i * (i - a), del; b += 2; d = an * d + b; if (fabs(d) < 1e-300) d = 1e-300; c = b + an / c; if (fabs(c) < 1e-300) c = 1e-300; d = 1 / d; del = d * c; h *= del; if (fabs(del - 1) < 1e-15) break; }
      return exp(-x + a * log(x) - gln) * h; }
}
static double chi2_p(const double *p, const uint64_t *keys, const uint64_t *cnt, size_t nk, size_t L, uint64_t shots) {
    double *obs = calloc(L, sizeof(double)), chi = 0, eo = 0, oo = 0; size_t i; int dof = -1;
    for (i = 0; i < nk; ++i) obs[keys[i]] = (double)cnt[i];
    for (i = 0; i < L; ++i) {
        double e = p[i] * (double)shots;
        if (e >= 5) { chi += (obs[i] - e) * (obs[i] - e) / e; ++dof; }
        else { eo += e; oo += obs[i]; }
    }
    if (eo >= 5) { chi += (oo - eo) * (oo - eo) / eo; ++dof; }
    free(obs);
    return dof > 0 ? gammq(dof / 2.0, chi / 2.0) : 1.0;
}

/* ------------------------------------------------------------------ tests */
static void test_parity_sweep(void) {
    static const int orders[3] = {HYQ_NOISE_DEPOL_FIRST, HYQ_NOISE_THERMAL_FIRST, HYQ_NOISE_DIRECT_PTM};
    static const int models[2] = {HYQ_2Q_CORRELATED_DEPOL, HYQ_2Q_LOCAL_DEPOL};
    static const int cps[2] = {HYQ_CP_CLIP_AER, HYQ_CP_RESCALE_TIME};
    static const int folds[3] = {1, 3, 5};
    dev5_t d; mock_t m; hyq_op ops[64]; hyq_circuit c; double th[NPAR] = {0.37, -1.2, 2.05};
    double mp[NOBS], md[NOBS], worst = 0; int oi, mi, ci, ov, fi, tw, ncfg = 0, sub;
    mock_init(&m); build_obs(NL);
    for (sub = 0; sub < 2; ++sub) {
        dev_build(&d, sub);
        for (oi = 0; oi < 3; ++oi) for (mi = 0; mi < 2; ++mi) for (ci = 0; ci < 2; ++ci) for (ov = 0; ov < 3; ++ov) for (tw = 0; tw < 2; ++tw) {
            hyq_sim_options o; hyq_backend *bp, *bd; int32_t k2[3] = {0, 0, 0};
            if (oi == 2 && (mi || ci)) continue; /* DIRECT_PTM ignores 2Q model and CP policy */
            hyq_sim_options_init(&o);
            o.noise_order = orders[oi]; o.two_q_noise_model = models[mi]; o.cp_policy = cps[ci];
            o.overrot_axis = ov; o.overrot_angle_rad = ov ? 0.07 : 0.0;
            o.cache_block_qubits = (ncfg % 3 == 0) ? 2 : 6; o.fuse_superops = (ncfg % 7 == 3) ? 0 : 1;
            m.twirl = tw;
            o.method = HYQ_SIM_PTM_PAULI; bp = hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 5);
            o.method = HYQ_SIM_DENSITY_MAT; bd = hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 5);
            CHECK(bp && bd, "noisy_new cfg %d", ncfg);
            if (!bp || !bd) continue;
            ++ncfg;
            if (sub && ov && o.cp_policy == HYQ_CP_RESCALE_TIME && oi < 2) {
                /* over-rotation alone exceeds the sub-floor eps: time rescaling cannot reach it -> sticky -7 by contract */
                c.id = 1; c.nqubits = NL; c.nparams = NPAR; c.ops = ops; c.nops = rand_circ(ops, 2, NL, 0);
                CHECK(run_avg(bp, &c, NULL, th, 1, 0, mp, NOBS, NULL) == HYQ_E_CALIBRATION && strstr(bp->error(bp->self), "unreachable"), "RESCALE+overrot sub-floor must be -7");
                bp->destroy(bp->self); bd->destroy(bd->self);
                continue;
            }
            c.id = 900 + (uint64_t)ncfg; c.nqubits = NL; c.nparams = NPAR; c.ops = ops; c.nops = rand_circ(ops, 14, NL, 0);
            for (fi = 0; fi < 3; ++fi) {
                int s1 = run_avg(bp, &c, NULL, th, folds[fi], 0, mp, NOBS, NULL), s2, j; int32_t dc[4];
                hyq_sim__debug_counts(bp, dc); k2[fi] = dc[1];
                s2 = run_avg(bd, &c, NULL, th, folds[fi], 0, md, NOBS, NULL);
                CHECK(s1 == 0 && s2 == 0, "run cfg %d fold %d: %d %d (%s | %s)", ncfg, folds[fi], s1, s2, bp->error(bp->self), bd->error(bd->self));
                if (s1 || s2) continue;
                for (j = 0; j < NOBS; ++j) {
                    double e = fabs(mp[j] - md[j]);
                    if (e > worst) worst = e;
                    CHECK(e <= 1e-12, "PTM vs DM |d|=%.3e obs %d order=%d 2q=%d cp=%d ovr=%d tw=%d fold=%d", e, j, o.noise_order, o.two_q_noise_model, o.cp_policy, ov, tw, folds[fi]);
                }
            }
            if (tw && o.fuse_superops) CHECK(k2[0] == k2[1] && k2[1] == k2[2], "fused kind=2 count differs across fold: %d %d %d", k2[0], k2[1], k2[2]);
            bp->destroy(bp->self); bd->destroy(bd->self);
        }
    }
    printf("parity sweep: %d noise configs x fold{1,3,5} x %d observables, worst |PTM-DM| = %.3e\n", ncfg, NOBS, worst);
    mock_free(&m);
}

static void test_fused_counts(void) {
    dev5_t d; mock_t m; hyq_op ops[64]; hyq_circuit c; double th[NPAR] = {0.1, 0.2, 0.3}, mp[NOBS];
    hyq_sim_options o; hyq_backend *b; int fi; int32_t dc[3][4];
    static const int folds[3] = {1, 3, 5};
    mock_init(&m); m.twirl = 1; dev_build(&d, 0); build_obs(NL);
    hyq_sim_options_init(&o); o.cp_policy = HYQ_CP_CLIP_AER;
    b = hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 1);
    c.id = 77; c.nqubits = NL; c.nparams = NPAR; c.ops = ops; c.nops = 0;
    ops[c.nops++] = (hyq_op){HYQ_H, {0, 0}, 0, {ang(-1, 0, 0), ang(-1, 0, 0), ang(-1, 0, 0)}, 0, 0};
    ops[c.nops++] = (hyq_op){HYQ_CX, {0, 1}, 0, {ang(-1, 0, 0), ang(-1, 0, 0), ang(-1, 0, 0)}, 0, 0};
    ops[c.nops++] = (hyq_op){HYQ_RZ, {1, 0}, 0, {ang(0, 1.0, 0.1), ang(-1, 0, 0), ang(-1, 0, 0)}, 0, 0};
    ops[c.nops++] = (hyq_op){HYQ_ECR, {1, 2}, 0, {ang(-1, 0, 0), ang(-1, 0, 0), ang(-1, 0, 0)}, 0, 0};
    ops[c.nops++] = (hyq_op){HYQ_CZ, {2, 3}, 0, {ang(-1, 0, 0), ang(-1, 0, 0), ang(-1, 0, 0)}, 0, 0};
    ops[c.nops++] = (hyq_op){HYQ_SX, {3, 0}, 0, {ang(-1, 0, 0), ang(-1, 0, 0), ang(-1, 0, 0)}, 0, 0};
    ops[c.nops++] = (hyq_op){HYQ_CX, {3, 0}, 0, {ang(-1, 0, 0), ang(-1, 0, 0), ang(-1, 0, 0)}, 0, 0};
    for (fi = 0; fi < 3; ++fi) {
        CHECK(run_avg(b, &c, NULL, th, folds[fi], 0, mp, NOBS, NULL) == 0, "fused run");
        hyq_sim__debug_counts(b, dc[fi]);
        printf("fused ops fold=%d: kind1=%d kind2=%d kind3=%d passes=%d (native ops %zu)\n", folds[fi], dc[fi][0], dc[fi][1], dc[fi][2], dc[fi][3], m.nops);
    }
    CHECK(dc[0][1] == 4 && dc[1][1] == 4 && dc[2][1] == 4, "expected 4 fused kind=2 ops at every fold");
    b->destroy(b->self); mock_free(&m);
}

static void test_noiseless_vs_ref(void) {
    hyq_backend *ref = hyq_ref_statevector_new(1), *sv = hyq_sim_noiseless_new(HYQ_SIM_NATIVE_SV, 0, 1);
    hyq_backend *pt = hyq_sim_noiseless_new(HYQ_SIM_PTM_PAULI, 0, 1), *dm = hyq_sim_noiseless_new(HYQ_SIM_DENSITY_MAT, 0, 1);
    hyq_op ops[128]; hyq_circuit c; double th[NPAR] = {0.4, -0.8, 1.9}; int rep; double wsv = 0, wobs = 0;
    for (rep = 0; rep < 40; ++rep) {
        int nq = 2 + rep % 6; hyq_item it; hyq_request rq; const hyq_reply *r1, *r2; size_t k;
        double a[NOBS], b1[NOBS], b2[NOBS], b3[NOBS];
        c.id = 5000 + (uint64_t)rep; c.nqubits = nq; c.nparams = NPAR; c.ops = ops; c.nops = rand_circ(ops, 30, nq, 1);
        memset(&it, 0, sizeof(it)); memset(&rq, 0, sizeof(rq));
        it.circuit = &c; it.theta = th; it.kind = HYQ_EXACT_STATE; it.fold = 1; rq.id = 3; rq.nitems = 1; rq.items = &it;
        CHECK(ref->run(ref->self, &rq, &r1) == 0, "ref exact");
        {
            double *sref = malloc(sizeof(double) * 2 << nq);
            memcpy(sref, r1->results[0].state, sizeof(double) * 2 << nq);
            CHECK(sv->run(sv->self, &rq, &r2) == 0 && (r2->results[0].flags & HYQ_FLAG_EXACT), "sv exact: %s", sv->error(sv->self));
            for (k = 0; k < (size_t)2 << nq; ++k) { double e = fabs(sref[k] - r2->results[0].state[k]); if (e > wsv) wsv = e; }
            free(sref);
        }
        build_obs(nq < 4 ? nq : 4);
        if (nq < 4) continue;
        CHECK(run_avg(ref, &c, NULL, th, 1, 0, a, NOBS, NULL) == 0, "ref avg");
        CHECK(run_avg(sv, &c, NULL, th, 1, 0, b1, NOBS, NULL) == 0, "sv avg");
        CHECK(run_avg(pt, &c, NULL, th, 3, 0, b2, NOBS, NULL) == 0, "ptm avg %s", pt->error(pt->self));
        CHECK(run_avg(dm, &c, NULL, th, 1, 0, b3, NOBS, NULL) == 0, "dm avg %s", dm->error(dm->self));
        for (k = 0; k < NOBS; ++k) {
            double e = fmax(fabs(a[k] - b1[k]), fmax(fabs(a[k] - b2[k]), fabs(a[k] - b3[k])));
            if (e > wobs) wobs = e;
        }
    }
    CHECK(wsv <= 1e-13, "NATIVE_SV vs ref_sim state err %.3e", wsv);
    CHECK(wobs <= 1e-12, "noiseless SV/PTM/DM vs ref_sim <P> err %.3e", wobs);
    printf("noiseless: NATIVE_SV vs ref_sim max |dpsi| = %.3e; SV/PTM/DM <P> vs ref = %.3e\n", wsv, wobs);
    ref->destroy(ref->self); sv->destroy(sv->self); pt->destroy(pt->self); dm->destroy(dm->self);
}

static void probs_from_dm(hyq_backend *dm, const hyq_circuit *c, const double *th, double *p /* 16 */) {
    double z[16]; int b, s;
    build_obs(NL);
    run_avg(dm, c, NULL, th, 1, 0, z, 16, NULL);
    for (b = 0; b < 16; ++b) { double acc = 0; for (s = 0; s < 16; ++s) acc += ((__builtin_popcount((unsigned)(s & b)) & 1) ? -1 : 1) * z[s]; p[b] = acc / 16; }
}

static void test_counts_chi2(void) {
    dev5_t d; mock_t m; hyq_op ops[64]; hyq_circuit c; double th[NPAR] = {0.9, 0.1, -0.6}, p[16];
    hyq_sim_options o; hyq_backend *bp, *bd, *ref, *sv; hyq_item it; hyq_request rq; const hyq_reply *rp; double pv;
    mock_init(&m); dev_build(&d, 0);
    hyq_sim_options_init(&o); o.cp_policy = HYQ_CP_CLIP_AER;
    bp = hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 42); o.method = HYQ_SIM_DENSITY_MAT; bd = hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 42);
    c.id = 31; c.nqubits = NL; c.nparams = NPAR; c.ops = ops; c.nops = rand_circ(ops, 12, NL, 0);
    probs_from_dm(bd, &c, th, p);
    memset(&it, 0, sizeof(it)); memset(&rq, 0, sizeof(rq));
    it.circuit = &c; it.theta = th; it.kind = HYQ_COUNTS; it.fold = 1; it.shots = 200000; rq.id = 99; rq.nitems = 1; rq.items = &it;
    CHECK(bp->run(bp->self, &rq, &rp) == 0, "ptm counts: %s", bp->error(bp->self));
    {
        uint64_t tot = 0; size_t k; int asc = 1;
        for (k = 0; k < rp->results[0].nkeys; ++k) { tot += rp->results[0].counts[k]; if (k && rp->results[0].keys[k] <= rp->results[0].keys[k - 1]) asc = 0; }
        CHECK(tot == it.shots && asc, "counts sum/ascending");
        pv = chi2_p(p, rp->results[0].keys, rp->results[0].counts, rp->results[0].nkeys, 16, it.shots);
        CHECK(pv > 1e-3, "PTM WHT COUNTS chi2 p=%.3e", pv);
        printf("WHT COUNTS (noisy PTM, 200k shots, readout on) vs DENSITY_MAT probs: chi2 p = %.3f\n", pv);
    }
    CHECK(bd->run(bd->self, &rq, &rp) == 0, "dm counts");
    pv = chi2_p(p, rp->results[0].keys, rp->results[0].counts, rp->results[0].nkeys, 16, it.shots);
    CHECK(pv > 1e-3, "DM COUNTS chi2 p=%.3e", pv);
    /* noiseless SV counts vs ref exact probabilities */
    ref = hyq_ref_statevector_new(2); sv = hyq_sim_noiseless_new(HYQ_SIM_NATIVE_SV, 0, 7);
    {
        hyq_op o2[64]; hyq_circuit c2; const hyq_reply *r1; double pr[16]; int b;
        c2.id = 32; c2.nqubits = NL; c2.nparams = NPAR; c2.ops = o2; c2.nops = rand_circ(o2, 20, NL, 1);
        it.circuit = &c2; it.kind = HYQ_EXACT_STATE; it.shots = 0;
        ref->run(ref->self, &rq, &r1);
        for (b = 0; b < 16; ++b) pr[b] = r1->results[0].state[2 * b] * r1->results[0].state[2 * b] + r1->results[0].state[2 * b + 1] * r1->results[0].state[2 * b + 1];
        it.kind = HYQ_COUNTS; it.shots = 100000;
        CHECK(sv->run(sv->self, &rq, &rp) == 0, "sv counts");
        pv = chi2_p(pr, rp->results[0].keys, rp->results[0].counts, rp->results[0].nkeys, 16, it.shots);
        CHECK(pv > 1e-3, "SV COUNTS chi2 p=%.3e", pv);
    }
    bp->destroy(bp->self); bd->destroy(bd->self); ref->destroy(ref->self); sv->destroy(sv->self); mock_free(&m);
}

static void test_readout_fix(void) {
    dev5_t d, d0; mock_t m; hyq_op ops[64]; hyq_circuit c; double th[NPAR] = {0.2, 0.5, -0.3}, a[NOBS], b[NOBS], ru[NL], rd[NL], worst = 0;
    hyq_sim_options o; hyq_backend *bn, *b0, *fix; int k, meth;
    mock_init(&m); dev_build(&d, 0); dev_build(&d0, 0);
    for (k = 0; k < NP; ++k) { d0.ru[k] = 0; d0.rd[k] = 0; }
    for (k = 0; k < NL; ++k) { ru[k] = d.ru[m.perm[k]]; rd[k] = d.rd[m.perm[k]]; }
    build_obs(NL);
    for (meth = 0; meth < 2; ++meth) {
        hyq_sim_options_init(&o); o.cp_policy = HYQ_CP_CLIP_AER; o.method = meth ? HYQ_SIM_DENSITY_MAT : HYQ_SIM_PTM_PAULI;
        bn = hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 3); b0 = hyq_sim_noisy_new(&d0.hw, &o, mock_cb, &m, 3);
        fix = hyq_readout_fix_new(bn, ru, rd, NL);
        CHECK(fix != NULL, "readout_fix_new");
        c.id = 61 + (uint64_t)meth; c.nqubits = NL; c.nparams = NPAR; c.ops = ops; c.nops = rand_circ(ops, 12, NL, 0);
        CHECK(run_avg(fix, &c, NULL, th, 1, 0, a, NOBS, NULL) == 0, "fix run: %s", fix->error(fix->self));
        CHECK(run_avg(b0, &c, NULL, th, 1, 0, b, NOBS, NULL) == 0, "ro-free run");
        for (k = 0; k < NOBS; ++k) if (fabs(a[k] - b[k]) > worst) worst = fabs(a[k] - b[k]);
        fix->destroy(fix->self); bn->destroy(bn->self); b0->destroy(b0->self); /* wrapper does not own inner */
    }
    CHECK(worst <= 1e-12, "hyq_readout_fix_new(sim) inversion err %.3e", worst);
    printf("readout: hyq_readout_fix_new(sim) vs readout-free sim max err = %.3e\n", worst);
    mock_free(&m);
}

static void test_calibration_and_contracts(void) {
    dev5_t d; mock_t m; hyq_op ops[8]; hyq_circuit c; double th[1] = {0.3}, mm[NOBS];
    hyq_sim_options o; hyq_backend *b; hyq_item it; hyq_request rq; const hyq_reply *rp; hyq_cost q1;
    mock_init(&m); dev_build(&d, 1); build_obs(2);
    hyq_sim_options_init(&o);
    CHECK(o.struct_size == sizeof(o) && o.method == HYQ_SIM_PTM_PAULI && o.cp_policy == HYQ_CP_STRICT && o.fuse_superops == 1 && o.cache_block_qubits == 6, "options_init");
    b = hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 1);
    CHECK(b != NULL, "STRICT sub-floor still yields a backend");
    c.id = 1; c.nqubits = 2; c.nparams = 1; c.ops = ops; c.nops = 1;
    memset(ops, 0, sizeof(ops)); ops[0].gate = HYQ_RX; ops[0].a[0] = ang(0, 1, 0);
    CHECK(run_avg(b, &c, NULL, th, 1, 0, mm, 2, NULL) == HYQ_E_CALIBRATION, "STRICT run must be -7");
    CHECK(strstr(b->error(b->self), "Q1") && strstr(b->error(b->self), "Q4"), "message names Q1/Q4: %s", b->error(b->self));
    memset(&it, 0, sizeof(it)); memset(&rq, 0, sizeof(rq)); it.circuit = &c; it.theta = th; it.kind = HYQ_AVERAGES; it.fold = 1; it.nobs = 2; it.obs = g_obs;
    rq.id = 1; rq.nitems = 1; rq.items = &it;
    CHECK(b->quote(b->self, &rq, &q1) == HYQ_E_CALIBRATION, "STRICT quote must be -7 (sticky)");
    CHECK(b->run(b->self, &rq, &rp) == HYQ_E_CALIBRATION, "sticky on 2nd run");
    printf("CP_STRICT: %s\n", b->error(b->self));
    b->destroy(b->self);
    /* structural NULLs */
    CHECK(hyq_sim_noisy_new(NULL, &o, mock_cb, &m, 1) == NULL, "NULL hw");
    CHECK(hyq_sim_noisy_new(&d.hw, NULL, mock_cb, &m, 1) == NULL, "NULL opts");
    CHECK(hyq_sim_noisy_new(&d.hw, &o, NULL, &m, 1) == NULL, "NULL compile_cb");
    o.method = HYQ_SIM_NATIVE_SV; CHECK(hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 1) == NULL, "noisy NATIVE_SV");
    o.method = HYQ_SIM_SCALUQ_SV; CHECK(hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 1) == NULL, "deferred SCALUQ");
    o.method = HYQ_SIM_TRAJECTORIES;
    { hyq_backend *tb = hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 1); CHECK(tb != NULL, "noisy TRAJECTORIES (r014)"); if (tb) tb->destroy(tb->self); }
    hyq_sim_options_init(&o); o.struct_size = 4; CHECK(hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 1) == NULL, "struct_size");
    hyq_sim_options_init(&o); o.cp_policy = 9; CHECK(hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 1) == NULL, "cp_policy enum");
    hyq_sim_options_init(&o); o.overrot_angle_rad = NAN; o.overrot_axis = 1; CHECK(hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 1) == NULL, "NaN overrot");
    CHECK(hyq_sim_noiseless_new(HYQ_SIM_SCALUQ_SV, 0, 1) == NULL && hyq_sim_noiseless_new(HYQ_SIM_QULACS_SV, 0, 1) == NULL &&
          hyq_sim_noiseless_new(HYQ_SIM_TRAJECTORIES, 0, 1) == NULL &&
          hyq_sim_noiseless_new(99, 0, 1) == NULL && hyq_sim_noiseless_new(HYQ_SIM_NATIVE_SV, -1, 1) == NULL, "noiseless deferred/invalid -> NULL");
    { /* r013: SUPEROP_2N is implemented (no longer deferred) */
        hyq_backend *so = hyq_sim_noiseless_new(HYQ_SIM_SUPEROP_2N, 0, 1);
        CHECK(so != NULL && hyq_sim_noiseless_new(HYQ_SIM_SUPEROP_2N, -1, 1) == NULL, "noiseless SUPEROP_2N -> backend (nthreads -1 -> NULL)");
        if (so) so->destroy(so->self);
    }
    /* request-level contracts on a valid noisy backend */
    dev_build(&d, 0); hyq_sim_options_init(&o); o.cp_policy = HYQ_CP_CLIP_AER;
    b = hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 1);
    CHECK(b && b->abi == HYQ_ABI && b->self == (void *)b, "abi=3 and base at offset 0 (self == &base)");
    it.kind = HYQ_EXACT_STATE; CHECK(b->run(b->self, &rq, &rp) == HYQ_E_UNSUPPORTED, "EXACT_STATE on noisy");
    it.kind = HYQ_COUNTS; it.shots = 0; CHECK(b->run(b->self, &rq, &rp) == HYQ_E_ARG, "COUNTS shots 0");
    it.kind = HYQ_AVERAGES; it.fold = 2; CHECK(b->run(b->self, &rq, &rp) == HYQ_E_ARG, "even fold");
    it.fold = 1; g_terms[0][0].z = 4; CHECK(b->run(b->self, &rq, &rp) == HYQ_E_ARG, "observable out of range"); g_terms[0][0].z = 0;
    ops[0].q[0] = 2; CHECK(b->run(b->self, &rq, &rp) == HYQ_E_ARG, "qubit out of range"); ops[0].q[0] = 0;
    it.theta = NULL; CHECK(b->run(b->self, &rq, &rp) == HYQ_E_ARG, "NULL theta"); it.theta = th;
    CHECK(b->run(b->self, NULL, &rp) == HYQ_E_ARG && b->run(b->self, &rq, NULL) == HYQ_E_ARG, "NULL req/out");
    rq.nitems = 0; CHECK(b->run(b->self, &rq, &rp) == HYQ_OK && rp->nitems == 0, "empty batch"); rq.nitems = 1;
    b->destroy(b->self);
    mock_free(&m);
}

static void test_quote_and_shots(void) {
    dev5_t d; mock_t m; hyq_op ops[64], tops[4]; hyq_circuit c, t; double th[NPAR] = {0.3, 0.6, 0.9};
    hyq_sim_options o; hyq_backend *b, *nl; hyq_item it[3]; hyq_request rq; const hyq_reply *rp; hyq_cost q; int k;
    mock_init(&m); dev_build(&d, 0); build_obs(NL);
    hyq_sim_options_init(&o); o.cp_policy = HYQ_CP_CLIP_AER;
    b = hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 9);
    c.id = 71; c.nqubits = NL; c.nparams = NPAR; c.ops = ops; c.nops = rand_circ(ops, 16, NL, 0);
    memset(tops, 0, sizeof(tops)); for (k = 0; k < 4; ++k) { tops[k].gate = HYQ_H; tops[k].q[0] = k; }
    t.id = 72; t.nqubits = NL; t.nparams = 0; t.ops = tops; t.nops = 4;
    memset(it, 0, sizeof(it));
    it[0].circuit = &c; it[0].theta = th; it[0].kind = HYQ_AVERAGES; it[0].fold = 3; it[0].shots = 4000; it[0].nobs = 16; it[0].obs = g_obs;
    it[1] = it[0]; it[1].tail = &t; it[1].nobs = NOBS; it[1].shots = 3000;
    it[2] = it[0]; it[2].kind = HYQ_COUNTS; it[2].fold = 5; it[2].shots = 5000;
    memset(&rq, 0, sizeof(rq)); rq.id = 5; rq.nitems = 3; rq.items = it;
    CHECK(b->quote(b->self, &rq, &q) == 0, "quote");
    CHECK(b->run(b->self, &rq, &rp) == 0, "run 3 items: %s", b->error(b->self));
    CHECK(q.circuits == rp->cost.circuits && q.shots == rp->cost.shots && q.two_qubit_gates == rp->cost.two_qubit_gates && q.shots == 12000,
          "quote()==run(): %llu/%llu %llu/%llu %llu/%llu", (unsigned long long)q.circuits, (unsigned long long)rp->cost.circuits,
          (unsigned long long)q.shots, (unsigned long long)rp->cost.shots, (unsigned long long)q.two_qubit_gates, (unsigned long long)rp->cost.two_qubit_gates);
    CHECK(rp->cost.seconds >= 0 && isfinite(rp->cost.seconds), "seconds finite");
    CHECK(!(rp->results[0].flags & HYQ_FLAG_SYNTHETIC_SHOTS) && (rp->results[1].flags & HYQ_FLAG_SYNTHETIC_SHOTS), "Z-batch real draws vs non-diag Bernoulli flag");
    /* determinism (keyed RNG) */
    {
        double m1 = rp->results[0].mean[3]; const hyq_reply *r2;
        CHECK(b->run(b->self, &rq, &r2) == 0 && r2->results[0].mean[3] == m1, "keyed RNG deterministic");
    }
    b->destroy(b->self);
    o.analytic_shots = 1; b = hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 9);
    rq.nitems = 1; CHECK(b->run(b->self, &rq, &rp) == 0 && (rp->results[0].flags & HYQ_FLAG_SYNTHETIC_SHOTS) && rp->results[0].var[1] > 0, "analytic_shots flag/var");
    b->destroy(b->self);
    /* twirl_samples > 0 path: compile_cb receives twirl_instance >= 1 */
    o.analytic_shots = 0; o.twirl_samples = 3; m.twirl = 1; b = hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 9);
    it[0].shots = 0; CHECK(b->run(b->self, &rq, &rp) == 0 && m.last_inst >= 1, "twirl_samples run (inst %llu)", (unsigned long long)m.last_inst);
    b->destroy(b->self);
    /* noiseless quote==run */
    nl = hyq_sim_noiseless_new(HYQ_SIM_PTM_PAULI, 0, 1); rq.nitems = 3; it[0].shots = 100;
    CHECK(nl->quote(nl->self, &rq, &q) == 0 && nl->run(nl->self, &rq, &rp) == 0 && q.two_qubit_gates == rp->cost.two_qubit_gates && q.shots == rp->cost.shots,
          "noiseless quote()==run()");
    CHECK(rp->results[0].flags & HYQ_FLAG_NOISELESS, "NOISELESS flag");
    nl->destroy(nl->self);
    mock_free(&m);
}

/* ------------------------------------------------------------------ r003 re-audit Wave-2 regressions (W2-1..W2-3) */
typedef struct { hyq_native nat; } fixnat_t;
static int fix_cb(void *self, const hyq_circuit *body, const hyq_circuit *tail, int32_t fold, uint64_t inst, const hyq_native **out) {
    (void)body; (void)tail; (void)fold; (void)inst;
    *out = &((fixnat_t *)self)->nat;
    return HYQ_OK;
}
static int fix_avg(hyq_hardware *hw, hyq_sim_options *o, fixnat_t *fx, int nq, double *z0) {
    hyq_backend *b = hyq_sim_noisy_new(hw, o, fix_cb, fx, 1);
    hyq_circuit c; hyq_pauli zp = {0, 1, 1.0}; hyq_observable ob = {1, &zp}; hyq_item it; hyq_request rq; const hyq_reply *rp = NULL; int rc;
    if (!b) return -99;
    memset(&c, 0, sizeof(c)); c.id = 1; c.nqubits = nq;
    memset(&it, 0, sizeof(it)); it.circuit = &c; it.kind = HYQ_AVERAGES; it.fold = 1; it.nobs = 1; it.obs = &ob;
    memset(&rq, 0, sizeof(rq)); rq.id = 1; rq.nitems = 1; rq.items = &it;
    rc = b->run(b->self, &rq, &rp);
    if (rc == HYQ_OK) *z0 = rp->results[0].mean[0];
    b->destroy(b->self);
    return rc;
}
static void test_wave2_regressions(void) {
    hyq_hardware hw; hyq_sim_options o; fixnat_t fx; int k, m;
    /* W2-1: X, then a long idle with T2* << T1, then Z: <Z> = 1 - 2 exp(-tau/T1) (dephasing-only Kraus must not overflow) */
    {
        double T1 = 100.0, T2 = 20.0, T2s = 1.0, e1 = 0.0, t1 = 0.0, ru = 0.0, rd = 0.0, taus[4] = {370.0, 400.0, 2000.0, 1e5};
        int32_t g[2] = {HYQ_X, HYQ_Z}, q0[2] = {0, 0}, q1[2] = {0, 0}, ab[2] = {-1, -1}, lay[1] = {0};
        uint32_t fl[2] = {0, 0};
        memset(&hw, 0, sizeof(hw)); hw.nqubits = 1; hw.native_mask = 0x1ffffu; hw.virtual_rz = 1;
        hw.T1 = &T1; hw.T2 = &T2; hw.T2star = &T2s; hw.eps1 = &e1; hw.t1 = &t1; hw.ro_u = &ru; hw.ro_d = &rd;
        for (k = 0; k < 4; ++k) {
            double idle[4] = {0.0, 0.0, 0.0, 0.0}, want = 1.0 - 2.0 * exp(-taus[k] / T1);
            idle[2] = taus[k];
            memset(&fx, 0, sizeof(fx));
            fx.nat.nphysical = 1; fx.nat.nlogical = 1; fx.nat.nops = 2; fx.nat.gate = g; fx.nat.q0 = q0; fx.nat.q1 = q1;
            fx.nat.ang_base = ab; fx.nat.op_flags = fl; fx.nat.idle_before = idle; fx.nat.layout = lay;
            for (m = 0; m < 2; ++m) {
                double z = NAN; int rc;
                hyq_sim_options_init(&o); o.method = m ? HYQ_SIM_DENSITY_MAT : HYQ_SIM_PTM_PAULI;
                rc = fix_avg(&hw, &o, &fx, 1, &z);
                CHECK(rc == HYQ_OK && isfinite(z) && fabs(z - want) <= 1e-13, "W2-1 %s tau=%g rc=%d <Z>=%.17g want %.17g",
                      m ? "DM" : "PTM", taus[k], rc, z, want);
            }
        }
    }
    /* W2-2: ang_base whose int32 sum with nang overflows, and one just past the end, are rejected */
    {
        double T1 = 100.0, T2 = 100.0, e1 = 1e-3, t1 = 0.03, ru = 0.0, rd = 0.0, off[1] = {0.5}, z;
        int32_t g[1] = {HYQ_RX}, q0[1] = {0}, q1[1] = {0}, ab[1], lay[1] = {0}, ptr[2] = {0, 0}, bad[3] = {INT32_MAX, INT32_MAX - 1, 1};
        uint32_t fl[1] = {0};
        memset(&hw, 0, sizeof(hw)); hw.nqubits = 1; hw.native_mask = 0x1ffffu; hw.virtual_rz = 1;
        hw.T1 = &T1; hw.T2 = &T2; hw.eps1 = &e1; hw.t1 = &t1; hw.ro_u = &ru; hw.ro_d = &rd;
        for (k = 0; k < 4; ++k) {
            ab[0] = k < 3 ? bad[k] : 0;
            memset(&fx, 0, sizeof(fx));
            fx.nat.nphysical = 1; fx.nat.nlogical = 1; fx.nat.nangles = 1; fx.nat.nops = 1; fx.nat.gate = g; fx.nat.q0 = q0; fx.nat.q1 = q1;
            fx.nat.ang_base = ab; fx.nat.op_flags = fl; fx.nat.ptr = ptr; fx.nat.off = off; fx.nat.layout = lay;
            hyq_sim_options_init(&o);
            CHECK(fix_avg(&hw, &o, &fx, 1, &z) == (k < 3 ? HYQ_E_BACKEND : HYQ_OK), "W2-2 ang_base=%d", (int)ab[0]);
        }
    }
    /* W2-3: 2Q calibration when a relaxation factor s_j underflows to 0 (no x/0 or 0/0) */
    {
        double T1[2] = {1.0, 1.0}, T2[2] = {1.0, 1.0}, e1[2] = {2e-2, 2e-2}, t1[2] = {0.01, 0.01};
        double ru[2] = {0.0, 0.0}, rd[2] = {0.0, 0.0}, e2[1] = {0.01}, t2[1] = {1000.0}, z = NAN;
        int32_t pairs[2] = {0, 1}, g[1] = {HYQ_CX}, q0[1] = {0}, q1[1] = {1}, ab[1] = {-1}, lay[2] = {0, 1};
        uint32_t fl[1] = {0};
        int rc;
        memset(&hw, 0, sizeof(hw)); hw.nqubits = 2; hw.npairs = 1; hw.native_mask = 1u << HYQ_CX;
        hw.T1 = T1; hw.T2 = T2; hw.eps1 = e1; hw.t1 = t1; hw.ro_u = ru; hw.ro_d = rd; hw.pairs = pairs; hw.eps2 = e2; hw.t2 = t2;
        memset(&fx, 0, sizeof(fx));
        fx.nat.nphysical = 2; fx.nat.nlogical = 2; fx.nat.nops = 1; fx.nat.gate = g; fx.nat.q0 = q0; fx.nat.q1 = q1;
        fx.nat.ang_base = ab; fx.nat.op_flags = fl; fx.nat.layout = lay;
        /* s0 = s1 = 0: correlated + CLIP -> lam = 1, |00> fully relaxed: <Z0> = 1 */
        for (m = 0; m < 2; ++m) {
            hyq_sim_options_init(&o); o.method = m ? HYQ_SIM_DENSITY_MAT : HYQ_SIM_PTM_PAULI;
            o.two_q_noise_model = HYQ_2Q_CORRELATED_DEPOL; o.cp_policy = HYQ_CP_CLIP_AER;
            rc = fix_avg(&hw, &o, &fx, 2, &z);
            CHECK(rc == HYQ_OK && fabs(z - 1.0) <= 1e-13, "W2-3a %s rc=%d <Z0>=%.17g", m ? "DM" : "PTM", rc, z);
        }
        /* s0 = s1 = 0: local + STRICT -> below floor, -7 (not NaN with HYQ_OK); RESCALE finds a reachable kappa */
        hyq_sim_options_init(&o); o.two_q_noise_model = HYQ_2Q_LOCAL_DEPOL;
        CHECK(fix_avg(&hw, &o, &fx, 2, &z) == HYQ_E_CALIBRATION, "W2-3b STRICT s0=s1=0 must be -7");
        o.cp_policy = HYQ_CP_RESCALE_TIME; rc = fix_avg(&hw, &o, &fx, 2, &z);
        CHECK(rc == HYQ_OK && isfinite(z), "W2-3b RESCALE rc=%d <Z0>=%g", rc, z);
        /* s1 = 0, s0 = 3 exp(-1/2): reachable, lam = (15 - 20 eps2) / s0 = e^{1/2} / 3; THERMAL_FIRST -> <Z0> = lam */
        T1[0] = T2[0] = 1000.0; T1[1] = T2[1] = 0.5; t2[0] = 500.0; e2[0] = 0.70;
        for (m = 0; m < 2; ++m) {
            const double want = exp(0.5) / 3.0;
            hyq_sim_options_init(&o); o.method = m ? HYQ_SIM_DENSITY_MAT : HYQ_SIM_PTM_PAULI;
            o.two_q_noise_model = HYQ_2Q_LOCAL_DEPOL; o.noise_order = HYQ_NOISE_THERMAL_FIRST;
            rc = fix_avg(&hw, &o, &fx, 2, &z);
            CHECK(rc == HYQ_OK && fabs(z - want) <= 1e-13, "W2-3c %s rc=%d <Z0>=%.17g want %.17g", m ? "DM" : "PTM", rc, z, want);
        }
    }
}

/* ------------------------------------------------------------------ r013: HYQ_SIM_SUPEROP_2N kill gates */
/* linear-chain device (identity layout, nearest-neighbour pairs in alternating orientation) for n <= LMAX */
#define LMAX 14
typedef struct {
    double T1[LMAX], T2[LMAX], T2s[LMAX], eps1[LMAX], t1[LMAX], ru[LMAX], rd[LMAX], f[LMAX], eps2[LMAX], t2[LMAX];
    int32_t pairs[2 * LMAX];
    hyq_hardware hw;
} lin_t;
static void lin_build(lin_t *d, int n) {
    int i;
    memset(d, 0, sizeof(*d));
    for (i = 0; i < n; ++i) {
        d->T1[i] = 60.0 + 9.0 * i; d->T2[i] = 1.3 * d->T1[i] - 2.0 * i; d->T2s[i] = 0.7 * d->T2[i];
        d->t1[i] = 0.05 + 0.005 * i; d->eps1[i] = 8e-4 + 1e-4 * i;
        d->ru[i] = 0.01 + 0.002 * i; d->rd[i] = 0.02 - 0.001 * i; d->f[i] = 4.9 + 0.05 * i;
    }
    for (i = 0; i + 1 < n; ++i) {
        d->pairs[2 * i] = (i & 1) ? i + 1 : i; d->pairs[2 * i + 1] = (i & 1) ? i : i + 1;
        d->t2[i] = 0.3 + 0.01 * i; d->eps2[i] = 8e-3 + 5e-4 * i;
    }
    snprintf(d->hw.device_name, sizeof(d->hw.device_name), "synthetic_line%d", n);
    d->hw.nqubits = n; d->hw.npairs = n - 1; d->hw.native_mask = 0x1ffffu; d->hw.virtual_rz = 1;
    d->hw.temperature_k = 0.05; d->hw.freq_ghz = d->f;
    d->hw.T1 = d->T1; d->hw.T2 = d->T2; d->hw.T2star = d->T2s; d->hw.eps1 = d->eps1; d->hw.t1 = d->t1;
    d->hw.ro_u = d->ru; d->hw.ro_d = d->rd; d->hw.pairs = d->pairs; d->hw.eps2 = d->eps2; d->hw.t2 = d->t2;
}
/* identity-layout mock compiler: 1:1 ops with constant angles (shift only), idles / DD / TWIRL_2Q tags, and
   contiguous folds g (g^-1 g)^((fold-1)/2) of every gate except virtual RZ */
typedef struct {
    int twirl;
    size_t cap, nops; int32_t nang;
    int32_t *gate, *q0, *q1, *ab, *ptr, layout[LMAX];
    uint32_t *fl; double *idle, *off;
    hyq_native nat;
} lmock_t;
static void lm_init(lmock_t *m) {
    memset(m, 0, sizeof(*m)); m->cap = 16384;
    m->gate = malloc(m->cap * sizeof(int32_t)); m->q0 = malloc(m->cap * sizeof(int32_t)); m->q1 = malloc(m->cap * sizeof(int32_t));
    m->ab = malloc(m->cap * sizeof(int32_t)); m->ptr = malloc((m->cap + 1) * sizeof(int32_t)); m->fl = malloc(m->cap * sizeof(uint32_t));
    m->idle = malloc(2 * m->cap * sizeof(double)); m->off = malloc(m->cap * sizeof(double));
}
static void lm_free(lmock_t *m) { free(m->gate); free(m->q0); free(m->q1); free(m->ab); free(m->ptr); free(m->fl); free(m->idle); free(m->off); }
static void lm_emit(lmock_t *m, int32_t g, int32_t q0, int32_t q1, double a, uint32_t fl, double idl) {
    size_t i = m->nops++;
    m->gate[i] = g; m->q0[i] = q0; m->q1[i] = q1; m->fl[i] = fl; m->idle[2 * i] = idl; m->idle[2 * i + 1] = is2q(g) ? 0.7 * idl : 0.0;
    m->ab[i] = -1;
    if (nang(g)) { m->ab[i] = m->nang; m->off[m->nang] = a; ++m->nang; m->ptr[m->nang] = 0; }
}
static int lm_cb(void *self, const hyq_circuit *body, const hyq_circuit *tail, int32_t fold, uint64_t inst, const hyq_native **out) {
    lmock_t *m = (lmock_t *)self; size_t i; int r, k;
    (void)tail; (void)inst;
    m->nops = 0; m->nang = 0; m->ptr[0] = 0;
    for (i = 0; i < body->nops; ++i) {
        const hyq_op *o = &body->ops[i];
        const int32_t g = o->gate, q1 = is2q(g) ? o->q[1] : -1;
        const double a = o->a[0].shift;
        const uint32_t fl = ((m->twirl && is2q(g) && g != HYQ_RZZ) ? HYQ_OP_FLAG_TWIRL_2Q : 0u) | ((i % 3 == 1) ? HYQ_OP_FLAG_DD_PULSE : 0u);
        if (m->nops + (size_t)fold > m->cap) return HYQ_E_MEMORY;
        lm_emit(m, g, o->q[0], q1, a, fl, 0.03 * (double)(i % 4));
        if (fold > 1 && g != HYQ_RZ)
            for (r = 0; r < (fold - 1) / 2; ++r) {
                if (g == HYQ_SX) lm_emit(m, HYQ_RX, o->q[0], q1, -PI / 2, fl | HYQ_OP_FLAG_FOLDED, 0.0);
                else lm_emit(m, g, o->q[0], q1, nang(g) ? -a : a, fl | HYQ_OP_FLAG_FOLDED, 0.0);
                lm_emit(m, g, o->q[0], q1, a, fl | HYQ_OP_FLAG_FOLDED, 0.0);
            }
    }
    for (k = 0; k < body->nqubits; ++k) m->layout[k] = k;
    memset(&m->nat, 0, sizeof(m->nat));
    m->nat.nphysical = body->nqubits; m->nat.nlogical = body->nqubits; m->nat.nparams = body->nparams; m->nat.nangles = m->nang;
    m->nat.nops = m->nops; m->nat.gate = m->gate; m->nat.q0 = m->q0; m->nat.q1 = m->q1; m->nat.ang_base = m->ab;
    m->nat.op_flags = m->fl; m->nat.idle_before = m->idle; m->nat.ptr = m->ptr; m->nat.idx = NULL; m->nat.coef = NULL;
    m->nat.off = m->off; m->nat.layout = m->layout;
    *out = &m->nat;
    return HYQ_OK;
}
/* random nearest-neighbour circuit in the IBM-like set {H, SX, X, RZ, RX, RY, CX, CZ, ECR, RZZ} (constant angles) */
static size_t lin_circ(hyq_op *ops, int depth, int nq) {
    static const int32_t g1[6] = {HYQ_H, HYQ_SX, HYQ_X, HYQ_RZ, HYQ_RX, HYQ_RY}, g2[4] = {HYQ_CX, HYQ_CZ, HYQ_ECR, HYQ_RZZ};
    size_t n = 0; int i;
    for (i = 0; i < depth; ++i) {
        hyq_op o; int a = irand(nq);
        memset(&o, 0, sizeof(o));
        o.a[0] = ang(-1, 0, urand() * 2 * PI - PI); o.a[1] = ang(-1, 0, 0); o.a[2] = ang(-1, 0, 0);
        if (nq > 1 && irand(5) < 2) {
            const int b = a + 1 < nq ? a + 1 : a - 1;
            o.gate = g2[irand(4)];
            if (irand(2)) { o.q[0] = a; o.q[1] = b; } else { o.q[0] = b; o.q[1] = a; }
        } else { o.gate = g1[irand(6)]; o.q[0] = a; }
        ops[n++] = o;
    }
    return n;
}
static void probs16(const double *z, double *p) {
    int b, s;
    for (b = 0; b < 16; ++b) { double acc = 0; for (s = 0; s < 16; ++s) acc += ((__builtin_popcount((unsigned)(s & b)) & 1) ? -1 : 1) * z[s]; p[b] = acc / 16; }
}

/* (1) SUPEROP_2N vs DENSITY_MAT and PTM_PAULI on <P> and readout-dressed probabilities across every noise option */
static void test_superop_parity(void) {
    static const int orders[3] = {HYQ_NOISE_DEPOL_FIRST, HYQ_NOISE_THERMAL_FIRST, HYQ_NOISE_DIRECT_PTM};
    static const int models[2] = {HYQ_2Q_CORRELATED_DEPOL, HYQ_2Q_LOCAL_DEPOL};
    static const int cps[3] = {HYQ_CP_STRICT, HYQ_CP_CLIP_AER, HYQ_CP_RESCALE_TIME};
    static const int folds[3] = {1, 3, 5}, ks[3] = {2, 3, 6};
    dev5_t d; mock_t m; hyq_op ops[64]; hyq_circuit c; double th[NPAR] = {0.61, -0.45, 1.7};
    double ms[NOBS], md[NOBS], mp[NOBS], ps[16], pd[16], wd = 0, wp = 0, wpr = 0; int oi, mi, ci, ov, tw, ts, fi, sub, ncfg = 0, nfus = 0, nm7 = 0;
    mock_init(&m); build_obs(NL);
    for (sub = 0; sub < 2; ++sub) {
        dev_build(&d, sub);
        for (oi = 0; oi < 3; ++oi) for (mi = 0; mi < 2; ++mi) for (ci = 0; ci < 3; ++ci) for (ov = 0; ov < 3; ++ov) for (tw = 0; tw < 2; ++tw) for (ts = 0; ts < 2; ++ts) {
            hyq_sim_options o; hyq_backend *bs, *bd, *bp; int32_t k2[3] = {0, 0, 0};
            if (oi == 2 && (mi || ci != 1)) continue; /* DIRECT_PTM ignores the 2Q model and the CP policy */
            hyq_sim_options_init(&o);
            o.noise_order = orders[oi]; o.two_q_noise_model = models[mi]; o.cp_policy = cps[ci];
            o.overrot_axis = ov; o.overrot_angle_rad = ov ? 0.07 : 0.0; o.twirl_samples = ts ? 4 : 0;
            o.cache_block_qubits = ks[ncfg % 3]; o.fuse_superops = (ncfg % 5 == 2) ? 0 : 1;
            m.twirl = tw;
            o.method = HYQ_SIM_SUPEROP_2N; bs = hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 5);
            o.method = HYQ_SIM_DENSITY_MAT; bd = hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 5);
            o.method = HYQ_SIM_PTM_PAULI; bp = hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 5);
            CHECK(bs && bd && bp, "SUPEROP parity noisy_new cfg %d", ncfg);
            if (!bs || !bd || !bp) continue;
            ++ncfg;
            c.id = 2000 + (uint64_t)ncfg; c.nqubits = NL; c.nparams = NPAR; c.ops = ops; c.nops = rand_circ(ops, 14, NL, 0);
            if (sub && oi < 2 && (ci == 0 || (ov && ci == 2))) {
                /* sub-floor eps under CP_STRICT (or RESCALE with over-rotation): every engine reports sticky -7 */
                const int a = run_avg(bs, &c, NULL, th, 1, 0, ms, NOBS, NULL), b = run_avg(bd, &c, NULL, th, 1, 0, md, NOBS, NULL);
                CHECK(a == HYQ_E_CALIBRATION && b == HYQ_E_CALIBRATION, "SUPEROP sub-floor cfg %d: %d %d", ncfg, a, b);
                ++nm7;
                bs->destroy(bs->self); bd->destroy(bd->self); bp->destroy(bp->self);
                continue;
            }
            for (fi = 0; fi < 3; ++fi) {
                int s1 = run_avg(bs, &c, NULL, th, folds[fi], 0, ms, NOBS, NULL), s2, s3, j; int32_t dc[4];
                hyq_sim__debug_counts(bs, dc); k2[fi] = dc[1];
                s2 = run_avg(bd, &c, NULL, th, folds[fi], 0, md, NOBS, NULL);
                s3 = run_avg(bp, &c, NULL, th, folds[fi], 0, mp, NOBS, NULL);
                CHECK(s1 == 0 && s2 == 0 && s3 == 0, "SUPEROP parity run cfg %d fold %d: %d %d %d (%s)", ncfg, folds[fi], s1, s2, s3, bs->error(bs->self));
                if (s1 || s2 || s3) continue;
                for (j = 0; j < NOBS; ++j) {
                    const double e1 = fabs(ms[j] - md[j]), e2 = fabs(ms[j] - mp[j]);
                    if (e1 > wd) wd = e1;
                    if (e2 > wp) wp = e2;
                    CHECK(e1 <= 1e-12 && e2 <= 1e-12, "SUPEROP |S-DM|=%.3e |S-PTM|=%.3e obs %d order=%d 2q=%d cp=%d ovr=%d tw=%d ts=%d fuse=%d k=%d fold=%d",
                          e1, e2, j, o.noise_order, o.two_q_noise_model, o.cp_policy, ov, tw, o.twirl_samples, o.fuse_superops, o.cache_block_qubits, folds[fi]);
                }
                probs16(ms, ps); probs16(md, pd);
                for (j = 0; j < 16; ++j) { const double e = fabs(ps[j] - pd[j]); if (e > wpr) wpr = e; CHECK(e <= 1e-12, "SUPEROP readout-dressed prob %d err %.3e", j, e); }
            }
            if (o.fuse_superops && !ts) { ++nfus; CHECK(k2[0] == k2[1] && k2[1] == k2[2], "SUPEROP fused 2-rail count differs across fold: %d %d %d", k2[0], k2[1], k2[2]); }
            bs->destroy(bs->self); bd->destroy(bd->self); bp->destroy(bp->self);
        }
    }
    printf("SUPEROP_2N parity: %d noise configs (%d sticky -7) x fold{1,3,5} x %d obs: worst |S-DM| = %.3e, |S-PTM| = %.3e, readout probs %.3e; fold-invariant 2-rail count in %d fused configs\n",
           ncfg, nm7, NOBS, wd, wp, wpr, nfus);
    mock_free(&m);
}

/* (2) noiseless SUPEROP_2N vs NATIVE_SV (PAULI_ROT included, 2..9 qubits: 7..9 exercise the Hermitian mirror) and
   bitwise self-determinism across nthreads {1, 2, 4} */
static void test_superop_noiseless(void) {
    hyq_backend *sv = hyq_sim_noiseless_new(HYQ_SIM_NATIVE_SV, 0, 1), *so[3];
    hyq_op ops[64]; hyq_circuit c; double th[NPAR] = {-0.3, 1.1, 0.77}, a[NOBS], b[3][NOBS], worst = 0; int rep, t, j, nbit = 0;
    so[0] = hyq_sim_noiseless_new(HYQ_SIM_SUPEROP_2N, 1, 1); so[1] = hyq_sim_noiseless_new(HYQ_SIM_SUPEROP_2N, 2, 1); so[2] = hyq_sim_noiseless_new(HYQ_SIM_SUPEROP_2N, 4, 1);
    CHECK(sv && so[0] && so[1] && so[2], "noiseless SUPEROP_2N backends");
    if (!sv || !so[0] || !so[1] || !so[2]) return;
    for (rep = 0; rep < 32; ++rep) {
        const int nq = 2 + rep % 8;
        c.id = 7000 + (uint64_t)rep; c.nqubits = nq; c.nparams = NPAR; c.ops = ops; c.nops = rand_circ(ops, 40, nq, 1);
        build_obs(nq < 5 ? nq : 5);
        CHECK(run_avg(sv, &c, NULL, th, 1, 0, a, NOBS, NULL) == 0, "sv avg");
        for (t = 0; t < 3; ++t) CHECK(run_avg(so[t], &c, NULL, th, 1 + 2 * t, 0, b[t], NOBS, NULL) == 0, "superop avg: %s", so[t]->error(so[t]->self));
        for (j = 0; j < NOBS; ++j) {
            const double e = fabs(a[j] - b[0][j]);
            if (e > worst) worst = e;
        }
        CHECK(memcmp(b[0], b[1], sizeof(b[0])) == 0 && memcmp(b[0], b[2], sizeof(b[0])) == 0, "noiseless SUPEROP nthreads bitwise nq=%d", nq);
        ++nbit;
    }
    CHECK(worst <= 1e-12, "noiseless SUPEROP_2N vs NATIVE_SV <P> err %.3e", worst);
    printf("SUPEROP_2N noiseless: vs NATIVE_SV max |d<P>| = %.3e over 32 circuits (2..9Q, PAULI_ROT); nthreads {1,2,4} bitwise in %d/32\n", worst, nbit);
    sv->destroy(sv->self); for (t = 0; t < 3; ++t) so[t]->destroy(so[t]->self);
}

/* (3) 8Q line device: multi-block / multi-group schedules (k = 2, 3, 10 -> clamped 7), unfused, twirl samples,
   nthreads, vs DENSITY_MAT; fold-invariant fused 2-rail count and the 4-nonzeros/row sparse twirled Clifford */
static void test_superop_line(void) {
    lin_t d; lmock_t m; hyq_op ops[64]; hyq_circuit c; hyq_sim_options o; int cfg, fi, j; double worst = 0, md[NOBS], ms[NOBS], m2[NOBS];
    static const int folds[2] = {1, 3};
    lm_init(&m); lin_build(&d, 8); build_obs(8);
    for (cfg = 0; cfg < 4; ++cfg) {
        hyq_backend *bd, *bs, *bt, *bk;
        hyq_sim_options_init(&o); o.cp_policy = HYQ_CP_CLIP_AER; o.noise_order = cfg == 3 ? HYQ_NOISE_THERMAL_FIRST : HYQ_NOISE_DEPOL_FIRST;
        o.two_q_noise_model = (cfg & 1) ? HYQ_2Q_LOCAL_DEPOL : HYQ_2Q_CORRELATED_DEPOL; o.twirl_samples = cfg == 2 ? 2 : 0;
        o.overrot_axis = cfg == 1 ? HYQ_OVERROT_XY : HYQ_OVERROT_NONE; o.overrot_angle_rad = cfg == 1 ? 0.05 : 0.0;
        m.twirl = cfg != 1;
        o.method = HYQ_SIM_DENSITY_MAT; bd = hyq_sim_noisy_new(&d.hw, &o, lm_cb, &m, 3);
        o.method = HYQ_SIM_SUPEROP_2N; o.cache_block_qubits = cfg == 0 ? 2 : 3; o.nthreads = 1; o.fuse_superops = cfg == 3 ? 0 : 1;
        bs = hyq_sim_noisy_new(&d.hw, &o, lm_cb, &m, 3);
        o.nthreads = 4; bt = hyq_sim_noisy_new(&d.hw, &o, lm_cb, &m, 3);
        o.cache_block_qubits = 10; o.nthreads = 2; bk = hyq_sim_noisy_new(&d.hw, &o, lm_cb, &m, 3);
        CHECK(bd && bs && bt && bk, "line backends cfg %d", cfg);
        if (!bd || !bs || !bt || !bk) continue;
        c.id = 300 + (uint64_t)cfg; c.nqubits = 8; c.nparams = 0; c.ops = ops; c.nops = lin_circ(ops, 36, 8);
        for (fi = 0; fi < 2; ++fi) {
            CHECK(run_avg(bd, &c, NULL, NULL, folds[fi], 0, md, NOBS, NULL) == 0, "line DM: %s", bd->error(bd->self));
            CHECK(run_avg(bs, &c, NULL, NULL, folds[fi], 0, ms, NOBS, NULL) == 0, "line SUPEROP: %s", bs->error(bs->self));
            for (j = 0; j < NOBS; ++j) { const double e = fabs(ms[j] - md[j]); if (e > worst) worst = e; CHECK(e <= 1e-12, "line 8Q |S-DM| %.3e cfg %d obs %d", e, cfg, j); }
            CHECK(run_avg(bt, &c, NULL, NULL, folds[fi], 0, m2, NOBS, NULL) == 0 && memcmp(ms, m2, sizeof(ms)) == 0, "line 8Q nthreads 1 vs 4 bitwise cfg %d", cfg);
            CHECK(run_avg(bk, &c, NULL, NULL, folds[fi], 0, m2, NOBS, NULL) == 0, "cache_block_qubits=10: %s", bk->error(bk->self));
            for (j = 0; j < NOBS; ++j) { const double e = fabs(m2[j] - md[j]); if (e > worst) worst = e; CHECK(e <= 1e-12, "line 8Q k=10 |S-DM| %.3e", e); }
        }
        bd->destroy(bd->self); bs->destroy(bs->self); bt->destroy(bt->self); bk->destroy(bk->self);
    }
    printf("SUPEROP_2N 8Q line (k = 2, 3, 10->7; unfused; twirl_samples 2; nthreads 1/2/4): worst |S-DM| = %.3e\n", worst);
    { /* fused folds: CX / CZ chain with exact Pauli twirl -> 3 sparse 2-rail ops at every fold, each with <= 4 nonzeros
         per row (<= 64 / 256: Pauli channel x monomial Clifford; depolarizing terms only scale coherences, so fewer) */
        hyq_backend *b; int32_t dc[3][4]; static const int f3[3] = {1, 3, 5};
        hyq_sim_options_init(&o); o.method = HYQ_SIM_SUPEROP_2N; o.cp_policy = HYQ_CP_CLIP_AER; m.twirl = 1;
        b = hyq_sim_noisy_new(&d.hw, &o, lm_cb, &m, 1);
        c.id = 399; c.nqubits = 4; c.nparams = 0; c.ops = ops; c.nops = 0;
        memset(ops, 0, 6 * sizeof(hyq_op));
        ops[0].gate = HYQ_H; ops[0].q[0] = 0; ops[1].gate = HYQ_CX; ops[1].q[0] = 0; ops[1].q[1] = 1;
        ops[2].gate = HYQ_RZ; ops[2].q[0] = 1; ops[2].a[0] = ang(-1, 0, 0.3); ops[3].gate = HYQ_CZ; ops[3].q[0] = 2; ops[3].q[1] = 1;
        ops[4].gate = HYQ_SX; ops[4].q[0] = 3; ops[5].gate = HYQ_CX; ops[5].q[0] = 3; ops[5].q[1] = 2; c.nops = 6;
        build_obs(4);
        for (fi = 0; fi < 3; ++fi) {
            CHECK(b && run_avg(b, &c, NULL, NULL, f3[fi], 0, ms, 16, NULL) == 0, "fold fusion run");
            hyq_sim__debug_counts(b, dc[fi]);
            printf("SUPEROP_2N fused ops fold=%d: 1-rail=%d 2-rail=%d 2-rail nnz=%d passes=%d (native ops %zu)\n", f3[fi], dc[fi][0], dc[fi][1], dc[fi][2], dc[fi][3], m.nops);
            CHECK(dc[fi][1] == 3 && dc[fi][2] > 3 * 16 && dc[fi][2] <= 3 * 64, "fold %d: expected 3 fused 2-rail ops with 16 < nnz <= 64 each, got %d / %d", f3[fi], dc[fi][1], dc[fi][2]);
        }
        if (b) b->destroy(b->self);
    }
    lm_free(&m);
}

/* (4) HYQ_COUNTS: chi-square vs DENSITY_MAT probabilities, <= 1 boundary shot vs DENSITY_MAT at the same seed,
   bitwise self-determinism across nthreads {1, 2, 4}, repeats and batch splitting */
static int counts_of(hyq_backend *b, hyq_request *rq, uint64_t *keys, uint64_t *cnt, size_t *nk) {
    const hyq_reply *rp; size_t k;
    const int st = b->run(b->self, rq, &rp);
    if (st < 0) return st;
    *nk = rp->results[0].nkeys;
    for (k = 0; k < *nk && k < 16; ++k) { keys[k] = rp->results[0].keys[k]; cnt[k] = rp->results[0].counts[k]; }
    return 0;
}
static void test_superop_counts(void) {
    dev5_t d; mock_t m; hyq_op ops[64], op2[64]; hyq_circuit c, c2; double th[NPAR] = {0.9, 0.1, -0.6}, p[16], pv;
    hyq_sim_options o; hyq_backend *bd, *bs[3]; hyq_item it[2]; hyq_request rq; int t;
    uint64_t ks[16], cs[16], kd[16], cdm[16], kt[16], ct[16]; size_t ns = 0, nd = 0, nt = 0, k;
    mock_init(&m); m.twirl = 1; dev_build(&d, 0);
    hyq_sim_options_init(&o); o.cp_policy = HYQ_CP_CLIP_AER; o.method = HYQ_SIM_DENSITY_MAT;
    bd = hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 42);
    o.method = HYQ_SIM_SUPEROP_2N; o.cache_block_qubits = 2;
    for (t = 0; t < 3; ++t) { o.nthreads = 1 << t; bs[t] = hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 42); }
    c.id = 31; c.nqubits = NL; c.nparams = NPAR; c.ops = ops; c.nops = rand_circ(ops, 16, NL, 0);
    probs_from_dm(bd, &c, th, p);
    memset(it, 0, sizeof(it)); memset(&rq, 0, sizeof(rq));
    it[0].circuit = &c; it[0].theta = th; it[0].kind = HYQ_COUNTS; it[0].fold = 1; it[0].shots = 200000; rq.id = 99; rq.nitems = 1; rq.items = it;
    CHECK(counts_of(bs[0], &rq, ks, cs, &ns) == 0, "SUPEROP counts: %s", bs[0]->error(bs[0]->self));
    CHECK(counts_of(bd, &rq, kd, cdm, &nd) == 0, "DM counts");
    pv = chi2_p(p, ks, cs, ns, 16, it[0].shots);
    CHECK(pv > 1e-3, "SUPEROP COUNTS chi2 p=%.3e", pv);
    {
        uint64_t a[16] = {0}, b[16] = {0}, tv2 = 0;
        for (k = 0; k < ns; ++k) a[ks[k]] = cs[k];
        for (k = 0; k < nd; ++k) b[kd[k]] = cdm[k];
        for (k = 0; k < 16; ++k) tv2 += a[k] > b[k] ? a[k] - b[k] : b[k] - a[k];
        CHECK(tv2 <= 2, "SUPEROP vs DM counts at identical seed differ by %llu/2 shots (> 1 boundary shot)", (unsigned long long)tv2);
        printf("SUPEROP_2N COUNTS (200k shots, readout on): chi2 p = %.3f vs DM probs; |S-DM| total variation at same seed = %llu/2 shots\n", pv, (unsigned long long)tv2);
    }
    for (t = 1; t < 3; ++t) {
        CHECK(counts_of(bs[t], &rq, kt, ct, &nt) == 0 && nt == ns && memcmp(kt, ks, ns * 8) == 0 && memcmp(ct, cs, ns * 8) == 0, "COUNTS nthreads=%d bitwise", 1 << t);
    }
    CHECK(counts_of(bs[0], &rq, kt, ct, &nt) == 0 && nt == ns && memcmp(ct, cs, ns * 8) == 0, "COUNTS repeat bitwise");
    /* batch splitting: item 0 of a two-item request == the single-item request (keyed per request id, item, shot) */
    c2.id = 32; c2.nqubits = NL; c2.nparams = NPAR; c2.ops = op2; c2.nops = rand_circ(op2, 9, NL, 0);
    it[1] = it[0]; it[1].circuit = &c2; it[1].kind = HYQ_AVERAGES; it[1].shots = 1000; it[1].nobs = NOBS; it[1].obs = g_obs; build_obs(NL);
    rq.nitems = 2;
    CHECK(counts_of(bs[2], &rq, kt, ct, &nt) == 0 && nt == ns && memcmp(ct, cs, ns * 8) == 0, "COUNTS batch-split bitwise");
    {
        const hyq_reply *r1, *r2; double m1[NOBS], v1[NOBS];
        CHECK(bs[0]->run(bs[0]->self, &rq, &r1) == 0, "batch avg");
        memcpy(m1, r1->results[1].mean, sizeof(m1)); memcpy(v1, r1->results[1].var, sizeof(v1));
        CHECK(bs[1]->run(bs[1]->self, &rq, &r2) == 0 && memcmp(m1, r2->results[1].mean, sizeof(m1)) == 0 && memcmp(v1, r2->results[1].var, sizeof(v1)) == 0,
              "HYQ_AVERAGES (shots 1000) nthreads 1 vs 2 bitwise");
    }
    bd->destroy(bd->self); for (t = 0; t < 3; ++t) bs[t]->destroy(bs[t]->self);
    mock_free(&m);
}

/* (5) contracts: 14Q -> HYQ_E_ARG (noiseless) / HYQ_E_UNSUPPORTED (noisy plan), HYQ_EXACT_STATE unsupported,
   quote() == run(), NOISELESS / EXACT flags */
static void test_superop_edges(void) {
    hyq_backend *b = hyq_sim_noiseless_new(HYQ_SIM_SUPEROP_2N, 0, 1); hyq_op ops[16]; hyq_circuit c; hyq_item it; hyq_request rq;
    const hyq_reply *rp; hyq_cost q; double mm[NOBS]; uint32_t fl = 0; lin_t d; lmock_t m; hyq_sim_options o; int k;
    if (!b) { CHECK(0, "noiseless SUPEROP_2N"); return; }
    memset(ops, 0, sizeof(ops)); for (k = 0; k < 14; ++k) { ops[k].gate = HYQ_H; ops[k].q[0] = k; }
    c.id = 1; c.nqubits = 14; c.nparams = 0; c.ops = ops; c.nops = 14;
    build_obs(4);
    CHECK(run_avg(b, &c, NULL, NULL, 1, 0, mm, 4, NULL) == HYQ_E_ARG, "noiseless 14Q SUPEROP must be HYQ_E_ARG: %s", b->error(b->self));
    c.nqubits = 4; c.nops = 4;
    memset(&it, 0, sizeof(it)); memset(&rq, 0, sizeof(rq)); it.circuit = &c; it.kind = HYQ_EXACT_STATE; it.fold = 1; rq.id = 2; rq.nitems = 1; rq.items = &it;
    CHECK(b->run(b->self, &rq, &rp) == HYQ_E_UNSUPPORTED, "EXACT_STATE on SUPEROP_2N must be HYQ_E_UNSUPPORTED");
    CHECK(run_avg(b, &c, NULL, NULL, 1, 0, mm, 4, &fl) == 0 && (fl & HYQ_FLAG_NOISELESS) && (fl & HYQ_FLAG_EXACT) && fabs(mm[0] - 1) < 1e-15 && fabs(mm[1]) < 1e-15,
          "H^4 |0>: <I>=1, <Z0>=0, NOISELESS|EXACT");
    it.kind = HYQ_COUNTS; it.shots = 777;
    CHECK(b->quote(b->self, &rq, &q) == 0 && b->run(b->self, &rq, &rp) == 0 && q.shots == rp->cost.shots && q.circuits == rp->cost.circuits && rp->results[0].nkeys > 1,
          "SUPEROP quote()==run()");
    b->destroy(b->self);
    lin_build(&d, 14); lm_init(&m);
    hyq_sim_options_init(&o); o.method = HYQ_SIM_SUPEROP_2N; o.cp_policy = HYQ_CP_CLIP_AER;
    b = hyq_sim_noisy_new(&d.hw, &o, lm_cb, &m, 1);
    c.nqubits = 14; c.nops = 14;
    CHECK(b && run_avg(b, &c, NULL, NULL, 1, 0, mm, 4, NULL) == HYQ_E_UNSUPPORTED, "noisy 14 active qubits must be HYQ_E_UNSUPPORTED: %s", b ? b->error(b->self) : "");
    if (b) b->destroy(b->self);
    o.cache_block_qubits = 11; CHECK(hyq_sim_noisy_new(&d.hw, &o, lm_cb, &m, 1) == NULL, "cache_block_qubits 11 -> NULL");
    lm_free(&m);
    printf("SUPEROP_2N contracts: 14Q -> -1 (noiseless) / -2 (noisy), EXACT_STATE -2, quote()==run()\n");
}

/* ------------------------------------------------------------------ HYQ_SIM_TRAJECTORIES (r014) */
static int run_avgv(hyq_backend *b, const hyq_circuit *c, const double *th, int32_t fold, uint64_t shots, size_t nobs, const hyq_observable *obs,
                    double *mean, double *var, uint32_t *flags) {
    hyq_item it; hyq_request rq; const hyq_reply *rp = NULL; int s; size_t j;
    memset(&it, 0, sizeof(it)); memset(&rq, 0, sizeof(rq));
    it.circuit = c; it.theta = th; it.kind = HYQ_AVERAGES; it.fold = fold; it.shots = shots; it.nobs = nobs; it.obs = obs;
    rq.id = 23; rq.nitems = 1; rq.items = &it;
    if ((s = b->run(b->self, &rq, &rp)) < 0) return s;
    if (rp->results[0].status < 0) return rp->results[0].status;
    for (j = 0; j < nobs; ++j) { mean[j] = rp->results[0].mean[j]; if (var) var[j] = rp->results[0].var[j]; }
    if (flags) *flags = rp->results[0].flags;
    return 0;
}
/* QWC set in the joint basis X0 Y1 Z2 X3 (rotated before the per-trajectory draw) */
#define NQWC 8
static hyq_pauli g_qt[NQWC][2];
static hyq_observable g_qwc[NQWC];
static void build_qwc(void) {
    static const uint64_t xs[NQWC] = {1, 2, 0, 8, 3, 10, 11, 1}, zs[NQWC] = {0, 2, 4, 0, 2, 6, 6, 0};
    int j;
    for (j = 0; j < NQWC; ++j) { g_qt[j][0].x = xs[j]; g_qt[j][0].z = zs[j]; g_qt[j][0].coeff = 1.0; g_qwc[j].nterms = 1; g_qwc[j].terms = g_qt[j]; }
    g_qt[7][0].coeff = 0.3; g_qt[7][1].x = 0; g_qt[7][1].z = 4; g_qt[7][1].coeff = 0.7; g_qwc[7].nterms = 2;
}
static double g_tj_worst = 0; static int g_tj_cmp = 0;
static void tj_cmp(const double *mt, const double *vt, const double *ref, size_t nobs, const char *what, int cfg, int fold) {
    size_t j;
    for (j = 0; j < nobs; ++j) {
        const double sd = sqrt(vt[j] > 0 ? vt[j] : 0), tol = 4.0 * sd > 0.015 ? 4.0 * sd : 0.015, e = fabs(mt[j] - ref[j]);
        if (e / tol > g_tj_worst) g_tj_worst = e / tol;
        ++g_tj_cmp;
        CHECK(e <= tol, "TRAJ %s cfg %d fold %d obs %d: |%.5f - %.5f| = %.4f > %.4f", what, cfg, fold, (int)j, mt[j], ref[j], e, tol);
    }
}

/* (1) statistical parity: 20k trajectories vs the exact PTM / DM / SUPEROP moments across every noise option */
static void test_traj_parity(void) {
    static const int orders[3] = {HYQ_NOISE_DEPOL_FIRST, HYQ_NOISE_THERMAL_FIRST, HYQ_NOISE_DIRECT_PTM};
    static const int models[2] = {HYQ_2Q_CORRELATED_DEPOL, HYQ_2Q_LOCAL_DEPOL};
    static const int cps[2] = {HYQ_CP_CLIP_AER, HYQ_CP_RESCALE_TIME};
    static const int folds[2] = {1, 3};
    const uint64_t SH = 20000;
    dev5_t d; mock_t m; hyq_op ops[64]; hyq_circuit c; double th[NPAR] = {0.41, -0.8, 1.9};
    int oi, mi, ci, v, fi, ncfg = 0, nfl = 0;
    mock_init(&m); dev_build(&d, 0); build_qwc();
    for (oi = 0; oi < 3; ++oi) for (mi = 0; mi < 2; ++mi) for (ci = 0; ci < 2; ++ci) for (v = 0; v < 2; ++v) {
        hyq_sim_options o; hyq_backend *ref[3], *bt, *ba; int r;
        static const int meth[3] = {HYQ_SIM_DENSITY_MAT, HYQ_SIM_PTM_PAULI, HYQ_SIM_SUPEROP_2N};
        if (oi == 2 && (mi || ci)) continue;
        hyq_sim_options_init(&o);
        o.noise_order = orders[oi]; o.two_q_noise_model = models[mi]; o.cp_policy = cps[ci];
        o.overrot_axis = (ncfg + v) % 3; o.overrot_angle_rad = o.overrot_axis ? 0.09 : 0.0; o.twirl_samples = v ? 4 : 0;
        m.twirl = (ncfg + v) & 1;
        for (r = 0; r < 3; ++r) { o.method = meth[r]; ref[r] = hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 5); }
        o.method = HYQ_SIM_TRAJECTORIES; bt = hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 77 + (uint64_t)ncfg);
        o.analytic_shots = 1; ba = hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 91 + (uint64_t)ncfg);
        CHECK(ref[0] && ref[1] && ref[2] && bt && ba, "traj parity noisy_new cfg %d", ncfg);
        if (!(ref[0] && ref[1] && ref[2] && bt && ba)) continue;
        c.id = 1400 + (uint64_t)ncfg; c.nqubits = NL; c.nparams = NPAR; c.ops = ops; c.nops = rand_circ(ops, 10, NL, 0);
        build_obs(NL);
        for (fi = 0; fi < 2; ++fi) {
            double ex[3][NOBS], eq[3][NQWC], mt[NOBS], vt[NOBS]; uint32_t fl = 99; int s = 0, j;
            for (r = 0; r < 3; ++r) {
                s |= run_avgv(ref[r], &c, th, folds[fi], 0, NOBS, g_obs, ex[r], NULL, NULL);
                s |= run_avgv(ref[r], &c, th, folds[fi], 0, NQWC, g_qwc, eq[r], NULL, NULL);
            }
            CHECK(s == 0, "traj parity refs cfg %d: %s", ncfg, ref[0]->error(ref[0]->self));
            if (s) continue;
            for (j = 0; j < NOBS; ++j) CHECK(fabs(ex[0][j] - ex[1][j]) < 1e-10 && fabs(ex[0][j] - ex[2][j]) < 1e-10, "refs disagree obs %d", j);
            /* Z-only set (16 diagonal observables): QWC, one draw per trajectory, QPU-equivalent flags */
            CHECK(run_avgv(bt, &c, th, folds[fi], SH, 16, g_obs, mt, vt, &fl) == 0 && fl == 0, "traj Z set cfg %d flags %u (%s)", ncfg, fl, bt->error(bt->self));
            for (r = 0; r < 3; ++r) tj_cmp(mt, vt, ex[r], 16, "Z-QWC", ncfg, folds[fi]);
            /* X/Y/Z QWC set: rotated measurement basis */
            CHECK(run_avgv(bt, &c, th, folds[fi], SH, NQWC, g_qwc, mt, vt, &fl) == 0 && fl == 0, "traj XY QWC cfg %d flags %u", ncfg, fl);
            for (r = 0; r < 3; ++r) tj_cmp(mt, vt, eq[r], NQWC, "XY-QWC", ncfg, folds[fi]);
            /* non-QWC random observables: per-term Bernoulli -> SYNTHETIC */
            CHECK(run_avgv(bt, &c, th, folds[fi], SH, NOBS - 16, g_obs + 16, mt, vt, &fl) == 0 && fl == HYQ_FLAG_SYNTHETIC_SHOTS, "traj Bernoulli cfg %d flags %u", ncfg, fl);
            tj_cmp(mt, vt, ex[0] + 16, NOBS - 16, "Bernoulli", ncfg, folds[fi]);
            /* analytic_shots: exact <P> per trajectory -> SYNTHETIC */
            CHECK(run_avgv(ba, &c, th, folds[fi], SH, NOBS, g_obs, mt, vt, &fl) == 0 && fl == HYQ_FLAG_SYNTHETIC_SHOTS, "traj analytic cfg %d flags %u", ncfg, fl);
            tj_cmp(mt, vt, ex[0], NOBS, "analytic", ncfg, folds[fi]);
            ++nfl;
        }
        ++ncfg;
        for (r = 0; r < 3; ++r) ref[r]->destroy(ref[r]->self);
        bt->destroy(bt->self); ba->destroy(ba->self);
    }
    printf("TRAJECTORIES parity: %d configs x fold{1,3} (%d runs), %d comparisons vs DM/PTM/SUPEROP at 20k shots, worst |d|/tol = %.3f\n",
           ncfg, nfl, g_tj_cmp, g_tj_worst);
    mock_free(&m);
}

static int tj_counts(hyq_backend *b, const hyq_circuit *c, const double *th, int32_t fold, uint64_t shots, uint64_t rid,
                     uint64_t *keys, uint64_t *cnt, size_t *nk, uint32_t *fl) {
    hyq_item it; hyq_request rq; const hyq_reply *rp = NULL; int s; size_t k;
    memset(&it, 0, sizeof(it)); memset(&rq, 0, sizeof(rq));
    it.circuit = c; it.theta = th; it.kind = HYQ_COUNTS; it.fold = fold; it.shots = shots;
    rq.id = rid; rq.nitems = 1; rq.items = &it;
    if ((s = b->run(b->self, &rq, &rp)) < 0) return s;
    *nk = rp->results[0].nkeys; *fl = rp->results[0].flags;
    for (k = 0; k < *nk; ++k) { keys[k] = rp->results[0].keys[k]; cnt[k] = rp->results[0].counts[k]; }
    return 0;
}
/* (2) COUNTS: one trajectory + readout flip per shot, Pearson chi2 against the exact DM distribution */
static void test_traj_counts(void) {
    dev5_t d; mock_t m; hyq_op ops[64]; hyq_circuit c; double th[NPAR] = {-0.3, 1.1, 0.6};
    int cfg; double pmin = 1.0;
    mock_init(&m); dev_build(&d, 0);
    for (cfg = 0; cfg < 4; ++cfg) {
        hyq_sim_options o; hyq_backend *bd, *bt; double z[16], p[16]; uint64_t keys[64], cnt[64], tot = 0; size_t nk = 0, k; uint32_t fl = 9; double pv;
        const int fold = cfg == 2 ? 3 : 1;
        hyq_sim_options_init(&o);
        o.noise_order = cfg == 0 ? HYQ_NOISE_DEPOL_FIRST : cfg == 1 ? HYQ_NOISE_THERMAL_FIRST : cfg == 2 ? HYQ_NOISE_DIRECT_PTM : HYQ_NOISE_THERMAL_FIRST;
        o.two_q_noise_model = cfg == 1 ? HYQ_2Q_LOCAL_DEPOL : HYQ_2Q_CORRELATED_DEPOL;
        o.cp_policy = cfg == 3 ? HYQ_CP_RESCALE_TIME : HYQ_CP_CLIP_AER;
        o.overrot_axis = cfg % 3; o.overrot_angle_rad = 0.11; o.twirl_samples = cfg == 3 ? 4 : 0; m.twirl = cfg & 1;
        o.method = HYQ_SIM_DENSITY_MAT; bd = hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 3);
        o.method = HYQ_SIM_TRAJECTORIES; bt = hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 4);
        CHECK(bd && bt, "traj counts new");
        if (!bd || !bt) continue;
        c.id = 1500 + (uint64_t)cfg; c.nqubits = NL; c.nparams = NPAR; c.ops = ops; c.nops = rand_circ(ops, 12, NL, 0);
        build_obs(NL);
        CHECK(run_avgv(bd, &c, th, fold, 0, 16, g_obs, z, NULL, NULL) == 0, "dm probs");
        probs16(z, p);
        CHECK(tj_counts(bt, &c, th, fold, 20000, 5, keys, cnt, &nk, &fl) == 0, "traj counts run: %s", bt->error(bt->self));
        for (k = 0; k < nk; ++k) { tot += cnt[k]; CHECK(k == 0 || keys[k] > keys[k - 1], "keys ascending"); }
        CHECK(tot == 20000 && fl == 0, "traj counts sum %llu flags %u", (unsigned long long)tot, fl);
        pv = chi2_p(p, keys, cnt, nk, 16, 20000);
        if (pv < pmin) pmin = pv;
        CHECK(pv > 1e-3, "TRAJ COUNTS chi2 cfg %d p = %.3e", cfg, pv);
        bd->destroy(bd->self); bt->destroy(bt->self);
    }
    printf("TRAJECTORIES COUNTS (20k shots, readout on, 4 noise configs) vs DENSITY_MAT: min chi2 p = %.3f\n", pmin);
    {   /* adjacent COUNTS items sharing one body with basis-change tails {none, H, SDG H} (the HHL tomography shape) */
        hyq_sim_options o; hyq_backend *bd, *bt; hyq_op tops[2][2 * NL]; hyq_circuit tl[2]; hyq_item it[3]; hyq_request rq; const hyq_reply *rp;
        int q, k2; double pm = 1.0;
        hyq_sim_options_init(&o); o.cp_policy = HYQ_CP_CLIP_AER;
        o.method = HYQ_SIM_DENSITY_MAT; bd = hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 3);
        o.method = HYQ_SIM_TRAJECTORIES; bt = hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 4);
        c.id = 1550; c.nqubits = NL; c.nparams = NPAR; c.ops = ops; c.nops = rand_circ(ops, 12, NL, 0);
        for (k2 = 0; k2 < 2; ++k2) {
            size_t nt = 0;
            for (q = 0; q < NL; ++q) {
                if (k2) { memset(&tops[k2][nt], 0, sizeof(hyq_op)); tops[k2][nt].gate = HYQ_SDG; tops[k2][nt].q[0] = q; ++nt; }
                memset(&tops[k2][nt], 0, sizeof(hyq_op)); tops[k2][nt].gate = HYQ_H; tops[k2][nt].q[0] = q; ++nt;
            }
            tl[k2].id = 1551 + (uint64_t)k2; tl[k2].nqubits = NL; tl[k2].nparams = 0; tl[k2].ops = tops[k2]; tl[k2].nops = nt;
        }
        memset(it, 0, sizeof(it)); memset(&rq, 0, sizeof(rq));
        for (k2 = 0; k2 < 3; ++k2) { it[k2].circuit = &c; it[k2].theta = th; it[k2].tail = k2 ? &tl[k2 - 1] : NULL; it[k2].kind = HYQ_COUNTS; it[k2].fold = 1; it[k2].shots = 20000; }
        rq.id = 77; rq.nitems = 3; rq.items = it;
        CHECK(bd && bt && bt->run(bt->self, &rq, &rp) == 0, "tail counts run: %s", bt ? bt->error(bt->self) : "");
        for (k2 = 0; k2 < 3 && bd && bt; ++k2) {
            hyq_item e = it[k2]; hyq_request r1; const hyq_reply *rp1; double z[16], p[16], pv;
            uint64_t keys[64], cnt[64]; size_t nk = rp->results[k2].nkeys, k;
            for (k = 0; k < nk; ++k) { keys[k] = rp->results[k2].keys[k]; cnt[k] = rp->results[k2].counts[k]; }
            build_obs(NL);
            e.kind = HYQ_AVERAGES; e.shots = 0; e.nobs = 16; e.obs = g_obs; memset(&r1, 0, sizeof(r1)); r1.id = 78; r1.nitems = 1; r1.items = &e;
            CHECK(bd->run(bd->self, &r1, &rp1) == 0, "tail dm");
            for (k = 0; k < 16; ++k) z[k] = rp1->results[0].mean[k];
            probs16(z, p);
            pv = chi2_p(p, keys, cnt, nk, 16, 20000);
            if (pv < pm) pm = pv;
            CHECK(pv > 1e-3, "TRAJ tail COUNTS item %d chi2 p = %.3e", k2, pv);
        }
        printf("TRAJECTORIES adjacent tail COUNTS items {none, H, SDG H} vs DENSITY_MAT: min chi2 p = %.3f\n", pm);
        if (bd) bd->destroy(bd->self);
        if (bt) bt->destroy(bt->self);
    }
    mock_free(&m);
}

/* (3) bitwise determinism over nthreads {1, 2, 4} (and a repeated run), 3 chunks of 4096, sampled twirls */
static void test_traj_determinism(void) {
    dev5_t d; mock_t m; hyq_op ops[64]; hyq_circuit c; double th[NPAR] = {0.2, 0.5, -1.4};
    static const int nts[4] = {1, 2, 4, 4};
    double mb[4][3][NOBS], vb[4][3][NOBS]; uint64_t kb[4][64], cb[4][64]; size_t nkb[4];
    int t, ok = 1, mode;
    mock_init(&m); dev_build(&d, 0); build_obs(NL); build_qwc(); m.twirl = 1;
    memset(mb, 0, sizeof(mb)); memset(vb, 0, sizeof(vb));
    c.id = 1600; c.nqubits = NL; c.nparams = NPAR; c.ops = ops; c.nops = rand_circ(ops, 12, NL, 0);
    for (t = 0; t < 4; ++t) {
        hyq_sim_options o; hyq_backend *b, *ba; uint32_t fl;
        hyq_sim_options_init(&o);
        o.method = HYQ_SIM_TRAJECTORIES; o.noise_order = HYQ_NOISE_THERMAL_FIRST; o.twirl_samples = 3; o.nthreads = nts[t];
        o.overrot_axis = HYQ_OVERROT_XY; o.overrot_angle_rad = 0.05;
        b = hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 1234);
        o.analytic_shots = 1; o.noise_order = HYQ_NOISE_DIRECT_PTM; ba = hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 1234);
        CHECK(b && ba, "det new");
        if (!b || !ba) return;
        CHECK(tj_counts(b, &c, th, 3, 9001, 7, kb[t], cb[t], &nkb[t], &fl) == 0, "det counts");
        CHECK(run_avgv(b, &c, th, 1, 9001, NQWC, g_qwc, mb[t][0], vb[t][0], &fl) == 0, "det qwc");
        CHECK(run_avgv(b, &c, th, 1, 9001, NOBS - 16, g_obs + 16, mb[t][1], vb[t][1], &fl) == 0, "det bernoulli");
        CHECK(run_avgv(ba, &c, th, 1, 9001, NOBS, g_obs, mb[t][2], vb[t][2], &fl) == 0, "det analytic");
        b->destroy(b->self); ba->destroy(ba->self);
    }
    for (t = 1; t < 4; ++t) {
        ok &= nkb[t] == nkb[0] && !memcmp(kb[t], kb[0], nkb[0] * sizeof(uint64_t)) && !memcmp(cb[t], cb[0], nkb[0] * sizeof(uint64_t));
        for (mode = 0; mode < 3; ++mode) ok &= !memcmp(mb[t][mode], mb[0][mode], sizeof(mb[0][0])) && !memcmp(vb[t][mode], vb[0][mode], sizeof(vb[0][0]));
    }
    CHECK(ok, "TRAJECTORIES results differ across nthreads 1/2/4");
    printf("TRAJECTORIES determinism (9001 shots = 3 chunks, twirl_samples 3, COUNTS/QWC/Bernoulli/analytic+DIRECT_PTM): nthreads 1/2/4/4 bitwise %s\n", ok ? "identical" : "DIFFERENT");
    mock_free(&m);
}

/* (4) 8Q line (identity layout, readout on): QWC Z / ZZ parity vs DM and bitwise nthreads 1 vs 4 */
static void test_traj_line(void) {
    lin_t d; lmock_t m; hyq_op ops[96]; hyq_circuit c; hyq_pauli tm[15]; hyq_observable ob[15];
    double ex[15], mt[2][15], vt[2][15]; int k, t, ok = 1;
    const int n = 8;
    lin_build(&d, n); lm_init(&m); m.twirl = 1;
    for (k = 0; k < 15; ++k) { tm[k].x = 0; tm[k].z = k < n ? 1ull << k : 3ull << (k - n); tm[k].coeff = 1.0; ob[k].nterms = 1; ob[k].terms = &tm[k]; }
    c.id = 1700; c.nqubits = n; c.nparams = 0; c.ops = ops; c.nops = lin_circ(ops, 70, n);
    for (t = 0; t < 2; ++t) {
        hyq_sim_options o; hyq_backend *bd = NULL, *bt; uint32_t fl;
        hyq_sim_options_init(&o); o.nthreads = t ? 4 : 1; o.noise_order = HYQ_NOISE_DEPOL_FIRST;
        if (!t) { o.method = HYQ_SIM_DENSITY_MAT; bd = hyq_sim_noisy_new(&d.hw, &o, lm_cb, &m, 1); }
        o.method = HYQ_SIM_TRAJECTORIES; bt = hyq_sim_noisy_new(&d.hw, &o, lm_cb, &m, 2);
        CHECK(bt && (t || bd), "line new");
        if (!bt || (!t && !bd)) return;
        if (!t) { CHECK(run_avgv(bd, &c, NULL, 1, 0, 15, ob, ex, NULL, NULL) == 0, "line dm"); bd->destroy(bd->self); }
        CHECK(run_avgv(bt, &c, NULL, 1, 20000, 15, ob, mt[t], vt[t], &fl) == 0 && fl == 0, "line traj: %s", bt->error(bt->self));
        bt->destroy(bt->self);
    }
    tj_cmp(mt[0], vt[0], ex, 15, "8Q-line", 0, 1);
    {   /* weak noise -> mostly event-free trajectories (shared walker state): random X/Y/Z Paulis, Bernoulli + analytic */
        hyq_pauli rt[12]; hyq_observable ro[12]; double er[12], mr[12], vr[12]; uint32_t fl; int an;
        for (k = 0; k < 12; ++k) { rt[k].x = rnd() & 0xffu; rt[k].z = rnd() & 0xffu; rt[k].coeff = 1.0; ro[k].nterms = 1; ro[k].terms = &rt[k]; }
        for (an = 0; an < 3; ++an) {
            hyq_sim_options o; hyq_backend *bd, *bt;
            hyq_sim_options_init(&o); o.noise_order = HYQ_NOISE_DEPOL_FIRST; o.method = HYQ_SIM_DENSITY_MAT;
            bd = hyq_sim_noisy_new(&d.hw, &o, lm_cb, &m, 1);
            o.method = HYQ_SIM_TRAJECTORIES; o.analytic_shots = an == 2;
            bt = hyq_sim_noisy_new(&d.hw, &o, lm_cb, &m, 2);
            CHECK(bd && bt, "line rnd new");
            if (!bd || !bt) break;
            CHECK(run_avgv(bd, &c, NULL, 1, 0, 12, ro, er, NULL, NULL) == 0, "line rnd dm");
            /* an == 1: single-observable requests (each one QWC -> rotated draw); else all 12 at once (non-QWC) */
            if (an == 1) { for (k = 0; k < 12; ++k) CHECK(run_avgv(bt, &c, NULL, 1, 20000, 1, ro + k, mr + k, vr + k, &fl) == 0 && fl == 0, "line rnd qwc"); }
            else CHECK(run_avgv(bt, &c, NULL, 1, 20000, 12, ro, mr, vr, &fl) == 0 && fl == HYQ_FLAG_SYNTHETIC_SHOTS, "line rnd traj");
            tj_cmp(mr, vr, er, 12, an == 0 ? "8Q-line-Bernoulli" : an == 1 ? "8Q-line-XY-QWC" : "8Q-line-analytic", an, 1);
            bd->destroy(bd->self); bt->destroy(bt->self);
        }
    }
    ok = !memcmp(mt[0], mt[1], sizeof(mt[0])) && !memcmp(vt[0], vt[1], sizeof(vt[0]));
    CHECK(ok, "8Q line nthreads 1 vs 4 differ");
    printf("TRAJECTORIES 8Q line (70 ops, 20k shots): Z/ZZ parity vs DM ok, nthreads 1 vs 4 bitwise %s\n", ok ? "identical" : "DIFFERENT");
    lm_free(&m);
}

/* (4b) O(1) jump rates on an entangled pair (r014 polemos BLOCKER-01 / candidate Trap #45): Bell pair, then 1Q gates
   on both wires with 1 - w >= 0.3 per wire, so most trajectories jump on both partners before any 2Q gate */
static void test_traj_bell_jumps(void) {
    lin_t d; lmock_t m; hyq_op ops[8]; hyq_circuit c; hyq_pauli tm[3]; hyq_observable ob[3];
    double ex[3], mt[3], vt[3], z[4], p[4]; uint64_t keys[8], cnt[8]; size_t nk = 0; uint32_t fl; int k, cfg; double pmin = 1.0;
    lin_build(&d, 2); lm_init(&m);
    for (k = 0; k < 2; ++k) { d.T1[k] = 0.1; d.T2[k] = 0.2; d.T2s[k] = 0.2; d.t1[k] = 0.0693; d.eps1[k] = 0.3; }
    d.t2[0] = 0.01; d.eps2[0] = 0.02;
    memset(ops, 0, sizeof(ops));
    ops[0].gate = HYQ_H; ops[0].q[0] = 0; ops[1].gate = HYQ_CX; ops[1].q[0] = 0; ops[1].q[1] = 1;
    ops[2].gate = HYQ_X; ops[2].q[0] = 0; ops[3].gate = HYQ_X; ops[3].q[0] = 1; ops[4].gate = HYQ_SX; ops[4].q[0] = 1;
    for (k = 0; k < 5; ++k) { ops[k].a[0].param = -1; ops[k].a[1].param = -1; ops[k].a[2].param = -1; }
    c.id = 1750; c.nqubits = 2; c.nparams = 0; c.ops = ops; c.nops = 5;
    tm[0].x = 0; tm[0].z = 3; tm[1].x = 0; tm[1].z = 1; tm[2].x = 0; tm[2].z = 2;
    for (k = 0; k < 3; ++k) { tm[k].coeff = 1.0; ob[k].nterms = 1; ob[k].terms = &tm[k]; }
    for (cfg = 0; cfg < 2; ++cfg) {
        hyq_sim_options o; hyq_backend *bd, *bt, *ba;
        hyq_sim_options_init(&o); o.cp_policy = HYQ_CP_CLIP_AER;
        o.noise_order = cfg ? HYQ_NOISE_THERMAL_FIRST : HYQ_NOISE_DEPOL_FIRST; o.two_q_noise_model = cfg ? HYQ_2Q_LOCAL_DEPOL : HYQ_2Q_CORRELATED_DEPOL;
        o.method = HYQ_SIM_DENSITY_MAT; bd = hyq_sim_noisy_new(&d.hw, &o, lm_cb, &m, 1);
        o.method = HYQ_SIM_TRAJECTORIES; bt = hyq_sim_noisy_new(&d.hw, &o, lm_cb, &m, 2);
        o.analytic_shots = 1; ba = hyq_sim_noisy_new(&d.hw, &o, lm_cb, &m, 3);
        CHECK(bd && bt && ba, "bell new");
        if (!bd || !bt || !ba) break;
        CHECK(run_avgv(bd, &c, NULL, 1, 0, 3, ob, ex, NULL, NULL) == 0, "bell dm: %s", bd->error(bd->self));
        CHECK(run_avgv(bt, &c, NULL, 1, 20000, 3, ob, mt, vt, &fl) == 0 && fl == 0, "bell traj qwc");
        tj_cmp(mt, vt, ex, 3, "Bell-jumps-QWC", cfg, 1);
        CHECK(run_avgv(ba, &c, NULL, 1, 20000, 3, ob, mt, vt, &fl) == 0, "bell traj analytic");
        tj_cmp(mt, vt, ex, 3, "Bell-jumps-analytic", cfg, 1);
        z[0] = 1.0; z[1] = ex[1]; z[2] = ex[2]; z[3] = ex[0];
        for (k = 0; k < 4; ++k) p[k] = 0.25 * (z[0] + ((k & 1) ? -z[1] : z[1]) + ((k & 2) ? -z[2] : z[2]) + (((k & 1) ^ ((k >> 1) & 1)) ? -z[3] : z[3]));
        CHECK(tj_counts(bt, &c, NULL, 1, 20000, 9, keys, cnt, &nk, &fl) == 0, "bell counts");
        { double pv = chi2_p(p, keys, cnt, nk, 4, 20000); if (pv < pmin) pmin = pv; CHECK(pv > 1e-3, "Bell-jumps COUNTS chi2 p = %.3e", pv); }
        bd->destroy(bd->self); bt->destroy(bt->self); ba->destroy(ba->self);
    }
    printf("TRAJECTORIES Bell pair with O(1) per-wire jump rates (QWC / analytic / COUNTS, 2 noise configs): parity ok, min chi2 p = %.3f\n", pmin);
    lm_free(&m);
}

/* (5) contracts: shots == 0 / EXACT_STATE -> -2 (run and quote), STRICT sub-floor -> -7, noiseless -> NULL, flags */
static void test_traj_contracts(void) {
    dev5_t d; mock_t m; hyq_op ops[64]; hyq_circuit c; double th[NPAR] = {0.1, 0.2, 0.3}, mt[NOBS], vt[NOBS];
    hyq_sim_options o; hyq_backend *b; hyq_item it; hyq_request rq; const hyq_reply *rp; hyq_cost cost; uint32_t fl;
    mock_init(&m); dev_build(&d, 0); build_obs(NL);
    CHECK(hyq_sim_noiseless_new(HYQ_SIM_TRAJECTORIES, 0, 1) == NULL, "noiseless TRAJECTORIES must be NULL");
    hyq_sim_options_init(&o); o.method = HYQ_SIM_TRAJECTORIES;
    b = hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 3);
    CHECK(b != NULL, "noisy TRAJECTORIES new");
    if (!b) return;
    c.id = 1800; c.nqubits = NL; c.nparams = NPAR; c.ops = ops; c.nops = rand_circ(ops, 6, NL, 0);
    CHECK(run_avgv(b, &c, th, 1, 0, NOBS, g_obs, mt, vt, &fl) == HYQ_E_UNSUPPORTED, "AVERAGES shots=0 must be -2");
    memset(&it, 0, sizeof(it)); memset(&rq, 0, sizeof(rq));
    it.circuit = &c; it.theta = th; it.fold = 1; rq.id = 1; rq.nitems = 1; rq.items = &it;
    it.kind = HYQ_COUNTS; it.shots = 0;
    CHECK(b->run(b->self, &rq, &rp) == HYQ_E_UNSUPPORTED && b->quote(b->self, &rq, &cost) == HYQ_E_UNSUPPORTED, "COUNTS shots=0 must be -2 (run + quote)");
    it.kind = HYQ_EXACT_STATE; it.shots = 1;
    CHECK(b->run(b->self, &rq, &rp) == HYQ_E_UNSUPPORTED && b->quote(b->self, &rq, &cost) == HYQ_E_UNSUPPORTED, "EXACT_STATE must be -2");
    it.kind = HYQ_AVERAGES; it.shots = 64; it.nobs = 0;
    CHECK(b->quote(b->self, &rq, &cost) == 0 && cost.shots == 64 && cost.circuits == 1, "quote shots");
    CHECK(b->run(b->self, &rq, &rp) == 0 && rp->results[0].status == 0 && rp->results[0].flags == 0, "AVERAGES nobs=0");
    it.kind = HYQ_COUNTS; it.shots = 1;
    CHECK(b->run(b->self, &rq, &rp) == 0 && rp->results[0].nkeys == 1 && rp->results[0].counts[0] == 1, "1-shot COUNTS");
    b->destroy(b->self);
    dev_build(&d, 1); o.cp_policy = HYQ_CP_STRICT;
    b = hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 3);
    CHECK(b && run_avgv(b, &c, th, 1, 100, 4, g_obs, mt, vt, &fl) == HYQ_E_CALIBRATION, "STRICT sub-floor must be -7");
    if (b) b->destroy(b->self);
    o.cp_policy = HYQ_CP_CLIP_AER; o.nthreads = -1;
    CHECK(hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 3) == NULL, "nthreads -1 must be NULL");
    printf("TRAJECTORIES contracts: shots=0/EXACT_STATE -> -2, STRICT sub-floor -> -7, noiseless -> NULL, QPU-equivalent flags ok\n");
    mock_free(&m);
}

int main(void) {
    test_calibration_and_contracts();
    test_wave2_regressions();
    test_noiseless_vs_ref();
    test_fused_counts();
    test_quote_and_shots();
    test_readout_fix();
    test_counts_chi2();
    test_parity_sweep();
    test_superop_edges();
    test_superop_noiseless();
    test_superop_counts();
    test_superop_line();
    test_superop_parity();
    test_traj_contracts();
    test_traj_counts();
    test_traj_determinism();
    test_traj_line();
    test_traj_bell_jumps();
    test_traj_parity();
#ifdef _OPENMP
    printf("OpenMP: on\n");
#endif
    printf("sim checks: %ld, failures: %d\n", g_checks, g_fail);
    printf(g_fail ? "R003 KILL GATE: FAIL\n" : "R003 KILL GATE: PASS\n");
    return g_fail ? 1 : 0;
}
