/* cal/src/cal_parse.c - bounded, hostile-input-safe readers for calibration files (r015). C99.
   Formats (auto-detected): hyq canonical hardware.json, IBM backend_properties JSON, Qiskit v2 Target JSON (SI
   units), IBM Quantum dashboard CSV. Every reader fills a temporary hyq_hardware and hands it to
   hyq_cal_from_hardware, which owns all physics validation. */
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cal_internal.h"

#define CAL_MAX_FILE   ((size_t)128 << 20) /* 128 MiB */
#define CAL_MAX_NODES  ((size_t)4 << 20)   /* JSON values per document */
#define CAL_MAX_DEPTH  64

/* ------------------------------------------------------------------ file reading */
char *cal_read_file(const char *path, size_t max, size_t *len, char *err, size_t cap) {
    FILE *f;
    char *buf = NULL;
    size_t n = 0, cap_b = 0;
    if (!path) { cal_err(err, cap, "HYQ_E_ARG: path is NULL"); return NULL; }
    f = fopen(path, "rb");
    if (!f) { cal_err(err, cap, "HYQ_E_ARG: cannot open %s", path); return NULL; }
    for (;;) {
        size_t got;
        if (n == cap_b) {
            size_t nc = cap_b ? cap_b * 2 : 65536;
            char *nb;
            if (nc > max + 1) nc = max + 1;
            if (nc <= cap_b) { free(buf); fclose(f); cal_err(err, cap, "HYQ_E_ARG: %s exceeds %lu bytes", path, (unsigned long)max); return NULL; }
            nb = (char *)realloc(buf, nc + 1);
            if (!nb) { free(buf); fclose(f); cal_err(err, cap, "HYQ_E_MEMORY: reading %s", path); return NULL; }
            buf = nb; cap_b = nc;
        }
        got = fread(buf + n, 1, cap_b - n, f);
        n += got;
        if (n > max) { free(buf); fclose(f); cal_err(err, cap, "HYQ_E_ARG: %s exceeds %lu bytes", path, (unsigned long)max); return NULL; }
        if (got == 0) break;
    }
    if (ferror(f)) { free(buf); fclose(f); cal_err(err, cap, "HYQ_E_ARG: read error on %s", path); return NULL; }
    fclose(f);
    if (!buf) { buf = (char *)malloc(1); if (!buf) { cal_err(err, cap, "HYQ_E_MEMORY"); return NULL; } }
    buf[n] = '\0';
    *len = n;
    return buf;
}

/* strict JSON number grammar: -?(0|[1-9][0-9]*)(\.[0-9]+)?([eE][+-]?[0-9]+)?; returns length or 0 */
static size_t num_len(const char *s, size_t n, int *is_int) {
    size_t i = 0;
    *is_int = 1;
    if (i < n && s[i] == '-') ++i;
    if (i >= n || !isdigit((unsigned char)s[i])) return 0;
    if (s[i] == '0') ++i; else while (i < n && isdigit((unsigned char)s[i])) ++i;
    if (i < n && s[i] == '.') {
        *is_int = 0; ++i;
        if (i >= n || !isdigit((unsigned char)s[i])) return 0;
        while (i < n && isdigit((unsigned char)s[i])) ++i;
    }
    if (i < n && (s[i] == 'e' || s[i] == 'E')) {
        *is_int = 0; ++i;
        if (i < n && (s[i] == '+' || s[i] == '-')) ++i;
        if (i >= n || !isdigit((unsigned char)s[i])) return 0;
        while (i < n && isdigit((unsigned char)s[i])) ++i;
    }
    return i;
}
/* parse a strict number token of exactly n bytes; 0 on failure or non-finite */
static int num_parse(const char *s, size_t n, double *out, int *is_int) {
    char tmp[64];
    char *end;
    if (n == 0 || n >= sizeof(tmp) || num_len(s, n, is_int) != n) return 0;
    memcpy(tmp, s, n); tmp[n] = '\0';
    *out = strtod(tmp, &end);
    return end == tmp + n && isfinite(*out);
}

/* ------------------------------------------------------------------ JSON tree */
enum { J_NULL, J_FALSE, J_TRUE, J_NUM, J_STR, J_ARR, J_OBJ };
typedef struct {
    int32_t type, is_int, first, next, count;
    double num;
    size_t s_off, s_len;   /* J_STR value (decoded) */
    size_t k_off, k_len;   /* member key when the parent is an object */
} jnode;
typedef struct {
    const char *src; size_t n, i;
    jnode *nd; size_t nn, ncap;
    char *str; size_t sl;  /* decoded string pool (capacity n + 1) */
    const char *why;
} jparser;

