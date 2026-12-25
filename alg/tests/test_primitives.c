/* alg/tests/test_primitives.c - r022a kill gate for hyq/primitives.h.

   Truth is computed independently of the builders: states come from the reference statevector's HYQ_EXACT_STATE
   oracle on the *uncontrolled* input circuits, and matrix elements / overlaps / Pauli actions are evaluated on
   those vectors here. The primitives' circuits are run on the same oracle (HYQ_AVERAGES, shots = 0) and must agree
   to |err| < 1e-13 (Re and Im separately); the destructive-SWAP COUNTS path is checked within 5 sigma. */
#include "hyq/core.h"
#include "hyq/primitives.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static long g_checks = 0;
static int g_fail = 0;
#define CHECK(c, ...) do { ++g_checks; if (!(c)) { ++g_fail; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define TOL 1e-13
#define PI 3.14159265358979323846

static uint64_t g_rng = 0x5EED022AULL;
static uint64_t rnd(void) { uint64_t z = (g_rng += 0x9e3779b97f4a7c15ULL); z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL; z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL; return z ^ (z >> 31); }
static double urand(void) { return (double)(rnd() >> 11) / 9007199254740992.0; }
static double srand_(double a) { return a * (2.0 * urand() - 1.0); }
static int popc(uint64_t v) { int c = 0; while (v) { v &= v - 1; ++c; } return c; }

static hyq_backend *g_be;
static uint64_t g_req = 1;

static int nang(int32_t g) { return g == HYQ_U3 ? 3 : g == HYQ_PRX ? 2 : (g == HYQ_RX || g == HYQ_RY || g == HYQ_RZ || g == HYQ_RZZ || g == HYQ_PAULI_ROT) ? 1 : 0; }
static hyq_op mk(int32_t g, int32_t q0, int32_t q1) {
    hyq_op o; int a;
    memset(&o, 0, sizeof(o));
    o.gate = g; o.q[0] = q0; o.q[1] = q1;
    for (a = 0; a < 3; ++a) o.a[a].param = -1;
    return o;
}
static hyq_op mkk(int32_t g, int32_t q0, int32_t q1, double a0) { hyq_op o = mk(g, q0, q1); o.a[0].shift = a0; return o; }

typedef struct { hyq_op ops[256]; hyq_circuit c; } circ_t;
static void cinit(circ_t *k, int32_t n, int32_t np, uint64_t id) { memset(k, 0, sizeof(*k)); k->c.id = id; k->c.nqubits = n; k->c.nparams = np; k->c.ops = k->ops; }
static void cput(circ_t *k, hyq_op o) { k->ops[k->c.nops++] = o; }

/* random entangling state preparation (constant angles): complex amplitudes, no symmetry */
static void rand_prep(circ_t *k, int32_t n, int layers, uint64_t id) {
    int l; int32_t q;
    cinit(k, n, 0, id);
    for (l = 0; l < layers; ++l) {
        for (q = 0; q < n; ++q) { hyq_op o = mk(HYQ_U3, q, -1); o.a[0].shift = srand_(PI); o.a[1].shift = srand_(PI); o.a[2].shift = srand_(PI); cput(k, o); }
        for (q = 0; q + 1 < n; ++q) cput(k, mk(HYQ_CX, q, q + 1));
        if (n > 1) cput(k, mkk(HYQ_RZZ, 0, n - 1, srand_(PI)));
    }
}

/* parametric variational circuit: RY / RZ per qubit on theta, CZ ring */
static void rand_var(circ_t *k, int32_t n, uint64_t id) {
    int32_t q;
    cinit(k, n, 2, id);
    for (q = 0; q < n; ++q) {
        hyq_op o = mk(HYQ_RY, q, -1); o.a[0].param = 0; o.a[0].scale = 1.0 + 0.3 * q; o.a[0].shift = srand_(1.0); cput(k, o);
        o = mk(HYQ_RZ, q, -1); o.a[0].param = 1; o.a[0].scale = -0.7 + 0.2 * q; o.a[0].shift = srand_(1.0); cput(k, o);
        o = mk(HYQ_SX, q, -1); cput(k, o);
    }
    for (q = 0; q + 1 < n; ++q) cput(k, mk(HYQ_CZ, q, q + 1));
    { hyq_op o = mk(HYQ_U3, n - 1, -1); o.a[0].shift = 0.4; o.a[1].param = 0; o.a[1].scale = 0.5; o.a[2].shift = -1.1; cput(k, o); }
}

