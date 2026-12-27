"""Offline D-Wave stand-ins: a deterministic Zephyr(m, t) graph and MockDWaveTransport, a sampler with the
DWaveSampler surface (nodelist, edgelist, properties, sample_ising) backed by libqising CPU_SA / CPU_SQA_PIMC.

The transport enforces what a physical QPU enforces: every bias inside h_range, every coupler inside the
(asymmetric, Zephyr-like [-2, 1]) j_range and on a working hardware edge, every qubit working. It counts
sample_calls; DWavePhysicalProvider reports embed_calls from the context's embedding cache.
"""

from .. import core

_MASK = (1 << 64) - 1


def _mix64(z):
    z = (z + 0x9E3779B97F4A7C15) & _MASK
    z = ((z ^ (z >> 30)) * 0xBF58476D1CE4E5B9) & _MASK
    z = ((z ^ (z >> 27)) * 0x94D049BB133111EB) & _MASK
    return z ^ (z >> 31)


class ZephyrGraph:
    """Zephyr(m, t) in the dwave-networkx coordinate convention (u, w, k, j, z) with linear index
    (((u M + w) t + k) 2 + j) m + z, M = 2m + 1; 4 t m M qubits, interior degree 4t + 4."""

    def __init__(self, m, t, edges, active):
        self.m, self.t = m, t
        self.num_qubits = 4 * t * m * (2 * m + 1)
        self.edges = edges          # all couplers of the perfect-yield graph
        self.active = active        # per-qubit working mask (yield defects)
        self.nodelist = [q for q in range(self.num_qubits) if active[q]]
        self.edgelist = [(u, v) for (u, v) in edges if active[u] and active[v]]


def zephyr_graph(m, t=4, defect_fraction=0.0, seed=0):
    """Deterministic Zephyr(m, t); a qubit is defective when mix64(seed ^ q) mod 1e6 < defect_fraction 1e6."""
    if isinstance(m, bool) or not isinstance(m, int) or m < 1:
        raise ValueError("m must be a positive integer")
    if isinstance(t, bool) or not isinstance(t, int) or t < 1:
        raise ValueError("t must be a positive integer")
    M = 2 * m + 1

    def q(u, w, k, j, z):
        return (((u * M + w) * t + k) * 2 + j) * m + z

    edges = []
    for u in range(2):
        for w in range(M):
            for k in range(t):
                for j in range(2):
                    for z in range(m - 1):
                        edges.append((q(u, w, k, j, z), q(u, w, k, j, z + 1)))        # external
                for a in range(2):
                    for z in range(a, m):
                        edges.append((q(u, w, k, 0, z), q(u, w, k, 1, z - a)))        # odd
    for w in range(m):
        for z in range(m):
            for i in range(2):
                for j in range(2):
                    for a in range(2):
                        for b in range(2):
                            for k in range(t):
                                for h in range(t):                                   # internal
                                    edges.append((q(0, 2 * w + 1 + a * (2 * i - 1), k, j, z),
                                                  q(1, 2 * z + 1 + b * (2 * j - 1), h, i, w)))
    edges = sorted({(min(e), max(e)) for e in edges})
    n = 4 * t * m * M
    cut = int(round(float(defect_fraction) * 1e6))
    active = [(_mix64(seed ^ i) % 1000000) >= cut for i in range(n)]
    return ZephyrGraph(m, t, edges, active)


class _Record:
    def __init__(self, sample, energy):
        self.sample, self.energy = sample, energy


class MockSampleSet:
    """Duck-typed dimod.SampleSet: .variables, .record.sample (rows in variables order), .record.energy."""

    def __init__(self, variables, rows, energies, info):
        self.variables = variables
        self.record = _Record(rows, energies)
        self.info = info


class MockDWaveTransport:
    supports_seed = True

    def __init__(self, m=3, t=4, defect_fraction=0.02, seed=0, h_range=(-4.0, 4.0), j_range=(-2.0, 1.0),
                 backend="cpu_sa", num_sweeps=400, beta_max=0.0):
        self.graph = zephyr_graph(m, t, defect_fraction, seed)
        self.nodelist = list(self.graph.nodelist)
        self.edgelist = list(self.graph.edgelist)
        self._edges = set(self.edgelist)
        self.properties = {"h_range": list(h_range), "j_range": list(j_range), "num_qubits": self.graph.num_qubits,
                           "topology": {"type": "zephyr", "shape": [m, t]}}
        self.backend, self.num_sweeps, self.beta_max = backend, num_sweeps, beta_max
        self.sample_calls = 0
        self.tol = 1e-12
        self._ctx = core.Context()

    def _check(self, h, J):
        hl, hh = self.properties["h_range"]
        jl, jh = self.properties["j_range"]
        active = set(self.nodelist)
        for q, v in h.items():
            if q not in active:
                raise ValueError("mock QPU: bias on non-working qubit %r" % (q,))
            if not (hl - self.tol <= v <= hh + self.tol):
                raise ValueError("mock QPU: h[%r] = %r outside h_range %r" % (q, v, [hl, hh]))
        for (u, v), x in J.items():
            if (min(u, v), max(u, v)) not in self._edges:
                raise ValueError("mock QPU: (%r, %r) is not a working coupler" % (u, v))
            if not (jl - self.tol <= x <= jh + self.tol):
                raise ValueError("mock QPU: J[%r] = %r outside j_range %r" % ((u, v), x, [jl, jh]))

    def sample_ising(self, h, J, num_reads=1, seed=0, **kw):
        """Physical sampling over nodelist; rows follow .variables (= nodelist)."""
        self._check(h, J)
        self.sample_calls += 1
        idx = {q: i for i, q in enumerate(self.nodelist)}
        hv = [0.0] * len(self.nodelist)
        for q, v in h.items():
            hv[idx[q]] = float(v)
        jd = {(idx[u], idx[v]): float(x) for (u, v), x in J.items()}
        bqm = core.BQM(self._ctx, hv, jd, num_variables=len(self.nodelist))
        try:
            if self.backend == "random":  # infinite temperature: every chain breaks at random
                opts = dict(backend="cpu_sa", num_sweeps=1, beta_min=1e-300, beta_max=1e-300, greedy_polish=0)
            else:
                opts = dict(backend=self.backend, num_sweeps=self.num_sweeps, greedy_polish=0)
                if self.beta_max > 0.0:
                    opts["beta_max"] = self.beta_max
            ss = core.sample(self._ctx, bqm, num_reads=int(num_reads), seed=int(seed or 0), **opts)
        finally:
            bqm.close()
        return MockSampleSet(list(self.nodelist), [list(r) for r in ss.samples], list(ss.energies),
                             {"problem_id": "mock-%d" % self.sample_calls})
