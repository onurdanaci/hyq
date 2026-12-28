/* alg/tests/test_dqe.c - r026a kill gates for include/hyq/dqe.h (Dissipative Quantum Eigensolver) on the reference
   statevector oracle (<= 16 qubits): G1 anchors / Kraus / tau scaling, G2, G3 (Mode A; Mode B ferro 3Q), G4, traps.
   The TEST may form dense matrices, diagonalize H and read EXACT_STATE to judge the algorithm; the algorithm itself
   never does (its requests are inspected below). The alg boundary forbids sim.h / gpu.h / compile.h here, so the
   engine tier (G5 parity, noisy calibration, ZNE + ReadoutFix, GPU, and the Mode B gates wider than 16 qubits) is
   py/tests/test_dqe.py in r026b. */
#include "hyq/dqe.h"
#include "hyq/ansatz.h"

#include <complex.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0, g_fail = 0;
#define CHECK(cond, ...) do { if (cond) { ++g_pass; } else { ++g_fail; printf("FAIL %s:%d: ", __FILE__, __LINE__); \
    printf(__VA_ARGS__); printf("\n"); } } while (0)
#define NOTE(...) do { printf("  note: "); printf(__VA_ARGS__); printf("\n"); } while (0)

typedef double complex cplx;
#define PI 3.14159265358979323846

/* ================================================================== dense helpers (test side only) */
static int popc(uint64_t v) { int c = 0; while (v) { v &= v - 1; ++c; } return c; }

/* M (d x d, row-major) += c * P(x, z), P = i^{popc(x&z)} X^x Z^z */
static void pauli_add(cplx *M, int n, uint64_t x, uint64_t z, cplx c) {
    const size_t d = (size_t)1 << n;
    size_t b;
    cplx ph = 1.0;
    int k;
    for (k = 0; k < popc(x & z) % 4; ++k) ph *= I;
    for (b = 0; b < d; ++b) {
        const double s = (popc(b & z) & 1) ? -1.0 : 1.0;
        M[(b ^ x) * d + b] += c * ph * s;
    }
}

static cplx *dense_obs(const hyq_observable *H, int n) {
    const size_t d = (size_t)1 << n;
    cplx *M = (cplx *)calloc(d * d, sizeof(cplx));
    size_t t;
    for (t = 0; t < H->nterms; ++t) pauli_add(M, n, H->terms[t].x, H->terms[t].z, H->terms[t].coeff);
    return M;
}

static void matmul(const cplx *A, const cplx *B, cplx *C, size_t d) {
    size_t i, j, k;
    for (i = 0; i < d; ++i) for (j = 0; j < d; ++j) {
        cplx s = 0.0;
        for (k = 0; k < d; ++k) s += A[i * d + k] * B[k * d + j];
        C[i * d + j] = s;
    }
}

static void dagger(const cplx *A, cplx *B, size_t d) {
    size_t i, j;
    for (i = 0; i < d; ++i) for (j = 0; j < d; ++j) B[j * d + i] = conj(A[i * d + j]);
}

/* real symmetric Jacobi: A (m x m) destroyed -> w eigenvalues ascending, V columns eigenvectors */
static void jacobi(double *A, size_t m, double *w, double *V) {
    size_t p, q, k, sweep;
    for (p = 0; p < m; ++p) for (q = 0; q < m; ++q) V[p * m + q] = p == q;
    for (sweep = 0; sweep < 100; ++sweep) {
        double off = 0.0;
        for (p = 0; p < m; ++p) for (q = p + 1; q < m; ++q) off += A[p * m + q] * A[p * m + q];
        if (off < 1e-30) break;
        for (p = 0; p < m; ++p) for (q = p + 1; q < m; ++q) {
            double apq = A[p * m + q], th, t, c, s;
            if (fabs(apq) < 1e-300) continue;
            th = (A[q * m + q] - A[p * m + p]) / (2.0 * apq);
            t = (th >= 0 ? 1.0 : -1.0) / (fabs(th) + sqrt(th * th + 1.0));
            c = 1.0 / sqrt(t * t + 1.0); s = t * c;
            for (k = 0; k < m; ++k) {
                const double akp = A[k * m + p], akq = A[k * m + q];
                A[k * m + p] = c * akp - s * akq; A[k * m + q] = s * akp + c * akq;
            }
            for (k = 0; k < m; ++k) {
                const double apk = A[p * m + k], aqk = A[q * m + k];
                A[p * m + k] = c * apk - s * aqk; A[q * m + k] = s * apk + c * aqk;
            }
            for (k = 0; k < m; ++k) {
                const double vkp = V[k * m + p], vkq = V[k * m + q];
                V[k * m + p] = c * vkp - s * vkq; V[k * m + q] = s * vkp + c * vkq;
            }
        }
    }
    for (p = 0; p < m; ++p) w[p] = A[p * m + p];
    for (p = 0; p < m; ++p) { /* selection sort ascending */
        size_t b = p;
        for (q = p + 1; q < m; ++q) if (w[q] < w[b]) b = q;
        if (b != p) {
            double tw = w[p]; w[p] = w[b]; w[b] = tw;
            for (k = 0; k < m; ++k) { double tv = V[k * m + p]; V[k * m + p] = V[k * m + b]; V[k * m + b] = tv; }
        }
    }
}

/* Hermitian M (d x d) via the real embedding [[Re, -Im], [Im, Re]] (each eigenvalue twice):
   evals[d] (deduplicated ascending), optional: f(M) = sum_k g(lambda_k) P_k for g = exp(-i t lambda) into E,
   and the projector onto eigenvalues within tol of the lowest into P. */
static void herm_funcs(const cplx *M, size_t d, double *evals, double t, cplx *E, cplx *P, double tol) {
    const size_t m = 2 * d;
    double *A = (double *)calloc(m * m, sizeof(double)), *w = (double *)calloc(m, sizeof(double));
    double *V = (double *)calloc(m * m, sizeof(double));
    size_t i, j, k;
    for (i = 0; i < d; ++i) for (j = 0; j < d; ++j) {
        const double re = creal(M[i * d + j]), im = cimag(M[i * d + j]);
        A[i * m + j] = re; A[(i + d) * m + (j + d)] = re; A[i * m + (j + d)] = -im; A[(i + d) * m + j] = im;
    }
    jacobi(A, m, w, V);
    if (evals) for (k = 0; k < d; ++k) evals[k] = w[2 * k];
    if (E) { /* exp(-i t M)_emb = C - J S with C = V cos V^T, S = V sin V^T; complex = top-left + i bottom-left */
        for (i = 0; i < d; ++i) for (j = 0; j < d; ++j) {
            double c_tl = 0, c_bl = 0, s_tl = 0, s_bl = 0;
            for (k = 0; k < m; ++k) {
                const double cs = cos(t * w[k]), sn = sin(t * w[k]);
                c_tl += V[i * m + k] * cs * V[j * m + k]; c_bl += V[(i + d) * m + k] * cs * V[j * m + k];
                s_tl += V[i * m + k] * sn * V[j * m + k]; s_bl += V[(i + d) * m + k] * sn * V[j * m + k];
            }
            /* (C - J S): J = [[0, -1], [1, 0]] => top-left = C_tl + S_bl, bottom-left = C_bl - S_tl */
            E[i * d + j] = (c_tl + s_bl) + I * (c_bl - s_tl);
        }
    }
    if (P) {
        for (i = 0; i < d; ++i) for (j = 0; j < d; ++j) {
            double tl = 0, bl = 0;
            for (k = 0; k < m; ++k) if (w[k] <= w[0] + tol) { tl += V[i * m + k] * V[j * m + k]; bl += V[(i + d) * m + k] * V[j * m + k]; }
            P[i * d + j] = tl + I * bl;
        }
    }
    free(A); free(w); free(V);
}

static double tr_re(const cplx *A, const cplx *B, size_t d) { /* Re Tr(A B) */
    size_t i, k;
    double s = 0.0;
    for (i = 0; i < d; ++i) for (k = 0; k < d; ++k) s += creal(A[i * d + k] * B[k * d + i]);
    return s;
}

/* ================================================================== oracle access */
static hyq_backend *g_ref;

/* full statevector of a parameter-free circuit (test-side oracle) */
static cplx *exact_state(const hyq_circuit *c) {
    hyq_item it;
    hyq_request req;
    const hyq_reply *rep = NULL;
    const size_t D = (size_t)1 << c->nqubits;
    cplx *psi;
    size_t i;
    memset(&it, 0, sizeof(it));
    it.circuit = c; it.kind = HYQ_EXACT_STATE; it.fold = 1;
    req.id = 77; req.nitems = 1; req.items = &it;
    if (g_ref->run(g_ref->self, &req, &rep) < 0 || !rep || rep->results[0].status < 0 || !rep->results[0].state) return NULL;
    psi = (cplx *)malloc(D * sizeof(cplx));
    for (i = 0; i < D; ++i) psi[i] = rep->results[0].state[2 * i] + I * rep->results[0].state[2 * i + 1];
    return psi;
}

static cplx *reduce(const cplx *psi, int n, int N) {
    const size_t d = (size_t)1 << n, A = (size_t)1 << (N - n);
    cplx *rho = (cplx *)calloc(d * d, sizeof(cplx));
    size_t a, i, j;
    for (a = 0; a < A; ++a) for (i = 0; i < d; ++i) for (j = 0; j < d; ++j)
        rho[i * d + j] += psi[(a << n) | i] * conj(psi[(a << n) | j]);
    return rho;
}

static cplx *rho_of(const hyq_owned_circuit *oc, int n) {
    const hyq_circuit *c = hyq_owned_circuit_get(oc);
    cplx *psi = exact_state(c), *rho;
    if (!psi) return NULL;
    rho = reduce(psi, n, c->nqubits);
    free(psi);
    return rho;
}

/* ================================================================== a request-inspecting backend */
typedef struct {
    hyq_backend *inner;
    int32_t n_sys;
    size_t nreq, nitems, bad_kind, bad_tail, bad_obs, nested_jump;
    uint64_t ids[256];
    int mode; /* 0 pass-through, 1 wrong id, 2 NaN mean, 3 drop var, 4 item status -2, 5 / 6 cost.seconds NaN / -5,
                 7 item i mean[0] := script[i] */
    const double *script;
    hyq_reply fake;
    hyq_result fres[64];
    double fmean[128];
} spy_t;

