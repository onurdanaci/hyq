// sim/src/trajectories.hpp - HYQ_SIM_TRAJECTORIES (r014): noisy statevector quantum trajectories for n > 14 qubits
// (MAX_TRAJ_Q = 24), one trajectory per shot.
//
// Textual fragment, NOT a standalone header: #included by sim/src/hyq_sim.cpp inside its anonymous namespace right
// before do_run(), so it shares cd/CM/RM, BOp/Impl/QCal/PCal/Plan/Ctx, get_plan/bind_plan/twirl_inst, key6/u01 and
// the gate / noise helpers defined there.
//
// Noise model (identical to dm_run, the referee): idle relaxation (T2 or T2* by DD flag) on each wire before the
// op, the gate, then [over-rotation +] gate noise. Every non-DIRECT_PTM 1Q channel is one composed (u, d, c) channel
// (noise-math.md section 1) written as the identity-first Kraus set K0 = sqrt(w) I, K1 = diag(k10, k11), K2 =
// sqrt(u)|1><0|, K3 = sqrt(d)|0><1| with the cancellation-free dac_p / omc form of brief 1.1: P(K0) = w does not
// depend on the state, so a skip costs O(1). 2Q correlated depolarizing and the exact Pauli twirl are
// state-independent 16-Pauli draws; DIRECT_PTM tables become right-whitened Choi Kraus sets (state-dependent).
//
// Execution: whether a trajectory has *any* non-identity event before op i is a function of its keyed draws only.
// Each trajectory's first-event op index f_t is found by a draw-only prescan; trajectories are sorted by
// (plan, f_t, t) and split into contiguous per-thread ranges. Each thread advances a private noise-free "walker"
// statevector monotonically and branches every trajectory from it at f_t (copy + run the suffix with its draws);
// event-free trajectories share the walker's final state. Results per trajectory depend only on its keys and the
// fixed op sequence - never on the thread count or the partition - and are reduced sequentially in trajectory order
// (integer histograms / two-pass or Welford statistics), so every output is bitwise identical for any nthreads.
// 1Q unitaries (and Pauli errors) are kept as a lazy per-wire 2x2 product and folded into the next 2Q pass or the
// final measurement; a non-unitary Kraus jump is folded and flushed at once, so every pending product is unitary. All buffers are allocated before the OpenMP region (std::bad_alloc ->
// HYQ_E_MEMORY in the calling thread); nothing inside the region allocates or throws.

const uint64_t TJ_NOISE = 0x7a1e5eedULL, TJ_MEAS = 0x7a1e3ea5ULL, TJ_RO = 0x7a1e7e0aULL, TJ_BERN = 0x7a1ebe11ULL;
const uint64_t TJ_CHUNK = 4096;

