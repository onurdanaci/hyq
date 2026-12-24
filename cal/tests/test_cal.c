/* cal/tests/test_cal.c - r015 kill gates for hyq/cal.h (C99 + POSIX timers).
   (1) options + 4-format parsing + CP policies + hostile inputs, (2) <= 1e-14 parity of every pre-fused table against
   hyq_sim_noisy_new (PTM_PAULI, DENSITY_MAT, SUPEROP_2N) and of the DIRECT_PTM plug-in against raw-hardware simulation,
   (3) bit-exact cache round trip, corruption rejection and the 133Q heavy-hex load budget.
   The compile hand-off (hyq_compiler_new on hyq_cal_hardware) is covered by py/tests/test_cal.py: cal/ never includes compile.h.
   usage: test_cal <repo_root> [scratch_dir] */
#define _POSIX_C_SOURCE 200809L
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "hyq/cal.h"

#define CAL_PI 3.14159265358979323846

static int g_fail = 0;
static long g_checks = 0;
#define CHECK(c, ...) do { ++g_checks; if (!(c)) { ++g_fail; if (g_fail <= 60) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static const char *g_root = ".";
static char g_tmp[1024] = "/tmp";
static uint64_t g_rng = 0x9E3779B97F4A7C15ULL;
static uint64_t rnd(void) { g_rng ^= g_rng << 13; g_rng ^= g_rng >> 7; g_rng ^= g_rng << 17; return g_rng; }
static double urand(void) { return (double)(rnd() >> 11) / 9007199254740992.0; }

static void path_of(char *out, size_t cap, const char *rel) { snprintf(out, cap, "%s/%s", g_root, rel); }
static void tmp_of(char *out, size_t cap, const char *name) { snprintf(out, cap, "%s/%s", g_tmp, name); }
static int write_file(const char *p, const char *data, size_t n) {
    FILE *f = fopen(p, "wb");
    if (!f) return 0;
    if (n && fwrite(data, 1, n, f) != n) { fclose(f); return 0; }
    return fclose(f) == 0;
}
static char *slurp(const char *p, size_t *n) {
    FILE *f = fopen(p, "rb");
    char *b;
    long l;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); l = ftell(f); fseek(f, 0, SEEK_SET);
    b = (char *)malloc((size_t)l + 1);
    if (b && fread(b, 1, (size_t)l, f) != (size_t)l) { free(b); b = NULL; }
    fclose(f);
    if (b) { b[l] = '\0'; *n = (size_t)l; }
    return b;
}
static hyq_cal_options opts_of(int order, int model, int cp, int axis, double ang) {
    hyq_cal_options o;
    hyq_cal_options_init(&o);
    o.noise_order = order; o.two_q_noise_model = model; o.cp_policy = cp; o.overrot_axis = axis; o.overrot_angle_rad = ang;
    return o;
}

/* ================================================================== (1a) options */
static void test_options(void) {
    hyq_cal_options o;
    char e[512];
    double T1 = 100, T2 = 80, eps = 1e-3, t1 = 0.03, ro = 0.01;
    hyq_hardware hw;
    hyq_cal_bundle *b;
    memset(&hw, 0, sizeof(hw));
    hw.nqubits = 1; hw.native_mask = 1u << HYQ_SX; hw.T1 = &T1; hw.T2 = &T2; hw.eps1 = &eps; hw.t1 = &t1; hw.ro_u = &ro; hw.ro_d = &ro;
    hyq_cal_options_init(&o);
    CHECK(o.struct_size == sizeof(o) && o.noise_order == HYQ_NOISE_DEPOL_FIRST && o.two_q_noise_model == HYQ_2Q_CORRELATED_DEPOL &&
          o.cp_policy == HYQ_CP_STRICT && o.overrot_axis == HYQ_OVERROT_NONE && o.overrot_angle_rad == 0.0 && o.nfolds == 3 &&
          o.folds[0] == 1 && o.folds[1] == 3 && o.folds[2] == 5 && o.folds[3] == 0, "defaults");
    b = hyq_cal_from_hardware(&hw, &o, e, sizeof(e));
    CHECK(b && hyq_cal_nfolds(b) == 3 && hyq_cal_fold_at(b, 2) == 5 && hyq_cal_fold_at(b, 3) == 0 && hyq_cal_fold_at(b, -1) == 0, "1Q build: %s", e);
    CHECK(b && hyq_cal_gate1_ptm(b, HYQ_SX, 0, 3) && !hyq_cal_gate1_ptm(b, HYQ_X, 0, 3) && !hyq_cal_gate1_ptm(b, HYQ_SX, 0, 7) &&
          !hyq_cal_gate1_ptm(b, HYQ_SX, 1, 1) && !hyq_cal_noise2_ptm(b, 0, 0) && hyq_cal_find_pair(b, 0, 0) == -1, "accessor bounds");
    hyq_cal_destroy(b);
    hyq_cal_destroy(NULL);
#define BAD_OPT(stmt, what) do { hyq_cal_options_init(&o); stmt; e[0] = 0; b = hyq_cal_from_hardware(&hw, &o, e, sizeof(e)); \
        CHECK(!b && strstr(e, "HYQ_E_ARG"), "option %s accepted (%s)", what, e); hyq_cal_destroy(b); } while (0)
    BAD_OPT(o.struct_size = sizeof(o) - 1, "struct_size");
    BAD_OPT(o.nfolds = 0, "nfolds 0");
    BAD_OPT(o.nfolds = HYQ_CAL_MAX_FOLDS + 1, "nfolds 5");
    BAD_OPT(o.folds[1] = 2, "even fold");
    BAD_OPT(o.folds[1] = -3, "negative fold");
    BAD_OPT(o.folds[2] = 1, "duplicate fold");
    BAD_OPT(o.noise_order = 0, "noise_order 0");
    BAD_OPT(o.noise_order = 4, "noise_order 4");
    BAD_OPT(o.two_q_noise_model = 3, "2Q model");
    BAD_OPT(o.cp_policy = 3, "cp_policy");
    BAD_OPT(o.overrot_axis = -1, "overrot_axis");
    BAD_OPT(o.overrot_angle_rad = NAN, "NaN angle");
    BAD_OPT(o.overrot_angle_rad = INFINITY, "Inf angle");
#undef BAD_OPT
    /* NULL err buffer must be safe; NULL options = defaults */
    b = hyq_cal_from_hardware(&hw, NULL, NULL, 0);
    CHECK(b != NULL, "NULL options/err");
    hyq_cal_destroy(b);
    /* hardware-level rejections */
    {
        double T2big = 250, neg = -1;
        int32_t pr[4] = {0, 0, 0, 1};
        double e2[2] = {0.01, 0.01}, tt[2] = {0.3, 0.3};
        hyq_hardware h2 = hw;
        h2.T2 = &T2big; b = hyq_cal_from_hardware(&h2, NULL, e, sizeof(e));
        CHECK(!b && strstr(e, "HYQ_E_CALIBRATION") && strstr(e, "Q0 T2=250"), "T2 > 2 T1 strict: %s", e); hyq_cal_destroy(b);
        o = opts_of(HYQ_NOISE_DEPOL_FIRST, HYQ_2Q_CORRELATED_DEPOL, HYQ_CP_CLIP_AER, 0, 0);
        b = hyq_cal_from_hardware(&h2, &o, e, sizeof(e));
        CHECK(b && hyq_cal_hardware(b)->T2[0] == 200.0 && hyq_cal_hardware(b)->T2star[0] == 200.0 && hyq_cal_cp_clipped_count(b) == 1, "T2 clip: %s", e);
        hyq_cal_destroy(b);
        h2 = hw; h2.T1 = &neg; b = hyq_cal_from_hardware(&h2, NULL, e, sizeof(e)); CHECK(!b && strstr(e, "Q0 T1/T2/T2star"), "T1 < 0: %s", e); hyq_cal_destroy(b);
        h2 = hw; h2.nqubits = 0; b = hyq_cal_from_hardware(&h2, NULL, e, sizeof(e)); CHECK(!b, "nqubits 0"); hyq_cal_destroy(b);
        h2 = hw; h2.nqubits = 1025; b = hyq_cal_from_hardware(&h2, NULL, e, sizeof(e)); CHECK(!b, "nqubits 1025"); hyq_cal_destroy(b);
        h2 = hw; h2.native_mask = 1u << HYQ_PAULI_ROT; b = hyq_cal_from_hardware(&h2, NULL, e, sizeof(e)); CHECK(!b, "PAULI_ROT bit"); hyq_cal_destroy(b);
        h2 = hw; h2.eps1 = NULL; b = hyq_cal_from_hardware(&h2, NULL, e, sizeof(e)); CHECK(!b, "NULL eps1"); hyq_cal_destroy(b);
        {
            double T1s[2] = {100, 100}, T2s[2] = {80, 80}, es[2] = {1e-3, 1e-3}, ts[2] = {0.03, 0.03}, rs[2] = {0.01, 0.01};
            hyq_hardware h3 = hw;
            h3.nqubits = 2; h3.T1 = T1s; h3.T2 = T2s; h3.eps1 = es; h3.t1 = ts; h3.ro_u = rs; h3.ro_d = rs;
            h3.native_mask |= 1u << HYQ_CZ; h3.npairs = 2; h3.pairs = pr; h3.eps2 = e2; h3.t2 = tt;
            b = hyq_cal_from_hardware(&h3, NULL, e, sizeof(e)); CHECK(!b && strstr(e, "self-edge"), "self edge: %s", e); hyq_cal_destroy(b);
            pr[0] = 0; pr[1] = 1; pr[2] = 0; pr[3] = 1;
            b = hyq_cal_from_hardware(&h3, NULL, e, sizeof(e)); CHECK(!b && strstr(e, "duplicate directed pair"), "dup pair: %s", e); hyq_cal_destroy(b);
            pr[2] = 1; pr[3] = 2;
            b = hyq_cal_from_hardware(&h3, NULL, e, sizeof(e)); CHECK(!b && strstr(e, "outside"), "pair range: %s", e); hyq_cal_destroy(b);
            pr[2] = 1; pr[3] = 0; e2[1] = 0.9;
            b = hyq_cal_from_hardware(&h3, NULL, e, sizeof(e)); CHECK(!b && strstr(e, "pair (1,0) eps2"), "eps2 range: %s", e); hyq_cal_destroy(b);
            e2[1] = 0.01;
            b = hyq_cal_from_hardware(&h3, NULL, e, sizeof(e));
            CHECK(b && hyq_cal_find_pair(b, 0, 1) == 0 && hyq_cal_find_pair(b, 1, 0) == 1 && hyq_cal_find_pair(b, 0, 2) == -1, "find_pair: %s", e);
            hyq_cal_destroy(b);
        }
    }
}

/* ================================================================== (1b) formats + CP policies */
static void test_hardware_configs(void) {
    static const char *const cfg[3] = {"hardware_configs/ibmq-ourense-2019-09-29/hardware.json",
                                       "hardware_configs/synthetic-eagle-14q/hardware.json",
                                       "hardware_configs/synthetic-heron-14q/hardware.json"};
    char p[1024], e[1024];
    int i, pol;
    for (i = 0; i < 3; ++i) for (pol = 0; pol < 3; ++pol) {
        hyq_cal_options o = opts_of(HYQ_NOISE_DEPOL_FIRST, HYQ_2Q_CORRELATED_DEPOL, pol, 0, 0);
        hyq_cal_bundle *b;
        path_of(p, sizeof(p), cfg[i]);
        e[0] = 0;
        b = hyq_cal_parse_file(p, &o, e, sizeof(e));
        if (i == 0 && pol == HYQ_CP_STRICT) {
            CHECK(!b && strstr(e, "HYQ_E_CALIBRATION") && strstr(e, "Q1 eps1") && strstr(e, "Q4 eps1") && !strstr(e, "Q0 ") && !strstr(e, "Q2 "),
                  "ourense STRICT must name exactly Q1/Q4: %s", e);
        } else {
            CHECK(b != NULL, "%s policy %d: %s", cfg[i], pol, e);
            if (i == 0 && b) CHECK(hyq_cal_cp_clipped_count(b) == 2, "ourense policy %d clipped %d != 2", pol, (int)hyq_cal_cp_clipped_count(b));
            if (i > 0 && b) CHECK(hyq_cal_cp_clipped_count(b) == 0, "%s clipped %d", cfg[i], (int)hyq_cal_cp_clipped_count(b));
            /* hyq_compiler_new(hyq_cal_hardware(b)) is checked in py/tests/test_cal.py (cal/ may not include compile.h) */
            if (b) {
                const hyq_hardware *h = hyq_cal_hardware(b);
                int q;
                for (q = 0; q < h->nqubits; ++q) CHECK(h->T2[q] <= 2 * h->T1[q] && h->T2star[q] <= 2 * h->T1[q], "bundle T2 cap Q%d", q);
            }
        }
        hyq_cal_destroy(b);
    }
}

