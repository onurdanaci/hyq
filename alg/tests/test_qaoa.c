/* alg/tests/test_qaoa.c - r016 kill gates for hyq_qaoa (brief section 4).
   (1) 8Q weighted frustrated Moebius ladder M_8 Max-Cut, p = 2, 3, MIXER_X: approximation ratio >= 0.88 and the
       decoded bitstring is an optimal cut; beats p = 0 / uniform random.
   (2) 8Q exact cover (1-in-3 SAT, unique solution): p = 3 decodes C(z*) == 0.0 under MIXER_X and MIXER_XY_RING.
   (3) XY_RING Hamming-weight conservation (n = 2, 3, 4, 8), 1Q..4Q statevector parity against an independent
       reference (diagonal phases + mixer matrices, no gate decomposition), validation, malformed replies
       (Trap #20 / #31), optimizer failures, content-hash ids (Trap #35), deterministic replay. */
#include "hyq/qaoa.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static long g_checks = 0;
static int g_fail = 0;
#define CHECK(c, ...) do { ++g_checks; if (!(c)) { ++g_fail; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint64_t g_rng = 0x1234567887654321ULL;
static double urand(void) { g_rng = g_rng * 6364136223846793005ULL + 1442695040888963407ULL; return (double)(g_rng >> 11) * (1.0 / 9007199254740992.0); }
static int popc(uint64_t v) { int c = 0; while (v) { v &= v - 1u; ++c; } return c; }

/* ------------------------------------------------------------------ fixed-point optimizer: asks x once */
typedef struct { hyq_opt base; double x[64]; int np, asked, best_rc, nan_best, nan_ask, huge, best_huge_beta; } fixopt;
static int fx_ask(void *self, size_t *n, const double **pts) {
    fixopt *f = (fixopt *)self;
    static double bad[64];
    if (f->asked) { *n = 0; *pts = NULL; return HYQ_DONE; }
    f->asked = 1; *n = f->huge ? (size_t)-1 / 4 : 1;
    if (f->nan_ask) { int i; for (i = 0; i < f->np; ++i) bad[i] = NAN; *pts = bad; return HYQ_NEED_DATA; }
    *pts = f->x;
    return HYQ_NEED_DATA; /* HYQ_OK == HYQ_DONE == 0 means "no more points" */
}
static int fx_tell(void *self, const double *v, const double *var) { (void)self; (void)v; (void)var; return HYQ_OK; }
static int fx_best(void *self, double *x, double *v) {
    fixopt *f = (fixopt *)self;
    if (f->best_rc < 0) return f->best_rc;
    memcpy(x, f->x, (size_t)f->np * sizeof(double));
    if (f->nan_best) x[0] = NAN;
    if (f->best_huge_beta) x[f->np / 2] = 9e307; /* 2 beta overflows */
    *v = 0.0;
    return HYQ_OK;
}
static const char *fx_err(void *self) { (void)self; return "fixopt"; }
static void fx_init(fixopt *f, int np, const double *x) {
    memset(f, 0, sizeof(*f));
    f->base.abi = HYQ_ABI; f->base.self = f; f->base.ask = fx_ask; f->base.tell = fx_tell; f->base.best = fx_best; f->base.error = fx_err;
    f->np = np; memcpy(f->x, x, (size_t)np * sizeof(double));
}

/* ------------------------------------------------------------------ independent reference statevector */
typedef struct { double re, im; } cpx;
static void ref_state(int n, const hyq_pauli *t, size_t nt, int p, int mixer, uint64_t init, const double *th, cpx *psi) {
    const size_t D = (size_t)1 << n;
    size_t z, i;
    int l, q, pass;
    for (z = 0; z < D; ++z) { psi[z].re = 0; psi[z].im = 0; }
    if (mixer == HYQ_QAOA_MIXER_X) for (z = 0; z < D; ++z) psi[z].re = 1.0 / sqrt((double)D);
    else psi[init].re = 1.0;
    for (l = 0; l < p; ++l) {
        const double g = th[l], b = th[p + l];
        for (z = 0; z < D; ++z) { /* exp(-i g C'(z)), C' = non-identity part */
            double c = 0, cr, ci, re = psi[z].re;
            for (i = 0; i < nt; ++i) if (t[i].z) c += (popc((uint64_t)z & t[i].z) & 1) ? -t[i].coeff : t[i].coeff;
            cr = cos(g * c); ci = -sin(g * c);
            psi[z].re = re * cr - psi[z].im * ci; psi[z].im = re * ci + psi[z].im * cr;
        }
        if (mixer == HYQ_QAOA_MIXER_X) {
            const double cb = cos(b), sb = sin(b);
            for (q = 0; q < n; ++q) for (z = 0; z < D; ++z) if (!((z >> q) & 1)) { /* cos b I - i sin b X */
                const size_t w = z | ((size_t)1 << q);
                const cpx a0 = psi[z], a1 = psi[w];
                psi[z].re = cb * a0.re + sb * a1.im; psi[z].im = cb * a0.im - sb * a1.re;
                psi[w].re = cb * a1.re + sb * a0.im; psi[w].im = cb * a1.im - sb * a0.re;
            }
        } else {
            const double cb = cos(b), sb = sin(b);
            for (pass = 0; pass < 2; ++pass) for (q = pass; q < (n == 2 ? 1 : n); q += 2) {
                const int a = q, c = (q + 1) % n;
                for (z = 0; z < D; ++z) if (((z >> a) & 1) == 1 && ((z >> c) & 1) == 0) { /* |..1_a 0_c..> <-> |..0_a 1_c..> */
                    const size_t w = (z & ~((size_t)1 << a)) | ((size_t)1 << c);
                    const cpx a0 = psi[z], a1 = psi[w];
                    psi[z].re = cb * a0.re + sb * a1.im; psi[z].im = cb * a0.im - sb * a1.re;
                    psi[w].re = cb * a1.re + sb * a0.im; psi[w].im = cb * a1.im - sb * a0.re;
                }
            }
        }
    }
}
static double ref_energy(int n, const hyq_pauli *t, size_t nt, const cpx *psi) {
    hyq_observable H; size_t z; double e = 0;
    H.nterms = nt; H.terms = t;
    for (z = 0; z < ((size_t)1 << n); ++z) e += (psi[z].re * psi[z].re + psi[z].im * psi[z].im) * hyq_qaoa_eval_cost(n, &H, (uint64_t)z);
    return e;
}