/* --------------------------------------------------------------- oracle */
static int state_of(const hyq_circuit *c, const double *theta, double *re, double *im) {
    hyq_item it; hyq_request rq; const hyq_reply *rp = NULL;
    size_t i, dim = (size_t)1 << c->nqubits;
    int rc;
    memset(&it, 0, sizeof(it));
    it.circuit = c; it.theta = theta; it.kind = HYQ_EXACT_STATE; it.fold = 1;
    rq.id = g_req++; rq.nitems = 1; rq.items = &it;
    rc = g_be->run(g_be->self, &rq, &rp);
    if (rc < 0 || rp->results[0].status < 0) return -1;
    for (i = 0; i < dim; ++i) { re[i] = rp->results[0].state[2 * i]; im[i] = rp->results[0].state[2 * i + 1]; }
    return 0;
}
static double exp_z(const hyq_circuit *c, const double *theta, uint64_t zmask) {
    hyq_item it; hyq_request rq; const hyq_reply *rp = NULL; hyq_pauli p; hyq_observable ob;
    int rc;
    p.x = 0; p.z = zmask; p.coeff = 1.0; ob.nterms = 1; ob.terms = &p;
    memset(&it, 0, sizeof(it));
    it.circuit = c; it.theta = theta; it.kind = HYQ_AVERAGES; it.fold = 1; it.nobs = 1; it.obs = &ob;
    rq.id = g_req++; rq.nitems = 1; rq.items = &it;
    rc = g_be->run(g_be->self, &rq, &rp);
    if (rc < 0 || rp->results[0].status < 0) { printf("oracle error: %s\n", g_be->error(g_be->self)); return NAN; }
    return rp->results[0].mean[0];
}
/* <a|b> */
static void inner(const double *ar, const double *ai, const double *br, const double *bi, size_t dim, double *re, double *im) {
    size_t i; double r = 0.0, m = 0.0;
    for (i = 0; i < dim; ++i) { r += ar[i] * br[i] + ai[i] * bi[i]; m += ar[i] * bi[i] - ai[i] * br[i]; }
    *re = r; *im = m;
}
/* out = P (x, z) in: P|i> = i^{popc(x & z)} (-1)^{popc(i & z)} |i ^ x> */
static void apply_pauli(uint64_t x, uint64_t z, const double *re, const double *im, double *ore, double *oim, size_t dim) {
    size_t i; const int ny = popc(x & z) & 3;
    for (i = 0; i < dim; ++i) {
        double r = re[i], m = im[i], t; int k;
        if (popc((uint64_t)i & z) & 1) { r = -r; m = -m; }
        for (k = 0; k < ny; ++k) { t = r; r = -m; m = t; }
        ore[i ^ x] = r; oim[i ^ x] = m;
    }
}

static void check_scrubbed(const hyq_circuit *c, const char *what) {
    size_t i; int bad = 0, a;
    for (i = 0; i < c->nops; ++i)
        for (a = nang(c->ops[i].gate); a < 3; ++a)
            if (c->ops[i].a[a].param != -1 || c->ops[i].a[a].scale != 0.0 || c->ops[i].a[a].shift != 0.0) bad = 1;
    CHECK(!bad, "%s: unused angle slots not scrubbed", what);
    CHECK(c->id >= 1 && c->id <= UINT64_MAX - 3, "%s: id out of range", what);
}

#define DMAX 65536
static double g_ar[DMAX], g_ai[DMAX], g_br[DMAX], g_bi[DMAX], g_tr[DMAX], g_ti[DMAX];

/* --------------------------------------------------------------- 1. all 18 gates through the Hadamard test */
static hyq_op gate_op(int32_t g, int32_t n) {
    hyq_op o;
    int a;
    if (g == HYQ_PAULI_ROT) { o = mk(g, 0, -1); o.x = 0x5ULL; o.z = 0x6ULL; } /* X0 Z1 Y2 */
    else if (g >= HYQ_CX && g <= HYQ_RZZ) o = mk(g, n - 1, 0);
    else o = mk(g, 1, -1);
    for (a = 0; a < nang(g); ++a) { o.a[a].param = a; o.a[a].scale = srand_(2.0); o.a[a].shift = srand_(1.5); }
    return o;
}

