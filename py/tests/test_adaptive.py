"""r023c: QNG, McLachlan VarQITE and shadow-pool ADAPT-VQE from Python (stdlib only). Run: make test-adaptive.

Oracle (independent of alg/src): a complex statevector written here from the core.h gate matrices, EXACT slot tangents
from analytic matrix derivatives (no finite differences, no lowering), slot-space Fubini-Study metric
g~_uv = Re[<T_u|T_v> - <T_u|psi><psi|T_v>]; imaginary time by RK4 on the dense H; JW operators from Pauli algebra
checked against the canonical anticommutation relations.
  * gate_identity (kill gate 1): one QNG step theta_1 = theta_0 - eta (g + lambda I)^-1 grad E matches the oracle
    (< 1e-10) for FULL (tied params, scale -0.5 / 2.3, shifts, PRX, U3, PAULI_ROT with Y, RZZ) with ADJOINT /
    DESTRUCTIVE_SWAP / SWAP_TEST fidelities, and DIAG / BLOCK_DIAG on a PRX-free tied circuit; g_00(RZ|0>) = 0.
  * gate_varqite (kill gate 2): 2Q VarQITE (FULL, dtau 0.01) vs exact e^{-tau H}: infidelity < 1e-3, energy error
    O(dtau) (ratio 2 at dtau / 2), monotone; QNG (BLOCK_DIAG) >= 3x fewer circuits than gradient descent on a
    heterogeneously scaled ansatz.
  * gate_adapt (kill gate 3): 4-mode JW Hamiltonian, 20-operator pool (6 single excitations, 3 pair excitations,
    11 symmetry-breaking): exact screening reaches the 1-particle ground < 1e-6 with <= 4 operators; shadow screening
    (S = 1500, mom_k = 5) picks single excitations while the state is off the ground and beats an equal-depth random
    control > 10x; fully sampled runs carry no EXACT flag.
  * gate_validation: strict option parsing (Trap #47 / #38), argument errors, NULL constructors.
  * gate_gpu (CUDA builds): one QNG / VarQITE step and an exact ADAPT run on GpuNoiselessSim == NoiselessSim.
"""
from __future__ import annotations

import cmath
import math
import random
import sys
import time

import hyq
from hyq import COBYLA, HyqError, NoiselessSim, Observable, RefStatevector, param
from hyq import _abi
from hyq import adaptive as ha

CHECKS = FAILS = 0
RNG = random.Random(0x023C)


def check(ok: bool, msg: str) -> None:
    global CHECKS, FAILS
    CHECKS += 1
    if not ok:
        FAILS += 1
        print("FAIL: " + msg)


def raises(exc, fn, *a, **kw):
    try:
        fn(*a, **kw)
    except exc as e:
        return e
    return None


# ================================================================== oracle statevector
def papply(v, x, z):
    """P(x, z) v with P|i> = i^{popc(x & z)} (-1)^{popc(i & z)} |i ^ x>."""
    ph = 1j ** (bin(x & z).count("1") % 4)
    out = [0j] * len(v)
    for i, a in enumerate(v):
        s = -1 if bin(i & z).count("1") & 1 else 1
        out[i ^ x] = ph * s * a
    return out


def app2(v, q, m):
    v = list(v)
    for i in range(len(v)):
        if not (i >> q) & 1:
            j = i | (1 << q)
            a, b = v[i], v[j]
            v[i], v[j] = m[0] * a + m[1] * b, m[2] * a + m[3] * b
    return v


H_ = 1 / math.sqrt(2)
FIXED = {"H": (H_, H_, H_, -H_), "X": (0, 1, 1, 0), "Y": (0, -1j, 1j, 0), "Z": (1, 0, 0, -1), "S": (1, 0, 0, 1j),
         "SDG": (1, 0, 0, -1j), "SX": (0.5 + 0.5j, 0.5 - 0.5j, 0.5 - 0.5j, 0.5 + 0.5j)}


class Op:
    """(gate, qubits, angles [(param, scale, shift) or float], x, z) mirrored into a hyq.Circuit."""

    def __init__(self, gate, qs, angles=(), x=0, z=0):
        self.gate, self.qs, self.x, self.z = gate, list(qs), x, z
        self.angles = [a if isinstance(a, tuple) else (-1, 0.0, float(a)) for a in angles]

    def val(self, k, th):
        p, s, b = self.angles[k]
        return (s * th[p] if p >= 0 else 0.0) + b

    def support(self):
        if self.gate == "PAULI_ROT":
            return self.x | self.z
        m = 0
        for q in self.qs:
            m |= 1 << q
        return m