static void jws(jparser *p) { while (p->i < p->n && (p->src[p->i] == ' ' || p->src[p->i] == '\t' || p->src[p->i] == '\n' || p->src[p->i] == '\r')) ++p->i; }
static int32_t jnew(jparser *p, int32_t type) {
    jnode *x;
    if (p->nn >= CAL_MAX_NODES) { p->why = "too many JSON values"; return -1; }
    if (p->nn == p->ncap) {
        size_t nc = p->ncap ? p->ncap * 2 : 1024;
        jnode *nb;
        if (nc > CAL_MAX_NODES) nc = CAL_MAX_NODES;
        nb = (jnode *)realloc(p->nd, nc * sizeof(jnode));
        if (!nb) { p->why = "out of memory"; return -1; }
        p->nd = nb; p->ncap = nc;
    }
    x = &p->nd[p->nn];
    memset(x, 0, sizeof(*x));
    x->type = type; x->first = -1; x->next = -1;
    return (int32_t)p->nn++;
}
static int hex4(const char *s, unsigned *v) {
    int i;
    *v = 0;
    for (i = 0; i < 4; ++i) {
        const int c = (unsigned char)s[i];
        *v <<= 4;
        if (c >= '0' && c <= '9') *v |= (unsigned)(c - '0');
        else if (c >= 'a' && c <= 'f') *v |= (unsigned)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') *v |= (unsigned)(c - 'A' + 10);
        else return 0;
    }
    return 1;
}
/* decodes a string at p->i (the opening quote) into the pool */
static int jstring(jparser *p, size_t *off, size_t *len) {
    const size_t start = p->sl;
    ++p->i;
    for (;;) {
        unsigned char c;
        if (p->i >= p->n) { p->why = "unterminated string"; return 0; }
        c = (unsigned char)p->src[p->i++];
        if (c == '"') break;
        if (c < 0x20) { p->why = "control character in string"; return 0; }
        if (c != '\\') { p->str[p->sl++] = (char)c; continue; }
        if (p->i >= p->n) { p->why = "bad escape"; return 0; }
        c = (unsigned char)p->src[p->i++];
        switch (c) {
            case '"': case '\\': case '/': p->str[p->sl++] = (char)c; break;
            case 'b': p->str[p->sl++] = '\b'; break;
            case 'f': p->str[p->sl++] = '\f'; break;
            case 'n': p->str[p->sl++] = '\n'; break;
            case 'r': p->str[p->sl++] = '\r'; break;
            case 't': p->str[p->sl++] = '\t'; break;
            case 'u': {
                unsigned v, w;
                if (p->i + 4 > p->n || !hex4(p->src + p->i, &v)) { p->why = "bad \\u escape"; return 0; }
                p->i += 4;
                if (v >= 0xD800 && v <= 0xDBFF) {
                    if (p->i + 6 > p->n || p->src[p->i] != '\\' || p->src[p->i + 1] != 'u' || !hex4(p->src + p->i + 2, &w) || w < 0xDC00 || w > 0xDFFF) { p->why = "lone surrogate"; return 0; }
                    p->i += 6;
                    v = 0x10000 + ((v - 0xD800) << 10) + (w - 0xDC00);
                } else if (v >= 0xDC00 && v <= 0xDFFF) { p->why = "lone surrogate"; return 0; }
                if (v == 0) { p->why = "NUL in string"; return 0; }
                /* the UTF-8 form (<= 4 bytes) never exceeds the 6-12 escape bytes consumed: the pool cannot overflow */
                if (v < 0x80) p->str[p->sl++] = (char)v;
                else if (v < 0x800) { p->str[p->sl++] = (char)(0xC0 | (v >> 6)); p->str[p->sl++] = (char)(0x80 | (v & 0x3F)); }
                else if (v < 0x10000) { p->str[p->sl++] = (char)(0xE0 | (v >> 12)); p->str[p->sl++] = (char)(0x80 | ((v >> 6) & 0x3F)); p->str[p->sl++] = (char)(0x80 | (v & 0x3F)); }
                else { p->str[p->sl++] = (char)(0xF0 | (v >> 18)); p->str[p->sl++] = (char)(0x80 | ((v >> 12) & 0x3F)); p->str[p->sl++] = (char)(0x80 | ((v >> 6) & 0x3F)); p->str[p->sl++] = (char)(0x80 | (v & 0x3F)); }
                break;
            }
            default: p->why = "bad escape"; return 0;
        }
    }
    *off = start; *len = p->sl - start;
    p->str[p->sl++] = '\0';
    return 1;
}
typedef struct { const char *s; size_t n; } kref;
static int kref_cmp(const void *a, const void *b) {
    const kref *x = (const kref *)a, *y = (const kref *)b;
    const size_t m = x->n < y->n ? x->n : y->n;
    const int c = memcmp(x->s, y->s, m);
    return c ? c : (x->n < y->n ? -1 : x->n > y->n ? 1 : 0);
}
static int32_t jvalue(jparser *p, int depth);
static int32_t jcontainer(jparser *p, int depth, int obj) {
    const int32_t me = jnew(p, obj ? J_OBJ : J_ARR);
    int32_t last = -1;
    if (me < 0) return -1;
    if (depth > CAL_MAX_DEPTH) { p->why = "nesting too deep"; return -1; }
    ++p->i;
    jws(p);
    if (p->i < p->n && p->src[p->i] == (obj ? '}' : ']')) { ++p->i; return me; }
    for (;;) {
        size_t ko = 0, kl = 0;
        int32_t ch;
        jws(p);
        if (obj) {
            if (p->i >= p->n || p->src[p->i] != '"') { p->why = "expected object key"; return -1; }
            if (!jstring(p, &ko, &kl)) return -1;
            jws(p);
            if (p->i >= p->n || p->src[p->i] != ':') { p->why = "expected ':'"; return -1; }
            ++p->i;
        }
        ch = jvalue(p, depth + 1);
        if (ch < 0) return -1;
        p->nd[ch].k_off = ko; p->nd[ch].k_len = kl;
        if (last < 0) p->nd[me].first = ch; else p->nd[last].next = ch;
        last = ch; p->nd[me].count++;
        jws(p);
        if (p->i < p->n && p->src[p->i] == ',') { ++p->i; continue; }
        if (p->i < p->n && p->src[p->i] == (obj ? '}' : ']')) { ++p->i; break; }
        p->why = obj ? "expected ',' or '}'" : "expected ',' or ']'";
        return -1;
    }
    if (obj && p->nd[me].count > 1) { /* duplicate keys make a document ambiguous: reject */
        kref *ks = (kref *)malloc((size_t)p->nd[me].count * sizeof(kref));
        int32_t c, i = 0;
        if (!ks) { p->why = "out of memory"; return -1; }
        for (c = p->nd[me].first; c >= 0; c = p->nd[c].next) { ks[i].s = p->str + p->nd[c].k_off; ks[i].n = p->nd[c].k_len; ++i; }
        qsort(ks, (size_t)i, sizeof(kref), kref_cmp);
        for (c = 1; c < i; ++c) if (kref_cmp(&ks[c - 1], &ks[c]) == 0) { free(ks); p->why = "duplicate object key"; return -1; }
        free(ks);
    }
    return me;
}
static int32_t jvalue(jparser *p, int depth) {
    char c;
    jws(p);
    if (p->i >= p->n) { p->why = "unexpected end of input"; return -1; }
    c = p->src[p->i];
    if (c == '{') return jcontainer(p, depth, 1);
    if (c == '[') return jcontainer(p, depth, 0);
    if (c == '"') {
        const int32_t me = jnew(p, J_STR);
        size_t o, l;
        if (me < 0 || !jstring(p, &o, &l)) return -1;
        p->nd[me].s_off = o; p->nd[me].s_len = l;
        return me;
    }
    if (c == 't' && p->n - p->i >= 4 && memcmp(p->src + p->i, "true", 4) == 0) { p->i += 4; return jnew(p, J_TRUE); }
    if (c == 'f' && p->n - p->i >= 5 && memcmp(p->src + p->i, "false", 5) == 0) { p->i += 5; return jnew(p, J_FALSE); }
    if (c == 'n' && p->n - p->i >= 4 && memcmp(p->src + p->i, "null", 4) == 0) { p->i += 4; return jnew(p, J_NULL); }
    {
        int is_int;
        const size_t l = num_len(p->src + p->i, p->n - p->i, &is_int);
        int32_t me;
        double v;
        if (l == 0) { p->why = "invalid JSON value"; return -1; }
        if (!num_parse(p->src + p->i, l, &v, &is_int)) { p->why = "number out of range or too long"; return -1; }
        me = jnew(p, J_NUM);
        if (me < 0) return -1;
        p->nd[me].num = v; p->nd[me].is_int = is_int;
        p->i += l;
        return me;
    }
}
static void jfree(jparser *p) { free(p->nd); free(p->str); p->nd = NULL; p->str = NULL; }
static int jparse(jparser *p, const char *src, size_t n, char *err, size_t cap) {
    int32_t root;
    memset(p, 0, sizeof(*p));
    p->src = src; p->n = n;
    p->str = (char *)malloc(n + 1);
    if (!p->str) { cal_err(err, cap, "HYQ_E_MEMORY: JSON string pool"); return 0; }
    root = jvalue(p, 0);
    if (root >= 0) { jws(p); if (p->i != p->n) { p->why = "trailing characters after the JSON value"; root = -1; } }
    if (root != 0) {
        size_t line = 1, k;
        for (k = 0; k < p->i && k < n; ++k) if (src[k] == '\n') ++line;
        cal_err(err, cap, "HYQ_E_ARG: malformed JSON (%s) near line %lu", p->why ? p->why : "invalid", (unsigned long)line);
        jfree(p);
        return 0;
    }
    return 1;
}

/* member lookup; -1 if absent */
static int32_t jget(const jparser *p, int32_t obj, const char *key) {
    const size_t kl = strlen(key);
    int32_t c;
    if (obj < 0 || p->nd[obj].type != J_OBJ) return -1;
    for (c = p->nd[obj].first; c >= 0; c = p->nd[c].next)
        if (p->nd[c].k_len == kl && memcmp(p->str + p->nd[c].k_off, key, kl) == 0) return c;
    return -1;
}
static const char *jstr(const jparser *p, int32_t v) { return v >= 0 && p->nd[v].type == J_STR ? p->str + p->nd[v].s_off : NULL; }
static int jnum(const jparser *p, int32_t v, double *out) {
    if (v < 0 || p->nd[v].type != J_NUM) return 0;
    *out = p->nd[v].num;
    return 1;
}
static int jint(const jparser *p, int32_t v, int64_t lo, int64_t hi, int64_t *out) {
    if (v < 0 || p->nd[v].type != J_NUM || !p->nd[v].is_int) return 0;
    /* Trap #46: (double)INT64_MAX rounds up to 2^63, so a double-domain bound check cannot guard the cast.
       JSON integers are held as doubles: accept only |x| <= 2^53 (exact), cast, then compare as int64. */
    {
        const double x = p->nd[v].num;
        int64_t k;
        if (!(x >= -9007199254740992.0 && x <= 9007199254740992.0)) return 0;
        k = (int64_t)x;
        if (k < lo || k > hi) return 0;
        *out = k;
    }
    return 1;
}
static int ci_eq(const char *a, const char *b) {
    for (; *a && *b; ++a, ++b) if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
    return *a == *b;
}