static void test_all_gates(void) {
    const int32_t n = 3;
    const size_t dim = (size_t)1 << n;
    circ_t prep, U, cat;
    int32_t g;
    double worst = 0.0, worst_adj = 0.0;
    rand_prep(&prep, n, 2, 101);
    for (g = HYQ_H; g <= HYQ_PAULI_ROT; ++g) {
        double theta[3], er, ei, hr, hi;
        hyq_owned_circuit *cr = NULL, *ci = NULL, *adj = NULL, *ar = NULL, *ai = NULL;
        hyq_prim_value v;
        hyq_prim_eval_options eo;
        size_t i;
        int k, rc;
        for (k = 0; k < 3; ++k) theta[k] = srand_(3.0);
        cinit(&U, n, nang(g), 200 + (uint64_t)g);
        cput(&U, gate_op(g, n));
        /* exact <psi|G|psi> on the oracle: psi = prep|0>, G psi = (prep; G)|0> */
        cinit(&cat, n, U.c.nparams, 300 + (uint64_t)g);
        for (i = 0; i < prep.c.nops; ++i) cput(&cat, prep.ops[i]);
        cput(&cat, U.ops[0]);
        state_of(&prep.c, NULL, g_ar, g_ai);
        state_of(&cat.c, theta, g_br, g_bi);
        inner(g_ar, g_ai, g_br, g_bi, dim, &er, &ei);
        rc = hyq_prim_hadamard_unitary_new(&prep.c, &U.c, HYQ_PRIM_REAL, &cr);
        CHECK(rc == HYQ_OK, "gate %d: hadamard_unitary REAL rc %d", (int)g, rc);
        rc = hyq_prim_hadamard_unitary_new(&prep.c, &U.c, HYQ_PRIM_IMAG, &ci);
        CHECK(rc == HYQ_OK, "gate %d: hadamard_unitary IMAG rc %d", (int)g, rc);
        if (!cr || !ci) continue;
        check_scrubbed(hyq_owned_circuit_get(cr), "hadamard_unitary");
        hr = exp_z(hyq_owned_circuit_get(cr), theta, 1ULL << n);
        hi = exp_z(hyq_owned_circuit_get(ci), theta, 1ULL << n);
        CHECK(fabs(hr - er) < TOL && fabs(hi - ei) < TOL, "gate %d: Hadamard (%.17g, %.17g) vs exact (%.17g, %.17g)", (int)g, hr, hi, er, ei);
        if (fabs(hr - er) > worst) worst = fabs(hr - er);
        if (fabs(hi - ei) > worst) worst = fabs(hi - ei);
        hyq_prim_eval_options_init(&eo);
        rc = hyq_prim_eval_hadamard_unitary(&prep.c, &U.c, theta, g_be, &eo, &v);
        CHECK(rc == HYQ_OK && fabs(v.re - er) < TOL && fabs(v.im - ei) < TOL, "gate %d: eval_hadamard_unitary rc %d (%.17g, %.17g)", (int)g, rc, v.re, v.im);
        CHECK((v.flags & HYQ_FLAG_EXACT) && v.cost.circuits == 2, "gate %d: eval flags 0x%x circuits %llu", (int)g, v.flags, (unsigned long long)v.cost.circuits);
        /* exact adjoint: <psi|G^dag|psi> = conj <psi|G|psi> */
        rc = hyq_prim_adjoint_new(&U.c, &adj);
        CHECK(rc == HYQ_OK, "gate %d: adjoint rc %d", (int)g, rc);
        if (adj) {
            hyq_prim_hadamard_unitary_new(&prep.c, hyq_owned_circuit_get(adj), HYQ_PRIM_REAL, &ar);
            hyq_prim_hadamard_unitary_new(&prep.c, hyq_owned_circuit_get(adj), HYQ_PRIM_IMAG, &ai);
            if (ar && ai) {
                const double xr = exp_z(hyq_owned_circuit_get(ar), theta, 1ULL << n), xi = exp_z(hyq_owned_circuit_get(ai), theta, 1ULL << n);
                CHECK(fabs(xr - er) < TOL && fabs(xi + ei) < TOL, "gate %d: adjoint Hadamard (%.17g, %.17g) vs conj (%.17g, %.17g)", (int)g, xr, xi, er, -ei);
                if (fabs(xr - er) > worst_adj) worst_adj = fabs(xr - er);
                if (fabs(xi + ei) > worst_adj) worst_adj = fabs(xi + ei);
            }
        }
        hyq_owned_circuit_destroy(cr); hyq_owned_circuit_destroy(ci); hyq_owned_circuit_destroy(adj);
        hyq_owned_circuit_destroy(ar); hyq_owned_circuit_destroy(ai);
    }
    printf("  18 gates: worst |Hadamard - exact| = %.3e, worst adjoint = %.3e\n", worst, worst_adj);
}

