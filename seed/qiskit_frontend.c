// Transpile a parameterised circuit entirely through Qiskit's C API and hand back native gates whose
// angles are affine in the parameters: angle = off + sum coef*theta. All Qiskit calls live in this file.
// Input gate kinds: 0 RX, 1 RY, 2 RZ, 3 H, 4 X, 5 CX, 6 CZ. Output kinds as in noisy_core.cpp: 0 RZ, 1 SX, 2 X, 3 CZ.
#include <qiskit.h>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { double off; double* c; } Aff;
static int NP; static const char* S; static int bad;
static Aff mk(double v) { Aff a = {v, calloc(NP + 1, sizeof(double))}; return a; }
static int isconst(Aff a) { for (int i = 0; i < NP; i++) if (a.c[i] != 0) return 0; return 1; }
static void sp(void) { while (*S == ' ') S++; }
static Aff expr(void);
static Aff atom(void) {
  sp();
  if (*S == '(') { S++; Aff a = expr(); sp(); if (*S == ')') S++; else bad = 1; return a; }
  if (*S == '-') { S++; Aff a = atom(); a.off = -a.off; for (int i = 0; i < NP; i++) a.c[i] = -a.c[i]; return a; }
  if (*S == 't' && isdigit((unsigned char)S[1])) { char* e; long k = strtol(S + 1, &e, 10); S = e; Aff a = mk(0); if (k < NP) a.c[k] = 1; else bad = 1; return a; }
  char* e; double v = strtod(S, &e); if (e == S) { bad = 1; return mk(0); } S = e; return mk(v);
}
static Aff term(void) {
  Aff a = atom();
  for (;;) { sp(); if ((*S != '*' && *S != '/') || S[1] == '*') { if (*S == '*') bad = 1; return a; }
    int div = *S++ == '/'; Aff b = atom(); if (!isconst(b)) { if (div || !isconst(a)) bad = 1; Aff t = a; a = b; b = t; }
    double f = div ? 1 / b.off : b.off; a.off *= f; for (int i = 0; i < NP; i++) a.c[i] *= f; free(b.c); }
}
static Aff expr(void) {
  Aff a = term();
  for (;;) { sp(); if (*S != '+' && *S != '-') return a; double s = *S++ == '-' ? -1 : 1; Aff b = term(); a.off += s * b.off; for (int i = 0; i < NP; i++) a.c[i] += s * b.c[i]; free(b.c); }
}
// Returns the number of native gates, or -1 (message in err). Buffers must hold cap gates and capc coefficients.
int qf_compile(int n, int nops, const int* kind, const int* q0, const int* q1, const int* pidx, const double* scale, const double* offset, int nparams,
               int ndev, const double* eps1, const double* t1, int npairs, const int* pairs, const double* eps2, const double* t2, int level, long long seed,
               int cap, int capc, int* okind, int* oq0, int* oq1, int* oang, int* oangs, int* optr, int* oidx, double* ocoef, double* ooff, int* layout, char* err, int nerr) {
  static const QkGate G[7] = {QkGate_RX, QkGate_RY, QkGate_RZ, QkGate_H, QkGate_X, QkGate_CX, QkGate_CZ};
  QkTarget* T = qk_target_new(ndev); const QkGate g1[3] = {QkGate_RZ, QkGate_SX, QkGate_X};
  for (int k = 0; k < 3; k++) { QkTargetEntry* e = qk_target_entry_new(g1[k]); for (uint32_t q = 0; q < (uint32_t)ndev; q++) qk_target_entry_add_property(e, &q, 1, k ? t1[q] * 1e-6 : 0, k ? eps1[q] : 0); qk_target_add_instruction(T, e); }
  QkTargetEntry* cz = qk_target_entry_new(QkGate_CZ);
  for (int p = 0; p < npairs; p++) for (int s = 0; s < 2; s++) { uint32_t a[2] = {(uint32_t)pairs[2 * p + s], (uint32_t)pairs[2 * p + 1 - s]}; qk_target_entry_add_property(cz, a, 2, t2[p] * 1e-6, eps2[p]); }
  qk_target_add_instruction(T, cz);
  QkCircuit* c = qk_circuit_new(n, 0); char nm[32];
  // one symbol object per parameter: two symbols with the same name are different parameters to Qiskit
  QkParam** sym = calloc(nparams + 1, sizeof(QkParam*)); for (int i = 0; i < nparams; i++) { snprintf(nm, sizeof nm, "t%d", i); sym[i] = qk_param_new_symbol(nm); }
  for (int i = 0; i < nops; i++) { uint32_t q[2] = {(uint32_t)q0[i], (uint32_t)q1[i]};
    if (kind[i] < 3 && pidx[i] >= 0) {
      QkParam *t = sym[pidx[i]], *s = qk_param_from_double(scale[i]), *o = qk_param_from_double(offset[i]), *m = qk_param_zero(), *r = qk_param_zero();
      if (scale[i] == 1) qk_param_add(r, t, o); else { qk_param_mul(m, t, s); qk_param_add(r, m, o); }
      const QkParam* pp[1] = {offset[i] == 0 && scale[i] == 1 ? t : r}; qk_circuit_parameterized_gate(c, G[kind[i]], q, pp);
      qk_param_free(s); qk_param_free(o); qk_param_free(m); qk_param_free(r); }
    else qk_circuit_gate(c, G[kind[i]], q, kind[i] < 3 ? &offset[i] : NULL); }
  QkTranspileOptions o = qk_transpiler_default_options(); o.optimization_level = level; o.seed = seed; QkTranspileResult R; char* msg = NULL;
  QkExitCode x = qk_transpile(c, T, &o, &R, &msg); qk_circuit_free(c); qk_target_free(T); for (int i = 0; i < nparams; i++) qk_param_free(sym[i]); free(sym);
  if (x) { snprintf(err, nerr, "qk_transpile: %s", msg ? msg : "failed"); if (msg) qk_str_free(msg); return -1; }
  uint32_t* L = malloc(sizeof(uint32_t) * (ndev + n)); qk_transpile_layout_final_layout(R.layout, true, L); for (int i = 0; i < n; i++) layout[i] = L[i]; free(L);
  int m = 0, na = 0, nc = 0, fail = 0; NP = nparams; optr[0] = 0; size_t N = qk_circuit_num_instructions(R.circuit);
  for (size_t i = 0; i < N && !fail; i++) { QkCircuitInstruction in; qk_circuit_get_instruction(R.circuit, i, &in); int k = !strcmp(in.name, "rz") ? 0 : !strcmp(in.name, "sx") ? 1 : !strcmp(in.name, "x") ? 2 : !strcmp(in.name, "cz") ? 3 : -1;
    if (!strcmp(in.name, "barrier")) { qk_circuit_instruction_clear(&in); continue; }
    if (k < 0 || m >= cap) { snprintf(err, nerr, k < 0 ? "unexpected native gate %s" : "gate buffer too small at %s", in.name); fail = 1; }
    else { okind[m] = k; oq0[m] = in.qubits[0]; oq1[m] = k == 3 ? (int)in.qubits[1] : 0; oang[m] = 0;
      if (k == 0) { char* s = qk_param_str(in.params[0]); S = s; bad = 0; Aff a = expr(); sp(); if (*S) bad = 1;
        for (int j = 0; j < NP; j++) if (a.c[j] != 0) { if (nc >= capc) bad = 1; else { oidx[nc] = j; ocoef[nc++] = a.c[j]; } }
        if (bad) { snprintf(err, nerr, "angle is not affine in the parameters: %s", s); fail = 1; }
        oang[m] = na; ooff[na++] = a.off; optr[na] = nc; free(a.c); qk_str_free(s); }
      m++; }
    qk_circuit_instruction_clear(&in); }
  *oangs = na; qk_circuit_free(R.circuit); qk_transpile_layout_free(R.layout); return fail ? -1 : m;
}