static int rel_eq(double a, double b) { return fabs(a - b) <= 1e-12 * (fabs(a) > fabs(b) ? fabs(a) : fabs(b)) + 1e-300; }
static void test_formats(void) {
    static const char *const fx[4] = {"cal/tests/fixtures/canonical_3q.json", "cal/tests/fixtures/ibm_backend_properties_3q.json",
                                      "cal/tests/fixtures/qiskit_target_3q.json", "cal/tests/fixtures/fixture_ecr_3q.csv"};
    hyq_cal_bundle *b[4];
    char p[1024], e[1024];
    int i, q, k;
    for (i = 0; i < 4; ++i) {
        path_of(p, sizeof(p), fx[i]);
        e[0] = 0;
        b[i] = hyq_cal_parse_file(p, NULL, e, sizeof(e));
        CHECK(b[i] != NULL, "fixture %s: %s", fx[i], e);
    }
    if (!b[0] || !b[1] || !b[2] || !b[3]) { for (i = 0; i < 4; ++i) hyq_cal_destroy(b[i]); return; }
    for (i = 1; i < 4; ++i) {
        const hyq_hardware *h0 = hyq_cal_hardware(b[0]), *h = hyq_cal_hardware(b[i]);
        CHECK(h->nqubits == 3 && h->npairs == 3 && h->native_mask == h0->native_mask && h->virtual_rz == 1, "%s shape (mask 0x%x vs 0x%x)", fx[i], (unsigned)h->native_mask, (unsigned)h0->native_mask);
        CHECK(h->freq_ghz != NULL, "%s freq", fx[i]);
        for (q = 0; q < 3; ++q) {
            CHECK(rel_eq(h->T1[q], h0->T1[q]) && rel_eq(h->T2[q], h0->T2[q]) && rel_eq(h->eps1[q], h0->eps1[q]) && rel_eq(h->t1[q], h0->t1[q]) &&
                  (!h->freq_ghz || rel_eq(h->freq_ghz[q], h0->freq_ghz[q])), "%s Q%d tables (T1 %.17g vs %.17g, t1 %.17g)", fx[i], q, h->T1[q], h0->T1[q], h->t1[q]);
            if (i == 2) CHECK(rel_eq(h->ro_u[q], 0.5 * (h0->ro_u[q] + h0->ro_d[q])) && h->ro_u[q] == h->ro_d[q], "Target Q%d symmetric readout", q);
            else CHECK(rel_eq(h->ro_u[q], h0->ro_u[q]) && rel_eq(h->ro_d[q], h0->ro_d[q]), "%s Q%d readout (ro_u %.17g ro_d %.17g)", fx[i], q, h->ro_u[q], h->ro_d[q]);
        }
        for (k = 0; k < 3; ++k) {
            const int32_t e0 = hyq_cal_find_pair(b[i], h0->pairs[2 * k], h0->pairs[2 * k + 1]);
            CHECK(e0 >= 0 && rel_eq(h->eps2[e0], h0->eps2[k]) && rel_eq(h->t2[e0], h0->t2[k]), "%s pair %d", fx[i], k);
        }
        /* same physics => same noise tables (to unit-conversion rounding) */
        for (q = 0; q < 3; ++q) {
            const double *a = hyq_cal_noise1_ptm(b[0], q), *c = hyq_cal_noise1_ptm(b[i], q);
            int j;
            double d = 0;
            for (j = 0; j < 16; ++j) if (fabs(a[j] - c[j]) > d) d = fabs(a[j] - c[j]);
            CHECK(d <= 1e-12, "%s N_%d differs by %g", fx[i], q, d);
        }
    }
    CHECK(hyq_cal_gate2_ptm(b[0], HYQ_ECR, 0, 1, 5) && !hyq_cal_gate2_ptm(b[0], HYQ_CZ, 0, 0, 1) && hyq_cal_gate1_superop(b[0], HYQ_X, 2, 3), "ECR fixture gate sets");
    for (i = 0; i < 4; ++i) hyq_cal_destroy(b[i]);
}

/* ================================================================== (1c) hostile inputs */
static int parse_buf(const char *name, const char *data, size_t n, char *e, size_t cap) {
    char p[1100];
    hyq_cal_bundle *b;
    tmp_of(p, sizeof(p), name);
    if (!write_file(p, data, n)) return -100;
    e[0] = 0;
    b = hyq_cal_parse_file(p, NULL, e, cap);
    remove(p);
    if (b) { hyq_cal_destroy(b); return 1; }
    return 0;
}
static void test_hostile(void) {
    static const char *const fx[4] = {"cal/tests/fixtures/canonical_3q.json", "cal/tests/fixtures/ibm_backend_properties_3q.json",
                                      "cal/tests/fixtures/qiskit_target_3q.json", "cal/tests/fixtures/fixture_ecr_3q.csv"};
    char p[1024], e[1024];
    int i;
    long ok_prefix = 0, bad_flip = 0, flips = 0;
    for (i = 0; i < 4; ++i) {
        size_t n, k;
        char *src;
        path_of(p, sizeof(p), fx[i]);
        src = slurp(p, &n);
        CHECK(src != NULL, "read %s", fx[i]);
        if (!src) continue;
        /* every strict prefix of a JSON document is invalid; CSV prefixes cut mid-row must fail too */
        {
            size_t last_comma = 0;
            for (k = 0; k < n; ++k) if (src[k] == ',') last_comma = k;
            for (k = 0; k < n; ++k) {
                const int r = parse_buf("prefix.tmp", src, k, e, sizeof(e));
                if (r == 1) {
                    /* only cuts inside the CSV's last (ignored "Operational") cell leave a valid document */
                    ++ok_prefix;
                    CHECK(i == 3 && k > last_comma, "%s prefix %lu accepted", fx[i], (unsigned long)k);
                }
            }
        }
        /* random byte flips: must never crash (accept or reject cleanly) */
        for (k = 0; k < 400; ++k) {
            char *m = (char *)malloc(n);
            const size_t at = (size_t)(rnd() % n);
            memcpy(m, src, n);
            m[at] = (char)(rnd() & 0xFF);
            if (parse_buf("flip.tmp", m, n, e, sizeof(e)) == 0) ++bad_flip;
            ++flips;
            free(m);
        }
        free(src);
    }
    printf("  hostile: %ld random flips (%ld rejected), %ld CSV prefixes cut inside the ignored last cell accepted\n", flips, bad_flip, ok_prefix);
    {
        static const struct { const char *name, *doc, *want; } H[] = {
            {"empty", "", "empty"},
            {"ws", "  \n\t ", "empty"},
            {"nan", "{\"nqubits\": NaN}", "malformed JSON"},
            {"inf", "{\"nqubits\": 1e999}", "malformed JSON"},
            {"leadzero", "{\"nqubits\": 01}", "malformed JSON"},
            {"dupkey", "{\"nqubits\": 1, \"nqubits\": 2}", "duplicate object key"},
            {"surrogate", "{\"device_name\": \"\\ud800\"}", "lone surrogate"},
            {"nul", "{\"device_name\": \"a\\u0000b\"}", "NUL"},
            {"ctrl", "{\"device_name\": \"a\nb\"}", "control character"},
            {"trailing", "{\"nqubits\": 1} x", "trailing"},
            {"unknown", "{\"foo\": 1}", "unrecognized JSON"},
            {"canon_key", "{\"nqubits\": 1, \"bogus\": 2}", "unknown key"},
            {"canon_bool", "{\"device_name\":\"d\",\"calibration_timestamp\":\"t\",\"nqubits\":true,\"npairs\":0,\"T1\":[1],\"T2\":[1],\"eps1\":[0],\"t1\":[0],\"ro_u\":[0],\"ro_d\":[0],\"pairs\":[],\"eps2\":[],\"t2\":[],\"native_mask\":64}", "nqubits must be an integer"},
            {"canon_len", "{\"device_name\":\"d\",\"calibration_timestamp\":\"t\",\"nqubits\":2,\"npairs\":0,\"T1\":[1],\"T2\":[1,1],\"eps1\":[0,0],\"t1\":[0,0],\"ro_u\":[0,0],\"ro_d\":[0,0],\"pairs\":[],\"eps2\":[],\"t2\":[],\"native_mask\":64}", "T1 has 1 entries"},
            {"canon_mask", "{\"device_name\":\"d\",\"calibration_timestamp\":\"t\",\"nqubits\":1,\"npairs\":0,\"T1\":[1],\"T2\":[1],\"eps1\":[0],\"t1\":[0],\"ro_u\":[0],\"ro_d\":[0],\"pairs\":[],\"eps2\":[],\"t2\":[],\"native_mask\":131072}", "bit 17"},
            {"canon_gates", "{\"device_name\":\"d\",\"calibration_timestamp\":\"t\",\"nqubits\":1,\"npairs\":0,\"T1\":[1],\"T2\":[1],\"eps1\":[0],\"t1\":[0],\"ro_u\":[0],\"ro_d\":[0],\"pairs\":[],\"eps2\":[],\"t2\":[],\"native_gates\":[\"PAULI_ROT\"]}", "non-native"},
            {"canon_big", "{\"device_name\":\"d\",\"calibration_timestamp\":\"t\",\"nqubits\":1025,\"npairs\":0,\"T1\":[1],\"T2\":[1],\"eps1\":[0],\"t1\":[0],\"ro_u\":[0],\"ro_d\":[0],\"pairs\":[],\"eps2\":[],\"t2\":[],\"native_mask\":64}", "nqubits must be"},
            {"canon_ro", "{\"device_name\":\"d\",\"calibration_timestamp\":\"t\",\"nqubits\":1,\"npairs\":0,\"T1\":[1],\"T2\":[1],\"eps1\":[0],\"t1\":[0],\"ro_u\":[1.5],\"ro_d\":[0],\"pairs\":[],\"eps2\":[],\"t2\":[],\"native_mask\":64}", "physical range"},
            {"props_unit", "{\"backend_name\":\"b\",\"qubits\":[[{\"name\":\"T1\",\"value\":1,\"unit\":\"fortnight\"}]],\"gates\":[]}", "unknown time unit"},
            {"props_q", "{\"backend_name\":\"b\",\"qubits\":[[{\"name\":\"T1\",\"value\":100,\"unit\":\"us\"},{\"name\":\"T2\",\"value\":80,\"unit\":\"us\"},{\"name\":\"readout_error\",\"value\":0.01,\"unit\":\"\"}]],\"gates\":[{\"gate\":\"sx\",\"qubits\":[7],\"parameters\":[]}]}", "invalid qubits"},
            {"props_no1q", "{\"backend_name\":\"b\",\"qubits\":[[{\"name\":\"T1\",\"value\":100,\"unit\":\"us\"},{\"name\":\"T2\",\"value\":80,\"unit\":\"us\"},{\"name\":\"readout_error\",\"value\":0.01,\"unit\":\"\"}]],\"gates\":[]}", "no sx/x/u2/u3"},
            {"target_key", "{\"qubit_properties\":[{\"t1\":1e-4,\"t2\":8e-5}],\"instructions\":{\"sx\":{\"(0, 9)\":{\"error\":1e-4}}}}", "bad qubit key"},
            {"target_noq", "{\"qubit_properties\":[{\"t1\":1e-4}],\"instructions\":{}}", "numeric t1 and t2"},
            {"target_nmeas", "{\"qubit_properties\":[{\"t1\":1e-4,\"t2\":8e-5}],\"instructions\":{\"sx\":{\"(0,)\":{\"error\":1e-4,\"duration\":3e-8}}}}", "no measure"},
            {"csv_hdr", "Qubit,T1 (us)\n0,100\n", "needs Qubit"},
            {"csv_nan", "Qubit,T1 (us),T2 (us),Readout assignment error,sx error\n0,nan,80,0.01,1e-4\n", "not a finite number"},
            {"csv_inf", "Qubit,T1 (us),T2 (us),Readout assignment error,sx error\n0,inf,80,0.01,1e-4\n", "not a finite number"},
            {"csv_fields", "Qubit,T1 (us),T2 (us),Readout assignment error,sx error\n0,100,80,0.01\n", "has 4 fields"},
            {"csv_dupq", "Qubit,T1 (us),T2 (us),Readout assignment error,sx error\n0,100,80,0.01,1e-4\n0,100,80,0.01,1e-4\n", "repeated"},
            {"csv_qidx", "Qubit,T1 (us),T2 (us),Readout assignment error,sx error\n5,100,80,0.01,1e-4\n", "outside"},
            {"csv_pair", "Qubit,T1 (us),T2 (us),Readout assignment error,sx error,CZ error\n0,100,80,0.01,1e-4,0_9:0.01\n", "malformed pair"},
            {"csv_pairfmt", "Qubit,T1 (us),T2 (us),Readout assignment error,sx error,CZ error\n0,100,80,0.01,1e-4,0x1=0.01\n", "malformed pair"},
            {"csv_quote", "Qubit,T1 (us),T2 (us),Readout assignment error,sx error\n0,\"100,80,0.01,1e-4\n", "fields"},
            {"csv_range", "Qubit,T1 (us),T2 (us),Readout assignment error,sx error\n0,100,80,0.01,0.7\n", "eps1"},
        };
        size_t k;
        for (k = 0; k < sizeof(H) / sizeof(H[0]); ++k) {
            const int r = parse_buf("hostile.tmp", H[k].doc, strlen(H[k].doc), e, sizeof(e));
            CHECK(r == 0 && strstr(e, H[k].want), "hostile %s: r=%d err='%s' want '%s'", H[k].name, r, e, H[k].want);
        }
    }
    {   /* nesting bomb, NUL bytes, oversize file, missing file */
        char *deep = (char *)malloc(200001);
        int r;
        memset(deep, '[', 100000); memset(deep + 100000, ']', 100000); deep[0] = '{'; deep[200000] = 0;
        r = parse_buf("deep.tmp", deep, 200000, e, sizeof(e));
        CHECK(r == 0 && strstr(e, "malformed"), "nesting bomb: %s", e);
        free(deep);
        r = parse_buf("nul.tmp", "{\"a\":1}\0", 8, e, sizeof(e));
        CHECK(r == 0 && strstr(e, "NUL"), "NUL bytes: %s", e);
        {
            char pp[1100];
            FILE *f;
            tmp_of(pp, sizeof(pp), "big.tmp");
            f = fopen(pp, "wb");
            if (f) {
                fputc('{', f); fseek(f, (long)(129L << 20), SEEK_SET); fputc('}', f); fclose(f);
                CHECK(hyq_cal_parse_file(pp, NULL, e, sizeof(e)) == NULL && strstr(e, "exceeds"), "oversize: %s", e);
                remove(pp);
            }
        }
        CHECK(hyq_cal_parse_file("/nonexistent/hyq/cal.json", NULL, e, sizeof(e)) == NULL && strstr(e, "cannot open"), "missing: %s", e);
        CHECK(hyq_cal_parse_file(NULL, NULL, e, sizeof(e)) == NULL, "NULL path");
    }
}

