/* c_molecule_vqe_skqd.c - H2 molecule ground state (STO-3G, R = 0.7414 Angstrom, Jordan-Wigner, 4 qubits) with hyq.

   Qubits are interleaved spin orbitals (0 up, 0 down, 1 up, 1 down); Hartree-Fock occupies orbitals 0 and 1 (|0011>).
   1. VQE: HF preparation + one particle-conserving double-excitation Pauli rotation exp(-i t/2 X0 X1 X2 Y3), optimized by
      hyq_cmaes_new from the Hartree-Fock angle t = 0 (exact <H> arm and 2000-shot QPU-equivalent arm), against untrained
      controls at the same evaluations and the same shots: the HF angle itself, and 7 uniformly random angles.
   2. SKQD: Krylov sampling from |0011> under the symmetries N = 2 (mask 0xF) and S_z = 0 (one up electron, mask 0x5),
      against the reference determinant plus equally many random symmetry-matched bitstrings.
   The reference energy is exact diagonalization of the same 16 x 16 Hamiltonian in this file (Jacobi), never an input
   to either algorithm. Exit code 0 only if VQE (exact arm, and the shot-trained angle re-evaluated exactly) is within
   1.6 mHa (chemical accuracy) of exact and below every untrained control, SKQD is within 1.0 mHa and no worse than its
   control. Public headers only (core.h, alg.h, opt.h via alg.h). C99. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hyq/alg.h"
#include "hyq/core.h"

#define NQ 4
#define DIM 16
#define Y(q) (1u << (q))
#define M_PI_CONST 3.14159265358979323846  /* M_PI is not C99 */

static const hyq_pauli H2[] = { /* {x, z, coeff}: X on q => x bit, Z => z bit, Y => both */
    {0, 0, -0.09886396933545816},
    {0, 1, 0.17119774903432955}, {0, 2, 0.17119774903432958}, {0, 4, -0.22278593040418496}, {0, 8, -0.22278593040418496},
    {0, 3, 0.16862219158920938}, {0, 5, 0.12054482205301811}, {0, 9, 0.16586702410589216},
    {0, 6, 0.16586702410589216}, {0, 10, 0.12054482205301811}, {0, 12, 0.17434844185575676},
    {0xF, Y(2) | Y(3), -0.04532220205287401}, /* X0 X1 Y2 Y3 */
    {0xF, Y(1) | Y(2), 0.04532220205287401},  /* X0 Y1 Y2 X3 */
    {0xF, Y(0) | Y(3), 0.04532220205287401},  /* Y0 X1 X2 Y3 */
    {0xF, Y(0) | Y(1), -0.04532220205287401}  /* Y0 Y1 X2 X3 */
};
#define NTERMS (sizeof(H2) / sizeof(H2[0]))

static int popc(unsigned v) { int c = 0; while (v) { c += (int)(v & 1u); v >>= 1; } return c; }

static void hamiltonian(double H[DIM][DIM]) { /* P = i^{#Y} X^x Z^z; every term has an even number of Y: real */
    size_t k;
    unsigned s;
    memset(H, 0, sizeof(double) * DIM * DIM);
    for (k = 0; k < NTERMS; ++k) {
        unsigned x = (unsigned)H2[k].x, z = (unsigned)H2[k].z;
        int ny = popc(x & z);
        double ph = (ny % 4 == 0) ? 1.0 : -1.0;
        for (s = 0; s < DIM; ++s) H[s ^ x][s] += H2[k].coeff * ph * ((popc(s & z) & 1) ? -1.0 : 1.0);
    }
}

static double lowest(double *S, int n) { /* cyclic Jacobi on a real symmetric n x n (row-major, destroyed) */
    int sweep, p, q, k;
    double lo;
    for (sweep = 0; sweep < 100; ++sweep) {
        double off = 0.0;
        for (p = 0; p < n; ++p) for (q = p + 1; q < n; ++q) off += S[p * n + q] * S[p * n + q];
        if (off < 1e-28) break;
        for (p = 0; p < n; ++p)
            for (q = p + 1; q < n; ++q) {
                double apq = S[p * n + q], th, t, c, s;
                if (fabs(apq) < 1e-300) continue;
                th = (S[q * n + q] - S[p * n + p]) / (2.0 * apq);
                t = (th >= 0 ? 1.0 : -1.0) / (fabs(th) + sqrt(th * th + 1.0));
                c = 1.0 / sqrt(t * t + 1.0); s = t * c;
                for (k = 0; k < n; ++k) {
                    double akp = S[k * n + p], akq = S[k * n + q];
                    S[k * n + p] = c * akp - s * akq; S[k * n + q] = s * akp + c * akq;
                }
                for (k = 0; k < n; ++k) {
                    double apk = S[p * n + k], aqk = S[q * n + k];
                    S[p * n + k] = c * apk - s * aqk; S[q * n + k] = s * apk + c * aqk;
                }
            }
    }
    lo = S[0];
    for (p = 1; p < n; ++p) if (S[p * n + p] < lo) lo = S[p * n + p];
    return lo;
}

