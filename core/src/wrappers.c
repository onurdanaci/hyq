/* core/src/wrappers.c - composable record, replay, zne, and readout_fix backend wrappers. */
#include "hyq/core.h"

#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Embedded-first-member rule: `hyq_backend base;` is at offset 0 with `base.self = self`,
   so both `b->destroy(b->self)` and `b->destroy(b)` free the entire object in one free(). */

static int safe_add_size(size_t a, size_t b, size_t *out) {
    if (b > SIZE_MAX - a) return 0;
    *out = a + b;
    return 1;
}

static int safe_mul_size(size_t a, size_t b, size_t *out) {
    if (a != 0 && b > SIZE_MAX / a) return 0;
    *out = a * b;
    return 1;
}

static uint64_t qubit_mask(int32_t nqubits) {
    if (nqubits <= 0) return 0ULL;
    if (nqubits >= 64) return ~0ULL;
    return (1ULL << nqubits) - 1ULL;
}

static int quote_backend_or_default(hyq_backend *b, const hyq_request *req, hyq_cost *out,
                                    char *err, size_t err_cap) {
    size_t i;
    if (!b || !req || !out || (req->nitems > 0 && !req->items)) {
        if (err && err_cap > 0) snprintf(err, err_cap, "invalid request or output pointer in quote");
        return HYQ_E_ARG;
    }
    if (b->quote != NULL) {
        int s = b->quote(b->self, req, out);
        if (s < 0) {
            if (err && err_cap > 0) {
                const char *msg = b->error ? b->error(b->self) : NULL;
                snprintf(err, err_cap, "%s", (msg && msg[0] != '\0') ? msg : "inner quote error");
            }
            return s;
        }
        if (!isfinite(out->seconds) || out->seconds < 0.0) {
            if (err && err_cap > 0) snprintf(err, err_cap, "inner quote returned non-finite or negative seconds");
            return HYQ_E_BACKEND;
        }
        return HYQ_OK;
    }
    out->circuits = (uint64_t)req->nitems;
    out->shots = 0;
    out->two_qubit_gates = 0;
    out->seconds = 0.0;
    for (i = 0; i < req->nitems; ++i) {
        if (req->items[i].shots > UINT64_MAX - out->shots) {
            if (err && err_cap > 0) snprintf(err, err_cap, "shot count overflow while quoting request");
            return HYQ_E_ARG;
        }
        out->shots += req->items[i].shots;
    }
    return HYQ_OK;
}

/* ---------- 1. RECORD WRAPPER ---------- */

typedef struct {
    hyq_backend  base;
    hyq_backend *inner;
    FILE        *fp;
    char         err[256];
} record_wrap_t;

static int record_quote(void *self, const hyq_request *req, hyq_cost *out) {
    record_wrap_t *w = (record_wrap_t *)self;
    if (!req || !out || (req->nitems > 0 && !req->items)) {
        snprintf(w->err, sizeof(w->err), "null request or output pointer in record_quote");
        return HYQ_E_ARG;
    }
    return quote_backend_or_default(w->inner, req, out, w->err, sizeof(w->err));
}

static int record_run(void *self, const hyq_request *req, const hyq_reply **out) {
    record_wrap_t *w = (record_wrap_t *)self;
    const hyq_reply *rep = NULL;
    size_t i, k;
    int s;
    if (!req || !out || (req->nitems > 0 && !req->items)) {
        snprintf(w->err, sizeof(w->err), "null request or output pointer in record_run");
        return HYQ_E_ARG;
    }
    s = w->inner->run(w->inner->self, req, &rep);
    if (s < 0) {
        const char *msg = w->inner->error ? w->inner->error(w->inner->self) : NULL;
        snprintf(w->err, sizeof(w->err), "%s", (msg && msg[0] != '\0') ? msg : "inner error");
        return s;
    }
    if (!rep || rep->request_id != req->id || rep->nitems != req->nitems ||
        (rep->nitems > 0 && !rep->results)) {
        snprintf(w->err, sizeof(w->err), "inner reply shape/id mismatch in record_run");
        return HYQ_E_BACKEND;
    }

    /* Validate payload pointers before writing REQ so a broken inner reply leaves log consistent. */
    for (i = 0; i < rep->nitems; ++i) {
        const hyq_item *it = &req->items[i];
        const hyq_result *r = &rep->results[i];
        if (r->status < 0) continue;
        if (it->kind == HYQ_AVERAGES) {
            if (it->nobs > 0 && (!r->mean || !r->var)) {
                snprintf(w->err, sizeof(w->err), "inner AVERAGES result missing mean/var pointer");
                return HYQ_E_BACKEND;
            }
        } else if (it->kind == HYQ_COUNTS) {
            if (r->nkeys > 0 && (!r->keys || !r->counts)) {
                snprintf(w->err, sizeof(w->err), "inner COUNTS result missing keys/counts pointer");
                return HYQ_E_BACKEND;
            }
        } else if (it->kind == HYQ_EXACT_STATE) {
            if (!it->circuit || it->circuit->nqubits < 1 || it->circuit->nqubits > 30 || !r->state) {
                snprintf(w->err, sizeof(w->err), "inner EXACT_STATE result invalid circuit/state pointer");
                return HYQ_E_BACKEND;
            }
        }
    }

    fprintf(w->fp, "REQ %llu %zu %llu %llu %llu %a\n",
            (unsigned long long)rep->request_id, rep->nitems,
            (unsigned long long)rep->cost.circuits,
            (unsigned long long)rep->cost.shots,
            (unsigned long long)rep->cost.two_qubit_gates,
            rep->cost.seconds);

    for (i = 0; i < rep->nitems; ++i) {
        const hyq_item *it = &req->items[i];
        const hyq_result *r = &rep->results[i];
        size_t nobs = 0, nkeys = 0, nstate = 0;
        if (r->status >= 0) {
            if (it->kind == HYQ_AVERAGES) {
                nobs = it->nobs;
            } else if (it->kind == HYQ_COUNTS) {
                nkeys = r->nkeys;
            } else if (it->kind == HYQ_EXACT_STATE) {
                nstate = (size_t)2 << it->circuit->nqubits;
            }
        }

        fprintf(w->fp, "ITEM %d %d %u %zu %zu %zu\n",
                (int)it->kind, (int)r->status, (unsigned)r->flags, nobs, nkeys, nstate);
        if (nobs > 0) {
            fprintf(w->fp, "MEAN");
            for (k = 0; k < nobs; ++k) fprintf(w->fp, " %a", r->mean[k]);
            fprintf(w->fp, "\nVAR");
            for (k = 0; k < nobs; ++k) fprintf(w->fp, " %a", r->var[k]);
            fprintf(w->fp, "\n");
        }
        if (nkeys > 0) {
            fprintf(w->fp, "KEYS");
            for (k = 0; k < nkeys; ++k) fprintf(w->fp, " %llu", (unsigned long long)r->keys[k]);
            fprintf(w->fp, "\nCOUNTS");
            for (k = 0; k < nkeys; ++k) fprintf(w->fp, " %llu", (unsigned long long)r->counts[k]);
            fprintf(w->fp, "\n");
        }
        if (nstate > 0) {
            fprintf(w->fp, "STATE");
            for (k = 0; k < nstate; ++k) fprintf(w->fp, " %a", r->state[k]);
            fprintf(w->fp, "\n");
        }
    }
    fflush(w->fp);
    *out = rep;
    return HYQ_OK;
}

static const char *record_error(void *self) { return ((record_wrap_t *)self)->err; }

static void record_destroy(void *self) {
    record_wrap_t *w = (record_wrap_t *)self;
    if (!w) return;
    if (w->fp) fclose(w->fp);
    free(w);
}

