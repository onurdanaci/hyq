/* cal/src/cal_cache.c - two-file on-disk cache: <dir>/manifest.json + <dir>/gates.hyqcal (r015). C99.
   gates.hyqcal = 64-byte little-endian header + payload of IEEE-754 doubles (little-endian) in cal_layout order:
     off  0  magic "HYQCAL01"      off 8  u32 endian_tag 0x01020304   off 12 u32 hyq_abi
     off 16  i32 nqubits           off 20 i32 npairs                   off 24 i32 nfolds
     off 28  i32 gate1_count       off 32 i32 gate2_count              off 36 u32 reserved (0)
     off 40  u64 payload_bytes     off 48 u64 fnv1a64(payload bytes)   off 56 8 reserved zero bytes */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cal_internal.h"

#define CAL_HDR 64
#define CAL_MAX_MANIFEST ((size_t)1 << 20)

static const char *const G1N[CAL_G1_MAX] = {"SX", "X"};
static const char *const G2N[CAL_G2_MAX] = {"CX", "CZ", "ECR", "SWAP"};
static const char *gname(int32_t g) {
    switch (g) {
        case HYQ_SX: return "SX"; case HYQ_X: return "X"; case HYQ_CX: return "CX"; case HYQ_CZ: return "CZ";
        case HYQ_ECR: return "ECR"; case HYQ_SWAP: return "SWAP"; default: return "?";
    }
}

static int host_le(void) { const uint32_t x = 1; unsigned char c; memcpy(&c, &x, 1); return c == 1; }
static void put32(unsigned char *p, uint32_t v) { int i; for (i = 0; i < 4; ++i) p[i] = (unsigned char)(v >> (8 * i)); }
static void put64(unsigned char *p, uint64_t v) { int i; for (i = 0; i < 8; ++i) p[i] = (unsigned char)(v >> (8 * i)); }
static uint32_t get32(const unsigned char *p) { uint32_t v = 0; int i; for (i = 3; i >= 0; --i) v = (v << 8) | p[i]; return v; }
static uint64_t get64(const unsigned char *p) { uint64_t v = 0; int i; for (i = 7; i >= 0; --i) v = (v << 8) | p[i]; return v; }
static void swap8(unsigned char *p, size_t n) {
    size_t k;
    for (k = 0; k < n; ++k, p += 8) { int i; for (i = 0; i < 4; ++i) { unsigned char t = p[i]; p[i] = p[7 - i]; p[7 - i] = t; } }
}
static uint64_t fnv1a64(const unsigned char *p, size_t n) {
    uint64_t h = 0xcbf29ce484222325ULL;
    size_t i;
    for (i = 0; i < n; ++i) { h ^= p[i]; h *= 0x100000001b3ULL; }
    return h;
}
static int join(char *out, size_t cap, const char *dir, const char *name) {
    const int n = snprintf(out, cap, "%s/%s", dir, name);
    return n > 0 && (size_t)n < cap;
}
/* JSON string with escapes */
static void jput_str(FILE *f, const char *s) {
    fputc('"', f);
    for (; *s; ++s) {
        const unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') { fputc('\\', f); fputc(c, f); }
        else if (c < 0x20) fprintf(f, "\\u%04x", c);
        else fputc(c, f);
    }
    fputc('"', f);
}