/* ------------------------------------------------------------------ hardware builder */
typedef struct {
    hyq_hardware hw;
    double *freq, *T1, *T2, *T2s, *eps1, *t1, *ro_u, *ro_d, *eps2, *t2, *g1, *g2;
    int32_t *pairs;
    int32_t pcap;
    int32_t *edge; /* nqubits^2 directed-edge index (-1 absent): O(1) duplicate lookup */
} hwb;
static void hwb_free(hwb *h) {
    free(h->freq); free(h->T1); free(h->T2); free(h->T2s); free(h->eps1); free(h->t1); free(h->ro_u); free(h->ro_d);
    free(h->eps2); free(h->t2); free(h->g1); free(h->g2); free(h->pairs); free(h->edge);
    memset(h, 0, sizeof(*h));
}
static double *dalloc(size_t n) { return (double *)calloc(n ? n : 1, sizeof(double)); }
static int hwb_qubits(hwb *h, int32_t nq) {
    h->hw.nqubits = nq;
    h->freq = dalloc((size_t)nq); h->T1 = dalloc((size_t)nq); h->T2 = dalloc((size_t)nq); h->T2s = dalloc((size_t)nq);
    h->eps1 = dalloc((size_t)nq); h->t1 = dalloc((size_t)nq); h->ro_u = dalloc((size_t)nq); h->ro_d = dalloc((size_t)nq);
    h->edge = (int32_t *)malloc((size_t)nq * (size_t)nq * sizeof(int32_t));
    if (h->edge) { size_t i; for (i = 0; i < (size_t)nq * (size_t)nq; ++i) h->edge[i] = -1; }
    return h->freq && h->T1 && h->T2 && h->T2s && h->eps1 && h->t1 && h->ro_u && h->ro_d && h->edge;
}
/* append a directed pair (a, b < nqubits, not yet listed); returns its index, -1 on overflow / OOM */
static int32_t hwb_pair(hwb *h, int32_t a, int32_t b, double eps, double t2) {
    if (h->hw.npairs >= h->pcap) {
        const int32_t nc = h->pcap ? h->pcap * 2 : 64;
        int32_t *np_;
        double *ne, *nt;
        if (h->pcap >= CAL_MAX_PAIRS) return -1;
        np_ = (int32_t *)realloc(h->pairs, 2 * (size_t)nc * sizeof(int32_t));
        if (!np_) return -1;
        h->pairs = np_;
        ne = (double *)realloc(h->eps2, (size_t)nc * sizeof(double));
        if (!ne) return -1;
        h->eps2 = ne;
        nt = (double *)realloc(h->t2, (size_t)nc * sizeof(double));
        if (!nt) return -1;
        h->t2 = nt;
        h->pcap = nc;
    }
    h->pairs[2 * h->hw.npairs] = a; h->pairs[2 * h->hw.npairs + 1] = b;
    h->eps2[h->hw.npairs] = eps; h->t2[h->hw.npairs] = t2;
    h->edge[(size_t)a * (size_t)h->hw.nqubits + (size_t)b] = h->hw.npairs;
    return h->hw.npairs++;
}
static int32_t hwb_find(const hwb *h, int32_t a, int32_t b) {
    return h->edge[(size_t)a * (size_t)h->hw.nqubits + (size_t)b];
}
static void set_text(char *dst, size_t cap, const char *s) {
    size_t n = s ? strlen(s) : 0;
    if (n >= cap) n = cap - 1;
    if (n) memcpy(dst, s, n);
    dst[n] = '\0';
}
static hyq_cal_bundle *hwb_finish(hwb *h, int has_freq, int has_t2s, const hyq_cal_options *o, char *err, size_t cap) {
    hyq_cal_bundle *b;
    h->hw.freq_ghz = has_freq ? h->freq : NULL;
    h->hw.T1 = h->T1; h->hw.T2 = h->T2; h->hw.T2star = has_t2s ? h->T2s : NULL;
    h->hw.eps1 = h->eps1; h->hw.t1 = h->t1; h->hw.ro_u = h->ro_u; h->hw.ro_d = h->ro_d;
    h->hw.pairs = h->pairs; h->hw.eps2 = h->eps2; h->hw.t2 = h->t2;
    h->hw.gst_ptm1 = h->g1; h->hw.gst_ptm2 = h->g2;
    b = hyq_cal_from_hardware(&h->hw, o, err, cap);
    hwb_free(h);
    return b;
}

/* gate name -> hyq gate bit (-1 if ignored) */
static int gate_bit(const char *g, int *is_rz) {
    *is_rz = 0;
    if (ci_eq(g, "sx")) return HYQ_SX;
    if (ci_eq(g, "x")) return HYQ_X;
    if (ci_eq(g, "rz") || ci_eq(g, "u1")) { *is_rz = 1; return HYQ_RZ; }
    if (ci_eq(g, "u2") || ci_eq(g, "u3") || ci_eq(g, "u")) return HYQ_U3;
    if (ci_eq(g, "rx")) return HYQ_RX;
    if (ci_eq(g, "cx") || ci_eq(g, "cnot")) return HYQ_CX;
    if (ci_eq(g, "cz")) return HYQ_CZ;
    if (ci_eq(g, "ecr")) return HYQ_ECR;
    if (ci_eq(g, "rzz")) return HYQ_RZZ;
    if (ci_eq(g, "swap")) return HYQ_SWAP;
    return -1;
}
/* 1Q error source preference (lower is better), 99 if none */
static int pref1(const char *g) {
    if (ci_eq(g, "sx")) return 0;
    if (ci_eq(g, "x")) return 1;
    if (ci_eq(g, "u2")) return 2;
    if (ci_eq(g, "u3") || ci_eq(g, "u")) return 3;
    return 99;
}
/* 2Q error source preference */
static int pref2(const char *g) {
    if (ci_eq(g, "cx") || ci_eq(g, "cnot") || ci_eq(g, "ecr") || ci_eq(g, "cz")) return 0;
    if (ci_eq(g, "rzz")) return 1;
    return 99;
}
static int time_scale(const char *u, double *s) {
    if (!u) return 0;
    if (ci_eq(u, "s")) { *s = 1e6; return 1; }
    if (ci_eq(u, "ms")) { *s = 1e3; return 1; }
    if (ci_eq(u, "us") || strcmp(u, "\xC2\xB5s") == 0 || strcmp(u, "\xCE\xBCs") == 0) { *s = 1.0; return 1; }
    if (ci_eq(u, "ns")) { *s = 1e-3; return 1; }
    return 0;
}
static int freq_scale(const char *u, double *s) {
    if (!u) return 0;
    if (ci_eq(u, "GHz")) { *s = 1.0; return 1; }
    if (ci_eq(u, "MHz")) { *s = 1e-3; return 1; }
    if (ci_eq(u, "kHz")) { *s = 1e-6; return 1; }
    if (ci_eq(u, "Hz")) { *s = 1e-9; return 1; }
    return 0;
}

/* ------------------------------------------------------------------ (1) hyq canonical hardware.json */
static const char *const CANON_KEYS[21] = {"device_name", "calibration_timestamp", "native_gates", "native_mask", "nqubits",
    "npairs", "virtual_rz", "temperature_k", "freq_ghz", "T1", "T2", "T2star", "eps1", "t1", "ro_u", "ro_d", "pairs",
    "eps2", "t2", "gst_ptm1", "gst_ptm2"};
static const char *const GATE_NAMES[17] = {"H", "X", "Y", "Z", "S", "SDG", "SX", "RX", "RY", "RZ", "PRX", "U3", "CX",
    "CZ", "ECR", "SWAP", "RZZ"};