hyq_backend *hyq_record_new(hyq_backend *inner, const char *log_path) {
    record_wrap_t *w;
    if (!inner || !log_path) return NULL;
    w = (record_wrap_t *)calloc(1, sizeof(record_wrap_t));
    if (!w) return NULL;
    w->fp = fopen(log_path, "w");
    if (!w->fp) { free(w); return NULL; }
    fprintf(w->fp, "HYQ_LOG_V2\n");
    fflush(w->fp);
    w->inner = inner;
    w->base.abi = HYQ_ABI;
    w->base.self = w;
    w->base.run = record_run;
    w->base.error = record_error;
    w->base.destroy = record_destroy;
    w->base.quote = record_quote;
    return &w->base;
}

/* ---------- 2. REPLAY WRAPPER ---------- */

typedef struct {
    hyq_backend  base;
    hyq_backend *fallback;
    FILE        *fp;
    int          eof_reached;
    int          has_peek;
    uint64_t     peek_req_id;
    size_t       peek_nitems;
    hyq_cost     peek_cost;
    char         err[256];
    hyq_reply    reply;
    hyq_result  *results;
    size_t       results_cap;
    double      *num_buf;
    size_t       num_cap;
    uint64_t    *u64_buf;
    size_t       u64_cap;
} replay_wrap_t;

static int replay_grow_num(replay_wrap_t *w, size_t need) {
    size_t cap;
    double *p;
    if (need <= w->num_cap) return HYQ_OK;
    if (need > SIZE_MAX / sizeof(double)) {
        snprintf(w->err, sizeof(w->err), "replay double buffer size overflow");
        return HYQ_E_MEMORY;
    }
    cap = w->num_cap ? w->num_cap : 256;
    while (cap < need) {
        if (cap > SIZE_MAX / 2) { cap = need; break; }
        cap *= 2;
    }
    if (cap > SIZE_MAX / sizeof(double)) cap = need;
    p = (double *)realloc(w->num_buf, cap * sizeof(double));
    if (!p) {
        snprintf(w->err, sizeof(w->err), "out of memory growing replay double buffer");
        return HYQ_E_MEMORY;
    }
    w->num_buf = p;
    w->num_cap = cap;
    return HYQ_OK;
}

static int replay_grow_u64(replay_wrap_t *w, size_t need) {
    size_t cap;
    uint64_t *p;
    if (need <= w->u64_cap) return HYQ_OK;
    if (need > SIZE_MAX / sizeof(uint64_t)) {
        snprintf(w->err, sizeof(w->err), "replay u64 buffer size overflow");
        return HYQ_E_MEMORY;
    }
    cap = w->u64_cap ? w->u64_cap : 256;
    while (cap < need) {
        if (cap > SIZE_MAX / 2) { cap = need; break; }
        cap *= 2;
    }
    if (cap > SIZE_MAX / sizeof(uint64_t)) cap = need;
    p = (uint64_t *)realloc(w->u64_buf, cap * sizeof(uint64_t));
    if (!p) {
        snprintf(w->err, sizeof(w->err), "out of memory growing replay u64 buffer");
        return HYQ_E_MEMORY;
    }
    w->u64_buf = p;
    w->u64_cap = cap;
    return HYQ_OK;
}

static int replay_ensure_peek(replay_wrap_t *w) {
    char tag[32];
    unsigned long long req_id = 0, circs = 0, shots = 0, twoq = 0;
    size_t nitems = 0;
    double secs = 0.0;

    if (w->eof_reached || w->has_peek) return HYQ_OK;
    if (!w->fp) {
        w->eof_reached = 1;
        return HYQ_OK;
    }
    if (fscanf(w->fp, "%31s", tag) != 1) {
        w->eof_reached = 1;
        return HYQ_OK;
    }
    if (strcmp(tag, "REQ") != 0 ||
        fscanf(w->fp, "%llu %zu %llu %llu %llu %la",
               &req_id, &nitems, &circs, &shots, &twoq, &secs) != 6) {
        snprintf(w->err, sizeof(w->err), "corrupt REQ header in replay log");
        return HYQ_E_BACKEND;
    }
    if (!isfinite(secs) || secs < 0.0) {
        snprintf(w->err, sizeof(w->err), "non-finite or negative seconds in replay log REQ header");
        return HYQ_E_BACKEND;
    }
    w->peek_req_id = (uint64_t)req_id;
    w->peek_nitems = nitems;
    w->peek_cost.circuits = (uint64_t)circs;
    w->peek_cost.shots = (uint64_t)shots;
    w->peek_cost.two_qubit_gates = (uint64_t)twoq;
    w->peek_cost.seconds = secs;
    w->has_peek = 1;
    return HYQ_OK;
}

static int replay_quote(void *self, const hyq_request *req, hyq_cost *out) {
    replay_wrap_t *w = (replay_wrap_t *)self;
    int s;
    if (!req || !out || (req->nitems > 0 && !req->items)) {
        snprintf(w->err, sizeof(w->err), "null request or output pointer in replay_quote");
        return HYQ_E_ARG;
    }
    s = replay_ensure_peek(w);
    if (s < 0) return s;
    if (w->eof_reached) {
        if (!w->fallback) {
            snprintf(w->err, sizeof(w->err), "replay log exhausted and no fallback backend supplied");
            return HYQ_E_BACKEND;
        }
        return quote_backend_or_default(w->fallback, req, out, w->err, sizeof(w->err));
    }
    if (w->peek_req_id != req->id || w->peek_nitems != req->nitems) {
        snprintf(w->err, sizeof(w->err), "replay quote mismatch: logged id=%llu/%zu vs live id=%llu/%zu",
                 (unsigned long long)w->peek_req_id, w->peek_nitems,
                 (unsigned long long)req->id, req->nitems);
        return HYQ_E_BACKEND;
    }
    *out = w->peek_cost;
    return HYQ_OK;
}

