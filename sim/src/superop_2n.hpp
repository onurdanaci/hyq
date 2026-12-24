// sim/src/superop_2n.hpp - HYQ_SIM_SUPEROP_2N (r013): AOT-fused computational-basis vec(rho) engine
// (ported from seed/superop_engine.cpp).
//
// Textual fragment, NOT a standalone header: #included by sim/src/hyq_sim.cpp inside its anonymous namespace,
// right after the DENSITY_MAT referee, so it shares cd/CM/RM, VD/vd/W, BOp, Impl/QCal/PCal and the Kraus /
// superoperator helpers defined there.
//
// State: 4^n complex doubles, rho[r][c] at v[r + (c << n)] (the DENSITY_MAT layout); rail q = bit pair (q, q + n).
// Build (so_build), ahead of time:
//   1-rail 4x4 complex S1 per wire: idle relaxation (T2 or T2* per DD flag), gate U (x) U*, over-rotation and
//     1Q noise are multiplied together and flushed as one op before any 2-rail op touching the wire
//     (immediately per native op when fuse_superops == 0). Local index s = r + 2 c.
//   2-rail 16x16 complex S2 = noise * (U (x) U*), local index s = r + (c << 2) = (r_q0, r_q1, c_q0, c_q1).
//     Consecutive same-pair, same-orientation ops fuse into S = S_next * S_prev (fold = 1, 3, 5 -> one op).
//   Every S is compressed to a CSR list of its nonzeros plus is_real / is_perm flags: a Pauli-twirled Clifford
//   has 4 nonzeros per row (64 / 256), a noiseless Clifford is a permutation (data movement only).
// Run (so_run): greedy k-rail grouping (ops move only past disjoint rails, k_eff <= 7 rails), each 4^k block
//   is loaded once into per-thread SoA scratch (8 outer row blocks per SIMD vector), the whole group is
//   applied in cache and the block is stored once. Only blocks with outer row <= outer column are computed;
//   the rest is mirrored rho[c][r] = conj(rho[r][c]) in 16 x 16 tiles and the diagonal's imaginary part is
//   zeroed after every group (all supported channels are Hermiticity preserving).
// Per-thread scratch is allocated before the OpenMP region, so std::bad_alloc surfaces in the calling thread
// (v_run -> HYQ_E_MEMORY) and never inside a parallel region.

struct SOp {
    int nr = 0, q[2] = {-1, -1};
    bool real = true, perm = true;
    uint16_t rp[17] = {0};           // CSR row pointers (rows = destination local index)
    std::vector<uint8_t> src;        // source local index per nonzero
    std::vector<double> re, im;      // value per nonzero
};
struct SProto { int nr, q[2]; CM S; };

CM so_unitary(const CM &U, int k) { return superop_of_kraus(std::vector<CM>{U}, k); }

// round-off residue (cancelled twirl terms, R(t) R(-t) folds) -> exact zero, so the CSR / is_real fast paths
// see the true structure; |dropped| <= 1e-15 * max|S| per entry
void so_clean(CM &S) {
    double mx = 0.0;
    for (const cd &x : S) mx = std::max(mx, std::max(std::fabs(x.real()), std::fabs(x.imag())));
    const double tol = 1e-15 * mx;
    for (cd &x : S) x = cd(std::fabs(x.real()) <= tol ? 0.0 : x.real(), std::fabs(x.imag()) <= tol ? 0.0 : x.imag());
}

SOp so_compress(const SProto &p) {
    SOp o;
    o.nr = p.nr; o.q[0] = p.q[0]; o.q[1] = p.q[1];
    CM S = p.S;
    so_clean(S);
    const int D = p.nr == 1 ? 4 : 16;
    for (int d = 0; d < D; ++d) {
        int cnt = 0;
        for (int j = 0; j < D; ++j) {
            const cd x = S[(size_t)d * D + j];
            if (x == cd(0, 0)) continue;
            o.src.push_back((uint8_t)j); o.re.push_back(x.real()); o.im.push_back(x.imag());
            if (x.imag() != 0.0) o.real = false;
            if (x != cd(1, 0)) o.perm = false;
            ++cnt;
        }
        if (cnt != 1) o.perm = false;
        o.rp[d + 1] = (uint16_t)o.src.size();
    }
    return o;
}