def apply_op(v, o: Op, th, dslot=-1):
    g = o.gate
    if g in FIXED:
        return app2(v, o.qs[0], FIXED[g])
    if g in ("CX", "CZ", "SWAP"):
        q, r = o.qs
        v = list(v)
        for i in range(len(v)):
            if g == "CX" and (i >> q) & 1 and not (i >> r) & 1:
                j = i | (1 << r)
                v[i], v[j] = v[j], v[i]
            elif g == "CZ" and (i >> q) & 1 and (i >> r) & 1:
                v[i] = -v[i]
        return v
    a = [o.val(k, th) for k in range(len(o.angles))]
    if g in ("RX", "RY", "RZ", "RZZ", "PAULI_ROT"):
        q = o.qs[0]
        x, z = {"RX": (1 << q, 0), "RY": (1 << q, 1 << q), "RZ": (0, 1 << q)}.get(g, (0, 0))
        if g == "RZZ":
            x, z = 0, (1 << o.qs[0]) | (1 << o.qs[1])
        if g == "PAULI_ROT":
            x, z = o.x, o.z
        c, s = math.cos(a[0] / 2), math.sin(a[0] / 2)
        al, be = (c, -1j * s) if dslot < 0 else (-s / 2, -0.5j * c)
        pv = papply(v, x, z)
        return [al * u + be * w for u, w in zip(v, pv)]
    if g == "PRX":
        c, s = math.cos(a[0] / 2), math.sin(a[0] / 2)
        e = cmath.exp(1j * a[1])
        if dslot < 0:
            m = (c, -1j * s / e, -1j * s * e, c)
        elif dslot == 0:
            m = (-s / 2, -0.5j * c / e, -0.5j * c * e, -s / 2)
        else:
            m = (0, -s / e, s * e, 0)
        return app2(v, o.qs[0], m)
    if g == "U3":
        c, s = math.cos(a[0] / 2), math.sin(a[0] / 2)
        if dslot == 0:
            c, s = -s / 2, c / 2
        pp, pm = (a[1] + a[2]) / 2, (a[1] - a[2]) / 2
        m = [c * cmath.exp(-1j * pp), -s * cmath.exp(-1j * pm), s * cmath.exp(1j * pm), c * cmath.exp(1j * pp)]
        if dslot == 1:
            m = [m[0] * -0.5j, m[1] * -0.5j, m[2] * 0.5j, m[3] * 0.5j]
        if dslot == 2:
            m = [m[0] * -0.5j, m[1] * 0.5j, m[2] * -0.5j, m[3] * 0.5j]
        return app2(v, o.qs[0], m)
    raise ValueError(g)


def state(ops, n, th, dop=-1, dslot=-1):
    v = [0j] * (1 << n)
    v[0] = 1.0
    for i, o in enumerate(ops):
        v = apply_op(v, o, th, dslot if i == dop else -1)
    return v


def inner(a, b):
    return sum(x.conjugate() * y for x, y in zip(a, b))


def hmul(terms, v):
    out = [0j] * len(v)
    for x, z, c in terms:
        for i, w in enumerate(papply(v, x, z)):
            out[i] += c * w
    return out


def energy(terms, v):
    return inner(v, hmul(terms, v)).real


def occurrences(ops):
    last, occ = {}, []
    for i, o in enumerate(ops):
        m = o.support()
        t0 = max([last.get(q, 0) for q in range(64) if (m >> q) & 1] or [0])
        span = 3 if o.gate in ("U3", "PRX") else 1
        for k, (p, s, b) in enumerate(o.angles):
            if p < 0 or s == 0.0:
                continue
            t = t0 + ({2: 1, 0: 2, 1: 3}[k] if o.gate == "U3" else 2 if o.gate == "PRX" else 1)
            occ.append((i, k, p, s, t))
        for q in range(64):
            if (m >> q) & 1:
                last[q] = t0 + span
    return occ


def oracle_metric(ops, n, P, th, terms, kind):
    psi = state(ops, n, th)
    hp = hmul(terms, psi)
    occ = occurrences(ops)
    T = [state(ops, n, th, i, k) for (i, k, p, s, t) in occ]
    g = [[0.0] * P for _ in range(P)]
    grad = [0.0] * P
    for u, (i, k, p, s, t) in enumerate(occ):
        grad[p] += s * 2 * inner(T[u], hp).real
        for w, (i2, k2, p2, s2, t2) in enumerate(occ):
            if (kind == 1 and u != w) or (kind == 2 and t != t2):
                continue
            g[p][p2] += s * s2 * (inner(T[u], T[w]) - inner(T[u], psi) * inner(psi, T[w])).real
    return g, grad