static int replay_run(void *self, const hyq_request *req, const hyq_reply **out) {
    replay_wrap_t *w = (replay_wrap_t *)self;
    char tag[32];
    uint64_t req_id;
    size_t nitems, i, k, num_used = 0, u64_used = 0;
    hyq_cost cost;
    int s;

    if (!req || !out || (req->nitems > 0 && !req->items)) {
        snprintf(w->err, sizeof(w->err), "null request or output pointer in replay_run");
        return HYQ_E_ARG;
    }
    s = replay_ensure_peek(w);
    if (s < 0) return s;
    if (w->eof_reached) {
        if (!w->fallback) {
            snprintf(w->err, sizeof(w->err), "replay log exhausted and no fallback backend supplied");
            return HYQ_E_BACKEND;
        }
        return w->fallback->run(w->fallback->self, req, out);
    }

    req_id = w->peek_req_id;
    nitems = w->peek_nitems;
    cost = w->peek_cost;
    w->has_peek = 0;

    if (req_id != req->id || nitems != req->nitems) {
        snprintf(w->err, sizeof(w->err), "replay mismatch: logged id=%llu/%zu vs live id=%llu/%zu",
                 (unsigned long long)req_id, nitems, (unsigned long long)req->id, req->nitems);
        return HYQ_E_BACKEND;
    }
    if (nitems > SIZE_MAX / sizeof(hyq_result)) {
        snprintf(w->err, sizeof(w->err), "replay nitems overflows results buffer");
        return HYQ_E_BACKEND;
    }
    if (nitems > w->results_cap) {
        hyq_result *nr = (hyq_result *)realloc(w->results, nitems * sizeof(hyq_result));
        if (!nr) {
            snprintf(w->err, sizeof(w->err), "out of memory allocating replay results");
            return HYQ_E_MEMORY;
        }
        w->results = nr;
        w->results_cap = nitems;
    }

    /* Store offsets first, bind pointers after loop so realloc never invalidates pointers. */
    {
        size_t nalloc = nitems ? nitems : 1;
        size_t *off_a = (size_t *)calloc(nalloc, sizeof(size_t));
        size_t *off_b = (size_t *)calloc(nalloc, sizeof(size_t));
        int    *kinds = (int *)calloc(nalloc, sizeof(int));
        if (!off_a || !off_b || !kinds) {
            free(off_a); free(off_b); free(kinds);
            snprintf(w->err, sizeof(w->err), "out of memory allocating replay scratch");
            return HYQ_E_MEMORY;
        }

        for (i = 0; i < nitems; ++i) {
            const hyq_item *it = &req->items[i];
            int kind = 0, status = 0;
            unsigned flags = 0;
            size_t nobs = 0, nkeys = 0, nstate = 0;
            size_t need2 = 0, tot = 0;

            if (fscanf(w->fp, "%31s %d %d %u %zu %zu %zu",
                       tag, &kind, &status, &flags, &nobs, &nkeys, &nstate) != 7 ||
                strcmp(tag, "ITEM") != 0) {
                free(off_a); free(off_b); free(kinds);
                snprintf(w->err, sizeof(w->err), "corrupt ITEM line in replay log");
                return HYQ_E_BACKEND;
            }
            if (kind != it->kind) {
                free(off_a); free(off_b); free(kinds);
                snprintf(w->err, sizeof(w->err), "replay item kind mismatch: logged %d vs live %d",
                         kind, (int)it->kind);
                return HYQ_E_BACKEND;
            }
            if (status < 0) {
                if (nobs != 0 || nkeys != 0 || nstate != 0) {
                    free(off_a); free(off_b); free(kinds);
                    snprintf(w->err, sizeof(w->err), "failed replay item must have 0 payload counts");
                    return HYQ_E_BACKEND;
                }
            } else if (kind == HYQ_AVERAGES) {
                if (nobs != it->nobs || nkeys != 0 || nstate != 0) {
                    free(off_a); free(off_b); free(kinds);
                    snprintf(w->err, sizeof(w->err),
                             "replay AVERAGES shape mismatch: logged (%zu,%zu,%zu) vs live nobs=%zu",
                             nobs, nkeys, nstate, it->nobs);
                    return HYQ_E_BACKEND;
                }
            } else if (kind == HYQ_COUNTS) {
                if (nobs != 0 || nstate != 0 || nkeys > it->shots) {
                    free(off_a); free(off_b); free(kinds);
                    snprintf(w->err, sizeof(w->err),
                             "replay COUNTS shape mismatch: logged nkeys=%zu vs live shots=%llu",
                             nkeys, (unsigned long long)it->shots);
                    return HYQ_E_BACKEND;
                }
                if (it->circuit && it->circuit->nqubits >= 1 && it->circuit->nqubits < 63 &&
                    (uint64_t)nkeys > (1ULL << it->circuit->nqubits)) {
                    free(off_a); free(off_b); free(kinds);
                    snprintf(w->err, sizeof(w->err), "replay COUNTS nkeys=%zu exceeds 2^%d",
                             nkeys, (int)it->circuit->nqubits);
                    return HYQ_E_BACKEND;
                }
            } else if (kind == HYQ_EXACT_STATE) {
                size_t expect_state;
                if (!it->circuit || it->circuit->nqubits < 1 || it->circuit->nqubits > 30) {
                    free(off_a); free(off_b); free(kinds);
                    snprintf(w->err, sizeof(w->err), "replay EXACT_STATE invalid circuit nqubits");
                    return HYQ_E_BACKEND;
                }
                expect_state = (size_t)2 << it->circuit->nqubits;
                if (nstate != expect_state || nobs != 0 || nkeys != 0) {
                    free(off_a); free(off_b); free(kinds);
                    snprintf(w->err, sizeof(w->err),
                             "replay EXACT_STATE shape mismatch: logged nstate=%zu vs expected %zu",
                             nstate, expect_state);
                    return HYQ_E_BACKEND;
                }
            } else {
                free(off_a); free(off_b); free(kinds);
                snprintf(w->err, sizeof(w->err), "unsupported item kind %d in replay log", kind);
                return HYQ_E_BACKEND;
            }

            memset(&w->results[i], 0, sizeof(hyq_result));
            w->results[i].status = status;
            w->results[i].flags = flags;
            w->results[i].nkeys = nkeys;
            kinds[i] = kind;

            if (nobs > 0) {
                if (!safe_mul_size(2, nobs, &need2) || !safe_add_size(num_used, need2, &tot)) {
                    free(off_a); free(off_b); free(kinds);
                    snprintf(w->err, sizeof(w->err), "replay nobs size overflow");
                    return HYQ_E_BACKEND;
                }
                if (replay_grow_num(w, tot) < 0) {
                    free(off_a); free(off_b); free(kinds); return HYQ_E_MEMORY;
                }
                off_a[i] = num_used;
                off_b[i] = num_used + nobs;
                if (fscanf(w->fp, "%31s", tag) != 1 || strcmp(tag, "MEAN") != 0) {
                    free(off_a); free(off_b); free(kinds);
                    snprintf(w->err, sizeof(w->err), "missing MEAN tag in replay log");
                    return HYQ_E_BACKEND;
                }
                for (k = 0; k < nobs; ++k) {
                    if (fscanf(w->fp, "%la", &w->num_buf[off_a[i] + k]) != 1) {
                        free(off_a); free(off_b); free(kinds);
                        snprintf(w->err, sizeof(w->err), "corrupt MEAN value in replay log");
                        return HYQ_E_BACKEND;
                    }
                }
                if (fscanf(w->fp, "%31s", tag) != 1 || strcmp(tag, "VAR") != 0) {
                    free(off_a); free(off_b); free(kinds);
                    snprintf(w->err, sizeof(w->err), "missing VAR tag in replay log");
                    return HYQ_E_BACKEND;
                }
                for (k = 0; k < nobs; ++k) {
                    if (fscanf(w->fp, "%la", &w->num_buf[off_b[i] + k]) != 1) {
                        free(off_a); free(off_b); free(kinds);
                        snprintf(w->err, sizeof(w->err), "corrupt VAR value in replay log");
                        return HYQ_E_BACKEND;
                    }
                }
                num_used = tot;
            }
            if (nkeys > 0) {
                if (!safe_mul_size(2, nkeys, &need2) || !safe_add_size(u64_used, need2, &tot)) {
                    free(off_a); free(off_b); free(kinds);
                    snprintf(w->err, sizeof(w->err), "replay nkeys size overflow");
                    return HYQ_E_BACKEND;
                }
                if (replay_grow_u64(w, tot) < 0) {
                    free(off_a); free(off_b); free(kinds); return HYQ_E_MEMORY;
                }
                off_a[i] = u64_used;
                off_b[i] = u64_used + nkeys;
                if (fscanf(w->fp, "%31s", tag) != 1 || strcmp(tag, "KEYS") != 0) {
                    free(off_a); free(off_b); free(kinds);
                    snprintf(w->err, sizeof(w->err), "missing KEYS tag in replay log");
                    return HYQ_E_BACKEND;
                }
                for (k = 0; k < nkeys; ++k) {
                    unsigned long long v = 0;
                    if (fscanf(w->fp, "%llu", &v) != 1) {
                        free(off_a); free(off_b); free(kinds);
                        snprintf(w->err, sizeof(w->err), "corrupt KEYS value in replay log");
                        return HYQ_E_BACKEND;
                    }
                    w->u64_buf[off_a[i] + k] = (uint64_t)v;
                }
                if (fscanf(w->fp, "%31s", tag) != 1 || strcmp(tag, "COUNTS") != 0) {
                    free(off_a); free(off_b); free(kinds);
                    snprintf(w->err, sizeof(w->err), "missing COUNTS tag in replay log");
                    return HYQ_E_BACKEND;
                }
                for (k = 0; k < nkeys; ++k) {
                    unsigned long long v = 0;
                    if (fscanf(w->fp, "%llu", &v) != 1) {
                        free(off_a); free(off_b); free(kinds);
                        snprintf(w->err, sizeof(w->err), "corrupt COUNTS value in replay log");
                        return HYQ_E_BACKEND;
                    }
                    w->u64_buf[off_b[i] + k] = (uint64_t)v;
                }
                u64_used = tot;
            }
            if (nstate > 0) {
                if (!safe_add_size(num_used, nstate, &tot)) {
                    free(off_a); free(off_b); free(kinds);
                    snprintf(w->err, sizeof(w->err), "replay nstate size overflow");
                    return HYQ_E_BACKEND;
                }
                if (replay_grow_num(w, tot) < 0) {
                    free(off_a); free(off_b); free(kinds); return HYQ_E_MEMORY;
                }
                off_a[i] = num_used;
                if (fscanf(w->fp, "%31s", tag) != 1 || strcmp(tag, "STATE") != 0) {
                    free(off_a); free(off_b); free(kinds);
                    snprintf(w->err, sizeof(w->err), "missing STATE tag in replay log");
                    return HYQ_E_BACKEND;
                }
                for (k = 0; k < nstate; ++k) {
                    if (fscanf(w->fp, "%la", &w->num_buf[off_a[i] + k]) != 1) {
                        free(off_a); free(off_b); free(kinds);
                        snprintf(w->err, sizeof(w->err), "corrupt STATE value in replay log");
                        return HYQ_E_BACKEND;
                    }
                }
                num_used = tot;
            }
        }

        for (i = 0; i < nitems; ++i) {
            if (w->results[i].status < 0) continue;
            if (kinds[i] == HYQ_AVERAGES && req->items[i].nobs > 0) {
                w->results[i].mean = w->num_buf + off_a[i];
                w->results[i].var = w->num_buf + off_b[i];
            } else if (kinds[i] == HYQ_COUNTS && w->results[i].nkeys > 0) {
                w->results[i].keys = w->u64_buf + off_a[i];
                w->results[i].counts = w->u64_buf + off_b[i];
            } else if (kinds[i] == HYQ_EXACT_STATE) {
                w->results[i].state = w->num_buf + off_a[i];
            }
        }
        free(off_a);
        free(off_b);
        free(kinds);
    }

    w->reply.request_id = req_id;
    w->reply.nitems = nitems;
    w->reply.results = w->results;
    w->reply.cost = cost;
    *out = &w->reply;
    return HYQ_OK;
}

