"""r024d gates for py/qising: ABI layout, handles, strict guards, zero-copy vs pure-Python bitwise parity,
stdlib-only import, lazy SDK hints, CFUNCTYPE exception firewall, GIL release, and the offline D-Wave pipeline
(embed -> Zephyr [-2, 1] autoscale -> sample -> unembed) with the embedding cache across Ax=b and LNS.

Run: PYTHONPATH=py QISING_LIB=build/libqising.{dylib,so} python3 py/tests/test_qising.py
"""

import os
import struct
import subprocess
import sys
import threading
import time
from pathlib import Path

import qising
from qising import _abi
from qising.providers import DWavePhysicalProvider, LeapHybridProvider, MockDWaveTransport, zephyr_graph

PASS, FAIL, SKIP = [0], [0], []


def check(cond, msg):
    if cond:
        PASS[0] += 1
    else:
        FAIL[0] += 1
        print("FAIL:", msg)


def raises(exc, fn, *a, **kw):
    try:
        fn(*a, **kw)
    except exc as e:
        return e
    except Exception as e:  # wrong type
        print("  (raised %s: %s)" % (type(e).__name__, e))
        return None
    return None


def bits(x):
    return [struct.pack("<d", v) for v in x]


def lcg(seed):
    s = [seed & 0xFFFFFFFF]

    def nxt():
        s[0] = (1103515245 * s[0] + 12345) & 0x7FFFFFFF
        return s[0]
    return nxt


def frustrated(ctx, n, seed, with_h=True):
    r = lcg(seed)
    J = {(i, j): (1.0 if r() & 1 else -1.0) for i in range(n) for j in range(i + 1, n)}
    h = [((r() % 5) - 2) * 0.25 if with_h else 0.0 for _ in range(n)]
    return qising.BQM(ctx, h, J), h, J


def ground(bqm, n):
    return min(bqm.energy([1 if (x >> i) & 1 else -1 for i in range(n)]) for x in range(1 << n))


def valid_chains(chains, J, graph):
    edges = set(graph.edgelist)
    owner = {}
    for i, c in enumerate(chains):
        if not c:
            return False
        for q in c:
            if q in owner or not graph.active[q]:
                return False
            owner[q] = i
    adj = {}
    for u, v in edges:
        adj.setdefault(u, []).append(v)
        adj.setdefault(v, []).append(u)
    for i, c in enumerate(chains):  # connected
        seen, st = {c[0]}, [c[0]]
        while st:
            q = st.pop()
            for r in adj.get(q, ()):
                if r not in seen and owner.get(r) == i:
                    seen.add(r)
                    st.append(r)
        if len(seen) != len(c):
            return False
    for (i, j) in J:  # every logical coupler has a physical one
        if not any(owner.get(r) == j for q in chains[i] for r in adj.get(q, ())):
            return False
    return True


# ------------------------------------------------------------------ 0. ABI, handles, guards
def test_abi_handles_guards():
    check(qising.abi_version() == 1 and qising.QISING_ABI == 1, "ABI version 1")
    import ctypes
    check(ctypes.sizeof(_abi.SampleOptions) == 152 and ctypes.sizeof(_abi.HardwareGraph) == 80 and
          ctypes.sizeof(_abi.SampleSet) == 80 and ctypes.sizeof(_abi.LinsolveOptions) == 208 and
          ctypes.sizeof(_abi.LinsolveStats) == 72 and ctypes.sizeof(_abi.GpuInfo) == 304 and
          ctypes.sizeof(_abi.HwSchedule) == 56, "LP64 struct sizes (also asserted at import against *_init)")
    ctx = qising.Context()
    b = qising.BQM(ctx, [0.5, -0.25], {(0, 1): 1.0})
    for bad in (True, 2.0, "3"):
        check(isinstance(raises(TypeError, qising.sample, ctx, b, num_reads=bad), TypeError),
              "num_reads=%r rejected with TypeError" % (bad,))
    check(isinstance(raises(ValueError, qising.sample, ctx, b, backend="nope"), ValueError), "unknown backend name")
    check(isinstance(raises(TypeError, qising.sample, ctx, b, no_such_option=1), TypeError), "unknown option")
    check(isinstance(raises(TypeError, qising.sample, ctx, b, reserved=0), TypeError), "reserved field read-only")
    check(isinstance(raises(ValueError, qising.sample, ctx, b, seed=-1), ValueError), "unsigned seed rejects -1")
    e = raises(qising.QisingError, qising.sample, ctx, b, num_reads=0)
    check(e is not None and e.code == _abi.E_ARG, "C validation surfaces as QisingError(E_ARG)")
    # borrow counting: closing the context while a model lives defers the destroy
    ctx.close()
    check(ctx._raw is not None, "context destroy deferred while the BQM borrows it")
    check(isinstance(raises(ValueError, b.energy, [1, 1]), ValueError), "closed context makes dependants unusable")
    b.close()
    check(ctx._raw is None and b._raw is None, "last borrower released -> both destroyed")
    b.close()
    ctx.close()  # idempotent
    with qising.Context() as c2:
        with qising.BQM(c2, [1.0], None) as b2:
            check(b2.energy([-1]) == -1.0, "context managers")
    check(c2.closed and b2.closed, "closed on exit")
    g = qising.gpu_info()
    check(g["available"] in (0, 1), "gpu_info probe")