def solve(g, lam, b):
    n = len(b)
    a = [[0.5 * (g[i][j] + g[j][i]) + (lam if i == j else 0.0) for j in range(n)] + [b[i]] for i in range(n)]
    for k in range(n):
        p = max(range(k, n), key=lambda r: abs(a[r][k]))
        a[k], a[p] = a[p], a[k]
        for r in range(k + 1, n):
            f = a[r][k] / a[k][k]
            for j in range(k, n + 1):
                a[r][j] -= f * a[k][j]
    x = [0.0] * n
    for k in reversed(range(n)):
        x[k] = (a[k][n] - sum(a[k][j] * x[j] for j in range(k + 1, n))) / a[k][k]
    return x


def to_circuit(ops, n, P):
    c = hyq.Circuit(n, P)
    for o in ops:
        ang = [a if a[0] >= 0 else a[2] for a in o.angles]
        if o.gate == "PAULI_ROT":
            c.pauli_rot(ang[0], x=o.x, z=o.z)
        else:
            getattr(c, o.gate.lower())(*(o.qs + ang))
    return c


# ================================================================== problems
def circ_C1():
    return [Op("RY", [0], [(0, 2.3, 0.1)]), Op("RX", [1], [(1, -0.5, 0.0)]),
            Op("U3", [2], [(2, 1.0, 0.0), (0, -0.5, 0.3), (3, 2.3, 0.0)]), Op("CX", [0, 1]),
            Op("PRX", [1], [(1, 1.0, -0.2), (2, 2.3, 0.0)]), Op("RZZ", [1, 2], [(3, -0.5, 0.4)]),
            Op("PAULI_ROT", [0], [(0, 1.0, 0.0)], x=0x5, z=0x4), Op("CZ", [0, 2]), Op("RY", [2], [(2, 1.0, 0.0)]),
            Op("RZ", [0], [(1, 2.3, 0.0)]), Op("SX", [1]), Op("RX", [2], [0.7]), Op("PRX", [0], [0.3, (3, -0.5, 0.0)])]


def circ_C2():
    return [Op("RY", [0], [(0, 2.3, 0.0)]), Op("RX", [1], [(1, 1.0, 0.0)]), Op("RZ", [2], [(2, -0.5, 0.2)]),
            Op("H", [2]), Op("CZ", [0, 1]), Op("U3", [2], [(3, 1.0, 0.0), (0, -0.5, 0.0), (4, 1.0, 0.1)]),
            Op("RZZ", [0, 1], [(4, 2.3, 0.0)]), Op("PAULI_ROT", [1], [(1, -0.5, 0.0)], x=0x6, z=0x4),
            Op("RY", [0], [(3, 1.0, 0.0)]), Op("RX", [0], [(2, 2.3, -0.3)]), Op("RY", [1], [(0, 1.0, 0.0)]),
            Op("RX", [2], [(2, 1.0, 0.0)])]


def h3_terms():
    t = []
    for q in range(2):
        b = 3 << q
        t += [(b, 0, 0.6 - 0.1 * q), (b, b, 0.45), (0, b, 0.3 + 0.2 * q)]
    for q in range(3):
        t += [(1 << q, 0, 0.4 + 0.1 * q), (1 << q, 1 << q, -0.25 + 0.05 * q), (0, 1 << q, -0.5 + 0.15 * q)]
    return t + [(0x5, 0x1, 0.2), (0, 0, 0.15)]


def step_check(tag, ops, n, P, th, terms, kind, lam, eta, overlap="adjoint", be=None):
    c = to_circuit(ops, n, P)
    q = ha.QNG(c, Observable(terms), th, metric=kind, overlap=overlap, reg_lambda=lam, step_size=eta, max_steps=1,
               grad_tol=0.0)
    r = hyq.run(q, be or RefStatevector(7))
    g, grad = oracle_metric(ops, n, P, th, terms, {"diag": 1, "block_diag": 2, "full": 3}[kind])
    d = solve(g, lam, grad)
    want = [t - eta * x for t, x in zip(th, d)]
    err = max(abs(a - b) for a, b in zip(r.values[1:], want))
    check(err < 1e-10, "%s: theta_1 max |diff| %.3e" % (tag, err))
    tr = q.trajectory()
    check(len(tr) == 2 and abs(tr[0] - energy(terms, state(ops, n, th))) < 1e-11, "%s: trajectory E_0" % tag)
    check(abs(r.values[0] - energy(terms, state(ops, n, r.values[1:]))) < 1e-11, "%s: E(theta_1)" % tag)
    check(r.flags & _abi.HYQ_FLAG_EXACT != 0 and r.converged == 0, "%s: flags / converged" % tag)
    return err