/* one circuit holding every gate, controlled as a whole, plus the Pauli and Pauli-rotation tests */
static void test_mixed_and_pauli(void) {
    const int32_t n = 4;
    const size_t dim = (size_t)1 << n;
    circ_t prep, U, cat;
    double theta[3] = {0.37, -1.21, 2.05}, er, ei;
    int32_t g;
    size_t i;
    hyq_owned_circuit *cr = NULL, *ci = NULL;
    rand_prep(&prep, n, 2, 111);
    cinit(&U, n, 3, 222);
    for (g = HYQ_H; g <= HYQ_PAULI_ROT; ++g) {
        hyq_op o = gate_op(g, n);
        if (g == HYQ_PAULI_ROT) { o.x = 0x9ULL; o.z = 0xCULL; } /* X0 Z2 Y3 */
        if (g >= HYQ_CX && g <= HYQ_RZZ) { o.q[0] = (int32_t)(g % n); o.q[1] = (int32_t)((g + 2) % n); }
        else if (g != HYQ_PAULI_ROT) o.q[0] = (int32_t)(g % n);
        cput(&U, o);
    }
    cinit(&cat, n, 3, 333);
    for (i = 0; i < prep.c.nops; ++i) cput(&cat, prep.ops[i]);
    for (i = 0; i < U.c.nops; ++i) cput(&cat, U.ops[i]);
    state_of(&prep.c, NULL, g_ar, g_ai);
    state_of(&cat.c, theta, g_br, g_bi);
    inner(g_ar, g_ai, g_br, g_bi, dim, &er, &ei);
    hyq_prim_hadamard_unitary_new(&prep.c, &U.c, HYQ_PRIM_REAL, &cr);
    hyq_prim_hadamard_unitary_new(&prep.c, &U.c, HYQ_PRIM_IMAG, &ci);
    if (cr && ci) {
        const double hr = exp_z(hyq_owned_circuit_get(cr), theta, 1ULL << n), hi = exp_z(hyq_owned_circuit_get(ci), theta, 1ULL << n);
        CHECK(fabs(hr - er) < TOL && fabs(hi - ei) < TOL, "18-gate circuit: (%.17g, %.17g) vs (%.17g, %.17g)", hr, hi, er, ei);
        CHECK(fabs(ei) > 1e-3, "18-gate circuit: imaginary part too small to test phases (%g)", ei);
    }
    hyq_owned_circuit_destroy(cr); hyq_owned_circuit_destroy(ci);

    /* Hadamard test of a Pauli and of a Pauli rotation */
    {
        const uint64_t x = 0xBULL, z = 0x6ULL; /* X0 Y1 Z2 X3 */
        hyq_owned_circuit *pr = NULL, *pi = NULL, *rr = NULL, *ri = NULL;
        hyq_angle ang;
        double pre, pim, ang_v, c, s;
        apply_pauli(x, z, g_ar, g_ai, g_tr, g_ti, dim);
        inner(g_ar, g_ai, g_tr, g_ti, dim, &pre, &pim);
        hyq_prim_hadamard_pauli_new(&prep.c, x, z, HYQ_PRIM_REAL, &pr);
        hyq_prim_hadamard_pauli_new(&prep.c, x, z, HYQ_PRIM_IMAG, &pi);
        if (pr && pi) {
            const double hr = exp_z(hyq_owned_circuit_get(pr), NULL, 1ULL << n), hi = exp_z(hyq_owned_circuit_get(pi), NULL, 1ULL << n);
            CHECK(fabs(hr - pre) < TOL && fabs(hi - pim) < TOL, "Pauli Hadamard (%.17g, %.17g) vs (%.17g, %.17g)", hr, hi, pre, pim);
        }
        ang.param = 0; ang.reserved = 0; ang.scale = 1.5; ang.shift = 0.2;
        ang_v = 1.5 * theta[0] + 0.2; c = cos(0.5 * ang_v); s = sin(0.5 * ang_v);
        /* <psi|exp(-i a/2 P)|psi> = cos(a/2) - i sin(a/2) <P> */
        hyq_prim_hadamard_pauli_rot_new(&prep.c, x, z, ang, HYQ_PRIM_REAL, &rr);
        hyq_prim_hadamard_pauli_rot_new(&prep.c, x, z, ang, HYQ_PRIM_IMAG, &ri);
        if (rr && ri) {
            const double hr = exp_z(hyq_owned_circuit_get(rr), theta, 1ULL << n), hi = exp_z(hyq_owned_circuit_get(ri), theta, 1ULL << n);
            CHECK(hyq_owned_circuit_get(rr)->nparams == 1, "pauli_rot nparams %d", (int)hyq_owned_circuit_get(rr)->nparams);
            CHECK(fabs(hr - (c + s * pim)) < TOL && fabs(hi - (-s * pre)) < TOL, "Pauli-rot Hadamard (%.17g, %.17g) vs (%.17g, %.17g)", hr, hi, c + s * pim, -s * pre);
        }
        hyq_owned_circuit_destroy(pr); hyq_owned_circuit_destroy(pi); hyq_owned_circuit_destroy(rr); hyq_owned_circuit_destroy(ri);
    }
}