# ------------------------------------------------------------------ 1. zero-copy vs pure Python, bitwise
def test_fast_path_parity():
    try:
        import numpy as np
        import scipy.sparse as sp
    except ImportError:
        SKIP.append("numpy/scipy fast path (not installed for %s)" % sys.version.split()[0])
        return
    ctx = qising.Context()
    n = 12
    dense = [[0.0] * n for _ in range(n)]
    r = lcg(5)
    for i in range(n):
        dense[i][i] = 4.0 + (r() % 7) * 0.125
        for j in (i - 1, i + 1, i + 3):
            if 0 <= j < n and j != i:
                v = -0.25 - (r() % 3) * 0.125
                dense[i][j] = v
    for i in range(n):  # symmetrize
        for j in range(i):
            dense[i][j] = dense[j][i] = min(dense[i][j], dense[j][i])
    b = [((r() % 11) - 5) * 0.1 for _ in range(n)]
    A = sp.csr_matrix(np.array(dense))
    A.indptr = A.indptr.astype(np.int64)  # canonical, already typed: zero-copy for all three buffers
    c = qising.as_csr(A)
    check(np.shares_memory(c.indptr, A.indptr) and np.shares_memory(c.indices, A.indices) and
          np.shares_memory(c.data, A.data), "scipy CSR passed zero-copy (indptr int64, indices int32, data float64)")
    for backend, extra in (("cpu_sa", dict(bits_per_var=6, max_outer_iters=30)),
                           ("ref_krylov_fp64", dict(max_outer_iters=60))):
        o = dict(matrix_type="spd", rel_tol=1e-9, **extra)
        smp = dict(backend=backend, num_reads=8, num_sweeps=200, seed=7)
        x1, s1 = qising.solve_linear(ctx, A, np.array(b), sample=smp, **o)
        x2, s2 = qising.solve_linear(ctx, dense, b, sample=smp, **o)
        check(isinstance(x1, np.ndarray) and isinstance(x2, list), "%s: ndarray in -> ndarray out, list in -> list" % backend)
        check(bits(list(x1)) == bits(x2) and s1.outer_iters == s2.outer_iters and
              bits([s1.rel_residual]) == bits([s2.rel_residual]),
              "%s: scipy zero-copy and pure-Python solves are bitwise identical (%d steps, rel %.2e)"
              % (backend, s1.outer_iters, s1.rel_residual))
        check(s1.status == 0 and s1.rel_residual <= 1e-9, "%s: converged (status %d rel %.2e)" % (backend, s1.status,
                                                                                            s1.rel_residual))
    # BQM from numpy COO vs dict: same topology hash, identical sample sets
    rows = np.array([i for i in range(n) for j in range(i + 1, n)], np.int32)
    cols = np.array([j for i in range(n) for j in range(i + 1, n)], np.int32)
    vals = np.array([(1.0 if (i * 7 + j) % 3 else -1.0) for i in range(n) for j in range(i + 1, n)])
    h = np.linspace(-0.5, 0.5, n)
    b1 = qising.BQM(ctx, h, (rows, cols, vals))
    b2 = qising.BQM(ctx, [float(x) for x in h], {(int(i), int(j)): float(v) for i, j, v in zip(rows, cols, vals)})
    s1 = qising.sample(ctx, b1, num_reads=16, seed=3)
    s2 = qising.sample(ctx, b2, num_reads=16, seed=3)
    check(b1.info()["topology_hash"] == b2.info()["topology_hash"] and s1.samples == s2.samples and
          bits(s1.energies) == bits(s2.energies), "BQM: numpy COO and dict inputs give bitwise identical samples")
    # binary least squares: scipy vs list
    Ab = [[1.0, 0.5, 0.0], [0.0, 1.0, 0.25], [0.5, 0.0, 1.0], [1.0, 1.0, 1.0]]
    bb = [1.0, 1.25, 0.5, 2.0]
    xa, ra, _ = qising.binary_least_squares(ctx, sp.csr_matrix(np.array(Ab)), np.array(bb), 0.0, seed=1)
    xb, rb, _ = qising.binary_least_squares(ctx, Ab, bb, 0.0, seed=1)
    check(xa == xb and bits([ra]) == bits([rb]), "binary LS: scipy and list inputs identical (x %r)" % (xa,))
    sa, ea = s1.to_numpy()
    check(sa.shape == (16, n) and ea.shape == (16,), "SampleSetResult.to_numpy")