def gate_identity() -> None:
    th1 = [0.37, -0.81, 1.13, 0.52]
    th2 = [-0.42, 0.66, 0.91, -1.27, 0.35]
    H3 = h3_terms()
    worst = 0.0
    for ov in ("adjoint", "destructive_swap", "swap_test"):
        worst = max(worst, step_check("C1 FULL " + ov, circ_C1(), 3, 4, th1, H3, "full", 1.0, 0.3, ov))
    worst = max(worst, step_check("C1 FULL lambda 0.05", circ_C1(), 3, 4, th1, H3, "full", 0.05, 0.1))
    for kind in ("full", "diag", "block_diag"):
        worst = max(worst, step_check("C2 " + kind, circ_C2(), 3, 5, th2, H3, kind, 0.01, 0.2))
    print("  identity: worst theta_1 |diff| %.2e" % worst)
    # g_00(RZ|0>) == 0: theta_0 stays put for every metric kind
    for kind in ("diag", "block_diag", "full"):
        c = hyq.Circuit(1, 2)
        c.rz(0, param(0))
        c.ry(0, param(1))
        r = hyq.run(ha.QNG(c, Observable([("Z", 1.0)]), [0.7, 0.4], metric=kind, max_steps=1, grad_tol=0.0), RefStatevector(3))
        check(abs(r.values[1] - 0.7) < 1e-12 and all(math.isfinite(v) for v in r.values), "RZ|0>: theta_0 frozen (%s)" % kind)
    # sampled: QWC <H>, BLOCK_DIAG tails, COUNTS fidelities -> theta_1 within statistical tolerance
    for kind, ov in (("block_diag", "adjoint"), ("full", "adjoint"), ("diag", "destructive_swap")):
        ops = circ_C2() if kind != "full" else circ_C1()
        P, th = (5, th2) if kind != "full" else (4, th1)
        q = ha.QNG(to_circuit(ops, 3, P), Observable(H3), th, metric=kind, overlap=ov, reg_lambda=1.0, step_size=0.3,
                   max_steps=1, grad_tol=0.0, shots_per_group=200000, seed=5)
        r = hyq.run(q, NoiselessSim(_abi.HYQ_SIM_NATIVE_SV, 0, 9))
        g, grad = oracle_metric(ops, 3, P, th, H3, {"diag": 1, "block_diag": 2, "full": 3}[kind])
        want = [t - 0.3 * x for t, x in zip(th, solve(g, 1.0, grad))]
        err = max(abs(a - b) for a, b in zip(r.values[1:], want))
        check(err < 2e-2 and r.flags & _abi.HYQ_FLAG_EXACT == 0, "sampled %s/%s: theta_1 |diff| %.3e, flags %d" % (kind, ov, err, r.flags))


# ================================================================== gate 2
H2 = [(3, 0, 0.5), (3, 3, 0.5), (0, 3, 0.3), (2, 0, 0.4), (0, 1, -0.6), (0, 0, 0.1)]  # XX YY ZZ X1 Z0 I


def a2_ops(scale):
    return [Op("RY", [0], [(0, scale[0], 0.0)]), Op("RY", [1], [(1, scale[1], 0.0)]), Op("CZ", [0, 1]),
            Op("RY", [0], [(2, scale[2], 0.0)]), Op("RY", [1], [(3, scale[3], 0.0)]), Op("CZ", [0, 1]),
            Op("RY", [0], [(4, scale[4], 0.0)]), Op("RY", [1], [(5, scale[5], 0.0)])]


def imag_rk4(terms, v, tau, h=1e-3):
    v = list(v)
    for _ in range(int(round(tau / h))):
        def f(u):
            return [-w for w in hmul(terms, u)]
        k1 = f(v)
        k2 = f([a + h / 2 * b for a, b in zip(v, k1)])
        k3 = f([a + h / 2 * b for a, b in zip(v, k2)])
        k4 = f([a + h * b for a, b in zip(v, k3)])
        v = [a + h / 6 * (b + 2 * c + 2 * d + e) for a, b, c, d, e in zip(v, k1, k2, k3, k4)]
        s = math.sqrt(sum(abs(a) ** 2 for a in v))
        v = [a / s for a in v]
    return v