/* ================================================================== (2) sim parity */
typedef struct {
    int n;
    hyq_native nat[1400];  /* 24 x 1Q + 1152 x 2Q (all 16 product preps per table: full-rank input set) */
    int32_t *gate, *q0, *q1, *ab, *ptr, *idx, *lay;
    uint32_t *fl;
    double *idle, *coef, *off;
    size_t used, aused;
} natset;
static void ns_init(natset *s) {
    memset(s, 0, sizeof(*s));
    s->gate = (int32_t *)calloc(200000, sizeof(int32_t)); s->q0 = (int32_t *)calloc(200000, sizeof(int32_t));
    s->q1 = (int32_t *)calloc(200000, sizeof(int32_t)); s->ab = (int32_t *)calloc(200000, sizeof(int32_t));
    s->fl = (uint32_t *)calloc(200000, sizeof(uint32_t)); s->idle = (double *)calloc(400000, sizeof(double));
    s->ptr = (int32_t *)calloc(200000, sizeof(int32_t)); s->off = (double *)calloc(200000, sizeof(double));
    s->idx = (int32_t *)calloc(4, sizeof(int32_t)); s->coef = (double *)calloc(4, sizeof(double));
    s->lay = (int32_t *)calloc(8, sizeof(int32_t));
    { int i; for (i = 0; i < 8; ++i) s->lay[i] = i; }
}
static void ns_free(natset *s) {
    free(s->gate); free(s->q0); free(s->q1); free(s->ab); free(s->fl); free(s->idle); free(s->ptr); free(s->off);
    free(s->idx); free(s->coef); free(s->lay);
}
static hyq_native *ns_begin(natset *s, int nq) {
    hyq_native *n = &s->nat[s->n++];
    memset(n, 0, sizeof(*n));
    n->nphysical = nq; n->nlogical = nq;
    n->gate = s->gate + s->used; n->q0 = s->q0 + s->used; n->q1 = s->q1 + s->used; n->ang_base = s->ab + s->used;
    n->op_flags = s->fl + s->used; n->idle_before = s->idle + 2 * s->used; n->layout = s->lay;
    n->ptr = s->ptr + s->aused; n->off = s->off + s->aused; n->idx = s->idx; n->coef = s->coef;
    return n;
}
static void ns_op(natset *s, hyq_native *n, int32_t g, int32_t a, int32_t b, double ang, int has_ang, uint32_t fl, double idl0, double idl1) {
    const size_t i = s->used++;
    s->gate[i] = g; s->q0[i] = a; s->q1[i] = b; s->fl[i] = fl; s->idle[2 * i] = idl0; s->idle[2 * i + 1] = idl1;
    s->ab[i] = -1;
    if (has_ang) {
        s->ab[i] = n->nangles;
        s->off[s->aused] = ang;
        s->ptr[s->aused] = 0; s->ptr[s->aused + 1] = 0;
        s->aused++; n->nangles++;
    }
    n->nops++;
}
static void ns_end(natset *s) { s->aused++; }  /* ptr[nangles] slot */
static int ns_cb(void *self, const hyq_circuit *body, const hyq_circuit *tail, int32_t fold, uint64_t inst, const hyq_native **out) {
    natset *s = (natset *)self;
    (void)tail; (void)fold; (void)inst;
    if (!body || body->id >= (uint64_t)s->n) return HYQ_E_ARG;
    *out = &s->nat[body->id];
    return HYQ_OK;
}

/* Pauli-vector state helpers (r[a0 + 4 a1 + 16 a2], digit of qubit q = (a >> 2q) & 3) */
static void apply1(double *r, int nq, const double *R, int q) {
    const int D = 1 << (2 * nq);
    double t[64];
    int a, b;
    for (a = 0; a < D; ++a) {
        const int d = (a >> (2 * q)) & 3, base = a & ~(3 << (2 * q));
        double acc = 0;
        for (b = 0; b < 4; ++b) acc += R[d * 4 + b] * r[base | (b << (2 * q))];
        t[a] = acc;
    }
    memcpy(r, t, (size_t)D * sizeof(double));
}
static void apply2(double *r, int nq, const double *R, int qa, int qb) {
    const int D = 1 << (2 * nq);
    double t[64];
    int a, b0, b1;
    for (a = 0; a < D; ++a) {
        const int d0 = (a >> (2 * qa)) & 3, d1 = (a >> (2 * qb)) & 3, base = a & ~(3 << (2 * qa)) & ~(3 << (2 * qb));
        double acc = 0;
        for (b1 = 0; b1 < 4; ++b1) for (b0 = 0; b0 < 4; ++b0)
            acc += R[(d0 + 4 * d1) * 16 + (b0 + 4 * b1)] * r[base | (b0 << (2 * qa)) | (b1 << (2 * qb))];
        t[a] = acc;
    }
    memcpy(r, t, (size_t)D * sizeof(double));
}
static void rz_ptm(double th, double *R) {
    memset(R, 0, 16 * sizeof(double));
    R[0] = 1; R[15] = 1; R[5] = cos(th); R[6] = -sin(th); R[9] = sin(th); R[10] = cos(th);
}
static void paulis(int nq, hyq_pauli *P) {
    const int D = 1 << (2 * nq);
    int a, q;
    for (a = 1; a < D; ++a) {
        hyq_pauli *p = &P[a - 1];
        p->x = 0; p->z = 0; p->coeff = 1.0;
        for (q = 0; q < nq; ++q) {
            const int d = (a >> (2 * q)) & 3;
            if (d == 1 || d == 2) p->x |= 1ull << q;
            if (d == 2 || d == 3) p->z |= 1ull << q;
        }
    }
}
/* prep k in {0: none, 1: SX, 2: SX then RZ(pi/2), 3: SX SX}; emits ops and applies the predicted PTMs */
static void prep(natset *s, hyq_native *n, const hyq_cal_bundle *b, double *r, int nq, int q, int k) {
    const double *sx = hyq_cal_gate1_ptm(b, HYQ_SX, q, 1);
    double Rz[16];
    if (k >= 1) { ns_op(s, n, HYQ_SX, q, q, 0, 0, 0, 0, 0); apply1(r, nq, sx, q); }
    if (k == 2) { ns_op(s, n, HYQ_RZ, q, q, CAL_PI / 2, 1, 0, 0, 0); rz_ptm(CAL_PI / 2, Rz); apply1(r, nq, Rz, q); }
    if (k == 3) { ns_op(s, n, HYQ_SX, q, q, 0, 0, 0, 0, 0); apply1(r, nq, sx, q); }
}

#define PAR_NQ 3
static double run_compare(hyq_hardware *hw, const hyq_cal_options *co, int method, natset *s, double (*pred)[63], int nitems, int direct) {
    hyq_sim_options so;
    hyq_backend *be;
    hyq_pauli P[63];
    hyq_observable ob[63];
    hyq_circuit *c = (hyq_circuit *)calloc((size_t)nitems, sizeof(hyq_circuit));
    hyq_item *it = (hyq_item *)calloc((size_t)nitems, sizeof(hyq_item));
    hyq_request rq;
    const hyq_reply *rp = NULL;
    double worst = 0;
    int i, j, rc;
    hyq_sim_options_init(&so);
    so.method = method; so.noise_order = direct ? HYQ_NOISE_DIRECT_PTM : co->noise_order; so.two_q_noise_model = co->two_q_noise_model;
    so.cp_policy = direct ? HYQ_CP_STRICT : co->cp_policy; so.overrot_axis = co->overrot_axis; so.overrot_angle_rad = co->overrot_angle_rad;
    be = hyq_sim_noisy_new(hw, &so, ns_cb, s, 7);
    if (!be) { free(c); free(it); return 1e9; }
    paulis(PAR_NQ, P);
    for (j = 0; j < 63; ++j) { ob[j].nterms = 1; ob[j].terms = &P[j]; }
    for (i = 0; i < nitems; ++i) {
        c[i].id = (uint64_t)i; c[i].nqubits = PAR_NQ;
        it[i].circuit = &c[i]; it[i].kind = HYQ_AVERAGES; it[i].fold = 1; it[i].nobs = 63; it[i].obs = ob;
    }
    memset(&rq, 0, sizeof(rq)); rq.id = 3; rq.nitems = (size_t)nitems; rq.items = it;
    rc = be->run(be->self, &rq, &rp);
    if (rc != HYQ_OK) { worst = 1e9; printf("  run rc=%d %s\n", rc, be->error ? be->error(be->self) : ""); }
    else for (i = 0; i < nitems; ++i) {
        if (rp->results[i].status < 0) { worst = 1e9; continue; }
        for (j = 0; j < 63; ++j) {
            const double d = fabs(rp->results[i].mean[j] - pred[i][j]);
            if (!(d <= worst)) worst = d;
            if (d > 1e-14 && getenv("HYQ_CAL_DEBUG")) {
                const hyq_native *nn = &s->nat[i];
                size_t o;
                printf("    item %d obs %d sim %.15f pred %.15f | ops:", i, j + 1, rp->results[i].mean[j], pred[i][j]);
                for (o = 0; o < nn->nops; ++o) printf(" %d(%d,%d)%s", (int)nn->gate[o], (int)nn->q0[o], (int)nn->q1[o], nn->op_flags[o] & 1u ? "T" : "");
                printf("\n");
                break;
            }
        }
    }
    be->destroy(be->self);
    free(c); free(it);
    return worst;
}

/* 3-qubit parity device: directed pairs (0,1), (2,1), (0,2) (each undirected edge listed once: see finding F-1, sim
   pair_index); variant 0 has Q1 below its eps1 floor and pair (2,1) below its eps2 floor, variant 1 also T2 > 2 T1 on Q0 */