// ------------------------------------------------------------------ offline channel data
struct TChan { bool on = false; double w = 1.0, k10 = 0.0, k11 = 0.0, u = 0.0, d = 0.0; };
// composed 1Q channel (duration tau, depolarizing p, order) as an identity-first Kraus set (brief 1.1)
TChan tchan(double tau, double T1, double T2, double pe, double p, int order) {
    TChan c;
    double u, d, cc; composed_udc(tau, T1, T2, pe, p, order, u, d, cc);
    const double lam = 1.0 - p, eta = -std::log1p(-p) + tau * (2.0 / T2 - 1.0 / T1);
    const double dac = (lam > 0.0 && eta > 0.0) ? -lam * std::exp(-tau / T1) * std::expm1(-eta) : 0.0;
    const double omc = -std::expm1(std::log1p(-p) - tau / T2);
    const double num = dac + u * d, skr = dac + omc * omc;
    c.u = u; c.d = d;
    if (skr > 1e-300) {
        const double rs = std::sqrt(skr);
        c.w = std::min(1.0, num / skr); c.k10 = (omc - u) / rs; c.k11 = (d - omc) / rs;
    }
    c.on = c.w < 1.0;
    return c;
}
struct TPauli { bool on = false; double cum[16] = {0}; };  // cumulative Pauli probabilities, digit 0 = op wire 0
// 2-qubit Pauli channel with PTM diagonal f_a: q_b = (1/16) sum_a (-1)^<a,b> f_a (symplectic form)
TPauli pauli_from_diag(const RM &N) {
    TPauli P; double q[16], tot = 0.0;
    for (int b = 0; b < 16; ++b) {
        double acc = 0.0;
        for (int a = 0; a < 16; ++a) {
            int anti = 0;
            for (int k = 0; k < 2; ++k) { const int x = (a >> 2 * k) & 3, y = (b >> 2 * k) & 3; anti += x && y && x != y; }
            acc += (anti & 1 ? -1.0 : 1.0) * N[(size_t)a * 17];
        }
        q[b] = std::max(0.0, acc / 16.0); tot += q[b];
    }
    double run = 0.0;
    for (int b = 0; b < 16; ++b) { run += q[b] / tot; P.cum[b] = run; }
    P.cum[15] = 1.0;
    P.on = P.cum[0] < 1.0;
    return P;
}
TPauli pauli_depol2(double p2) {
    TPauli P; const double q0 = 1.0 - 15.0 * p2 / 16.0;
    for (int b = 0; b < 16; ++b) P.cum[b] = q0 + b * (p2 / 16.0);
    P.cum[15] = 1.0;
    P.on = q0 < 1.0;
    return P;
}
// Hermitian eigendecomposition (cyclic complex Jacobi): A = V diag(ev) V^dagger, eigenvectors in the columns of V.
// Scale safe per Trap #33 (r014 polemos BLOCKER-02): A is pre-normalized by mx0 = max |Re|, |Im| so no pivot is
// subnormal, negligible pivots (|a_pq| <= 1e-30 of the scale) are skipped, the phase is renormalized to |ph| = 1,
// and the eigenvalues are scaled back by mx0 on exit.
void herm_eig(CM A, int m, std::vector<double> &ev, CM &V) {
    V = cm_id(m);
    double mx0 = 0.0;
    for (const cd &x : A) mx0 = std::max(mx0, std::max(std::fabs(x.real()), std::fabs(x.imag())));
    if (!(mx0 > 0.0) || !std::isfinite(mx0)) { ev.assign(m, 0.0); return; }
    for (cd &x : A) x /= mx0;
    double fro = 0.0;
    for (const cd &x : A) fro += std::norm(x);
    for (int sweep = 0; sweep < 100; ++sweep) {
        double off = 0.0;
        for (int p = 0; p < m; ++p) for (int q = p + 1; q < m; ++q) off += std::norm(A[(size_t)p * m + q]);
        if (off <= 1e-32 * fro) break;
        for (int p = 0; p < m; ++p) for (int q = p + 1; q < m; ++q) {
            const cd apq = A[(size_t)p * m + q];
            const double r = std::abs(apq);
            if (!(r > 1e-30)) { A[(size_t)p * m + q] = 0.0; A[(size_t)q * m + p] = 0.0; continue; }
            cd ph = std::conj(apq) / r;
            ph /= std::abs(ph);
            const cd phc = std::conj(ph);
            const double th = (A[(size_t)q * m + q].real() - A[(size_t)p * m + p].real()) / (2.0 * r);
            const double t = (th >= 0 ? 1.0 : -1.0) / (std::fabs(th) + std::sqrt(th * th + 1.0));
            const double c = 1.0 / std::sqrt(t * t + 1.0), s = t * c;
            for (int k = 0; k < m; ++k) {  // A <- A G, G = diag(1, ph) * real rotation on (p, q)
                const cd akp = A[(size_t)k * m + p], akq = A[(size_t)k * m + q];
                A[(size_t)k * m + p] = c * akp - s * ph * akq; A[(size_t)k * m + q] = s * akp + c * ph * akq;
                const cd vkp = V[(size_t)k * m + p], vkq = V[(size_t)k * m + q];
                V[(size_t)k * m + p] = c * vkp - s * ph * vkq; V[(size_t)k * m + q] = s * vkp + c * ph * vkq;
            }
            for (int k = 0; k < m; ++k) {  // A <- G^dagger A
                const cd apk = A[(size_t)p * m + k], aqk = A[(size_t)q * m + k];
                A[(size_t)p * m + k] = c * apk - s * phc * aqk; A[(size_t)q * m + k] = s * apk + c * phc * aqk;
            }
        }
    }
    ev.resize(m);
    for (int i = 0; i < m; ++i) ev[i] = mx0 * A[(size_t)i * m + i].real();
}
struct TKraus { int d = 0; std::vector<CM> K; };
// PTM (k qubits) -> Choi J -> clipped eigen-Kraus, sorted by weight, right-whitened K_m S^(-1/2) so sum K^dag K = I
TKraus kraus_of_ptm(const RM &R, int k) {
    const int d = 1 << k, d2 = d * d;
    CM J((size_t)d2 * d2, cd(0, 0));
    for (int a = 0; a < d2; ++a) for (int b = 0; b < d2; ++b) {
        const double w = R[(size_t)a * d2 + b] / d;
        if (w == 0.0) continue;
        CM Pa = pauli_k(k, a), Pb = pauli_k(k, b);
        for (int i = 0; i < d; ++i) for (int j = 0; j < d; ++j) for (int o = 0; o < d; ++o) for (int o2 = 0; o2 < d; ++o2)
            J[(size_t)(i * d + o) * d2 + (j * d + o2)] += w * Pb[(size_t)j * d + i] * Pa[(size_t)o * d + o2];
    }
    std::vector<double> ev; CM V;
    herm_eig(J, d2, ev, V);
    std::vector<int> idx(d2);
    for (int m = 0; m < d2; ++m) idx[m] = m;
    std::stable_sort(idx.begin(), idx.end(), [&](int x, int y) { return ev[x] > ev[y]; });
    const double emax = std::max(0.0, ev[idx[0]]);
    TKraus T; T.d = d;
    for (int m : idx) {
        const double e = std::max(0.0, ev[m]);
        if (!(e > 1e-15 * emax)) continue;
        CM K((size_t)d * d);
        for (int o = 0; o < d; ++o) for (int i = 0; i < d; ++i) K[(size_t)o * d + i] = std::sqrt(e) * V[(size_t)(i * d + o) * d2 + m];
        T.K.push_back(K);
    }
    CM S((size_t)d * d, cd(0, 0));
    for (const CM &K : T.K) { CM t = cm_mul(cm_dag(K, d), K, d); for (size_t x = 0; x < S.size(); ++x) S[x] += t[x]; }
    std::vector<double> se; CM W;
    herm_eig(S, d, se, W);
    CM Si((size_t)d * d, cd(0, 0));  // S^(-1/2) = W diag(se^-1/2) W^dagger
    for (int i = 0; i < d; ++i) for (int j = 0; j < d; ++j) {
        cd acc = 0;
        for (int m = 0; m < d; ++m) acc += W[(size_t)i * d + m] * (1.0 / std::sqrt(std::max(1e-15, se[m]))) * std::conj(W[(size_t)j * d + m]);
        Si[(size_t)i * d + j] = acc;
    }
    for (CM &K : T.K) K = cm_mul(K, Si, d);
    return T;
}

struct TOp {
    int two = 0, l0 = -1, l1 = -1;
    CM U;                    // 2x2 (1Q, over-rotation folded in) or 4x4 (2Q, local bit 0 = l0)
    TChan idle[2], ch[2];    // idle relaxation per wire; gate noise (1Q: ch[0]; 2Q: per-wire relaxation / local depol)
    TPauli pz;               // 2Q correlated depolarizing or exact Pauli twirl
    bool pauli_first = true; // DEPOL_FIRST: Pauli draw before the per-wire relaxation
    const TKraus *kr = nullptr;  // DIRECT_PTM (untwirled) Kraus set
};
struct TPlan { std::vector<TOp> ops; int n = 0; Ctx cx; };