/* state of the QAOA circuit at theta through the backend's HYQ_EXACT_STATE oracle; returns 0 on success */
static int hyq_state(hyq_backend *be, int n, const hyq_observable *H, const hyq_qaoa_options *o, const double *th, double *st, uint64_t *id) {
    fixopt f; hyq_alg *a; const hyq_request *rq = NULL; hyq_item it; hyq_request r2; const hyq_reply *rep = NULL;
    int rc;
    fx_init(&f, 2 * o->depth_p, th);
    a = hyq_qaoa_new(n, H, o, &f.base);
    if (!a) return -100;
    rc = a->next(a->self, &rq);
    if (rc != HYQ_NEED_DATA || !rq || rq->nitems != 1) { a->destroy(a->self); return -101; }
    memset(&it, 0, sizeof(it));
    it.circuit = rq->items[0].circuit; it.theta = th; it.kind = HYQ_EXACT_STATE; it.fold = 1;
    if (id) *id = it.circuit->id;
    r2.id = 77; r2.nitems = 1; r2.items = &it;
    rc = be->run(be->self, &r2, &rep);
    if (rc < 0 || !rep || rep->results[0].status < 0 || !rep->results[0].state) { a->destroy(a->self); return -102; }
    memcpy(st, rep->results[0].state, 2 * ((size_t)1 << n) * sizeof(double));
    a->destroy(a->self);
    return 0;
}

typedef struct { int rc; hyq_report rep; double vals[64]; hyq_cost cost; } run_out;
/* next / run / feed by hand: hyq_run itself returns a failed item's status without feeding, so the alg's own
   Trap #20 / #31 handling is only reached this way */
static int drive(hyq_alg *a, hyq_backend *be) {
    for (;;) {
        const hyq_request *rq = NULL; const hyq_reply *rp = NULL;
        int rc = a->next(a->self, &rq);
        if (rc <= 0) return rc;
        rc = be->run(be->self, rq, &rp);
        if (rc < 0) return 1000 + rc;
        rc = a->feed(a->self, rp);
        if (rc < 0) return rc;
    }
}
static run_out run_alg(hyq_alg *a, hyq_backend *be) {
    run_out r;
    memset(&r, 0, sizeof(r));
    r.rc = hyq_run(a, be, NULL, &r.cost);
    if (r.rc >= 0 && a->report(a->self, &r.rep) == HYQ_OK) {
        memcpy(r.vals, r.rep.values, r.rep.nvalues * sizeof(double));
        r.rep.values = r.vals;
    }
    return r;
}

/* ------------------------------------------------------------------ (3a) validation */
static void test_validation(void) {
    hyq_qaoa_options o, b;
    hyq_pauli t[3] = {{0, 3, 1.0}, {0, 1, 0.5}, {0, 0, 2.0}};
    hyq_observable H = {3, t}, H0 = {0, t}, Hn = {3, NULL};
    fixopt f;
    double x[4] = {0.1, 0.2, 0.3, 0.4};
    hyq_alg *a;
    fx_init(&f, 4, x);
    hyq_qaoa_options_init(&o);
    CHECK(o.struct_size == sizeof(o) && o.depth_p == 2 && o.mixer_kind == HYQ_QAOA_MIXER_X && o.init_bitstring == 0 && o.shots_per_eval == 0 &&
          o.final_sample_shots == 0 && o.seed == 0, "options defaults");
    a = hyq_qaoa_new(2, &H, &o, &f.base);
    CHECK(a != NULL, "valid 2Q construct");
    if (a) a->destroy(a->self);
#define REJ(expr, what) do { hyq_alg *r_ = (expr); CHECK(r_ == NULL, "accepted: %s", what); if (r_) r_->destroy(r_->self); } while (0)
    REJ(hyq_qaoa_new(0, &H, &o, &f.base), "nqubits 0");
    REJ(hyq_qaoa_new(63, &H, &o, &f.base), "nqubits 63");
    REJ(hyq_qaoa_new(2, NULL, &o, &f.base), "NULL cost");
    REJ(hyq_qaoa_new(2, &H0, &o, &f.base), "nterms 0");
    REJ(hyq_qaoa_new(2, &Hn, &o, &f.base), "terms NULL");
    REJ(hyq_qaoa_new(2, &H, NULL, &f.base), "NULL opts");
    REJ(hyq_qaoa_new(2, &H, &o, NULL), "NULL opt");
    b = o; b.struct_size = sizeof(o) - 8; REJ(hyq_qaoa_new(2, &H, &b, &f.base), "struct_size");
    b = o; b.depth_p = 0; REJ(hyq_qaoa_new(2, &H, &b, &f.base), "depth 0");
    b = o; b.depth_p = -3; REJ(hyq_qaoa_new(2, &H, &b, &f.base), "depth < 0");
    b = o; b.depth_p = HYQ_QAOA_MAX_DEPTH + 1; REJ(hyq_qaoa_new(2, &H, &b, &f.base), "depth > max");
    b = o; b.mixer_kind = 0; REJ(hyq_qaoa_new(2, &H, &b, &f.base), "mixer 0");
    b = o; b.mixer_kind = 3; REJ(hyq_qaoa_new(2, &H, &b, &f.base), "mixer 3");
    b = o; b.mixer_kind = HYQ_QAOA_MIXER_XY_RING; b.init_bitstring = 4; REJ(hyq_qaoa_new(2, &H, &b, &f.base), "XY init out of range");
    {
        hyq_pauli t1[1] = {{0, 1, 1.0}}; hyq_observable H1 = {1, t1};
        b = o; b.mixer_kind = HYQ_QAOA_MIXER_XY_RING; b.init_bitstring = 1; REJ(hyq_qaoa_new(1, &H1, &b, &f.base), "XY on 1 qubit");
    }
    {
        fixopt g = f; g.base.abi = 2; g.base.self = &g; REJ(hyq_qaoa_new(2, &H, &o, &g.base), "opt abi");
        g = f; g.base.self = &g; g.base.best = NULL; REJ(hyq_qaoa_new(2, &H, &o, &g.base), "opt best NULL");
    }
    {
        hyq_pauli bad[2] = {{0, 1, 1.0}, {0, 0, 0.0}};
        hyq_observable Hb = {2, bad};
        bad[1].x = 2; bad[1].z = 0; REJ(hyq_qaoa_new(2, &Hb, &o, &f.base), "non-diagonal (x != 0)");
        CHECK(isnan(hyq_qaoa_eval_cost(2, &Hb, 1)), "eval_cost non-diagonal -> NAN");
        bad[1].x = 0; bad[1].z = 4; REJ(hyq_qaoa_new(2, &Hb, &o, &f.base), "z bit >= nqubits (Trap #19)");
        CHECK(isnan(hyq_qaoa_eval_cost(2, &Hb, 1)), "eval_cost out-of-range term -> NAN");
        bad[1].z = 1ULL << 63; REJ(hyq_qaoa_new(2, &Hb, &o, &f.base), "z bit 63");
        bad[1].z = 2; bad[1].coeff = NAN; REJ(hyq_qaoa_new(2, &Hb, &o, &f.base), "NaN coeff");
        bad[1].coeff = INFINITY; REJ(hyq_qaoa_new(2, &Hb, &o, &f.base), "Inf coeff");
        CHECK(isnan(hyq_qaoa_eval_cost(2, &Hb, 1)), "eval_cost Inf coeff -> NAN");
        bad[0].z = 2; bad[0].coeff = 1.5e308; bad[1].z = 2; bad[1].coeff = 1.5e308;
        REJ(hyq_qaoa_new(2, &Hb, &o, &f.base), "merged coefficient overflows");
    }
    CHECK(isnan(hyq_qaoa_eval_cost(2, &H, 4)), "eval_cost bitstring >= 2^n");
    CHECK(isnan(hyq_qaoa_eval_cost(0, &H, 0)) && isnan(hyq_qaoa_eval_cost(63, &H, 0)) && isnan(hyq_qaoa_eval_cost(2, NULL, 0)) &&
          isnan(hyq_qaoa_eval_cost(2, &H0, 0)) && isnan(hyq_qaoa_eval_cost(2, &Hn, 0)), "eval_cost argument checks");
    CHECK(hyq_qaoa_eval_cost(2, &H, 0) == 3.5 && hyq_qaoa_eval_cost(2, &H, 1) == 0.5 && hyq_qaoa_eval_cost(2, &H, 2) == 1.5 &&
          hyq_qaoa_eval_cost(2, &H, 3) == 2.5, "eval_cost values (%g %g %g %g)", hyq_qaoa_eval_cost(2, &H, 0), hyq_qaoa_eval_cost(2, &H, 1),
          hyq_qaoa_eval_cost(2, &H, 2), hyq_qaoa_eval_cost(2, &H, 3));
    hyq_qaoa_options_init(NULL);
#undef REJ
}