static const char *replay_error(void *self) { return ((replay_wrap_t *)self)->err; }

static void replay_destroy(void *self) {
    replay_wrap_t *w = (replay_wrap_t *)self;
    if (!w) return;
    if (w->fp) fclose(w->fp);
    free(w->results);
    free(w->num_buf);
    free(w->u64_buf);
    free(w);
}

hyq_backend *hyq_replay_new(const char *log_path, hyq_backend *fallback_inner) {
    replay_wrap_t *w;
    char hdr[32];
    if (!log_path) return NULL;
    w = (replay_wrap_t *)calloc(1, sizeof(replay_wrap_t));
    if (!w) return NULL;
    w->fp = fopen(log_path, "r");
    if (!w->fp || fscanf(w->fp, "%31s", hdr) != 1 || strcmp(hdr, "HYQ_LOG_V2") != 0) {
        if (w->fp) fclose(w->fp);
        free(w);
        return NULL;
    }
    w->fallback = fallback_inner;
    w->base.abi = HYQ_ABI;
    w->base.self = w;
    w->base.run = replay_run;
    w->base.error = replay_error;
    w->base.destroy = replay_destroy;
    w->base.quote = replay_quote;
    return &w->base;
}

/* ---------- 3. ZERO-NOISE EXTRAPOLATION (ZNE) WRAPPER ---------- */

typedef struct {
    hyq_backend  base;
    hyq_backend *inner;
    int32_t     *folds;       /* sorted ascending */
    double      *weights;     /* linear / Richardson weights matching sorted folds */
    size_t       nfolds;
    int32_t      extrap_kind;
    int          has_fold_gt1;
    char         err[256];
    hyq_reply    reply;
    hyq_result  *results;
    size_t       results_cap;
    double      *num_buf;
    size_t       num_cap;
} zne_wrap_t;

static void zne_eval_one(const zne_wrap_t *w, const double *y, const double *vy,
                         double *out_mean, double *out_var, int *used_fallback) {
    size_t f, n = w->nfolds;
    *used_fallback = 0;

    if (w->extrap_kind == HYQ_ZNE_EXPONENTIAL) {
        /* Log-linear fit y(x) = sgn * exp(a + b*x) -> y(0) = sgn * exp(a) on sorted ascending folds. */
        int sgn = (y[0] >= 0.0) ? 1 : -1;
        int valid = 1;
        double sx = 0.0, sxx = 0.0, sl = 0.0, sxl = 0.0;
        for (f = 0; f < n; ++f) {
            if (!isfinite(y[f]) || !isfinite(vy[f])) { valid = 0; break; }
            if ((double)sgn * y[f] <= 1e-14) { valid = 0; break; }
            if (f > 0 && fabs(y[f]) > fabs(y[f - 1]) + 1e-12) { valid = 0; break; }
            {
                double x = (double)w->folds[f];
                double ly = log(fabs(y[f]));
                sx += x; sxx += x * x; sl += ly; sxl += x * ly;
            }
        }
        if (valid) {
            double denom = (double)n * sxx - sx * sx;
            if (denom > 0.0) {
                double a = (sxx * sl - sx * sxl) / denom;
                double y0 = (double)sgn * exp(a);
                double var0 = 0.0;
                for (f = 0; f < n; ++f) {
                    double lin_wf = (sxx - (double)w->folds[f] * sx) / denom;
                    double dy0_dyf = y0 * lin_wf / y[f];
                    var0 += (dy0_dyf * dy0_dyf) * vy[f];
                }
                if (isfinite(y0) && isfinite(var0)) {
                    *out_mean = y0;
                    *out_var = var0;
                    return;
                }
            }
        }
        *used_fallback = 1;
    } else if (w->extrap_kind == HYQ_ZNE_EXP_ASYMPTOTIC) {
        /* 3-point Prony/Aitken fit y(x) = a + b * exp(-c * x) on sorted equally spaced folds. */
        double d1 = y[1] - y[0], d2 = y[2] - y[1];
        if (d1 == 0.0 && d2 == 0.0) {
            /* Exact constant noiseless data: a + 0*exp(-c*x) == y[0] without fallback. */
            *out_mean = y[0];
            *out_var = vy[0];
            return;
        }
        if (isfinite(y[0]) && isfinite(y[1]) && isfinite(y[2]) &&
            isfinite(vy[0]) && isfinite(vy[1]) && isfinite(vy[2]) &&
            fabs(d1) > 1e-14) {
            double r = d2 / d1;
            if (r > 1e-6 && r < 0.9999) {
                double delta = (double)(w->folds[1] - w->folds[0]);
                double alpha = (double)w->folds[0] / delta;
                double eps = 1.0 - r;
                double phi, dphi, y0, A, B, j0, j1, j2, var0;
                if (eps < 1e-3) {
                    double a1 = alpha + 1.0;
                    double a2 = alpha + 2.0;
                    double a3 = alpha + 3.0;
                    phi = -alpha * (1.0 + 0.5 * a1 * eps +
                                    (a1 * a2 / 6.0) * eps * eps +
                                    (a1 * a2 * a3 / 24.0) * eps * eps * eps);
                    dphi = 0.5 * alpha * a1 * (1.0 + (2.0 * a2 / 3.0) * eps +
                                               (a2 * a3 / 4.0) * eps * eps);
                } else {
                    double neg_a_lnr = -alpha * log(r);
                    double r_neg_a = exp(neg_a_lnr);
                    phi = -expm1(neg_a_lnr) / eps;
                    dphi = (1.0 - r_neg_a * (1.0 + alpha * (1.0 - 1.0 / r))) / (eps * eps);
                }
                y0 = y[0] + d1 * phi;
                A = phi - r * dphi;
                B = dphi;
                j0 = 1.0 - A;
                j1 = A - B;
                j2 = B;
                var0 = j0 * j0 * vy[0] + j1 * j1 * vy[1] + j2 * j2 * vy[2];
                if (isfinite(y0) && isfinite(var0)) {
                    *out_mean = y0;
                    *out_var = var0;
                    return;
                }
            }
        }
        *used_fallback = 1;
    }

    /* Linear / Richardson (and labeled fallback when EXPONENTIAL/EXP_ASYMPTOTIC cannot fit) */
    {
        double m_acc = 0.0, v_acc = 0.0;
        for (f = 0; f < n; ++f) {
            double wf = w->weights[f];
            m_acc += wf * y[f];
            v_acc += (wf * wf) * vy[f];
        }
        *out_mean = m_acc;
        *out_var = v_acc;
    }
}