def dense_ground(terms, n, sector=None):
    d = 1 << n
    idx = [i for i in range(d) if sector is None or bin(i).count("1") == sector]
    cols = []
    for j in idx:
        e = [0j] * d
        e[j] = 1.0
        cols.append(hmul(terms, e))
    A = [[cols[j][i].real for j in range(len(idx))] for i in idx]
    # cyclic Jacobi (real symmetric)
    m = len(A)
    for _ in range(100):
        off = sum(A[p][q] ** 2 for p in range(m) for q in range(m) if p != q)
        if off < 1e-28:
            break
        for p in range(m):
            for q in range(p + 1, m):
                if abs(A[p][q]) < 1e-300:
                    continue
                t = 0.5 * math.atan2(2 * A[p][q], A[q][q] - A[p][p])
                c, s = math.cos(t), math.sin(t)
                for k in range(m):
                    x, y = A[k][p], A[k][q]
                    A[k][p], A[k][q] = c * x - s * y, s * x + c * y
                for k in range(m):
                    x, y = A[p][k], A[q][k]
                    A[p][k], A[q][k] = c * x - s * y, s * x + c * y
    return min(A[i][i] for i in range(m))


def gate_varqite() -> None:
    one = [1.0] * 6
    th0 = [0.3, -0.2, 0.5, 0.1, -0.4, 0.25]
    ops = a2_ops(one)
    H = Observable(H2)
    v = state(ops, 2, th0)
    ex = [energy(H2, v)]
    for _ in range(150):
        v = imag_rk4(H2, v, 0.01)
        ex.append(energy(H2, v))
    errs = []
    for dt, stride in ((0.01, 1), (0.005, 2)):
        q = ha.VarQITE(to_circuit(ops, 2, 6), H, th0, step_size=dt, max_steps=150 * stride, grad_tol=0.0, reg_lambda=1e-8)
        r = hyq.run(q, RefStatevector(7))
        tr = q.trajectory()
        check(len(tr) == 150 * stride + 1, "VarQITE trajectory length")
        errs.append(max(abs(tr[k * stride] - ex[k]) for k in range(151)))
        check(all(tr[i + 1] <= tr[i] + 1e-13 for i in range(len(tr) - 1)), "VarQITE dtau %g monotone" % dt)
        if dt == 0.01:
            fin = state(ops, 2, r.values[1:])
            o = abs(inner(fin, imag_rk4(H2, state(ops, 2, th0), 1.5))) ** 2
            check(1 - o < 1e-3, "VarQITE infidelity at tau 1.5: %.3e" % (1 - o))
            check(r.converged == 1, "VarQITE converged flag after max_steps")
    check(errs[0] < 3e-3 and 1.8 < errs[0] / errs[1] < 2.2, "VarQITE energy error %.3e, first-order ratio %.2f" % (errs[0], errs[0] / errs[1]))
    print("  VarQITE: max |E - E_exact| %.3e (dtau 0.01), %.3e (0.005)" % tuple(errs))
    # QNG vs gradient descent, scaled ansatz
    sc = [2.3, -0.5, 1.0, 0.4, 3.0, -0.25]
    ops = a2_ops(sc)
    Eg = dense_ground(H2, 2)
    best = {}
    for name, metric, lam, mul in (("gd", "diag", 1e8, 1e8), ("qng", "block_diag", 1e-3, 1.0)):
        it = None
        for j in range(13):
            eta = 0.025 * 2 ** (j / 2)
            q = ha.QNG(to_circuit(ops, 2, 6), H, th0, metric=metric, reg_lambda=lam, step_size=eta * mul, max_steps=4000,
                       grad_tol=1e-10)
            hyq.run(q, RefStatevector(7))
            k = next((i for i, e in enumerate(q.trajectory()) if e - Eg < 1e-5), None)
            if k is not None and (it is None or k < it):
                it = k
        best[name] = it
    ok = best["gd"] is not None and best["qng"] is not None
    ratio = (best["gd"] * 13) / (best["qng"] * 16) if ok else 0.0
    check(ok and ratio >= 3.0, "QNG >= 3x fewer circuits than GD: %r ratio %.2f" % (best, ratio))
    print("  QNG vs GD: iterations %r, circuit ratio %.2f" % (best, ratio))


# ================================================================== gate 3: JW / ADAPT
def pmul(a, b):
    (x1, z1), (x2, z2) = a, b
    x, z = x1 ^ x2, z1 ^ z2
    ph = (bin(x1 & z1).count("1") + bin(x2 & z2).count("1") - bin(x & z).count("1") + 2 * bin(z1 & x2).count("1")) % 4
    return (x, z), 1j ** ph


def omul(A, B):
    out = {}
    for ka, ca in A.items():
        for kb, cb in B.items():
            k, p = pmul(ka, kb)
            out[k] = out.get(k, 0) + ca * cb * p
    return {k: v for k, v in out.items() if abs(v) > 1e-14}


