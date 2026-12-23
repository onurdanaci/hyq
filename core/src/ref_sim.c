/* core/src/ref_sim.c - plain-loop C99 reference statevector simulator & referee. */
#include "hyq/core.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define HYQ_REF_MAX_QUBITS 16
#define HYQ_REF_MAX_SHOTS  (1ULL << 30)

typedef struct {
    hyq_backend base;
    uint64_t    seed;
    char        err[256];
    hyq_reply   reply;
    hyq_result *results;
    size_t      results_cap;
    double     *num_buf;
    size_t      num_cap;
    uint64_t   *u64_buf;
    size_t      u64_cap;
    double     *scratch;     /* 9 * 2^n doubles allocated on heap (safe on 512KB macOS pthreads) */
    size_t      scratch_dim;
} ref_sim_t;

static uint64_t splitmix64(uint64_t x) {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

static double keyed_uniform(uint64_t seed, uint64_t req_id, size_t item_idx, uint64_t draw_idx) {
    uint64_t h = splitmix64(splitmix64(seed) ^ req_id);
    h = splitmix64(h ^ ((uint64_t)item_idx * 0x94d049bb133111ebULL));
    h = splitmix64(h ^ draw_idx);
    return (double)(h >> 11) * 0x1.0p-53;
}

static uint64_t qubit_mask(int32_t nqubits) {
    if (nqubits <= 0) return 0ULL;
    if (nqubits >= 64) return ~0ULL;
    return (1ULL << nqubits) - 1ULL;
}

static int ensure_doubles(ref_sim_t *s, size_t need) {
    size_t cap;
    double *p;
    if (need <= s->num_cap) return HYQ_OK;
    if (need > SIZE_MAX / sizeof(double)) {
        snprintf(s->err, sizeof(s->err), "ref_sim double buffer size overflow");
        return HYQ_E_MEMORY;
    }
    cap = s->num_cap ? s->num_cap : 256;
    while (cap < need) {
        if (cap > SIZE_MAX / 2) { cap = need; break; }
        cap *= 2;
    }
    if (cap > SIZE_MAX / sizeof(double)) cap = need;
    p = (double *)realloc(s->num_buf, cap * sizeof(double));
    if (!p) {
        snprintf(s->err, sizeof(s->err), "out of memory growing ref_sim double buffer");
        return HYQ_E_MEMORY;
    }
    s->num_buf = p;
    s->num_cap = cap;
    return HYQ_OK;
}

static int ensure_u64(ref_sim_t *s, size_t need) {
    size_t cap;
    uint64_t *p;
    if (need <= s->u64_cap) return HYQ_OK;
    if (need > SIZE_MAX / sizeof(uint64_t)) {
        snprintf(s->err, sizeof(s->err), "ref_sim u64 buffer size overflow");
        return HYQ_E_MEMORY;
    }
    cap = s->u64_cap ? s->u64_cap : 256;
    while (cap < need) {
        if (cap > SIZE_MAX / 2) { cap = need; break; }
        cap *= 2;
    }
    if (cap > SIZE_MAX / sizeof(uint64_t)) cap = need;
    p = (uint64_t *)realloc(s->u64_buf, cap * sizeof(uint64_t));
    if (!p) {
        snprintf(s->err, sizeof(s->err), "out of memory growing ref_sim u64 buffer");
        return HYQ_E_MEMORY;
    }
    s->u64_buf = p;
    s->u64_cap = cap;
    return HYQ_OK;
}

static double eval_angle(const hyq_angle *a, const double *theta, int32_t nparams, int *ok) {
    if (a->param < 0) return a->shift;
    if (theta == NULL || a->param >= nparams) {
        *ok = 0;
        return 0.0;
    }
    return a->scale * theta[a->param] + a->shift;
}

static void apply_1q(double *re, double *im, int32_t n, int32_t q,
                     double u00r, double u00i, double u01r, double u01i,
                     double u10r, double u10i, double u11r, double u11i) {
    size_t dim = (size_t)1 << n;
    size_t bit = (size_t)1 << q;
    size_t i;
    for (i = 0; i < dim; ++i) {
        if ((i & bit) == 0) {
            size_t j = i | bit;
            double a_r = re[i], a_i = im[i];
            double b_r = re[j], b_i = im[j];
            re[i] = (u00r * a_r - u00i * a_i) + (u01r * b_r - u01i * b_i);
            im[i] = (u00r * a_i + u00i * a_r) + (u01r * b_i + u01i * b_r);
            re[j] = (u10r * a_r - u10i * a_i) + (u11r * b_r - u11i * b_i);
            im[j] = (u10r * a_i + u10i * a_r) + (u11r * b_i + u11i * b_r);
        }
    }
}

/* Computes out = P * in and returns Re(<in | P | in>) for Hermitian Pauli string (x, z).
   Callers MUST validate ((x | z) & ~qubit_mask(n)) == 0 before calling. */
static double apply_pauli(int32_t n, uint64_t x, uint64_t z,
                          const double *in_re, const double *in_im,
                          double *out_re, double *out_im) {
    size_t dim = (size_t)1 << n;
    size_t idx;
    double exp_re = 0.0;

    for (idx = 0; idx < dim; ++idx) {
        size_t src = idx ^ (size_t)x;
        /* Evaluate P |src> = phase * |idx> */
        double ph_r = 1.0, ph_i = 0.0;
        uint64_t y_bits = x & z;
        uint64_t z_only = (~x) & z;
        int32_t q;

        for (q = 0; q < n; ++q) {
            uint64_t b = 1ULL << q;
            int src_bit = (int)((src >> q) & 1U);
            if (z_only & b) {
                if (src_bit) { ph_r = -ph_r; ph_i = -ph_i; }
            } else if (y_bits & b) {
                /* Y|0> = +i|1>, Y|1> = -i|0> */
                double nr = src_bit ? ph_i : -ph_i;
                double ni = src_bit ? -ph_r : ph_r;
                ph_r = nr;
                ph_i = ni;
            }
        }
        {
            double sr = in_re[src], si = in_im[src];
            double or_val = ph_r * sr - ph_i * si;
            double oi_val = ph_r * si + ph_i * sr;
            if (out_re && out_im) {
                out_re[idx] = or_val;
                out_im[idx] = oi_val;
            }
            exp_re += in_re[idx] * or_val + in_im[idx] * oi_val;
        }
    }
    return exp_re;
}

static int evolve_circuit(ref_sim_t *sim, const hyq_circuit *c, const double *theta,
                          int32_t nqubits, double *re, double *im,
                          double *tmp_re, double *tmp_im, uint64_t *two_q_count) {
    size_t k, dim = (size_t)1 << nqubits;
    uint64_t vmask = qubit_mask(nqubits);
    const double inv_sqrt2 = 0.70710678118654752440;
    if (c == NULL) return HYQ_OK;
    if (c->nqubits < 0 || c->nqubits > nqubits || (c->nops > 0 && c->ops == NULL)) {
        snprintf(sim->err, sizeof(sim->err), "invalid circuit dimensions");
        return HYQ_E_ARG;
    }

    for (k = 0; k < c->nops; ++k) {
        const hyq_op *op = &c->ops[k];
        int ok = 1;
        int32_t q0 = op->q[0], q1 = op->q[1];

        if (op->gate != HYQ_PAULI_ROT && (q0 < 0 || q0 >= nqubits)) {
            snprintf(sim->err, sizeof(sim->err), "qubit q[0]=%d out of range", (int)q0);
            return HYQ_E_ARG;
        }
        switch (op->gate) {
            case HYQ_H:
                apply_1q(re, im, nqubits, q0, inv_sqrt2, 0, inv_sqrt2, 0, inv_sqrt2, 0, -inv_sqrt2, 0);
                break;
            case HYQ_X:
                apply_1q(re, im, nqubits, q0, 0, 0, 1, 0, 1, 0, 0, 0);
                break;
            case HYQ_Y:
                apply_1q(re, im, nqubits, q0, 0, 0, 0, -1, 0, 1, 0, 0);
                break;
            case HYQ_Z:
                apply_1q(re, im, nqubits, q0, 1, 0, 0, 0, 0, 0, -1, 0);
                break;
            case HYQ_S:
                apply_1q(re, im, nqubits, q0, 1, 0, 0, 0, 0, 0, 0, 1);
                break;
            case HYQ_SDG:
                apply_1q(re, im, nqubits, q0, 1, 0, 0, 0, 0, 0, 0, -1);
                break;
            case HYQ_SX:
                apply_1q(re, im, nqubits, q0, 0.5, 0.5, 0.5, -0.5, 0.5, -0.5, 0.5, 0.5);
                break;
            case HYQ_RX: {
                double t = eval_angle(&op->a[0], theta, c->nparams, &ok);
                if (!ok) { snprintf(sim->err, sizeof(sim->err), "bad RX parameter"); return HYQ_E_ARG; }
                apply_1q(re, im, nqubits, q0, cos(0.5 * t), 0, 0, -sin(0.5 * t), 0, -sin(0.5 * t), cos(0.5 * t), 0);
                break;
            }
            case HYQ_RY: {
                double t = eval_angle(&op->a[0], theta, c->nparams, &ok);
                if (!ok) { snprintf(sim->err, sizeof(sim->err), "bad RY parameter"); return HYQ_E_ARG; }
                apply_1q(re, im, nqubits, q0, cos(0.5 * t), 0, -sin(0.5 * t), 0, sin(0.5 * t), 0, cos(0.5 * t), 0);
                break;
            }
            case HYQ_RZ: {
                double t = eval_angle(&op->a[0], theta, c->nparams, &ok);
                if (!ok) { snprintf(sim->err, sizeof(sim->err), "bad RZ parameter"); return HYQ_E_ARG; }
                apply_1q(re, im, nqubits, q0, cos(0.5 * t), -sin(0.5 * t), 0, 0, 0, 0, cos(0.5 * t), sin(0.5 * t));
                break;
            }
            case HYQ_PRX: {
                double t = eval_angle(&op->a[0], theta, c->nparams, &ok);
                double f = eval_angle(&op->a[1], theta, c->nparams, &ok);
                double ct = cos(0.5 * t), st = sin(0.5 * t);
                if (!ok) { snprintf(sim->err, sizeof(sim->err), "bad PRX parameter"); return HYQ_E_ARG; }
                apply_1q(re, im, nqubits, q0,
                         ct, 0.0,
                         -sin(f) * st, -cos(f) * st,
                         sin(f) * st, -cos(f) * st,
                         ct, 0.0);
                break;
            }
            case HYQ_U3: {
                double t = eval_angle(&op->a[0], theta, c->nparams, &ok);
                double f = eval_angle(&op->a[1], theta, c->nparams, &ok);
                double l = eval_angle(&op->a[2], theta, c->nparams, &ok);
                double ct = cos(0.5 * t), st = sin(0.5 * t);
                double p = 0.5 * (f + l), m = 0.5 * (f - l);
                if (!ok) { snprintf(sim->err, sizeof(sim->err), "bad U3 parameter"); return HYQ_E_ARG; }
                apply_1q(re, im, nqubits, q0,
                         ct * cos(p), -ct * sin(p),
                         -st * cos(m), st * sin(m),
                         st * cos(m), st * sin(m),
                         ct * cos(p), ct * sin(p));
                break;
            }
            case HYQ_CX: {
                size_t idx, b0, b1;
                if (q1 < 0 || q1 >= nqubits || q0 == q1) {
                    snprintf(sim->err, sizeof(sim->err), "invalid CX qubits");
                    return HYQ_E_ARG;
                }
                b0 = (size_t)1 << q0;
                b1 = (size_t)1 << q1;
                for (idx = 0; idx < dim; ++idx) {
                    if ((idx & b0) && !(idx & b1)) {
                        size_t j = idx | b1;
                        double tr = re[idx], ti = im[idx];
                        re[idx] = re[j]; im[idx] = im[j];
                        re[j] = tr;      im[j] = ti;
                    }
                }
                (*two_q_count)++;
                break;
            }
            case HYQ_CZ: {
                size_t idx, b0, b1;
                if (q1 < 0 || q1 >= nqubits || q0 == q1) {
                    snprintf(sim->err, sizeof(sim->err), "invalid CZ qubits");
                    return HYQ_E_ARG;
                }
                b0 = (size_t)1 << q0;
                b1 = (size_t)1 << q1;
                for (idx = 0; idx < dim; ++idx) {
                    if ((idx & b0) && (idx & b1)) {
                        re[idx] = -re[idx];
                        im[idx] = -im[idx];
                    }
                }
                (*two_q_count)++;
                break;
            }
            case HYQ_SWAP: {
                size_t idx, b0, b1;
                if (q1 < 0 || q1 >= nqubits || q0 == q1) {
                    snprintf(sim->err, sizeof(sim->err), "invalid SWAP qubits");
                    return HYQ_E_ARG;
                }
                b0 = (size_t)1 << q0;
                b1 = (size_t)1 << q1;
                for (idx = 0; idx < dim; ++idx) {
                    if ((idx & b0) && !(idx & b1)) {
                        size_t j = (idx & ~b0) | b1;
                        double tr = re[idx], ti = im[idx];
                        re[idx] = re[j]; im[idx] = im[j];
                        re[j] = tr;      im[j] = ti;
                    }
                }
                (*two_q_count)++;
                break;
            }
            case HYQ_RZZ: {
                double t = eval_angle(&op->a[0], theta, c->nparams, &ok);
                double ct, st;
                size_t idx, b0, b1;
                if (!ok || q1 < 0 || q1 >= nqubits || q0 == q1) {
                    snprintf(sim->err, sizeof(sim->err), "invalid RZZ op");
                    return HYQ_E_ARG;
                }
                ct = cos(0.5 * t);
                st = sin(0.5 * t);
                b0 = (size_t)1 << q0;
                b1 = (size_t)1 << q1;
                for (idx = 0; idx < dim; ++idx) {
                    int same = (((idx & b0) != 0) == ((idx & b1) != 0));
                    double sgn = same ? -1.0 : 1.0;
                    double r = re[idx], m = im[idx];
                    re[idx] = ct * r - (sgn * st) * m;
                    im[idx] = ct * m + (sgn * st) * r;
                }
                (*two_q_count)++;
                break;
            }
            case HYQ_ECR: {
                /* ECR = (X_{q0} I_{q1} - Y_{q0} X_{q1}) / sqrt(2); tmp_re[dim..2*dim-1] holds x_re/x_im */
                double *x_re = tmp_re + dim;
                double *x_im = tmp_im + dim;
                size_t idx;
                if (q1 < 0 || q1 >= nqubits || q0 == q1) {
                    snprintf(sim->err, sizeof(sim->err), "invalid ECR qubits");
                    return HYQ_E_ARG;
                }
                apply_pauli(nqubits, 1ULL << q0, 0ULL, re, im, x_re, x_im);
                apply_pauli(nqubits, (1ULL << q0) | (1ULL << q1), 1ULL << q0, re, im, tmp_re, tmp_im);
                for (idx = 0; idx < dim; ++idx) {
                    re[idx] = inv_sqrt2 * (x_re[idx] - tmp_re[idx]);
                    im[idx] = inv_sqrt2 * (x_im[idx] - tmp_im[idx]);
                }
                (*two_q_count)++;
                break;
            }
            case HYQ_PAULI_ROT: {
                double t = eval_angle(&op->a[0], theta, c->nparams, &ok);
                double ct, st;
                size_t idx;
                uint64_t supp = op->x | op->z;
                int pop = 0, qq;
                if (!ok) {
                    snprintf(sim->err, sizeof(sim->err), "bad PAULI_ROT parameter");
                    return HYQ_E_ARG;
                }
                if ((supp & ~vmask) != 0ULL) {
                    snprintf(sim->err, sizeof(sim->err),
                             "PAULI_ROT support 0x%llx out of range for %d qubits",
                             (unsigned long long)supp, (int)nqubits);
                    return HYQ_E_ARG;
                }
                for (qq = 0; qq < nqubits; ++qq) {
                    if ((supp >> qq) & 1ULL) pop++;
                }
                ct = cos(0.5 * t);
                st = sin(0.5 * t);
                apply_pauli(nqubits, op->x, op->z, re, im, tmp_re, tmp_im);
                for (idx = 0; idx < dim; ++idx) {
                    re[idx] = ct * re[idx] + st * tmp_im[idx];
                    im[idx] = ct * im[idx] - st * tmp_re[idx];
                }
                if (pop >= 2) (*two_q_count) += (uint64_t)(pop - 1);
                break;
            }
            default:
                snprintf(sim->err, sizeof(sim->err), "unsupported gate id %d", (int)op->gate);
                return HYQ_E_UNSUPPORTED;
        }
    }
    return HYQ_OK;
}

static int ref_validate_item_and_shots(const hyq_item *it, uint64_t *item_shots_out,
                                       char *err, size_t err_cap) {
    uint64_t batches = 0;
    *item_shots_out = 0;

    if (!it->circuit || it->circuit->nqubits < 1) {
        if (err && err_cap > 0) snprintf(err, err_cap, "nqubits must be in 1..%d", HYQ_REF_MAX_QUBITS);
        return HYQ_E_ARG;
    }
    if (it->circuit->nqubits > HYQ_REF_MAX_QUBITS) {
        if (err && err_cap > 0) snprintf(err, err_cap, "nqubits=%d exceeds limit %d",
                                         (int)it->circuit->nqubits, HYQ_REF_MAX_QUBITS);
        return HYQ_E_UNSUPPORTED;
    }
    if (it->fold < 1 || (it->fold & 1) == 0) {
        if (err && err_cap > 0) snprintf(err, err_cap, "fold=%d must be positive odd", (int)it->fold);
        return HYQ_E_ARG;
    }
    if (it->shots > HYQ_REF_MAX_SHOTS) {
        if (err && err_cap > 0) snprintf(err, err_cap, "shots=%llu exceeds ref_sim cap %llu",
                                         (unsigned long long)it->shots,
                                         (unsigned long long)HYQ_REF_MAX_SHOTS);
        return HYQ_E_ARG;
    }

    if (it->kind == HYQ_EXACT_STATE) {
        batches = 0;
    } else if (it->kind == HYQ_COUNTS) {
        if (it->shots == 0) {
            if (err && err_cap > 0) snprintf(err, err_cap, "HYQ_COUNTS requires shots > 0");
            return HYQ_E_ARG;
        }
        batches = 1;
    } else if (it->kind == HYQ_AVERAGES) {
        uint64_t vmask = qubit_mask(it->circuit->nqubits);
        uint64_t has_z_batch = 0, synth_batches = 0;
        size_t o, t;
        if (it->nobs > 0 && !it->obs) {
            if (err && err_cap > 0) snprintf(err, err_cap, "HYQ_AVERAGES item has NULL obs pointer");
            return HYQ_E_ARG;
        }
        for (o = 0; o < it->nobs; ++o) {
            const hyq_observable *ob = &it->obs[o];
            int all_z = 1;
            if (ob->nterms > 0 && !ob->terms) {
                if (err && err_cap > 0) snprintf(err, err_cap, "observable has NULL terms pointer");
                return HYQ_E_ARG;
            }
            for (t = 0; t < ob->nterms; ++t) {
                const hyq_pauli *pt = &ob->terms[t];
                uint64_t supp = pt->x | pt->z;
                if ((supp & ~vmask) != 0ULL) {
                    if (err && err_cap > 0) {
                        snprintf(err, err_cap, "observable Pauli support 0x%llx out of range for %d qubits",
                                 (unsigned long long)supp, (int)it->circuit->nqubits);
                    }
                    return HYQ_E_ARG;
                }
                if (pt->x != 0ULL) all_z = 0;
            }
            if (it->shots > 0) {
                if (all_z) {
                    has_z_batch = 1;
                } else {
                    for (t = 0; t < ob->nterms; ++t) {
                        const hyq_pauli *pt = &ob->terms[t];
                        if ((pt->x | pt->z) != 0ULL) synth_batches++;
                    }
                }
            }
        }
        batches = (it->shots > 0) ? (has_z_batch + synth_batches) : 0;
    } else {
        if (err && err_cap > 0) snprintf(err, err_cap, "unsupported request kind %d", (int)it->kind);
        return HYQ_E_UNSUPPORTED;
    }

    if (batches > 0 && it->shots > UINT64_MAX / batches) {
        if (err && err_cap > 0) snprintf(err, err_cap, "item shot billing overflow");
        return HYQ_E_ARG;
    }
    *item_shots_out = batches * it->shots;
    return HYQ_OK;
}

static int ref_quote(void *self, const hyq_request *req, hyq_cost *out) {
    ref_sim_t *sim = (ref_sim_t *)self;
    size_t i;
    uint64_t total_shots = 0;

    if (!req || !out || (req->nitems > 0 && !req->items)) {
        snprintf(sim->err, sizeof(sim->err), "null request or output pointer in ref_quote");
        return HYQ_E_ARG;
    }
    for (i = 0; i < req->nitems; ++i) {
        uint64_t ishots = 0;
        int s = ref_validate_item_and_shots(&req->items[i], &ishots, sim->err, sizeof(sim->err));
        if (s < 0) return s;
        if (ishots > UINT64_MAX - total_shots) {
            snprintf(sim->err, sizeof(sim->err), "total shot billing overflow in ref_quote");
            return HYQ_E_ARG;
        }
        total_shots += ishots;
    }
    out->circuits = (uint64_t)req->nitems;
    out->shots = total_shots;
    out->two_qubit_gates = 0;
    out->seconds = 0.0;
    return HYQ_OK;
}

static int same_body(const hyq_item *a, const hyq_item *b) {
    int32_t p;
    if (a->circuit != b->circuit || a->fold != b->fold) return 0;
    if (a->theta == b->theta) return 1;
    if (a->theta == NULL || b->theta == NULL) return 0;
    for (p = 0; p < a->circuit->nparams; ++p) {
        if (a->theta[p] != b->theta[p]) return 0;
    }
    return 1;
}

static int ref_run(void *self, const hyq_request *req, const hyq_reply **out) {
    ref_sim_t *sim = (ref_sim_t *)self;
    clock_t t0 = clock();
    size_t i, num_used = 0, u64_used = 0, max_dim = 1;
    uint64_t total_shots = 0, total_2q = 0;
    double *body_re, *body_im, *item_re, *item_im, *tmp_re, *tmp_im, *cdf;
    int has_cached_body = 0;

    if (!req || !out || (req->nitems > 0 && !req->items)) {
        snprintf(sim->err, sizeof(sim->err), "null request or output pointer");
        return HYQ_E_ARG;
    }
    if (req->nitems > SIZE_MAX / sizeof(hyq_result)) {
        snprintf(sim->err, sizeof(sim->err), "nitems overflows results buffer");
        return HYQ_E_MEMORY;
    }
    if (req->nitems > sim->results_cap) {
        hyq_result *nr = (hyq_result *)realloc(sim->results, req->nitems * sizeof(hyq_result));
        if (!nr) {
            snprintf(sim->err, sizeof(sim->err), "out of memory allocating ref_sim results");
            return HYQ_E_MEMORY;
        }
        sim->results = nr;
        sim->results_cap = req->nitems;
    }

    /* Validate all items and pre-calculate output buffer capacities before allocating. */
    {
        size_t need_num = 0, need_u64 = 0;
        for (i = 0; i < req->nitems; ++i) {
            const hyq_item *it = &req->items[i];
            uint64_t ishots = 0;
            size_t item_dim, add_val;
            int s = ref_validate_item_and_shots(it, &ishots, sim->err, sizeof(sim->err));
            if (s < 0) return s;

            item_dim = (size_t)1 << it->circuit->nqubits;
            if (item_dim > max_dim) max_dim = item_dim;

            if (it->kind == HYQ_AVERAGES) {
                if (it->nobs > SIZE_MAX / 2) {
                    snprintf(sim->err, sizeof(sim->err), "ref_sim nobs overflow");
                    return HYQ_E_MEMORY;
                }
                add_val = 2 * it->nobs;
                if (add_val > SIZE_MAX - need_num) {
                    snprintf(sim->err, sizeof(sim->err), "ref_sim num buffer overflow");
                    return HYQ_E_MEMORY;
                }
                need_num += add_val;
            } else if (it->kind == HYQ_COUNTS) {
                add_val = 2 * item_dim;
                if (add_val > SIZE_MAX - need_u64) {
                    snprintf(sim->err, sizeof(sim->err), "ref_sim u64 buffer overflow");
                    return HYQ_E_MEMORY;
                }
                need_u64 += add_val;
            } else if (it->kind == HYQ_EXACT_STATE) {
                add_val = 2 * item_dim;
                if (add_val > SIZE_MAX - need_num) {
                    snprintf(sim->err, sizeof(sim->err), "ref_sim state buffer overflow");
                    return HYQ_E_MEMORY;
                }
                need_num += add_val;
            }
        }
        if (ensure_doubles(sim, need_num ? need_num : 1) < 0) return HYQ_E_MEMORY;
        if (ensure_u64(sim, need_u64 ? need_u64 : 1) < 0) return HYQ_E_MEMORY;
        if (max_dim > sim->scratch_dim) {
            double *ns = (double *)realloc(sim->scratch, 9 * max_dim * sizeof(double));
            if (!ns) {
                snprintf(sim->err, sizeof(sim->err), "out of memory allocating ref_sim scratch");
                return HYQ_E_MEMORY;
            }
            sim->scratch = ns;
            sim->scratch_dim = max_dim;
        }
    }
    body_re = sim->scratch;
    body_im = body_re + max_dim;
    item_re = body_im + max_dim;
    item_im = item_re + max_dim;
    tmp_re  = item_im + max_dim;     /* size 2 * max_dim (also used by ECR) */
    tmp_im  = tmp_re + 2 * max_dim;  /* size 2 * max_dim */
    cdf     = tmp_im + 2 * max_dim;  /* size max_dim */

    for (i = 0; i < req->nitems; ++i) {
        const hyq_item *it = &req->items[i];
        int32_t nq = it->circuit->nqubits;
        size_t dim = (size_t)1 << nq;
        uint64_t body_2q = 0, tail_2q = 0;
        hyq_result *res = &sim->results[i];
        memset(res, 0, sizeof(*res));
        res->status = HYQ_OK;

        if (!has_cached_body || i == 0 || !same_body(it, &req->items[i - 1])) {
            memset(body_re, 0, dim * sizeof(double));
            memset(body_im, 0, dim * sizeof(double));
            body_re[0] = 1.0;
            {
                int st = evolve_circuit(sim, it->circuit, it->theta, nq, body_re, body_im, tmp_re, tmp_im, &body_2q);
                if (st < 0) return st;
            }
            has_cached_body = 1;
            total_2q += body_2q * (uint64_t)it->fold;
        }
        memcpy(item_re, body_re, dim * sizeof(double));
        memcpy(item_im, body_im, dim * sizeof(double));

        if (it->tail != NULL) {
            if (it->tail->nparams != 0) {
                snprintf(sim->err, sizeof(sim->err), "tail circuit must be parameter-free");
                return HYQ_E_ARG;
            }
            {
                int st = evolve_circuit(sim, it->tail, NULL, nq, item_re, item_im, tmp_re, tmp_im, &tail_2q);
                if (st < 0) return st;
            }
            total_2q += tail_2q * (uint64_t)it->fold;
        }

        if (it->kind == HYQ_EXACT_STATE) {
            double *dst = sim->num_buf + num_used;
            size_t k;
            num_used += 2 * dim;
            for (k = 0; k < dim; ++k) {
                dst[2 * k] = item_re[k];
                dst[2 * k + 1] = item_im[k];
            }
            res->state = dst;
            res->flags = HYQ_FLAG_EXACT | HYQ_FLAG_NOISELESS;
        } else if (it->kind == HYQ_COUNTS) {
            double acc = 0.0;
            size_t k, nkeys = 0;
            uint64_t s;
            uint64_t *hist = (uint64_t *)calloc(dim, sizeof(uint64_t));
            if (!hist) {
                snprintf(sim->err, sizeof(sim->err), "out of memory allocating COUNTS histogram");
                return HYQ_E_MEMORY;
            }
            for (k = 0; k < dim; ++k) {
                acc += item_re[k] * item_re[k] + item_im[k] * item_im[k];
                cdf[k] = acc;
            }
            cdf[dim - 1] = 1.0;
            for (s = 0; s < it->shots; ++s) {
                double u = keyed_uniform(sim->seed, req->id, i, s);
                size_t lo = 0, hi = dim - 1;
                while (lo < hi) {
                    size_t mid = lo + (hi - lo) / 2;
                    if (u < cdf[mid]) hi = mid;
                    else lo = mid + 1;
                }
                hist[lo]++;
            }
            {
                uint64_t *keys = sim->u64_buf + u64_used;
                uint64_t *counts = keys + dim;
                u64_used += 2 * dim;
                for (k = 0; k < dim; ++k) {
                    if (hist[k] > 0) {
                        keys[nkeys] = (uint64_t)k;
                        counts[nkeys] = hist[k];
                        nkeys++;
                    }
                }
                res->nkeys = nkeys;
                res->keys = keys;
                res->counts = counts;
                res->flags = HYQ_FLAG_NOISELESS;
            }
            free(hist);
            total_shots += it->shots;
        } else if (it->kind == HYQ_AVERAGES) {
            double *means = sim->num_buf + num_used;
            double *vars = means + it->nobs;
            size_t o, t;
            num_used += 2 * it->nobs;

            if (it->shots == 0) {
                for (o = 0; o < it->nobs; ++o) {
                    double val = 0.0;
                    for (t = 0; t < it->obs[o].nterms; ++t) {
                        const hyq_pauli *pt = &it->obs[o].terms[t];
                        val += pt->coeff * apply_pauli(nq, pt->x, pt->z, item_re, item_im, NULL, NULL);
                    }
                    means[o] = val;
                    vars[o] = 0.0;
                }
                res->flags = HYQ_FLAG_EXACT | HYQ_FLAG_NOISELESS;
            } else {
                uint64_t draw_cursor = 0;
                int used_synth = 0;
                int has_z_batch = 0;
                unsigned char *is_all_z = NULL;
                double *m2_buf = NULL;
                size_t k;

                if (it->nobs > 0) {
                    is_all_z = (unsigned char *)calloc(it->nobs, sizeof(unsigned char));
                    m2_buf = (double *)calloc(it->nobs, sizeof(double));
                    if (!is_all_z || !m2_buf) {
                        free(is_all_z);
                        free(m2_buf);
                        snprintf(sim->err, sizeof(sim->err), "out of memory allocating AVERAGES scratch");
                        return HYQ_E_MEMORY;
                    }
                    for (o = 0; o < it->nobs; ++o) {
                        int all_z = 1;
                        for (t = 0; t < it->obs[o].nterms; ++t) {
                            if (it->obs[o].terms[t].x != 0ULL) { all_z = 0; break; }
                        }
                        if (all_z) {
                            is_all_z[o] = 1;
                            has_z_batch = 1;
                            means[o] = 0.0;
                            m2_buf[o] = 0.0;
                        }
                    }
                }

                /* Single shared Z-basis draw loop across all all-Z observables in item i. */
                if (has_z_batch) {
                    double acc = 0.0;
                    uint64_t s;
                    for (k = 0; k < dim; ++k) {
                        acc += item_re[k] * item_re[k] + item_im[k] * item_im[k];
                        cdf[k] = acc;
                    }
                    cdf[dim - 1] = 1.0;
                    for (s = 0; s < it->shots; ++s) {
                        double u = keyed_uniform(sim->seed, req->id, i, draw_cursor++);
                        size_t lo = 0, hi = dim - 1;
                        while (lo < hi) {
                            size_t mid = lo + (hi - lo) / 2;
                            if (u < cdf[mid]) hi = mid;
                            else lo = mid + 1;
                        }
                        for (o = 0; o < it->nobs; ++o) {
                            if (!is_all_z[o]) continue;
                            {
                                double v = 0.0, delta;
                                for (t = 0; t < it->obs[o].nterms; ++t) {
                                    uint64_t zbits = ((uint64_t)lo) & it->obs[o].terms[t].z;
                                    int parity = 0;
                                    while (zbits) { parity ^= 1; zbits &= (zbits - 1); }
                                    v += parity ? -it->obs[o].terms[t].coeff : it->obs[o].terms[t].coeff;
                                }
                                delta = v - means[o];
                                means[o] += delta / (double)(s + 1);
                                m2_buf[o] += delta * (v - means[o]);
                            }
                        }
                    }
                    for (o = 0; o < it->nobs; ++o) {
                        if (!is_all_z[o]) continue;
                        vars[o] = (it->shots > 1)
                            ? (m2_buf[o] / ((double)it->shots * (double)(it->shots - 1)))
                            : 0.0;
                    }
                    total_shots += it->shots;
                }

                /* Non-diagonal observables: synthetic Bernoulli draws per non-identity Pauli term. */
                for (o = 0; o < it->nobs; ++o) {
                    double tot_mean = 0.0, tot_var = 0.0;
                    if (is_all_z[o]) continue;
                    for (t = 0; t < it->obs[o].nterms; ++t) {
                        const hyq_pauli *pt = &it->obs[o].terms[t];
                        if ((pt->x | pt->z) == 0ULL) {
                            tot_mean += pt->coeff;
                            continue;
                        }
                        {
                            double ex = apply_pauli(nq, pt->x, pt->z, item_re, item_im, NULL, NULL);
                            double p_plus = 0.5 * (1.0 + (ex > 1.0 ? 1.0 : (ex < -1.0 ? -1.0 : ex)));
                            uint64_t n_plus = 0, s;
                            for (s = 0; s < it->shots; ++s) {
                                if (keyed_uniform(sim->seed, req->id, i, draw_cursor++) < p_plus) n_plus++;
                            }
                            {
                                double phat = (double)n_plus / (double)it->shots;
                                double tmean = 2.0 * phat - 1.0;
                                double tvar = (it->shots > 1)
                                    ? (4.0 * phat * (1.0 - phat) / (double)(it->shots - 1))
                                    : 0.0;
                                tot_mean += pt->coeff * tmean;
                                tot_var += pt->coeff * pt->coeff * tvar;
                            }
                            used_synth = 1;
                            total_shots += it->shots;
                        }
                    }
                    means[o] = tot_mean;
                    vars[o] = tot_var;
                }
                free(is_all_z);
                free(m2_buf);
                res->flags = HYQ_FLAG_NOISELESS | (used_synth ? HYQ_FLAG_SYNTHETIC_SHOTS : 0u);
            }
            res->mean = means;
            res->var = vars;
        }
    }

    sim->reply.request_id = req->id;
    sim->reply.nitems = req->nitems;
    sim->reply.results = sim->results;
    sim->reply.cost.circuits = (uint64_t)req->nitems;
    sim->reply.cost.shots = total_shots;
    sim->reply.cost.two_qubit_gates = total_2q;
    sim->reply.cost.seconds = (double)(clock() - t0) / (double)CLOCKS_PER_SEC;
    *out = &sim->reply;
    return HYQ_OK;
}

static const char *ref_error(void *self) {
    return ((ref_sim_t *)self)->err;
}

static void ref_destroy(void *self) {
    ref_sim_t *sim = (ref_sim_t *)self;
    if (!sim) return;
    free(sim->results);
    free(sim->num_buf);
    free(sim->u64_buf);
    free(sim->scratch);
    free(sim);
}

hyq_backend *hyq_ref_statevector_new(uint64_t seed) {
    ref_sim_t *s = (ref_sim_t *)calloc(1, sizeof(ref_sim_t));
    if (!s) {
        return NULL;
    }
    s->seed = seed;
    s->base.abi = HYQ_ABI;
    s->base.self = s;
    s->base.run = ref_run;
    s->base.error = ref_error;
    s->base.destroy = ref_destroy;
    s->base.quote = ref_quote;
    return &s->base;
}