# ------------------------------------------------------------------ 2. stdlib-only import, lazy SDK hints
_PROBE = r"""
import sys
BEFORE = {m.split(".")[0] for m in sys.modules}  # interpreter start-up (site, sitecustomize, ...)
BLOCK = ("numpy", "scipy", "dimod", "dwave", "minorminer", "networkx", "hyq")
class Block:
    def find_spec(self, name, path=None, target=None):
        if name.split(".")[0] in BLOCK:
            raise ImportError("blocked: " + name)
        return None
sys.meta_path.insert(0, Block())
import qising, qising.core, qising.solvers, qising._abi
import qising.providers, qising.providers.mock_dwave, qising.providers.dwave_physical, qising.providers.leap_hybrid
from qising.providers import DWavePhysicalProvider, LeapHybridProvider, MockDWaveTransport
bad = sorted(m for m in sys.modules if m.split(".")[0] in BLOCK)
print("BLOCKED-LOADED", bad)
if hasattr(sys, "stdlib_module_names"):
    extra = sorted({m.split(".")[0] for m in sys.modules} - BEFORE - set(sys.stdlib_module_names) - {"qising"})
    print("NONSTDLIB", extra)
for kind in ("physical", "bqm", "cqm", "nl"):
    try:
        DWavePhysicalProvider() if kind == "physical" else LeapHybridProvider(kind)
        print("HINT", kind, "NO-ERROR")
    except ImportError as e:
        print("HINT", kind, "pip install qising[dwave]" in str(e))
t = MockDWaveTransport(m=2)
p = DWavePhysicalProvider(t)
b = qising.BQM(p.ctx, [0.5, -0.5, 0.25], {(0, 1): 1.0, (1, 2): -1.0, (0, 2): 1.0})
r = p.sample(b, num_reads=4, seed=1)
print("MOCK", r.min_energy == min(b.energy([1 if (x >> i) & 1 else -1 for i in range(3)]) for x in range(8)))
"""


def test_stdlib_only():
    env = dict(os.environ)
    # macOS dyld consumes DYLD_INSERT_LIBRARIES at launch, so an ASan parent
    # forwards its runtime explicitly to the probe child.
    if env.get("QISING_ASAN_PRELOAD") and sys.platform == "darwin":
        env["DYLD_INSERT_LIBRARIES"] = env["QISING_ASAN_PRELOAD"]
    out = subprocess.run([sys.executable, "-c", _PROBE], capture_output=True, text=True, env=env, timeout=300)
    txt = out.stdout + out.stderr
    check(out.returncode == 0, "stdlib-only probe ran (rc %d): %s" % (out.returncode, txt[-400:]))
    check("BLOCKED-LOADED []" in txt, "no numpy / scipy / dimod / dwave / hyq module loaded")
    if hasattr(sys, "stdlib_module_names"):
        check("NONSTDLIB []" in txt, "every loaded top-level module is stdlib or qising: %s" %
              [ln for ln in txt.splitlines() if ln.startswith("NONSTDLIB")])
    for kind in ("physical", "bqm", "cqm", "nl"):
        check(("HINT %s True" % kind) in txt, "lazy %s SDK import fails with the pip hint" % kind)
    check("MOCK True" in txt, "offline mock pipeline works with every non-stdlib package blocked")
    src = Path(qising.__file__).resolve().parent
    leaks = [str(f) for f in src.rglob("*.py") for ln in f.read_text().splitlines()
             if ln.strip().startswith(("import hyq", "from hyq"))]
    check(not leaks, "no `import hyq` anywhere in py/qising (%s)" % leaks)