/* array of n numbers into out; kind 0 any finite, 1 > 0, 2 >= 0, 3 in [0, 1] */
static int jarray(const jparser *p, int32_t v, size_t n, double *out, int kind, const char *key, char *err, size_t cap) {
    int32_t c;
    size_t i = 0;
    if (v < 0 || p->nd[v].type != J_ARR) { cal_err(err, cap, "HYQ_E_ARG: hardware.json: %s must be an array", key); return 0; }
    if ((size_t)p->nd[v].count != n) { cal_err(err, cap, "HYQ_E_ARG: hardware.json: %s has %d entries, expected %lu", key, (int)p->nd[v].count, (unsigned long)n); return 0; }
    for (c = p->nd[v].first; c >= 0; c = p->nd[c].next, ++i) {
        double x;
        if (!jnum(p, c, &x)) { cal_err(err, cap, "HYQ_E_ARG: hardware.json: %s[%lu] must be a number", key, (unsigned long)i); return 0; }
        if ((kind == 1 && !(x > 0)) || (kind == 2 && !(x >= 0)) || (kind == 3 && !(x >= 0 && x <= 1))) {
            cal_err(err, cap, "HYQ_E_ARG: hardware.json: %s[%lu] = %g outside its physical range", key, (unsigned long)i, x); return 0;
        }
        out[i] = x;
    }
    return 1;
}
static hyq_cal_bundle *parse_canonical(const jparser *p, const hyq_cal_options *o, char *err, size_t cap) {
    hwb h;
    int32_t c, v;
    int64_t nq, np, vr = 0, m;
    uint32_t mask = 0;
    int have_mask = 0, have_gates = 0, i;
    const char *s;
    double t;
    memset(&h, 0, sizeof(h));
    for (c = p->nd[0].first; c >= 0; c = p->nd[c].next) {
        const char *k = p->str + p->nd[c].k_off;
        int ok = 0;
        for (i = 0; i < 21; ++i) if (strlen(CANON_KEYS[i]) == p->nd[c].k_len && memcmp(k, CANON_KEYS[i], p->nd[c].k_len) == 0) ok = 1;
        if (!ok) { cal_err(err, cap, "HYQ_E_ARG: hardware.json: unknown key '%.40s'", k); return NULL; }
    }
    {
        static const char *const req[13] = {"device_name", "calibration_timestamp", "nqubits", "npairs", "T1", "T2", "eps1", "t1", "ro_u", "ro_d", "pairs", "eps2", "t2"};
        for (i = 0; i < 13; ++i) if (jget(p, 0, req[i]) < 0) { cal_err(err, cap, "HYQ_E_ARG: hardware.json: missing key %s", req[i]); return NULL; }
    }
    if (!jint(p, jget(p, 0, "nqubits"), 1, CAL_MAX_QUBITS, &nq)) { cal_err(err, cap, "HYQ_E_ARG: hardware.json: nqubits must be an integer in [1, %d]", CAL_MAX_QUBITS); return NULL; }
    if (!jint(p, jget(p, 0, "npairs"), 0, CAL_MAX_PAIRS, &np)) { cal_err(err, cap, "HYQ_E_ARG: hardware.json: npairs must be an integer in [0, %d]", CAL_MAX_PAIRS); return NULL; }
    v = jget(p, 0, "native_gates");
    if (v >= 0) {
        if (p->nd[v].type != J_ARR) { cal_err(err, cap, "HYQ_E_ARG: hardware.json: native_gates must be an array"); return NULL; }
        for (c = p->nd[v].first; c >= 0; c = p->nd[c].next) {
            int found = -1;
            s = jstr(p, c);
            if (s) for (i = 0; i < 17; ++i) if (strcmp(s, GATE_NAMES[i]) == 0) found = i;
            if (found < 0) { cal_err(err, cap, "HYQ_E_ARG: hardware.json: native_gates has a non-native or unknown gate"); return NULL; }
            mask |= 1u << found;
        }
        have_gates = 1;
    }
    v = jget(p, 0, "native_mask");
    if (v >= 0) {
        if (!jint(p, v, 0, 4294967295LL, &m)) { cal_err(err, cap, "HYQ_E_ARG: hardware.json: native_mask must be an integer"); return NULL; }
        if ((uint64_t)m >> HYQ_PAULI_ROT) { cal_err(err, cap, "HYQ_E_ARG: hardware.json: native_mask sets bit 17 or above"); return NULL; }
        if (have_gates && (uint32_t)m != mask) { cal_err(err, cap, "HYQ_E_ARG: hardware.json: native_mask 0x%x disagrees with native_gates (0x%x)", (unsigned)m, (unsigned)mask); return NULL; }
        mask = (uint32_t)m; have_mask = 1;
    }
    if (!have_gates && !have_mask) { cal_err(err, cap, "HYQ_E_ARG: hardware.json: one of native_gates / native_mask is required"); return NULL; }
    if (mask == 0) { cal_err(err, cap, "HYQ_E_ARG: hardware.json: the native gate set is empty"); return NULL; }
    if (!hwb_qubits(&h, (int32_t)nq)) { hwb_free(&h); cal_err(err, cap, "HYQ_E_MEMORY"); return NULL; }
    h.hw.native_mask = mask;
    s = jstr(p, jget(p, 0, "device_name"));
    if (!s || strlen(s) > 63) { hwb_free(&h); cal_err(err, cap, "HYQ_E_ARG: hardware.json: device_name must be a string of <= 63 bytes"); return NULL; }
    set_text(h.hw.device_name, sizeof(h.hw.device_name), s);
    s = jstr(p, jget(p, 0, "calibration_timestamp"));
    if (!s || strlen(s) > 31) { hwb_free(&h); cal_err(err, cap, "HYQ_E_ARG: hardware.json: calibration_timestamp must be a string of <= 31 bytes"); return NULL; }
    set_text(h.hw.calibration_timestamp, sizeof(h.hw.calibration_timestamp), s);
    v = jget(p, 0, "virtual_rz");
    if (v >= 0 && !jint(p, v, 0, 1, &vr)) { hwb_free(&h); cal_err(err, cap, "HYQ_E_ARG: hardware.json: virtual_rz must be 0 or 1"); return NULL; }
    h.hw.virtual_rz = (int32_t)vr;
    v = jget(p, 0, "temperature_k");
    t = 0.0;
    if (v >= 0 && !jnum(p, v, &t)) { hwb_free(&h); cal_err(err, cap, "HYQ_E_ARG: hardware.json: temperature_k must be a number"); return NULL; }
    h.hw.temperature_k = t;
    {
        const struct { const char *k; double *dst; int kind; int opt; } qa[8] = {
            {"freq_ghz", h.freq, 2, 1}, {"T1", h.T1, 1, 0}, {"T2", h.T2, 1, 0}, {"T2star", h.T2s, 1, 1},
            {"eps1", h.eps1, 3, 0}, {"t1", h.t1, 2, 0}, {"ro_u", h.ro_u, 3, 0}, {"ro_d", h.ro_d, 3, 0}};
        int has[8] = {0};
        for (i = 0; i < 8; ++i) {
            v = jget(p, 0, qa[i].k);
            if (v < 0 || (qa[i].opt && p->nd[v].type == J_NULL)) continue;
            if (!jarray(p, v, (size_t)nq, qa[i].dst, qa[i].kind, qa[i].k, err, cap)) { hwb_free(&h); return NULL; }
            has[i] = 1;
        }
        h.pcap = (int32_t)(np ? np : 1);
        h.pairs = (int32_t *)calloc(2 * (size_t)h.pcap, sizeof(int32_t));
        h.eps2 = dalloc((size_t)h.pcap); h.t2 = dalloc((size_t)h.pcap);
        if (!h.pairs || !h.eps2 || !h.t2) { hwb_free(&h); cal_err(err, cap, "HYQ_E_MEMORY"); return NULL; }
        v = jget(p, 0, "pairs");
        if (p->nd[v].type != J_ARR || (int64_t)p->nd[v].count != 2 * np) { hwb_free(&h); cal_err(err, cap, "HYQ_E_ARG: hardware.json: pairs must be an array of 2*npairs integers"); return NULL; }
        i = 0;
        for (c = p->nd[v].first; c >= 0; c = p->nd[c].next, ++i) {
            int64_t x;
            if (!jint(p, c, 0, nq - 1, &x)) { hwb_free(&h); cal_err(err, cap, "HYQ_E_ARG: hardware.json: pairs[%d] must be an integer qubit index in [0, %d)", i, (int)nq); return NULL; }
            h.pairs[i] = (int32_t)x;
        }
        h.hw.npairs = (int32_t)np;
        if (!jarray(p, jget(p, 0, "eps2"), (size_t)np, h.eps2, 3, "eps2", err, cap) ||
            !jarray(p, jget(p, 0, "t2"), (size_t)np, h.t2, 2, "t2", err, cap)) { hwb_free(&h); return NULL; }
        v = jget(p, 0, "gst_ptm1");
        if (v >= 0 && p->nd[v].type != J_NULL) {
            h.g1 = dalloc(16 * (size_t)nq);
            if (!h.g1 || !jarray(p, v, 16 * (size_t)nq, h.g1, 0, "gst_ptm1", err, cap)) { if (!h.g1) cal_err(err, cap, "HYQ_E_MEMORY"); hwb_free(&h); return NULL; }
        }
        v = jget(p, 0, "gst_ptm2");
        if (v >= 0 && p->nd[v].type != J_NULL) {
            h.g2 = dalloc(256 * (size_t)np);
            if (!h.g2 || !jarray(p, v, 256 * (size_t)np, h.g2, 0, "gst_ptm2", err, cap)) { if (!h.g2) cal_err(err, cap, "HYQ_E_MEMORY"); hwb_free(&h); return NULL; }
        }
        return hwb_finish(&h, has[0], has[3], o, err, cap);
    }
}