static int spy_run(void *self, const hyq_request *req, const hyq_reply **out) {
    spy_t *s = (spy_t *)self;
    size_t i, o;
    int rc;
    if (s->nreq < 256) s->ids[s->nreq] = req->id;
    s->nreq++;
    for (i = 0; i < req->nitems; ++i) {
        const hyq_item *it = &req->items[i];
        s->nitems++;
        if (it->kind != HYQ_AVERAGES) s->bad_kind++;
        if (it->tail && it->tail->nqubits != it->circuit->nqubits) s->bad_tail++;
        for (o = 0; o < it->nobs; ++o) {
            size_t t;
            for (t = 0; t < it->obs[o].nterms; ++t) {
                const uint64_t m = it->obs[o].terms[t].x | it->obs[o].terms[t].z;
                if (o == 0 && (m >> s->n_sys) != 0) s->bad_obs++;
                if (o == 1 && !(it->obs[o].terms[t].x == 0 && it->obs[o].terms[t].z == (1ULL << (it->circuit->nqubits - 1))))
                    s->bad_obs++;
                if (o == 1) s->nested_jump++;
            }
        }
    }
    rc = s->inner->run(s->inner->self, req, out);
    if (rc < 0 || s->mode == 0) return rc;
    s->fake = **out;
    for (i = 0; i < s->fake.nitems && i < 64; ++i) s->fres[i] = (*out)->results[i];
    s->fake.results = s->fres;
    if (s->mode == 1) s->fake.request_id ^= 1;
    if (s->mode == 2) { s->fmean[0] = NAN; s->fres[0].mean = s->fmean; }
    if (s->mode == 3) s->fres[0].var = NULL;
    if (s->mode == 4) s->fres[0].status = HYQ_E_BACKEND;
    if (s->mode == 5) s->fake.cost.seconds = NAN;
    if (s->mode == 6) s->fake.cost.seconds = -5.0;
    if (s->mode == 7)
        for (i = 0; i < s->fake.nitems && i < 64; ++i) { s->fmean[i] = s->script[i]; s->fres[i].mean = &s->fmean[i]; }
    *out = &s->fake;
    return rc;
}
static const char *spy_err(void *self) { (void)self; return "spy"; }
static void spy_destroy(void *self) { (void)self; }
static hyq_backend spy_backend(spy_t *s) {
    hyq_backend b;
    memset(&b, 0, sizeof(b));
    b.abi = HYQ_ABI; b.self = s; b.run = spy_run; b.error = spy_err; b.destroy = spy_destroy;
    return b;
}

/* ================================================================== models */
static const hyq_pauli ANCH_H[] = {{0, 1, -0.5}};                    /* H = -Z/2 */
static const hyq_pauli ANCH_A[] = {{1, 0, 1.0}};                     /* A = X */
static const hyq_pauli G2_H[] = {{0, 3, 1.0}, {1, 0, 0.7}, {2, 0, 0.7}, {0, 1, 0.2}};
static const hyq_pauli G2_POOL[] = {{1, 1, 1.0}, {0, 2, 1.0}};       /* {Y0, Z1} */
static const hyq_pauli G1_H[] = {{0, 3, 1.0}, {1, 0, 0.7}, {2, 0, 0.6}, {0, 1, 0.3}};
static const hyq_op OP_X0 = {HYQ_X, {0, -1}, 0, {{-1, 0, 0.0, 0.0}, {-1, 0, 0.0, 0.0}, {-1, 0, 0.0, 0.0}}, 0, 0};

static hyq_observable obs_of(const hyq_pauli *t, size_t n) { hyq_observable o; o.nterms = n; o.terms = t; return o; }

/* Heisenberg-type sum_edges J (ax XX + ay YY + az ZZ) + hz sum Z */
static size_t heis(hyq_pauli *t, int n, const int (*e)[2], const double *J, size_t ne, double ax, double ay,
                   double az, double hz) {
    size_t k = 0, i;
    for (i = 0; i < ne; ++i) {
        const uint64_t m = (1ULL << e[i][0]) | (1ULL << e[i][1]);
        t[k].x = m; t[k].z = 0; t[k++].coeff = J[i] * ax;
        t[k].x = m; t[k].z = m; t[k++].coeff = J[i] * ay; /* P(x = z = m) = i^2 (XZ)(XZ) = Y_i Y_j */
        t[k].x = 0; t[k].z = m; t[k++].coeff = J[i] * az;
    }
    for (i = 0; hz != 0.0 && i < (size_t)n; ++i) { t[k].x = 0; t[k].z = 1ULL << i; t[k++].coeff = hz; }
    return k;
}

static hyq_owned_circuit *xprep(int n, uint64_t bits) {
    hyq_op ops[64];
    hyq_circuit c;
    hyq_owned_circuit *oc = NULL;
    int q, k = 0;
    for (q = 0; q < n; ++q) if ((bits >> q) & 1) { ops[k] = OP_X0; ops[k].q[0] = q; ++k; }
    c.id = 1; c.nqubits = n; c.nparams = 0; c.nops = (size_t)k; c.ops = ops;
    if (hyq_owned_circuit_new(&c, &oc) < 0) return NULL;
    return oc;
}

/* ================================================================== section: layout & defaults */
static void t_layout(void) {
    hyq_dqe_lindblad_options a;
    hyq_dqe_local_options b;
    CHECK(sizeof(hyq_dqe_lindblad_options) == 128, "lindblad options size %zu", sizeof(hyq_dqe_lindblad_options));
    CHECK(sizeof(hyq_dqe_local_options) == 88, "local options size %zu", sizeof(hyq_dqe_local_options));
    CHECK(offsetof(hyq_dqe_lindblad_options, reserved) == 60 && offsetof(hyq_dqe_lindblad_options, tau) == 64 &&
          offsetof(hyq_dqe_lindblad_options, seed) == 120, "lindblad offsets");
    CHECK(offsetof(hyq_dqe_local_options, measure_ancilla_jumps) == 44 && offsetof(hyq_dqe_local_options, strength) == 48 &&
          offsetof(hyq_dqe_local_options, seed) == 80, "local offsets");
    hyq_dqe_lindblad_options_init(&a);
    CHECK(a.struct_size == 128 && a.rounds == 4 && a.filter_kind == HYQ_DQE_FILTER_ERF && a.quad_order == 0 &&
          a.split_order == HYQ_DQE_SPLIT_STRANG && a.trotter_order == 2 && a.trotter_steps_ds == 1 &&
          a.dilation_substeps == 1 && a.coherent_drift == 1 && a.eval_schedule == HYQ_DQE_EVAL_PROGRESSIVE &&
          a.group_commuting == 1 && a.fold == 1 && a.stall_rounds == 2 && a.measure_ancilla_jumps == 0 &&
          a.reserved == 0 && a.tau == 1.0 && a.gap_est == 0.0 && a.spec_bound == 0.0 && a.filter_sigma == 0.0 &&
          a.quad_s_max == 0.0 && a.energy_tol == 0.0 && a.shots_per_group == 0 && a.seed == 1, "lindblad defaults");
    hyq_dqe_local_options_init(&b);
    CHECK(b.struct_size == 88 && b.sweeps == 2 && b.max_steps == 0 && b.kick_kind == HYQ_DQE_KICK_CYCLE_SUPPORT &&
          b.weight_proportional == 1 && b.sort_by_weight == 1 && b.eval_schedule == HYQ_DQE_EVAL_PROGRESSIVE &&
          b.group_commuting == 1 && b.fold == 1 && b.stall_rounds == 2 && b.measure_ancilla_jumps == 0 &&
          b.strength == 0.5 && b.cooling_decay == 0.0 && b.energy_tol == 0.0 && b.shots_per_group == 0 && b.seed == 1,
          "local defaults");
    hyq_dqe_lindblad_options_init(NULL); hyq_dqe_local_options_init(NULL); /* no crash */
}

/* ================================================================== G1: anchors */
static double anchor_F(const hyq_dqe_lindblad_options *o, int R, double *E) {
    hyq_observable H = obs_of(ANCH_H, 1), A = obs_of(ANCH_A, 1);
    hyq_owned_circuit *init = xprep(1, 1), *oc = NULL;
    double F = NAN;
    cplx *rho;
    int rc = hyq_dqe_lindblad_circuit_new(1, hyq_owned_circuit_get(init), NULL, &H, &A, 1, o, R, &oc);
    if (rc == HYQ_OK && (rho = rho_of(oc, 1)) != NULL) {
        F = creal(rho[0]);
        *E = -0.5 * creal(rho[0]) + 0.5 * creal(rho[3]);
        free(rho);
    }
    hyq_owned_circuit_destroy(oc); hyq_owned_circuit_destroy(init);
    return F;
}

static void t_anchors(void) {
    hyq_dqe_lindblad_options o;
    double E, F;
    const double c1 = cos(1.0);
    struct { double tau; int R; double F; } a1[3];
    int i, sp;
    a1[0].tau = 0.25; a1[0].R = 1; a1[0].F = sin(0.5) * sin(0.5);
    a1[1].tau = 1.0; a1[1].R = 4; a1[1].F = 1.0 - c1 * c1 * c1 * c1 * c1 * c1 * c1 * c1;
    a1[2].tau = PI * PI / 4.0; a1[2].R = 1; a1[2].F = 1.0;
    /* Anchor 1 (ideal lowering filter): narrow resolved Gaussian, kappa_- = 1, kappa_+ ~ 1e-17 */
    for (sp = 1; sp <= 2; ++sp) for (i = 0; i < 3; ++i) {
        hyq_dqe_lindblad_options_init(&o);
        o.rounds = a1[i].R; o.tau = a1[i].tau; o.filter_kind = HYQ_DQE_FILTER_GAUSSIAN; o.spec_bound = 1.0;
        o.filter_sigma = 0.2; o.quad_s_max = 50.0; o.quad_order = 100; o.split_order = sp;
        F = anchor_F(&o, a1[i].R, &E);
        CHECK(fabs(F - a1[i].F) <= 1e-12 && fabs(E - (0.5 - a1[i].F)) <= 1e-12,
              "anchor 1 split %d tau %.4f R %d: F %.17g vs %.17g (err %.2e)", sp, a1[i].tau, a1[i].R, F, a1[i].F, F - a1[i].F);
    }
    /* Anchor 2 (blueprint 2.8): GAUSS w0 = 1, sigma = 0.4, S_max = 3, N_q = 2, tau = 1, no drift */
    hyq_dqe_lindblad_options_init(&o);
    o.rounds = 1; o.filter_kind = HYQ_DQE_FILTER_GAUSSIAN; o.spec_bound = 1.0; o.filter_sigma = 0.4; o.quad_s_max = 3.0;
    o.quad_order = 2; o.coherent_drift = 0;
    F = anchor_F(&o, 1, &E);
    CHECK(fabs(F - 0.4703657384503572) <= 1e-12 && fabs(E - 0.0296342615496428) <= 1e-12,
          "anchor 2: F %.17g E %.17g", F, E);
    {   /* the same against an explicit 5-node Strang product of exp(-i eta/2 G_j) on (system, ancilla) */
        const double sig = 0.4, ds = 1.5, eta = 1.0;
        cplx U[16], T[16], W[16], psi[4], out[4];
        int k, r, c;
        for (k = 0; k < 16; ++k) U[k] = (k % 5 == 0);
        for (k = 0; k < 9; ++k) { /* forward j=-2..1 (half), turnaround j=2 (full), reverse j=1..-2 (half) */
            const int jj = k < 4 ? k - 2 : k == 4 ? 2 : 6 - k;
            const double s = jj * ds, th = (k == 4 ? 1.0 : 0.5) * eta;
            cplx w = ds * sig / sqrt(2 * PI) * exp(-0.5 * sig * sig * s * s) * cexp(I * 1.0 * s);
            double mag, phi;
            cplx Asys[4], G[16];
            if (jj == 2 || jj == -2) w *= 0.5;
            mag = cabs(w); phi = carg(w);
            /* A(s) = e^{iHs} X e^{-iHs}, H = -Z/2: <0|A|1> = e^{-is}... computed directly */
            Asys[0] = 0; Asys[1] = cexp(-I * s); Asys[2] = cexp(I * s); Asys[3] = 0;
            /* index = a*2 + sys; G = (cos phi X_a + sin phi Y_a) x A(s) */
            memset(G, 0, sizeof(G));
            for (r = 0; r < 2; ++r) for (c = 0; c < 2; ++c) {
                G[(2 + r) * 4 + c] = cexp(I * phi) * Asys[r * 2 + c];      /* |1><0|_a */
                G[r * 4 + (2 + c)] = cexp(-I * phi) * Asys[r * 2 + c];     /* |0><1|_a */
            }
            for (r = 0; r < 16; ++r) W[r] = sin(th * mag) * (-I) * G[r] + ((r % 5 == 0) ? cos(th * mag) : 0.0);
            matmul(W, U, T, 4); memcpy(U, T, sizeof(U));
        }
        psi[0] = 0; psi[1] = 1; psi[2] = 0; psi[3] = 0;
        for (r = 0; r < 4; ++r) { out[r] = 0; for (c = 0; c < 4; ++c) out[r] += U[r * 4 + c] * psi[c]; }
        CHECK(fabs((creal(out[0] * conj(out[0])) + creal(out[2] * conj(out[2]))) - F) <= 1e-12,
              "anchor 2 vs explicit Strang product: %.17g vs %.17g", creal(out[0] * conj(out[0])) + creal(out[2] * conj(out[2])), F);
    }
}