// 1Q gate noise as a computational-basis superoperator: same derivation as dm_run (relaxation Kraus set and
// depolarizing Kraus set composed in the requested order, or the DIRECT_PTM table)
CM so_noise1(const Impl *s, int32_t p0) {
    if (s->o.noise_order == HYQ_NOISE_DIRECT_PTM) {
        RM R(s->gst1.begin() + 16 * (size_t)p0, s->gst1.begin() + 16 * (size_t)(p0 + 1));
        return superop_of_ptm(R, 1);
    }
    const QCal &q = s->qc[p0];
    double u, d, c, omc; relax_params(q, q.kap1 * q.t1, q.T2, u, d, c, omc);
    CM Sr = superop_of_kraus(kraus_relax(u, d, c, omc), 1), Sd = superop_of_kraus(kraus_depol(1, q.p1), 1);
    return s->o.noise_order == HYQ_NOISE_THERMAL_FIRST ? cm_mul(Sd, Sr, 4) : cm_mul(Sr, Sd, 4);
}
// 2Q gate noise in op orientation (local wire 0 = b.p0), optionally exactly Pauli-twirled; same as dm_run
CM so_noise2(const Impl *s, const BOp &b, bool twirl) {
    bool rev = false; const int32_t e = pair_index(s, b.p0, b.p1, &rev);
    const PCal &p = s->pc[e];
    CM S;
    if (s->o.noise_order == HYQ_NOISE_DIRECT_PTM) {
        RM R(s->gst2.begin() + 256 * (size_t)e, s->gst2.begin() + 256 * (size_t)(e + 1));
        S = superop_of_ptm(rev ? swap_digits16(R) : R, 2);
    } else {
        const QCal &q0 = s->qc[b.p0], &q1 = s->qc[b.p1];
        double u0, d0, c0, w0, u1, d1, c1, w1;
        relax_params(q0, p.kap2 * p.t2, q0.T2, u0, d0, c0, w0);
        relax_params(q1, p.kap2 * p.t2, q1.T2, u1, d1, c1, w1);
        CM R0 = superop_of_kraus(embed_set(kraus_relax(u0, d0, c0, w0), 0), 2);
        CM R1 = superop_of_kraus(embed_set(kraus_relax(u1, d1, c1, w1), 1), 2);
        CM Rr = cm_mul(R1, R0, 16), D;
        if (s->o.two_q_noise_model == HYQ_2Q_LOCAL_DEPOL) {
            const double pl = 1.0 - p.lamL;
            D = cm_mul(superop_of_kraus(embed_set(kraus_depol(1, pl), 1), 2), superop_of_kraus(embed_set(kraus_depol(1, pl), 0), 2), 16);
        } else {
            D = superop_of_kraus(kraus_depol(2, 1.0 - p.lam2), 2);
        }
        S = s->o.noise_order == HYQ_NOISE_THERMAL_FIRST ? cm_mul(D, Rr, 16) : cm_mul(Rr, D, 16);
    }
    if (twirl) S = twirl_superop(S);
    so_clean(S);
    return S;
}