# ------------------------------------------------------------------ 3. callback firewall, GIL release
def test_callback_and_gil():
    ctx = qising.Context()

    def boom(h, cpl, j, reads, seed, sched):
        raise RuntimeError("boom from the annealer")

    ad = qising.PhysicalQpuAdapter(boom, 4, [(0, 1), (1, 2), (2, 3), (3, 0)], j_range=(-2.0, 1.0))
    ctx.set_physical_qpu(ad)
    b = qising.BQM(ctx, [0.1, 0.2, -0.3], {(0, 1): 0.5, (1, 2): -0.5, (0, 2): 0.25})
    e = raises(qising.QisingCallbackError, qising.sample, ctx, b, backend="ext_physical_qpu", num_reads=2)
    check(e is not None and isinstance(e.__cause__, RuntimeError) and "boom" in str(e) and e.code == _abi.E_BACKEND,
          "Python exception in the callback re-raised as QisingCallbackError (never QISING_OK)")
    check(ad.calls == 1 and ad._last_exc is None, "exception consumed exactly once")

    def short(h, cpl, j, reads, seed, sched):
        return [[1] * (len(h) - 1) for _ in range(reads)]

    ad2 = qising.PhysicalQpuAdapter(short, 4, [(0, 1), (1, 2), (2, 3), (3, 0)], j_range=(-2.0, 1.0))
    ctx.set_physical_qpu(ad2)
    e = raises(qising.QisingCallbackError, qising.sample, ctx, b, backend="ext_physical_qpu", num_reads=2)
    check(e is not None and isinstance(e.__cause__, ValueError), "malformed reads rejected with context")

    def good(h, cpl, j, reads, seed, sched):
        return [[1 if (seed + r + q) % 2 else -1 for q in range(len(h))] for r in range(reads)]

    ctx.set_physical_qpu(qising.PhysicalQpuAdapter(good, 4, [(0, 1), (1, 2), (2, 3), (3, 0)], j_range=(-2.0, 1.0)))
    s = qising.sample(ctx, b, backend="ext_physical_qpu", num_reads=3, greedy_polish=0)
    check(s.num_reads == 3 and all(s.energies[k] == b.energy(s.samples[k]) for k in range(3)),
          "context recovers after a callback failure")
    ctx.set_physical_qpu(None)
    e = raises(qising.QisingError, qising.sample, ctx, b, backend="ext_physical_qpu")
    check(e is not None and e.code == _abi.E_UNSUPPORTED, "unregistered -> E_UNSUPPORTED")

    # GIL: a watchdog thread keeps ticking while one long C call runs on the main thread
    n = 3000
    J = {(i, (i + 1) % n): 1.0 for i in range(n)}
    J.update({(i, (i + 17) % n): -1.0 for i in range(n)})
    big = qising.BQM(ctx, None, J, num_variables=n)
    ticks, gaps, stop = [0], [0.0], [False]

    def watchdog():
        last = time.perf_counter()
        while not stop[0]:
            t = time.perf_counter()
            gaps[0] = max(gaps[0], t - last)
            last = t
            ticks[0] += 1
            time.sleep(0.0005)

    sweeps = 400
    while True:
        th = threading.Thread(target=watchdog)
        ticks[0], gaps[0], stop[0] = 0, 0.0, False
        th.start()
        time.sleep(0.02)
        gaps[0] = 0.0
        t0 = time.perf_counter()
        qising.sample(ctx, big, num_reads=4, num_sweeps=sweeps, num_threads=1, seed=1)
        dur = time.perf_counter() - t0
        stop[0] = True
        th.join()
        if dur >= 0.4 or sweeps >= 51200:
            break
        sweeps *= 2
    check(dur >= 0.4 and ticks[0] > 50 and gaps[0] < 0.25 * dur,
          "GIL released during C (%.2f s call: %d watchdog ticks, max gap %.1f ms)" % (dur, ticks[0], 1e3 * gaps[0]))
    print("  GIL: %.2f s CPU_SA call, watchdog %d ticks, max gap %.1f ms" % (dur, ticks[0], 1e3 * gaps[0]))