/* ------------------------------------------------------------------ (3b) parity + Hamming weight */
static size_t rand_cost(int n, hyq_pauli *t) {
    size_t k = 0;
    int i;
    t[k].x = 0; t[k].z = 0; t[k].coeff = 0.7; ++k;                     /* identity offset */
    for (i = 0; i < 2 * n + 2; ++i) {
        uint64_t z = 0;
        while (!z) z = (uint64_t)(urand() * (double)(1u << n)) & ((1ULL << n) - 1u);
        t[k].x = 0; t[k].z = z; t[k].coeff = 2.0 * urand() - 1.0; ++k;
    }
    t[k] = t[1]; t[k].coeff = 0.25; ++k;                                  /* duplicate mask: merged */
    t[k].x = 0; t[k].z = (1ULL << n) - 1u; t[k].coeff = 0.6; ++k;          /* weight-n term (CNOT ladder for n >= 3) */
    return k;
}
static void test_parity(hyq_backend *be) {
    int n, p, mx, rep;
    double worst = 0, worst_e = 0, leak_worst = 0;
    for (n = 1; n <= 4; ++n) for (mx = 1; mx <= 2; ++mx) for (p = 1; p <= 3; ++p) for (rep = 0; rep < 3; ++rep) {
        hyq_pauli t[16]; size_t nt;
        hyq_observable H;
        hyq_qaoa_options o;
        double th[6], st[32], d = 0;
        cpx ref[16];
        int i, rc;
        size_t z;
        if (mx == HYQ_QAOA_MIXER_XY_RING && n < 2) continue;
        nt = rand_cost(n, t); H.nterms = nt; H.terms = t;
        hyq_qaoa_options_init(&o); o.depth_p = p; o.mixer_kind = mx;
        if (mx == HYQ_QAOA_MIXER_XY_RING) o.init_bitstring = (uint64_t)(urand() * (double)(1u << n)) & ((1ULL << n) - 1u);
        for (i = 0; i < 2 * p; ++i) th[i] = 4.0 * urand() - 2.0;
        rc = hyq_state(be, n, &H, &o, th, st, NULL);
        CHECK(rc == 0, "hyq_state n=%d p=%d mixer=%d rc=%d", n, p, mx, rc);
        if (rc) continue;
        ref_state(n, t, nt, p, mx, o.init_bitstring, th, ref);
        for (z = 0; z < ((size_t)1 << n); ++z) { const double dr = fabs(st[2 * z] - ref[z].re), di = fabs(st[2 * z + 1] - ref[z].im); if (dr > d) d = dr; if (di > d) d = di; }
        if (d > worst) worst = d;
        {   /* the alg's own energy at theta equals the reference <H_C> (identity offset included) */
            fixopt f; hyq_alg *a; run_out r; double e;
            fx_init(&f, 2 * p, th);
            a = hyq_qaoa_new(n, &H, &o, &f.base);
            r = run_alg(a, be);
            e = ref_energy(n, t, nt, ref);
            CHECK(r.rc == HYQ_DONE && r.rep.nvalues == (size_t)(3 + 2 * p) && r.rep.converged == 1, "parity run n=%d p=%d rc=%d", n, p, r.rc);
            if (r.rc == HYQ_DONE && fabs(r.vals[0] - e) > worst_e) worst_e = fabs(r.vals[0] - e);
            CHECK(r.rc != HYQ_DONE || (r.vals[1] == -1.0 && r.vals[2] == 0.0 && memcmp(r.vals + 3, th, (size_t)(2 * p) * sizeof(double)) == 0 && r.rep.error == 0.0 &&
                                       (r.rep.flags & HYQ_FLAG_EXACT)), "report layout n=%d p=%d", n, p);
            a->destroy(a->self);
        }
    }
    CHECK(worst <= 1e-12 && worst_e <= 1e-12, "1Q..4Q statevector parity: amplitudes %.3e, energy %.3e", worst, worst_e);
    /* XY_RING Hamming-weight conservation n in {2, 3, 4, 8} */
    {
        static const int ns[4] = {2, 3, 4, 8};
        int k;
        for (k = 0; k < 4; ++k) for (rep = 0; rep < 6; ++rep) {
            const int nn = ns[k];
            hyq_pauli t[32]; size_t nt;
            hyq_observable H;
            hyq_qaoa_options o;
            double th[6], *st = (double *)malloc(2 * 256 * sizeof(double)), leak = 0, d = 0;
            cpx *ref = (cpx *)malloc(256 * sizeof(cpx));
            int i, w;
            size_t z;
            nt = rand_cost(nn, t); H.nterms = nt; H.terms = t;
            hyq_qaoa_options_init(&o); o.depth_p = 3; o.mixer_kind = HYQ_QAOA_MIXER_XY_RING;
            o.init_bitstring = (uint64_t)(urand() * (double)(1u << nn)) & ((1ULL << nn) - 1u);
            w = popc(o.init_bitstring);
            for (i = 0; i < 6; ++i) th[i] = 6.0 * urand() - 3.0;
            if (hyq_state(be, nn, &H, &o, th, st, NULL) != 0) { CHECK(0, "XY state n=%d", nn); free(st); free(ref); continue; }
            ref_state(nn, t, nt, 3, HYQ_QAOA_MIXER_XY_RING, o.init_bitstring, th, ref);
            for (z = 0; z < ((size_t)1 << nn); ++z) {
                if (popc((uint64_t)z) != w) leak += st[2 * z] * st[2 * z] + st[2 * z + 1] * st[2 * z + 1];
                if (fabs(st[2 * z] - ref[z].re) > d) d = fabs(st[2 * z] - ref[z].re);
                if (fabs(st[2 * z + 1] - ref[z].im) > d) d = fabs(st[2 * z + 1] - ref[z].im);
            }
            if (leak > leak_worst) leak_worst = leak;
            CHECK(leak < 1e-14 && d <= 1e-12, "XY_RING n=%d weight %d: leakage %.3e, parity %.3e", nn, w, leak, d);
            free(st); free(ref);
        }
    }
    printf("  parity: 1Q..4Q amplitudes %.2e, energy %.2e; XY_RING worst Hamming leakage %.2e (n = 2, 3, 4, 8)\n", worst, worst_e, leak_worst);
}