void so_build(const Impl *s, const std::vector<BOp> &ops, int n, bool noisy, bool twirl_exact, std::vector<SProto> &out) {
    const bool fuse = !noisy || s->o.fuse_superops == 1;
    const bool fuse2 = fuse && (!noisy || s->o.twirl_samples == 0);
    std::vector<CM> pend(n, cm_id(4));
    std::vector<char> has(n, 0);
    std::vector<int> last(n, -1);
    std::vector<CM> n1(noisy ? s->qc.size() : 0);
    std::map<int64_t, CM> n2;  // (pair, reversed, twirled) -> noise superop, computed once per build
    CM Sov;
    if (noisy && s->o.overrot_axis != HYQ_OVERROT_NONE) Sov = so_unitary(s->Vu, 1);
    auto flush = [&](int w) {
        if (!has[w]) return;
        out.push_back(SProto{1, {w, -1}, pend[w]});
        last[w] = (int)out.size() - 1;
        pend[w] = cm_id(4); has[w] = 0;
    };
    auto add1 = [&](int w, const CM &S) {
        pend[w] = cm_mul(S, pend[w], 4); has[w] = 1;
        if (!fuse) flush(w);
    };
    for (const BOp &b : ops) {
        const bool two = is2q(b.gate);
        if (noisy)
            for (int w = 0; w < (two ? 2 : 1); ++w) {
                const double tau = b.idle[w];
                if (tau > 0) {
                    const QCal &q = s->qc[w ? b.p1 : b.p0];
                    double u, d, c, omc; relax_params(q, tau, (b.flags & HYQ_OP_FLAG_DD_PULSE) ? q.T2 : q.T2s, u, d, c, omc);
                    add1(w ? b.l1 : b.l0, superop_of_kraus(kraus_relax(u, d, c, omc), 1));
                }
            }
        int k; CM U = gate_unitary(b.gate, b.a, k);
        if (!two) {
            CM S = so_unitary(U, 1);
            if (noisy && !(b.gate == HYQ_RZ && s->vrz)) {
                if (s->o.overrot_axis != HYQ_OVERROT_NONE) S = cm_mul(Sov, S, 4);
                CM &N = n1[b.p0];
                if (N.empty()) N = so_noise1(s, b.p0);
                S = cm_mul(N, S, 4);
            }
            add1(b.l0, S);
            continue;
        }
        flush(b.l0); flush(b.l1);
        CM S = so_unitary(U, 2);
        if (noisy) {
            const bool tw = twirl_exact && (b.flags & HYQ_OP_FLAG_TWIRL_2Q);
            bool rev = false; const int32_t e = pair_index(s, b.p0, b.p1, &rev);
            const int64_t key = ((int64_t)e * 2 + (rev ? 1 : 0)) * 2 + (tw ? 1 : 0);
            auto it = n2.find(key);
            if (it == n2.end()) it = n2.emplace(key, so_noise2(s, b, tw)).first;
            S = cm_mul(it->second, S, 16);
        }
        const int j = last[b.l0];
        if (fuse2 && j >= 0 && j == last[b.l1] && out[j].nr == 2 && out[j].q[0] == b.l0 && out[j].q[1] == b.l1) {
            out[j].S = cm_mul(S, out[j].S, 16);  // later op on the left
            continue;
        }
        out.push_back(SProto{2, {b.l0, b.l1}, S});
        last[b.l0] = last[b.l1] = (int)out.size() - 1;
    }
    for (int w = 0; w < n; ++w) flush(w);
}

// ------------------------------------------------------------------ in-cache kernel
// one op on a 2^nbits SoA block: NB local bits (2: one rail, 4: two rails), off[s] = block offset of local
// index s, ps = the NB bit positions in ascending order (zero insertion enumerates the 2^(nbits - NB) bases)
template <int NB, bool Real, bool Perm>
void so_kernel(VD *re, VD *im, int nbits, const SOp &g, const uint64_t *off, const int *ps) {
    const int D = 1 << NB;
    const uint64_t G = 1ull << (nbits - NB);
    const uint16_t *rp = g.rp;
    const uint8_t *sr = g.src.data();
    const double *mr = g.re.data(), *mi = g.im.data();
    const vd Z = {0, 0, 0, 0, 0, 0, 0, 0};
    vd tr[D], ti[D];
    for (uint64_t j = 0; j < G; ++j) {
        uint64_t base = j;
        for (int t = 0; t < NB; ++t) { const int p = ps[t]; base = ((base >> p) << (p + 1)) | (base & ((1ull << p) - 1)); }
        for (int s = 0; s < D; ++s) { tr[s] = re[base + off[s]].v; ti[s] = im[base + off[s]].v; }
        for (int d = 0; d < D; ++d) {
            vd ar, ai;
            if (Perm) { ar = tr[sr[d]]; ai = ti[sr[d]]; }
            else {
                ar = Z; ai = Z;
                for (int e = rp[d]; e < rp[d + 1]; ++e) {
                    const vd a = tr[sr[e]], b = ti[sr[e]];
                    if (Real) { ar += mr[e] * a; ai += mr[e] * b; }
                    else { ar += mr[e] * a - mi[e] * b; ai += mr[e] * b + mi[e] * a; }
                }
            }
            re[base + off[d]].v = ar; im[base + off[d]].v = ai;
        }
    }
}
struct GOp { const SOp *g; uint64_t off[16]; int ps[4]; };
void so_apply(VD *re, VD *im, int nbits, const GOp &x) {
    const SOp &g = *x.g;
    if (g.nr == 1) {
        if (g.perm) so_kernel<2, true, true>(re, im, nbits, g, x.off, x.ps);
        else if (g.real) so_kernel<2, true, false>(re, im, nbits, g, x.off, x.ps);
        else so_kernel<2, false, false>(re, im, nbits, g, x.off, x.ps);
    } else {
        if (g.perm) so_kernel<4, true, true>(re, im, nbits, g, x.off, x.ps);
        else if (g.real) so_kernel<4, true, false>(re, im, nbits, g, x.off, x.ps);
        else so_kernel<4, false, false>(re, im, nbits, g, x.off, x.ps);
    }
}
uint64_t deposit1(uint64_t x, const std::vector<int> &pos) {
    uint64_t y = 0;
    for (size_t b = 0; b < pos.size(); ++b) y |= ((x >> b) & 1ull) << pos[b];
    return y;
}

