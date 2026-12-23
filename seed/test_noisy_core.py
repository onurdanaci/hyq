"""Independent checks: Qulacs for the ideal circuit, Qiskit Aer for the noise, brute-force confusion matrices
and real multinomial sampling for the measurement model."""
import dataclasses, numpy as np, qulacs
from qulacs import gate as qg
import composed_noise as cn, noisy_core as nc, pauli_engine as pe

rng = np.random.default_rng(0)
CZ = np.diag([1, 1, 1, -1]).astype(complex)
SXm = np.array([[1 + 1j, 1 - 1j], [1 - 1j, 1 + 1j]]) / 2
P = dict(I=np.eye(2), X=np.array([[0, 1], [1, 0]]), Y=np.array([[0, -1j], [1j, 0]]), Z=np.diag([1, -1]))


def hardware(n, **kw):
    T1 = rng.uniform(80, 180, n); T2 = T1 * rng.uniform(.4, 1.5, n); pairs = [[q, q + 1] for q in range(n - 1)]; t2 = rng.uniform(.2, .4, n - 1)
    d = dict(T1=T1, T2=T2, T2star=.5 * T2, eps1=np.full(n, 1e-3), t1=np.full(n, .036), ro_u=rng.uniform(.005, .02, n), ro_d=rng.uniform(.02, .05, n), pairs=pairs,
             eps2=[1.4 * cn.relaxation_floor(t, (T1[a], T2[a]), (T1[b], T2[b])) for t, (a, b) in zip(t2, pairs)], t2=t2)
    return nc.Hardware(**{**d, **kw})


def logical(n, layers, ring=True):
    ops, k = [], 0
    for _ in range(layers):
        for q in range(n):
            ops += [("ry", [q], k, 1.0, 0.0), ("rx", [q], k + 1, -.5, .7), ("rz", [q], k, 2.0, -.2)]; k += 2
        ops += [("h", [0]), ("x", [n - 1]), ("rz", [0], None, 1.0, .123)]
        ops += [(("cx", "cz")[q % 2], [q, (q + 1) % n]) for q in range(n if ring else n - 1)]
    return ops, k


def ham(n, m):
    T = [({}, .37)]
    for _ in range(m):
        qs = rng.permutation(n)[:rng.integers(1, min(n, 4) + 1)]; T.append(({int(q): "XYZ"[rng.integers(3)] for q in qs}, float(rng.normal())))
    return T


def ideal(ops, th, T, n):
    s = qulacs.QuantumState(n)
    for name, q, *r in ops:
        k, sc, of = (r + [None, 1.0, 0.0][len(r):]); a = (0 if k is None else sc * th[k]) + of
        {"rx": lambda: qg.RX(q[0], -a), "ry": lambda: qg.RY(q[0], -a), "rz": lambda: qg.RZ(q[0], -a), "h": lambda: qg.H(q[0]), "x": lambda: qg.X(q[0]),
         "cx": lambda: qg.CNOT(*q), "cz": lambda: qg.CZ(*q)}[name]().update_quantum_state(s)
    O = qulacs.Observable(n)
    for t, c in T:
        O.add_operator(c, " ".join(f"{p} {q}" for q, p in t.items()))
    return O.get_expectation_value(s)


def native_ops(c, th):
    a = [c.off[i] + sum(c.coef[k] * th[c.idx[k]] for k in range(c.ptr[i], c.ptr[i + 1])) for i in range(len(c.ptr) - 1)]
    return [(int(k), int(x), int(y), a[g] if k == 0 else 0.) for k, x, y, g in zip(c.kind, c.q0, c.q1, c.ang)]


def test_transpile():
    w = 0
    for n in (2, 4, 6):
        for level in (0, 1, 2, 3):
            hw = hardware(n); ops, k = logical(n, 2, ring=n > 2); T = ham(n, 12); c = nc.transpile(ops, n, hw, level); j = nc.Job(c, T, hw, noise=False)
            for _ in range(3):
                th = rng.uniform(-6, 6, k); w = max(w, abs(j.energy(th) - ideal(ops, th, T, n)))
    print("Qiskit C + rebinding vs Qulacs, ideal circuit: %.1e" % w); assert w < 1e-10