# ------------------------------------------------------------------ 4. offline D-Wave pipeline
def test_mock_pipeline():
    g = zephyr_graph(3, 4, 0.02, 0)
    deg = {}
    for u, v in g.edges:
        deg[u] = deg.get(u, 0) + 1
        deg[v] = deg.get(v, 0) + 1
    check(g.num_qubits == 336 and max(deg.values()) == 20, "Zephyr(3): 336 qubits, max degree 20")
    t = MockDWaveTransport(m=3, defect_fraction=0.02, j_range=(-2.0, 1.0))
    p = DWavePhysicalProvider(t)
    check(len(t.nodelist) < 336, "yield defects applied (%d working qubits)" % len(t.nodelist))
    k12, h, J = frustrated(p.ctx, 12, 9)
    chains = p.embedding(k12)
    check(valid_chains(chains, J, t.graph), "K12 chains valid on defective Zephyr(3) (max chain %d)" % max(map(len, chains)))
    r = lcg(2)
    perm = list(range(24))
    for k in range(23, 0, -1):
        m = r() % (k + 1)
        perm[k], perm[m] = perm[m], perm[k]
    J3 = {}
    for i in range(24):  # 3-regular: ring + perfect matching
        a, bq = perm[i], perm[(i + 1) % 24]
        J3[(min(a, bq), max(a, bq))] = 1.0
    for i in range(0, 24, 2):
        a, bq = perm[i], perm[(i + 12) % 24]
        J3[(min(a, bq), max(a, bq))] = -1.0
    r3 = qising.BQM(p.ctx, None, J3, num_variables=24)
    ch3 = p.embedding(r3)
    check(valid_chains(ch3, J3, t.graph), "3-regular N=24 chains valid")
    gnd = ground(k12, 12)
    res = p.sample(k12, num_reads=32, seed=4)
    check(all(res.energies[k] == k12.energy(res.samples[k]) for k in range(res.num_reads)), "energies exact (logical)")
    check(abs(res.min_energy - gnd) <= 1e-12, "mock pipeline reaches the exact ground %.3f (got %.3f)" % (gnd, res.min_energy))
    check("EMBEDDED" in res.flag_names and "AUTOSCALED" in res.flag_names, "flags %s" % res.flag_names)
    calls0 = p.embed_calls
    res2 = p.sample(qising.BQM(p.ctx, [0.0] * 12, {k: -v for k, v in J.items()}), num_reads=8, seed=5)
    check(p.embed_calls == calls0 and res2.num_reads == 8, "same topology, new values -> cache hit (embed_calls %d)"
          % p.embed_calls)
    print("  mock Zephyr(3) [-2,1]: K12 min E %.3f (exact %.3f), chain breaks %.4f, embed_calls %d, QPU calls %d"
          % (res.min_energy, gnd, res.chain_break_fraction, p.embed_calls, t.sample_calls))
    # forced chain breaks: infinite-temperature transport, energies still exact
    tr = MockDWaveTransport(m=3, defect_fraction=0.02, backend="random")
    pr = DWavePhysicalProvider(tr)
    kr, _, _ = frustrated(pr.ctx, 12, 9)
    rr = pr.sample(kr, num_reads=32, seed=4, greedy_polish=0)
    check(rr.chain_break_fraction > 0.2 and all(rr.energies[k] == kr.energy(rr.samples[k]) for k in range(32)),
          "forced breaks: chain_break_fraction %.3f, energies exact" % rr.chain_break_fraction)
    # Ax=b: 15 outer steps over the mock QPU, one embedding
    t2 = MockDWaveTransport(m=3, defect_fraction=0.02, num_sweeps=200)
    p2 = DWavePhysicalProvider(t2)
    L = [[2.0 if i == j else (-1.0 if abs(i - j) == 1 else 0.0) for j in range(4)] for i in range(4)]
    x, st = qising.solve_linear(p2.ctx, L, [0.3, -0.7, 1.1, 0.1], sample=dict(backend="ext_physical_qpu", num_reads=8),
                                matrix_type="spd", bits_per_var=3, max_outer_iters=15, rel_tol=0.0)
    check(st.outer_iters == 15 and p2.embed_calls == 1 and p2.cache_hits == 15 and t2.sample_calls == 15,
          "Ax=b over EXT: 15 steps, embed_calls %d (1), hits %d, QPU calls %d" % (p2.embed_calls, p2.cache_hits,
                                                                                 t2.sample_calls))
    check(st.flags & qising.FLAG_EMBEDDED, "linsolve flags carry EMBEDDED")
    # LNS: 20 rounds of k = 10, padded to K10, one embedding
    t3 = MockDWaveTransport(m=3, defect_fraction=0.02, num_sweeps=200)
    p3 = DWavePhysicalProvider(t3)
    n = 40
    J40 = {}
    for i in range(n):
        J40[(min(i, (i + 1) % n), max(i, (i + 1) % n))] = 1.0 if i % 3 else -1.0
        J40[(min(i, (i + 7) % n), max(i, (i + 7) % n))] = -1.0 if i % 2 else 1.0
    b40 = qising.BQM(p3.ctx, None, J40, num_variables=n)
    out = qising.lns(p3.ctx, b40, 10, 20, backend="ext_physical_qpu", num_reads=8, seed=3)
    check(p3.embed_calls == 1 and p3.cache_hits == 19 and t3.sample_calls == 20 and
          out.energies[0] == b40.energy(out.samples[0]),
          "LNS 20 x k=10 over EXT: embed_calls %d (1), hits %d, QPU calls %d" % (p3.embed_calls, p3.cache_hits,
                                                                                t3.sample_calls))
    print("  Ax=b over mock QPU: rel %.2e in %d steps; LNS N=40: E %.1f; one embedding each" %
          (st.rel_residual, st.outer_iters, out.energies[0]))
    # range enforcement is real: auto_scale = 0 with an out-of-range model is refused by C before the QPU
    big, _, _ = frustrated(p.ctx, 6, 3)
    e = raises(qising.QisingError, p.sample, qising.BQM(p.ctx, [0.0] * 6, {(0, 1): 3.0}), auto_scale=0)
    check(e is not None and e.code == _abi.E_ARG, "auto_scale = 0 with |J| > j_range -> E_ARG")
    # Leap passthrough with an injected sampler (no SDK needed)

    class FakeLeap:
        def sample(self, bqm, **kw):
            return MockSampleSetLike()

    class MockSampleSetLike:
        variables = [0, 1]

        class record:
            sample = [[1, -1], [-1, -1]]
            energy = [-1.5, 0.5]
        info = {"run_time": 1}

    hr = LeapHybridProvider("cqm", sampler=type("S", (), {"sample_cqm": lambda self, m, **k: MockSampleSetLike()})())
    lo = hr.solve(object())
    check(lo.lowest() == ({0: 1, 1: -1}, -1.5) and lo.info["run_time"] == 1, "Leap CQM passthrough normalized")