/* ------------------------------------------------------------------ optimizer multi-start driver */
typedef struct { double e, zc, ratio; uint64_t z; double th[16]; int ok; uint32_t flags; double err; } qres;
static qres solve(hyq_backend *be, int n, const hyq_observable *H, const hyq_qaoa_options *o, int starts, size_t evals) {
    qres best;
    int s;
    memset(&best, 0, sizeof(best));
    for (s = 0; s < starts; ++s) {
        hyq_cobyla_options co;
        double x0[16];
        hyq_opt *opt;
        hyq_alg *a;
        run_out r;
        int i;
        const int p = o->depth_p;
        for (i = 0; i < p; ++i) {
            if (s == 0) { x0[i] = 0.4 * (i + 1) / p; x0[p + i] = 0.4 * (p - i) / p; } /* linear-ramp schedule */
            else { x0[i] = 1.6 * urand(); x0[p + i] = 1.6 * urand(); }
        }
        hyq_cobyla_options_init(&co); co.max_evals = evals; co.rhobeg = 0.3; co.rhoend = 1e-6;
        opt = hyq_cobyla_new((size_t)(2 * p), x0, &co);
        a = hyq_qaoa_new(n, H, o, opt);
        if (!opt || !a) { CHECK(0, "solve construct"); if (a) a->destroy(a->self); if (opt) opt->destroy(opt->self); continue; }
        r = run_alg(a, be);
        CHECK(r.rc == HYQ_DONE, "solve run rc=%d (%s)", r.rc, a->error(a->self));
        if (r.rc == HYQ_DONE && (!best.ok || r.vals[0] < best.e)) {
            best.ok = 1; best.e = r.vals[0]; best.z = (uint64_t)r.vals[1]; best.zc = r.vals[2]; best.flags = r.rep.flags; best.err = r.rep.error;
            memcpy(best.th, r.vals + 3, (size_t)(2 * p) * sizeof(double));
        }
        a->destroy(a->self); opt->destroy(opt->self);
    }
    return best;
}