/* ================================================================== G1: Mode B vs host Kraus iteration */
static uint64_t rng_s = 0x1234567ULL;
static double urand(void) {
    rng_s ^= rng_s << 13; rng_s ^= rng_s >> 7; rng_s ^= rng_s << 17;
    return (double)(rng_s >> 11) / 9007199254740992.0;
}

static void kraus_ref(int n, const hyq_pauli *T, size_t nt, const hyq_dqe_local_options *o, int S, uint64_t init,
                      cplx *rho) {
    /* merge (first appearance), strip zeros, stable sort by |c| desc when sort_by_weight */
    hyq_pauli m[16];
    size_t L = 0, i, j;
    const size_t d = (size_t)1 << n;
    double cmax = 0.0;
    int s;
    for (i = 0; i < nt; ++i) {
        if ((T[i].x | T[i].z) == 0) continue;
        for (j = 0; j < L; ++j) if (m[j].x == T[i].x && m[j].z == T[i].z) break;
        if (j == L) { m[L] = T[i]; ++L; } else m[j].coeff += T[i].coeff;
    }
    for (i = 0, j = 0; i < L; ++i) if (m[i].coeff != 0.0) m[j++] = m[i];
    L = j;
    if (o->sort_by_weight) for (i = 1; i < L; ++i) { /* insertion sort: stable */
        hyq_pauli v = m[i];
        j = i;
        while (j > 0 && fabs(m[j - 1].coeff) < fabs(v.coeff)) { m[j] = m[j - 1]; --j; }
        m[j] = v;
    }
    for (i = 0; i < L; ++i) cmax = fmax(cmax, fabs(m[i].coeff));
    memset(rho, 0, d * d * sizeof(cplx));
    rho[init * d + init] = 1.0;
    for (s = 0; s < S; ++s) {
        const hyq_pauli *P = &m[(size_t)s % L];
        const int sw = s / (int)L;
        double eps = o->strength / (1.0 + o->cooling_decay * sw), al;
        cplx *Pm = (cplx *)calloc(d * d, sizeof(cplx)), *Pi = (cplx *)calloc(d * d, sizeof(cplx));
        cplx *Q = (cplx *)calloc(d * d, sizeof(cplx)), *W0 = (cplx *)calloc(d * d, sizeof(cplx));
        cplx *W1 = (cplx *)calloc(d * d, sizeof(cplx)), *T1 = (cplx *)calloc(d * d, sizeof(cplx));
        cplx *T2 = (cplx *)calloc(d * d, sizeof(cplx)), *Wd = (cplx *)calloc(d * d, sizeof(cplx));
        cplx *acc = (cplx *)calloc(d * d, sizeof(cplx));
        uint64_t sup = P->x | P->z;
        int w = popc(sup), pick, q, t;
        if (o->weight_proportional) eps *= fabs(P->coeff) / cmax;
        eps = eps < 0 ? 0 : eps > 1 ? 1 : eps;
        al = asin(sqrt(eps));
        pauli_add(Pm, n, P->x, P->z, P->coeff > 0 ? 1.0 : -1.0);
        for (i = 0; i < d * d; ++i) Pi[i] = 0.5 * Pm[i] + ((i % (d + 1) == 0) ? 0.5 : 0.0);
        pick = o->kick_kind == HYQ_DQE_KICK_FIRST_QUBIT ? 0 : sw % w;
        for (q = 0, t = 0; q < n; ++q) { if (!((sup >> q) & 1)) continue; if (t++ == pick) break; }
        if ((P->x >> q) & 1) pauli_add(Q, n, 0, 1ULL << q, 1.0); else pauli_add(Q, n, 1ULL << q, 0, 1.0);
        for (i = 0; i < d * d; ++i) W0[i] = ((i % (d + 1) == 0) ? 1.0 : 0.0) - Pi[i] + cos(al) * Pi[i];
        matmul(Q, Pi, W1, d);
        for (i = 0; i < d * d; ++i) W1[i] *= sin(al);
        matmul(W0, rho, T1, d); dagger(W0, Wd, d); matmul(T1, Wd, acc, d);
        matmul(W1, rho, T1, d); dagger(W1, Wd, d); matmul(T1, Wd, T2, d);
        for (i = 0; i < d * d; ++i) rho[i] = acc[i] + T2[i];
        free(Pm); free(Pi); free(Q); free(W0); free(W1); free(T1); free(T2); free(Wd); free(acc);
    }
}

static void t_modeb_kraus(void) {
    int n, trial, cfg;
    double worst = 0.0;
    for (n = 1; n <= 3; ++n) for (trial = 0; trial < 3; ++trial) for (cfg = 0; cfg < 2; ++cfg) {
        hyq_pauli T[6];
        hyq_observable H;
        hyq_dqe_local_options o;
        hyq_owned_circuit *init, *oc = NULL;
        const size_t d = (size_t)1 << n;
        cplx *rho, *ref = (cplx *)calloc(d * d, sizeof(cplx));
        size_t k, nt = 0;
        uint64_t b0 = (uint64_t)(urand() * (double)d) % d;
        int S, rc;
        while (nt < 4) {
            uint64_t x = (uint64_t)(urand() * (double)d) % d, z = (uint64_t)(urand() * (double)d) % d;
            if (!(x | z)) continue;
            T[nt].x = x; T[nt].z = z; T[nt].coeff = 2.0 * urand() - 1.0; ++nt;
        }
        T[nt] = T[0]; T[nt].coeff = 0.3; ++nt; /* a duplicate to merge */
        H = obs_of(T, nt);
        hyq_dqe_local_options_init(&o);
        if (cfg) { o.kick_kind = HYQ_DQE_KICK_FIRST_QUBIT; o.weight_proportional = 0; o.strength = 0.8; o.cooling_decay = 0.5; o.sort_by_weight = 0; }
        o.max_steps = 13 - n; S = o.max_steps;
        init = xprep(n, b0);
        rc = hyq_dqe_local_circuit_new(n, hyq_owned_circuit_get(init), NULL, &H, &o, S, &oc);
        CHECK(rc == HYQ_OK, "local circuit n %d rc %d", n, rc);
        if (rc == HYQ_OK && (rho = rho_of(oc, n)) != NULL) {
            kraus_ref(n, T, nt, &o, S, b0, ref);
            for (k = 0; k < d * d; ++k) worst = fmax(worst, cabs(rho[k] - ref[k]));
            free(rho);
        }
        free(ref); hyq_owned_circuit_destroy(oc); hyq_owned_circuit_destroy(init);
    }
    CHECK(worst <= 1e-12, "Mode B circuit vs host Kraus: max |rho - rho_ref| = %.2e", worst);
    NOTE("Mode B circuit vs host Kraus iteration (n = 1..3, 18 cases): max entry error %.2e", worst);
}

/* ================================================================== G1: O(tau^2) Strang, O(tau) first-order */
static double g1_err(int split, int ks, double tau, const hyq_pauli *At, size_t nA) {
    const int n = 2;
    hyq_observable H = obs_of(G1_H, 4), A = obs_of(At, nA);
    hyq_dqe_lindblad_options o;
    hyq_owned_circuit *oc = NULL, *init = NULL;
    cplx *rho, *Hd, *Ad, *K, *G, *E, *Uj, *Ujd, *T1, *T2, psi0[4], fin[8], ref[16];
    const double w0 = 3.0, sig = 0.28, smax = 3.0 / 0.28;
    const int nq = 16;
    const double ds = smax / nq;
    double err = 0.0;
    int j, r, c, k, ok;
    hyq_op prep[2];
    hyq_circuit pc;
    hyq_dqe_lindblad_options_init(&o);
    o.rounds = 1; o.tau = tau; o.coherent_drift = 0; o.split_order = split; o.trotter_steps_ds = ks;
    o.filter_kind = HYQ_DQE_FILTER_GAUSSIAN; o.spec_bound = w0; o.filter_sigma = sig; o.quad_s_max = smax; o.quad_order = nq;
    /* a fixed generic product state: RY(0.7) on q0, RX(1.3) on q1 */
    prep[0] = OP_X0; prep[0].gate = HYQ_RY; prep[0].a[0].shift = 0.7;
    prep[1] = OP_X0; prep[1].gate = HYQ_RX; prep[1].q[0] = 1; prep[1].a[0].shift = 1.3;
    pc.id = 1; pc.nqubits = 2; pc.nparams = 0; pc.nops = 2; pc.ops = prep;
    hyq_owned_circuit_new(&pc, &init);
    ok = hyq_dqe_lindblad_circuit_new(n, hyq_owned_circuit_get(init), NULL, &H, &A, 1, &o, 1, &oc) == HYQ_OK;
    rho = ok ? rho_of(oc, n) : NULL;
    {   /* exact: K = sum_j w_j e^{iHs_j} A e^{-iHs_j}; |out> = exp(-i sqrt(tau) [[0, K^+], [K, 0]]) |0>|psi> */
        cplx *ps = exact_state(hyq_owned_circuit_get(init));
        for (k = 0; k < 4; ++k) psi0[k] = ps[k];
        free(ps);
    }
    Hd = dense_obs(&H, n); Ad = dense_obs(&A, n);
    K = (cplx *)calloc(16, sizeof(cplx)); Uj = (cplx *)calloc(16, sizeof(cplx)); Ujd = (cplx *)calloc(16, sizeof(cplx));
    T1 = (cplx *)calloc(16, sizeof(cplx)); T2 = (cplx *)calloc(16, sizeof(cplx));
    G = (cplx *)calloc(64, sizeof(cplx)); E = (cplx *)calloc(64, sizeof(cplx));
    for (j = -nq; j <= nq; ++j) {
        const double s = j * ds;
        cplx w = ds * sig / sqrt(2 * PI) * exp(-0.5 * sig * sig * s * s) * cexp(I * w0 * s);
        if (j == nq || j == -nq) w *= 0.5;
        herm_funcs(Hd, 4, NULL, -s, Uj, NULL, 0); /* e^{+iHs} */
        dagger(Uj, Ujd, 4);
        matmul(Uj, Ad, T1, 4); matmul(T1, Ujd, T2, 4);
        for (k = 0; k < 16; ++k) K[k] += w * T2[k];
    }
    for (r = 0; r < 4; ++r) for (c = 0; c < 4; ++c) { G[(4 + r) * 8 + c] = K[r * 4 + c]; G[r * 8 + 4 + c] = conj(K[c * 4 + r]); }
    herm_funcs(G, 8, NULL, sqrt(tau), E, NULL, 0);
    for (r = 0; r < 8; ++r) { fin[r] = 0; for (c = 0; c < 4; ++c) fin[r] += E[r * 8 + c] * psi0[c]; }
    for (r = 0; r < 4; ++r) for (c = 0; c < 4; ++c) ref[r * 4 + c] = fin[r] * conj(fin[c]) + fin[4 + r] * conj(fin[4 + c]);
    if (rho) for (k = 0; k < 16; ++k) err = fmax(err, cabs(rho[k] - ref[k]));
    else err = NAN;
    free(rho); free(Hd); free(Ad); free(K); free(Uj); free(Ujd); free(T1); free(T2); free(G); free(E);
    hyq_owned_circuit_destroy(oc); hyq_owned_circuit_destroy(init);
    return err;
}