def oadd(A, B, s=1.0):
    out = dict(A)
    for k, v in B.items():
        out[k] = out.get(k, 0) + s * v
    return {k: v for k, v in out.items() if abs(v) > 1e-14}


def real_terms(A):
    assert all(abs(v.imag) < 1e-12 for v in A.values())
    return [(k[0], k[1], v.real) for k, v in sorted(A.items())]


def jw_problem():
    n = 4
    a = [{(1 << p, (1 << p) - 1): 0.5, (1 << p, (1 << (p + 1)) - 1): 0.5j} for p in range(n)]
    ad = [{k: v.conjugate() for k, v in x.items()} for x in a]
    car = True
    for p in range(n):
        for q in range(n):
            ac = oadd(omul(a[p], ad[q]), omul(ad[q], a[p]))
            car &= ac == ({(0, 0): 1} if p == q else {}) or (p == q and len(ac) == 1 and abs(ac.get((0, 0), 0) - 1) < 1e-14)
            car &= not oadd(omul(a[p], a[q]), omul(a[q], a[p]))
    check(car, "JW canonical anticommutation relations")
    eps = [0.31, -0.42, 0.17, 0.55]
    t = {(0, 1): -0.8, (1, 2): -0.6, (2, 3): -0.7, (0, 2): 0.25, (1, 3): -0.2, (0, 3): 0.15}
    U = {(0, 1): 0.9, (1, 2): 0.7, (2, 3): 0.8, (0, 3): 0.4}
    H = {}
    for p in range(n):
        H = oadd(H, {k: v * eps[p] for k, v in omul(ad[p], a[p]).items()})
    for (p, q), v in t.items():
        H = oadd(H, {k: c * v for k, c in oadd(omul(ad[p], a[q]), omul(ad[q], a[p])).items()})
    for (p, q), v in U.items():
        H = oadd(H, {k: c * v for k, c in omul(omul(ad[p], a[p]), omul(ad[q], a[q])).items()})
    pool = []
    for p in range(n):
        for q in range(p + 1, n):
            pool.append(real_terms({k: 1j * v for k, v in oadd(omul(ad[p], a[q]), omul(ad[q], a[p]), -1).items()}))
    for p, q, r, s in ((0, 1, 2, 3), (0, 2, 1, 3), (0, 3, 1, 2)):
        T = omul(omul(ad[p], ad[q]), omul(a[r], a[s]))
        pool.append(real_terms({k: 1j * v for k, v in oadd(T, {k: v.conjugate() for k, v in T.items()}, -1).items()}))
    pool += [[(1 << q, 1 << q, 1.0)] for q in range(n)] + [[(1 << q, 0, 1.0)] for q in range(n)]
    pool += [[(3 << q, 3 << q, 1.0)] for q in range(3)]
    return real_terms(H), pool


def adapt_state(ref_n, pool, chosen, th):
    ops = [Op("X", [q]) for q in range(ref_n)]
    for m, k in enumerate(chosen):
        for x, z, c in pool[k]:
            ops.append(Op("PAULI_ROT", [0], [(m, c, 0.0)], x=x, z=z))
    return state(ops, 4, th), ops


def random_control(HJ, pool, depth, Eg):
    chosen = [RNG.randrange(20) for _ in range(depth)]
    _, ops = adapt_state(1, pool, chosen, [0.0] * depth)
    c = to_circuit(ops, 4, depth)
    r = hyq.run(hyq.VQE(c, Observable(HJ), COBYLA([0.05 * RNG.uniform(-1, 1) for _ in range(depth)], max_evals=2000)),
                RefStatevector(5))
    return r.values[0] - Eg