/* ------------------------------------------------------------------ (2) IBM backend_properties JSON */
/* {name, value, unit} lookup inside an array of property objects */
static int32_t prop_find(const jparser *p, int32_t arr, const char *name) {
    int32_t c;
    for (c = p->nd[arr].first; c >= 0; c = p->nd[c].next) {
        const char *n = jstr(p, jget(p, c, "name"));
        if (n && strcmp(n, name) == 0) return c;
    }
    return -1;
}
static int prop_val(const jparser *p, int32_t prop, double *v) { return prop >= 0 && jnum(p, jget(p, prop, "value"), v); }
static hyq_cal_bundle *parse_ibm_props(const jparser *p, const hyq_cal_options *o, char *err, size_t cap) {
    hwb h;
    const int32_t qs = jget(p, 0, "qubits"), gs = jget(p, 0, "gates");
    int32_t nq = p->nd[qs].count, c, q, g;
    int has_freq = 1, *best1 = NULL, *bestp = NULL;
    int64_t *pend = NULL;                 /* error-less rzz pairs, resolved after the scan */
    int32_t npend = 0;
    const char *s;
    memset(&h, 0, sizeof(h));
    if (nq < 1 || nq > CAL_MAX_QUBITS) { cal_err(err, cap, "HYQ_E_ARG: backend_properties: %d qubits outside [1, %d]", (int)nq, CAL_MAX_QUBITS); return NULL; }
    if (!hwb_qubits(&h, nq) || !(best1 = (int *)malloc((size_t)nq * sizeof(int)))) { free(best1); hwb_free(&h); cal_err(err, cap, "HYQ_E_MEMORY"); return NULL; }
    s = jstr(p, jget(p, 0, "backend_name"));
    set_text(h.hw.device_name, sizeof(h.hw.device_name), s ? s : "ibm_backend");
    s = jstr(p, jget(p, 0, "last_update_date"));
    set_text(h.hw.calibration_timestamp, sizeof(h.hw.calibration_timestamp), s ? s : "unknown");
    for (q = 0, c = p->nd[qs].first; c >= 0; c = p->nd[c].next, ++q) {
        double v, sc, r01, r10;
        int32_t pr;
        int k;
        static const char *const tn[2] = {"T1", "T2"};
        if (p->nd[c].type != J_ARR) { cal_err(err, cap, "HYQ_E_ARG: backend_properties: qubits[%d] must be an array", (int)q); goto fail; }
        for (k = 0; k < 2; ++k) {
            pr = prop_find(p, c, tn[k]);
            if (!prop_val(p, pr, &v) || !time_scale(jstr(p, jget(p, pr, "unit")), &sc)) { cal_err(err, cap, "HYQ_E_ARG: backend_properties: Q%d %s missing or has an unknown time unit", (int)q, tn[k]); goto fail; }
            (k ? h.T2 : h.T1)[q] = v * sc;
        }
        h.T2s[q] = h.T2[q];
        pr = prop_find(p, c, "frequency");
        if (prop_val(p, pr, &v)) {
            if (!freq_scale(jstr(p, jget(p, pr, "unit")), &sc)) { cal_err(err, cap, "HYQ_E_ARG: backend_properties: Q%d frequency has an unknown unit", (int)q); goto fail; }
            h.freq[q] = v * sc;
        } else has_freq = 0;
        if (prop_val(p, prop_find(p, c, "prob_meas0_prep1"), &r01) && prop_val(p, prop_find(p, c, "prob_meas1_prep0"), &r10)) {
            h.ro_d[q] = r01; h.ro_u[q] = r10;
        } else if (prop_val(p, prop_find(p, c, "readout_error"), &v)) {
            h.ro_d[q] = v; h.ro_u[q] = v;
        } else { cal_err(err, cap, "HYQ_E_ARG: backend_properties: Q%d has no readout error", (int)q); goto fail; }
        best1[q] = 99;
    }
    if (gs < 0 || p->nd[gs].type != J_ARR) { cal_err(err, cap, "HYQ_E_ARG: backend_properties: gates must be an array"); goto fail; }
    /* 2Q preference per pair (parallel to h.pairs) */
    for (g = 0, c = p->nd[gs].first; c >= 0; c = p->nd[c].next, ++g) {
        const char *gn = jstr(p, jget(p, c, "gate"));
        const int32_t ql = jget(p, c, "qubits"), pa = jget(p, c, "parameters");
        int is_rz, bit, nql;
        int64_t qa = -1, qb = -1;
        double ge, gl = 0, sc;
        int32_t pe_, pl;
        if (!gn || ql < 0 || p->nd[ql].type != J_ARR || pa < 0 || p->nd[pa].type != J_ARR) { cal_err(err, cap, "HYQ_E_ARG: backend_properties: gates[%d] needs gate, qubits and parameters", (int)g); goto fail; }
        /* unknown gates (reset, delay, measure, 3Q ccx, ...) are ignored whatever their arity */
        bit = gate_bit(gn, &is_rz);
        if (bit < 0) continue;
        nql = p->nd[ql].count;
        if (nql < 1 || nql > 2 || !jint(p, p->nd[ql].first, 0, nq - 1, &qa) || (nql == 2 && !jint(p, p->nd[p->nd[ql].first].next, 0, nq - 1, &qb))) {
            cal_err(err, cap, "HYQ_E_ARG: backend_properties: gates[%d] (%s) has invalid qubits", (int)g, gn); goto fail;
        }
        h.hw.native_mask |= 1u << bit;
        if (is_rz) { h.hw.virtual_rz = 1; continue; }
        if (nql == 1 && pref1(gn) == 99) continue;            /* rx etc.: native but never an error source */
        if (nql == 2 && pref2(gn) == 99) continue;            /* swap etc. */
        pe_ = prop_find(p, pa, "gate_error"); pl = prop_find(p, pa, "gate_length");
        if (!prop_val(p, pe_, &ge)) {
            /* only the primary sources (sx; cx/ecr/cz) must carry an error; a fallback source (x/u2/u3; Heron's
               fractional rzz, often "value": null) without one is skipped. An rzz-only pair is checked below. */
            if ((nql == 1 ? pref1(gn) : pref2(gn)) == 0) { cal_err(err, cap, "HYQ_E_ARG: backend_properties: gates[%d] (%s) lacks gate_error", (int)g, gn); goto fail; }
            if (nql == 2) {
                int64_t *np_ = (int64_t *)realloc(pend, (size_t)(npend + 1) * 2 * sizeof(int64_t));
                if (!np_) { cal_err(err, cap, "HYQ_E_MEMORY"); goto fail; }
                pend = np_; pend[2 * npend] = qa; pend[2 * npend + 1] = qb; ++npend;
            }
            continue;
        }
        if (pl >= 0) {
            if (!prop_val(p, pl, &gl) || !time_scale(jstr(p, jget(p, pl, "unit")), &sc)) { cal_err(err, cap, "HYQ_E_ARG: backend_properties: gates[%d] (%s) gate_length has an unknown unit", (int)g, gn); goto fail; }
            gl *= sc;
        }
        if (nql == 1) {
            const int pr = pref1(gn);
            if (pr < best1[qa]) { best1[qa] = pr; h.eps1[qa] = ge; h.t1[qa] = gl; }
        } else {
            const int pr = pref2(gn);
            int32_t e;
            if (pr == 99) continue;
            e = hwb_find(&h, (int32_t)qa, (int32_t)qb);
            if (e < 0) {
                int *nb;
                e = hwb_pair(&h, (int32_t)qa, (int32_t)qb, ge, gl);
                if (e < 0) { cal_err(err, cap, "HYQ_E_MEMORY: pair table"); goto fail; }
                nb = (int *)realloc(bestp, (size_t)h.pcap * sizeof(int));
                if (!nb) { cal_err(err, cap, "HYQ_E_MEMORY"); goto fail; }
                bestp = nb; bestp[e] = pr;
            } else if (pr < bestp[e]) { bestp[e] = pr; h.eps2[e] = ge; h.t2[e] = gl; }
        }
    }
    for (q = 0; q < nq; ++q) if (best1[q] == 99) { cal_err(err, cap, "HYQ_E_ARG: backend_properties: Q%d has no sx/x/u2/u3 gate error", (int)q); goto fail; }
    for (g = 0; g < npend; ++g) if (hwb_find(&h, (int32_t)pend[2 * g], (int32_t)pend[2 * g + 1]) < 0) {
        cal_err(err, cap, "HYQ_E_ARG: backend_properties: pair (%d,%d) has only an rzz entry without gate_error", (int)pend[2 * g], (int)pend[2 * g + 1]); goto fail;
    }
    free(best1); free(bestp); free(pend);
    return hwb_finish(&h, has_freq, 1, o, err, cap);
fail:
    free(best1); free(bestp); free(pend); hwb_free(&h);
    return NULL;
}

