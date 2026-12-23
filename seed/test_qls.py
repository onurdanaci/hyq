"""Tests of the variational solver. The EPANET part runs when EPANET_LIB (patched libepanet2) and EPANET_NETS
(folder with Net1.inp, Net2.inp, Net3.inp) are set."""
import ctypes as C, os
import numpy as np
import noisy_core as nc, qls


def hw(n):
    return nc.Hardware(T1=[120.] * n, T2=[100.] * n, T2star=[50.] * n, eps1=[3e-4] * n, t1=[.036] * n, ro_u=[.01] * n, ro_d=[.03] * n,
                       pairs=[[q, q + 1] for q in range(n - 1)], eps2=[.0057] * (n - 1), t2=[.235] * (n - 1))


def network(n, extra, rng):
    """Grounded graph Laplacian: a random tree plus `extra` loops, conductances over 4 decades, 2 grounded nodes."""
    A = np.zeros((n, n)); E = [(i, int(rng.integers(i))) for i in range(1, n)] + [tuple(rng.choice(n, 2, False)) for _ in range(extra)]
    for i, j in E: g = 10 ** rng.uniform(-2, 2); A[i, i] += g; A[j, j] += g; A[i, j] -= g; A[j, i] -= g
    for i in rng.choice(n, 2, False): A[i, i] += 10 ** rng.uniform(-1, 1)
    return A


def test_tomography():
    for n in (2, 3, 4):
        q = qls.QLS(hw(n), nq=n, noise=False, readout=False); th = np.random.default_rng(n).uniform(-3, 3, q.nparams); v = q.ansatz(th)
        assert abs(q.tomography(th) - np.outer(v, v)).max() < 1e-12
    print("2^n settings reproduce the full real density matrix: ok")


def test_reachable():
    """The ansatz must reach every real state. Full CZ layers on a 3-qubit line do not: they conserve <Y0 Y2>."""
    from scipy.optimize import least_squares
    rng = np.random.default_rng(5)
    for n in (3, 4):
        q = qls.QLS(hw(n), nq=n); worst = 0
        for _ in range(10):
            x = rng.normal(size=2 ** n); x /= np.linalg.norm(x)
            worst = max(worst, min(np.linalg.norm(least_squares(lambda t: q.ansatz(t) - x, rng.uniform(-3, 3, q.nparams)).fun) for _ in range(12)))
        assert worst < 1e-5
    print("ansatz reaches random real states on 3 and 4 qubits: ok")


def test_linear_systems():
    rng = np.random.default_rng(0); q = qls.QLS(hw(3), shots=2000, refine_tol=1e-6, max_refine=60); worst = 0
    for n, extra in ((5, 0), (30, 0), (40, 25), (120, 80)):
        for _ in range(5):
            A = network(n, extra, rng); x0 = rng.normal(size=n); x = q.solve(A, A @ x0); s = q.stats()
            if not s["unfinished"]: worst = max(worst, np.sqrt((x - x0) @ A @ (x - x0) / (x0 @ A @ x0)))
            else: print("   one stall, as expected for this noise: core condition number %.0f" % s["max_kappa"])
            assert (s["max_core"] == 0) if extra == 0 else (s["max_core"] <= 8)
            assert s["unfinished"] == 0 or s["max_kappa"] > 300, "stalled on a well-conditioned core"
    print("noisy solves of random networks, worst error in the energy norm: %.1e" % worst); assert worst < 1e-3


def test_control():
    rng = np.random.default_rng(1); A = network(60, 40, rng); b = rng.normal(size=60); r = {}
    for t in ("exact", "none"):
        q = qls.QLS(hw(3), shots=2000, refine_tol=1e-3, max_refine=100, train=t); q.solve(A, b); r[t] = q.stats()
    print("runs needed: trained %d, random angles %d (unfinished: %d)" % (r["exact"]["vqls_runs"], r["none"]["vqls_runs"], r["none"]["unfinished"]))
    assert r["exact"]["unfinished"] == 0 and r["exact"]["vqls_runs"] < r["none"]["vqls_runs"] / 3


def epanet_run(E, inp, setup=None):
    r = C.byref; assert E.ENopen(inp.encode(), os.devnull.encode(), b"") < 100
    nn, nt = C.c_int(), C.c_int(); E.ENgetcount(0, r(nn)); E.ENgetcount(1, r(nt)); setup and setup()
    E.ENopenH(); E.ENinitH(0); t, dt, v, H, err, warn = C.c_long(), C.c_long(), C.c_float(), {}, 0, 0
    while True:
        e = E.ENrunH(r(t))
        if e > 100: err = e; break
        warn += e > 0; H[t.value] = [E.ENgetnodevalue(i + 1, 10, r(v)) or v.value for i in range(nn.value - nt.value)]
        e = E.ENnextH(r(dt))
        if e > 100: err = e; break
        if dt.value <= 0: break
    E.ENcloseH(); E.ENsetlinearsolver(None, None, 0); E.ENclose(); return H, warn, err


def test_epanet():
    if "EPANET_LIB" not in os.environ:
        print("EPANET part skipped: set EPANET_LIB and EPANET_NETS"); return
    E = C.CDLL(os.environ["EPANET_LIB"])
    for net in ("Net1", "Net2", "Net3"):
        inp = os.path.join(os.environ["EPANET_NETS"], net + ".inp"); ref, _, _ = epanet_run(E, inp)
        q = qls.QLS(hw(3), shots=200, refine_tol=1e-2, max_deg=2 if net == "Net3" else -1)       # -1: keep 8 nodes although the rules could solve it all
        H, warn, err = epanet_run(E, inp, lambda: q.attach(E)); s = q.stats(); T = sorted(set(ref) & set(H)); d = max(np.abs(np.array(ref[t]) - H[t]).max() for t in T)
        print("%s inside EPANET: %d common steps, max head difference %.1e ft, %d VQLS runs, %d circuits, %.2g shots" % (net, len(T), d, s["vqls_runs"], s["circuits"], s["shots"]))
        assert err == 0 and warn == 0 and d < .05 and len(T) >= len(ref) - 2
        again, _, _ = epanet_run(E, inp); assert again == ref                                 # NULL restores the built-in solver
    fail = qls.CB(lambda *a: 1); _, _, err = epanet_run(E, inp, lambda: E.ENsetlinearsolver(fail, None, 1))
    assert err == 110; print("a failing solver stops the run with error 110: ok")


if __name__ == "__main__":
    test_tomography(); test_reachable(); test_linear_systems(); test_control(); test_epanet(); print("ALL PASSED")