def test_noise_vs_aer():
    from qiskit import QuantumCircuit; from qiskit_aer import AerSimulator
    from qiskit_aer.noise import NoiseModel, thermal_relaxation_error
    from qiskit_aer.noise.device.models import _device_depolarizing_error as dep
    n = 4; hw = hardware(n); ops, k = logical(n, 2); c = nc.transpile(ops, n, hw); th = rng.uniform(-3, 3, k); m = NoiseModel()
    rel = lambda q, t: thermal_relaxation_error(hw.T1[q], hw.T2[q], t)
    for q in range(n):
        m.add_quantum_error(dep([q], hw.eps1[q], rel(q, hw.t1[q])).compose(rel(q, hw.t1[q])), ["sx", "x"], [q])
    for (a, b), e, t in zip(hw.pairs.tolist(), hw.eps2, hw.t2):
        for x, y in ((a, b), (b, a)):
            R = rel(x, t).expand(rel(y, t)); m.add_quantum_error(dep([x, y], e, R).compose(R), ["cz"], [x, y])
    qc = QuantumCircuit(n)
    for kd, x, y, a in native_ops(c, th):
        qc.rz(a, x) if kd == 0 else qc.sx(x) if kd == 1 else qc.x(x) if kd == 2 else qc.cz(x, y)
    qc.save_density_matrix(); rho = AerSimulator(method="density_matrix", noise_model=m).run(qc, optimization_level=0).result().data()["density_matrix"].data
    r = nc.Job(c, [({0: "Z"}, 1.)], hw).state(th); d = abs(pe.density_matrix(r, n) - rho).max()
    print("noisy native gates vs Aer density matrix: %.1e" % d); assert d < 1e-9


def reference(c, th, hw, fold, twirl, correlated, idle=False, dd=False, f1=False):
    """Same physics assembled gate by gate through the separately tested pauli_engine."""
    ops, clock, touched, n = [], np.zeros(hw.n), [False] * hw.n, hw.n; q_ = lambda q: (hw.T1[q], hw.T2[q]); n1 = lambda q: cn.one_qubit_noise(hw.eps1[q], hw.t1[q], *q_(q))
    def wait(q, t):
        if idle and t > 1e-9 and touched[q]:
            if dd and t >= 2 * hw.t1[q]:
                ops.append((np.eye(2), [q], [cn.compose(t - 2 * hw.t1[q], *q_(q))])); ops.extend([(np.eye(2), [q], [n1(q)])] * 2)
            else:
                ops.append((np.eye(2), [q], [cn.compose(t, hw.T1[q], hw.T2star[q])]))
        clock[q] += t
    for kd, a, b, x in native_ops(c, th):
        if kd == 0: ops.append((np.diag([np.exp(-.5j * x), np.exp(.5j * x)]), [a], None))
        elif kd in (1, 2):
            for i in range(fold if f1 else 1):
                G = SXm if kd == 1 else P["X"]; ops.append((G if i % 2 == 0 else G.conj().T, [a], [n1(a)])); clock[a] += hw.t1[a]
            touched[a] = True
        else:
            t0 = max(clock[a], clock[b]); wait(a, t0 - clock[a]); wait(b, t0 - clock[b]); p = [sorted(z) for z in hw.pairs.tolist()].index(sorted((a, b)))
            if correlated: p2, ra, rb = cn.pair_noise_correlated(hw.eps2[p], hw.t2[p], q_(a), q_(b)); N = cn.superop_pair(ra, rb) @ cn.superop_depol2(p2)
            else: N = cn.superop_pair(*cn.pair_noise_local(hw.eps2[p], hw.t2[p], q_(a), q_(b)))
            ops.append((CZ, [a, b], N)); clock[[a, b]] += fold * hw.t2[p]; touched[a] = touched[b] = True
    end = clock.max()
    for q in range(n): wait(q, end - clock[q])
    return pe.run(ops, n, fold, twirl)[0]