static int zne_build_expanded(const zne_wrap_t *w, const hyq_request *req,
                              hyq_item **out_items, size_t *out_nitems,
                              char *err, size_t err_cap) {
    size_t i, f, nexp = 0;
    hyq_item *exp_items;

    if (!req || (req->nitems > 0 && !req->items)) {
        if (err && err_cap > 0) snprintf(err, err_cap, "null request or items in ZNE");
        return HYQ_E_ARG;
    }
    if (!safe_mul_size(req->nitems, w->nfolds, &nexp)) {
        if (err && err_cap > 0) snprintf(err, err_cap, "ZNE expanded batch size overflow");
        return HYQ_E_ARG;
    }
    for (i = 0; i < req->nitems; ++i) {
        if (req->items[i].kind != HYQ_AVERAGES && w->has_fold_gt1) {
            if (err && err_cap > 0) {
                snprintf(err, err_cap, "ZNE refuses non-AVERAGES item kind=%d when fold > 1",
                         (int)req->items[i].kind);
            }
            return HYQ_E_UNSUPPORTED;
        }
        if (req->items[i].fold < 1 || (req->items[i].fold & 1) == 0) {
            if (err && err_cap > 0) {
                snprintf(err, err_cap, "ZNE item fold=%d must be positive odd", (int)req->items[i].fold);
            }
            return HYQ_E_ARG;
        }
        for (f = 0; f < w->nfolds; ++f) {
            if (req->items[i].fold > INT32_MAX / w->folds[f]) {
                if (err && err_cap > 0) {
                    snprintf(err, err_cap, "ZNE fold product overflow (%d * %d)",
                             (int)req->items[i].fold, (int)w->folds[f]);
                }
                return HYQ_E_ARG;
            }
        }
    }

    if (nexp == 0) {
        *out_items = NULL;
        *out_nitems = 0;
        return HYQ_OK;
    }
    if (nexp > SIZE_MAX / sizeof(hyq_item)) {
        if (err && err_cap > 0) snprintf(err, err_cap, "ZNE expanded items byte size overflow");
        return HYQ_E_MEMORY;
    }
    exp_items = (hyq_item *)calloc(nexp, sizeof(hyq_item));
    if (!exp_items) {
        if (err && err_cap > 0) snprintf(err, err_cap, "out of memory allocating ZNE expanded items");
        return HYQ_E_MEMORY;
    }
    for (i = 0; i < req->nitems; ++i) {
        for (f = 0; f < w->nfolds; ++f) {
            exp_items[i * w->nfolds + f] = req->items[i];
            exp_items[i * w->nfolds + f].fold = req->items[i].fold * w->folds[f];
        }
    }
    *out_items = exp_items;
    *out_nitems = nexp;
    return HYQ_OK;
}

static int zne_quote(void *self, const hyq_request *req, hyq_cost *out) {
    zne_wrap_t *w = (zne_wrap_t *)self;
    hyq_item *exp_items = NULL;
    size_t nexp = 0;
    hyq_request sub_req;
    int s;
    if (!req || !out) {
        snprintf(w->err, sizeof(w->err), "null request or output pointer in zne_quote");
        return HYQ_E_ARG;
    }
    s = zne_build_expanded(w, req, &exp_items, &nexp, w->err, sizeof(w->err));
    if (s < 0) return s;
    sub_req.id = req->id;
    sub_req.nitems = nexp;
    sub_req.items = exp_items;
    s = quote_backend_or_default(w->inner, &sub_req, out, w->err, sizeof(w->err));
    free(exp_items);
    return s;
}

static int zne_run(void *self, const hyq_request *req, const hyq_reply **out) {
    zne_wrap_t *w = (zne_wrap_t *)self;
    hyq_item *exp_items = NULL;
    size_t nexp = 0;
    hyq_request sub_req;
    const hyq_reply *sub_rep = NULL;
    size_t i, f, o, total_nobs = 0, need_num = 0, num_used = 0;
    int s;

    if (!req || !out) {
        snprintf(w->err, sizeof(w->err), "null request or output pointer in zne_run");
        return HYQ_E_ARG;
    }
    s = zne_build_expanded(w, req, &exp_items, &nexp, w->err, sizeof(w->err));
    if (s < 0) return s;

    for (i = 0; i < req->nitems; ++i) {
        if (!safe_add_size(total_nobs, req->items[i].nobs, &total_nobs)) {
            free(exp_items);
            snprintf(w->err, sizeof(w->err), "ZNE total_nobs overflow");
            return HYQ_E_ARG;
        }
    }
    if (!safe_mul_size(2, total_nobs, &need_num) || !safe_add_size(need_num, 1, &need_num)) {
        free(exp_items);
        snprintf(w->err, sizeof(w->err), "ZNE buffer size overflow");
        return HYQ_E_MEMORY;
    }

    if (req->nitems > w->results_cap) {
        hyq_result *nr;
        if (req->nitems > SIZE_MAX / sizeof(hyq_result)) {
            free(exp_items);
            snprintf(w->err, sizeof(w->err), "ZNE results size overflow");
            return HYQ_E_MEMORY;
        }
        nr = (hyq_result *)realloc(w->results, req->nitems * sizeof(hyq_result));
        if (!nr) {
            free(exp_items);
            snprintf(w->err, sizeof(w->err), "out of memory allocating ZNE results");
            return HYQ_E_MEMORY;
        }
        w->results = nr;
        w->results_cap = req->nitems;
    }
    if (need_num > w->num_cap) {
        double *nb;
        if (need_num > SIZE_MAX / sizeof(double)) {
            free(exp_items);
            snprintf(w->err, sizeof(w->err), "ZNE double buffer byte size overflow");
            return HYQ_E_MEMORY;
        }
        nb = (double *)realloc(w->num_buf, need_num * sizeof(double));
        if (!nb) {
            free(exp_items);
            snprintf(w->err, sizeof(w->err), "out of memory allocating ZNE double buffer");
            return HYQ_E_MEMORY;
        }
        w->num_buf = nb;
        w->num_cap = need_num;
    }

    sub_req.id = req->id;
    sub_req.nitems = nexp;
    sub_req.items = exp_items;
    s = w->inner->run(w->inner->self, &sub_req, &sub_rep);
    free(exp_items);
    if (s < 0) {
        const char *msg = w->inner->error ? w->inner->error(w->inner->self) : NULL;
        snprintf(w->err, sizeof(w->err), "%s", (msg && msg[0] != '\0') ? msg : "inner error");
        return s;
    }
    if (!sub_rep || sub_rep->request_id != req->id || sub_rep->nitems != nexp ||
        (nexp > 0 && !sub_rep->results)) {
        snprintf(w->err, sizeof(w->err), "inner reply shape/id mismatch in zne_run");
        return HYQ_E_BACKEND;
    }

    for (i = 0; i < req->nitems; ++i) {
        size_t nobs = req->items[i].nobs;
        double *means = w->num_buf + num_used;
        double *vars = means + nobs;
        double *yf = NULL;
        uint32_t flags = HYQ_FLAG_MITIGATED;
        int any_fallback = 0;
        num_used += 2 * nobs;

        for (f = 0; f < w->nfolds; ++f) {
            const hyq_result *sr = &sub_rep->results[i * w->nfolds + f];
            if (sr->status < 0) {
                snprintf(w->err, sizeof(w->err), "inner ZNE fold item failed with status %d", (int)sr->status);
                return sr->status;
            }
            if (nobs > 0 && (!sr->mean || !sr->var)) {
                snprintf(w->err, sizeof(w->err), "inner ZNE fold result missing mean/var pointer");
                return HYQ_E_BACKEND;
            }
            flags |= sr->flags;
        }
        if (nobs > 0) {
            yf = (double *)calloc(2 * w->nfolds, sizeof(double));
            if (!yf) {
                snprintf(w->err, sizeof(w->err), "out of memory allocating ZNE fold scratch");
                return HYQ_E_MEMORY;
            }
            for (o = 0; o < nobs; ++o) {
                int used_fb = 0;
                for (f = 0; f < w->nfolds; ++f) {
                    const hyq_result *sr = &sub_rep->results[i * w->nfolds + f];
                    yf[f] = sr->mean[o];
                    yf[w->nfolds + f] = sr->var[o];
                }
                zne_eval_one(w, yf, yf + w->nfolds, &means[o], &vars[o], &used_fb);
                if (used_fb) any_fallback = 1;
            }
            free(yf);
        }
        if (any_fallback) flags |= HYQ_FLAG_ZNE_FALLBACK;
        memset(&w->results[i], 0, sizeof(hyq_result));
        w->results[i].status = HYQ_OK;
        w->results[i].flags = flags;
        w->results[i].mean = means;
        w->results[i].var = vars;
    }

    w->reply.request_id = req->id;
    w->reply.nitems = req->nitems;
    w->reply.results = w->results;
    w->reply.cost = sub_rep->cost;
    *out = &w->reply;
    return HYQ_OK;
}