// one group: ops act only on the rails in `act` (k = |act|); scratch sre/sim[t] hold 4^k VD each
void so_group(cd *v, int n, const std::vector<const SOp *> &ops, const std::vector<int> &act, int nt,
              std::vector<std::vector<VD>> &sre, std::vector<std::vector<VD>> &sim) {
    const int k = (int)act.size(), o = n - k;
    std::vector<int> out, loc(n, -1);
    for (int i = 0; i < k; ++i) loc[act[i]] = i;
    for (int q = 0; q < n; ++q) if (loc[q] < 0) out.push_back(q);
    const uint64_t K = 1ull << k, O = 1ull << o, N = 1ull << n;
    std::vector<uint64_t> in(K), ou(O), id(o > 0 ? N : 0);
    for (uint64_t i = 0; i < K; ++i) in[i] = deposit1(i, act);
    for (uint64_t i = 0; i < O; ++i) ou[i] = deposit1(i, out);
    if (o > 0) for (uint64_t i = 0; i < O; ++i) for (uint64_t j = 0; j < K; ++j) id[ou[i] | in[j]] = i;
    std::vector<GOp> gs(ops.size());
    for (size_t i = 0; i < ops.size(); ++i) {
        const SOp &g = *ops[i];
        GOp &x = gs[i];
        x.g = &g;
        int pos[4], nb;
        if (g.nr == 1) { const int a = loc[g.q[0]]; pos[0] = a; pos[1] = a + k; nb = 2; }
        else { const int a = loc[g.q[0]], b = loc[g.q[1]]; pos[0] = a; pos[1] = b; pos[2] = a + k; pos[3] = b + k; nb = 4; }
        for (int s = 0; s < (1 << nb); ++s) {
            uint64_t f = 0;
            for (int t = 0; t < nb; ++t) if ((s >> t) & 1) f |= 1ull << pos[t];
            x.off[s] = f;
        }
        for (int t = 0; t < nb; ++t) x.ps[t] = pos[t];
        std::sort(x.ps, x.ps + nb);
    }
    double *vp = reinterpret_cast<double *>(v);  // [complex.numbers]: array-of-complex is array-of-(re, im)
    const long long OC = (long long)O;
    (void)nt;
#ifdef _OPENMP
#pragma omp parallel num_threads(nt)
#endif
    {
        int tid = 0;
#ifdef _OPENMP
        tid = omp_get_thread_num();
#endif
        VD *re = sre[(size_t)tid].data(), *im = sim[(size_t)tid].data();
#ifdef _OPENMP
#pragma omp for schedule(dynamic, 1)
#endif
        for (long long ci = 0; ci < OC; ++ci) {
            const uint64_t C = (uint64_t)(OC - 1 - ci);  // longest columns first
            for (uint64_t R0 = 0; R0 <= C; R0 += W) {
                const int w = (int)std::min<uint64_t>(W, C - R0 + 1);
                uint64_t Rr[W];
                for (int l = 0; l < W; ++l) Rr[l] = ou[R0 + (uint64_t)(l < w ? l : 0)];
                for (uint64_t c = 0; c < K; ++c) {
                    const uint64_t col = (ou[C] | in[c]) << n;
                    for (uint64_t r = 0; r < K; ++r) {
                        const uint64_t bs = col | in[r];
                        VD &xr = re[c * K + r], &xi = im[c * K + r];
                        for (int l = 0; l < W; ++l) { const double *z = vp + 2 * (bs | Rr[l]); xr.v[l] = z[0]; xi.v[l] = z[1]; }
                    }
                }
                for (const GOp &g : gs) so_apply(re, im, 2 * k, g);
                for (uint64_t c = 0; c < K; ++c) {
                    const uint64_t col = (ou[C] | in[c]) << n;
                    for (uint64_t r = 0; r < K; ++r) {
                        const uint64_t bs = col | in[r];
                        const VD &xr = re[c * K + r], &xi = im[c * K + r];
                        for (int l = 0; l < w; ++l) { double *z = vp + 2 * (bs | Rr[l]); z[0] = xr.v[l]; z[1] = xi.v[l]; }
                    }
                }
            }
        }
    }
    if (o > 0) {
        // mirror the computed half (outer row block <= outer column block) in Q x Q tiles of whole cache lines
        const uint64_t Q = 16;
        const long long NJ = (long long)((N + Q - 1) / Q);
#ifdef _OPENMP
#pragma omp parallel for num_threads(nt) schedule(dynamic, 1)
#endif
        for (long long jt = 0; jt < NJ; ++jt) {
            const uint64_t J = (uint64_t)jt * Q;
            for (uint64_t I = 0; I <= J; I += Q)
                for (uint64_t c = J; c < std::min(J + Q, N); ++c)
                    for (uint64_t r = I; r < std::min(I + Q, c); ++r) {
                        if (id[r] == id[c]) continue;               // same outer block: both halves computed
                        double *a = vp + 2 * ((c << n) | r), *b = vp + 2 * ((r << n) | c);
                        if (id[r] > id[c]) std::swap(a, b);          // a was computed, b is its mirror
                        b[0] = a[0]; b[1] = -a[1];
                    }
        }
    }
    for (uint64_t c = 0; c < N; ++c) vp[2 * (c + (c << n)) + 1] = 0.0;  // Hermitian: real diagonal
}