def gate_adapt() -> None:
    HJ, pool = jw_problem()
    check(len(pool) == 20, "pool size 20")
    H = Observable(HJ)
    P = [Observable(p) for p in pool]
    Eg1 = dense_ground(HJ, 4, 1)
    ref = hyq.Circuit(4, 0)
    ref.x(0)
    for inner_kind in ("cobyla", "cmaes", "qng"):
        a = ha.ShadowAdapt(ref, H, P, inner=inner_kind, use_exact_gradients=True, max_ops=6, grad_tol=1e-6,
                           inner_max_evals=2000, seed=5)
        r = hyq.run(a, RefStatevector(5))
        hist = a.history()
        err = r.values[0] - Eg1
        check(-1e-9 < err < 1e-6 and len(r.values) - 1 <= 4 and r.converged == 1,
              "exact ADAPT (%s): error %.3e with %d ops" % (inner_kind, err, len(r.values) - 1))
        check(all(0 <= h[0] < 9 for h in hist[:-1]) and hist[-1][0] == -1, "exact ADAPT (%s): sector operators, history" % inner_kind)
        chosen = [h[0] for h in hist[:-1]]
        v, _ = adapt_state(1, pool, chosen, r.values[1:])
        check(abs(energy(HJ, v) - r.values[0]) < 1e-10, "exact ADAPT (%s): report energy == oracle on the chosen ops" % inner_kind)
        oc = a.circuit()
        check(oc.nparams == len(chosen) and oc.nops == 1 + sum(len(pool[k]) for k in chosen), "ADAPT circuit shape")
    for seed in (1, 2, 3):
        a = ha.ShadowAdapt(ref, H, P, n_snapshots=1500, mom_k=5, max_ops=4, grad_tol=1e-6, inner_max_evals=2000, seed=seed)
        r = hyq.run(a, RefStatevector(5))
        hist = a.history()
        err = r.values[0] - Eg1
        ok = True
        prior = energy(HJ, state([Op("X", [0])], 4, [])) - Eg1
        for idx, _, e in hist[:-1]:
            if prior > 1e-9 and not 0 <= idx < 6:
                ok = False
            prior = e - Eg1
        check(ok, "shadow ADAPT seed %d: single excitations while off the ground (%r)" % (seed, [h[0] for h in hist]))
        ctrl = sorted(random_control(HJ, pool, len(r.values) - 1, Eg1) for _ in range(9))
        check(err < 1e-6 and ctrl[4] > 10 * max(err, 1e-12) and ctrl[4] > 1e-3,
              "shadow ADAPT seed %d: error %.3e vs random-control median %.3e" % (seed, err, ctrl[4]))
    a = ha.ShadowAdapt(ref, H, P, n_snapshots=1500, mom_k=5, max_ops=3, inner_shots_per_group=20000, seed=9)
    r = hyq.run(a, NoiselessSim(_abi.HYQ_SIM_NATIVE_SV, 0, 21))
    check(r.flags & _abi.HYQ_FLAG_EXACT == 0 and r.values[0] - Eg1 < 0.05,
          "fully sampled ADAPT: no EXACT flag (%d), error %.3e" % (r.flags, r.values[0] - Eg1))
    # readout-inverse path accepted (rates 0 => identical estimates up to the flag)
    a = ha.ShadowAdapt(ref, H, P, n_snapshots=300, mom_k=3, max_ops=1, ro_u=[0.01] * 4, ro_d=[0.02] * 4, seed=4)
    r = hyq.run(a, RefStatevector(5))
    check(r.flags & _abi.HYQ_FLAG_MITIGATED != 0, "readout inverse sets MITIGATED")
    print("  ADAPT: exact <= 4 ops; shadow seeds 1-3 pass; readout-inverse run flags %d" % r.flags)