def test_folds_idle():
    w = 0; n = 4
    for tw in (False, True):
        for co in (False, True):
            for idle, dd, f1 in ((0, 0, 0), (1, 0, 0), (1, 1, 0), (1, 1, 1)):
                hw = hardware(n); ops, k = logical(n, 2); c = nc.transpile(ops, n, hw); th = rng.uniform(-3, 3, k); j = nc.Job(c, ham(n, 3), hw, twirl=tw, correlated=co, idle=idle, dd=dd, fold_1q=f1, folds=(1, 3, 5))
                for i, f in enumerate((1, 3, 5)): w = max(w, abs(j.state(th, i) - reference(c, th, hw, f, tw, co, idle, dd, f1)).max())
    print("folds x twirl x idle x DD vs gate-by-gate reference: %.1e" % w); assert w < 1e-10      # the reference goes through Kraus operators, ~2e-14 round-off per gate


def test_prx():
    """IQM-style native gate PRX(theta, phi) = RZ(phi) RX(theta) RZ(-phi), both angles symbolic."""
    n = 3; hw = hardware(n); i32 = lambda x: np.array(x, np.int32); th = rng.uniform(-3, 3, 6); w = 0
    c = nc.Native(i32([5, 5, 3, 5, 3]), i32([0, 1, 0, 1, 1]), i32([0, 0, 1, 0, 2]), i32([0, 2, 0, 4, 0]), i32(range(7)), i32(range(6)), np.ones(6), np.zeros(6), 6, i32([0, 1, 2]))
    rz = lambda a: np.diag([np.exp(-.5j * a), np.exp(.5j * a)]); prx = lambda a, f: rz(f) @ (np.cos(a / 2) * np.eye(2) - 1j * np.sin(a / 2) * P["X"]) @ rz(-f)
    n1 = lambda q: [cn.one_qubit_noise(hw.eps1[q], hw.t1[q], hw.T1[q], hw.T2[q])]
    def N(p): a, b = hw.pairs[p]; p2, x, y = cn.pair_noise_correlated(hw.eps2[p], hw.t2[p], (hw.T1[a], hw.T2[a]), (hw.T1[b], hw.T2[b])); return cn.superop_pair(x, y) @ cn.superop_depol2(p2)
    for f in (1, 3):
        rep = lambda a, g, q: [(prx(a * (-1) ** i, g), [q], n1(q)) for i in range(f)]
        ref = pe.run(rep(*th[:2], 0) + rep(*th[2:4], 1) + [(CZ, [0, 1], N(0))] + rep(*th[4:], 1) + [(CZ, [1, 2], N(1))], n, f, True)[0]
        w = max(w, abs(nc.Job(c, [({0: "Z"}, 1.)], hw, twirl=True, folds=(f,), fold_1q=True).state(th) - ref).max())
    print("native PRX(theta, phi) and CZ vs reference: %.1e" % w); assert w < 1e-12


def measured(rho, base, n, hw, perfect=False):
    """Outcome probabilities after rotating every qubit to its measurement basis, then the confusion matrix."""
    H = np.array([[1, 1], [1, -1]]) / 2 ** .5; U = np.eye(1); R = np.eye(1)
    for q in range(n):
        U = np.kron({"X": H, "Y": H @ np.diag([1, -1j])}.get(base.get(q, "Z"), np.eye(2)), U)
        u, d = (0, 0) if perfect else (hw.ro_u[q], hw.ro_d[q]); R = np.kron(np.array([[1 - u, d], [u, 1 - d]]), R)
    return R @ np.diag(U @ rho @ U.conj().T).real