/* ------------------------------------------------------------------ (1) Moebius ladder M_8 */
static size_t m8_terms(hyq_pauli *t) {
    size_t k = 0;
    int i;
    for (i = 0; i < 8; ++i) { t[k].x = 0; t[k].z = (1ULL << i) | (1ULL << ((i + 1) % 8)); t[k].coeff = 1.0; ++k; }
    for (i = 0; i < 4; ++i) { t[k].x = 0; t[k].z = (1ULL << i) | (1ULL << (i + 4)); t[k].coeff = 1.4; ++k; }
    return k;
}
static void test_m8(hyq_backend *be) {
    hyq_pauli t[12];
    hyq_observable H;
    double cmin = 1e300, cmax = -1e300, mean = 0;
    uint64_t z;
    int p;
    H.nterms = m8_terms(t); H.terms = t;
    for (z = 0; z < 256; ++z) { const double c = hyq_qaoa_eval_cost(8, &H, z); if (c < cmin) cmin = c; if (c > cmax) cmax = c; mean += c / 256.0; }
    CHECK(fabs(cmin + 9.6) < 1e-12 && fabs(cmax - 13.6) < 1e-12, "M_8 spectrum [%g, %g]", cmin, cmax);
    for (p = 2; p <= 3; ++p) {
        hyq_qaoa_options o;
        qres r;
        double ratio, r0 = (cmax - mean) / (cmax - cmin);
        hyq_qaoa_options_init(&o); o.depth_p = p; o.final_sample_shots = 1024; o.seed = 11;
        r = solve(be, 8, &H, &o, 10, 600);
        ratio = (cmax - r.e) / (cmax - cmin);
        CHECK(r.ok && ratio >= 0.88, "M_8 p=%d ratio %.4f < 0.88 (E = %.4f)", p, ratio, r.e);
        CHECK(r.ok && r.zc == cmin && hyq_qaoa_eval_cost(8, &H, r.z) == cmin, "M_8 p=%d decoded z=%llu cost %g is not an optimal cut (%g)", p, (unsigned long long)r.z, r.zc, cmin);
        CHECK(ratio > r0 + 0.2, "M_8 p=%d ratio %.4f does not decisively beat p = 0 / uniform random %.4f", p, ratio, r0);
        printf("  M_8 p=%d: <H_C> = %.6f, ratio %.4f (p=0 / uniform %.4f), decoded z=%llu cut cost %g = C_min %g, max cut %.1f\n",
               p, r.e, ratio, r0, (unsigned long long)r.z, r.zc, cmin, (cmax - cmin) / 2.0);
    }
}

/* ------------------------------------------------------------------ (2) exact cover / 1-in-3 SAT */
static const int EC[10][3] = {{0, 4, 7}, {1, 2, 4}, {1, 5, 7}, {0, 2, 4}, {3, 5, 7}, {2, 6, 7}, {3, 4, 7}, {1, 2, 5}, {0, 5, 7}, {3, 4, 5}};
static size_t ec_terms(hyq_pauli *t) { /* sum_c (x_a + x_b + x_c - 1)^2, x = (1 - Z) / 2: S = 1/2 - (Z_a + Z_b + Z_c) / 2 */
    size_t k = 0;
    int c, i, j;
    for (c = 0; c < 10; ++c) {
        uint64_t m[4]; double v[4];
        m[0] = 0; v[0] = 0.5;
        for (i = 0; i < 3; ++i) { m[i + 1] = 1ULL << EC[c][i]; v[i + 1] = -0.5; }
        for (i = 0; i < 4; ++i) for (j = 0; j < 4; ++j) { t[k].x = 0; t[k].z = m[i] ^ m[j]; t[k].coeff = v[i] * v[j]; ++k; }
    }
    return k; /* 160 unmerged terms: exercises the merge */
}
static void test_exact_cover(hyq_backend *be) {
    hyq_pauli t[160];
    hyq_observable H;
    uint64_t z;
    int nzero = 0, mx;
    double mean = 0, mean4 = 0;
    H.nterms = ec_terms(t); H.terms = t;
    for (z = 0; z < 256; ++z) {
        double want = 0; int c;
        for (c = 0; c < 10; ++c) { const int s = (int)((z >> EC[c][0]) & 1) + (int)((z >> EC[c][1]) & 1) + (int)((z >> EC[c][2]) & 1) - 1; want += s * s; }
        CHECK(hyq_qaoa_eval_cost(8, &H, z) == want, "exact-cover cost z=%llu: %g vs %g", (unsigned long long)z, hyq_qaoa_eval_cost(8, &H, z), want);
        if (want == 0) nzero += 1;
        mean += want / 256.0;
        if (popc(z) == 4) mean4 += want / 70.0;
    }
    CHECK(nzero == 1 && hyq_qaoa_eval_cost(8, &H, 75) == 0.0, "exact cover has the unique solution z* = 75");
    for (mx = 1; mx <= 2; ++mx) {
        hyq_qaoa_options o;
        qres r;
        hyq_qaoa_options_init(&o); o.depth_p = 3; o.mixer_kind = mx; o.final_sample_shots = 1024; o.seed = 5;
        /* weight 4 = weight of z*; Neel state 0x55 (C = 9, near the weight-4 mean 7.86). 0x0F is a trap: C = 3 and
           beta = 0 is a stationary point from any basis state, so optimizers never leave it */
        if (mx == HYQ_QAOA_MIXER_XY_RING) o.init_bitstring = 0x55;
        r = solve(be, 8, &H, &o, 6, 500);
        CHECK(r.ok && r.z == 75 && r.zc == 0.0, "exact cover mixer=%d decoded z=%llu C=%g", mx, (unsigned long long)r.z, r.zc);
        printf("  exact cover p=3 %s: <H_C> = %.4f (uniform %s %.4f), decoded z=%llu C(z) = %g\n", mx == 1 ? "MIXER_X      " : "MIXER_XY_RING",
               r.e, mx == 1 ? "over all z" : "over weight 4", mx == 1 ? mean : mean4, (unsigned long long)r.z, r.zc);
    }
}

/* ------------------------------------------------------------------ (3c) malformed replies (Trap #20 / #31) */
enum { EV_NONE, EV_NKEYS0, EV_KEYS_NULL, EV_COUNTS_NULL, EV_KEY_RANGE, EV_SUM_LOW, EV_OVERFLOW, EV_ORDER, EV_DUP, EV_CNT_STATUS,
       EV_VAR_NULL, EV_MEAN_NAN, EV_VAR_NEG, EV_MEAN_NULL, EV_AVG_STATUS, EV_MEAN_HUGE };