static const char *zne_error(void *self) { return ((zne_wrap_t *)self)->err; }

static void zne_destroy(void *self) {
    zne_wrap_t *w = (zne_wrap_t *)self;
    if (!w) return;
    free(w->folds);
    free(w->weights);
    free(w->results);
    free(w->num_buf);
    free(w);
}

hyq_backend *hyq_zne_new(hyq_backend *inner, const int32_t *folds, size_t nfolds, int32_t extrap_kind) {
    zne_wrap_t *w;
    size_t f, m;
    if (!inner || !folds || nfolds < 2) return NULL;
    if (extrap_kind != HYQ_ZNE_LINEAR && extrap_kind != HYQ_ZNE_RICHARDSON &&
        extrap_kind != HYQ_ZNE_EXPONENTIAL && extrap_kind != HYQ_ZNE_EXP_ASYMPTOTIC) return NULL;
    for (f = 0; f < nfolds; ++f) {
        if (folds[f] < 1 || (folds[f] & 1) == 0) return NULL;
        for (m = f + 1; m < nfolds; ++m) {
            if (folds[f] == folds[m]) return NULL;
        }
    }

    w = (zne_wrap_t *)calloc(1, sizeof(zne_wrap_t));
    if (!w) return NULL;
    w->folds = (int32_t *)calloc(nfolds, sizeof(int32_t));
    w->weights = (double *)calloc(nfolds, sizeof(double));
    if (!w->folds || !w->weights) { zne_destroy(w); return NULL; }

    for (f = 0; f < nfolds; ++f) {
        w->folds[f] = folds[f];
    }
    /* Sort folds ascending before validating spacing or computing weights. */
    for (f = 1; f < nfolds; ++f) {
        int32_t key = w->folds[f];
        size_t j = f;
        while (j > 0 && w->folds[j - 1] > key) {
            w->folds[j] = w->folds[j - 1];
            j--;
        }
        w->folds[j] = key;
    }
    for (f = 0; f < nfolds; ++f) {
        if (w->folds[f] > 1) w->has_fold_gt1 = 1;
    }

    if (extrap_kind == HYQ_ZNE_EXP_ASYMPTOTIC) {
        if (nfolds != 3 ||
            ((int64_t)w->folds[1] - (int64_t)w->folds[0]) !=
            ((int64_t)w->folds[2] - (int64_t)w->folds[1])) {
            zne_destroy(w);
            return NULL;
        }
    }

    if (extrap_kind == HYQ_ZNE_RICHARDSON) {
        for (f = 0; f < nfolds; ++f) {
            double wf = 1.0;
            for (m = 0; m < nfolds; ++m) {
                if (m != f) {
                    wf *= (-(double)w->folds[m]) / ((double)w->folds[f] - (double)w->folds[m]);
                }
            }
            w->weights[f] = wf;
        }
    } else {
        double sx = 0.0, sxx = 0.0, denom;
        for (f = 0; f < nfolds; ++f) {
            double x = (double)w->folds[f];
            sx += x;
            sxx += x * x;
        }
        denom = (double)nfolds * sxx - sx * sx;
        for (f = 0; f < nfolds; ++f) {
            w->weights[f] = (sxx - (double)w->folds[f] * sx) / denom;
        }
    }

    w->inner = inner;
    w->nfolds = nfolds;
    w->extrap_kind = extrap_kind;
    w->base.abi = HYQ_ABI;
    w->base.self = w;
    w->base.run = zne_run;
    w->base.error = zne_error;
    w->base.destroy = zne_destroy;
    w->base.quote = zne_quote;
    return &w->base;
}

/* ---------- 4. READOUT MITIGATION WRAPPER ---------- */

typedef struct {
    hyq_backend  base;
    hyq_backend *inner;
    int32_t      nqubits;
    double      *alpha; /* 1 / (1 - u - d) */
    double      *beta;  /* -(d - u) / (1 - u - d) */
    char         err[256];
    hyq_reply    reply;
    hyq_result  *results;
    size_t       results_cap;
    double      *num_buf;
    size_t       num_cap;
} ro_wrap_t;

static void ro_free_subreq(size_t nitems, hyq_item *sub_items,
                           hyq_observable **obs_arrays, hyq_pauli **pauli_arrays) {
    size_t i;
    if (obs_arrays) {
        for (i = 0; i < nitems; ++i) free(obs_arrays[i]);
        free(obs_arrays);
    }
    if (pauli_arrays) {
        for (i = 0; i < nitems; ++i) free(pauli_arrays[i]);
        free(pauli_arrays);
    }
    free(sub_items);
}