/* ------------------------------------------------------------------ (3) Qiskit v2 Target JSON */
/* "(0, 1)", "(0,)", "0,1", "[0, 1]", "0" -> up to 2 indices; returns arity or 0 */
static int parse_qkey(const char *k, int32_t nq, int32_t *q) {
    int n = 0;
    const char *s = k;
    while (*s == ' ' || *s == '(' || *s == '[') ++s;
    for (;;) {
        long v = 0;
        int digits = 0;
        while (*s == ' ') ++s;
        if (*s == ')' || *s == ']' || *s == '\0') break;
        while (*s >= '0' && *s <= '9') { if (v > 100000) return 0; v = v * 10 + (*s - '0'); ++s; ++digits; }
        if (!digits || v >= nq || n >= 2) return 0;
        q[n++] = (int32_t)v;
        while (*s == ' ') ++s;
        if (*s == ',') { ++s; continue; }
        if (*s == ')' || *s == ']' || *s == '\0') break;
        return 0;
    }
    while (*s == ')' || *s == ']' || *s == ' ') ++s;
    return *s == '\0' ? n : 0;
}
static hyq_cal_bundle *parse_target(const jparser *p, const hyq_cal_options *o, char *err, size_t cap) {
    hwb h;
    const int32_t qp = jget(p, 0, "qubit_properties");
    int32_t gm = jget(p, 0, "instructions"), nq, c, q, *seen1 = NULL, *seenm = NULL;
    int has_freq = 1, pass;
    int64_t nqk;
    const char *s;
    memset(&h, 0, sizeof(h));
    if (p->nd[qp].type != J_ARR) { cal_err(err, cap, "HYQ_E_ARG: Target: qubit_properties must be an array"); return NULL; }
    nq = p->nd[qp].count;
    if (nq < 1 || nq > CAL_MAX_QUBITS) { cal_err(err, cap, "HYQ_E_ARG: Target: %d qubits outside [1, %d]", (int)nq, CAL_MAX_QUBITS); return NULL; }
    if (jget(p, 0, "num_qubits") >= 0 && (!jint(p, jget(p, 0, "num_qubits"), 1, CAL_MAX_QUBITS, &nqk) || nqk != nq)) { cal_err(err, cap, "HYQ_E_ARG: Target: num_qubits disagrees with qubit_properties"); return NULL; }
    if (gm < 0) gm = jget(p, 0, "gate_map");
    if (gm < 0) gm = 0; /* gate maps directly at the top level */
    if (p->nd[gm].type != J_OBJ) { cal_err(err, cap, "HYQ_E_ARG: Target: instructions must be an object of gate maps"); return NULL; }
    if (!hwb_qubits(&h, nq) || !(seen1 = (int32_t *)calloc((size_t)nq, sizeof(int32_t))) || !(seenm = (int32_t *)calloc((size_t)nq, sizeof(int32_t)))) {
        free(seen1); free(seenm); hwb_free(&h); cal_err(err, cap, "HYQ_E_MEMORY"); return NULL;
    }
    s = jstr(p, jget(p, 0, "name"));
    if (!s) s = jstr(p, jget(p, 0, "backend_name"));
    set_text(h.hw.device_name, sizeof(h.hw.device_name), s ? s : "qiskit_target");
    s = jstr(p, jget(p, 0, "calibration_timestamp"));
    if (!s) s = jstr(p, jget(p, 0, "last_update_date"));
    set_text(h.hw.calibration_timestamp, sizeof(h.hw.calibration_timestamp), s ? s : "unknown");
    for (q = 0, c = p->nd[qp].first; c >= 0; c = p->nd[c].next, ++q) {
        double t1v, t2v, f;
        if (!jnum(p, jget(p, c, "t1"), &t1v) || !jnum(p, jget(p, c, "t2"), &t2v)) { cal_err(err, cap, "HYQ_E_ARG: Target: Q%d qubit_properties needs numeric t1 and t2 (seconds)", (int)q); goto fail; }
        h.T1[q] = t1v * 1e6; h.T2[q] = t2v * 1e6; h.T2s[q] = h.T2[q];
        if (jnum(p, jget(p, c, "frequency"), &f)) h.freq[q] = f * 1e-9; else has_freq = 0;
    }
    /* pass 0: 1Q + measure; pass 1: preferred 2Q gates; pass 2: rzz fallback */
    for (pass = 0; pass < 3; ++pass) {
        int32_t g;
        for (g = p->nd[gm].first; g >= 0; g = p->nd[g].next) {
            const char *gn = p->str + p->nd[g].k_off;
            int is_rz, bit = gate_bit(gn, &is_rz), meas = ci_eq(gn, "measure");
            int32_t e;
            if (bit < 0 && !meas) continue;
            if (p->nd[g].type != J_OBJ) { if (gm == 0) continue; cal_err(err, cap, "HYQ_E_ARG: Target: gate map '%.20s' must be an object", gn); goto fail; }
            if (pass == 0 && bit >= 0) { h.hw.native_mask |= 1u << bit; if (is_rz) h.hw.virtual_rz = 1; }
            if (pass == 0 && !meas && pref1(gn) == 99) continue;
            if (pass == 1 && pref2(gn) != 0) continue;
            if (pass == 2 && pref2(gn) != 1) continue;
            for (e = p->nd[g].first; e >= 0; e = p->nd[e].next) {
                int32_t qq[2];
                const int ar = parse_qkey(p->str + p->nd[e].k_off, nq, qq);
                double er = 0, du = 0;
                if (ar == 0) { cal_err(err, cap, "HYQ_E_ARG: Target: gate '%.20s' has a bad qubit key '%.20s'", gn, p->str + p->nd[e].k_off); goto fail; }
                if (p->nd[e].type == J_NULL) continue;
                if (pass == 0 && ar != 1) { cal_err(err, cap, "HYQ_E_ARG: Target: 1Q gate '%.20s' keyed by a pair", gn); goto fail; }
                if (pass > 0 && ar != 2) { cal_err(err, cap, "HYQ_E_ARG: Target: 2Q gate '%.20s' keyed by one qubit", gn); goto fail; }
                if (pass > 0 && hwb_find(&h, qq[0], qq[1]) >= 0) continue;   /* rzz on a cz/ecr/cx-calibrated pair */
                if (p->nd[e].type != J_OBJ) { cal_err(err, cap, "HYQ_E_ARG: Target: gate '%.20s' %.20s must be an object or null", gn, p->str + p->nd[e].k_off); goto fail; }
                if (!jnum(p, jget(p, e, "error"), &er)) {
                    /* fallback sources (x, u2/u3) may omit the error ("error": null); sx, measure and 2Q gates may not */
                    if (pass == 0 && !meas && pref1(gn) > 0) continue;
                    cal_err(err, cap, "HYQ_E_ARG: Target: gate '%.20s' %.20s needs a numeric error", gn, p->str + p->nd[e].k_off); goto fail;
                }
                if (jget(p, e, "duration") >= 0 && p->nd[jget(p, e, "duration")].type != J_NULL && !jnum(p, jget(p, e, "duration"), &du)) { cal_err(err, cap, "HYQ_E_ARG: Target: gate '%.20s' duration must be a number", gn); goto fail; }
                du *= 1e6;
                if (pass == 0) {
                    if (ar != 1) { cal_err(err, cap, "HYQ_E_ARG: Target: 1Q gate '%.20s' keyed by a pair", gn); goto fail; }
                    if (meas) { h.ro_u[qq[0]] = er; h.ro_d[qq[0]] = er; seenm[qq[0]] = 1; }
                    else if (!seen1[qq[0]] || pref1(gn) < seen1[qq[0]] - 1) { h.eps1[qq[0]] = er; h.t1[qq[0]] = du; seen1[qq[0]] = pref1(gn) + 1; }
                } else {
                    if (ar != 2) { cal_err(err, cap, "HYQ_E_ARG: Target: 2Q gate '%.20s' keyed by one qubit", gn); goto fail; }
                    if (hwb_find(&h, qq[0], qq[1]) >= 0) continue;
                    if (hwb_pair(&h, qq[0], qq[1], er, du) < 0) { cal_err(err, cap, "HYQ_E_MEMORY: pair table"); goto fail; }
                }
            }
        }
    }
    for (q = 0; q < nq; ++q) {
        if (!seen1[q]) { cal_err(err, cap, "HYQ_E_ARG: Target: Q%d has no sx/x gate error", (int)q); goto fail; }
        if (!seenm[q]) { cal_err(err, cap, "HYQ_E_ARG: Target: Q%d has no measure error", (int)q); goto fail; }
    }
    free(seen1); free(seenm);
    return hwb_finish(&h, has_freq, 1, o, err, cap);
fail:
    free(seen1); free(seenm); hwb_free(&h);
    return NULL;
}

/* ------------------------------------------------------------------ (4) IBM Quantum dashboard CSV */
enum { C_IGN, C_QUBIT, C_T1, C_T2, C_FREQ, C_RO, C_P01, C_P10, C_SX, C_X, C_RZ, C_2Q, C_2QRZZ, C_DUR2, C_DUR1 };
typedef struct { int kind; double scale; int gate; } ccol;