static void t_g1_scaling(void) {
    const double taus[4] = {0.4, 0.2, 0.1, 0.05};
    double es[4], ef[4];
    int i;
    static const hyq_pauli AC[] = {{1, 0, 1.0}, {0, 1, 0.5}}; /* red-team item 3: anticommuting L_A = 2 coupling X0 + Z0/2 */
    double ea[4];
    for (i = 0; i < 4; ++i) {
        es[i] = g1_err(HYQ_DQE_SPLIT_STRANG, 64, taus[i], ANCH_A, 1); ef[i] = g1_err(HYQ_DQE_SPLIT_FIRST, 64, taus[i], ANCH_A, 1);
        ea[i] = g1_err(HYQ_DQE_SPLIT_STRANG, 64, taus[i], AC, 2);
    }
    for (i = 0; i < 3; ++i) CHECK(ea[i] / ea[i + 1] >= 3.7, "STRANG L_A = 2 halving ratio %.3f", ea[i] / ea[i + 1]);
    NOTE("item 3 STRANG, A = X0 + Z0/2 (anticommuting): errs %.2e %.2e %.2e %.2e ratios %.2f %.2f %.2f", ea[0], ea[1], ea[2],
         ea[3], ea[0] / ea[1], ea[1] / ea[2], ea[2] / ea[3]);
    for (i = 0; i < 3; ++i) {
        CHECK(es[i] / es[i + 1] >= 3.7, "STRANG halving tau %.3f -> %.3f: ratio %.3f (errs %.2e %.2e)", taus[i], taus[i + 1],
              es[i] / es[i + 1], es[i], es[i + 1]);
        CHECK(ef[i] / ef[i + 1] >= 1.8 && ef[i] / ef[i + 1] <= 2.2, "FIRST halving ratio %.3f", ef[i] / ef[i + 1]);
    }
    NOTE("G1 STRANG (k_t=64) errs %.2e %.2e %.2e %.2e ratios %.2f %.2f %.2f", es[0], es[1], es[2], es[3], es[0] / es[1],
         es[1] / es[2], es[2] / es[3]);
    NOTE("G1 FIRST  (k_t=64) errs %.2e %.2e %.2e %.2e ratios %.2f %.2f %.2f", ef[0], ef[1], ef[2], ef[3], ef[0] / ef[1],
         ef[1] / ef[2], ef[2] / ef[3]);
}

/* ================================================================== cooling runs (G2 / G3) */
typedef struct { double E, F, Einit, E0; int ok; } cool_t;

/* runs the algorithm on the reference oracle (shots 0), then judges the lowest-energy checkpoint with the oracle */
static cool_t run_lind(int n, const hyq_observable *H, const hyq_circuit *init, const double *theta,
                       const hyq_observable *pool, size_t npool, const hyq_dqe_lindblad_options *o, double *hist) {
    cool_t c;
    hyq_alg *alg = hyq_dqe_lindblad_new(n, init, theta, H, pool, npool, o);
    hyq_report rep;
    hyq_owned_circuit *oc = NULL;
    const size_t d = (size_t)1 << n;
    cplx *Hd = dense_obs(H, n), *P = (cplx *)calloc(d * d, sizeof(cplx)), *rho;
    double *ev = (double *)calloc(d, sizeof(double));
    size_t np = 0, k;
    const double *Es = NULL;
    memset(&c, 0, sizeof(c));
    herm_funcs(Hd, d, ev, 0.0, NULL, P, 1e-9);
    c.E0 = ev[0];
    if (alg && hyq_run(alg, g_ref, NULL, NULL) == HYQ_OK && alg->report(alg->self, &rep) == HYQ_OK &&
        hyq_dqe_history(alg, &np, NULL, &Es, NULL, NULL) == HYQ_OK && np > 0 &&
        hyq_dqe_circuit(alg, (int32_t)(np - 1), &oc) == HYQ_OK && (rho = rho_of(oc, n)) != NULL) {
        c.E = rep.values[0]; c.Einit = Es[0];
        c.F = tr_re(P, rho, d);
        c.ok = fabs(tr_re(Hd, rho, d) - c.E) <= 1e-9; /* algorithm energy == oracle energy */
        if (hist) for (k = 0; k < np; ++k) hist[k] = Es[k];
        free(rho);
    }
    hyq_owned_circuit_destroy(oc);
    if (alg) alg->destroy(alg->self);
    free(Hd); free(P); free(ev);
    return c;
}

/* unfiltered control: K = A (f = delta), same ancillas and pool, no drift: exp(-i sqrt(tau) X_a x A) per round */
static double control_E(int n, const hyq_observable *H, const hyq_circuit *init, const hyq_pauli *pool, size_t npool,
                        int R, double tau) {
    hyq_op ops[256];
    hyq_circuit c;
    hyq_owned_circuit *oc = NULL;
    size_t k = 0, i;
    int r;
    double E = NAN;
    cplx *Hd = dense_obs(H, n), *rho;
    for (i = 0; i < init->nops; ++i) ops[k++] = init->ops[i];
    for (r = 0; r < R; ++r) {
        const hyq_pauli *A = &pool[(size_t)r % npool];
        ops[k] = OP_X0; ops[k].gate = HYQ_PAULI_ROT; ops[k].q[0] = 0;
        ops[k].x = A->x | (1ULL << (n + r)); ops[k].z = A->z; ops[k].a[0].shift = 2.0 * sqrt(tau) * A->coeff; ++k;
    }
    c.id = 1; c.nqubits = n + R; c.nparams = 0; c.nops = k; c.ops = ops;
    if (hyq_owned_circuit_new(&c, &oc) == HYQ_OK && (rho = rho_of(oc, n)) != NULL) { E = tr_re(Hd, rho, (size_t)1 << n); free(rho); }
    hyq_owned_circuit_destroy(oc); free(Hd);
    return E;
}

static void t_g2(void) {
    hyq_observable H = obs_of(G2_H, 4), pool[2];
    hyq_dqe_lindblad_options o;
    hyq_owned_circuit *prep = NULL;
    cplx *Hd = dense_obs(&H, 2);
    double ev[4], vec[4], A[16], V[16], Ec;
    cool_t c;
    int k;
    /* G2 H is real symmetric: top eigenvector directly */
    for (k = 0; k < 16; ++k) A[k] = creal(Hd[k]);
    jacobi(A, 4, ev, V);
    for (k = 0; k < 4; ++k) vec[k] = V[k * 4 + 3];
    CHECK(fabs(ev[3] - 1.764907) < 1e-5 && fabs(ev[0] + 1.764907) < 1e-5, "G2 spectrum %.6f %.6f", ev[0], ev[3]);
    CHECK(hyq_prep_amplitudes_new(2, vec, 0, &prep) == HYQ_OK, "G2 prep");
    pool[0] = obs_of(&G2_POOL[0], 1); pool[1] = obs_of(&G2_POOL[1], 1);
    hyq_dqe_lindblad_options_init(&o);
    o.rounds = 6;
    c = run_lind(2, &H, hyq_owned_circuit_get(prep), NULL, NULL, 0, &o, NULL);
    NOTE("G2 blueprint defaults (pool {Z,X,Y}, tau 1): E6 %.4f F_gs %.3f closed %.3f (below the gate: disclosed)", c.E, c.F,
         (c.Einit - c.E) / (c.Einit - c.E0));
    c = run_lind(2, &H, hyq_owned_circuit_get(prep), NULL, pool, 2, &o, NULL);
    Ec = control_E(2, &H, hyq_owned_circuit_get(prep), G2_POOL, 2, 6, 1.0);
    CHECK(c.ok && fabs(c.Einit - ev[3]) < 1e-9, "G2 init energy %.6f", c.Einit);
    CHECK(c.F >= 0.80, "G2 F_gs %.4f", c.F);
    CHECK((c.Einit - c.E) / (c.Einit - c.E0) >= 0.92, "G2 closed %.4f", (c.Einit - c.E) / (c.Einit - c.E0));
    CHECK(Ec - c.E >= 1.40, "G2 margin over unfiltered control %.4f (control %.4f)", Ec - c.E, Ec);
    NOTE("G2 pool {Y0, Z1}, tau 1, R 6 (N 8): E6 %.4f F_gs %.4f closed %.4f control %.4f margin %.4f", c.E, c.F,
         (c.Einit - c.E) / (c.Einit - c.E0), Ec, Ec - c.E);
    hyq_owned_circuit_destroy(prep); free(Hd);
}