# ================================================================== validation
def gate_validation() -> None:
    c = hyq.Circuit(2, 2)
    c.ry(0, param(0))
    c.ry(1, param(1))
    H = Observable([("ZZ", 1.0), ("XI", 0.5)])
    check(raises(ValueError, ha.QNG, c, H, [0.1]) is not None, "theta0 length")
    check(raises(ValueError, ha.QNG, c, H, [0.1, float("nan")]) is not None, "theta0 NaN")
    check(raises(TypeError, ha.QNG, c, [("ZZ", 1.0)], [0.1, 0.2]) is not None, "H type")
    check(raises(ValueError, ha.QNG, c, H, [0.1, 0.2], metric="nope") is not None, "metric name")
    check(raises(ValueError, ha.QNG, c, H, [0.1, 0.2], overlap="nope") is not None, "overlap name")
    check(raises(ValueError, ha.QNG, c, H, [0.1, 0.2], clip_psd=2) is not None, "switch 2 refused (Trap #47)")
    check(raises(ValueError, ha.QNG, c, H, [0.1, 0.2], max_steps=True) is not None or
          raises(TypeError, ha.QNG, c, H, [0.1, 0.2], max_steps=True) is not None, "bool for size_t refused (Trap #47)")
    check(raises(ValueError, ha.QNG, c, H, [0.1, 0.2], max_steps=-1) is not None, "negative size refused (Trap #38)")
    check(raises(ValueError, ha.QNG, c, H, [0.1, 0.2], metric_kind=1) is not None, "hidden field refused")
    check(raises(ValueError, ha.QNG, c, H, [0.1, 0.2], bogus=1) is not None, "unknown option")
    check(raises(ValueError, ha.QNG, c, H, [0.1, 0.2], step_size=float("inf")) is not None, "inf step")
    e = raises(HyqError, ha.QNG, c, H, [0.1, 0.2], reg_lambda=0.0)
    check(e is not None, "lambda 0 => NULL constructor => HyqError")
    e = raises(HyqError, ha.VarQITE, c, H, [0.1, 0.2], metric=4)
    check(e is not None, "metric 4 => HyqError")
    q = ha.QNG(c, H, [0.1, 0.2], enforce_monotonic=True, max_backtracks=3)
    check(q.nparams == 2 and q.trajectory() == [], "empty trajectory before the run")
    pz = [Observable([("ZI", 1.0), ("XI", 1.0)])]
    check(raises(HyqError, ha.ShadowAdapt, hyq.Circuit(2, 0), H, pz) is not None, "non-commuting pool terms")
    check(raises(HyqError, ha.ShadowAdapt, hyq.Circuit(2, 0), H, [Observable([("II", 1.0)])]) is not None, "identity pool term")
    check(raises(ValueError, ha.ShadowAdapt, c, H, [Observable([("XI", 1.0)])]) is not None, "parametrized ref")
    check(raises(ValueError, ha.ShadowAdapt, hyq.Circuit(2, 0), H, []) is not None, "empty pool")
    check(raises(ValueError, ha.ShadowAdapt, hyq.Circuit(2, 0), H, [Observable([("XI", 1.0)])], ro_u=[0.1, 0.1]) is not None, "ro_u alone")
    check(raises(ValueError, ha.ShadowAdapt, hyq.Circuit(2, 0), H, [Observable([("XI", 1.0)])], ro_u=[0.1], ro_d=[0.1]) is not None, "ro length")
    check(raises(ValueError, ha.ShadowAdapt, hyq.Circuit(2, 0), H, [Observable([("XI", 1.0)])], inner="lbfgs") is not None, "inner name")
    check(raises(HyqError, ha.ShadowAdapt, hyq.Circuit(2, 0), H, [Observable([("XI", 1.0)])], mom_k=5000) is not None, "mom_k > S")
    check(raises(ValueError, ha.ShadowAdapt, hyq.Circuit(2, 0), H, [Observable([("XI", 1.0)])], use_exact_gradients=2) is not None, "switch 2")


def gate_gpu() -> None:
    if not hyq.gpu_available():
        print("  GPU: CPU-only build or no device -> GPU parity skipped")
        return
    from hyq import GpuNoiselessSim
    H3 = h3_terms()
    worst = 0.0
    HJ, pool = jw_problem()
    ref = hyq.Circuit(4, 0)
    ref.x(0)
    with NoiselessSim(_abi.HYQ_SIM_NATIVE_SV, 0, 13) as bc, GpuNoiselessSim(_abi.HYQ_SIM_NATIVE_SV, 0, 13) as bg:
        for mk in (lambda: ha.QNG(to_circuit(circ_C1(), 3, 4), Observable(H3), [0.37, -0.81, 1.13, 0.52], metric="full",
                                  max_steps=1, grad_tol=0.0, reg_lambda=1.0),
                   lambda: ha.QNG(to_circuit(circ_C2(), 3, 5), Observable(H3), [-0.42, 0.66, 0.91, -1.27, 0.35],
                                  metric="block_diag", max_steps=1, grad_tol=0.0, reg_lambda=0.01),
                   lambda: ha.VarQITE(to_circuit(a2_ops([1.0] * 6), 2, 6), Observable(H2), [0.3, -0.2, 0.5, 0.1, -0.4, 0.25],
                                      max_steps=3, grad_tol=0.0),
                   lambda: ha.ShadowAdapt(ref, Observable(HJ), [Observable(p) for p in pool], use_exact_gradients=True,
                                          inner="qng", max_ops=2, inner_max_evals=5)):
            a, g = hyq.run(mk(), bc).values, hyq.run(mk(), bg).values
            worst = max(worst, max(abs(u - v) for u, v in zip(a, g)))
    check(worst < 1e-9, "GpuNoiselessSim QNG / VarQITE / ADAPT == CPU (worst %.2e)" % worst)
    print("  GPU: QNG / VarQITE / ADAPT parity worst |d| %.2e" % worst)


def main() -> int:
    t0 = time.perf_counter()
    print("hyq adaptive (r023c) — lib %s" % _abi.lib._name)
    check(ha.HAVE_ADAPTIVE_SYMBOLS, "libhyq exports the r023c symbols")
    for g in (gate_identity, gate_varqite, gate_adapt, gate_validation, gate_gpu):
        g()
    print("test_adaptive.py: %d checks, %d failures (%.2f s)" % (CHECKS, FAILS, time.perf_counter() - t0))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
