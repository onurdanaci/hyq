"""r026c 03_polemos reproducer probes (claude-opus-hitman), stdlib + hyq only.

Run from the repo root:
    make -s all
    PYTHONPATH=py HYQ_LIB=$PWD/build/libhyq.dylib python3 \
        agent_notebook/rounds/r026c-dqe-docs-tutorial/03_polemos/output/r026c_probes.py
(use build/libhyq.so on Linux).  Every number quoted in audit.md is printed here.
"""
import math

import hyq
from hyq import Circuit, Observable, RefStatevector
from hyq import _abi

be = RefStatevector(1)


def popc(v):
    return bin(v).count("1")


def ground_projector(terms, n):
    """Dense ground-state projector of a small real Pauli Hamiltonian, as an Observable."""
    d = 1 << n

    def apply(v, x, z):
        ph = 1j ** popc(x & z)
        out = [0j] * d
        for b, a in enumerate(v):
            out[b ^ x] += ph * (-1) ** popc(b & z) * a
        return out

    M = [[0j] * d for _ in range(d)]
    for j in range(d):
        e = [0j] * d
        e[j] = 1
        for x, z, c in terms:
            col = apply(e, x, z)
            for i in range(d):
                M[i][j] += c * col[i]
    shift = sum(abs(c) for _, _, c in terms) + 1.0
    v = [1.0 / math.sqrt(d) + 0.01 * k for k in range(d)]
    for _ in range(4000):  # power iteration on (shift - H)
        w = [shift * v[i] - sum(M[i][j] * v[j] for j in range(d)).real for i in range(d)]
        nrm = math.sqrt(sum(t * t for t in w))
        v = [t / nrm for t in w]
    proj = []
    for x in range(d):
        for z in range(d):
            c = sum(a * b for a, b in zip(v, apply(v, x, z))).real / d
            if abs(c) > 1e-13:
                proj.append((x, z, c))
    return Observable(proj)


TFIM = [(0, 3, -1.0), (1, 0, -0.8), (2, 0, -0.8)]  # H = -Z0Z1 - 0.8(X0 + X1), [H, X0X1] = 0
P_GS = ground_projector(TFIM, 2)


def plus_minus():
    c = Circuit(2)
    c.h(0)
    c.x(1)
    c.h(1)
    return c  # |+->: X0X1 = -1 sector, zero ground overlap (ground lies in X0X1 = +1)


def fid(alg):
    return hyq.dqe_eval_round(alg.circuit(), 2, P_GS, be)["energy"]


print("== P1 pool reachability (2Q TFIM, |+->, R = 10, RefStatevector)")
pools = (("default {Z,X,Y}", None),
         ("{X0, X1} (commutes with X0X1)", [Observable([(1, 0, 1.0)]), Observable([(2, 0, 1.0)])]),
         ("{X0X1, Z0Z1} (commutes with X0X1)", [Observable([(3, 0, 1.0)]), Observable([(0, 3, 1.0)])]))
for name, pool in pools:
    a = hyq.DQELindblad(2, Observable(TFIM), init_circuit=plus_minus(), couplings=pool, rounds=10)
    hyq.run(a, be)
    print("  %-36s E_final %+.5f  F_gs %.6f" % (name, a.history()[-1][1], fid(a)))

print("== P2 auto gap_est floor max(0.1, 0.25*||H||_1): same model scaled by alpha, all defaults, R = 10")
for al in (1.0, 0.1, 0.01, 1e-3):
    H = Observable([(x, z, c * al) for x, z, c in TFIM])
    a = hyq.DQELindblad(2, H, init_circuit=plus_minus(), rounds=10)
    hyq.run(a, be)
    print("  alpha %-6g E/alpha %+.5f  F_gs %.6f" % (al, a.history()[-1][1] / al, fid(a)))
print("  explicit gap_est scaled with H (alpha = 0.01, gap_est = 0.01 * auto(alpha=1)):")
a1 = 0.25 * 2.6
H = Observable([(x, z, c * 0.01) for x, z, c in TFIM])
a = hyq.DQELindblad(2, H, init_circuit=plus_minus(), rounds=10, gap_est=0.01 * max(0.1, a1))
hyq.run(a, be)
print("  alpha 0.01   E/alpha %+.5f  F_gs %.6f" % (a.history()[-1][1] / 0.01, fid(a)))