static void t_g3(void) {
    static const int tri_e[3][2] = {{0, 1}, {1, 2}, {0, 2}};
    static const double tri_j[3] = {1, 1, 1};
    static const int jj_e[5][2] = {{0, 1}, {1, 2}, {2, 3}, {0, 2}, {1, 3}};
    static const double jj_j[5] = {0.5, 0.5, 0.5, 0.25, 0.25};
    hyq_pauli tri[16], jj[16], tf[16], xy[6];
    hyq_observable Ht, Hj, Htf, pool[6];
    hyq_dqe_lindblad_options o;
    hyq_owned_circuit *neel = xprep(4, 0xA), *neel6 = NULL;
    cool_t c;
    double hist[8];
    size_t k;
    int q, mono = 1;
    Ht = obs_of(tri, heis(tri, 3, tri_e, tri_j, 3, 0.5, 0.5, 0.4, 0.2));
    Hj = obs_of(jj, heis(jj, 4, jj_e, jj_j, 5, 1.0, 1.0, 1.0, 0.0));
    for (q = 0; q < 3; ++q) {
        xy[2 * q].x = 1ULL << q; xy[2 * q].z = 0; xy[2 * q].coeff = 1.0;
        xy[2 * q + 1].x = 1ULL << q; xy[2 * q + 1].z = 1ULL << q; xy[2 * q + 1].coeff = 1.0;
    }
    for (k = 0; k < 6; ++k) pool[k] = obs_of(&xy[k], 1);
    /* XXZ triangle from |000> (E = +1.80, zero ground overlap) */
    hyq_dqe_lindblad_options_init(&o);
    o.rounds = 6;
    c = run_lind(3, &Ht, NULL, NULL, NULL, 0, &o, NULL);
    NOTE("G3 triangle blueprint defaults: E6 %.4f F_gs %.3f (auto gap 1.2 >> true gap 0.4: below the gate, disclosed)", c.E, c.F);
    CHECK(fabs(c.E0 + 1.6) < 1e-9 && fabs(c.Einit - 1.8) < 1e-9, "triangle E0 %.6f E_init %.6f", c.E0, c.Einit);
    o.gap_est = 0.4; o.tau = 2.0;
    c = run_lind(3, &Ht, NULL, NULL, pool, 6, &o, NULL);
    CHECK(c.ok && c.F >= 0.85 && c.E <= -1.48, "G3 triangle: E6 %.4f F_gs %.4f", c.E, c.F);
    NOTE("G3 triangle (pool X0 Y0 X1 Y1 X2 Y2, gap_est 0.4, tau 2, R 6, N 9): E6 %.4f F_gs %.4f", c.E, c.F);
    /* 4Q J1-J2 open chain from Neel |0101> */
    hyq_dqe_lindblad_options_init(&o);
    o.rounds = 6;
    c = run_lind(4, &Hj, hyq_owned_circuit_get(neel), NULL, NULL, 0, &o, NULL);
    NOTE("G3 J1-J2 blueprint defaults (tau 1): E6 %.4f F_gs %.3f (below the gate, disclosed)", c.E, c.F);
    CHECK(fabs(c.E0 + 3.0) < 1e-9 && fabs(c.Einit + 1.0) < 1e-9, "J1-J2 E0 %.6f E_init %.6f", c.E0, c.Einit);
    o.tau = 2.0;
    c = run_lind(4, &Hj, hyq_owned_circuit_get(neel), NULL, NULL, 0, &o, NULL);
    CHECK(c.ok && c.E <= -2.45 && c.F >= 0.70, "G3 J1-J2: E6 %.4f F_gs %.4f", c.E, c.F);
    NOTE("G3 J1-J2 (default pool, tau 2, R 6, N 10): E6 %.4f F_gs %.4f", c.E, c.F);
    /* 6Q ferromagnetic TFIM from |010101>: R = 4 energies non-increasing */
    for (k = 0, q = 0; q < 5; ++q) { tf[k].x = 0; tf[k].z = 3ULL << q; tf[k++].coeff = -1.0; }
    for (q = 0; q < 6; ++q) { tf[k].x = 1ULL << q; tf[k].z = 0; tf[k++].coeff = -0.5; }
    Htf = obs_of(tf, k);
    neel6 = xprep(6, 0x2A);
    hyq_dqe_lindblad_options_init(&o);
    c = run_lind(6, &Htf, hyq_owned_circuit_get(neel6), NULL, NULL, 0, &o, hist);
    for (k = 0; k < 4; ++k) if (hist[k + 1] > hist[k] + 1e-12) mono = 0;
    CHECK(c.ok && mono, "6Q TFIM R 4 monotone: %.4f %.4f %.4f %.4f %.4f", hist[0], hist[1], hist[2], hist[3], hist[4]);
    NOTE("G3 6Q TFIM (defaults, R 4, N 10): %.4f -> %.4f -> %.4f -> %.4f -> %.4f (E0 %.4f)", hist[0], hist[1], hist[2],
         hist[3], hist[4], c.E0);
    hyq_owned_circuit_destroy(neel); hyq_owned_circuit_destroy(neel6);
}

/* Mode B frustration-free ferromagnetic Ising from an orthogonal bitstring (reference oracle widths) */
static void t_g3_modeb(void) {
    static const hyq_pauli F3[] = {{0, 3, -1.0}, {0, 6, -1.0}, {0, 1, -0.5}, {0, 2, -0.5}, {0, 4, -0.5}};
    hyq_observable H = obs_of(F3, 5);
    hyq_dqe_local_options o;
    hyq_owned_circuit *init = xprep(3, 5);
    hyq_alg *alg;
    hyq_report rep;
    hyq_dqe_local_options_init(&o);
    o.strength = 1.0; o.max_steps = 10;
    alg = hyq_dqe_local_new(3, hyq_owned_circuit_get(init), NULL, &H, &o);
    double Ef = NAN;
    if (alg && hyq_run(alg, g_ref, NULL, NULL) == HYQ_OK && alg->report(alg->self, &rep) == HYQ_OK && rep.nvalues == 1)
        Ef = rep.values[0];
    CHECK(fabs(Ef + 3.5) <= 1e-3, "Mode B ferro 3Q: E %.6f", Ef);
    NOTE("G3 Mode B ferro 3Q (strength 1, S 10, N 13) from |101>: E %.12f (E0 -3.5)", Ef);
    if (alg) alg->destroy(alg->self);
    hyq_owned_circuit_destroy(init);
}

/* ================================================================== G4: sampling, budget, early stop, schedules */
static void t_g4(void) {
    hyq_observable H = obs_of(G2_H, 4), pool[2];
    hyq_dqe_lindblad_options o;
    hyq_alg *a, *b;
    hyq_report ra, rb;
    hyq_budget bud;
    spy_t sp;
    hyq_backend spb;
    size_t np = 0, k;
    const double *E1 = NULL, *E2 = NULL, *J = NULL;
    const int32_t *anc = NULL;
    double Ep[8];
    int rc;
    pool[0] = obs_of(&G2_POOL[0], 1); pool[1] = obs_of(&G2_POOL[1], 1);
    /* exact vs 20000-shot QWC sampling */
    hyq_dqe_lindblad_options_init(&o);
    o.rounds = 2;
    a = hyq_dqe_lindblad_new(2, NULL, NULL, &H, pool, 2, &o);
    o.shots_per_group = 20000; o.seed = 11;
    b = hyq_dqe_lindblad_new(2, NULL, NULL, &H, pool, 2, &o);
    CHECK(a && b, "G4 constructors");
    if (a && b) {
        hyq_backend *sh = hyq_ref_statevector_new(5);
        CHECK(hyq_run(a, g_ref, NULL, NULL) == HYQ_OK && hyq_run(b, sh, NULL, NULL) == HYQ_OK, "G4 runs");
        a->report(a->self, &ra); b->report(b->self, &rb);
        CHECK(fabs(ra.values[0] - rb.values[0]) <= 3.5 * rb.error && rb.error > 0.0, "G4 sampled %.5f vs exact %.5f (err %.5f)",
              rb.values[0], ra.values[0], rb.error);
        CHECK((rb.flags & HYQ_FLAG_EXACT) == 0 && (ra.flags & HYQ_FLAG_EXACT) != 0, "G4 flags exact %u sampled %u", ra.flags, rb.flags);
        CHECK(ra.problem_size == 4 && ra.quantum_size == 16 && ra.nvalues == 1, "G4 sizes %llu %llu",
              (unsigned long long)ra.problem_size, (unsigned long long)ra.quantum_size);
        NOTE("G4 20000 shots/clique: E %.5f +- %.5f vs exact %.5f (%.2f sigma)", rb.values[0], rb.error, ra.values[0],
             fabs(ra.values[0] - rb.values[0]) / rb.error);
        sh->destroy(sh->self);
    }
    if (a) a->destroy(a->self);
    if (b) b->destroy(b->self);
    /* budget: 2 circuits per checkpoint (direct: 1 item) -> max_circuits 2 => 2 checkpoints then HYQ_E_BUDGET */
    hyq_dqe_lindblad_options_init(&o);
    o.rounds = 4;
    a = hyq_dqe_lindblad_new(2, NULL, NULL, &H, pool, 2, &o);
    bud.max_circuits = 2; bud.max_shots = 0; bud.max_seconds = 0.0;
    rc = a ? hyq_run(a, g_ref, &bud, NULL) : -99;
    CHECK(rc == HYQ_E_BUDGET, "G4 budget rc %d", rc);
    if (a) {
        hyq_dqe_history(a, &np, NULL, NULL, NULL, NULL);
        CHECK(np == 2 && a->report(a->self, &ra) == HYQ_OK && ra.nvalues == 1 && ra.quantum_size == 8,
              "G4 interim history np %zu quantum %llu", np, (unsigned long long)ra.quantum_size);
        a->destroy(a->self);
    }
    /* energy_tol early stop */
    o.energy_tol = 10.0; o.stall_rounds = 2;
    a = hyq_dqe_lindblad_new(2, NULL, NULL, &H, pool, 2, &o);
    CHECK(a && hyq_run(a, g_ref, NULL, NULL) == HYQ_OK && a->report(a->self, &ra) == HYQ_OK && ra.converged == 1 &&
          hyq_dqe_history(a, &np, NULL, NULL, NULL, NULL) == HYQ_OK && np == 3, "G4 energy_tol stop np %zu", np);
    if (a) a->destroy(a->self);
    /* PROGRESSIVE == BATCH_ALL == FINAL_ONLY bitwise on the exact oracle; jumps measured; requests inspected */
    o.energy_tol = 0.0; o.measure_ancilla_jumps = 1;
    memset(&sp, 0, sizeof(sp)); sp.inner = g_ref; sp.n_sys = 2; spb = spy_backend(&sp);
    a = hyq_dqe_lindblad_new(2, NULL, NULL, &H, pool, 2, &o);
    CHECK(a && hyq_run(a, &spb, NULL, NULL) == HYQ_OK, "progressive run");
    if (a) {
        hyq_dqe_history(a, &np, &anc, &E1, NULL, &J);
        for (k = 0; k < np; ++k) Ep[k] = E1[k];
        CHECK(np == 5 && anc[0] == 0 && anc[4] == 4 && J[0] == -1.0 && J[1] >= 0.0 && J[1] <= 1.0, "history np %zu", np);
        CHECK(sp.nreq == 5 && sp.bad_kind == 0 && sp.bad_tail == 0 && sp.bad_obs == 0 && sp.nested_jump == 4,
              "requests: n %zu kinds %zu tails %zu obs %zu jumps %zu", sp.nreq, sp.bad_kind, sp.bad_tail, sp.bad_obs, sp.nested_jump);
        for (k = 0; k < sp.nreq; ++k) {
            size_t m;
            for (m = 0; m < k; ++m) if (sp.ids[m] == sp.ids[k]) break;
            CHECK(sp.ids[k] != 0 && m == k, "request ids distinct and nonzero");
        }
        a->destroy(a->self);
    }
    o.eval_schedule = HYQ_DQE_EVAL_BATCH_ALL;
    a = hyq_dqe_lindblad_new(2, NULL, NULL, &H, pool, 2, &o);
    o.eval_schedule = HYQ_DQE_EVAL_FINAL_ONLY;
    b = hyq_dqe_lindblad_new(2, NULL, NULL, &H, pool, 2, &o);
    if (a && b && hyq_run(a, g_ref, NULL, NULL) == HYQ_OK && hyq_run(b, g_ref, NULL, NULL) == HYQ_OK) {
        int same = 1;
        hyq_dqe_history(a, &np, NULL, &E1, NULL, NULL);
        for (k = 0; k < np; ++k) if (E1[k] != Ep[k]) same = 0;
        CHECK(np == 5 && same, "BATCH_ALL == PROGRESSIVE bitwise");
        hyq_dqe_history(b, &np, &anc, &E2, NULL, NULL);
        CHECK(np == 1 && anc[0] == 4 && E2[0] == Ep[4], "FINAL_ONLY == PROGRESSIVE bitwise (%.17g vs %.17g)", E2[0], Ep[4]);
        b->report(b->self, &rb);
        CHECK(rb.error == 0.0 && rb.values[0] == Ep[4], "FINAL_ONLY report");
    } else CHECK(0, "batch/final runs");
    if (a) a->destroy(a->self);
    if (b) b->destroy(b->self);
    /* anchor 2: jump rate of the single round == F1 exactly (invariant 2D subspace) */
    {
        hyq_observable Ha = obs_of(ANCH_H, 1), Aa = obs_of(ANCH_A, 1);
        hyq_owned_circuit *x1 = xprep(1, 1);
        hyq_dqe_lindblad_options_init(&o);
        o.rounds = 1; o.filter_kind = HYQ_DQE_FILTER_GAUSSIAN; o.spec_bound = 1.0; o.filter_sigma = 0.4; o.quad_s_max = 3.0;
        o.quad_order = 2; o.coherent_drift = 0; o.measure_ancilla_jumps = 1;
        a = hyq_dqe_lindblad_new(1, hyq_owned_circuit_get(x1), NULL, &Ha, &Aa, 1, &o);
        CHECK(a && hyq_run(a, g_ref, NULL, NULL) == HYQ_OK && hyq_dqe_history(a, &np, NULL, &E1, NULL, &J) == HYQ_OK &&
              np == 2 && fabs(J[1] - 0.4703657384503572) <= 1e-12 && fabs(E1[1] - 0.0296342615496428) <= 1e-12,
              "anchor 2 jump rate %.17g", J ? J[1] : NAN);
        if (a) a->destroy(a->self);
        hyq_owned_circuit_destroy(x1);
    }
}