void traj_build(const Impl *s, const std::vector<BOp> &ops, bool twirl_exact, std::map<int64_t, TKraus> &kc, std::vector<TOp> &out) {
    const int order = s->o.noise_order;
    for (const BOp &b : ops) {
        TOp t;
        t.two = is2q(b.gate) ? 1 : 0; t.l0 = b.l0; t.l1 = t.two ? b.l1 : -1;
        for (int w = 0; w < (t.two ? 2 : 1); ++w)
            if (b.idle[w] > 0) {
                const QCal &q = s->qc[w ? b.p1 : b.p0];
                t.idle[w] = tchan(b.idle[w], q.T1, (b.flags & HYQ_OP_FLAG_DD_PULSE) ? q.T2 : q.T2s, q.pe, 0.0, HYQ_NOISE_DEPOL_FIRST);
            }
        int k; t.U = gate_unitary(b.gate, b.a, k);
        if (!t.two) {
            if (!(b.gate == HYQ_RZ && s->vrz)) {
                if (s->o.overrot_axis != HYQ_OVERROT_NONE) t.U = cm_mul(s->Vu, t.U, 2);
                const QCal &q = s->qc[b.p0];
                if (order == HYQ_NOISE_DIRECT_PTM) {
                    const int64_t key = -1 - (int64_t)b.p0;
                    auto it = kc.find(key);
                    if (it == kc.end()) it = kc.emplace(key, kraus_of_ptm(RM(s->gst1.begin() + 16 * (size_t)b.p0, s->gst1.begin() + 16 * (size_t)(b.p0 + 1)), 1)).first;
                    t.kr = &it->second;
                } else {
                    t.ch[0] = tchan(q.kap1 * q.t1, q.T1, q.T2, q.pe, q.p1, order);
                }
            }
            out.push_back(t);
            continue;
        }
        bool rev = false; const int32_t e = pair_index(s, b.p0, b.p1, &rev);
        const PCal &p = s->pc[e];
        const QCal &q0 = s->qc[b.p0], &q1 = s->qc[b.p1];
        if (twirl_exact && (b.flags & HYQ_OP_FLAG_TWIRL_2Q)) {
            t.pz = pauli_from_diag(rev ? swap_digits16(p.N16) : p.N16);
        } else if (order == HYQ_NOISE_DIRECT_PTM) {
            const int64_t key = (int64_t)e * 2 + (rev ? 1 : 0);
            auto it = kc.find(key);
            if (it == kc.end()) {
                RM R(s->gst2.begin() + 256 * (size_t)e, s->gst2.begin() + 256 * (size_t)(e + 1));
                it = kc.emplace(key, kraus_of_ptm(rev ? swap_digits16(R) : R, 2)).first;
            }
            t.kr = &it->second;
        } else if (s->o.two_q_noise_model == HYQ_2Q_LOCAL_DEPOL) {
            const double pl = 1.0 - p.lamL;
            t.ch[0] = tchan(p.kap2 * p.t2, q0.T1, q0.T2, q0.pe, pl, order);
            t.ch[1] = tchan(p.kap2 * p.t2, q1.T1, q1.T2, q1.pe, pl, order);
        } else {
            t.pz = pauli_depol2(1.0 - p.lam2);
            t.ch[0] = tchan(p.kap2 * p.t2, q0.T1, q0.T2, q0.pe, 0.0, HYQ_NOISE_DEPOL_FIRST);
            t.ch[1] = tchan(p.kap2 * p.t2, q1.T1, q1.T2, q1.pe, 0.0, HYQ_NOISE_DEPOL_FIRST);
            t.pauli_first = order != HYQ_NOISE_THERMAL_FIRST;
        }
        out.push_back(t);
    }
}

// ------------------------------------------------------------------ statevector kernels (plain doubles: no __muldc3)
// v: 2^n complex as (re, im) pairs; M: dense row-major complex matrix
void tj_apply1(double *v, int n, int q, const cd *M) {
    const uint64_t N = 1ull << n, s = 1ull << q;
    const double a0 = M[0].real(), b0 = M[0].imag(), a1 = M[1].real(), b1 = M[1].imag();
    const double a2 = M[2].real(), b2 = M[2].imag(), a3 = M[3].real(), b3 = M[3].imag();
    for (uint64_t h = 0; h < N; h += 2 * s)
        for (uint64_t i = h; i < h + s; ++i) {
            double *x = v + 2 * i, *y = v + 2 * (i + s);
            const double xr = x[0], xi = x[1], yr = y[0], yi = y[1];
            x[0] = a0 * xr - b0 * xi + a1 * yr - b1 * yi; x[1] = a0 * xi + b0 * xr + a1 * yi + b1 * yr;
            y[0] = a2 * xr - b2 * xi + a3 * yr - b3 * yi; y[1] = a2 * xi + b2 * xr + a3 * yi + b3 * yr;
        }
}
void tj_apply2(double *v, int n, int a, int b, const cd *M) {
    const uint64_t N = 1ull << n, ta = 1ull << a, tb = 1ull << b, lo = std::min(ta, tb), hi = std::max(ta, tb);
    const uint64_t off[4] = {0, ta, tb, ta + tb};
    int col[4]; bool mono = true;
    for (int r = 0; r < 4 && mono; ++r) {
        col[r] = -1;
        for (int c = 0; c < 4; ++c) if (M[r * 4 + c] != cd(0, 0)) { if (col[r] >= 0) { mono = false; break; } col[r] = c; }
        if (col[r] < 0) mono = false;
    }
    double mr[16], mi[16];
    for (int x = 0; x < 16; ++x) { mr[x] = M[x].real(); mi[x] = M[x].imag(); }
    for (uint64_t h = 0; h < N; h += 2 * hi)
        for (uint64_t k = h; k < h + hi; k += 2 * lo)
            for (uint64_t i = k; i < k + lo; ++i) {
                double xr[4], xi[4];
                for (int c = 0; c < 4; ++c) { const double *z = v + 2 * (i + off[c]); xr[c] = z[0]; xi[c] = z[1]; }
                for (int r = 0; r < 4; ++r) {
                    double *z = v + 2 * (i + off[r]);
                    if (mono) {
                        const int c = col[r]; const double ar = mr[r * 4 + c], ai = mi[r * 4 + c];
                        z[0] = ar * xr[c] - ai * xi[c]; z[1] = ar * xi[c] + ai * xr[c];
                    } else {
                        double sr = 0, si = 0;
                        for (int c = 0; c < 4; ++c) { const double ar = mr[r * 4 + c], ai = mi[r * 4 + c]; sr += ar * xr[c] - ai * xi[c]; si += ar * xi[c] + ai * xr[c]; }
                        z[0] = sr; z[1] = si;
                    }
                }
            }
}
// reduced density matrix (unnormalized marginal) of wire q: r[0..3] = rho00, rho01, rho10, rho11
void tj_rho1(const double *v, int n, int q, cd *r) {
    const uint64_t N = 1ull << n, s = 1ull << q;
    double r00 = 0, r11 = 0, cr = 0, ci = 0;
    for (uint64_t h = 0; h < N; h += 2 * s)
        for (uint64_t i = h; i < h + s; ++i) {
            const double *x = v + 2 * i, *y = v + 2 * (i + s);
            r00 += x[0] * x[0] + x[1] * x[1]; r11 += y[0] * y[0] + y[1] * y[1];
            cr += x[0] * y[0] + x[1] * y[1]; ci += x[1] * y[0] - x[0] * y[1];  // x conj(y)
        }
    r[0] = r00; r[1] = cd(cr, ci); r[2] = cd(cr, -ci); r[3] = r11;
}
// reduced density matrix of wires (a = local bit 0, b = local bit 1), 4x4 row-major
void tj_rho2(const double *v, int n, int a, int b, cd *r) {
    const uint64_t N = 1ull << n, ta = 1ull << a, tb = 1ull << b, lo = std::min(ta, tb), hi = std::max(ta, tb);
    const uint64_t off[4] = {0, ta, tb, ta + tb};
    double ar[16] = {0}, ai[16] = {0};
    for (uint64_t h = 0; h < N; h += 2 * hi)
        for (uint64_t k = h; k < h + hi; k += 2 * lo)
            for (uint64_t i = k; i < k + lo; ++i) {
                double xr[4], xi[4];
                for (int c = 0; c < 4; ++c) { const double *z = v + 2 * (i + off[c]); xr[c] = z[0]; xi[c] = z[1]; }
                for (int x = 0; x < 4; ++x) for (int y = 0; y < 4; ++y) {  // psi_x conj(psi_y)
                    ar[x * 4 + y] += xr[x] * xr[y] + xi[x] * xi[y]; ai[x * 4 + y] += xi[x] * xr[y] - xr[x] * xi[y];
                }
            }
    for (int x = 0; x < 16; ++x) r[x] = cd(ar[x], ai[x]);
}
void m2mul(const cd *A, const cd *B, cd *C) {  // C = A B (2x2); C may alias neither
    C[0] = A[0] * B[0] + A[1] * B[2]; C[1] = A[0] * B[1] + A[1] * B[3];
    C[2] = A[2] * B[0] + A[3] * B[2]; C[3] = A[2] * B[1] + A[3] * B[3];
}
void m2lmul(cd *P, const cd *G) { cd t[4]; m2mul(G, P, t); for (int i = 0; i < 4; ++i) P[i] = t[i]; }  // P <- G P