// returns the number of passes over memory
int so_run(cd *v, int n, const std::vector<SOp> &all, int kmax, int nthreads) {
    const int k = std::max(std::min(std::min(kmax, n), 7), std::min(2, n));
    int nt = 1;
#ifdef _OPENMP
    nt = nthreads > 0 ? nthreads : omp_get_max_threads();
    if (nt < 1) nt = 1;
#endif
    (void)nthreads;
    // per-thread scratch allocated here, outside any parallel region (<= 2 x 4^7 x 64 B = 2 MiB per thread)
    std::vector<std::vector<VD>> sre((size_t)nt), sim((size_t)nt);
    for (int t = 0; t < nt; ++t) { sre[(size_t)t].resize((size_t)1 << (2 * k)); sim[(size_t)t].resize((size_t)1 << (2 * k)); }
    std::vector<const SOp *> todo;
    for (const SOp &g : all) todo.push_back(&g);
    int passes = 0;
    while (!todo.empty()) {
        std::vector<const SOp *> now, later;
        std::vector<char> blocked(n, 0), used(n, 0);
        int cnt = 0;
        for (const SOp *g : todo) {
            bool ok = true; int add = 0;
            for (int i = 0; i < g->nr; ++i) { ok = ok && !blocked[g->q[i]]; add += !used[g->q[i]]; }
            if (ok && cnt + add <= k) { for (int i = 0; i < g->nr; ++i) used[g->q[i]] = 1; cnt += add; now.push_back(g); }
            else { for (int i = 0; i < g->nr; ++i) blocked[g->q[i]] = 1; later.push_back(g); }
        }
        for (int q = n - 1; q >= 0 && cnt < k; --q) if (!used[q]) { used[q] = 1; ++cnt; }  // pad with high rails
        std::vector<int> act;
        for (int q = 0; q < n; ++q) if (used[q]) act.push_back(q);
        so_group(v, n, now, act, nt, sre, sim);
        todo.swap(later);
        ++passes;
    }
    return passes;
}

// build + compress + run; dbg = {1-rail ops, 2-rail ops, 2-rail nonzeros, passes}
void so_simulate(Impl *s, const std::vector<BOp> &ops, int n, bool noisy, bool twirl_exact, std::vector<cd> &v) {
    std::vector<SProto> protos;
    so_build(s, ops, n, noisy, twirl_exact, protos);
    std::vector<SOp> sops;
    sops.reserve(protos.size());
    for (const SProto &p : protos) sops.push_back(so_compress(p));
    const int passes = so_run(v.data(), n, sops, s->o.cache_block_qubits, s->nthreads);
    s->dbg[0] = s->dbg[1] = s->dbg[2] = 0;
    for (const SOp &g : sops) {
        if (g.nr == 1) ++s->dbg[0];
        else { ++s->dbg[1]; s->dbg[2] += (int32_t)g.src.size(); }
    }
    s->dbg[3] = passes;
}