/* ================================================================== traps & argument checks */
static void t_args(void) {
    hyq_observable H = obs_of(G2_H, 4), Hbad, A = obs_of(ANCH_A, 1);
    static const hyq_pauli IDN[] = {{0, 0, 2.0}, {1, 0, 0.0}};
    static const hyq_pauli BIGQ[] = {{4, 0, 1.0}};
    static const hyq_pauli HUGEC[] = {{1, 0, 1e308}, {1, 0, 1e308}};
    hyq_pauli NANC[1] = {{1, 0, 0.0}};
    hyq_dqe_lindblad_options o;
    hyq_dqe_local_options l;
    hyq_owned_circuit *oc = (hyq_owned_circuit *)&o; /* poisoned: must be reset to NULL */
    hyq_alg *a;
    hyq_dqe_round_value rv;
    spy_t sp;
    hyq_backend spb;
    hyq_op rop = OP_X0;
    hyq_circuit pc;
    double th[1];
    int rc, m;
    NANC[0].coeff = NAN;
    hyq_dqe_lindblad_options_init(&o);
    CHECK(hyq_dqe_lindblad_circuit_new(2, NULL, NULL, &H, NULL, 0, &o, 5, &oc) == HYQ_E_ARG && oc == NULL, "round_upto > R");
    CHECK(hyq_dqe_lindblad_circuit_new(2, NULL, NULL, &H, NULL, 0, &o, -1, &oc) == HYQ_E_ARG, "round_upto < 0");
    CHECK(hyq_dqe_lindblad_circuit_new(0, NULL, NULL, &H, NULL, 0, &o, 0, &oc) == HYQ_E_ARG, "n = 0");
    CHECK(hyq_dqe_lindblad_circuit_new(2, NULL, NULL, NULL, NULL, 0, &o, 0, &oc) == HYQ_E_ARG, "H NULL");
    Hbad = obs_of(IDN, 2);
    CHECK(hyq_dqe_lindblad_circuit_new(2, NULL, NULL, &Hbad, NULL, 0, &o, 0, &oc) == HYQ_E_ARG, "identity-only H (Trap #30)");
    CHECK(hyq_dqe_lindblad_new(2, NULL, NULL, &Hbad, NULL, 0, &o) == NULL, "identity-only H ctor");
    Hbad = obs_of(BIGQ, 1);
    CHECK(hyq_dqe_lindblad_circuit_new(2, NULL, NULL, &Hbad, NULL, 0, &o, 0, &oc) == HYQ_E_ARG, "mask >= n (Trap #19)");
    Hbad = obs_of(HUGEC, 2);
    CHECK(hyq_dqe_lindblad_circuit_new(2, NULL, NULL, &Hbad, NULL, 0, &o, 0, &oc) == HYQ_E_ARG, "2c overflow (Trap #48)");
    Hbad = obs_of(NANC, 1);
    CHECK(hyq_dqe_lindblad_circuit_new(2, NULL, NULL, &Hbad, NULL, 0, &o, 0, &oc) == HYQ_E_ARG, "NaN coeff");
    CHECK(hyq_dqe_lindblad_circuit_new(2, NULL, NULL, &H, &A, 0, &o, 0, &oc) == HYQ_E_ARG, "couplings with n 0");
    CHECK(hyq_dqe_lindblad_circuit_new(2, NULL, NULL, &H, NULL, 1, &o, 0, &oc) == HYQ_E_ARG, "NULL couplings with n 1");
    Hbad = obs_of(IDN, 1);
    CHECK(hyq_dqe_lindblad_circuit_new(2, NULL, NULL, &H, &Hbad, 1, &o, 0, &oc) == HYQ_E_ARG, "identity coupling");
    o.struct_size = 120;
    CHECK(hyq_dqe_lindblad_circuit_new(2, NULL, NULL, &H, NULL, 0, &o, 0, &oc) == HYQ_E_ARG, "struct_size");
    for (m = 0; m < 18; ++m) {
        hyq_dqe_lindblad_options_init(&o);
        switch (m) {
        case 0: o.rounds = 0; break;              case 1: o.rounds = 61; break;
        case 2: o.filter_kind = 3; break;         case 3: o.quad_order = 513; break;
        case 4: o.split_order = 0; break;         case 5: o.trotter_order = 3; break;
        case 6: o.trotter_steps_ds = 0; break;    case 7: o.dilation_substeps = 0; break;
        case 8: o.coherent_drift = 2; break;      case 9: o.tau = 0.0; break;
        case 10: o.tau = INFINITY; break;         case 11: o.gap_est = -1.0; break;
        case 12: o.fold = 2; break;               case 13: o.stall_rounds = 0; break;
        case 14: o.measure_ancilla_jumps = 2; break; case 15: o.reserved = 1; break;
        case 16: o.filter_sigma = 1e-4; break;    /* auto N_q > 512: never silently alias (Trap #40) */
        default: o.spec_bound = 0.1; o.gap_est = 1.0; break; /* ERF b = 0.55 >= a = 0.1 */
        }
        CHECK(hyq_dqe_lindblad_new(2, NULL, NULL, &H, NULL, 0, &o) == NULL, "lindblad option case %d accepted", m);
    }
    for (m = 0; m < 9; ++m) {
        hyq_dqe_local_options_init(&l);
        switch (m) {
        case 0: l.sweeps = 0; break;        case 1: l.max_steps = -1; break;
        case 2: l.max_steps = 61; break;    case 3: l.sweeps = 0x7fffffff; break;
        case 4: l.strength = 0.0; break;    case 5: l.strength = 1.5; break;
        case 6: l.cooling_decay = -1; break; case 7: l.kick_kind = 3; break;
        default: l.struct_size = 80; break;
        }
        CHECK(hyq_dqe_local_new(2, NULL, NULL, &H, &l) == NULL, "local option case %d accepted", m);
    }
    /* init circuit / theta (Trap #48) */
    rop.gate = HYQ_RY; rop.a[0].param = 0; rop.a[0].scale = 1.0;
    pc.id = 1; pc.nqubits = 2; pc.nparams = 1; pc.nops = 1; pc.ops = &rop;
    hyq_dqe_lindblad_options_init(&o);
    CHECK(hyq_dqe_lindblad_circuit_new(2, &pc, NULL, &H, NULL, 0, &o, 0, &oc) == HYQ_E_ARG, "theta NULL with nparams 1");
    th[0] = NAN;
    CHECK(hyq_dqe_lindblad_circuit_new(2, &pc, th, &H, NULL, 0, &o, 0, &oc) == HYQ_E_NUMERIC, "NaN theta");
    th[0] = 0.3;
    rc = hyq_dqe_lindblad_circuit_new(2, &pc, th, &H, NULL, 0, &o, 0, &oc);
    CHECK(rc == HYQ_OK && hyq_owned_circuit_get(oc)->nparams == 0 && hyq_owned_circuit_get(oc)->ops[0].a[0].param == -1 &&
          hyq_owned_circuit_get(oc)->ops[0].a[0].shift == 0.3, "theta bound into constants");
    hyq_owned_circuit_destroy(oc); oc = NULL;
    pc.nqubits = 3;
    CHECK(hyq_dqe_lindblad_circuit_new(2, &pc, th, &H, NULL, 0, &o, 0, &oc) == HYQ_E_ARG, "init width mismatch");
    CHECK(hyq_dqe_lindblad_circuit_new(2, NULL, th, &H, NULL, 0, &o, 0, &oc) == HYQ_E_ARG, "theta without init");
    /* history / circuit on a foreign alg */
    {
        hyq_alg fake;
        size_t np;
        memset(&fake, 0, sizeof(fake)); fake.abi = HYQ_ABI;
        CHECK(hyq_dqe_history(&fake, &np, NULL, NULL, NULL, NULL) == HYQ_E_ARG && hyq_dqe_circuit(&fake, 0, &oc) == HYQ_E_ARG,
              "foreign alg rejected");
    }
    /* hyq_dqe_circuit range, -1 before any feed => final target */
    a = hyq_dqe_lindblad_new(2, NULL, NULL, &H, NULL, 0, &o);
    CHECK(a && hyq_dqe_circuit(a, 5, &oc) == HYQ_E_ARG && hyq_dqe_circuit(a, -2, &oc) == HYQ_E_ARG, "checkpoint range");
    CHECK(a && hyq_dqe_circuit(a, -1, &oc) == HYQ_OK && hyq_owned_circuit_get(oc)->nqubits == 6, "-1 before feed => final");
    hyq_owned_circuit_destroy(oc); oc = NULL;
    if (a) {
        hyq_report r;
        CHECK(a->report(a->self, &r) == HYQ_OK && r.nvalues == 0 && r.quantum_size == 4, "report before feed");
        a->destroy(a->self);
    }
    /* reply checks (Trap #20 / #31): wrong id, NaN, missing var when sampled, failed item */
    for (m = 1; m <= 4; ++m) {
        const int expect[5] = {0, HYQ_E_BACKEND, HYQ_E_NUMERIC, HYQ_E_NUMERIC, HYQ_E_BACKEND};
        hyq_backend *sh = hyq_ref_statevector_new(3);
        memset(&sp, 0, sizeof(sp)); sp.inner = sh; sp.n_sys = 2; sp.mode = m; spb = spy_backend(&sp);
        hyq_dqe_lindblad_options_init(&o);
        o.rounds = 1; o.shots_per_group = m == 3 ? 100 : 0;
        a = hyq_dqe_lindblad_new(2, NULL, NULL, &H, NULL, 0, &o);
        rc = a ? hyq_run(a, &spb, NULL, NULL) : -99;
        CHECK(rc == expect[m], "bad reply mode %d -> rc %d (want %d)", m, rc, expect[m]);
        if (a) {
            const hyq_request *rq = NULL;
            /* hyq_run screens id / status itself (modes 1, 4): feed the same reply to the algorithm directly */
            if (m == 1 || m == 4) CHECK(a->feed(a->self, &sp.fake) == expect[m], "direct feed mode %d", m);
            CHECK(a->next(a->self, &rq) == rc && rq == NULL, "sticky failure mode %d", m);
            a->destroy(a->self);
        }
        sh->destroy(sh->self);
    }
    /* eval_round */
    a = NULL;
    hyq_dqe_lindblad_options_init(&o);
    o.rounds = 2;
    rc = hyq_dqe_lindblad_circuit_new(2, NULL, NULL, &H, NULL, 0, &o, 2, &oc);
    CHECK(rc == HYQ_OK, "eval_round circuit");
    rc = hyq_dqe_eval_round(hyq_owned_circuit_get(oc), 2, &H, g_ref, 0, 1, 1, 1, 9, &rv);
    CHECK(rc == HYQ_OK && rv.total_qubits == 4 && rv.anc_jump_rate >= 0.0 && rv.anc_jump_rate <= 1.0 && rv.energy_var == 0.0 &&
          (rv.flags & HYQ_FLAG_EXACT) && rv.cost.circuits >= 1, "eval_round exact: rc %d", rc);
    CHECK(hyq_dqe_eval_round(hyq_owned_circuit_get(oc), 2, &H, g_ref, 0, 1, 2, 0, 9, &rv) == HYQ_E_ARG, "eval fold 2");
    CHECK(hyq_dqe_eval_round(hyq_owned_circuit_get(oc), 5, &H, g_ref, 0, 1, 1, 0, 9, &rv) == HYQ_E_ARG, "eval n_sys > N");
    Hbad = obs_of(BIGQ, 1);
    CHECK(hyq_dqe_eval_round(hyq_owned_circuit_get(oc), 2, &Hbad, g_ref, 0, 1, 1, 0, 9, &rv) == HYQ_E_ARG, "eval H mask");
    CHECK(hyq_dqe_eval_round(hyq_owned_circuit_get(oc), 2, &H, NULL, 0, 1, 1, 0, 9, &rv) == HYQ_E_ARG, "eval NULL backend");
    {
        hyq_backend *sh = hyq_ref_statevector_new(4);
        rc = hyq_dqe_eval_round(hyq_owned_circuit_get(oc), 2, &H, sh, 4000, 1, 1, 1, 9, &rv);
        CHECK(rc == HYQ_OK && rv.energy_var > 0.0 && !(rv.flags & HYQ_FLAG_EXACT), "eval_round sampled rc %d", rc);
        sh->destroy(sh->self);
    }
    hyq_owned_circuit_destroy(oc);
}