typedef struct {
    double T1[3], T2[3], T2s[3], eps1[3], t1[3], ro[3], freq[3], eps2[3], t2[3];
    int32_t pairs[6];
    hyq_hardware hw;
} pdev;
static void pdev_init(pdev *d, int variant, double temp) {
    static const double T1[3] = {85.0, 120.0, 60.0}, T2[3] = {70.0, 40.0, 95.0}, T2s[3] = {50.0, 30.0, 80.0};
    static const double e1[3] = {4.0e-4, 1.0e-4, 6.0e-4}, t1[3] = {0.035, 0.035, 0.05}, f[3] = {4.8, 5.1, 4.95};
    static const double e2[3] = {0.012, 0.004, 0.02}, t2[3] = {0.45, 0.45, 0.30};
    static const int32_t pr[6] = {0, 1, 2, 1, 0, 2};
    memset(d, 0, sizeof(*d));
    memcpy(d->T1, T1, sizeof(T1)); memcpy(d->T2, T2, sizeof(T2)); memcpy(d->T2s, T2s, sizeof(T2s)); memcpy(d->eps1, e1, sizeof(e1));
    memcpy(d->t1, t1, sizeof(t1)); memcpy(d->freq, f, sizeof(f)); memcpy(d->eps2, e2, sizeof(e2)); memcpy(d->t2, t2, sizeof(t2));
    memcpy(d->pairs, pr, sizeof(pr));
    if (variant == 1) { d->T2[0] = 190.0; d->T2s[0] = 175.0; }
    d->hw.nqubits = 3; d->hw.npairs = 3; d->hw.native_mask = 0x1ffffu; d->hw.virtual_rz = 1; d->hw.temperature_k = temp;
    snprintf(d->hw.device_name, sizeof(d->hw.device_name), "parity3"); snprintf(d->hw.calibration_timestamp, sizeof(d->hw.calibration_timestamp), "t");
    d->hw.freq_ghz = d->freq; d->hw.T1 = d->T1; d->hw.T2 = d->T2; d->hw.T2star = d->T2s; d->hw.eps1 = d->eps1; d->hw.t1 = d->t1;
    d->hw.ro_u = d->ro; d->hw.ro_d = d->ro; d->hw.pairs = d->pairs; d->hw.eps2 = d->eps2; d->hw.t2 = d->t2;
}

static double (*g_pred)[63];
/* all pre-fused tables of bundle b against the three engines */
static double parity_tables(pdev *d, const hyq_cal_options *co, const hyq_cal_bundle *b) {
    static const int32_t G1[2] = {HYQ_SX, HYQ_X}, G2[4] = {HYQ_CX, HYQ_CZ, HYQ_ECR, HYQ_SWAP};
    static const int methods[3] = {HYQ_SIM_PTM_PAULI, HYQ_SIM_DENSITY_MAT, HYQ_SIM_SUPEROP_2N};
    natset *s = (natset *)malloc(sizeof(natset));
    double worst = 0;
    int gi, q, fi, k, k2, e, tw, m, j, nit;
    ns_init(s);
    for (gi = 0; gi < 2; ++gi) for (q = 0; q < 3; ++q) for (fi = 0; fi < 3; ++fi) for (k = 0; k < 4; ++k) {
        const int f = hyq_cal_fold_at(b, fi);
        hyq_native *n = ns_begin(s, PAR_NQ);
        double r[64] = {0};
        int i;
        r[0] = 1; r[3] = 1; r[12] = 1; r[15] = 1; r[48] = 1; r[51] = 1; r[60] = 1; r[63] = 1;  /* |000> */
        for (i = 0; i < 64; ++i) r[i] = ((i & 3) == 0 || (i & 3) == 3) && (((i >> 2) & 3) == 0 || ((i >> 2) & 3) == 3) && ((i >> 4) == 0 || (i >> 4) == 3) ? 1 : 0;
        prep(s, n, b, r, PAR_NQ, q, k);
        for (i = 0; i < f; ++i) {
            if (i % 2 == 0 || G1[gi] == HYQ_X) ns_op(s, n, G1[gi], q, q, 0, 0, HYQ_OP_FLAG_FOLDED, 0, 0);
            else ns_op(s, n, HYQ_RX, q, q, -CAL_PI / 2, 1, HYQ_OP_FLAG_FOLDED, 0, 0);
        }
        ns_end(s);
        apply1(r, PAR_NQ, hyq_cal_gate1_ptm(b, G1[gi], q, f), q);
        for (j = 1; j < 64; ++j) g_pred[s->n - 1][j - 1] = r[j];
    }
    for (gi = 0; gi < 4; ++gi) for (e = 0; e < 3; ++e) for (tw = 0; tw < 2; ++tw) for (fi = 0; fi < 3; ++fi) for (k = 0; k < 4; ++k) for (k2 = 0; k2 < 4; ++k2) {
        const int f = hyq_cal_fold_at(b, fi), qa = d->pairs[2 * e], qb = d->pairs[2 * e + 1];
        hyq_native *n = ns_begin(s, PAR_NQ);
        double r[64];
        int i;
        for (i = 0; i < 64; ++i) r[i] = ((i & 3) == 0 || (i & 3) == 3) && (((i >> 2) & 3) == 0 || ((i >> 2) & 3) == 3) && ((i >> 4) == 0 || (i >> 4) == 3) ? 1 : 0;
        prep(s, n, b, r, PAR_NQ, qa, k);
        prep(s, n, b, r, PAR_NQ, qb, k2);
        for (i = 0; i < f; ++i) ns_op(s, n, G2[gi], qa, qb, 0, 0, (tw ? HYQ_OP_FLAG_TWIRL_2Q : 0u) | HYQ_OP_FLAG_FOLDED, 0, 0);
        ns_end(s);
        apply2(r, PAR_NQ, hyq_cal_gate2_ptm(b, G2[gi], e, tw, f), qa, qb);
        for (j = 1; j < 64; ++j) g_pred[s->n - 1][j - 1] = r[j];
    }
    nit = s->n;
    for (m = 0; m < 3; ++m) {
        const double w = run_compare(&d->hw, co, methods[m], s, g_pred, nit, 0);
        if (w > worst) worst = w;
    }
    ns_free(s); free(s);
    return worst;
}

/* superop consistency: vec(E(rho)) from the superop equals the PTM prediction; fold structure in superop space */
static double cmax_super(const double *S, const double *R, int k) {
    const int d = 1 << k, d2 = d * d;
    double worst = 0;
    int b, s, si;
    /* apply S to vec(P_b) and compare with sum_a R[a][b] vec(P_a) */
    for (b = 0; b < d2; ++b) {
        double vin[32] = {0}, vout[32] = {0}, want[32] = {0};
        int a, r, c;
        /* P_b entries via the two-qubit Pauli algebra */
        for (c = 0; c < d; ++c) for (r = 0; r < d; ++r) {
            double re = 1, im = 0;
            int w;
            for (w = 0; w < k; ++w) {
                const int pw = (b >> (2 * w)) & 3, rr = (r >> w) & 1, cc = (c >> w) & 1;
                double pre = 0, pim = 0, nre, nim;
                if (pw == 0) pre = rr == cc; else if (pw == 1) pre = rr != cc; else if (pw == 2) pim = rr != cc ? (rr ? 1 : -1) : 0; else pre = rr == cc ? (rr ? -1 : 1) : 0;
                nre = re * pre - im * pim; nim = re * pim + im * pre; re = nre; im = nim;
            }
            vin[2 * (r + d * c)] = re; vin[2 * (r + d * c) + 1] = im;
        }
        for (s = 0; s < d2; ++s) for (si = 0; si < d2; ++si) {
            const double sr = S[2 * (s * d2 + si)], sm = S[2 * (s * d2 + si) + 1];
            vout[2 * s] += sr * vin[2 * si] - sm * vin[2 * si + 1];
            vout[2 * s + 1] += sr * vin[2 * si + 1] + sm * vin[2 * si];
        }
        for (a = 0; a < d2; ++a) {
            for (c = 0; c < d; ++c) for (r = 0; r < d; ++r) {
                double re = 1, im = 0;
                int w;
                for (w = 0; w < k; ++w) {
                    const int pw = (a >> (2 * w)) & 3, rr = (r >> w) & 1, cc = (c >> w) & 1;
                    double pre = 0, pim = 0, nre, nim;
                    if (pw == 0) pre = rr == cc; else if (pw == 1) pre = rr != cc; else if (pw == 2) pim = rr != cc ? (rr ? 1 : -1) : 0; else pre = rr == cc ? (rr ? -1 : 1) : 0;
                    nre = re * pre - im * pim; nim = re * pim + im * pre; re = nre; im = nim;
                }
                want[2 * (r + d * c)] += R[a * d2 + b] * re; want[2 * (r + d * c) + 1] += R[a * d2 + b] * im;
            }
        }
        for (s = 0; s < 2 * d2; ++s) if (fabs(vout[s] - want[s]) > worst) worst = fabs(vout[s] - want[s]);
    }
    return worst;
}
static double superop_checks(const hyq_cal_bundle *b) {
    static const int32_t G2[4] = {HYQ_CX, HYQ_CZ, HYQ_ECR, HYQ_SWAP};
    double worst = 0, w;
    int q, e, tw, gi, fi;
    for (q = 0; q < 3; ++q) {
        w = cmax_super(hyq_cal_noise1_superop(b, q), hyq_cal_noise1_ptm(b, q), 1); if (w > worst) worst = w;
        for (fi = 0; fi < 3; ++fi) for (gi = 0; gi < 2; ++gi) {
            const int32_t g = gi ? HYQ_X : HYQ_SX, f = hyq_cal_fold_at(b, fi);
            w = cmax_super(hyq_cal_gate1_superop(b, g, q, f), hyq_cal_gate1_ptm(b, g, q, f), 1); if (w > worst) worst = w;
        }
    }
    for (e = 0; e < 3; ++e) for (tw = 0; tw < 2; ++tw) {
        const double *N = hyq_cal_noise2_ptm(b, e, tw), *Nu = hyq_cal_noise2_ptm(b, e, 0);
        int i, j;
        w = cmax_super(hyq_cal_noise2_superop(b, e, tw), N, 2); if (w > worst) worst = w;
        if (tw) for (i = 0; i < 16; ++i) for (j = 0; j < 16; ++j) if (N[i * 16 + j] != (i == j ? Nu[i * 17] : 0.0)) worst = 1e9;  /* exact twirl */
        for (gi = 0; gi < 4; ++gi) for (fi = 0; fi < 3; ++fi) {
            const int32_t f = hyq_cal_fold_at(b, fi);
            w = cmax_super(hyq_cal_gate2_superop(b, G2[gi], e, tw, f), hyq_cal_gate2_ptm(b, G2[gi], e, tw, f), 2); if (w > worst) worst = w;
        }
    }
    return worst;
}