// per-trajectory lazy state: statevector + pending 2x2 per wire (pid: pending is the identity). Invariant: every
// pending product is unitary (jumps are flushed), so a wire's reduced matrix traced on v is exact.
struct TState {
    double *v = nullptr;
    int n = 0;
    cd pend[MAX_TRAJ_Q][4];
    bool pid[MAX_TRAJ_Q];
    void reset1(int q) { pend[q][0] = 1.0; pend[q][1] = 0.0; pend[q][2] = 0.0; pend[q][3] = 1.0; pid[q] = true; }
    void reset_all() { for (int q = 0; q < n; ++q) reset1(q); }
    void fold(int q, const cd *G) { m2lmul(pend[q], G); pid[q] = false; }
    void flush(int q) { if (!pid[q]) tj_apply1(v, n, q, pend[q]); reset1(q); }
    void flush_all() { for (int q = 0; q < n; ++q) flush(q); }
    void copy_from(const TState &o) {
        std::memcpy(v, o.v, sizeof(double) * (2ull << n));
        for (int q = 0; q < n; ++q) { for (int k = 0; k < 4; ++k) pend[q][k] = o.pend[q][k]; pid[q] = o.pid[q]; }
    }
    void init_zero() { std::memset(v, 0, sizeof(double) * (2ull << n)); v[0] = 1.0; reset_all(); }
};
const cd TJ_PAULI[4][4] = {{1.0, 0.0, 0.0, 1.0}, {0.0, 1.0, 1.0, 0.0}, {0.0, cd(0, -1), cd(0, 1), 0.0}, {1.0, 0.0, 0.0, -1.0}};
const double TJ_RS2 = 0.70710678118654752440;