int hyq_cal_save_cache(const hyq_cal_bundle *b, const char *dir, char *err, size_t cap) {
    char pm[4096], pb[4096], tm[4200], tb[4200];
    unsigned char hdr[CAL_HDR];
    const size_t pbytes = b ? b->L.total * sizeof(double) : 0;
    unsigned char *buf = NULL;
    const unsigned char *payload;
    uint64_t h;
    FILE *f;
    int i;
    if (err && cap) err[0] = '\0';
    if (!b || !dir) { cal_err(err, cap, "HYQ_E_ARG: bundle or dir_path is NULL"); return HYQ_E_ARG; }
    if (!join(pm, sizeof(pm), dir, "manifest.json") || !join(pb, sizeof(pb), dir, "gates.hyqcal")) { cal_err(err, cap, "HYQ_E_ARG: dir_path too long"); return HYQ_E_ARG; }
    snprintf(tm, sizeof(tm), "%s.tmp", pm); snprintf(tb, sizeof(tb), "%s.tmp", pb);
    if (host_le()) payload = (const unsigned char *)b->pay;
    else {
        buf = (unsigned char *)malloc(pbytes ? pbytes : 1);
        if (!buf) { cal_err(err, cap, "HYQ_E_MEMORY"); return HYQ_E_MEMORY; }
        memcpy(buf, b->pay, pbytes); swap8(buf, b->L.total);
        payload = buf;
    }
    h = fnv1a64(payload, pbytes);
    memset(hdr, 0, sizeof(hdr));
    memcpy(hdr, "HYQCAL01", 8);
    put32(hdr + 8, 0x01020304u); put32(hdr + 12, (uint32_t)HYQ_ABI);
    put32(hdr + 16, (uint32_t)b->hw.nqubits); put32(hdr + 20, (uint32_t)b->hw.npairs); put32(hdr + 24, (uint32_t)b->opts.nfolds);
    put32(hdr + 28, (uint32_t)b->g1n); put32(hdr + 32, (uint32_t)b->g2n);
    put64(hdr + 40, (uint64_t)pbytes); put64(hdr + 48, h);
    f = fopen(tb, "wb");
    if (!f) { free(buf); cal_err(err, cap, "HYQ_E_ARG: cannot write %s", tb); return HYQ_E_ARG; }
    if (fwrite(hdr, 1, CAL_HDR, f) != CAL_HDR || (pbytes && fwrite(payload, 1, pbytes, f) != pbytes)) {
        fclose(f); remove(tb); free(buf); cal_err(err, cap, "HYQ_E_ARG: short write to %s", tb); return HYQ_E_ARG;
    }
    free(buf);
    if (fclose(f) != 0) { remove(tb); cal_err(err, cap, "HYQ_E_ARG: close failed on %s", tb); return HYQ_E_ARG; }
    f = fopen(tm, "wb");
    if (!f) { remove(tb); cal_err(err, cap, "HYQ_E_ARG: cannot write %s", tm); return HYQ_E_ARG; }
    fprintf(f, "{\n  \"format\": \"hyq_cal_cache_v1\",\n  \"hyq_abi\": %d,\n  \"device_name\": ", (int)HYQ_ABI);
    jput_str(f, b->hw.device_name);
    fprintf(f, ",\n  \"calibration_timestamp\": ");
    jput_str(f, b->hw.calibration_timestamp);
    fprintf(f, ",\n  \"nqubits\": %d,\n  \"npairs\": %d,\n  \"native_mask\": %u,\n  \"virtual_rz\": %d,\n  \"temperature_k\": %.17g,\n",
            (int)b->hw.nqubits, (int)b->hw.npairs, (unsigned)b->hw.native_mask, (int)b->hw.virtual_rz, b->hw.temperature_k);
    fprintf(f, "  \"options\": {\"noise_order\": %d, \"two_q_noise_model\": %d, \"cp_policy\": %d, \"overrot_axis\": %d, \"overrot_angle_rad\": %.17g},\n",
            (int)b->opts.noise_order, (int)b->opts.two_q_noise_model, (int)b->opts.cp_policy, (int)b->opts.overrot_axis, b->opts.overrot_angle_rad);
    fprintf(f, "  \"folds\": [");
    for (i = 0; i < b->opts.nfolds; ++i) fprintf(f, "%s%d", i ? ", " : "", (int)b->opts.folds[i]);
    fprintf(f, "],\n  \"gate1\": [");
    for (i = 0; i < b->g1n; ++i) fprintf(f, "%s\"%s\"", i ? ", " : "", gname(b->g1[i]));
    fprintf(f, "],\n  \"gate2\": [");
    for (i = 0; i < b->g2n; ++i) fprintf(f, "%s\"%s\"", i ? ", " : "", gname(b->g2[i]));
    fprintf(f, "],\n  \"has_freq_ghz\": %d,\n  \"has_eps1\": %d,\n  \"has_eps2\": %d,\n  \"has_t2star_input\": %d,\n",
            (int)b->has_freq, (int)b->has_eps1, (int)b->has_eps2, (int)b->has_t2star_in);
    fprintf(f, "  \"cp_clipped_entities\": %d,\n  \"binary_bytes\": %llu,\n  \"fnv1a64_hex\": \"%016llx\"\n}\n",
            (int)b->cp_clipped, (unsigned long long)(CAL_HDR + pbytes), (unsigned long long)h);
    {
        const int ferr = ferror(f);              /* Trap #46: query before fclose, never in one unsequenced expression */
        const int cerr = fclose(f) != 0;
        if (ferr || cerr) { remove(tm); remove(tb); cal_err(err, cap, "HYQ_E_ARG: write failed on %s", tm); return HYQ_E_ARG; }
    }
    /* binary first, manifest last: a reader that sees the new manifest also sees the matching binary */
    if (rename(tb, pb) != 0 || rename(tm, pm) != 0) { remove(tm); remove(tb); cal_err(err, cap, "HYQ_E_ARG: cannot rename cache files into %s", dir); return HYQ_E_ARG; }
    return HYQ_OK;
}