/* --------------------------------------------------------------- 2. overlap & matrix element */
static void test_overlap_matrix_element(void) {
    const int32_t n = 3;
    const size_t dim = (size_t)1 << n;
    circ_t A, B;
    double th[4] = {0.81, -0.33, -1.7, 0.52}, er, ei;
    int mode;
    rand_var(&A, n, 401);
    rand_var(&B, n, 402);
    B.ops[0].a[0].shift += 0.9; B.ops[4].a[0].shift -= 0.4; /* a different, non-symmetric pair */
    state_of(&A.c, th, g_ar, g_ai);
    state_of(&B.c, th + 2, g_br, g_bi);
    inner(g_ar, g_ai, g_br, g_bi, dim, &er, &ei);
    CHECK(fabs(ei) > 1e-2, "overlap test pair needs Im<a|b> != 0 (got %g)", ei);
    for (mode = HYQ_OVERLAP_CTRL_BOTH; mode <= HYQ_OVERLAP_CTRL_UDAG_U; ++mode) {
        hyq_owned_circuit *cr = NULL, *ci = NULL;
        hyq_prim_value v;
        int rc;
        hyq_prim_overlap_hadamard_new(&A.c, &B.c, mode, HYQ_PRIM_REAL, &cr);
        hyq_prim_overlap_hadamard_new(&A.c, &B.c, mode, HYQ_PRIM_IMAG, &ci);
        if (cr && ci) {
            const double hr = exp_z(hyq_owned_circuit_get(cr), th, 1ULL << n), hi = exp_z(hyq_owned_circuit_get(ci), th, 1ULL << n);
            CHECK(fabs(hr - er) < TOL && fabs(hi - ei) < TOL, "overlap mode %d: (%.17g, %.17g) vs <a|b> (%.17g, %.17g)", mode, hr, hi, er, ei);
            check_scrubbed(hyq_owned_circuit_get(cr), "overlap");
        }
        rc = hyq_prim_eval_overlap(&A.c, &B.c, mode, th, g_be, NULL, &v);
        CHECK(rc == HYQ_OK && fabs(v.re - er) < TOL && fabs(v.im - ei) < TOL, "eval_overlap mode %d rc %d (%.17g, %.17g)", mode, rc, v.re, v.im);
        hyq_owned_circuit_destroy(cr); hyq_owned_circuit_destroy(ci);
    }
    /* matrix element <a|O|b> */
    {
        hyq_pauli terms[5];
        hyq_observable O;
        double xr = 0.0, xi = 0.0;
        hyq_prim_value v;
        int t, rc;
        terms[0].x = 0x3; terms[0].z = 0x1; terms[0].coeff = 0.7;   /* Y0 X1 */
        terms[1].x = 0x0; terms[1].z = 0x6; terms[1].coeff = -1.3;  /* Z1 Z2 */
        terms[2].x = 0x4; terms[2].z = 0x4; terms[2].coeff = 0.45;  /* Y2 */
        terms[3].x = 0x0; terms[3].z = 0x0; terms[3].coeff = 0.25;  /* identity */
        terms[4].x = 0x7; terms[4].z = 0x0; terms[4].coeff = -0.6;  /* X0 X1 X2 */
        O.nterms = 5; O.terms = terms;
        for (t = 0; t < 5; ++t) {
            double pr, pi;
            apply_pauli(terms[t].x, terms[t].z, g_br, g_bi, g_tr, g_ti, dim);
            inner(g_ar, g_ai, g_tr, g_ti, dim, &pr, &pi);
            xr += terms[t].coeff * pr; xi += terms[t].coeff * pi;
            {
                hyq_owned_circuit *mr = NULL, *mi = NULL;
                hyq_prim_matrix_element_pauli_new(&A.c, &B.c, terms[t].x, terms[t].z, HYQ_PRIM_REAL, &mr);
                hyq_prim_matrix_element_pauli_new(&A.c, &B.c, terms[t].x, terms[t].z, HYQ_PRIM_IMAG, &mi);
                if (mr && mi) {
                    const uint64_t zm = (1ULL << n) | terms[t].x | terms[t].z;
                    const double hr = exp_z(hyq_owned_circuit_get(mr), th, zm), hi = exp_z(hyq_owned_circuit_get(mi), th, zm);
                    CHECK(fabs(hr - pr) < TOL && fabs(hi - pi) < TOL, "matrix element term %d: (%.17g, %.17g) vs (%.17g, %.17g)", t, hr, hi, pr, pi);
                }
                hyq_owned_circuit_destroy(mr); hyq_owned_circuit_destroy(mi);
            }
        }
        rc = hyq_prim_eval_matrix_element(&A.c, &B.c, &O, th, g_be, NULL, &v);
        CHECK(rc == HYQ_OK && fabs(v.re - xr) < TOL && fabs(v.im - xi) < TOL, "eval_matrix_element rc %d (%.17g, %.17g) vs (%.17g, %.17g)", rc, v.re, v.im, xr, xi);
        CHECK(v.cost.circuits >= 2 && (v.cost.circuits % 2) == 0, "matrix element: %llu items (2 per QWC group)", (unsigned long long)v.cost.circuits);
    }
}