/* ================================================================== red-team items 5, 6, 7 */
static void t_redteam(void) {
    hyq_observable H = obs_of(G2_H, 4);
    hyq_dqe_lindblad_options o;
    hyq_dqe_local_options l;
    hyq_alg *a;
    size_t np = 0;
    int rc, s;
    /* 5: huge coupling coefficients (Rabi over-rotation): angles stay finite, energies finite, no NaN */
    {
        static const hyq_pauli BIGA[] = {{1, 0, 1e300}};
        hyq_observable A = obs_of(BIGA, 1);
        hyq_report r;
        hyq_dqe_lindblad_options_init(&o);
        o.rounds = 2;
        a = hyq_dqe_lindblad_new(2, NULL, NULL, &H, &A, 1, &o);
        rc = a ? hyq_run(a, g_ref, NULL, NULL) : -99;
        CHECK(rc == HYQ_OK && a->report(a->self, &r) == HYQ_OK && isfinite(r.values[0]), "item 5: huge coupling rc %d", rc);
        if (a) a->destroy(a->self);
    }
    /* 6: Mode B with B = 27 terms (6Q J1-J2) builds to N = 60, and the 16-qubit oracle's refusal propagates cleanly */
    {
        static const int e6[9][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 5}, {0, 2}, {1, 3}, {2, 4}, {3, 5}};
        static const double j6[9] = {0.5, 0.5, 0.5, 0.5, 0.5, 0.25, 0.25, 0.25, 0.25};
        hyq_pauli T[32];
        hyq_observable Hj = obs_of(T, heis(T, 6, e6, j6, 9, 1.0, 1.0, 1.0, 0.0));
        hyq_dqe_local_options_init(&l);
        a = hyq_dqe_local_new(6, NULL, NULL, &Hj, &l);
        CHECK(a != NULL && Hj.nterms == 27, "item 6: 6Q J1-J2 Mode B (B 27, S 54, N 60) constructs");
        rc = a ? hyq_run(a, g_ref, NULL, NULL) : -99;
        CHECK(rc == HYQ_E_UNSUPPORTED && hyq_dqe_history(a, &np, NULL, NULL, NULL, NULL) == HYQ_OK && np == 1,
              "item 6: oracle refusal at N 33 propagates (rc %d, np %zu)", rc, np);
        NOTE("item 6: 6Q J1-J2 Mode B: checkpoint widths 6, 33, 60; 16-qubit oracle stops with rc %d after %zu checkpoint(s)", rc, np);
        if (a) a->destroy(a->self);
        l.max_steps = 63;
        CHECK(hyq_dqe_local_new(6, NULL, NULL, &Hj, &l) == NULL, "item 6: n + S > 62 rejected");
    }
    /* 7: Mode B step-resolved energies on the frustrated triangle ripple inside a sweep */
    {
        static const int tri_e[3][2] = {{0, 1}, {1, 2}, {0, 2}};
        static const double tri_j[3] = {1, 1, 1};
        hyq_pauli tri[16];
        hyq_observable Ht = obs_of(tri, heis(tri, 3, tri_e, tri_j, 3, 0.5, 0.5, 0.4, 0.2));
        double Ep = 0.0;
        int ups = 0;
        char buf[400];
        size_t used = 0;
        hyq_dqe_local_options_init(&l);
        l.max_steps = 13;
        for (s = 0; s <= 13; ++s) {
            hyq_owned_circuit *oc = NULL;
            hyq_dqe_round_value rv;
            if (hyq_dqe_local_circuit_new(3, NULL, NULL, &Ht, &l, s, &oc) == HYQ_OK &&
                hyq_dqe_eval_round(hyq_owned_circuit_get(oc), 3, &Ht, g_ref, 0, 1, 1, 0, 1, &rv) == HYQ_OK) {
                if (s > 0 && rv.energy > Ep + 1e-12) ++ups;
                Ep = rv.energy;
                if (used < sizeof(buf) - 16) used += (size_t)snprintf(buf + used, sizeof(buf) - used, " %.3f", rv.energy);
            }
            hyq_owned_circuit_destroy(oc);
        }
        NOTE("item 7: triangle Mode B per-step E (B 12):%s; %d uphill steps", buf, ups);
    }
}

/* ================================================================== honesty: a large-n build never touches 2^n */
static void t_wide_build(void) {
    hyq_pauli T[120];
    hyq_observable H;
    hyq_dqe_lindblad_options o;
    hyq_dqe_local_options l;
    hyq_owned_circuit *oc = NULL;
    size_t k = 0;
    int q, rc;
    for (q = 0; q + 1 < 40; ++q) { T[k].x = 0; T[k].z = 3ULL << q; T[k++].coeff = 1.0; }
    for (q = 0; q < 40; ++q) { T[k].x = 1ULL << q; T[k].z = 0; T[k++].coeff = 0.5; }
    H = obs_of(T, k);
    hyq_dqe_lindblad_options_init(&o);
    o.rounds = 22; o.quad_order = 4;
    rc = hyq_dqe_lindblad_circuit_new(40, NULL, NULL, &H, NULL, 0, &o, 22, &oc);
    CHECK(rc == HYQ_OK && hyq_owned_circuit_get(oc)->nqubits == 62, "62-qubit Mode A build rc %d", rc);
    hyq_owned_circuit_destroy(oc); oc = NULL;
    hyq_dqe_local_options_init(&l);
    l.max_steps = 22;
    rc = hyq_dqe_local_circuit_new(40, NULL, NULL, &H, &l, 22, &oc);
    CHECK(rc == HYQ_OK && hyq_owned_circuit_get(oc)->nqubits == 62 && hyq_owned_circuit_get(oc)->nops == 66,
          "62-qubit Mode B build rc %d", rc);
    hyq_owned_circuit_destroy(oc);
}

/* ================================================================== r026a Polemos re-strike regressions */
static double z_after(int32_t kind, double alpha, int drift, int *rcp) {
    /* 1Q H = -(alpha / 2) Z, A = X, from |1>, R 1: <Z_0> after one round; every weight is alpha-free (MEDIUM-02) */
    const hyq_pauli h[] = {{0, 1, -0.5 * alpha}}, ax[] = {{1, 0, 1.0}}, z[] = {{0, 1, 1.0}};
    hyq_observable H = obs_of(h, 1), A = obs_of(ax, 1), Z = obs_of(z, 1);
    hyq_owned_circuit *one = xprep(1, 1), *oc = NULL;
    hyq_dqe_lindblad_options o;
    hyq_dqe_round_value v;
    double r = NAN;
    hyq_dqe_lindblad_options_init(&o);
    o.rounds = 1; o.filter_kind = kind; o.gap_est = alpha; o.coherent_drift = drift; o.tau = 0.5;
    *rcp = hyq_dqe_lindblad_circuit_new(1, hyq_owned_circuit_get(one), NULL, &H, &A, 1, &o, 1, &oc);
    if (*rcp == HYQ_OK) {
        *rcp = hyq_dqe_eval_round(hyq_owned_circuit_get(oc), 1, &Z, g_ref, 0, 1, 1, 0, 1, &v);
        if (*rcp == HYQ_OK) r = v.energy;
    }
    hyq_owned_circuit_destroy(oc); hyq_owned_circuit_destroy(one);
    return r;
}