// gate: 1Q unitaries fold into the pending product; a 2Q gate absorbs both pendings (U (P0 (x) P1), P0 on the low bit)
void tj_gate(TState &S, const TOp &t) {
    if (!t.two) { S.fold(t.l0, t.U.data()); return; }
    const cd *U = t.U.data();
    if (S.pid[t.l0] && S.pid[t.l1]) { tj_apply2(S.v, S.n, t.l0, t.l1, U); return; }
    const cd *P0 = S.pend[t.l0], *P1 = S.pend[t.l1];
    cd K[16], M[16];
    for (int r1 = 0; r1 < 2; ++r1) for (int r0 = 0; r0 < 2; ++r0) for (int c1 = 0; c1 < 2; ++c1) for (int c0 = 0; c0 < 2; ++c0)
        K[(r1 * 2 + r0) * 4 + (c1 * 2 + c0)] = P1[r1 * 2 + c1] * P0[r0 * 2 + c0];
    for (int r = 0; r < 4; ++r) for (int c = 0; c < 4; ++c) {
        cd acc = 0.0;
        for (int k = 0; k < 4; ++k) acc += U[r * 4 + k] * K[k * 4 + c];
        M[r * 4 + c] = acc;
    }
    tj_apply2(S.v, S.n, t.l0, t.l1, M);
    S.reset1(t.l0); S.reset1(t.l1);
}
// reduced 2x2 of wire q with its pending applied: rp = P rho P^dagger
void tj_rho1p(const TState &S, int q, cd *rp) {
    cd r[4]; tj_rho1(S.v, S.n, q, r);
    if (S.pid[q]) { for (int k = 0; k < 4; ++k) rp[k] = r[k]; return; }
    const cd *P = S.pend[q];
    const cd Pd[4] = {std::conj(P[0]), std::conj(P[2]), std::conj(P[1]), std::conj(P[3])};
    cd t1[4]; m2mul(P, r, t1); m2mul(t1, Pd, rp);
}
// identity-first channel on wire q with the draw u: K0 (prob w, state independent) is a no-op; otherwise pick
// K1 / K2 / K3 by their populations-only probabilities and fold K_k / sqrt(p_k) into the pending product
void tj_chan(TState &S, int q, const TChan &c, double u) {
    if (!c.on || u < c.w) return;
    cd rp[4]; tj_rho1p(S, q, rp);
    const double N0 = std::max(0.0, rp[0].real()), N1 = std::max(0.0, rp[3].real());
    const double p[3] = {c.k10 * c.k10 * N0 + c.k11 * c.k11 * N1, c.u * N0, c.d * N1};
    const double tot = p[0] + p[1] + p[2];
    if (!(tot > 0.0)) return;
    const double x = std::min(1.0, (u - c.w) / (1.0 - c.w)) * tot;
    int k = 0;
    if (x >= p[0]) k = x >= p[0] + p[1] ? 2 : 1;
    while (p[k] <= 0.0) k = (k + 2) % 3;  // a zero-probability branch is never chosen (tot > 0)
    cd M[4] = {0.0, 0.0, 0.0, 0.0};
    const double sc = 1.0 / std::sqrt(p[k]);
    if (k == 0) { M[0] = c.k10 * sc; M[3] = c.k11 * sc; }
    else if (k == 1) M[2] = std::sqrt(c.u) * sc;
    else M[1] = std::sqrt(c.d) * sc;
    // a jump is non-unitary: apply it to v now, so every pending product stays unitary and the reduced
    // matrices of other wires (traced on v) stay exact (r014 polemos BLOCKER-01)
    S.fold(q, M);
    S.flush(q);
}
void tj_pauli(TState &S, int l0, int l1, const TPauli &P, double u) {
    if (!P.on || u < P.cum[0]) return;
    int b = 1;
    while (b < 15 && u >= P.cum[b]) ++b;
    if (b & 3) S.fold(l0, TJ_PAULI[b & 3]);
    if (b >> 2) S.fold(l1, TJ_PAULI[b >> 2]);
}
// state-dependent Kraus set (DIRECT_PTM): 1Q folds into the pending product, 2Q (pendings already absorbed by the
// gate) is one dense 4x4 pass
void tj_kraus(TState &S, const TOp &t, double u) {
    const TKraus &T = *t.kr;
    const int d = T.d, m = (int)T.K.size();
    cd r[16];
    if (d == 2) tj_rho1p(S, t.l0, r); else tj_rho2(S.v, S.n, t.l0, t.l1, r);
    double p[16], tot = 0.0;
    for (int j = 0; j < m; ++j) {
        const cd *K = T.K[j].data();
        double acc = 0.0;
        for (int o = 0; o < d; ++o) {
            cd row = 0.0;
            for (int i = 0; i < d; ++i) {
                cd ri = 0.0;
                for (int k = 0; k < d; ++k) ri += r[i * d + k] * std::conj(K[o * d + k]);
                row += K[o * d + i] * ri;
            }
            acc += row.real();
        }
        p[j] = std::max(0.0, acc); tot += p[j];
    }
    if (!(tot > 0.0)) return;
    const double x = u * tot;
    int k = 0; double run = p[0];
    while (k + 1 < m && (x >= run || p[k] <= 0.0)) run += p[++k];
    while (p[k] <= 0.0 && k > 0) --k;
    const double sc = 1.0 / std::sqrt(p[k]);
    cd M[16];
    for (int i = 0; i < d * d; ++i) M[i] = T.K[k][i] * sc;
    if (d == 2) { S.fold(t.l0, M); S.flush(t.l0); }  // non-unitary: flush (BLOCKER-01)
    else tj_apply2(S.v, S.n, t.l0, t.l1, M);
}

struct TKey { uint64_t seed, req, item, t; };
inline double tjd(const TKey &k, uint64_t op, uint64_t sub) { return u01(key6(k.seed ^ TJ_NOISE, k.req, k.item, k.t, op, sub)); }
// does op i of trajectory k carry a non-identity event? (draws only - never the state)
bool tj_event(const TOp &t, const TKey &k, uint64_t i) {
    for (int w = 0; w < 2; ++w) if (t.idle[w].on && tjd(k, i, w) >= t.idle[w].w) return true;
    if (t.kr) return true;
    if (t.ch[0].on && tjd(k, i, 2) >= t.ch[0].w) return true;
    if (t.ch[1].on && tjd(k, i, 3) >= t.ch[1].w) return true;
    if (t.pz.on && tjd(k, i, 4) >= t.pz.cum[0]) return true;
    return false;
}
// noisy op (dm_run order): idle relaxation per wire, gate, then gate noise
void tj_op(TState &S, const TOp &t, const TKey &k, uint64_t i) {
    if (t.idle[0].on) tj_chan(S, t.l0, t.idle[0], tjd(k, i, 0));
    if (t.idle[1].on) tj_chan(S, t.l1, t.idle[1], tjd(k, i, 1));
    tj_gate(S, t);
    if (t.kr) { tj_kraus(S, t, tjd(k, i, 2)); return; }
    if (t.pz.on && t.pauli_first) tj_pauli(S, t.l0, t.l1, t.pz, tjd(k, i, 4));
    if (t.ch[0].on) tj_chan(S, t.l0, t.ch[0], tjd(k, i, 2));
    if (t.ch[1].on) tj_chan(S, t.l1, t.ch[1], tjd(k, i, 3));
    if (t.pz.on && !t.pauli_first) tj_pauli(S, t.l0, t.l1, t.pz, tjd(k, i, 4));
}