/* lowercase copy with spaces removed */
static void norm_header(const char *s, size_t n, char *out, size_t cap) {
    size_t j = 0, i;
    for (i = 0; i < n && j + 1 < cap; ++i) {
        const unsigned char c = (unsigned char)s[i];
        if (c == ' ' || c == '\t' || c == '"') continue;
        out[j++] = (char)tolower(c);
    }
    out[j] = '\0';
}
/* gate-length column unit -> microseconds; the dashboard default is ns */
static double dur_scale(const char *h) {
    if (strstr(h, "(us)") || strstr(h, "(\xC2\xB5s)") || strstr(h, "(\xCE\xBCs)")) return 1.0;
    if (strstr(h, "(ms)")) return 1e3;
    if (strstr(h, "(s)")) return 1e6;
    return 1e-3;
}
static ccol classify(const char *h) {
    ccol c;
    c.kind = C_IGN; c.scale = 1.0; c.gate = -1;
    if (strcmp(h, "qubit") == 0) { c.kind = C_QUBIT; return c; }
    if (strncmp(h, "t1", 2) == 0 || strncmp(h, "t2", 2) == 0) {
        c.kind = h[1] == '1' ? C_T1 : C_T2;
        if (strstr(h, "(ms)")) c.scale = 1e3; else if (strstr(h, "(ns)")) c.scale = 1e-3; else if (strstr(h, "(s)")) c.scale = 1e6;
        return c;
    }
    if (strncmp(h, "frequency", 9) == 0) {
        c.kind = C_FREQ;
        if (strstr(h, "(mhz)")) c.scale = 1e-3; else if (strstr(h, "(khz)")) c.scale = 1e-6; else if (strstr(h, "(hz)")) c.scale = 1e-9;
        return c;
    }
    if (strstr(h, "probmeas0prep1")) { c.kind = C_P01; return c; }
    if (strstr(h, "probmeas1prep0")) { c.kind = C_P10; return c; }
    if (strstr(h, "readoutassignmenterror") || strcmp(h, "readouterror") == 0) { c.kind = C_RO; return c; }
    if (strstr(h, "error")) {
        if (strstr(h, "(sx)") || strncmp(h, "sxerror", 7) == 0 || strncmp(h, "single-qubit", 12) == 0 || strstr(h, "\xE2\x88\x9ax")) { c.kind = C_SX; c.gate = HYQ_SX; return c; }
        if (strstr(h, "pauli-x") || strncmp(h, "xerror", 6) == 0 || strstr(h, "(x)")) { c.kind = C_X; c.gate = HYQ_X; return c; }
        if (strstr(h, "(rz)") || strncmp(h, "rzerror", 7) == 0) { c.kind = C_RZ; c.gate = HYQ_RZ; return c; }
        if (strncmp(h, "cnot", 4) == 0 || strncmp(h, "cxerror", 7) == 0) { c.kind = C_2Q; c.gate = HYQ_CX; return c; }
        if (strncmp(h, "ecr", 3) == 0) { c.kind = C_2Q; c.gate = HYQ_ECR; return c; }
        if (strncmp(h, "czerror", 7) == 0) { c.kind = C_2Q; c.gate = HYQ_CZ; return c; }
        if (strncmp(h, "rzzerror", 8) == 0) { c.kind = C_2QRZZ; c.gate = HYQ_RZZ; return c; }
        return c;
    }
    if (strstr(h, "single-qubitgatelength") || strstr(h, "single-qubitgatetime") || strstr(h, "sxgatelength") || strstr(h, "1qgatelength")) {
        c.kind = C_DUR1; c.scale = dur_scale(h); return c;
    }
    if (strncmp(h, "gatetime", 8) == 0 || strncmp(h, "gatelength", 10) == 0 || strstr(h, "2qgatelength") || strstr(h, "two-qubitgatelength")) {
        c.kind = C_DUR2; c.scale = dur_scale(h); return c;
    }
    return c;
}
/* split one CSV record (RFC 4180 quoting) into fields; returns field count or -1 */
typedef struct { const char *s; size_t n; } fld;
static int csv_record(const char *src, size_t n, size_t *pos, fld *f, int maxf, char *qbuf, size_t *qlen) {
    int k = 0;
    size_t i = *pos;
    for (;;) {
        if (k >= maxf) return -1;
        if (i < n && src[i] == '"') {
            const size_t start = *qlen;
            ++i;
            for (;;) {
                if (i >= n) return -1;
                if (src[i] == '"') { if (i + 1 < n && src[i + 1] == '"') { qbuf[(*qlen)++] = '"'; i += 2; continue; } ++i; break; }
                qbuf[(*qlen)++] = src[i++];
            }
            f[k].s = qbuf + start; f[k].n = *qlen - start; ++k;
            if (i < n && src[i] != ',' && src[i] != '\n' && src[i] != '\r') return -1;
        } else {
            const size_t start = i;
            while (i < n && src[i] != ',' && src[i] != '\n' && src[i] != '\r') { if (src[i] == '"') return -1; ++i; }
            f[k].s = src + start; f[k].n = i - start; ++k;
        }
        if (i < n && src[i] == ',') { ++i; continue; }
        if (i < n && src[i] == '\r') ++i;
        if (i < n && src[i] == '\n') ++i;
        break;
    }
    *pos = i;
    return k;
}
static void trim(fld *f) {
    while (f->n && (f->s[0] == ' ' || f->s[0] == '\t')) { ++f->s; --f->n; }
    while (f->n && (f->s[f->n - 1] == ' ' || f->s[f->n - 1] == '\t')) --f->n;
}
static int fnum(fld f, double *v) { int ii; trim(&f); return num_parse(f.s, f.n, v, &ii); }
/* "0_1:0.004;1_2:0.005" or "0-1:0.004" -> callback per (a, b, value) */
typedef struct { int32_t a, b; double v; } pv;
static int parse_pair_cell(fld f, int32_t nq, pv *out, int maxn) {
    size_t i = 0;
    int k = 0;
    trim(&f);
    if (f.n == 0) return 0;
    while (i < f.n) {
        long a = 0, b = 0;
        size_t st;
        int da = 0, db = 0, ii;
        double v;
        while (i < f.n && f.s[i] == ' ') ++i;
        while (i < f.n && f.s[i] >= '0' && f.s[i] <= '9') { if (a > 100000) return -1; a = a * 10 + (f.s[i++] - '0'); ++da; }
        if (!da || i >= f.n || (f.s[i] != '_' && f.s[i] != '-')) return -1;
        ++i;
        while (i < f.n && f.s[i] >= '0' && f.s[i] <= '9') { if (b > 100000) return -1; b = b * 10 + (f.s[i++] - '0'); ++db; }
        if (!db || i >= f.n || f.s[i] != ':' || a >= nq || b >= nq || k >= maxn) return -1;
        ++i;
        while (i < f.n && (f.s[i] == ' ' || f.s[i] == '\t')) ++i;   /* "0_1: 0.004" */
        st = i;
        while (i < f.n && f.s[i] != ';') ++i;
        { size_t e = i; while (e > st && f.s[e - 1] == ' ') --e; if (!num_parse(f.s + st, e - st, &v, &ii)) return -1; }
        out[k].a = (int32_t)a; out[k].b = (int32_t)b; out[k].v = v; ++k;
        if (i < f.n) ++i;
    }
    return k;
}
static hyq_cal_bundle *parse_csv(const char *src, size_t n, const char *path, const hyq_cal_options *o, char *err, size_t cap) {
    enum { MAXF = 64 };
    fld f[MAXF];
    ccol col[MAXF];
    char *qbuf = (char *)malloc(n + 1);
    size_t pos = 0, qlen = 0;
    int nf, i, row = 0, has[16] = {0};
    int32_t nq = 0, q, *seen = NULL;
    hwb h;
    pv *cell = NULL;
    memset(&h, 0, sizeof(h));
    if (!qbuf) { cal_err(err, cap, "HYQ_E_MEMORY"); return NULL; }
    if (n >= 3 && (unsigned char)src[0] == 0xEF && (unsigned char)src[1] == 0xBB && (unsigned char)src[2] == 0xBF) pos = 3;
    nf = csv_record(src, n, &pos, f, MAXF, qbuf, &qlen);
    if (nf < 2) { free(qbuf); cal_err(err, cap, "HYQ_E_ARG: CSV: header row missing or has more than %d columns", MAXF); return NULL; }
    for (i = 0; i < nf; ++i) {
        char hn[128];
        norm_header(f[i].s, f[i].n, hn, sizeof(hn));
        col[i] = classify(hn);
        if (col[i].kind != C_IGN && col[i].kind != C_2Q && has[col[i].kind]) { free(qbuf); cal_err(err, cap, "HYQ_E_ARG: CSV: duplicate column '%s'", hn); return NULL; }
        has[col[i].kind]++;
    }
    if (!has[C_QUBIT] || !has[C_T1] || !has[C_T2] || !(has[C_SX] || has[C_X]) || !(has[C_RO] || (has[C_P01] && has[C_P10]))) {
        free(qbuf); cal_err(err, cap, "HYQ_E_ARG: CSV: needs Qubit, T1, T2, a 1Q (sx or x) error and readout columns"); return NULL;
    }
    /* count data rows first (bounded by the qubit limit) */
    {
        size_t p2 = pos;
        size_t ql2 = qlen;
        while (p2 < n) {
            int k;
            while (p2 < n && (src[p2] == '\r' || src[p2] == '\n')) ++p2;
            if (p2 >= n) break;
            k = csv_record(src, n, &p2, f, MAXF, qbuf, &ql2);
            if (k != nf) { free(qbuf); cal_err(err, cap, "HYQ_E_ARG: CSV: data row %d has %d fields, expected %d", nq + 1, k, nf); return NULL; }
            if (++nq > CAL_MAX_QUBITS) { free(qbuf); cal_err(err, cap, "HYQ_E_ARG: CSV: more than %d qubit rows", CAL_MAX_QUBITS); return NULL; }
        }
    }
    if (nq < 1) { free(qbuf); cal_err(err, cap, "HYQ_E_ARG: CSV: no data rows"); return NULL; }
    cell = (pv *)malloc(4096 * sizeof(pv));
    seen = (int32_t *)calloc((size_t)nq, sizeof(int32_t));
    if (!cell || !seen || !hwb_qubits(&h, nq)) { cal_err(err, cap, "HYQ_E_MEMORY"); goto fail; }
    for (i = 0; i < nf; ++i) if (col[i].gate >= 0) h.hw.native_mask |= 1u << col[i].gate;
    if (has[C_RZ]) h.hw.virtual_rz = 1;
    h.hw.native_mask |= 1u << HYQ_RZ; h.hw.virtual_rz = 1; /* IBM dashboards always expose virtual RZ */
    {
        const char *b = strrchr(path, '/');
        char nm[64];
        size_t l;
        b = b ? b + 1 : path;
        l = strlen(b);
        if (l > 4 && ci_eq(b + l - 4, ".csv")) l -= 4;
        if (l > 63) l = 63;
        memcpy(nm, b, l); nm[l] = '\0';
        set_text(h.hw.device_name, sizeof(h.hw.device_name), nm);
        set_text(h.hw.calibration_timestamp, sizeof(h.hw.calibration_timestamp), "unknown");
    }
    while (pos < n) {
        int32_t qi = -1;
        double vals[16] = {0};
        int got[16] = {0};
        while (pos < n && (src[pos] == '\r' || src[pos] == '\n')) ++pos;
        if (pos >= n) break;
        ++row;
        nf = csv_record(src, n, &pos, f, MAXF, qbuf, &qlen);
        for (i = 0; i < nf; ++i) {
            double v;
            const int k = col[i].kind;
            if (k == C_IGN || k == C_2Q || k == C_2QRZZ || k == C_DUR2) continue;
            if (!fnum(f[i], &v)) {
                fld t = f[i]; trim(&t);
                if (t.n == 0 && (k == C_FREQ || k == C_RZ || k == C_DUR1 || k == C_X || (k == C_RO && has[C_P01]))) continue;
                cal_err(err, cap, "HYQ_E_ARG: CSV: row %d column %d is not a finite number", row, i + 1); goto fail;
            }
            if (k == C_QUBIT) {
                if (!(v >= 0 && v < nq && v == floor(v))) { cal_err(err, cap, "HYQ_E_ARG: CSV: row %d qubit index %g outside [0, %d)", row, v, (int)nq); goto fail; }
                qi = (int32_t)v;
            } else { vals[k] = v * col[i].scale; got[k] = 1; }
        }
        if (qi < 0 || seen[qi]) { cal_err(err, cap, "HYQ_E_ARG: CSV: row %d qubit index missing or repeated", row); goto fail; }
        seen[qi] = 1;
        h.T1[qi] = vals[C_T1]; h.T2[qi] = vals[C_T2]; h.T2s[qi] = vals[C_T2];
        h.freq[qi] = vals[C_FREQ];
        if (!got[C_FREQ]) has[C_FREQ] = 0;
        if (got[C_P01] && got[C_P10]) { h.ro_d[qi] = vals[C_P01]; h.ro_u[qi] = vals[C_P10]; }
        else if (got[C_RO]) { h.ro_d[qi] = vals[C_RO]; h.ro_u[qi] = vals[C_RO]; }
        else { cal_err(err, cap, "HYQ_E_ARG: CSV: row %d has no readout error", row); goto fail; }
        if (got[C_SX]) h.eps1[qi] = vals[C_SX];
        else if (got[C_X]) h.eps1[qi] = vals[C_X];
        else { cal_err(err, cap, "HYQ_E_ARG: CSV: row %d has no 1Q gate error", row); goto fail; }
        h.t1[qi] = got[C_DUR1] ? vals[C_DUR1] : 0.0;
        /* 2Q cells: preferred gates first, rzz only for pairs not yet listed; durations matched afterwards */
        {
            int pass;
            for (pass = 0; pass < 2; ++pass) for (i = 0; i < nf; ++i) {
                const int k = col[i].kind;
                int m, j;
                if ((pass == 0 && k != C_2Q) || (pass == 1 && k != C_2QRZZ)) continue;
                m = parse_pair_cell(f[i], nq, cell, 4096);
                if (m < 0) { cal_err(err, cap, "HYQ_E_ARG: CSV: row %d column %d has a malformed pair list", row, i + 1); goto fail; }
                for (j = 0; j < m; ++j) {
                    if (hwb_find(&h, cell[j].a, cell[j].b) >= 0) continue;
                    if (hwb_pair(&h, cell[j].a, cell[j].b, cell[j].v, 0.0) < 0) { cal_err(err, cap, "HYQ_E_MEMORY: pair table"); goto fail; }
                }
            }
            for (i = 0; i < nf; ++i) {
                int m, j;
                if (col[i].kind != C_DUR2) continue;
                m = parse_pair_cell(f[i], nq, cell, 4096);
                if (m < 0) { cal_err(err, cap, "HYQ_E_ARG: CSV: row %d column %d has a malformed pair list", row, i + 1); goto fail; }
                for (j = 0; j < m; ++j) {
                    const int32_t e = hwb_find(&h, cell[j].a, cell[j].b);
                    if (e >= 0) h.t2[e] = cell[j].v * col[i].scale;
                }
            }
        }
    }
    for (q = 0; q < nq; ++q) if (!seen[q]) { cal_err(err, cap, "HYQ_E_ARG: CSV: qubit %d has no row", (int)q); goto fail; }
    free(qbuf); free(cell); free(seen);
    return hwb_finish(&h, has[C_FREQ] > 0, 1, o, err, cap);
fail:
    free(qbuf); free(cell); free(seen); hwb_free(&h);
    return NULL;
}