static int ro_build_subreq(const ro_wrap_t *w, const hyq_request *req,
                           hyq_item **out_sub_items,
                           hyq_observable ***out_obs_arrays,
                           hyq_pauli ***out_pauli_arrays,
                           char *err, size_t err_cap) {
    hyq_item *sub_items = NULL;
    hyq_observable **obs_arrays = NULL;
    hyq_pauli **pauli_arrays = NULL;
    size_t i, o, t, nalloc;
    uint64_t ro_mask = qubit_mask(w->nqubits);
    int s = HYQ_OK;

    *out_sub_items = NULL;
    *out_obs_arrays = NULL;
    *out_pauli_arrays = NULL;

    if (!req || (req->nitems > 0 && !req->items)) {
        if (err && err_cap > 0) snprintf(err, err_cap, "null request or items in readout_fix");
        return HYQ_E_ARG;
    }
    nalloc = req->nitems ? req->nitems : 1;
    sub_items = (hyq_item *)calloc(nalloc, sizeof(hyq_item));
    obs_arrays = (hyq_observable **)calloc(nalloc, sizeof(hyq_observable *));
    pauli_arrays = (hyq_pauli **)calloc(nalloc, sizeof(hyq_pauli *));
    if (!sub_items || !obs_arrays || !pauli_arrays) {
        if (err && err_cap > 0) snprintf(err, err_cap, "out of memory building readout_fix sub-request");
        ro_free_subreq(req->nitems, sub_items, obs_arrays, pauli_arrays);
        return HYQ_E_MEMORY;
    }

    /* Expand each AVERAGES observable term P_S into sub-observables P_T (T <= S, T != empty)
       so asymmetric bias beta_q = -(d_q - u_q)/(1 - u_q - d_q) is inverted exactly. */
    for (i = 0; i < req->nitems; ++i) {
        uint64_t valid_mask = ro_mask;
        size_t sub_count = 0, sub_cap = 16;

        sub_items[i] = req->items[i];
        if (req->items[i].kind != HYQ_AVERAGES || req->items[i].nobs == 0) continue;
        if (!req->items[i].obs) {
            if (err && err_cap > 0) snprintf(err, err_cap, "readout_fix AVERAGES item has NULL obs pointer");
            s = HYQ_E_ARG;
            goto fail;
        }
        if (req->items[i].circuit != NULL) {
            if (req->items[i].circuit->nqubits < 1) {
                if (err && err_cap > 0) snprintf(err, err_cap, "readout_fix invalid circuit nqubits=%d",
                                                 (int)req->items[i].circuit->nqubits);
                s = HYQ_E_ARG;
                goto fail;
            }
            valid_mask &= qubit_mask(req->items[i].circuit->nqubits);
        }

        obs_arrays[i] = (hyq_observable *)calloc(sub_cap, sizeof(hyq_observable));
        pauli_arrays[i] = (hyq_pauli *)calloc(sub_cap, sizeof(hyq_pauli));
        if (!obs_arrays[i] || !pauli_arrays[i]) {
            if (err && err_cap > 0) snprintf(err, err_cap, "out of memory expanding readout_fix observables");
            s = HYQ_E_MEMORY;
            goto fail;
        }

        for (o = 0; o < req->items[i].nobs; ++o) {
            const hyq_observable *ob = &req->items[i].obs[o];
            if (ob->nterms > 0 && !ob->terms) {
                if (err && err_cap > 0) snprintf(err, err_cap, "readout_fix observable has NULL terms pointer");
                s = HYQ_E_ARG;
                goto fail;
            }
            for (t = 0; t < ob->nterms; ++t) {
                const hyq_pauli *pt = &ob->terms[t];
                uint64_t supp = pt->x | pt->z;
                int32_t act_q[64];
                int nact = 0, asym = 0, q;

                if ((supp & ~valid_mask) != 0ULL) {
                    if (err && err_cap > 0) {
                        snprintf(err, err_cap, "readout_fix Pauli support 0x%llx out of range (mask 0x%llx)",
                                 (unsigned long long)supp, (unsigned long long)valid_mask);
                    }
                    s = HYQ_E_ARG;
                    goto fail;
                }
                for (q = 0; q < w->nqubits && q < 64; ++q) {
                    if ((supp >> q) & 1ULL) {
                        act_q[nact++] = q;
                        if (fabs(w->beta[q]) > 0.0) asym = 1;
                    }
                }
                if (nact == 0) continue;
                if (asym && nact > 10) {
                    if (err && err_cap > 0) {
                        snprintf(err, err_cap, "asymmetric readout_fix Pauli weight %d > 10", nact);
                    }
                    s = HYQ_E_UNSUPPORTED;
                    goto fail;
                }
                {
                    size_t nmasks = (size_t)1 << nact;
                    size_t mask_start = asym ? 1 : (nmasks - 1);
                    size_t m;
                    for (m = mask_start; m < nmasks; ++m) {
                        uint64_t sub_x = 0, sub_z = 0;
                        int bit;
                        for (bit = 0; bit < nact; ++bit) {
                            if ((m >> bit) & 1U) {
                                uint64_t qb = 1ULL << act_q[bit];
                                sub_x |= (pt->x & qb);
                                sub_z |= (pt->z & qb);
                            }
                        }
                        if (sub_count >= sub_cap) {
                            size_t ncap;
                            hyq_observable *no;
                            hyq_pauli *np;
                            if (sub_cap > SIZE_MAX / 2 ||
                                (sub_cap * 2) > SIZE_MAX / sizeof(hyq_observable) ||
                                (sub_cap * 2) > SIZE_MAX / sizeof(hyq_pauli)) {
                                if (err && err_cap > 0) snprintf(err, err_cap, "readout_fix sub_cap overflow");
                                s = HYQ_E_MEMORY;
                                goto fail;
                            }
                            ncap = sub_cap * 2;
                            no = (hyq_observable *)realloc(obs_arrays[i], ncap * sizeof(hyq_observable));
                            if (!no) {
                                if (err && err_cap > 0) snprintf(err, err_cap, "out of memory growing readout_fix obs");
                                s = HYQ_E_MEMORY;
                                goto fail;
                            }
                            obs_arrays[i] = no;
                            np = (hyq_pauli *)realloc(pauli_arrays[i], ncap * sizeof(hyq_pauli));
                            if (!np) {
                                if (err && err_cap > 0) snprintf(err, err_cap, "out of memory growing readout_fix terms");
                                s = HYQ_E_MEMORY;
                                goto fail;
                            }
                            pauli_arrays[i] = np;
                            sub_cap = ncap;
                        }
                        pauli_arrays[i][sub_count].x = sub_x;
                        pauli_arrays[i][sub_count].z = sub_z;
                        pauli_arrays[i][sub_count].coeff = 1.0;
                        sub_count++;
                    }
                }
            }
        }
        /* Bind term pointers AFTER realloc is complete */
        {
            size_t k;
            for (k = 0; k < sub_count; ++k) {
                obs_arrays[i][k].nterms = 1;
                obs_arrays[i][k].terms = &pauli_arrays[i][k];
            }
        }
        sub_items[i].nobs = sub_count;
        sub_items[i].obs = obs_arrays[i];
    }

    *out_sub_items = sub_items;
    *out_obs_arrays = obs_arrays;
    *out_pauli_arrays = pauli_arrays;
    return HYQ_OK;

fail:
    ro_free_subreq(req->nitems, sub_items, obs_arrays, pauli_arrays);
    return s;
}

static int ro_quote(void *self, const hyq_request *req, hyq_cost *out) {
    ro_wrap_t *w = (ro_wrap_t *)self;
    hyq_item *sub_items = NULL;
    hyq_observable **obs_arrays = NULL;
    hyq_pauli **pauli_arrays = NULL;
    hyq_request sub_req;
    int s;
    if (!req || !out) {
        snprintf(w->err, sizeof(w->err), "null request or output pointer in ro_quote");
        return HYQ_E_ARG;
    }
    s = ro_build_subreq(w, req, &sub_items, &obs_arrays, &pauli_arrays, w->err, sizeof(w->err));
    if (s < 0) return s;
    sub_req.id = req->id;
    sub_req.nitems = req->nitems;
    sub_req.items = sub_items;
    s = quote_backend_or_default(w->inner, &sub_req, out, w->err, sizeof(w->err));
    ro_free_subreq(req->nitems, sub_items, obs_arrays, pauli_arrays);
    return s;
}