// ------------------------------------------------------------------ measurement / expectation on a raw statevector
uint64_t tj_draw_sv(const double *v, uint64_t N, double u) {
    double tot = 0.0;
    for (uint64_t c = 0; c < N; ++c) tot += v[2 * c] * v[2 * c] + v[2 * c + 1] * v[2 * c + 1];
    const double x = u * tot;
    double run = 0.0; uint64_t last = 0;
    for (uint64_t c = 0; c < N; ++c) {
        const double pc = v[2 * c] * v[2 * c] + v[2 * c + 1] * v[2 * c + 1];
        if (pc > 0.0) { last = c; run += pc; if (x < run) return c; }
    }
    return last;
}
// in place: v[0..N-1] <- cumulative probabilities (the walker's final state is shared by every event-free trajectory)
void tj_make_cdf(double *v, uint64_t N) {
    double run = 0.0;
    for (uint64_t c = 0; c < N; ++c) { run += v[2 * c] * v[2 * c] + v[2 * c + 1] * v[2 * c + 1]; v[c] = run; }
}
uint64_t tj_draw_cdf(const double *cdf, uint64_t N, double u) {
    const double x = u * cdf[N - 1];
    uint64_t c = (uint64_t)(std::upper_bound(cdf, cdf + N, x) - cdf);
    if (c >= N) c = N - 1;
    while (c > 0 && cdf[c] == (c ? cdf[c - 1] : 0.0)) --c;  // never land on a zero-probability index
    return c;
}
double tj_expect(const double *v, int n, uint64_t x, uint64_t z) {
    const uint64_t N = 1ull << n;
    double ar = 0.0, ai = 0.0;
    for (uint64_t c = 0; c < N; ++c) {
        const double sg = (popc(z & c) & 1) ? -1.0 : 1.0;
        const double *a = v + 2 * (c ^ x), *b = v + 2 * c;  // conj(a) * b
        ar += sg * (a[0] * b[0] + a[1] * b[1]); ai += sg * (a[0] * b[1] - a[1] * b[0]);
    }
    const cd r = ipow(popc(x & z)) * cd(ar, ai);
    return r.real();
}
// readout-dressed <P> (same expansion as expect_ro, no heap)
double tj_expect_ro(const double *v, int n, const Ctx &cx, uint64_t x, uint64_t z) {
    const uint64_t S = x | z;
    int fr[64], m = 0;
    uint64_t must = 0;
    double wm = 1.0;
    for (int k = 0; k < cx.nl; ++k) {
        if (!((S >> k) & 1ull)) continue;
        if (cx.h[k] == 0.0) { must |= 1ull << k; wm *= cx.g[k]; } else fr[m++] = k;
    }
    double tot = 0.0;
    for (uint64_t t = 0; t < (1ull << m); ++t) {
        uint64_t T = must; double w = wm;
        for (int j = 0; j < m; ++j) {
            if ((t >> j) & 1) { T |= 1ull << fr[j]; w *= cx.g[fr[j]]; }
            else w *= cx.h[fr[j]];
        }
        if (w == 0.0) continue;
        uint64_t lx = 0, lz = 0;
        for (int k = 0; k < cx.nl; ++k) if ((T >> k) & 1ull) {
            if ((x >> k) & 1ull) lx |= 1ull << cx.lmap[k];
            if ((z >> k) & 1ull) lz |= 1ull << cx.lmap[k];
        }
        tot += w * tj_expect(v, n, lx, lz);
    }
    return tot;
}

// ------------------------------------------------------------------ one item
struct TJob {
    const Impl *s = nullptr;
    TKey key0;
    std::vector<std::vector<TOp>> plans;
    int n = 0, ns = 1, mode = 0;  // mode 0: outcome histogram (COUNTS / QWC), 1: Bernoulli per term, 2: analytic
    Ctx cx;
    int rot[MAX_TRAJ_Q];                 // QWC basis change per local wire: 0 none, 1 X (H), 2 Y (H Sdg)
    size_t nobs = 0;
    std::vector<uint64_t> tx, tz;
    std::vector<double> tc;
    std::vector<size_t> tobs;     // owning observable of each non-identity term
    std::vector<double> cid;      // identity coefficient sum per observable
};
uint64_t tj_logical(const TJob &J, uint64_t c, uint64_t t) {
    uint64_t b = 0;
    for (int k = 0; k < J.cx.nl; ++k) {
        int bit = (int)((c >> J.cx.lmap[k]) & 1ull);
        const double pf = bit ? J.cx.rd[k] : J.cx.ru[k];
        if (pf > 0.0 && u01(key6(J.key0.seed ^ TJ_RO, J.key0.req, J.key0.item, t, (uint64_t)k, 0)) < pf) bit ^= 1;
        if (bit) b |= 1ull << k;
    }
    return b;
}
void tj_finalize(const TJob &J, TState &S) {
    if (J.mode == 0) {
        static const cd H[4] = {TJ_RS2, TJ_RS2, TJ_RS2, -TJ_RS2};
        static const cd HS[4] = {TJ_RS2, cd(0, -TJ_RS2), TJ_RS2, cd(0, TJ_RS2)};  // H * diag(1, -i)
        for (int q = 0; q < J.n; ++q) if (J.rot[q]) S.fold(q, J.rot[q] == 1 ? H : HS);
    }
    S.flush_all();
}
// per-trajectory values from its expectations e[term]: Bernoulli (vals[j]) or analytic (vals[j], vals[nobs + j])
void tj_values(const TJob &J, uint64_t t, const double *e, double *vals) {
    for (size_t j = 0; j < J.nobs; ++j) { vals[j] = J.cid[j]; if (J.mode == 2) vals[J.nobs + j] = 0.0; }
    for (size_t a = 0; a < J.tc.size(); ++a) {
        const size_t j = J.tobs[a];
        const double c = J.tc[a];
        if (J.mode == 2) { vals[j] += c * e[a]; vals[J.nobs + j] += c * c * std::max(0.0, 1.0 - e[a] * e[a]); }
        else {
            const double pp = std::min(1.0, std::max(0.0, (1.0 + e[a]) / 2.0));
            vals[j] += u01(key6(J.key0.seed ^ TJ_BERN, J.key0.req, J.key0.item, t, (uint64_t)j, (uint64_t)a)) < pp ? c : -c;
        }
    }
}

struct TThread { std::vector<double> wv, tv, ew, et; };