/* random circuits with idles + twirl flags: raw hardware vs bundle hardware under DIRECT_PTM */
static double direct_plugin(pdev *d, const hyq_cal_options *co, const hyq_cal_bundle *b) {
    static const int methods[3] = {HYQ_SIM_PTM_PAULI, HYQ_SIM_DENSITY_MAT, HYQ_SIM_SUPEROP_2N};
    static const int32_t one[6] = {HYQ_SX, HYQ_X, HYQ_RZ, HYQ_RX, HYQ_U3, HYQ_H};
    static const int32_t two[5] = {HYQ_CX, HYQ_CZ, HYQ_ECR, HYQ_SWAP, HYQ_RZZ};
    natset *s = (natset *)malloc(sizeof(natset));
    hyq_sim_options so;
    double worst = 0;
    int c, i, m;
    ns_init(s);
    for (c = 0; c < 24; ++c) {
        hyq_native *n = ns_begin(s, PAR_NQ);
        for (i = 0; i < 40; ++i) {
            const double idl = (rnd() & 1) ? 0.0 : 2.0 * urand();
            if (rnd() % 3) {
                const int32_t g = one[rnd() % 6], q = (int32_t)(rnd() % 3);
                if (g == HYQ_U3) {  /* three angles */
                    s->ab[s->used] = n->nangles;
                    ns_op(s, n, g, q, q, urand() * 6, 1, 0, idl, 0);
                    s->ab[s->used - 1] = n->nangles - 1;
                    s->off[s->aused] = urand(); s->ptr[s->aused] = 0; s->aused++; n->nangles++;
                    s->off[s->aused] = urand(); s->ptr[s->aused] = 0; s->aused++; n->nangles++;
                } else ns_op(s, n, g, q, q, urand() * 6, g == HYQ_RZ || g == HYQ_RX, (rnd() & 3) == 0 ? HYQ_OP_FLAG_DD_PULSE : 0u, idl, 0);
            } else {
                const int e = (int)(rnd() % 3);
                const int rev = (int)(rnd() & 1);
                const int32_t g = two[rnd() % 5], qa = d->pairs[2 * e + rev], qb = d->pairs[2 * e + 1 - rev];
                ns_op(s, n, g, qa, qb, urand() * 3, g == HYQ_RZZ, (rnd() & 1) ? HYQ_OP_FLAG_TWIRL_2Q : 0u, idl, (rnd() & 1) ? 1.5 * urand() : 0.0);
            }
        }
        ns_end(s);
    }
    for (m = 0; m < 3; ++m) {
        /* reference: raw hardware, synthesis inside sim */
        hyq_backend *ra, *pb;
        hyq_pauli P[63];
        hyq_observable ob[63];
        hyq_circuit cc[24];
        hyq_item it[24];
        hyq_request rq;
        const hyq_reply *r1 = NULL, *r2 = NULL;
        int j;
        hyq_sim_options_init(&so);
        so.method = methods[m]; so.noise_order = co->noise_order; so.two_q_noise_model = co->two_q_noise_model; so.cp_policy = co->cp_policy;
        so.overrot_axis = co->overrot_axis; so.overrot_angle_rad = co->overrot_angle_rad;
        ra = hyq_sim_noisy_new(&d->hw, &so, ns_cb, s, 3);
        so.noise_order = HYQ_NOISE_DIRECT_PTM; so.cp_policy = HYQ_CP_STRICT;
        pb = hyq_sim_noisy_new(hyq_cal_hardware(b), &so, ns_cb, s, 3);
        if (!ra || !pb) { worst = 1e9; if (ra) ra->destroy(ra->self); if (pb) pb->destroy(pb->self); continue; }
        paulis(PAR_NQ, P);
        for (j = 0; j < 63; ++j) { ob[j].nterms = 1; ob[j].terms = &P[j]; }
        memset(cc, 0, sizeof(cc)); memset(it, 0, sizeof(it));
        for (c = 0; c < 24; ++c) { cc[c].id = (uint64_t)c; cc[c].nqubits = PAR_NQ; it[c].circuit = &cc[c]; it[c].kind = HYQ_AVERAGES; it[c].fold = 1; it[c].nobs = 63; it[c].obs = ob; }
        memset(&rq, 0, sizeof(rq)); rq.id = 5; rq.nitems = 24; rq.items = it;
        if (ra->run(ra->self, &rq, &r1) != HYQ_OK || pb->run(pb->self, &rq, &r2) != HYQ_OK) worst = 1e9;
        else for (c = 0; c < 24; ++c) {
            if (r1->results[c].status < 0 || r2->results[c].status < 0) { worst = 1e9; continue; }
            for (j = 0; j < 63; ++j) { const double dd = fabs(r1->results[c].mean[j] - r2->results[c].mean[j]); if (!(dd <= worst)) worst = dd; }
        }
        ra->destroy(ra->self); pb->destroy(pb->self);
    }
    ns_free(s); free(s);
    return worst;
}

static void test_parity(void) {
    int order, model, cp, ax, variant, ncfg = 0;
    double wt = 0, ws = 0, wd = 0;
    g_pred = (double (*)[63])malloc(1400 * sizeof(*g_pred));
    for (order = HYQ_NOISE_DEPOL_FIRST; order <= HYQ_NOISE_THERMAL_FIRST; ++order)
        for (model = HYQ_2Q_CORRELATED_DEPOL; model <= HYQ_2Q_LOCAL_DEPOL; ++model)
            for (cp = HYQ_CP_CLIP_AER; cp <= HYQ_CP_RESCALE_TIME; ++cp)
                for (ax = HYQ_OVERROT_NONE; ax <= HYQ_OVERROT_Z; ++ax)
                    for (variant = 0; variant < (cp == HYQ_CP_CLIP_AER ? 2 : 1); ++variant) {
                        pdev d;
                        char e[1024];
                        const double ang = ax == HYQ_OVERROT_NONE ? 0.0 : ax == HYQ_OVERROT_XY ? 0.021 : -0.012;
                        hyq_cal_options o = opts_of(order, model, cp, ax, ang);
                        hyq_cal_bundle *b;
                        double w1, w2, w3;
                        pdev_init(&d, variant, order == HYQ_NOISE_THERMAL_FIRST ? 0.06 : 0.0);
                        b = hyq_cal_from_hardware(&d.hw, &o, e, sizeof(e));
                        CHECK(b != NULL, "parity build order %d model %d cp %d ax %d v%d: %s", order, model, cp, ax, variant, e);
                        if (!b) continue;
                        CHECK(hyq_cal_cp_clipped_count(b) >= 1, "parity device must exercise the CP policy");
                        w1 = parity_tables(&d, &o, b);
                        w2 = superop_checks(b);
                        w3 = direct_plugin(&d, &o, b);
                        CHECK(w1 <= 1e-14, "table vs sim parity %.3e (order %d model %d cp %d ax %d v%d)", w1, order, model, cp, ax, variant);
                        CHECK(w2 <= 1e-14, "superop vs PTM %.3e", w2);
                        CHECK(w3 <= 1e-14, "DIRECT_PTM plug-in vs raw %.3e (order %d model %d cp %d ax %d v%d)", w3, order, model, cp, ax, variant);
                        if (w1 > wt) wt = w1;
                        if (w2 > ws) ws = w2;
                        if (w3 > wd) wd = w3;
                        ++ncfg;
                        hyq_cal_destroy(b);
                    }
    /* STRICT on a floor-respecting device + DIRECT_PTM synthesis input round trip */
    {
        pdev d;
        char e[512];
        hyq_cal_options o = opts_of(HYQ_NOISE_DEPOL_FIRST, HYQ_2Q_CORRELATED_DEPOL, HYQ_CP_STRICT, 0, 0);
        hyq_cal_bundle *b, *b2;
        pdev_init(&d, 0, 0.0);
        d.eps1[1] = 5e-4; d.eps2[0] = 0.02; d.eps2[1] = 0.02; d.eps2[2] = 0.02;
        b = hyq_cal_from_hardware(&d.hw, &o, e, sizeof(e));
        CHECK(b && hyq_cal_cp_clipped_count(b) == 0, "STRICT parity device: %s", e);
        if (b) {
            double w = parity_tables(&d, &o, b);
            hyq_hardware h2 = *hyq_cal_hardware(b);
            CHECK(w <= 1e-14, "STRICT table parity %.3e", w);
            if (w > wt) wt = w;
            o.noise_order = HYQ_NOISE_DIRECT_PTM;
            b2 = hyq_cal_from_hardware(&h2, &o, e, sizeof(e));
            CHECK(b2 && memcmp(hyq_cal_noise2_ptm(b2, 1, 0), hyq_cal_noise2_ptm(b, 1, 0), 256 * sizeof(double)) == 0 &&
                  memcmp(hyq_cal_gate1_ptm(b2, HYQ_SX, 2, 5), hyq_cal_gate1_ptm(b, HYQ_SX, 2, 5), 16 * sizeof(double)) == 0, "DIRECT_PTM re-ingest: %s", e);
            hyq_cal_destroy(b2);
            /* non-CPTP gst rejected naming the entity */
            {
                double bad[16];
                memcpy(bad, h2.gst_ptm1, sizeof(bad));
                bad[5] = 1.2;
                {
                    double *g1 = (double *)malloc(48 * sizeof(double));
                    memcpy(g1, h2.gst_ptm1, 48 * sizeof(double)); memcpy(g1 + 16, bad, sizeof(bad));
                    h2.gst_ptm1 = g1;
                    b2 = hyq_cal_from_hardware(&h2, &o, e, sizeof(e));
                    CHECK(!b2 && strstr(e, "Q1 gst_ptm1 is not CPTP"), "non-CPTP gst: %s", e);
                    hyq_cal_destroy(b2);
                    free(g1);
                }
            }
        }
        hyq_cal_destroy(b);
    }
    printf("  parity: %d configurations x 3 engines; worst table %.2e, superop %.2e, DIRECT_PTM plug-in %.2e\n", ncfg, wt, ws, wd);
    {   /* F-1 probe (informational, sim/ is out of scope for r015): both directions listed with different calibrations */
        pdev d;
        char e[512];
        hyq_cal_options o = opts_of(HYQ_NOISE_DEPOL_FIRST, HYQ_2Q_CORRELATED_DEPOL, HYQ_CP_CLIP_AER, 0, 0);
        hyq_cal_bundle *b;
        pdev_init(&d, 0, 0.0);
        d.pairs[2] = 1; d.pairs[3] = 0; d.eps2[0] = 0.02; d.eps2[1] = 0.03;
        b = hyq_cal_from_hardware(&d.hw, &o, e, sizeof(e));
        if (b) {
            natset *s = (natset *)malloc(sizeof(natset));
            hyq_native *n;
            double r[64];
            int i, j;
            ns_init(s);
            n = ns_begin(s, PAR_NQ);
            for (i = 0; i < 64; ++i) r[i] = ((i & 3) == 0 || (i & 3) == 3) && (((i >> 2) & 3) == 0 || ((i >> 2) & 3) == 3) && ((i >> 4) == 0 || (i >> 4) == 3) ? 1 : 0;
            prep(s, n, b, r, PAR_NQ, 1, 1);
            ns_op(s, n, HYQ_CX, 1, 0, 0, 0, 0, 0, 0);
            ns_end(s);
            apply2(r, PAR_NQ, hyq_cal_gate2_ptm(b, HYQ_CX, hyq_cal_find_pair(b, 1, 0), 0, 1), 1, 0);
            for (j = 1; j < 64; ++j) g_pred[0][j - 1] = r[j];
            printf("  F-1 probe: CX(1,0) with pairs (0,1) eps2=0.02 and (1,0) eps2=0.03 listed: |sim - directed cal table| = %.3e "
                   "(sim pair_index resolves (1,0) to the reversed (0,1) edge first)\n", run_compare(&d.hw, &o, HYQ_SIM_PTM_PAULI, s, g_pred, 1, 0));
            ns_free(s); free(s);
        }
        hyq_cal_destroy(b);
    }
    free(g_pred);
}

/* ================================================================== (3) cache */
static int same_bundle(const hyq_cal_bundle *a, const hyq_cal_bundle *b) {
    const hyq_hardware *x = hyq_cal_hardware(a), *y = hyq_cal_hardware(b);
    static const int32_t G1[2] = {HYQ_SX, HYQ_X}, G2[4] = {HYQ_CX, HYQ_CZ, HYQ_ECR, HYQ_SWAP};
    const size_t nq = (size_t)x->nqubits, np = (size_t)x->npairs;
    int g, f, tw;
    size_t i;
    if (x->nqubits != y->nqubits || x->npairs != y->npairs || x->native_mask != y->native_mask || x->virtual_rz != y->virtual_rz ||
        memcmp(&x->temperature_k, &y->temperature_k, sizeof(double)) || strcmp(x->device_name, y->device_name) ||
        strcmp(x->calibration_timestamp, y->calibration_timestamp) || hyq_cal_nfolds(a) != hyq_cal_nfolds(b) ||
        hyq_cal_cp_clipped_count(a) != hyq_cal_cp_clipped_count(b) || (!x->freq_ghz) != (!y->freq_ghz) || (!x->eps1) != (!y->eps1)) return 0;
#define SAME(p, q, n) if (((size_t)(n) != 0) && ((p) == NULL || (q) == NULL || memcmp((p), (q), (n) * sizeof(*(p))))) return 0
    SAME(x->T1, y->T1, nq); SAME(x->T2, y->T2, nq); SAME(x->T2star, y->T2star, nq); SAME(x->t1, y->t1, nq);
    SAME(x->ro_u, y->ro_u, nq); SAME(x->ro_d, y->ro_d, nq); SAME(x->pairs, y->pairs, 2 * np); SAME(x->t2, y->t2, np);
    SAME(x->gst_ptm1, y->gst_ptm1, 16 * nq); SAME(x->gst_ptm2, y->gst_ptm2, 256 * np);
    if (x->freq_ghz) { SAME(x->freq_ghz, y->freq_ghz, nq); }
    if (x->eps1) { SAME(x->eps1, y->eps1, nq); }
    if (x->eps2 && np) { SAME(x->eps2, y->eps2, np); }
    for (i = 0; i < nq; ++i) { SAME(hyq_cal_noise1_superop(a, (int32_t)i), hyq_cal_noise1_superop(b, (int32_t)i), (size_t)32); }
    for (i = 0; i < np; ++i) for (tw = 0; tw < 2; ++tw) {
        SAME(hyq_cal_noise2_ptm(a, (int32_t)i, tw), hyq_cal_noise2_ptm(b, (int32_t)i, tw), (size_t)256);
        SAME(hyq_cal_noise2_superop(a, (int32_t)i, tw), hyq_cal_noise2_superop(b, (int32_t)i, tw), (size_t)512);
    }
    for (f = 0; f < hyq_cal_nfolds(a); ++f) {
        const int32_t fo = hyq_cal_fold_at(a, f);
        if (fo != hyq_cal_fold_at(b, f)) return 0;
        for (g = 0; g < 2; ++g) for (i = 0; i < nq; ++i) {
            const double *p = hyq_cal_gate1_ptm(a, G1[g], (int32_t)i, fo), *q = hyq_cal_gate1_ptm(b, G1[g], (int32_t)i, fo);
            if ((!p) != (!q)) return 0;
            if (p) { SAME(p, q, (size_t)16); SAME(hyq_cal_gate1_superop(a, G1[g], (int32_t)i, fo), hyq_cal_gate1_superop(b, G1[g], (int32_t)i, fo), (size_t)32); }
        }
        for (g = 0; g < 4; ++g) for (i = 0; i < np; ++i) for (tw = 0; tw < 2; ++tw) {
            const double *p = hyq_cal_gate2_ptm(a, G2[g], (int32_t)i, tw, fo), *q = hyq_cal_gate2_ptm(b, G2[g], (int32_t)i, tw, fo);
            if ((!p) != (!q)) return 0;
            if (p) { SAME(p, q, (size_t)256); SAME(hyq_cal_gate2_superop(a, G2[g], (int32_t)i, tw, fo), hyq_cal_gate2_superop(b, G2[g], (int32_t)i, tw, fo), (size_t)512); }
        }
    }
    for (i = 0; i < np; ++i) if (hyq_cal_find_pair(b, x->pairs[2 * i], x->pairs[2 * i + 1]) != (int32_t)i) return 0;
#undef SAME
    return 1;
}
static double now_s(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + 1e-9 * (double)t.tv_nsec; }