typedef struct { hyq_backend base; hyq_backend *in; int mode; hyq_reply rep; hyq_result res[8]; uint64_t keys[1024], counts[1024]; double mean[8], var[8]; } evil_t;
static int ev_run(void *self, const hyq_request *req, const hyq_reply **out) {
    evil_t *e = (evil_t *)self;
    const hyq_reply *r = NULL;
    size_t k;
    int rc = e->in->run(e->in->self, req, &r);
    if (rc < 0) return rc;
    e->rep = *r;
    for (k = 0; k < r->nitems && k < 8; ++k) e->res[k] = r->results[k];
    e->rep.results = e->res;
    for (k = 0; k < r->nitems && k < 8; ++k) {
        hyq_result *x = &e->res[k];
        const int nq = req->items[k].circuit->nqubits;
        if (req->items[k].kind == HYQ_COUNTS && x->nkeys <= 1024) {
            memcpy(e->keys, x->keys, x->nkeys * sizeof(uint64_t)); memcpy(e->counts, x->counts, x->nkeys * sizeof(uint64_t));
            x->keys = e->keys; x->counts = e->counts;
            switch (e->mode) {
                case EV_NKEYS0: x->nkeys = 0; break;
                case EV_KEYS_NULL: x->keys = NULL; break;
                case EV_COUNTS_NULL: x->counts = NULL; break;
                case EV_KEY_RANGE: e->keys[x->nkeys - 1] |= 1ULL << nq; break;
                case EV_SUM_LOW: e->counts[0] -= 1; break;
                case EV_OVERFLOW: e->counts[0] = UINT64_MAX; break;
                case EV_ORDER: if (x->nkeys >= 2) { uint64_t s = e->keys[0]; e->keys[0] = e->keys[1]; e->keys[1] = s; } break;
                case EV_DUP: if (x->nkeys >= 2) e->keys[1] = e->keys[0]; break;
                case EV_CNT_STATUS: x->status = HYQ_E_NUMERIC; x->nkeys = 0; x->keys = NULL; x->counts = NULL; break;
                default: break;
            }
        }
        if (req->items[k].kind == HYQ_AVERAGES) {
            e->mean[k] = x->mean ? x->mean[0] : 0.0; e->var[k] = x->var ? x->var[0] : 0.0;
            x->mean = x->mean ? &e->mean[k] : NULL; x->var = x->var ? &e->var[k] : NULL;
            switch (e->mode) {
                case EV_VAR_NULL: x->var = NULL; break;
                case EV_MEAN_NAN: e->mean[k] = NAN; break;
                case EV_VAR_NEG: e->var[k] = -1.0; x->var = &e->var[k]; break;
                case EV_MEAN_NULL: x->mean = NULL; break;
                case EV_AVG_STATUS: x->status = HYQ_E_UNSUPPORTED; x->mean = NULL; x->var = NULL; break;
                case EV_MEAN_HUGE: e->mean[k] = 1.7e308; break;
                default: break;
            }
        }
    }
    *out = &e->rep;
    return HYQ_OK;
}
static const char *ev_err(void *self) { (void)self; return "evil"; }
static void ev_destroy(void *self) { (void)self; }
static void test_malformed(hyq_backend *be) {
    static const struct { int mode; uint64_t spe; int want; const char *name; } cases[] = {
        {EV_NKEYS0, 0, HYQ_E_BACKEND, "COUNTS nkeys == 0"}, {EV_KEYS_NULL, 0, HYQ_E_BACKEND, "COUNTS keys NULL"},
        {EV_COUNTS_NULL, 0, HYQ_E_BACKEND, "COUNTS counts NULL"}, {EV_KEY_RANGE, 0, HYQ_E_BACKEND, "COUNTS key >= 2^n"},
        {EV_SUM_LOW, 0, HYQ_E_BACKEND, "COUNTS sum != shots"}, {EV_OVERFLOW, 0, HYQ_E_BACKEND, "COUNTS overflow-safe sum"},
        {EV_ORDER, 0, HYQ_E_BACKEND, "COUNTS keys unordered"}, {EV_DUP, 0, HYQ_E_BACKEND, "COUNTS duplicate key"},
        {EV_CNT_STATUS, 0, HYQ_E_NUMERIC, "COUNTS status < 0 with NULL payload (Trap #20)"},
        {EV_VAR_NULL, 256, HYQ_E_NUMERIC, "sampled AVERAGES var == NULL"}, {EV_MEAN_NAN, 0, HYQ_E_NUMERIC, "AVERAGES mean NaN"},
        {EV_VAR_NEG, 0, HYQ_E_NUMERIC, "AVERAGES var < 0"}, {EV_MEAN_NULL, 0, HYQ_E_NUMERIC, "AVERAGES mean NULL"},
        {EV_AVG_STATUS, 0, HYQ_E_UNSUPPORTED, "AVERAGES status < 0 with NULL payload (Trap #20)"},
        {EV_MEAN_HUGE, 0, HYQ_E_NUMERIC, "mean + e_const overflows binary64"}
    };
    hyq_pauli t[3] = {{0, 3, 1.0}, {0, 1, 0.5}, {0, 0, 1.7e308}};
    size_t c;
    for (c = 0; c < sizeof(cases) / sizeof(cases[0]); ++c) {
        evil_t e;
        fixopt f;
        hyq_qaoa_options o;
        hyq_observable H;
        double th[2] = {0.3, 0.2};
        hyq_alg *a;
        run_out r;
        memset(&e, 0, sizeof(e));
        e.base.abi = HYQ_ABI; e.base.self = &e; e.base.run = ev_run; e.base.error = ev_err; e.base.destroy = ev_destroy; e.in = be; e.mode = cases[c].mode;
        hyq_qaoa_options_init(&o); o.depth_p = 1; o.shots_per_eval = cases[c].spe; o.final_sample_shots = 256;
        H.terms = t; H.nterms = cases[c].mode == EV_MEAN_HUGE ? 3 : 2;
        fx_init(&f, 2, th);
        a = hyq_qaoa_new(2, &H, &o, &f.base);
        r.rc = drive(a, &e.base);
        CHECK(r.rc == cases[c].want, "%s: rc %d, want %d (%s)", cases[c].name, r.rc, cases[c].want, a->error(a->self));
        {
            hyq_report rp;
            CHECK(a->report(a->self, &rp) == cases[c].want, "%s: report after failure", cases[c].name);
        }
        a->destroy(a->self);
    }
    {   /* sanity: the pass-through wrapper itself runs cleanly */
        evil_t e; fixopt f; hyq_qaoa_options o; hyq_observable H; double th[2] = {0.3, 0.2}; hyq_alg *a; run_out r;
        memset(&e, 0, sizeof(e));
        e.base.abi = HYQ_ABI; e.base.self = &e; e.base.run = ev_run; e.base.error = ev_err; e.base.destroy = ev_destroy; e.in = be; e.mode = EV_NONE;
        hyq_qaoa_options_init(&o); o.depth_p = 1; o.final_sample_shots = 256;
        H.terms = t; H.nterms = 2;
        fx_init(&f, 2, th);
        a = hyq_qaoa_new(2, &H, &o, &f.base);
        r = run_alg(a, &e.base);
        CHECK(r.rc == HYQ_DONE && r.vals[1] >= 0.0 && r.vals[1] < 4.0 && r.vals[2] == hyq_qaoa_eval_cost(2, &H, (uint64_t)r.vals[1]), "pass-through wrapper run");
        a->destroy(a->self);
    }
}