// run trajectories [base, base + cnt) of the item; per-trajectory results land in okey / oval at (t - base)
void tj_chunk(const TJob &J, uint64_t base, uint64_t cnt, int nt, std::vector<TThread> &thr, std::vector<uint32_t> &fpos,
              std::vector<uint32_t> &ord, std::vector<uint64_t> &okey, std::vector<double> &oval) {
    const int64_t C = (int64_t)cnt;
#pragma omp parallel for num_threads(nt) schedule(static)
    for (int64_t j = 0; j < C; ++j) {
        TKey k = J.key0; k.t = base + (uint64_t)j;
        const std::vector<TOp> &ops = J.plans[k.t % (uint64_t)J.ns];
        uint32_t f = (uint32_t)ops.size();
        for (uint32_t i = 0; i < (uint32_t)ops.size(); ++i) if (tj_event(ops[i], k, i)) { f = i; break; }
        fpos[(size_t)j] = f;
    }
    for (uint64_t j = 0; j < cnt; ++j) ord[j] = (uint32_t)j;
    const uint64_t ns = (uint64_t)J.ns;
    std::sort(ord.begin(), ord.begin() + (ptrdiff_t)cnt, [&](uint32_t a, uint32_t b) {
        const uint64_t pa = (base + a) % ns, pb = (base + b) % ns;
        if (pa != pb) return pa < pb;
        if (fpos[a] != fpos[b]) return fpos[a] < fpos[b];
        return a < b;
    });
    const int ntu = (int)std::min<uint64_t>((uint64_t)nt, cnt);
    const uint64_t N = 1ull << J.n;
    const size_t nv = J.mode == 2 ? 2 * J.nobs : J.nobs, nterm = J.tc.size();
#pragma omp parallel num_threads(ntu)
    {
        int tid = 0;
#ifdef _OPENMP
        tid = omp_get_thread_num();
#endif
        TThread &T = thr[(size_t)tid];
        TState W, X;
        W.n = X.n = J.n; W.v = T.wv.data(); X.v = T.tv.data();
        int64_t wplan = -1; uint32_t wpos = 0; bool wfinal = false;
        for (uint64_t pos = (uint64_t)tid; pos < cnt; pos += (uint64_t)ntu) {
            const uint32_t j = ord[pos];
            TKey k = J.key0; k.t = base + j;
            const int64_t pl = (int64_t)(k.t % ns);
            const std::vector<TOp> &ops = J.plans[(size_t)pl];
            if (pl != wplan) { W.init_zero(); wplan = pl; wpos = 0; wfinal = false; }
            const uint32_t f = fpos[j];
            const double *e = nullptr;
            uint64_t c = 0;
            const double um = u01(key6(J.key0.seed ^ TJ_MEAS, J.key0.req, J.key0.item, k.t, 0, 0));
            if (f >= (uint32_t)ops.size()) {  // event-free: the walker's final state
                if (!wfinal) {
                    for (; wpos < (uint32_t)ops.size(); ++wpos) tj_gate(W, ops[wpos]);
                    tj_finalize(J, W);
                    if (J.mode == 0) tj_make_cdf(W.v, N);
                    else for (size_t a = 0; a < nterm; ++a) T.ew[a] = tj_expect_ro(W.v, J.n, J.cx, J.tx[a], J.tz[a]);
                    wfinal = true;
                }
                if (J.mode == 0) c = tj_draw_cdf(W.v, N, um); else e = T.ew.data();
            } else {
                for (; wpos < f; ++wpos) tj_gate(W, ops[wpos]);
                X.copy_from(W);
                for (uint32_t i = f; i < (uint32_t)ops.size(); ++i) tj_op(X, ops[i], k, i);
                tj_finalize(J, X);
                if (J.mode == 0) c = tj_draw_sv(X.v, N, um);
                else { for (size_t a = 0; a < nterm; ++a) T.et[a] = tj_expect_ro(X.v, J.n, J.cx, J.tx[a], J.tz[a]); e = T.et.data(); }
            }
            if (J.mode == 0) okey[j] = tj_logical(J, c, k.t);
            else tj_values(J, k.t, e, oval.data() + (size_t)j * nv);
        }
    }
}