/* --------------------------------------------------------------- 3. SWAP tests, multi-copy, Helstrom */
static void test_swaps(void) {
    const int32_t n = 3;
    const size_t dim = (size_t)1 << n;
    circ_t A, B, C;
    double th[6] = {0.81, -0.33, -1.7, 0.52, 0.2, 1.1}, er, ei, F;
    hyq_owned_circuit *sw = NULL, *ds = NULL, *mc = NULL;
    hyq_prim_value v;
    hyq_prim_eval_options eo;
    int rc;
    rand_var(&A, n, 501);
    rand_var(&B, n, 502);
    B.ops[2].a[0].shift += 0.7;
    rand_var(&C, n, 503);
    C.ops[1].a[0].shift -= 1.2;
    state_of(&A.c, th, g_ar, g_ai);
    state_of(&B.c, th + 2, g_br, g_bi);
    inner(g_ar, g_ai, g_br, g_bi, dim, &er, &ei);
    F = er * er + ei * ei;
    /* ancilla SWAP */
    rc = hyq_prim_swap_test_new(&A.c, &B.c, &sw);
    CHECK(rc == HYQ_OK && hyq_owned_circuit_get(sw)->nqubits == 2 * n + 1, "swap_test build rc %d", rc);
    if (sw) {
        const double z = exp_z(hyq_owned_circuit_get(sw), th, 1ULL << (2 * n));
        CHECK(fabs(z - F) < TOL, "ancilla SWAP %.17g vs |<a|b>|^2 %.17g", z, F);
    }
    rc = hyq_prim_eval_swap_test(&A.c, &B.c, th, g_be, NULL, &v);
    CHECK(rc == HYQ_OK && fabs(v.re - F) < TOL, "eval_swap_test rc %d %.17g", rc, v.re);
    /* destructive SWAP: AVERAGES path exact, COUNTS path within 5 sigma */
    rc = hyq_prim_destructive_swap_new(&A.c, &B.c, &ds);
    CHECK(rc == HYQ_OK && hyq_owned_circuit_get(ds)->nqubits == 2 * n, "destructive build rc %d", rc);
    hyq_prim_eval_options_init(&eo);
    rc = hyq_prim_eval_destructive_swap(&A.c, &B.c, th, g_be, &eo, &v);
    CHECK(rc == HYQ_OK && fabs(v.re - F) < TOL, "destructive SWAP (AVERAGES, exact) rc %d %.17g vs %.17g", rc, v.re, F);
    eo.shots = 40000; eo.use_averages = 0;
    rc = hyq_prim_eval_destructive_swap(&A.c, &B.c, th, g_be, &eo, &v);
    CHECK(rc == HYQ_OK && fabs(v.re - F) < 5.0 * sqrt(v.var_re) + 1e-12 && v.cost.shots == 40000,
          "destructive SWAP (COUNTS) rc %d %.6f vs %.6f (sd %.2e)", rc, v.re, F, sqrt(v.var_re));
    printf("  destructive SWAP COUNTS: %.5f vs exact %.5f (%.2f sigma)\n", v.re, F, fabs(v.re - F) / sqrt(v.var_re));
    eo.shots = 0; eo.use_averages = 1;
    /* multi-copy n_c = 2 */
    rc = hyq_prim_multicopy_swap_new(&A.c, &B.c, 2, &mc);
    CHECK(rc == HYQ_OK && hyq_owned_circuit_get(mc)->nqubits == 4 * n + 1, "multicopy build rc %d", rc);
    if (mc) {
        const double z = exp_z(hyq_owned_circuit_get(mc), th, 1ULL << (4 * n));
        CHECK(fabs(z - F * F) < TOL, "multi-copy SWAP %.17g vs F^2 %.17g", z, F * F);
    }
    rc = hyq_prim_eval_multicopy_swap(&A.c, &B.c, 2, th, g_be, NULL, &v);
    CHECK(rc == HYQ_OK && fabs(v.re - F * F) < TOL, "eval_multicopy rc %d", rc);
    /* Helstrom: plus = A, minus = B, test = C */
    state_of(&C.c, th + 4, g_tr, g_ti);
    {
        double pr, pi, mr, mi, Fp, Fm;
        int nc;
        inner(g_ar, g_ai, g_tr, g_ti, dim, &pr, &pi);
        inner(g_br, g_bi, g_tr, g_ti, dim, &mr, &mi);
        Fp = pr * pr + pi * pi; Fm = mr * mr + mi * mi;
        for (nc = 1; nc <= 2; ++nc) {
            const double w = 0.37;
            const double want = w * pow(Fp, nc) - (1.0 - w) * pow(Fm, nc);
            hyq_owned_circuit *hc = NULL;
            rc = hyq_prim_helstrom_classifier_new(&A.c, &B.c, &C.c, nc, w, &hc);
            CHECK(rc == HYQ_OK && hyq_owned_circuit_get(hc)->nqubits == 2 * nc * n + 2, "helstrom build nc %d rc %d", nc, rc);
            if (hc) {
                const int32_t L = 2 * nc * n;
                const double z = exp_z(hyq_owned_circuit_get(hc), th, (1ULL << L) | (1ULL << (L + 1)));
                CHECK(fabs(z - want) < TOL, "Helstrom n_c %d: %.17g vs %.17g", nc, z, want);
                check_scrubbed(hyq_owned_circuit_get(hc), "helstrom");
            }
            rc = hyq_prim_eval_helstrom(&A.c, &B.c, &C.c, nc, w, th, g_be, NULL, &v);
            CHECK(rc == HYQ_OK && fabs(v.re - want) < TOL, "eval_helstrom nc %d rc %d", nc, rc);
            hyq_owned_circuit_destroy(hc);
        }
    }
    /* > 16 qubits builder smoke check (n = 8, 2n + 2 = 18): beyond qkernel.c's 16-qubit cap */
    {
        circ_t P8, M8, T8;
        hyq_owned_circuit *h1 = NULL, *h2 = NULL;
        rand_var(&P8, 8, 601); rand_var(&M8, 8, 602); rand_var(&T8, 8, 603);
        rc = hyq_prim_helstrom_classifier_new(&P8.c, &M8.c, &T8.c, 1, 0.5, &h1);
        CHECK(rc == HYQ_OK && hyq_owned_circuit_get(h1)->nqubits == 18 && hyq_owned_circuit_get(h1)->nparams == 6, "18Q Helstrom build rc %d", rc);
        rc = hyq_prim_helstrom_classifier_new(&P8.c, &M8.c, &T8.c, 1, 0.5, &h2);
        CHECK(rc == HYQ_OK && h1 && h2 && hyq_owned_circuit_get(h1)->id == hyq_owned_circuit_get(h2)->id, "18Q Helstrom id not deterministic");
        if (h1) printf("  18Q Helstrom builder: %lu ops\n", (unsigned long)hyq_owned_circuit_get(h1)->nops);
        hyq_owned_circuit_destroy(h1); hyq_owned_circuit_destroy(h2);
        rc = hyq_prim_helstrom_classifier_new(&P8.c, &M8.c, &T8.c, 4, 0.5, &h1); /* 66 qubits */
        CHECK(rc == HYQ_E_ARG && h1 == NULL, "66-qubit Helstrom must be refused (rc %d)", rc);
    }
    hyq_owned_circuit_destroy(sw); hyq_owned_circuit_destroy(ds); hyq_owned_circuit_destroy(mc);
}