/* ------------------------------------------------------------------ internal JSON API (cache manifest) */
struct cal_json { jparser p; };
cal_json *cal_json_parse(const char *src, size_t n, char *err, size_t cap) {
    cal_json *j = (cal_json *)malloc(sizeof(*j));
    if (!j) { cal_err(err, cap, "HYQ_E_MEMORY"); return NULL; }
    if (!jparse(&j->p, src, n, err, cap)) { free(j); return NULL; }
    if (j->p.nd[0].type != J_OBJ) { cal_json_free(j); cal_err(err, cap, "HYQ_E_ARG: manifest top level must be an object"); return NULL; }
    return j;
}
void cal_json_free(cal_json *j) { if (j) { jfree(&j->p); free(j); } }
static int32_t jobj(const cal_json *j, const char *obj) { return obj ? jget(&j->p, 0, obj) : 0; }
int cal_json_int(const cal_json *j, const char *obj, const char *key, int64_t lo, int64_t hi, int64_t *out) {
    return jint(&j->p, jget(&j->p, jobj(j, obj), key), lo, hi, out);
}
int cal_json_num(const cal_json *j, const char *obj, const char *key, double *out) {
    return jnum(&j->p, jget(&j->p, jobj(j, obj), key), out);
}
const char *cal_json_str(const cal_json *j, const char *obj, const char *key) { return jstr(&j->p, jget(&j->p, jobj(j, obj), key)); }
int cal_json_int_array(const cal_json *j, const char *key, int64_t lo, int64_t hi, int64_t *out, int maxn) {
    const int32_t v = jget(&j->p, 0, key);
    int32_t c;
    int k = 0;
    if (v < 0 || j->p.nd[v].type != J_ARR || j->p.nd[v].count > maxn) return -1;
    for (c = j->p.nd[v].first; c >= 0; c = j->p.nd[c].next) if (!jint(&j->p, c, lo, hi, &out[k++])) return -1;
    return k;
}
int cal_json_str_array(const cal_json *j, const char *key, const char **out, int maxn) {
    const int32_t v = jget(&j->p, 0, key);
    int32_t c;
    int k = 0;
    if (v < 0 || j->p.nd[v].type != J_ARR || j->p.nd[v].count > maxn) return -1;
    for (c = j->p.nd[v].first; c >= 0; c = j->p.nd[c].next) if (!(out[k++] = jstr(&j->p, c))) return -1;
    return k;
}

/* ------------------------------------------------------------------ dispatcher */
hyq_cal_bundle *hyq_cal_parse_file(const char *path, const hyq_cal_options *opts, char *err, size_t cap) {
    size_t n = 0, i = 0;
    char *src;
    hyq_cal_bundle *b = NULL;
    hyq_cal_options o;
    if (err && cap) err[0] = '\0';
    if (!opts) hyq_cal_options_init(&o); else o = *opts;
    if (!cal_check_options(&o, err, cap)) return NULL;
    src = cal_read_file(path, CAL_MAX_FILE, &n, err, cap);
    if (!src) return NULL;
    if (memchr(src, '\0', n)) { free(src); cal_err(err, cap, "HYQ_E_ARG: %s contains NUL bytes", path); return NULL; }
    if (n >= 3 && (unsigned char)src[0] == 0xEF && (unsigned char)src[1] == 0xBB && (unsigned char)src[2] == 0xBF) i = 3;
    while (i < n && isspace((unsigned char)src[i])) ++i;
    if (i < n && src[i] == '{') {
        jparser p;
        if (jparse(&p, src + i, n - i, err, cap)) {
            if (jget(&p, 0, "qubit_properties") >= 0) b = parse_target(&p, &o, err, cap);
            else if (jget(&p, 0, "qubits") >= 0 && p.nd[jget(&p, 0, "qubits")].type == J_ARR && jget(&p, 0, "gates") >= 0) b = parse_ibm_props(&p, &o, err, cap);
            else if (jget(&p, 0, "nqubits") >= 0) b = parse_canonical(&p, &o, err, cap);
            else cal_err(err, cap, "HYQ_E_ARG: %s: unrecognized JSON calibration format (need nqubits, qubits+gates or qubit_properties)", path);
            jfree(&p);
        }
    } else if (i < n) {
        b = parse_csv(src, n, path, &o, err, cap);
    } else cal_err(err, cap, "HYQ_E_ARG: %s is empty", path);
    free(src);
    return b;
}