def test_audit1_r024d():
    """Carbon r024d AUDIT #1 regressions: RA-1 (CSR validation / pattern), RA-3 (strict types), RA-4 (shapes),
    RA-5d/e (provider IDs, callback lifetime)."""
    ctx = qising.Context()
    # RA-1a: malformed CSR buffers raise before any C call
    for bad in [(2, 2, [0, 1], [0, 1], [1.0, 1.0]), (2, 2, [0, 1, 2], [0], [1.0, 1.0]),
                (2, 2, [0, 1, 2], [0, 1], [1.0]), (2, 2, [1, 1, 2], [0, 1], [1.0, 1.0]),
                (2, 2, [0, 2, 1], [0, 1], [1.0, 1.0]), (2, 2, [0, 1, 2], [0, 2], [1.0, 1.0])]:
        check(raises(ValueError, qising.solve_linear, ctx, bad, [1.0, 1.0]) is not None,
              "RA-1a: malformed CSR %r rejected in Python" % (bad[2:4],))
        check(raises(ValueError, qising.binary_least_squares, ctx, bad, [1.0, 1.0]) is not None,
              "RA-1a: malformed CSR %r rejected by binary_least_squares" % (bad[2:4],))
    # RA-1b: same (m, n, nnz), different pattern
    with qising.LinearSolver(ctx, sample=dict(backend="ref_krylov_fp64")) as s:
        s.analyze([[2.0, 0.0], [0.0, 3.0]])
        check(raises(ValueError, s.solve, [[2.0, 1.0], [0.0, 0.0]], [3.0, 3.0]) is not None,
              "RA-1b: solve() rejects a changed sparsity pattern of equal nnz")
        x, r = s.solve([[4.0, 0.0], [0.0, 6.0]], [4.0, 6.0])
        check(r.status == 0 and abs(x[0] - 1.0) < 1e-12 and abs(x[1] - 1.0) < 1e-12, "RA-1b: same pattern, new values solve")
    # RA-1c: a 5 x 5 dense tuple of tuples is a dense matrix, not a CSR 5-tuple
    eye5 = tuple(tuple(2.0 if i == j else 0.0 for j in range(5)) for i in range(5))
    c5 = qising.as_csr(eye5)
    check(c5.n_rows == 5 and c5.n_cols == 5 and c5.nnz == 5, "RA-1c: 5x5 dense tuple of tuples parsed as dense")
    # RA-3a: energies never wrap or coerce
    b = qising.BQM(ctx, [0.5, -0.5], {(0, 1): 1.0})
    hb = qising.HUBO(ctx, {(0, 1): 1.0})
    for bad, exc in [([255, 1], ValueError), ([257, 1], ValueError), ([True, 1], TypeError), ([1.0, 1], TypeError),
                     (["1", 1], TypeError)]:
        check(raises(exc, b.energy, bad) is not None and raises(exc, hb.energy, bad) is not None,
              "RA-3a: energy(%r) -> %s" % (bad, exc.__name__))
    # RA-3c: adapter edges and callback spins are strict
    for e in [(True, 1), (0.0, 1), ("0", 1)]:
        check(raises(TypeError, qising.PhysicalQpuAdapter, lambda *a: [], 4, [e]) is not None,
              "RA-3c: adapter edge %r rejected" % (e,))

    def floaty(h, cpl, j, reads, seed, sched):
        return [[1.0 if q % 2 else -1.0 for q in range(len(h))] for _ in range(reads)]

    ctx.set_physical_qpu(qising.PhysicalQpuAdapter(floaty, 4, [(0, 1), (1, 2), (2, 3), (3, 0)], j_range=(-2.0, 1.0)))
    e = raises(qising.QisingCallbackError, qising.sample, ctx, b, backend="ext_physical_qpu", num_reads=1)
    check(e is not None and isinstance(e.__cause__, TypeError), "RA-3c: float spins from the annealer rejected")
    # RA-4: shapes kept, non-square rejected, single-pass iterables
    check(qising.BQM(ctx, J=[[0.0] * 5 for _ in range(5)]).num_variables == 5, "RA-4a: 5x5 zero matrix keeps 5 variables")
    check(raises(ValueError, qising.BQM, ctx, J=[[0.0, 1.0, 0.0], [1.0, 0.0, 0.0]]) is not None, "RA-4a: 2x3 J rejected")
    bg = qising.BQM(ctx, h=(0.5 for _ in range(2)), J=((i for i in [0]), (j for j in [1]), (-1.0 for _ in [0])))
    check(bg.num_variables == 2 and bg.energy([1, 1]) == 0.0, "RA-4c: single-pass generators for h and COO J")
    np = None
    try:
        import numpy as np
        import scipy.sparse as sp
    except ImportError:
        pass
    if np is not None:
        check(qising.BQM(ctx, J=sp.csr_matrix((5, 5))).num_variables == 5 and qising.BQM(ctx, J=np.zeros((5, 5))).num_variables == 5,
              "RA-4a: scipy.sparse / ndarray shape kept")
        # RA-3b: dtype and range guards before casting
        check(raises(ValueError, qising.solve_linear, ctx,
                     (2, 2, np.array([0, 1, 2], np.int64), np.array([0, 2 ** 32 + 1], np.int64), np.array([2.0, 3.0])),
                     [1.0, 1.0]) is not None, "RA-3b: int64 index >= 2^31 rejected (no wrap)")
        check(raises(TypeError, qising.BQM, ctx, None, (np.array([0.0]), np.array([1.0]), np.array([1.0]))) is not None,
              "RA-3b: float index array rejected")
        check(raises(TypeError, qising.BQM, ctx, np.array([True, False])) is not None, "RA-3b: bool h array rejected")
        check(raises(ValueError, b.energy, np.array([255, 1], np.int64)) is not None, "RA-3a: ndarray sample out of int8 range")
    # RA-5d: negative qubit IDs from a sampler

    class NegSampler:
        nodelist = [-1, 0, 1]
        edgelist = [(0, 1)]
        properties = {}

    check(raises(ValueError, DWavePhysicalProvider, NegSampler(), ctx=qising.Context()) is not None,
          "RA-5d: negative nodelist qubit rejected")
    # RA-5e: unregistering from inside the callback is refused; KeyboardInterrupt stays itself
    holder = {}

    def unreg(h, cpl, j, reads, seed, sched):
        holder["ctx"].set_physical_qpu(None)
        return [[1] * len(h) for _ in range(reads)]

    c2 = qising.Context()
    holder["ctx"] = c2
    b2 = qising.BQM(c2, [0.5, -0.5], {(0, 1): 1.0})
    c2.set_physical_qpu(qising.PhysicalQpuAdapter(unreg, 4, [(0, 1), (1, 2), (2, 3), (3, 0)], j_range=(-2.0, 1.0)))
    e = raises(qising.QisingCallbackError, qising.sample, c2, b2, backend="ext_physical_qpu", num_reads=1)
    check(e is not None and isinstance(e.__cause__, qising.QisingError), "RA-5e: set_physical_qpu inside the callback refused")

    def ctrl_c(h, cpl, j, reads, seed, sched):
        raise KeyboardInterrupt("simulated")

    c2.set_physical_qpu(qising.PhysicalQpuAdapter(ctrl_c, 4, [(0, 1), (1, 2), (2, 3), (3, 0)], j_range=(-2.0, 1.0)))
    try:
        qising.sample(c2, b2, backend="ext_physical_qpu", num_reads=1)
        got = None
    except KeyboardInterrupt:
        got = "kbd"
    except Exception as exc:
        got = type(exc).__name__
    check(got == "kbd", "RA-5e: KeyboardInterrupt in the callback propagates as KeyboardInterrupt (got %r)" % got)


