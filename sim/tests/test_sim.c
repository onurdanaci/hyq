/* sim/tests/test_sim.c - r003 kill gate for libhyq_sim (C99, through the frozen ABI only).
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
    o.method = HYQ_SIM_TRAJECTORIES; CHECK(hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 1) == NULL, "deferred TRAJ");
    hyq_sim_options_init(&o); o.struct_size = 4; CHECK(hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 1) == NULL, "struct_size");
    hyq_sim_options_init(&o); o.cp_policy = 9; CHECK(hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 1) == NULL, "cp_policy enum");
    hyq_sim_options_init(&o); o.overrot_angle_rad = NAN; o.overrot_axis = 1; CHECK(hyq_sim_noisy_new(&d.hw, &o, mock_cb, &m, 1) == NULL, "NaN overrot");
    CHECK(hyq_sim_noiseless_new(HYQ_SIM_SCALUQ_SV, 0, 1) == NULL && hyq_sim_noiseless_new(HYQ_SIM_QULACS_SV, 0, 1) == NULL &&
          hyq_sim_noiseless_new(HYQ_SIM_SUPEROP_2N, 0, 1) == NULL && hyq_sim_noiseless_new(HYQ_SIM_TRAJECTORIES, 0, 1) == NULL &&
          hyq_sim_noiseless_new(99, 0, 1) == NULL && hyq_sim_noiseless_new(HYQ_SIM_NATIVE_SV, -1, 1) == NULL, "noiseless deferred/invalid -> NULL");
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

int main(void) {
    test_calibration_and_contracts();
    test_wave2_regressions();
    test_noiseless_vs_ref();
    test_fused_counts();
    test_quote_and_shots();
    test_readout_fix();
    test_counts_chi2();
    test_parity_sweep();
#ifdef _OPENMP
    printf("OpenMP: on\n");
#endif
    printf("sim checks: %ld, failures: %d\n", g_checks, g_fail);
    printf(g_fail ? "R003 KILL GATE: FAIL\n" : "R003 KILL GATE: PASS\n");
    return g_fail ? 1 : 0;
}