/* synthetic Heron-sized heavy-hex lattice: 7 rows x 15 + 24 bridges + 4 pendants = 133 qubits, 150 CZ couplers x 2 directions */
static hyq_cal_bundle *heron133(hyq_cal_options *o, char *e, size_t cap) {
    enum { NQ = 133 };
    static double T1[NQ], T2[NQ], T2s[NQ], e1[NQ], t1[NQ], ru[NQ], rd[NQ], fq[NQ], e2[400], t2[400];
    static int32_t pr[800];
    hyq_hardware hw;
    int r, c, q, np = 0, nb = 105;
    memset(&hw, 0, sizeof(hw));
#define EDGE(a, b) do { pr[2 * np] = (a); pr[2 * np + 1] = (b); ++np; pr[2 * np] = (b); pr[2 * np + 1] = (a); ++np; } while (0)
    for (r = 0; r < 7; ++r) for (c = 0; c + 1 < 15; ++c) EDGE(r * 15 + c, r * 15 + c + 1);
    for (r = 0; r < 6; ++r) for (c = 0; c < 4; ++c) {
        const int col = (r % 2 == 0) ? 2 + 4 * c : 0 + 4 * c + (c == 3 ? 2 : 0);
        EDGE(r * 15 + col, nb); EDGE(nb, (r + 1) * 15 + col); ++nb;
    }
    EDGE(0 * 15 + 0, nb); ++nb; EDGE(0 * 15 + 14, nb); ++nb; EDGE(6 * 15 + 0, nb); ++nb; EDGE(6 * 15 + 14, nb); ++nb;
#undef EDGE
    for (q = 0; q < NQ; ++q) {
        T1[q] = 150 + 100 * urand(); T2[q] = 0.4 * T1[q] + 100 * urand(); T2s[q] = 0.8 * T2[q];
        t1[q] = 0.032; e1[q] = 2e-4 + 4e-4 * urand(); ru[q] = 0.005 + 0.02 * urand(); rd[q] = 0.01 + 0.02 * urand(); fq[q] = 4.6 + 0.6 * urand();
    }
    for (q = 0; q < np; ++q) { e2[q] = 0.002 + 0.006 * urand(); t2[q] = 0.068; }
    hw.nqubits = nb; hw.npairs = np; hw.native_mask = (1u << HYQ_SX) | (1u << HYQ_X) | (1u << HYQ_RZ) | (1u << HYQ_CZ); hw.virtual_rz = 1;
    hw.temperature_k = 0.02;
    snprintf(hw.device_name, sizeof(hw.device_name), "synthetic_heavyhex_133q"); snprintf(hw.calibration_timestamp, sizeof(hw.calibration_timestamp), "2026-12-24T00:00:00Z");
    hw.freq_ghz = fq; hw.T1 = T1; hw.T2 = T2; hw.T2star = T2s; hw.eps1 = e1; hw.t1 = t1; hw.ro_u = ru; hw.ro_d = rd; hw.pairs = pr; hw.eps2 = e2; hw.t2 = t2;
    return hyq_cal_from_hardware(&hw, o, e, cap);
}

static void corrupt_and_expect(const char *dir, const char *file, long at, int mode, const char *what, const char *want) {
    char p[1100], e[1024];
    size_t n;
    char *orig, *m;
    hyq_cal_bundle *b;
    snprintf(p, sizeof(p), "%s/%s", dir, file);
    orig = slurp(p, &n);
    if (!orig) { CHECK(0, "slurp %s", p); return; }
    m = (char *)malloc(n + 16);
    memcpy(m, orig, n);
    if (mode == 0) { m[at] ^= 0x01; write_file(p, m, n); }               /* one-bit flip */
    else if (mode == 1) write_file(p, m, (size_t)at);                    /* truncate */
    else { m[n] = 'x'; write_file(p, m, n + 1); }                        /* trailing byte */
    e[0] = 0;
    b = hyq_cal_load_cache(dir, e, sizeof(e));
    CHECK(!b && strstr(e, want), "cache %s accepted or wrong error: '%s' (want '%s')", what, e, want);
    hyq_cal_destroy(b);
    write_file(p, orig, n);
    free(orig); free(m);
}
static void replace_in_manifest(const char *dir, const char *from, const char *to, const char *want) {
    char p[1100], e[1024];
    size_t n;
    char *orig, *hit, *m;
    hyq_cal_bundle *b;
    snprintf(p, sizeof(p), "%s/manifest.json", dir);
    orig = slurp(p, &n);
    if (!orig) { CHECK(0, "slurp manifest"); return; }
    hit = strstr(orig, from);
    CHECK(hit != NULL, "manifest lacks '%s'", from);
    if (!hit) { free(orig); return; }
    m = (char *)malloc(n + strlen(to) + 1);
    memcpy(m, orig, (size_t)(hit - orig));
    strcpy(m + (hit - orig), to);
    strcat(m, hit + strlen(from));
    write_file(p, m, strlen(m));
    e[0] = 0;
    b = hyq_cal_load_cache(dir, e, sizeof(e));
    CHECK(!b && strstr(e, want), "manifest edit %s -> %s accepted or wrong error: '%s'", from, to, e);
    hyq_cal_destroy(b);
    write_file(p, orig, n);
    free(orig); free(m);
}

static void test_cache(void) {
    char dir[1100], e[1024], p[1200];
    hyq_cal_options o = opts_of(HYQ_NOISE_THERMAL_FIRST, HYQ_2Q_LOCAL_DEPOL, HYQ_CP_CLIP_AER, HYQ_OVERROT_XY, 0.013);
    hyq_cal_bundle *b, *l;
    pdev d;
    int rc;
    tmp_of(dir, sizeof(dir), "cache3");
    mkdir(dir, 0755);
    pdev_init(&d, 1, 0.05);
    o.nfolds = 4; o.folds[3] = 9;
    b = hyq_cal_from_hardware(&d.hw, &o, e, sizeof(e));
    CHECK(b != NULL, "cache device: %s", e);
    if (!b) return;
    rc = hyq_cal_save_cache(b, dir, e, sizeof(e));
    CHECK(rc == HYQ_OK, "save: %s", e);
    l = hyq_cal_load_cache(dir, e, sizeof(e));
    CHECK(l && same_bundle(b, l), "round trip bit-exact: %s", e);
    /* a reload of the reload is identical too, and re-saving reproduces the same files byte for byte */
    if (l) {
        char d2[1100];
        size_t n1, n2;
        char *a1, *a2;
        tmp_of(d2, sizeof(d2), "cache3b");
        mkdir(d2, 0755);
        CHECK(hyq_cal_save_cache(l, d2, e, sizeof(e)) == HYQ_OK, "resave: %s", e);
        snprintf(p, sizeof(p), "%s/gates.hyqcal", dir); a1 = slurp(p, &n1);
        snprintf(p, sizeof(p), "%s/gates.hyqcal", d2); a2 = slurp(p, &n2);
        CHECK(a1 && a2 && n1 == n2 && memcmp(a1, a2, n1) == 0, "resaved binary differs");
        free(a1); free(a2);
        snprintf(p, sizeof(p), "%s/manifest.json", dir); a1 = slurp(p, &n1);
        snprintf(p, sizeof(p), "%s/manifest.json", d2); a2 = slurp(p, &n2);
        CHECK(a1 && a2 && n1 == n2 && memcmp(a1, a2, n1) == 0, "resaved manifest differs");
        free(a1); free(a2);
        /* the loaded bundle's hardware still plugs into the simulator */
        CHECK(direct_plugin(&d, &o, l) <= 1e-14, "loaded bundle DIRECT_PTM plug-in");
    }
    hyq_cal_destroy(l);
    corrupt_and_expect(dir, "gates.hyqcal", 64 + 8 * 37 + 3, 0, "payload bit flip", "checksum mismatch");
    corrupt_and_expect(dir, "gates.hyqcal", 2000, 0, "deep payload bit flip", "checksum mismatch");
    corrupt_and_expect(dir, "gates.hyqcal", 0, 0, "bad magic", "bad magic");
    corrupt_and_expect(dir, "gates.hyqcal", 8, 0, "bad endian tag", "endian");
    corrupt_and_expect(dir, "gates.hyqcal", 12, 0, "bad ABI", "hyq_abi");
    corrupt_and_expect(dir, "gates.hyqcal", 16, 0, "header nqubits", "disagree");
    corrupt_and_expect(dir, "gates.hyqcal", 40, 0, "payload_bytes", "payload_bytes");
    corrupt_and_expect(dir, "gates.hyqcal", 48, 0, "header checksum", "checksum disagrees");
    corrupt_and_expect(dir, "gates.hyqcal", 60, 0, "reserved", "reserved");
    corrupt_and_expect(dir, "gates.hyqcal", 30, 1, "truncated header", "truncated header");
    corrupt_and_expect(dir, "gates.hyqcal", 64 + 100, 1, "truncated payload", "truncated payload");
    corrupt_and_expect(dir, "gates.hyqcal", 0, 2, "trailing byte", "trailing");
    corrupt_and_expect(dir, "manifest.json", 20, 1, "truncated manifest", "malformed JSON");
    replace_in_manifest(dir, "hyq_cal_cache_v1", "hyq_cal_cache_v2", "format");
    replace_in_manifest(dir, "\"hyq_abi\": 3", "\"hyq_abi\": 2", "hyq_abi");
    replace_in_manifest(dir, "\"nqubits\": 3", "\"nqubits\": 4", "binary_bytes");
    replace_in_manifest(dir, "\"npairs\": 3", "\"npairs\": 1000000", "npairs");
    replace_in_manifest(dir, "\"native_mask\": 131071", "\"native_mask\": 131070", "metadata block");
    replace_in_manifest(dir, "\"device_name\": \"parity3\"", "\"device_name\": \"parity4\"", "metadata block");
    {
        char from[64], to[64];
        const int c = hyq_cal_cp_clipped_count(b);
        snprintf(from, sizeof(from), "\"cp_clipped_entities\": %d", c);
        snprintf(to, sizeof(to), "\"cp_clipped_entities\": %d", c > 0 ? c - 1 : c + 1);
        replace_in_manifest(dir, from, to, "metadata block");
    }
    replace_in_manifest(dir, "\"folds\": [1, 3, 5, 9]", "\"folds\": [1, 3, 5, 7]", "metadata block");
    replace_in_manifest(dir, "\"folds\": [1, 3, 5, 9]", "\"folds\": [1, 3, 3, 9]", "listed twice");
    replace_in_manifest(dir, "\"has_eps1\": 1", "\"has_eps1\": 0", "has_eps1 / has_eps2 must be 1");
    replace_in_manifest(dir, "\"has_eps2\": 1", "\"has_eps2\": 0", "has_eps1 / has_eps2 must be 1");
    replace_in_manifest(dir, "\"fnv1a64_hex\": \"", "\"fnv1a64_hex\": \"g", "fnv1a64_hex");
    replace_in_manifest(dir, "\"cp_policy\": 1", "\"cp_policy\": 7", "cp_policy");
    CHECK(hyq_cal_load_cache("/nonexistent/hyq", e, sizeof(e)) == NULL && strstr(e, "cannot open"), "missing dir: %s", e);
    CHECK(hyq_cal_load_cache(NULL, e, sizeof(e)) == NULL, "NULL dir");
    CHECK(hyq_cal_save_cache(NULL, dir, e, sizeof(e)) == HYQ_E_ARG, "save NULL bundle");
    CHECK(hyq_cal_save_cache(b, "/nonexistent/hyq", e, sizeof(e)) == HYQ_E_ARG, "save to missing dir");
    /* after every corruption was restored the cache must load again */
    l = hyq_cal_load_cache(dir, e, sizeof(e));
    CHECK(l && same_bundle(b, l), "restored cache reloads: %s", e);
    hyq_cal_destroy(l);
    hyq_cal_destroy(b);
    /* 133Q heavy-hex Heron-sized device: build, save, load < 50 ms */
    {
        hyq_cal_options ho = opts_of(HYQ_NOISE_DEPOL_FIRST, HYQ_2Q_CORRELATED_DEPOL, HYQ_CP_RESCALE_TIME, 0, 0);
        double t0, tb, tl = 1e9;
        int k;
        size_t nbin = 0;
        char *bin;
        t0 = now_s();
        b = heron133(&ho, e, sizeof(e));
        tb = now_s() - t0;
        CHECK(b && hyq_cal_hardware(b)->nqubits == 133 && hyq_cal_hardware(b)->npairs == 300, "heron133 build: %s", e);
        if (!b) return;
        tmp_of(dir, sizeof(dir), "cache133");
        mkdir(dir, 0755);
        CHECK(hyq_cal_save_cache(b, dir, e, sizeof(e)) == HYQ_OK, "heron133 save: %s", e);
        for (k = 0; k < 5; ++k) {  /* best of 5 (cold page cache on the first) */
            double t;
            t0 = now_s();
            l = hyq_cal_load_cache(dir, e, sizeof(e));
            t = now_s() - t0;
            if (t < tl) tl = t;
            CHECK(l && (k > 0 || same_bundle(b, l)), "heron133 load %d: %s", k, e);
            hyq_cal_destroy(l);
        }
        snprintf(p, sizeof(p), "%s/gates.hyqcal", dir);
        bin = slurp(p, &nbin); free(bin);
        printf("  heron133: build %.1f ms, gates.hyqcal %.2f MiB, best load %.2f ms (budget 50 ms)\n", 1e3 * tb, (double)nbin / 1048576.0, 1e3 * tl);
        CHECK(tl < 0.050, "heron133 load %.2f ms >= 50 ms", 1e3 * tl);
        hyq_cal_destroy(b);
    }
}