// the HYQ_SIM_TRAJECTORIES item: plans -> chunks of TJ_CHUNK trajectories -> sequential, trajectory-ordered reduction
int traj_item(Impl *s, uint64_t req_id, size_t ii, const hyq_item &it, hyq_result &r) {
    TJob J; J.s = s;
    J.key0.seed = s->seed; J.key0.req = req_id; J.key0.item = ii; J.key0.t = 0;
    J.ns = s->o.twirl_samples > 0 ? s->o.twirl_samples : 1;
    const bool exact = s->o.twirl_samples == 0;
    std::map<int64_t, TKraus> kc;
    J.plans.resize((size_t)J.ns);
    TwirlShape tws;
    for (int smp = 0; smp < J.ns; ++smp) {
        const Plan *p = nullptr;
        const int rc = get_plan(s, it, exact ? 0 : twirl_inst(s, req_id, ii, it, smp), &p);
        if (rc < 0) return rc;
        if (smp == 0) tws.take(*p);
        else if (!tws.same(*p)) return fail(s, HYQ_E_BACKEND, TWIRL_SHAPE_MSG);
        std::vector<BOp> ops; bind_plan(*p, it.theta, ops);
        const int n = (int)p->act.size();
        if (smp == 0) {
            J.n = n;
            Ctx &cx = J.cx;
            cx.nl = p->nlog; cx.lmap.resize(p->nlog); cx.g.resize(p->nlog); cx.h.resize(p->nlog); cx.ru.resize(p->nlog); cx.rd.resize(p->nlog);
            for (int k = 0; k < p->nlog; ++k) {
                const int32_t ph = p->layout[k];
                cx.lmap[k] = p->loc[ph];
                cx.ru[k] = s->qc[ph].ru; cx.rd[k] = s->qc[ph].rd;
                cx.g[k] = 1 - cx.ru[k] - cx.rd[k]; cx.h[k] = cx.rd[k] - cx.ru[k];
            }
        } else if (n != J.n) return fail(s, HYQ_E_BACKEND, "twirl instances disagree on the active qubit count");
        traj_build(s, ops, exact, kc, J.plans[(size_t)smp]);
    }
    if (J.n > MAX_TRAJ_Q) return fail(s, HYQ_E_UNSUPPORTED, "too many active qubits for HYQ_SIM_TRAJECTORIES");
    for (int q = 0; q < MAX_TRAJ_Q; ++q) J.rot[q] = 0;
    if (it.kind == HYQ_AVERAGES) {
        J.nobs = it.nobs;
        J.cid.assign(J.nobs, 0.0);
        std::vector<int> letter((size_t)J.cx.nl, 0);
        bool qwc = true;
        for (size_t j = 0; j < it.nobs; ++j)
            for (size_t t = 0; t < it.obs[j].nterms; ++t) {
                const hyq_pauli &pt = it.obs[j].terms[t];
                if (!(pt.x | pt.z)) { J.cid[j] += pt.coeff; continue; }
                J.tx.push_back(pt.x); J.tz.push_back(pt.z); J.tc.push_back(pt.coeff); J.tobs.push_back(j);
                for (int k = 0; k < J.cx.nl; ++k) {
                    const int xb = (int)((pt.x >> k) & 1ull), zb = (int)((pt.z >> k) & 1ull);
                    const int L = xb && zb ? 2 : xb ? 1 : zb ? 3 : 0;
                    if (!L) continue;
                    if (letter[(size_t)k] && letter[(size_t)k] != L) qwc = false;
                    letter[(size_t)k] = L;
                }
            }
        J.mode = s->o.analytic_shots == 1 ? 2 : qwc ? 0 : 1;
        if (J.mode == 0)
            for (int k = 0; k < J.cx.nl; ++k) J.rot[J.cx.lmap[k]] = letter[(size_t)k] == 1 ? 1 : letter[(size_t)k] == 2 ? 2 : 0;
    }
    // threads: explicit nthreads is honoured; the default is capped so the 2 statevectors per thread stay <= 2 GiB
    int nt = 1;
#ifdef _OPENMP
    nt = s->nthreads > 0 ? s->nthreads : omp_get_max_threads();
    if (s->nthreads == 0 && J.n >= 21) nt = std::max(1, std::min(nt, (int)((2ull << 30) / (2ull * (16ull << J.n)))));
#endif
    const uint64_t shots = it.shots, chunk = std::min<uint64_t>(shots, TJ_CHUNK);
    nt = (int)std::max<uint64_t>(1, std::min<uint64_t>((uint64_t)nt, chunk));
    const size_t nv = J.mode == 2 ? 2 * J.nobs : J.nobs;
    const bool skip = it.kind == HYQ_AVERAGES && J.nobs == 0;
    // every buffer is allocated here, outside the OpenMP regions (bad_alloc -> HYQ_E_MEMORY in v_run)
    std::vector<TThread> thr((size_t)nt);
    if (!skip)
        for (TThread &T : thr) { T.wv.assign(2ull << J.n, 0.0); T.tv.assign(2ull << J.n, 0.0); T.ew.assign(J.tc.size(), 0.0); T.et.assign(J.tc.size(), 0.0); }
    std::vector<uint32_t> fpos(chunk), ord(chunk);
    std::vector<uint64_t> okey(J.mode == 0 ? chunk : 0);
    std::vector<double> oval(J.mode == 0 ? 0 : chunk * nv);
    std::map<uint64_t, uint64_t> hist;
    std::vector<double> wmean(J.nobs, 0.0), wm2(J.nobs, 0.0), wsum(J.nobs, 0.0);
    for (uint64_t base = 0; base < shots && !skip; base += chunk) {
        const uint64_t cnt = std::min(chunk, shots - base);
        tj_chunk(J, base, cnt, nt, thr, fpos, ord, okey, oval);
        if (J.mode == 0) { for (uint64_t j = 0; j < cnt; ++j) ++hist[okey[j]]; continue; }
        for (uint64_t j = 0; j < cnt; ++j) {  // sequential Welford in trajectory order
            const double cntd = (double)(base + j + 1);
            const double *vals = oval.data() + j * nv;
            for (size_t o = 0; o < J.nobs; ++o) {
                const double dlt = vals[o] - wmean[o];
                wmean[o] += dlt / cntd;
                wm2[o] += dlt * (vals[o] - wmean[o]);
                if (J.mode == 2) wsum[o] += vals[J.nobs + o];
            }
        }
    }
    const double sh = (double)shots;
    std::memset(&r, 0, sizeof(r));
    uint32_t fl = 0;
    if (it.kind == HYQ_COUNTS) {
        for (const auto &kv : hist) { s->keys[ii].push_back(kv.first); s->counts[ii].push_back(kv.second); }
        r.nkeys = s->keys[ii].size(); r.keys = s->keys[ii].data(); r.counts = s->counts[ii].data();
    } else {
        s->mean[ii].assign(J.nobs, 0.0); s->var[ii].assign(J.nobs, 0.0);
        for (size_t j = 0; j < J.nobs && !skip; ++j) {
            if (J.mode == 0) {  // two-pass weighted mean / variance over the sorted outcome histogram
                std::vector<double> vals; vals.reserve(hist.size());
                double sum = 0.0;
                for (const auto &kv : hist) {
                    double val = J.cid[j];
                    for (size_t a = 0; a < J.tc.size(); ++a)
                        if (J.tobs[a] == j) val += J.tc[a] * ((popc((J.tx[a] | J.tz[a]) & kv.first) & 1) ? -1.0 : 1.0);
                    vals.push_back(val); sum += (double)kv.second * val;
                }
                const double mu = sum / sh;
                double ss = 0.0; size_t q = 0;
                for (const auto &kv : hist) { const double dv = vals[q++] - mu; ss += (double)kv.second * dv * dv; }
                s->mean[ii][j] = mu;
                s->var[ii][j] = shots > 1 ? ss / (sh - 1) / sh : 0.0;
            } else {
                s->mean[ii][j] = wmean[j];
                const double between = shots > 1 ? wm2[j] / (sh - 1) / sh : 0.0;
                s->var[ii][j] = between + (J.mode == 2 ? wsum[j] / (sh * sh) : 0.0);
            }
        }
        if (J.mode != 0) fl |= HYQ_FLAG_SYNTHETIC_SHOTS;  // Honesty Rule #1: not one QPU shot per trajectory
        r.mean = s->mean[ii].data(); r.var = s->var[ii].data();
    }
    r.status = HYQ_OK; r.flags = fl;
    return HYQ_OK;
}