/* --------------------------------------------------------------- 4. parity helper, ids, validation, Trap #48 */
static void test_validation(void) {
    /* r022a Re-Strike #1 MEDIUM-01: unused non-finite theta -> E_NUMERIC on every backend; exact struct_size */
    { circ_t A, B; double th[3] = {0.3, NAN, 0.1}; hyq_prim_value pv; hyq_prim_eval_options eo; hyq_op o;
      cinit(&A, 1, 2, 0xA11); o = mk(HYQ_RY, 0, -1); o.a[0].param = 0; o.a[0].scale = 1.0; cput(&A, o);
      cinit(&B, 1, 1, 0xB22); o = mk(HYQ_RX, 0, -1); o.a[0].param = 0; o.a[0].scale = 1.0; cput(&B, o);
      CHECK(hyq_prim_eval_overlap(&A.c, &B.c, HYQ_OVERLAP_CTRL_BOTH, th, g_be, NULL, &pv) == HYQ_E_NUMERIC, "NaN in an unused theta slot -> HYQ_E_NUMERIC");
      th[1] = 0.0; hyq_prim_eval_options_init(&eo); eo.struct_size += 8;
      CHECK(hyq_prim_eval_overlap(&A.c, &B.c, HYQ_OVERLAP_CTRL_BOTH, th, g_be, &eo, &pv) == HYQ_E_ARG, "eval options struct_size larger than sizeof refused"); }
    circ_t A, B, bad;
    hyq_owned_circuit *o = NULL, *o2 = NULL;
    hyq_prim_value v;
    hyq_prim_eval_options eo;
    double th[4] = {0.1, 0.2, 0.3, 0.4}, m, var;
    uint64_t keys[3] = {0x0, 0x9, 0x3F}, counts[3] = {5, 3, 2};
    int rc;
    rand_var(&A, 3, 701); rand_var(&B, 3, 702);
    /* parity: key 0x9 = a 001, b 001 -> popc(a & b) = 1 -> -1; 0x3F = 111, 111 -> 3 -> -1 */
    rc = hyq_prim_destructive_swap_parity(3, 3, keys, counts, &m, &var);
    CHECK(rc == HYQ_OK && fabs(m - 0.0) < 1e-15, "parity mean %g", m);
    keys[1] = 0x40; rc = hyq_prim_destructive_swap_parity(3, 3, keys, counts, &m, &var);
    CHECK(rc == HYQ_E_ARG, "parity: key bit >= 2n must be refused (Trap #19), rc %d", rc);
    keys[1] = 0x0; rc = hyq_prim_destructive_swap_parity(3, 3, keys, counts, &m, &var);
    CHECK(rc == HYQ_E_ARG, "parity: non-ascending keys refused, rc %d", rc);
    keys[1] = 0x9; counts[2] = UINT64_MAX; rc = hyq_prim_destructive_swap_parity(3, 3, keys, counts, &m, &var);
    CHECK(rc == HYQ_E_ARG, "parity: count overflow refused, rc %d", rc);
    /* deterministic content ids, -0.0 == +0.0, angle change => new id */
    hyq_prim_swap_test_new(&A.c, &B.c, &o);
    A.ops[0].a[0].shift = A.ops[0].a[0].shift; /* unchanged */
    hyq_prim_swap_test_new(&A.c, &B.c, &o2);
    CHECK(o && o2 && hyq_owned_circuit_get(o)->id == hyq_owned_circuit_get(o2)->id, "swap_test id not deterministic");
    hyq_owned_circuit_destroy(o2); o2 = NULL;
    A.ops[0].a[0].shift += 1e-9;
    hyq_prim_swap_test_new(&A.c, &B.c, &o2);
    CHECK(o && o2 && hyq_owned_circuit_get(o)->id != hyq_owned_circuit_get(o2)->id, "different circuits share an id");
    hyq_owned_circuit_destroy(o); hyq_owned_circuit_destroy(o2); o = o2 = NULL;
    {
        circ_t Z1, Z2;
        cinit(&Z1, 2, 0, 1); cput(&Z1, mkk(HYQ_RZ, 0, -1, 0.0));
        cinit(&Z2, 2, 0, 2); cput(&Z2, mkk(HYQ_RZ, 0, -1, -0.0));
        hyq_prim_controlled_new(&Z1.c, &o); hyq_prim_controlled_new(&Z2.c, &o2);
        CHECK(o && o2 && hyq_owned_circuit_get(o)->id == hyq_owned_circuit_get(o2)->id, "-0.0 and +0.0 hash differently");
        hyq_owned_circuit_destroy(o); hyq_owned_circuit_destroy(o2); o = o2 = NULL;
        /* garbage in unused slots of the input never reaches the output (Trap #35 / #39) */
        Z1.ops[0].a[1].param = 0x7FFFFFFF; Z1.ops[0].a[2].shift = NAN;
        rc = hyq_prim_controlled_new(&Z1.c, &o);
        CHECK(rc == HYQ_OK, "unused-slot garbage must be ignored, rc %d", rc);
        if (o) check_scrubbed(hyq_owned_circuit_get(o), "controlled(garbage)");
        hyq_owned_circuit_destroy(o); o = NULL;
    }
    /* argument validation */
    CHECK(hyq_prim_swap_test_new(&A.c, &B.c, NULL) == HYQ_E_ARG, "NULL out");
    CHECK(hyq_prim_hadamard_unitary_new(&A.c, &B.c, 2, &o) == HYQ_E_ARG && !o, "imag_part 2");
    CHECK(hyq_prim_hadamard_pauli_new(&A.c, 0x8, 0, HYQ_PRIM_REAL, &o) == HYQ_E_ARG, "Pauli bit >= n");
    CHECK(hyq_prim_hadamard_pauli_rot_new(&A.c, 0, 0, A.ops[0].a[0], HYQ_PRIM_REAL, &o) == HYQ_E_ARG, "identity rotation");
    CHECK(hyq_prim_overlap_hadamard_new(&A.c, &B.c, 7, HYQ_PRIM_REAL, &o) == HYQ_E_ARG, "bad overlap mode");
    CHECK(hyq_prim_multicopy_swap_new(&A.c, &B.c, 0, &o) == HYQ_E_ARG, "n_copies 0");
    CHECK(hyq_prim_helstrom_classifier_new(&A.c, &B.c, &A.c, 1, 1.5, &o) == HYQ_E_ARG, "weight 1.5");
    {
        circ_t big;
        cinit(&big, 31, 0, 9); cput(&big, mk(HYQ_H, 0, -1));
        CHECK(hyq_prim_swap_test_new(&big.c, &big.c, &o) == HYQ_E_ARG, "63-qubit swap test");
        CHECK(hyq_prim_destructive_swap_new(&big.c, &big.c, &o) == HYQ_OK, "62-qubit destructive swap allowed");
        hyq_owned_circuit_destroy(o); o = NULL;
    }
    cinit(&bad, 3, 0, 10); cput(&bad, mk(99, 0, -1));
    CHECK(hyq_prim_controlled_new(&bad.c, &o) == HYQ_E_ARG, "gate 99");
    cinit(&bad, 3, 1, 11); { hyq_op q = mk(HYQ_RX, 0, -1); q.a[0].param = 1; q.a[0].scale = 1.0; cput(&bad, q); }
    CHECK(hyq_prim_adjoint_new(&bad.c, &o) == HYQ_E_ARG, "param >= nparams");
    cinit(&bad, 3, 0, 12); { hyq_op q = mk(HYQ_PAULI_ROT, 0, -1); cput(&bad, q); }
    CHECK(hyq_prim_adjoint_new(&bad.c, &o) == HYQ_E_ARG, "PAULI_ROT with empty mask");
    cinit(&bad, 3, 0, 13); cput(&bad, mk(HYQ_CX, 1, 1));
    CHECK(hyq_prim_controlled_new(&bad.c, &o) == HYQ_E_ARG, "CX(1, 1)");
    /* Trap #48: a bound angle overflowing to inf is refused before the backend runs */
    th[0] = 1.5e308; /* 1.3 * theta[0] overflows to inf */
    hyq_prim_eval_options_init(&eo);
    rc = hyq_prim_eval_swap_test(&A.c, &B.c, th, g_be, &eo, &v);
    CHECK(rc == HYQ_E_NUMERIC, "Trap #48: inf angle must be HYQ_E_NUMERIC, rc %d", rc);
    th[0] = 0.1;
    rc = hyq_prim_eval_swap_test(&A.c, &B.c, NULL, g_be, &eo, &v);
    CHECK(rc == HYQ_E_ARG, "NULL theta with parameters, rc %d", rc);
    eo.fold = 2;
    CHECK(hyq_prim_eval_swap_test(&A.c, &B.c, th, g_be, &eo, &v) == HYQ_E_ARG, "even fold");
    hyq_prim_eval_options_init(&eo);
    CHECK(hyq_prim_eval_swap_test(&A.c, &B.c, th, NULL, &eo, &v) == HYQ_E_ARG, "NULL backend");
}

int main(void) {
    g_be = hyq_ref_statevector_new(7);
    if (!g_be) { printf("no reference backend\n"); return 1; }
    test_all_gates();
    test_mixed_and_pauli();
    test_overlap_matrix_element();
    test_swaps();
    test_validation();
    g_be->destroy(g_be->self);
    printf("test_primitives: %ld checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