/* ================================================================== (5) re-strike #1 regressions (r015 03_polemos) */
/* file text with literal replacements applied in order (each must hit exactly once), parsed; NULL + error on reject */
static hyq_cal_bundle *parse_edited(const char *fx, int nrep, const char *const *from, const char *const *to, const char *name, char *e, size_t cap) {
    char p[1100];
    size_t n;
    char *s, *t;
    int r, ok = 1;
    hyq_cal_bundle *b;
    s = slurp(fx, &n);
    if (!s) { snprintf(e, cap, "cannot read %s", fx); return NULL; }
    for (r = 0; r < nrep; ++r) {
        char *hit = strstr(s, from[r]);
        if (!hit || strstr(hit + 1, from[r])) { ok = 0; snprintf(e, cap, "fixture edit '%s' not unique in %s", from[r], fx); break; }
        t = (char *)malloc(strlen(s) + strlen(to[r]) + 1);
        memcpy(t, s, (size_t)(hit - s));
        strcpy(t + (hit - s), to[r]);
        strcat(t, hit + strlen(from[r]));
        free(s); s = t;
    }
    if (!ok) { free(s); return NULL; }
    tmp_of(p, sizeof(p), name);
    write_file(p, s, strlen(s));
    free(s);
    e[0] = 0;
    b = hyq_cal_parse_file(p, NULL, e, cap);
    remove(p);
    return b;
}
/* same device as the canonical fixture, to unit-conversion rounding; extra native bits allowed */
static int hw_close(const hyq_cal_bundle *b, const hyq_cal_bundle *b0, uint32_t extra_mask) {
    const hyq_hardware *h = hyq_cal_hardware(b), *h0 = hyq_cal_hardware(b0);
    int q, k;
    if (h->nqubits != h0->nqubits || h->npairs != h0->npairs || h->native_mask != (h0->native_mask | extra_mask) || !h->freq_ghz) return 0;
    for (q = 0; q < h->nqubits; ++q)
        if (!rel_eq(h->T1[q], h0->T1[q]) || !rel_eq(h->T2[q], h0->T2[q]) || !rel_eq(h->eps1[q], h0->eps1[q]) || !rel_eq(h->t1[q], h0->t1[q]) ||
            !rel_eq(h->freq_ghz[q], h0->freq_ghz[q]) || !rel_eq(h->ro_u[q] + h->ro_d[q], h0->ro_u[q] + h0->ro_d[q])) return 0;
    for (k = 0; k < h->npairs; ++k) {
        const int32_t e = hyq_cal_find_pair(b0, h->pairs[2 * k], h->pairs[2 * k + 1]);
        if (e < 0 || !rel_eq(h->eps2[k], h0->eps2[e]) || !rel_eq(h->t2[k], h0->t2[e])) return 0;
    }
    return 1;
}
static void mmul(const double *a, const double *b, double *r, int d) {
    double t[256];
    int i, j, k;
    for (i = 0; i < d * d; ++i) t[i] = 0.0;
    for (i = 0; i < d; ++i) for (k = 0; k < d; ++k) for (j = 0; j < d; ++j) t[i * d + j] += a[i * d + k] * b[k * d + j];
    memcpy(r, t, (size_t)d * d * sizeof(double));
}
static double mdiff(const double *a, const double *b, int n) {
    double w = 0;
    int i;
    if (!a || !b) return 1e9;   /* a missing table is a failure, not a crash */
    for (i = 0; i < n; ++i) if (!(fabs(a[i] - b[i]) <= w)) w = fabs(a[i] - b[i]);
    return w;
}
/* G^f by f-1 plain multiplications (independent of cal's square-and-multiply) */
static void mpow_linear(const double *G, int d, long f, double *out) {
    long i;
    memcpy(out, G, (size_t)d * d * sizeof(double));
    for (i = 1; i < f; ++i) mmul(G, out, out, d);
}
static void test_restrike1(void) {
    char e[1024], dir[1100], p[1200];
    pdev d;
    hyq_cal_bundle *b, *l, *b0;
    /* ---- BLOCKER-01: JSON integers beyond 2^53 / 2^63 rejected cleanly (UBSan float-cast-overflow before the fix) */
    {
        static const char *const big[5] = {"9223372036854775808", "-9223372036854775809", "18446744073709551616", "1e400", "9223372036854775807"};
        int i;
        for (i = 0; i < 5; ++i) {
            const char *from[1] = {"\"nqubits\": 3"};
            char to[64];
            const char *tp[1];
            snprintf(to, sizeof(to), "\"nqubits\": %s", big[i]);
            tp[0] = to;
            path_of(p, sizeof(p), "cal/tests/fixtures/canonical_3q.json");
            b = parse_edited(p, 1, from, tp, "rs1_big.json", e, sizeof(e));
            CHECK(!b && strstr(e, "HYQ_E_ARG"), "canonical nqubits = %s accepted or wrong error: '%s'", big[i], e);
            hyq_cal_destroy(b);
        }
    }
    /* ---- BLOCKER-03: eps1 / eps2 == 1.0 under DIRECT_PTM rejected; just below 1 builds, survives save/load */
    {
        hyq_cal_options o = opts_of(HYQ_NOISE_DEPOL_FIRST, HYQ_2Q_CORRELATED_DEPOL, HYQ_CP_STRICT, 0, 0);
        double e1[3], e2[3];
        hyq_hardware h2;
        pdev_init(&d, 0, 0.0);
        d.eps1[1] = 5e-4; d.eps2[0] = 0.02; d.eps2[1] = 0.02; d.eps2[2] = 0.02;
        b0 = hyq_cal_from_hardware(&d.hw, &o, e, sizeof(e));
        CHECK(b0 != NULL, "DIRECT_PTM base device: %s", e);
        if (b0) {
            h2 = *hyq_cal_hardware(b0);
            memcpy(e1, h2.eps1, sizeof(e1)); memcpy(e2, h2.eps2, sizeof(e2));
            h2.eps1 = e1; h2.eps2 = e2;
            o.noise_order = HYQ_NOISE_DIRECT_PTM;
            e1[1] = 1.0;
            b = hyq_cal_from_hardware(&h2, &o, e, sizeof(e));
            CHECK(!b && strstr(e, "HYQ_E_CALIBRATION") && strstr(e, "Q1 eps1=1 out of [0, 1)"), "DIRECT_PTM eps1 = 1.0: '%s'", e);
            hyq_cal_destroy(b);
            e1[1] = 5e-4; e2[2] = 1.0;
            b = hyq_cal_from_hardware(&h2, &o, e, sizeof(e));
            CHECK(!b && strstr(e, "HYQ_E_CALIBRATION") && strstr(e, "eps2=1 out of [0, 1)"), "DIRECT_PTM eps2 = 1.0: '%s'", e);
            hyq_cal_destroy(b);
            e1[1] = nextafter(1.0, 0.0); e2[2] = nextafter(1.0, 0.0);
            b = hyq_cal_from_hardware(&h2, &o, e, sizeof(e));
            CHECK(b != NULL, "DIRECT_PTM eps just below 1 accepted: %s", e);
            if (b) {
                tmp_of(dir, sizeof(dir), "cache_rs1_eps");
                mkdir(dir, 0755);
                CHECK(hyq_cal_save_cache(b, dir, e, sizeof(e)) == HYQ_OK, "save eps<1: %s", e);
                l = hyq_cal_load_cache(dir, e, sizeof(e));
                CHECK(l && same_bundle(b, l), "eps<1 round trip: %s", e);
                hyq_cal_destroy(l);
                hyq_cal_destroy(b);
            }
            hyq_cal_destroy(b0);
        }
    }
    /* ---- MEDIUM-01: O(log f) folds, cap lifted to INT32_MAX; self-inverse gates give fold f = G^f exactly */
    {
        hyq_cal_options o = opts_of(HYQ_NOISE_THERMAL_FIRST, HYQ_2Q_LOCAL_DEPOL, HYQ_CP_CLIP_AER, 0, 0);
        static const int32_t G2[3] = {HYQ_CX, HYQ_CZ, HYQ_SWAP};
        double t0, tb, tb4 = 0, w1 = 0, w2 = 0, A[256], B[256], w;
        int q, e2_, gi, tw;
        pdev_init(&d, 1, 0.05);
        o.nfolds = 4; o.folds[0] = 1; o.folds[1] = 1001; o.folds[2] = 2000001; o.folds[3] = 2002003;
        t0 = now_s();
        b = hyq_cal_from_hardware(&d.hw, &o, e, sizeof(e));
        tb = now_s() - t0;
        CHECK(b != NULL, "large folds build: %s", e);
        if (b) {
            for (q = 0; q < 3; ++q) {
                const double *G = hyq_cal_gate1_ptm(b, HYQ_X, q, 1);
                if (!G) { w1 = 1e9; continue; }
                mpow_linear(G, 4, 1001, A);
                w = mdiff(A, hyq_cal_gate1_ptm(b, HYQ_X, q, 1001), 16); if (w > w1) w1 = w;
                if (q == 0) { mpow_linear(G, 4, 2000001, A); w = mdiff(A, hyq_cal_gate1_ptm(b, HYQ_X, q, 2000001), 16); if (w > w1) w1 = w; }
            }
            for (e2_ = 0; e2_ < 3; ++e2_) for (gi = 0; gi < 3; ++gi) for (tw = 0; tw < 2; ++tw) {
                const double *G = hyq_cal_gate2_ptm(b, G2[gi], e2_, tw, 1), *F1001 = hyq_cal_gate2_ptm(b, G2[gi], e2_, tw, 1001);
                const double *Fa = hyq_cal_gate2_ptm(b, G2[gi], e2_, tw, o.folds[2]), *Fb = hyq_cal_gate2_ptm(b, G2[gi], e2_, tw, o.folds[3]);
                if (!G || !F1001 || !Fa || !Fb) { w2 = 1e9; continue; }
                mpow_linear(G, 16, 1001, A);
                w = mdiff(A, F1001, 256); if (w > w2) w2 = w;
                mmul(Fa, F1001, B, 16);                       /* G^2000001 G^1001 G^1001 = G^2002003 */
                mmul(B, F1001, B, 16);
                w = mdiff(B, Fb, 256); if (w > w2) w2 = w;
            }
            CHECK(w1 <= 1e-12 && w2 <= 1e-12, "fold f = G^f: 1Q %.3e, 2Q %.3e", w1, w2);
            CHECK(tb < 5.0, "large folds build %.3f s (O(log f) expected)", tb);
            tb4 = tb;
            /* cache with folds > 1000001 round-trips; BLOCKER-01 hostile manifest binary_bytes */
            tmp_of(dir, sizeof(dir), "cache_rs1_fold");
            mkdir(dir, 0755);
            CHECK(hyq_cal_save_cache(b, dir, e, sizeof(e)) == HYQ_OK, "save large folds: %s", e);
            l = hyq_cal_load_cache(dir, e, sizeof(e));
            CHECK(l && same_bundle(b, l), "large folds round trip: %s", e);
            hyq_cal_destroy(l);
            {
                size_t n;
                char *m, cur[80];
                unsigned long long bb = 0;
                snprintf(p, sizeof(p), "%s/manifest.json", dir);
                m = slurp(p, &n);
                CHECK(m && strstr(m, "\"binary_bytes\": ") && sscanf(strstr(m, "\"binary_bytes\": ") + 16, "%llu", &bb) == 1, "manifest binary_bytes");
                snprintf(cur, sizeof(cur), "\"binary_bytes\": %llu", bb);
                replace_in_manifest(dir, cur, "\"binary_bytes\": 9223372036854775808", "binary_bytes");
                replace_in_manifest(dir, cur, "\"binary_bytes\": 18446744073709551615", "binary_bytes");
                replace_in_manifest(dir, cur, "\"binary_bytes\": -9223372036854775809", "binary_bytes");
                replace_in_manifest(dir, cur, "\"binary_bytes\": 9007199254740993", "binary_bytes");
                replace_in_manifest(dir, "\"folds\": [1, 1001, 2000001, 2002003]", "\"folds\": [1, 1001, 2000001, 2147483649]", "folds");
                free(m);
            }
            hyq_cal_destroy(b);
        }
        o.nfolds = 2; o.folds[0] = 1; o.folds[1] = 2147483647; o.folds[2] = 0; o.folds[3] = 0;
        t0 = now_s();
        b = hyq_cal_from_hardware(&d.hw, &o, e, sizeof(e));
        tb = now_s() - t0;
        {
            int finite = b != NULL, i;
            const double *F = b ? hyq_cal_gate2_ptm(b, HYQ_ECR, 1, 0, o.folds[1]) : NULL;
            finite = F != NULL;
            if (F) for (i = 0; i < 256; ++i) finite &= isfinite(F[i]) != 0;
            CHECK(finite && tb < 5.0, "fold INT32_MAX: %s (%.3f s)", e, tb);
        }
        printf("  re-strike #1: fold G^f parity 1Q %.2e / 2Q %.2e; folds {1,1001,2000001,2002003} build %.1f ms, {1,2147483647} %.1f ms\n", w1, w2, 1e3 * tb4, 1e3 * tb);
        hyq_cal_destroy(b);
    }
    /* ---- MEDIUM-02: Heron-style rzz / rx / 0Q / 3Q entries and dashboard CSV variants parse to the same device */
    path_of(p, sizeof(p), "cal/tests/fixtures/canonical_3q.json");
    b0 = hyq_cal_parse_file(p, NULL, e, sizeof(e));
    CHECK(b0 != NULL, "canonical fixture: %s", e);
    if (b0) {
        char TGT[1100], IBM[1100], CSV[1100];
        const uint32_t RZZ = 1u << HYQ_RZZ, RX = 1u << HYQ_RX;
        path_of(TGT, sizeof(TGT), "cal/tests/fixtures/qiskit_target_3q.json");
        path_of(IBM, sizeof(IBM), "cal/tests/fixtures/ibm_backend_properties_3q.json");
        path_of(CSV, sizeof(CSV), "cal/tests/fixtures/fixture_ecr_3q.csv");
        {   /* Target: fractional rzz with "error": null on ecr-calibrated pairs, rx and x without error */
            const char *f[2] = {"\"ecr\": {", "\"x\": {\n   \"0\": {\n    \"error\": 0.00026,"};
            const char *t[2] = {"\"rzz\": {\"(0, 1)\": {\"error\": null, \"duration\": null}, \"(1, 2)\": {\"error\": null}, \"(2, 1)\": null},\n"
                                "  \"rx\": {\"(0,)\": {\"error\": null}, \"(1,)\": {}},\n  \"ecr\": {",
                                "\"x\": {\n   \"0\": {\n    \"error\": null,"};
            b = parse_edited(TGT, 2, f, t, "rs1_t1.json", e, sizeof(e));
            CHECK(b && hw_close(b, b0, RZZ | RX), "Target rzz/rx/x error null: %s", e);
            hyq_cal_destroy(b);
        }
        {   /* ... but rzz without error on an otherwise uncalibrated pair, or sx / ecr without error, still fail */
            const char *f[1] = {"\"ecr\": {"}, *t[1] = {"\"rzz\": {\"(0, 2)\": {\"error\": null}},\n  \"ecr\": {"};
            const char *f2[1] = {"\"sx\": {\n   \"(0,)\": {\n    \"error\": 0.00025,"}, *t2[1] = {"\"sx\": {\n   \"(0,)\": {\n    \"error\": null,"};
            const char *f3[1] = {"\"(0, 1)\": {\n    \"error\": 0.01,"}, *t3[1] = {"\"(0, 1)\": {\n    \"error\": null,"};
            b = parse_edited(TGT, 1, f, t, "rs1_t2.json", e, sizeof(e));
            CHECK(!b && strstr(e, "'rzz' (0, 2) needs a numeric error"), "Target rzz-only pair without error: '%s'", e);
            hyq_cal_destroy(b);
            b = parse_edited(TGT, 1, f2, t2, "rs1_t3.json", e, sizeof(e));
            CHECK(!b && strstr(e, "'sx' (0,) needs a numeric error"), "Target sx without error: '%s'", e);
            hyq_cal_destroy(b);
            b = parse_edited(TGT, 1, f3, t3, "rs1_t4.json", e, sizeof(e));
            CHECK(!b && strstr(e, "'ecr' (0, 1) needs a numeric error"), "Target ecr without error: '%s'", e);
            hyq_cal_destroy(b);
        }
        {   /* backend_properties: 0Q delay, 3Q ccx, rx without gate_error, rzz "value": null on an ecr pair */
            const char *f[1] = {"\"gates\": ["};
            const char *t[1] = {"\"gates\": [\n  {\"qubits\": [], \"gate\": \"delay\", \"parameters\": []},\n"
                                "  {\"qubits\": [0, 1, 2], \"gate\": \"ccx\", \"parameters\": [{\"name\": \"gate_error\", \"unit\": \"\", \"value\": 0.05}]},\n"
                                "  {\"qubits\": [0], \"gate\": \"rx\", \"parameters\": [{\"name\": \"gate_length\", \"unit\": \"ns\", \"value\": 32}]},\n"
                                "  {\"qubits\": [1, 2], \"gate\": \"rzz\", \"parameters\": [{\"name\": \"gate_error\", \"unit\": \"\", \"value\": null}]},\n"
                                "  {\"qubits\": [0], \"gate\": \"u3\", \"parameters\": []},"};
            const char *t2[1] = {"\"gates\": [\n  {\"qubits\": [0, 2], \"gate\": \"rzz\", \"parameters\": [{\"name\": \"gate_error\", \"unit\": \"\", \"value\": null}]},"};
            const char *t3[1] = {"\"gates\": [\n  {\"qubits\": [0, 1, 2], \"gate\": \"cx\", \"parameters\": []},"};
            b = parse_edited(IBM, 1, f, t, "rs1_i1.json", e, sizeof(e));
            CHECK(b && hw_close(b, b0, RZZ | RX | (1u << HYQ_U3)), "backend_properties Heron extras: %s", e);
            hyq_cal_destroy(b);
            b = parse_edited(IBM, 1, f, t2, "rs1_i2.json", e, sizeof(e));
            CHECK(!b && strstr(e, "pair (0,2) has only an rzz entry without gate_error"), "backend_properties rzz-only pair: '%s'", e);
            hyq_cal_destroy(b);
            b = parse_edited(IBM, 1, f, t3, "rs1_i3.json", e, sizeof(e));
            CHECK(!b && strstr(e, "(cx) has invalid qubits"), "backend_properties 3Q cx: '%s'", e);
            hyq_cal_destroy(b);
        }
        {   /* CSV: space after ':' in pair cells; Frequency in Hz / kHz; gate lengths in us / ms / s */
            const char *f[9] = {"0_1:0.01,0_1:660", "1-2:0.011,1_2:660", "Frequency (GHz)", ",4.9,-0.31", ",5.05,-0.31", ",4.95,-0.31",
                                "Gate time (ns)", "2_1:0.012,2-1:660", "Single-qubit gate length (ns)"};
            const char *t[9] = {"0_1: 0.01,0_1:\t0.00066", "1-2:   0.011,1_2:0.00066", "Frequency (Hz)", ",4.9e9,-0.31", ",5050000000.0,-0.31", ",4950000000,-0.31",
                                "Gate time (ms)", "2_1: 0.012,2-1: 0.00066", "Single-qubit gate length (us)"};
            const char *t2[9] = {"0_1: 0.01,0_1:6.6e-7", "1-2:0.011,1_2:6.6e-7", "Frequency (kHz)", ",4900000,-0.31", ",5050000,-0.31", ",4950000,-0.31",
                                 "Gate time (s)", "2_1:0.012,2-1:6.6e-7", "Single-qubit gate length (\xC2\xB5s)"};
            char *csv, *c2 = NULL, base[1100];
            size_t n, k, m = 0;
            csv = slurp(CSV, &n);
            CHECK(csv != NULL, "read CSV fixture");
            if (csv) {
                /* base: the single-qubit length column in us (0.032) so the (us) / (\xC2\xB5s) header variants keep the device */
                c2 = (char *)malloc(n + 64);
                for (k = 0; k < n; ++k) {
                    if (strncmp(csv + k, ",32,", 4) == 0) { memcpy(c2 + m, ",0.032,", 7); m += 7; k += 3; }
                    else c2[m++] = csv[k];
                }
                c2[m] = 0;
                tmp_of(base, sizeof(base), "rs1_base.csv");
                write_file(base, c2, m);
                b = parse_edited(base, 9, f, t, "rs1_c1.csv", e, sizeof(e));
                CHECK(b && hw_close(b, b0, 0), "CSV ': ' cells, Hz, ms, us: %s", e);
                hyq_cal_destroy(b);
                b = parse_edited(base, 9, f, t2, "rs1_c2.csv", e, sizeof(e));
                CHECK(b && hw_close(b, b0, 0), "CSV kHz, s, \xC2\xB5s: %s", e);
                hyq_cal_destroy(b);
                remove(base);
            }
            free(csv); free(c2);
        }
        hyq_cal_destroy(b0);
    }
}

int main(int argc, char **argv) {
    double t0 = now_s();
    if (argc > 1) g_root = argv[1];
    if (argc > 2) snprintf(g_tmp, sizeof(g_tmp), "%s", argv[2]);
    else { const char *t = getenv("TMPDIR"); if (t && *t) snprintf(g_tmp, sizeof(g_tmp), "%s", t); }
    mkdir(g_tmp, 0755);
    test_options();
    test_hardware_configs();
    test_formats();
    test_hostile();
    test_parity();
    test_cache();
    test_restrike1();
    printf("test_cal: %ld checks, %d failures (%.1f s)\n", g_checks, g_fail, now_s() - t0);
    return g_fail ? 1 : 0;
}