def test_reaudit1_r024d():
    """Carbon r024d RE-AUDIT #1 regressions: RA1-1 (scipy / int64 index buffers range-checked before any cast,
    overflow-free indptr monotonicity), RA1-3 (strict schedule points)."""
    ctx = qising.Context()

    def sch_ad(points):
        return qising.PhysicalQpuAdapter(lambda *a: None, 4, [(0, 1), (1, 2), (2, 3), (3, 0)],
                                         schedule={"points": points})

    for bad, exc in [([(False, True)], TypeError), ([("0.0", "1.0")], TypeError), ([(0.0, None)], TypeError)]:
        check(raises(exc, sch_ad(bad)._schedule_struct, []) is not None, "RA1-3: schedule point %r rejected" % (bad,))
    s = sch_ad((p for p in [(0.0, 0.0), (20.0, 1.0)]))._schedule_struct([])
    check(s is not None, "RA1-3: generator schedule points materialized once")
    try:
        import numpy as np
    except ImportError:
        SKIP.append("RA1-1 numpy / scipy index gates (numpy not installed)")
        return
    ip = np.array([0, 5 * 10 ** 18, -5 * 10 ** 18, 0], np.int64)
    e = raises(ValueError, qising.solve_linear, ctx, (3, 1, ip, [], []), [0.0, 0.0, 0.0])
    check(e is not None, "RA1-1c: int64-overflowing non-monotone indptr -> ValueError in Python")

    class FakeCoo:  # a scipy-like container whose index arrays are int64 (any scipy version)
        shape = (2, 2)

        def __init__(self, col):
            self.row, self.col, self.data = np.array([0, 1], np.int64), col, np.array([1.0, 1.0])

        def tocoo(self):
            return self

    check(raises(ValueError, qising.BQM, ctx, [0.0, 0.0], FakeCoo(np.array([1, 2 ** 32], np.int64))) is not None,
          "RA1-1b2: sparse COO int64 col >= 2^31 rejected before the int32 cast")
    try:
        import scipy.sparse as sp
    except ImportError:
        SKIP.append("RA1-1a/b scipy.sparse gates (scipy not installed)")
        return
    check(raises(TypeError, qising.solve_linear, ctx, sp.csr_matrix(np.eye(2, dtype=bool)), [1.0, 1.0]) is not None,
          "RA1-1a: bool scipy.sparse matrix rejected")
    a = sp.csr_matrix(np.eye(2))
    a.indices = np.array([0, 2 ** 32 + 1], np.int64)
    check(raises(ValueError, qising.solve_linear, ctx, a, [1.0, 1.0]) is not None,
          "RA1-1b: scipy.sparse int64 indices >= 2^31 rejected before the int32 cast")
    x, r = qising.solve_linear(ctx, sp.csr_matrix(np.array([[2.0, 0.0], [0.0, 1.0]])), [2.0, 1.0])
    check(r.status == 0 and abs(x[0] - 1.0) < 1e-6 and abs(x[1] - 1.0) < 1e-6, "RA1-1: valid scipy CSR still solves")


def main():
    t0 = time.time()
    test_abi_handles_guards()
    test_fast_path_parity()
    test_stdlib_only()
    test_callback_and_gil()
    test_mock_pipeline()
    test_audit1_r024d()
    test_reaudit1_r024d()
    for s in SKIP:
        print("SKIP:", s)
    print("test_qising (%s, %s): %d passed, %d failed, %d skipped, %.1f s" % (
        sys.version.split()[0], Path(_abi.lib._name).name, PASS[0], FAIL[0], len(SKIP), time.time() - t0))
    return 1 if FAIL[0] else 0


if __name__ == "__main__":
    sys.exit(main())
