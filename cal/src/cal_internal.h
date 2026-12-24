/* cal/src/cal_internal.h - private bundle layout shared by cal_math.c, cal_parse.c and cal_cache.c (r015). */
#ifndef HYQ_CAL_INTERNAL_H
#define HYQ_CAL_INTERNAL_H

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

#include "hyq/cal.h"

/* every cal_* helper stays private to libhyq: only the hyq_cal_* ABI of cal.h is exported */
#if defined(__GNUC__)
#pragma GCC visibility push(hidden)
#endif

enum { CAL_G1_MAX = 2, CAL_G2_MAX = 4, CAL_MAX_QUBITS = 1024, CAL_MAX_PAIRS = 1 << 20 };

/* every double table lives in ONE contiguous allocation `pay` in the cache payload order (cal_layout) */
/* meta: 16 doubles at payload offset 0, covered by the checksum and cross-checked against manifest.json on load:
   [0] native_mask [1] virtual_rz [2] temperature_k [3] noise_order [4] two_q_noise_model [5] cp_policy [6] overrot_axis
   [7] overrot_angle_rad [8] nfolds [9..12] folds [13] cp_clipped [14] has_* bits [15] fnv1a32(device_name NUL timestamp) */
enum { CAL_META = 16 };
typedef struct {
    size_t meta, freq, T1, T2, T2s, eps1, t1, ro_u, ro_d, pairs, eps2, t2;
    size_t n1, n1s, n2u, n2t, n2us, n2ts, g1p, g1s, g2p, g2s;
    size_t total; /* doubles */
} cal_layout;

struct hyq_cal_bundle {
    hyq_hardware hw;           /* points into pay / pairs_i */
    hyq_cal_options opts;
    int32_t cp_clipped;
    int32_t has_freq, has_eps1, has_eps2, has_t2star_in; /* presence of optional input arrays */
    int32_t g1n, g1[CAL_G1_MAX];
    int32_t g2n, g2[CAL_G2_MAX];
    cal_layout L;
    double *pay;               /* L.total doubles */
    int32_t *pairs_i;          /* 2 * npairs */
    int32_t *pair_sorted;      /* edge indices sorted by (q0, q1) for find_pair */
};

/* layout of the payload for the given sizes; returns 0 on size overflow */
int cal_layout_for(cal_layout *L, int64_t nq, int64_t np, int64_t nf, int64_t g1n, int64_t g2n);
/* allocate an empty bundle (tables zero, hw pointers wired); NULL on failure */
hyq_cal_bundle *cal_alloc(int32_t nq, int32_t np, const hyq_cal_options *o, uint32_t native_mask);
void cal_fill_meta(double *meta, const hyq_cal_bundle *b); /* the meta block a bundle with these fields must carry */
void cal_wire(hyq_cal_bundle *b);       /* point hw arrays at pay / pairs_i, gst_ptm1 = n1, gst_ptm2 = n2u */
int cal_index_pairs(hyq_cal_bundle *b); /* build pair_sorted; 0 if out of memory */
int cal_check_options(const hyq_cal_options *o, char *err, size_t cap);
int cal_native_gates(uint32_t mask, int32_t *g1, int32_t *g1n, int32_t *g2, int32_t *g2n);
/* superop (32 or 512 doubles, interleaved) of a 1Q (k = 1) or 2Q (k = 2) PTM */
void cal_superop_of_ptm(const double *R, int k, double *S);

/* bounded whole-file read (NUL-terminated); NULL with a message on failure or when larger than max */
char *cal_read_file(const char *path, size_t max, size_t *len, char *err, size_t cap);
/* minimal view of the bounded JSON parser, for manifest.json */
typedef struct cal_json cal_json;
cal_json *cal_json_parse(const char *src, size_t n, char *err, size_t cap);
void cal_json_free(cal_json *j);
int cal_json_int(const cal_json *j, const char *obj, const char *key, int64_t lo, int64_t hi, int64_t *out);
int cal_json_num(const cal_json *j, const char *obj, const char *key, double *out);
const char *cal_json_str(const cal_json *j, const char *obj, const char *key);
int cal_json_int_array(const cal_json *j, const char *key, int64_t lo, int64_t hi, int64_t *out, int maxn);
int cal_json_str_array(const cal_json *j, const char *key, const char **out, int maxn);

void cal_err(char *buf, size_t cap, const char *fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 3, 4)))
#endif
    ;

#if defined(__GNUC__)
#pragma GCC visibility pop
#endif

#endif /* HYQ_CAL_INTERNAL_H */