static double subspace(double H[DIM][DIM], const unsigned *basis, int m) {
    double S[DIM * DIM];
    int i, j;
    for (i = 0; i < m; ++i) for (j = 0; j < m; ++j) S[i * m + j] = H[basis[i]][basis[j]];
    return lowest(S, m);
}

static hyq_op gate1(int32_t g, int32_t q) {
    hyq_op o;
    memset(&o, 0, sizeof(o));
    o.gate = g; o.q[0] = q; o.q[1] = -1;
    o.a[0].param = o.a[1].param = o.a[2].param = -1;
    return o;
}

typedef struct { double e, theta; uint64_t circuits, shots, evals; uint32_t flags; int ok; } vqe_out;

static vqe_out vqe(const hyq_circuit *ans, const hyq_observable *H, double x0, double sigma0, double tol, uint64_t shots) {
    vqe_out r = {0.0, 0.0, 0, 0, 0, 0, 0};
    hyq_cmaes_options co;
    hyq_vqe_options vo;
    hyq_opt *opt;
    hyq_alg *alg = NULL;
    hyq_backend *be = hyq_ref_statevector_new(3);
    hyq_cost cost;
    hyq_report rep;
    hyq_cmaes_options_init(&co);
    co.max_evals = 120; co.sigma0 = sigma0; co.tol = tol; co.seed = 1;
    opt = hyq_cmaes_new(1, &x0, &co);
    hyq_vqe_options_init(&vo);
    vo.shots_per_group = shots; vo.group_commuting = 1; vo.seed = 7;
    if (opt) alg = hyq_vqe_new(ans, H, opt, &vo);
    if (!opt || !alg || !be) { fprintf(stderr, "VQE constructor returned NULL\n"); goto done; }
    memset(&cost, 0, sizeof(cost));
    if (hyq_run(alg, be, NULL, &cost) != HYQ_OK || alg->report(alg->self, &rep) != HYQ_OK || rep.nvalues != 2) {
        fprintf(stderr, "VQE failed: %s\n", alg->error(alg->self));
        goto done;
    }
    r.e = rep.values[0]; r.theta = rep.values[1]; r.circuits = cost.circuits; r.shots = cost.shots; r.flags = rep.flags; r.ok = 1;
done:
    if (alg) alg->destroy(alg->self);
    if (opt) opt->destroy(opt->self);
    if (be) be->destroy(be->self);
    return r;
}

static const char *qpu(uint32_t f) { return f & (HYQ_FLAG_EXACT | HYQ_FLAG_SYNTHETIC_SHOTS) ? "no" : "yes"; }

static double exact_e(double H[DIM][DIM], double t) {
    /* exp(-i t/2 X0X1X2Y3)|0011> = cos(t/2)|0011> + sin(t/2)|1100> */
    double c = cos(0.5 * t), s = sin(0.5 * t);
    return c * c * H[0x3][0x3] + s * s * H[0xC][0xC] + 2.0 * c * s * H[0xC][0x3];
}

static uint64_t lcg(uint64_t *state) {
    *state = *state * 6364136223846793005ULL + 1442695040888963407ULL;
    return *state >> 33;
}

static void sort(double *v, int n) {
    int i, j;
    for (i = 1; i < n; ++i) { double x = v[i]; j = i - 1; while (j >= 0 && v[j] > x) { v[j + 1] = v[j]; --j; } v[j + 1] = x; }
}

#define NDRAW 7