static int ro_run(void *self, const hyq_request *req, const hyq_reply **out) {
    ro_wrap_t *w = (ro_wrap_t *)self;
    hyq_item *sub_items = NULL;
    hyq_observable **obs_arrays = NULL;
    hyq_pauli **pauli_arrays = NULL;
    size_t i, o, t, total_nobs = 0, need_num = 0, num_used = 0;
    const hyq_reply *sub_rep = NULL;
    hyq_request sub_req;
    int s;

    if (!req || !out) {
        snprintf(w->err, sizeof(w->err), "null request or output pointer in ro_run");
        return HYQ_E_ARG;
    }
    for (i = 0; i < req->nitems; ++i) {
        if (req->items[i].kind == HYQ_AVERAGES) {
            if (!safe_add_size(total_nobs, req->items[i].nobs, &total_nobs)) {
                snprintf(w->err, sizeof(w->err), "readout_fix total_nobs overflow");
                return HYQ_E_ARG;
            }
        }
    }
    if (!safe_mul_size(2, total_nobs, &need_num) || !safe_add_size(need_num, 1, &need_num)) {
        snprintf(w->err, sizeof(w->err), "readout_fix buffer size overflow");
        return HYQ_E_MEMORY;
    }
    if (req->nitems > w->results_cap) {
        hyq_result *nr;
        if (req->nitems > SIZE_MAX / sizeof(hyq_result)) {
            snprintf(w->err, sizeof(w->err), "readout_fix results size overflow");
            return HYQ_E_MEMORY;
        }
        nr = (hyq_result *)realloc(w->results, req->nitems * sizeof(hyq_result));
        if (!nr) {
            snprintf(w->err, sizeof(w->err), "out of memory allocating readout_fix results");
            return HYQ_E_MEMORY;
        }
        w->results = nr;
        w->results_cap = req->nitems;
    }
    if (need_num > w->num_cap) {
        double *nb;
        if (need_num > SIZE_MAX / sizeof(double)) {
            snprintf(w->err, sizeof(w->err), "readout_fix double buffer byte size overflow");
            return HYQ_E_MEMORY;
        }
        nb = (double *)realloc(w->num_buf, need_num * sizeof(double));
        if (!nb) {
            snprintf(w->err, sizeof(w->err), "out of memory allocating readout_fix double buffer");
            return HYQ_E_MEMORY;
        }
        w->num_buf = nb;
        w->num_cap = need_num;
    }

    s = ro_build_subreq(w, req, &sub_items, &obs_arrays, &pauli_arrays, w->err, sizeof(w->err));
    if (s < 0) return s;

    sub_req.id = req->id;
    sub_req.nitems = req->nitems;
    sub_req.items = sub_items;
    s = w->inner->run(w->inner->self, &sub_req, &sub_rep);
    if (s < 0) {
        const char *msg = w->inner->error ? w->inner->error(w->inner->self) : NULL;
        snprintf(w->err, sizeof(w->err), "%s", (msg && msg[0] != '\0') ? msg : "inner error");
        goto cleanup;
    }
    if (!sub_rep || sub_rep->request_id != req->id || sub_rep->nitems != req->nitems ||
        (req->nitems > 0 && !sub_rep->results)) {
        snprintf(w->err, sizeof(w->err), "inner reply shape/id mismatch in ro_run");
        s = HYQ_E_BACKEND;
        goto cleanup;
    }

    for (i = 0; i < req->nitems; ++i) {
        if (sub_rep->results[i].status < 0) {
            memset(&w->results[i], 0, sizeof(hyq_result));
            w->results[i].status = sub_rep->results[i].status;
            w->results[i].flags = sub_rep->results[i].flags;
            continue;
        }
        if (req->items[i].kind != HYQ_AVERAGES) {
            w->results[i] = sub_rep->results[i];
            continue;
        }
        if (sub_items[i].nobs > 0 && (!sub_rep->results[i].mean || !sub_rep->results[i].var)) {
            snprintf(w->err, sizeof(w->err), "inner readout_fix result missing mean/var pointer");
            s = HYQ_E_BACKEND;
            goto cleanup;
        }
        {
            size_t nobs = req->items[i].nobs;
            double *means = w->num_buf + num_used;
            double *vars = means + nobs;
            size_t cursor = 0;
            num_used += 2 * nobs;

            for (o = 0; o < nobs; ++o) {
                double m_acc = 0.0, v_acc = 0.0;
                for (t = 0; t < req->items[i].obs[o].nterms; ++t) {
                    const hyq_pauli *pt = &req->items[i].obs[o].terms[t];
                    uint64_t supp = pt->x | pt->z;
                    int32_t act_q[64];
                    int nact = 0, asym = 0, q, bit;
                    for (q = 0; q < w->nqubits && q < 64; ++q) {
                        if ((supp >> q) & 1ULL) {
                            act_q[nact++] = q;
                            if (fabs(w->beta[q]) > 0.0) asym = 1;
                        }
                    }
                    if (nact == 0) {
                        m_acc += pt->coeff;
                        continue;
                    }
                    if (asym) {
                        double w0 = pt->coeff;
                        size_t nmasks = (size_t)1 << nact, m;
                        for (bit = 0; bit < nact; ++bit) w0 *= w->beta[act_q[bit]];
                        m_acc += w0;
                        for (m = 1; m < nmasks; ++m) {
                            double wm = pt->coeff;
                            for (bit = 0; bit < nact; ++bit) {
                                wm *= ((m >> bit) & 1U) ? w->alpha[act_q[bit]] : w->beta[act_q[bit]];
                            }
                            m_acc += wm * sub_rep->results[i].mean[cursor];
                            v_acc += (wm * wm) * sub_rep->results[i].var[cursor];
                            cursor++;
                        }
                    } else {
                        double wm = pt->coeff;
                        for (bit = 0; bit < nact; ++bit) wm *= w->alpha[act_q[bit]];
                        m_acc += wm * sub_rep->results[i].mean[cursor];
                        v_acc += (wm * wm) * sub_rep->results[i].var[cursor];
                        cursor++;
                    }
                }
                means[o] = m_acc;
                vars[o] = v_acc;
            }
            memset(&w->results[i], 0, sizeof(hyq_result));
            w->results[i].status = HYQ_OK;
            w->results[i].flags = sub_rep->results[i].flags | HYQ_FLAG_MITIGATED;
            w->results[i].mean = means;
            w->results[i].var = vars;
        }
    }

    w->reply.request_id = req->id;
    w->reply.nitems = req->nitems;
    w->reply.results = w->results;
    w->reply.cost = sub_rep->cost;
    *out = &w->reply;
    s = HYQ_OK;

cleanup:
    ro_free_subreq(req->nitems, sub_items, obs_arrays, pauli_arrays);
    return s;
}

static const char *ro_error(void *self) { return ((ro_wrap_t *)self)->err; }

static void ro_destroy(void *self) {
    ro_wrap_t *w = (ro_wrap_t *)self;
    if (!w) return;
    free(w->alpha);
    free(w->beta);
    free(w->results);
    free(w->num_buf);
    free(w);
}

hyq_backend *hyq_readout_fix_new(hyq_backend *inner, const double *ro_u, const double *ro_d, int32_t nqubits) {
    ro_wrap_t *w;
    int32_t q;
    if (!inner || !ro_u || !ro_d || nqubits < 1) return NULL;
    for (q = 0; q < nqubits; ++q) {
        if (!isfinite(ro_u[q]) || !isfinite(ro_d[q]) ||
            !(ro_u[q] >= 0.0) || !(ro_d[q] >= 0.0) ||
            !(ro_u[q] + ro_d[q] < 1.0)) {
            return NULL;
        }
    }
    w = (ro_wrap_t *)calloc(1, sizeof(ro_wrap_t));
    if (!w) return NULL;
    w->alpha = (double *)calloc((size_t)nqubits, sizeof(double));
    w->beta = (double *)calloc((size_t)nqubits, sizeof(double));
    if (!w->alpha || !w->beta) { ro_destroy(w); return NULL; }

    for (q = 0; q < nqubits; ++q) {
        double scale = 1.0 - ro_u[q] - ro_d[q];
        w->alpha[q] = 1.0 / scale;
        w->beta[q] = -(ro_d[q] - ro_u[q]) / scale;
    }
    w->inner = inner;
    w->nqubits = nqubits;
    w->base.abi = HYQ_ABI;
    w->base.self = w;
    w->base.run = ro_run;
    w->base.error = ro_error;
    w->base.destroy = ro_destroy;
    w->base.quote = ro_quote;
    return &w->base;
}