/* ------------------------------------------------------------------ (3d) optimizer failures, ids, constant cost, replay, shots */
static void test_misc(hyq_backend *be) {
    hyq_pauli t[2] = {{0, 3, 1.0}, {0, 1, 0.5}};
    hyq_observable H = {2, t};
    hyq_qaoa_options o;
    double th[2] = {0.3, 0.2};
    hyq_qaoa_options_init(&o); o.depth_p = 1;
    {
        fixopt f; hyq_alg *a; run_out r;
        fx_init(&f, 2, th); f.best_rc = HYQ_E_NUMERIC;
        a = hyq_qaoa_new(2, &H, &o, &f.base); r = run_alg(a, be);
        CHECK(r.rc == HYQ_E_NUMERIC && strstr(a->error(a->self), "optimizer best failed"), "opt->best < 0 propagated: %d", r.rc);
        a->destroy(a->self);
        fx_init(&f, 2, th); f.nan_best = 1;
        a = hyq_qaoa_new(2, &H, &o, &f.base); r = run_alg(a, be);
        CHECK(r.rc == HYQ_E_NUMERIC && strstr(a->error(a->self), "non-finite parameters"), "non-finite th_best rejected: %d", r.rc);
        a->destroy(a->self);
        fx_init(&f, 2, th); f.huge = 1;
        a = hyq_qaoa_new(2, &H, &o, &f.base);
        CHECK(drive(a, be) == HYQ_E_MEMORY && strstr(a->error(a->self), "out of memory"), "npts = SIZE_MAX / 4 refused without overflow");
        a->destroy(a->self);
        fx_init(&f, 2, th); f.nan_ask = 1;
        a = hyq_qaoa_new(2, &H, &o, &f.base); r = run_alg(a, be);
        CHECK(r.rc == HYQ_E_NUMERIC && strstr(a->error(a->self), "non-finite point"), "non-finite asked point rejected: %d", r.rc);
        a->destroy(a->self);
    }
    {   /* Trap #35: ids follow content; a new handle at a reused address with a different cost gets a different id */
        double st[8]; uint64_t id1 = 0, id2 = 0, id3 = 0;
        hyq_pauli t2[2] = {{0, 3, 1.0}, {0, 1, -0.5}};
        hyq_observable H2 = {2, t2};
        CHECK(hyq_state(be, 2, &H, &o, th, st, &id1) == 0 && hyq_state(be, 2, &H2, &o, th, st, &id2) == 0 && hyq_state(be, 2, &H, &o, th, st, &id3) == 0, "id states");
        CHECK(id1 != 0 && id2 != 0 && id1 != id2 && id1 <= UINT64_MAX - 3, "content-hash ids differ for different costs (%llx %llx)", (unsigned long long)id1, (unsigned long long)id2);
    }
    {   /* constant cost: no quantum work in the loop, decode still runs */
        hyq_pauli tc[2] = {{0, 0, 2.0}, {0, 0, 0.5}};
        hyq_observable Hc = {2, tc};
        fixopt f; hyq_alg *a; run_out r;
        hyq_qaoa_options oc = o; oc.final_sample_shots = 64;
        fx_init(&f, 2, th);
        a = hyq_qaoa_new(3, &Hc, &oc, &f.base); r = run_alg(a, be);
        CHECK(r.rc == HYQ_DONE && r.vals[0] == 2.5 && r.vals[2] == 2.5 && r.vals[1] >= 0.0 && r.vals[1] < 8.0 && r.cost.circuits == 1,
              "constant cost: E %g, sampled %g C %g, circuits %llu", r.vals[0], r.vals[1], r.vals[2], (unsigned long long)r.cost.circuits);
        a->destroy(a->self);
    }
    {   /* deterministic bitwise replay: same seeds => identical report */
        hyq_pauli tm[12]; hyq_observable Hm; hyq_qaoa_options om; run_out r[2]; int k;
        Hm.nterms = m8_terms(tm); Hm.terms = tm;
        hyq_qaoa_options_init(&om); om.depth_p = 2; om.shots_per_eval = 2048; om.final_sample_shots = 512; om.seed = 3;
        for (k = 0; k < 2; ++k) {
            hyq_backend *b2 = hyq_ref_statevector_new(99);
            hyq_spsa_options so; double x0[4] = {0.2, 0.4, 0.4, 0.2}; hyq_opt *op; hyq_alg *a;
            hyq_spsa_options_init(&so); so.max_evals = 120; so.seed = 17;
            op = hyq_spsa_new(4, x0, &so);
            a = hyq_qaoa_new(8, &Hm, &om, op);
            r[k] = run_alg(a, b2);
            a->destroy(a->self); op->destroy(op->self); b2->destroy(b2->self);
        }
        CHECK(r[0].rc == HYQ_DONE && r[1].rc == HYQ_DONE && r[0].rep.nvalues == 7 && memcmp(r[0].vals, r[1].vals, 7 * sizeof(double)) == 0 &&
              r[0].rep.error == r[1].rep.error && r[0].rep.flags == r[1].rep.flags && r[0].cost.shots == r[1].cost.shots, "bitwise replay at the same seeds");
        CHECK(r[0].rc == HYQ_DONE && r[0].rep.error > 0.0 && isfinite(r[0].rep.error) && !(r[0].rep.flags & HYQ_FLAG_EXACT) && r[0].vals[1] >= 0.0,
              "shot mode: error %.3e flags 0x%x", r[0].rep.error, (unsigned)r[0].rep.flags);
        printf("  replay: SPSA + shots (2048/eval, 512 final) bitwise identical; <H_C> = %.4f +- %.4f, decoded z=%.0f\n", r[0].vals[0], r[0].rep.error, r[0].vals[1]);
    }
}