static void t_polemos(void) {
    static const hyq_pauli Z0[] = {{0, 1, 1.0}};
    static const double alphas[] = {1e6, 1e12, 1e13, 1e14, 1e100, 1e156, 1e-6, 1e-100};
    hyq_observable H = obs_of(Z0, 1);
    hyq_dqe_lindblad_options o;
    hyq_dqe_round_value v;
    hyq_owned_circuit *oc = NULL;
    hyq_backend spb, bad;
    spy_t sp;
    hyq_alg *a;
    hyq_report rep;
    int rc, m, kind;
    size_t i;
    /* MEDIUM-01 (1): backend ABI (Trap #22) */
    hyq_dqe_lindblad_options_init(&o);
    o.rounds = 1;
    CHECK(hyq_dqe_lindblad_circuit_new(1, NULL, NULL, &H, NULL, 0, &o, 1, &oc) == HYQ_OK, "polemos circuit");
    memset(&sp, 0, sizeof(sp)); sp.inner = g_ref; sp.n_sys = 1; spb = spy_backend(&sp);
    bad = spb; bad.abi = HYQ_ABI - 1;
    rc = hyq_dqe_eval_round(hyq_owned_circuit_get(oc), 1, &H, &bad, 0, 1, 1, 0, 7, &v);
    CHECK(rc == HYQ_E_ARG && sp.nreq == 0, "MEDIUM-01 backend abi %d -> rc %d, %zu requests", HYQ_ABI - 1, rc, sp.nreq);
    bad.abi = HYQ_ABI + 1;
    rc = hyq_dqe_eval_round(hyq_owned_circuit_get(oc), 1, &H, &bad, 0, 1, 1, 0, 7, &v);
    CHECK(rc == HYQ_E_ARG && sp.nreq == 0, "MEDIUM-01 backend abi %d -> rc %d", HYQ_ABI + 1, rc);
    /* MEDIUM-01 (2): a caller-built cooled circuit is validated before any request (Trap #48 / #19) */
    {
        hyq_op op[2];
        hyq_circuit c;
        int t;
        for (t = 0; t < 8; ++t) {
            const int want[8] = {HYQ_OK, HYQ_E_NUMERIC, HYQ_E_NUMERIC, HYQ_E_ARG, HYQ_E_ARG, HYQ_E_ARG, HYQ_E_ARG, HYQ_E_ARG};
            const size_t before = sp.nreq;
            memset(op, 0, sizeof(op));
            for (m = 0; m < 2; ++m) { op[m].a[0].param = op[m].a[1].param = op[m].a[2].param = -1; op[m].q[1] = -1; }
            op[0].gate = HYQ_RY; op[0].q[0] = 0; op[0].a[0].shift = 0.3;
            op[1].gate = HYQ_CX; op[1].q[0] = 0; op[1].q[1] = 2;
            c.id = 77; c.nqubits = 3; c.nparams = 0; c.nops = 2; c.ops = op;
            if (t == 1) op[0].a[0].shift = NAN;
            if (t == 2) op[0].a[0].shift = -INFINITY;
            if (t == 3) op[0].q[0] = 99;
            if (t == 4) { op[0].a[0].param = 0; op[0].a[0].scale = 1.0; }
            if (t == 5) { op[0].gate = HYQ_PAULI_ROT; op[0].x = 1ULL << 5; }
            if (t == 6) op[1].q[1] = 0;
            if (t == 7) op[0].gate = 99;
            rc = hyq_dqe_eval_round(&c, 1, &H, &spb, 0, 1, 1, 0, 7, &v);
            CHECK(rc == want[t] && sp.nreq == before + (t == 0), "MEDIUM-01 cooled-circuit case %d -> rc %d (want %d), %zu requests",
                  t, rc, want[t], sp.nreq - before);
        }
    }
    /* MEDIUM-01 (3): cost.seconds NaN / negative -> HYQ_E_BACKEND, from eval_round and from a direct feed */
    for (m = 5; m <= 6; ++m) {
        memset(&sp, 0, sizeof(sp)); sp.inner = g_ref; sp.n_sys = 1; sp.mode = m; spb = spy_backend(&sp);
        rc = hyq_dqe_eval_round(hyq_owned_circuit_get(oc), 1, &H, &spb, 0, 1, 1, 0, 7, &v);
        CHECK(rc == HYQ_E_BACKEND, "MEDIUM-01 eval_round cost.seconds mode %d -> rc %d", m, rc);
        a = hyq_dqe_lindblad_new(1, NULL, NULL, &H, NULL, 0, &o);
        rc = a ? hyq_run(a, &spb, NULL, NULL) : -99;
        CHECK(rc == HYQ_E_BACKEND, "MEDIUM-01 hyq_run cost.seconds mode %d -> rc %d", m, rc);
        if (a) {
            const hyq_request *rq = NULL;
            CHECK(a->feed(a->self, &sp.fake) == HYQ_E_BACKEND && a->next(a->self, &rq) == HYQ_E_BACKEND && rq == NULL,
                  "MEDIUM-01 direct feed cost.seconds mode %d is a sticky HYQ_E_BACKEND", m);
            a->destroy(a->self);
        }
    }
    hyq_owned_circuit_destroy(oc); oc = NULL;
    /* MEDIUM-02: energy-unit rescaling H -> alpha H leaves the cooled state unchanged (coherent_drift 0 and 1) */
    for (kind = HYQ_DQE_FILTER_ERF; kind <= HYQ_DQE_FILTER_GAUSSIAN; ++kind) {
        int r0, d;
        for (d = 0; d <= 1; ++d) {
            const double z1 = z_after(kind, 1.0, d, &r0);
            double worst = 0.0;
            int allok = r0 == HYQ_OK && z1 > -0.95;
            for (i = 0; i < sizeof(alphas) / sizeof(alphas[0]); ++i) {
                int ra;
                const double za = z_after(kind, alphas[i], d, &ra);
                /* drift 1 with tau fixed needs ceil(tau / ds) ~ alpha drift Trotter steps: past 2^31 that is a loud
                   HYQ_E_MEMORY, never a silent result */
                if (d && alphas[i] > 1e9) { if (ra != HYQ_E_MEMORY) { allok = 0; NOTE("alpha %.0e kind %d drift 1: rc %d", alphas[i], kind, ra); } }
                else if (ra != HYQ_OK || !isfinite(za)) { allok = 0; NOTE("alpha %.0e kind %d drift %d: rc %d", alphas[i], kind, d, ra); }
                else worst = fmax(worst, fabs(za - z1));
            }
            /* drift 0: every phase is alpha-free, so only rounding differs. drift 1 adds exp(-i alpha H tau) with tau
               fixed (alpha-dependent by definition): checked where it fits, at a looser 1e-10 */
            CHECK(allok && worst <= (d ? 1e-10 : 1e-13), "MEDIUM-02 %s drift %d scale invariance: <Z>(1) %.15f, worst |diff| %.2e over alpha 1e-100..1e156",
                  kind == HYQ_DQE_FILTER_ERF ? "ERF" : "GAUSSIAN", d, z1, worst);
            NOTE("MEDIUM-02 %s drift %d: <Z> %.12f at alpha 1, max |diff| %.1e over alpha in %s",
                 kind == HYQ_DQE_FILTER_ERF ? "ERF" : "GAUSSIAN", d, z1, worst,
                 d ? "{1e-100, 1e-6, 1e6} (alpha >= 1e12: HYQ_E_MEMORY, > 2^31 drift steps)" : "{1e-100 .. 1e156}");
        }
    }
    /* MEDIUM-02: the drift-length guard only applies when drift gates are emitted */
    {
        static const hyq_pauli X0[] = {{1, 0, 1.0}};
        hyq_observable A = obs_of(X0, 1);
        hyq_dqe_lindblad_options_init(&o);
        o.rounds = 1; o.quad_order = 4; o.quad_s_max = 1e-10; o.tau = 1.0; o.coherent_drift = 0;
        rc = hyq_dqe_lindblad_circuit_new(1, NULL, NULL, &H, &A, 1, &o, 1, &oc);
        CHECK(rc == HYQ_OK && oc && hyq_owned_circuit_get(oc)->nops < 200, "MEDIUM-02 drift 0, tau / ds = 4e10: rc %d", rc);
        hyq_owned_circuit_destroy(oc); oc = NULL;
        o.coherent_drift = 1;
        rc = hyq_dqe_lindblad_circuit_new(1, NULL, NULL, &H, &A, 1, &o, 1, &oc);
        CHECK(rc == HYQ_E_MEMORY && !oc, "MEDIUM-02 drift 1, tau / ds = 4e10 still guarded: rc %d", rc);
        hyq_owned_circuit_destroy(oc); oc = NULL;
    }
    /* NIT-01: BATCH_ALL converged follows the plateau run that ends at the reported checkpoint */
    {
        static const double broken[5] = {1.0, -1.0, -1.0005, -1.0004, 0.5}, held[5] = {1.0, -0.2, -1.0, -1.0005, -1.0004};
        int sc;
        for (sc = 0; sc < 2; ++sc) {
            const double *scr = sc ? held : broken;
            size_t np = 0;
            const int32_t *anc = NULL;
            const double *E = NULL, *V = NULL, *J = NULL;
            memset(&sp, 0, sizeof(sp)); sp.inner = g_ref; sp.n_sys = 1; sp.mode = 7; sp.script = scr; spb = spy_backend(&sp);
            hyq_dqe_lindblad_options_init(&o);
            o.rounds = 4; o.eval_schedule = HYQ_DQE_EVAL_BATCH_ALL; o.energy_tol = 0.01; o.stall_rounds = 2;
            a = hyq_dqe_lindblad_new(1, NULL, NULL, &H, NULL, 0, &o);
            rc = a ? hyq_run(a, &spb, NULL, NULL) : -99;
            if (rc == HYQ_OK && hyq_dqe_history(a, &np, &anc, &E, &V, &J) == HYQ_OK && np == 5 &&
                a->report(a->self, &rep) == HYQ_OK) {
                int same = 1;
                for (i = 0; i < 5; ++i) same &= E[i] == scr[i];
                CHECK(same && rep.converged == sc && rep.values[0] == scr[4],
                      "NIT-01 BATCH_ALL %s: converged %d (want %d), E_final %.4f", sc ? "tail plateau" : "plateau then uphill",
                      rep.converged, sc, rep.values[0]);
            } else {
                CHECK(0, "NIT-01 BATCH_ALL run rc %d np %zu", rc, np);
            }
            if (a) a->destroy(a->self);
        }
    }
    /* NIT-02: a bound or constant -0.0 angle becomes +0.0 in the built ops */
    {
        hyq_op op[2];
        hyq_circuit c;
        const double th[1] = {-0.0};
        const hyq_circuit *g;
        memset(op, 0, sizeof(op));
        op[0].gate = HYQ_RY; op[0].q[0] = 0; op[0].q[1] = -1; op[0].a[0].param = 0; op[0].a[0].scale = 1.0;
        op[0].a[0].shift = -0.0; op[0].a[1].param = op[0].a[2].param = -1;
        op[1].gate = HYQ_RZ; op[1].q[0] = 0; op[1].q[1] = -1; op[1].a[0].param = -1; op[1].a[0].shift = -0.0;
        op[1].a[1].param = op[1].a[2].param = -1;
        c.id = 5; c.nqubits = 1; c.nparams = 1; c.nops = 2; c.ops = op;
        hyq_dqe_lindblad_options_init(&o);
        rc = hyq_dqe_lindblad_circuit_new(1, &c, th, &H, NULL, 0, &o, 0, &oc);
        g = oc ? hyq_owned_circuit_get(oc) : NULL;
        CHECK(rc == HYQ_OK && g && g->nops == 2 && !signbit(g->ops[0].a[0].shift) && !signbit(g->ops[1].a[0].shift) &&
              g->ops[0].a[0].param < 0, "NIT-02 -0.0 canonicalized: rc %d nops %zu", rc, g ? g->nops : (size_t)0);
        hyq_owned_circuit_destroy(oc);
    }
}

int main(void) {
    g_ref = hyq_ref_statevector_new(2026);
    t_layout();
    t_anchors();
    t_modeb_kraus();
    t_g1_scaling();
    t_g2();
    t_g3();
    t_g3_modeb();
    t_g4();
    t_args();
    t_redteam();
    t_wide_build();
    t_polemos();
    g_ref->destroy(g_ref->self);
    printf("test_dqe: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