def test_measurement():
    n = 4; hw = hardware(n); ops, k = logical(n, 1); c = nc.transpile(ops, n, hw); th = rng.uniform(-3, 3, k); T = ham(n, 15); lay = c.layout
    kw = dict(twirl=True); rho = pe.density_matrix(nc.Job(c, T, hw, **kw).state(th), n); bits = np.array([[1 - 2 * (i >> q & 1) for q in range(n)] for i in range(2 ** n)])
    phys = [({int(lay[q]): p for q, p in t.items()}, x) for t, x in T]; val = lambda t: np.prod([bits[:, q] for q in t], axis=0) if t else np.ones(2 ** n)
    E = sum(x * (measured(rho, t, n, hw) @ val(t)) for t, x in phys); j = nc.Job(c, T, hw, readout=True, shots=20000, **kw); e, d = j.energy(th, details=True)
    print("asymmetric readout vs confusion matrix: %.1e" % abs(e - E)); assert abs(e - E) < 1e-12
    # groups rebuilt here, then real multinomial sampling
    L = sorted([a for a in phys if a[0]], key=lambda a: -abs(a[1])); G = []
    for t, x in L:
        for b, g in G:
            if all(b.get(q, p) == p for q, p in t.items()): b.update(t); g.append((t, x)); break
        else: G.append((dict(t), [(t, x)]))
    w = np.array([sum(abs(x) for _, x in g) for _, g in G]); N = 20000 * w / w.sum(); S = np.zeros(4000)
    for (b, g), m in zip(G, N): p = measured(rho, b, n, hw); f = sum(x * val(t) for t, x in g); S += rng.multinomial(round(m), p / p.sum(), 4000) @ f / round(m)
    print("shot-noise sigma: model %.5f, sampled %.5f" % (d[0, 1], S.std())); assert abs(S.std() / d[0, 1] - 1) < .05
    z = [j.energy(th, seed=i) for i in range(4000)]; assert abs(np.std(z) / d[0, 1] - 1) < .05 and abs(np.mean(z) - e) < 4 * d[0, 1] / 4000 ** .5
    m = nc.Job(c, T, hw, readout=True, ro_mitigate=True, shots=20000, **kw).energy(th, details=True); x = nc.Job(c, T, hw, **kw).energy(th)
    print("readout mitigation: bias %.1e, sigma x%.2f" % (abs(m[0] - x), m[1][0, 1] / d[0, 1])); assert abs(m[0] - x) < 1e-12


def test_zne_spsa():
    n = 4; hw = hardware(n); ops, k = logical(n, 2, ring=False); T = [({q: "Z", q + 1: "Z"}, -1.) for q in range(n - 1)] + [({q: "X"}, -1.) for q in range(n)]; c = nc.transpile(ops, n, hw)
    a = nc.Job(c, T, hw, twirl=True, folds=(1, 3, 5), fold_1q=True, zne="exp"); i = nc.Job(c, T, hw, noise=False); raw = zn = 0
    for _ in range(20): th = rng.uniform(-3, 3, k); e, d = a.energy(th, details=True); x = i.energy(th); raw += abs(d[0, 0] - x) / 20; zn += abs(e - x) / 20
    print("mean |error|: raw %.4f, ZNE %.4f" % (raw, zn)); assert zn < raw / 5
    s = nc.Job(c, T, hw, twirl=True, shots=1e4, readout=True); th, h = s.spsa(np.full(k, .1), 300, seed=1); print("SPSA under noise: %.3f -> %.3f" % (h[:5].mean(), h[-5:].mean())); assert h[-5:].mean() < h[:5].mean() - .5
    try: nc.Job(c, T, dataclasses.replace(hw, eps1=np.full(n, 1e-6))); assert False
    except ValueError as x: print("below-floor calibration is refused:", x)


if __name__ == "__main__":
    for f in (test_transpile, test_noise_vs_aer, test_folds_idle, test_prx, test_measurement, test_zne_spsa): f()
    print("ALL PASSED")