def auto_nq(terms, gap_est=0.0, filt="erf"):
    """Mirror of dq_lind_setup auto rules (alg/src/dqe.c) for the default ERF filter."""
    l1 = sum(abs(c) for x, z, c in terms if (x | z))
    gap = gap_est if gap_est > 0 else max(0.1, 0.25 * l1)
    W = 2.0 * l1
    a, sig = max(W, 1.5 * gap), 0.22 * gap
    smax = 3.0 / sig
    return max(4, math.ceil(smax / (2.0 * math.pi / (W + a + 3.5 * sig))))


def twoq_ops(c):
    k = 0
    for op in c.ops:
        if op.gate == _abi.HYQ_PAULI_ROT:
            k += popc(op.x | op.z) >= 2
        else:
            k += op.q[1] >= 0
    return k


G2 = [(0, 3, 1.0), (1, 0, 0.7), (2, 0, 0.7), (0, 1, 0.2)]  # wiki/14 E5 2Q asymmetric TFIM
TRI = []
for i, j in ((0, 1), (1, 2), (0, 2)):
    m = (1 << i) | (1 << j)
    TRI += [(m, 0, 0.5), (m, m, 0.5), (0, m, 0.4)]
TRI += [(0, 1 << q, 0.2) for q in range(3)]
XY3 = [Observable([(1 << q, 0, 1.0)]) for q in range(3)] + [Observable([(1 << q, 1 << q, 1.0)]) for q in range(3)]

print("== P3 Mode A logical 2Q ops per round (coherent_drift = 0, 1 round) vs wiki/14 budget table")
rows = (("2Q TFIM (E5) defaults", 2, G2, {}, None, "161 (Nq=10)"),
        ("3Q XXZ triangle defaults", 3, TRI, {}, None, "1,569 (Nq=14)"),
        ("3Q XXZ triangle tuned gap 0.4 tau 2 XY", 3, TRI, {"gap_est": 0.4, "tau": 2.0}, XY3, "-"))
for name, n, terms, kw, pool, doc in rows:
    c = hyq.dqe_lindblad_circuit(n, Observable(terms), couplings=pool, round_upto=1, coherent_drift=0, **kw)
    print("  %-40s auto Nq %3d  measured 2Q ops %6d  (doc %s)" % (name, auto_nq(terms, kw.get("gap_est", 0.0)),
                                                              twoq_ops(c), doc))

print("== P4 E9 alias amplitude kappa_+ = f_hat(+1), GAUSS omega0 1, sigma 0.2, S_max 50 (H = -Z/2, A = X, tau 1)")
H1, P1 = Observable([(0, 1, -0.5)]), Observable([(0, 0, 0.5), (0, 1, -0.5)])
for nq in (0, 22, 100):
    c = hyq.dqe_lindblad_circuit(1, H1, couplings=[Observable([(1, 0, 1.0)])], round_upto=1, filter="gaussian",
                                 spec_bound=1.0, filter_sigma=0.2, quad_s_max=50.0, quad_order=nq,
                                 coherent_drift=0, tau=1.0)
    p = hyq.dqe_eval_round(c, 1, P1, be)["energy"]  # heating P(|1>) from |0> = sin^2(|kappa_+|)
    print("  quad_order %3d: P_heat %.6e  -> library |kappa_+| %.4e" % (nq, p, math.asin(math.sqrt(max(p, 0.0)))))
ds = 50.0 / 22
s = [k * ds for k in range(-22, 23)]
amp = abs(sum((0.2 * ds / math.sqrt(2 * math.pi)) * math.exp(-0.5 * (0.2 * t) ** 2) * complex(math.cos(2 * t), -math.sin(2 * t))
              for t in s))
print("  pure discrete-sum |f_hat(+1)| at Nq 22 (notebook helper formula): %.4e   [docs: ~2e-3]" % amp)