int main(void) {
    static double H[DIM][DIM], Hc[DIM * DIM];
    hyq_observable obs;
    hyq_op ops[3], ref_ops[2];
    hyq_circuit ans, ref;
    hyq_symmetry_rule sym[2];
    hyq_skqd_options so;
    hyq_alg *sk = NULL;
    hyq_backend *be = NULL;
    hyq_cost cost;
    hyq_report rep;
    vqe_out ex, sh, hf0, hf2, rnd;
    unsigned sector[DIM], basis[DIM], ref_state = 0x3;
    int i, j, d, ns = 0, dim = 0, trial, pass, sk_ok;
    double E0, Ehf, e_ex_exact, e_sh_exact, e_sk = 0.0, ctl_med[21], r0[NDRAW], r2[NDRAW], r2rep[NDRAW], ctl_best;
    uint64_t seed = 12345, sk_circ = 0, sk_shots = 0, rc0 = 0, rc2 = 0, rs2 = 0;
    uint32_t sk_flags = 0;

    hamiltonian(H);
    for (i = 0; i < DIM; ++i) for (j = 0; j < DIM; ++j) Hc[i * DIM + j] = H[i][j];
    E0 = lowest(Hc, DIM);
    Ehf = H[ref_state][ref_state];
    obs.nterms = NTERMS; obs.terms = H2;

    ops[0] = gate1(HYQ_X, 0); ops[1] = gate1(HYQ_X, 1);
    ops[2] = gate1(HYQ_PAULI_ROT, 0); ops[2].x = 0xF; ops[2].z = Y(3);
    ops[2].a[0].param = 0; ops[2].a[0].scale = 1.0;
    ans.id = 0x4832564551ull; ans.nqubits = NQ; ans.nparams = 1; ans.nops = 3; ans.ops = ops;

    /* trained arms start at the HF angle; every control spends the same evaluations at the same shots per group */
    ex = vqe(&ans, &obs, 0.0, 0.3, 1e-10, 0);
    sh = vqe(&ans, &obs, 0.0, 0.3, 0.0, 2000);
    hf0 = vqe(&ans, &obs, 0.0, 1e-12, 0.0, 0);     /* untrained at the same start (HF), exact */
    hf2 = vqe(&ans, &obs, 0.0, 1e-12, 0.0, 2000);  /* untrained at the same start (HF), 2000 shots/group */
    if (!ex.ok || !sh.ok || !hf0.ok || !hf2.ok) return 1;
    for (d = 0; d < NDRAW; ++d) {                  /* untrained uniformly random angles in [-pi, pi) */
        double t = -M_PI_CONST + 2.0 * M_PI_CONST * (double)(lcg(&seed) % 1000000u) / 1e6;
        rnd = vqe(&ans, &obs, t, 1e-12, 0.0, 0);
        if (!rnd.ok) return 1;
        r0[d] = exact_e(H, rnd.theta); rc0 = rnd.circuits;
        rnd = vqe(&ans, &obs, t, 1e-12, 0.0, 2000);
        if (!rnd.ok) return 1;
        r2[d] = exact_e(H, rnd.theta); r2rep[d] = rnd.e; rc2 = rnd.circuits; rs2 = rnd.shots;
    }
    sort(r0, NDRAW); sort(r2, NDRAW); sort(r2rep, NDRAW);
    e_ex_exact = exact_e(H, ex.theta);
    e_sh_exact = exact_e(H, sh.theta);
    ctl_best = exact_e(H, hf0.theta);
    if (exact_e(H, hf2.theta) < ctl_best) ctl_best = exact_e(H, hf2.theta);
    if (r0[0] < ctl_best) ctl_best = r0[0];
    if (r2[0] < ctl_best) ctl_best = r2[0];

    ref_ops[0] = gate1(HYQ_X, 0); ref_ops[1] = gate1(HYQ_X, 1);
    ref.id = 0x48325245464ull; ref.nqubits = NQ; ref.nparams = 0; ref.nops = 2; ref.ops = ref_ops;
    sym[0].mask = 0xF; sym[0].popcount = 2; sym[0].reserved = 0;
    sym[1].mask = 0x5; sym[1].popcount = 1; sym[1].reserved = 0;
    hyq_skqd_options_init(&so);
    so.krylov_dim = 4; so.shots_per_step = 1000; so.nsymmetries = 2; so.symmetries = sym; so.seed = 11;
    sk = hyq_skqd_new(&obs, &ref, &so);
    be = hyq_ref_statevector_new(5);
    memset(&cost, 0, sizeof(cost));
    sk_ok = sk && be && hyq_run(sk, be, NULL, &cost) == HYQ_OK && sk->report(sk->self, &rep) == HYQ_OK && rep.nvalues == 2;
    if (sk_ok) {
        e_sk = rep.values[0]; dim = (int)rep.values[1];
        sk_circ = cost.circuits; sk_shots = cost.shots; sk_flags = rep.flags;
    } else {
        fprintf(stderr, "SKQD failed: %s\n", sk ? sk->error(sk->self) : "NULL");
    }
    if (sk) sk->destroy(sk->self);
    if (be) be->destroy(be->self);
    if (!sk_ok) return 1;

    for (i = 0; i < DIM; ++i)
        if (popc((unsigned)i) == 2 && popc((unsigned)i & 0x5u) == 1 && (unsigned)i != ref_state) sector[ns++] = (unsigned)i;
    for (trial = 0; trial < 21; ++trial) { /* reference determinant + (dim - 1) random symmetry-matched states */
        int m = 1;
        basis[0] = ref_state;
        for (i = ns - 1; i > 0; --i) {
            unsigned t;
            j = (int)(lcg(&seed) % (uint64_t)(i + 1));
            t = sector[i]; sector[i] = sector[j]; sector[j] = t;
        }
        for (i = 0; i < dim - 1 && i < ns; ++i) basis[m++] = sector[i];
        ctl_med[trial] = subspace(H, basis, m) - E0;
    }
    sort(ctl_med, 21);

    printf("H2 / STO-3G / R = 0.7414 A / JW 4 qubits: exact E0 = %.8f Ha (Jacobi), Hartree-Fock %.8f Ha\n", E0, Ehf);
    printf("| method | energy reported (Ha) | exact <H> at final angle | error (mHa) | circuits | shots | flags | qpu_eq |\n");
    printf("| VQE CMA-ES from HF, exact <H> | %.8f | %.8f | %.4f | %lu | %lu | 0x%x | %s |\n", ex.e, e_ex_exact,
           1e3 * (e_ex_exact - E0), (unsigned long)ex.circuits, (unsigned long)ex.shots, ex.flags, qpu(ex.flags));
    printf("| VQE CMA-ES from HF, 2000 shots/group | %.8f | %.8f | %.4f | %lu | %lu | 0x%x | %s |\n", sh.e, e_sh_exact,
           1e3 * (e_sh_exact - E0), (unsigned long)sh.circuits, (unsigned long)sh.shots, sh.flags, qpu(sh.flags));
    printf("| untrained at HF, exact | %.8f | %.8f | %.4f | %lu | %lu | 0x%x | %s |\n", hf0.e, exact_e(H, hf0.theta),
           1e3 * (exact_e(H, hf0.theta) - E0), (unsigned long)hf0.circuits, (unsigned long)hf0.shots, hf0.flags,
           qpu(hf0.flags));
    printf("| untrained at HF, 2000 shots/group | %.8f | %.8f | %.4f | %lu | %lu | 0x%x | %s |\n", hf2.e,
           exact_e(H, hf2.theta), 1e3 * (exact_e(H, hf2.theta) - E0), (unsigned long)hf2.circuits,
           (unsigned long)hf2.shots, hf2.flags, qpu(hf2.flags));
    printf("| untrained random angle x%d, exact (median / best) | - | %.8f / %.8f | %.4f | %lu each | 0 | - | no |\n", NDRAW,
           r0[NDRAW / 2], r0[0], 1e3 * (r0[NDRAW / 2] - E0), (unsigned long)rc0);
    printf("| untrained random angle x%d, 2000 shots/group (median) | %.8f | %.8f / %.8f | %.4f | %lu each | %lu each | - | yes |\n",
           NDRAW, r2rep[NDRAW / 2], r2[NDRAW / 2], r2[0], 1e3 * (r2[NDRAW / 2] - E0), (unsigned long)rc2, (unsigned long)rs2);
    printf("| SKQD K=4, 1000 shots/step (dim %d) | %.8f | - | %.4f | %lu | %lu | 0x%x | %s |\n", dim, e_sk,
           1e3 * (e_sk - E0), (unsigned long)sk_circ, (unsigned long)sk_shots, sk_flags, qpu(sk_flags));
    printf("| random symmetry-matched %d-state control (median of 21) | %.8f | - | %.4f | 0 | 0 | - | - |\n", dim,
           E0 + ctl_med[10], 1e3 * ctl_med[10]);
    printf("| Hartree-Fock determinant | %.8f | - | %.4f | 0 | 0 | - | - |\n", Ehf, 1e3 * (Ehf - E0));
    pass = e_ex_exact - E0 <= 1.6e-3 && ex.e - E0 >= -1e-9 && e_sh_exact - E0 <= 1.6e-3 && e_ex_exact < ctl_best &&
           e_sh_exact < ctl_best && e_sk - E0 <= 1.0e-3 && e_sk - E0 <= ctl_med[10] && fabs(E0 + 1.13728) < 1e-3;
    printf("%s\n", pass ? "PASS c_molecule_vqe_skqd" : "FAIL c_molecule_vqe_skqd");
    return pass ? 0 : 1;
}