/* ------------------------------------------------------------------ re-strike #1 (03_polemos on 6abb182) */
static void test_restrike1(hyq_backend *be) {
    hyq_qaoa_options o;
    fixopt f;
    hyq_alg *a, *a2;
    hyq_qaoa_options_init(&o); o.depth_p = 1; o.shots_per_eval = 100; o.final_sample_shots = 100;
    {   /* BLOCKER-01: the RZ / RZZ scale 2 c must be finite */
        hyq_pauli t1[1] = {{0, 1, 1e308}}, t2[1] = {{0, 1, 8e307}};
        hyq_observable H1 = {1, t1}, H2 = {1, t2};
        double th[2] = {0.0, 0.1};
        fx_init(&f, 2, th);
        a = hyq_qaoa_new(1, &H1, &o, &f.base);
        CHECK(a == NULL, "coeff 1e308 (2 c = Inf) rejected at construction");
        if (a) a->destroy(a->self);
        a = hyq_qaoa_new(1, &H2, &o, &f.base);
        CHECK(a != NULL, "coeff 8e307 (2 c finite) accepted");
        if (a) {
            fixopt g; double tg[2] = {10.0, 0.1};
            a->destroy(a->self);
            fx_init(&g, 2, tg);                      /* (2 c) gamma = 1.6e309 overflows */
            a = hyq_qaoa_new(1, &H2, &o, &g.base);
            CHECK(drive(a, be) == HYQ_E_NUMERIC && strstr(a->error(a->self), "gate angle"), "cost angle 2 c gamma overflow rejected: %s", a->error(a->self));
            a->destroy(a->self);
        }
    }
    {   /* BLOCKER-01: beta = 9e307 -> RX angle 2 beta = Inf (Carbon's reproducer: H = -Z_0, 100 shots) */
        hyq_pauli t[1] = {{0, 1, -1.0}};
        hyq_observable H = {1, t};
        double th[2] = {0.0, 9e307};
        fx_init(&f, 2, th);
        a = hyq_qaoa_new(1, &H, &o, &f.base);
        CHECK(drive(a, be) == HYQ_E_NUMERIC && strstr(a->error(a->self), "gate angle"), "MIXER_X beta = 9e307 rejected: %s", a->error(a->self));
        a->destroy(a->self);
        {
            double tb[2] = {0.0, 0.3};
            fx_init(&f, 2, tb); f.best_huge_beta = 1;
            a = hyq_qaoa_new(1, &H, &o, &f.base);
            CHECK(drive(a, be) == HYQ_E_NUMERIC && strstr(a->error(a->self), "best returned"), "opt->best with 2 beta overflow rejected: %s", a->error(a->self));
            a->destroy(a->self);
        }
        {   /* XY_RING applies beta itself (PAULI_ROT scale 1): 9e307 is a finite, legal angle */
            hyq_pauli t2[1] = {{0, 3, 1.0}};
            hyq_observable H2 = {1, t2};
            hyq_qaoa_options ox = o; ox.mixer_kind = HYQ_QAOA_MIXER_XY_RING; ox.init_bitstring = 1;
            fx_init(&f, 2, th);
            a = hyq_qaoa_new(2, &H2, &ox, &f.base);
            CHECK(drive(a, be) == HYQ_DONE, "XY_RING beta = 9e307 (finite angle) runs: %s", a->error(a->self));
            a->destroy(a->self);
        }
    }
    {   /* MEDIUM-01: ids are content + seed only: two live handles (different addresses) agree; seeds differ */
        hyq_pauli t[2] = {{0, 3, 1.0}, {0, 1, 0.5}};
        hyq_observable H = {2, t};
        double th[2] = {0.3, 0.2};
        fixopt g;
        const hyq_request *r1 = NULL, *r2 = NULL;
        fx_init(&f, 2, th); fx_init(&g, 2, th);
        o.shots_per_eval = 0; o.seed = 42;
        a = hyq_qaoa_new(2, &H, &o, &f.base); a2 = hyq_qaoa_new(2, &H, &o, &g.base);
        CHECK(a && a2 && a->next(a->self, &r1) == HYQ_NEED_DATA && a2->next(a2->self, &r2) == HYQ_NEED_DATA &&
              r1->items[0].circuit->id == r2->items[0].circuit->id && r1->items[0].circuit != r2->items[0].circuit,
              "same content + seed => same circuit id across live handles");
        if (a2) a2->destroy(a2->self);
        o.seed = 43; fx_init(&g, 2, th);
        a2 = hyq_qaoa_new(2, &H, &o, &g.base);
        CHECK(a2 && a2->next(a2->self, &r2) == HYQ_NEED_DATA && r1->items[0].circuit->id != r2->items[0].circuit->id, "different seed => different id");
        if (a2) a2->destroy(a2->self);
        if (a) a->destroy(a->self);
    }
}

int main(void) {
    hyq_backend *be = hyq_ref_statevector_new(7);
    if (!be) { printf("FAIL: hyq_ref_statevector_new\n"); return 1; }
    test_validation();
    test_parity(be);
    test_malformed(be);
    test_misc(be);
    test_restrike1(be);
    test_m8(be);
    test_exact_cover(be);
    be->destroy(be->self);
    printf("test_qaoa: %ld checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