static int names_match(const char **got, int n, const int32_t *g, int32_t gn) {
    int i;
    if (n != gn) return 0;
    for (i = 0; i < n; ++i) if (strcmp(got[i], gname(g[i])) != 0) return 0;
    return 1;
}
static int fin_pos(double x) { return isfinite(x) && x > 0; }

hyq_cal_bundle *hyq_cal_load_cache(const char *dir, char *err, size_t cap) {
    char pm[4096], pb[4096];
    char *msrc = NULL;
    size_t mlen = 0, i;
    cal_json *j = NULL;
    hyq_cal_options o;
    hyq_cal_bundle *b = NULL;
    int64_t nq, np, mask, vrz, iv, folds[HYQ_CAL_MAX_FOLDS], hf, he1, he2, ht2s, clip;
    double tk, ang;
    const char *s, *gn1[CAL_G1_MAX + 1], *gn2[CAL_G2_MAX + 1];
    int nfo, n1, n2;
    unsigned char hdr[CAL_HDR];
    uint64_t pbytes, hsum, fsum;
    FILE *f = NULL;
    (void)G1N; (void)G2N;
    if (err && cap) err[0] = '\0';
    if (!dir) { cal_err(err, cap, "HYQ_E_ARG: dir_path is NULL"); return NULL; }
    if (!join(pm, sizeof(pm), dir, "manifest.json") || !join(pb, sizeof(pb), dir, "gates.hyqcal")) { cal_err(err, cap, "HYQ_E_ARG: dir_path too long"); return NULL; }
    msrc = cal_read_file(pm, CAL_MAX_MANIFEST, &mlen, err, cap);
    if (!msrc) return NULL;
    j = cal_json_parse(msrc, mlen, err, cap);
    if (!j) goto fail_quiet;
#define REQ(cond, what) do { if (!(cond)) { cal_err(err, cap, "HYQ_E_ARG: manifest.json: %s", what); goto fail_quiet; } } while (0)
    s = cal_json_str(j, NULL, "format");
    REQ(s && strcmp(s, "hyq_cal_cache_v1") == 0, "format is not hyq_cal_cache_v1");
    REQ(cal_json_int(j, NULL, "hyq_abi", 0, 1000, &iv) && iv == HYQ_ABI, "hyq_abi mismatch");
    REQ(cal_json_int(j, NULL, "nqubits", 1, CAL_MAX_QUBITS, &nq), "nqubits invalid");
    REQ(cal_json_int(j, NULL, "npairs", 0, CAL_MAX_PAIRS, &np), "npairs invalid");
    REQ(np <= nq * (nq - 1), "npairs exceeds nqubits*(nqubits-1)");
    REQ(cal_json_int(j, NULL, "native_mask", 1, (1 << HYQ_PAULI_ROT) - 1, &mask), "native_mask invalid");
    REQ(cal_json_int(j, NULL, "virtual_rz", 0, 1, &vrz), "virtual_rz invalid");
    REQ(cal_json_num(j, NULL, "temperature_k", &tk) && tk >= 0, "temperature_k invalid");
    hyq_cal_options_init(&o);
    REQ(cal_json_int(j, "options", "noise_order", -1000, 1000, &iv), "options.noise_order invalid"); o.noise_order = (int32_t)iv;
    REQ(cal_json_int(j, "options", "two_q_noise_model", -1000, 1000, &iv), "options.two_q_noise_model invalid"); o.two_q_noise_model = (int32_t)iv;
    REQ(cal_json_int(j, "options", "cp_policy", -1000, 1000, &iv), "options.cp_policy invalid"); o.cp_policy = (int32_t)iv;
    REQ(cal_json_int(j, "options", "overrot_axis", -1000, 1000, &iv), "options.overrot_axis invalid"); o.overrot_axis = (int32_t)iv;
    REQ(cal_json_num(j, "options", "overrot_angle_rad", &ang), "options.overrot_angle_rad invalid"); o.overrot_angle_rad = ang;
    nfo = cal_json_int_array(j, "folds", 1, INT32_MAX, folds, HYQ_CAL_MAX_FOLDS);
    REQ(nfo >= 1, "folds invalid");
    o.nfolds = nfo;
    for (n1 = 0; n1 < HYQ_CAL_MAX_FOLDS; ++n1) o.folds[n1] = n1 < nfo ? (int32_t)folds[n1] : 0;
    if (!cal_check_options(&o, err, cap)) goto fail_quiet;
    REQ(cal_json_int(j, NULL, "has_freq_ghz", 0, 1, &hf) && cal_json_int(j, NULL, "has_eps1", 0, 1, &he1) &&
        cal_json_int(j, NULL, "has_eps2", 0, 1, &he2) && cal_json_int(j, NULL, "has_t2star_input", 0, 1, &ht2s), "has_* flags invalid");
    REQ(cal_json_int(j, NULL, "cp_clipped_entities", 0, nq + np, &clip), "cp_clipped_entities invalid");
    /* NON-BLOCKING-01: synthesis (every mode but DIRECT_PTM) always records eps1 and eps2 */
    REQ(o.noise_order == HYQ_NOISE_DIRECT_PTM || (he1 == 1 && he2 == 1), "has_eps1 / has_eps2 must be 1 unless noise_order is DIRECT_PTM");
    b = cal_alloc((int32_t)nq, (int32_t)np, &o, (uint32_t)mask);
    if (!b) { cal_err(err, cap, "HYQ_E_MEMORY: cache bundle (%d qubits, %d pairs)", (int)nq, (int)np); goto fail_quiet; }
    n1 = cal_json_str_array(j, "gate1", gn1, CAL_G1_MAX);
    n2 = cal_json_str_array(j, "gate2", gn2, CAL_G2_MAX);
    REQ(n1 >= 0 && n2 >= 0 && names_match(gn1, n1, b->g1, b->g1n) && names_match(gn2, n2, b->g2, b->g2n), "gate1/gate2 lists disagree with native_mask");
    s = cal_json_str(j, NULL, "device_name");
    REQ(s && strlen(s) < sizeof(b->hw.device_name), "device_name invalid");
    memcpy(b->hw.device_name, s, strlen(s) + 1);
    s = cal_json_str(j, NULL, "calibration_timestamp");
    REQ(s && strlen(s) < sizeof(b->hw.calibration_timestamp), "calibration_timestamp invalid");
    memcpy(b->hw.calibration_timestamp, s, strlen(s) + 1);
    b->hw.virtual_rz = (int32_t)vrz; b->hw.temperature_k = tk;
    b->has_freq = (int32_t)hf; b->has_eps1 = (int32_t)he1; b->has_eps2 = (int32_t)he2; b->has_t2star_in = (int32_t)ht2s;
    b->cp_clipped = (int32_t)clip;
    pbytes = (uint64_t)b->L.total * sizeof(double);
    REQ(cal_json_int(j, NULL, "binary_bytes", 0, INT64_MAX, &iv) && (uint64_t)iv == CAL_HDR + pbytes, "binary_bytes disagrees with the table layout");
    s = cal_json_str(j, NULL, "fnv1a64_hex");
    REQ(s && strlen(s) == 16 && strspn(s, "0123456789abcdef") == 16, "fnv1a64_hex invalid");
    fsum = 0;
    for (i = 0; i < 16; ++i) fsum = (fsum << 4) | (uint64_t)(s[i] <= '9' ? s[i] - '0' : s[i] - 'a' + 10);
#undef REQ
    /* binary */
    f = fopen(pb, "rb");
    if (!f) { cal_err(err, cap, "HYQ_E_ARG: cannot open %s", pb); goto fail_quiet; }
    if (fread(hdr, 1, CAL_HDR, f) != CAL_HDR) { cal_err(err, cap, "HYQ_E_ARG: gates.hyqcal: truncated header"); goto fail_quiet; }
    if (memcmp(hdr, "HYQCAL01", 8) != 0) { cal_err(err, cap, "HYQ_E_ARG: gates.hyqcal: bad magic"); goto fail_quiet; }
    if (get32(hdr + 8) != 0x01020304u) { cal_err(err, cap, "HYQ_E_ARG: gates.hyqcal: bad endian tag"); goto fail_quiet; }
    if (get32(hdr + 12) != (uint32_t)HYQ_ABI) { cal_err(err, cap, "HYQ_E_ARG: gates.hyqcal: hyq_abi %u != %d", (unsigned)get32(hdr + 12), (int)HYQ_ABI); goto fail_quiet; }
    if (get32(hdr + 16) != (uint32_t)nq || get32(hdr + 20) != (uint32_t)np || get32(hdr + 24) != (uint32_t)o.nfolds ||
        get32(hdr + 28) != (uint32_t)b->g1n || get32(hdr + 32) != (uint32_t)b->g2n) { cal_err(err, cap, "HYQ_E_ARG: gates.hyqcal: header sizes disagree with manifest.json"); goto fail_quiet; }
    for (i = 36; i < 40; ++i) if (hdr[i]) { cal_err(err, cap, "HYQ_E_ARG: gates.hyqcal: reserved bytes not zero"); goto fail_quiet; }
    for (i = 56; i < 64; ++i) if (hdr[i]) { cal_err(err, cap, "HYQ_E_ARG: gates.hyqcal: reserved bytes not zero"); goto fail_quiet; }
    if (get64(hdr + 40) != pbytes) { cal_err(err, cap, "HYQ_E_ARG: gates.hyqcal: payload_bytes disagrees with the table layout"); goto fail_quiet; }
    hsum = get64(hdr + 48);
    if (hsum != fsum) { cal_err(err, cap, "HYQ_E_ARG: gates.hyqcal checksum disagrees with manifest.json"); goto fail_quiet; }
    if (pbytes && fread(b->pay, 1, (size_t)pbytes, f) != (size_t)pbytes) { cal_err(err, cap, "HYQ_E_ARG: gates.hyqcal: truncated payload"); goto fail_quiet; }
    {
        unsigned char extra;
        if (fread(&extra, 1, 1, f) != 0) { cal_err(err, cap, "HYQ_E_ARG: gates.hyqcal: trailing bytes after the payload"); goto fail_quiet; }
    }
    fclose(f); f = NULL;
    if (fnv1a64((const unsigned char *)b->pay, (size_t)pbytes) != hsum) { cal_err(err, cap, "HYQ_E_ARG: gates.hyqcal: payload checksum mismatch (corrupt file)"); goto fail_quiet; }
    if (!host_le()) swap8((unsigned char *)b->pay, b->L.total);
    for (i = 0; i < b->L.total; ++i) if (!isfinite(b->pay[i])) { cal_err(err, cap, "HYQ_E_ARG: gates.hyqcal: non-finite payload double at %lu", (unsigned long)i); goto fail_quiet; }
    {   /* the checksummed meta block must agree with manifest.json bit for bit */
        double want[CAL_META];
        cal_fill_meta(want, b);
        if (memcmp(want, b->pay + b->L.meta, sizeof(want)) != 0) { cal_err(err, cap, "HYQ_E_ARG: manifest.json disagrees with the gates.hyqcal metadata block"); goto fail_quiet; }
    }
    /* structural re-validation (a crafted file may carry a valid checksum) */
    {
        const double *p = b->pay;
        int32_t q, e;
        for (q = 0; q < nq; ++q) {
            const double T1 = p[b->L.T1 + q], T2 = p[b->L.T2 + q], T2s = p[b->L.T2s + q];
            if (!fin_pos(T1) || !fin_pos(T2) || !fin_pos(T2s) || T2 > 2 * T1 || T2s > 2 * T1 || !(p[b->L.t1 + q] >= 0) ||
                !(p[b->L.ro_u + q] >= 0 && p[b->L.ro_d + q] >= 0 && p[b->L.ro_u + q] + p[b->L.ro_d + q] < 1) ||
                !(p[b->L.eps1 + q] >= 0 && p[b->L.eps1 + q] < 1) || (hf && !fin_pos(p[b->L.freq + q]))) {
                cal_err(err, cap, "HYQ_E_ARG: gates.hyqcal: Q%d hardware table out of range", (int)q); goto fail_quiet;
            }
        }
        for (e = 0; e < np; ++e) {
            const double a = p[b->L.pairs + 2 * (size_t)e], c = p[b->L.pairs + 2 * (size_t)e + 1];
            if (!(a >= 0 && a < nq && c >= 0 && c < nq && a == floor(a) && c == floor(c) && a != c) ||
                !(p[b->L.t2 + e] >= 0) || !(p[b->L.eps2 + e] >= 0 && p[b->L.eps2 + e] < 1)) {
                cal_err(err, cap, "HYQ_E_ARG: gates.hyqcal: pair %d table out of range", (int)e); goto fail_quiet;
            }
            b->pairs_i[2 * e] = (int32_t)a; b->pairs_i[2 * e + 1] = (int32_t)c;
        }
        if (!cal_index_pairs(b)) { cal_err(err, cap, "HYQ_E_MEMORY: pair index"); goto fail_quiet; }
        for (e = 1; e < np; ++e) {
            const int32_t x = b->pair_sorted[e - 1], y = b->pair_sorted[e];
            if (b->pairs_i[2 * x] == b->pairs_i[2 * y] && b->pairs_i[2 * x + 1] == b->pairs_i[2 * y + 1]) { cal_err(err, cap, "HYQ_E_ARG: gates.hyqcal: duplicate directed pair"); goto fail_quiet; }
        }
    }
    cal_wire(b);
    cal_json_free(j); free(msrc);
    return b;
fail_quiet:
    if (f) fclose(f);
    cal_json_free(j); free(msrc); hyq_cal_destroy(b);
    return NULL;
}
