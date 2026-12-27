"""DWavePhysicalProvider: a raw physical sampler (dwave.system.DWaveSampler or any object with its surface)
behind QISING_BACKEND_EXT_PHYSICAL_QPU.

The working graph (nodelist / edgelist / h_range / j_range) is read once and registered with the context;
libqising embeds (cached per topology), sets chain strengths, autoscales into the asymmetric ranges and
unembeds. The inner loop calls sampler.sample_ising(h_phys, J_phys, ...) directly: no EmbeddingComposite.
"""

from .. import _abi, core

_HINT = "qising.providers.DWavePhysicalProvider needs dwave-system: pip install qising[dwave] " \
        "(or pass sampler=<an object with nodelist, edgelist, properties, sample_ising>)"


def _default_sampler(**kw):
    try:
        from dwave.system import DWaveSampler  # lazy: never at package import
    except ImportError as exc:
        raise ImportError(_HINT) from exc
    return DWaveSampler(**kw)


def _rows_by_qubit(result, n_phys):
    """Physical reads as rows over [0, n_phys): from result.variables + result.record.sample (dimod SampleSet
    or the mock); qubits the sampler did not return read +1 (they carry no bias and no coupler)."""
    variables = list(result.variables)
    pos = {q: k for k, q in enumerate(variables)}
    rows = []
    for rec in result.record.sample:
        rec = list(rec)
        row = [1] * n_phys
        for q, k in pos.items():  # spins are passed on unconverted: the adapter validates them strictly
            row[_abi.check_int("result qubit", q, 0, n_phys - 1)] = rec[k]
        rows.append(row)
    return rows


class DWavePhysicalProvider:
    def __init__(self, sampler=None, ctx=None, sampler_kwargs=None, **sampler_init):
        self.sampler = sampler if sampler is not None else _default_sampler(**sampler_init)
        self.sampler_kwargs = dict(sampler_kwargs or {})
        # qubit IDs are non-negative integers: no int() coercion, negatives rejected (Carbon r024d RA-5d)
        nodes = [_abi.check_int("nodelist qubit", q, 0, 2 ** 31 - 3) for q in self.sampler.nodelist]
        edges = [(_abi.check_int("edgelist qubit", u, 0, 2 ** 31 - 3), _abi.check_int("edgelist qubit", v, 0, 2 ** 31 - 3))
                 for u, v in self.sampler.edgelist]
        props = getattr(self.sampler, "properties", {}) or {}
        n = (max(nodes) + 1) if nodes else 0
        n = max(n, int(props.get("num_qubits", n)))
        active = [0] * n
        for q in nodes:
            active[q] = 1
        topo = (props.get("topology") or {}).get("type", "generic")
        if topo not in ("generic", "chimera", "pegasus", "zephyr"):
            topo = "generic"
        self.num_qubits = n
        self.ctx = ctx if ctx is not None else core.Context()
        self.adapter = core.PhysicalQpuAdapter(self._sample_physical, n, edges, active,
                                               h_range=tuple(props.get("h_range", (-4.0, 4.0))),
                                               j_range=tuple(props.get("j_range", (-1.0, 1.0))),
                                               topology_family=topo)
        self.ctx.set_physical_qpu(self.adapter)
        self._seeded = bool(getattr(self.sampler, "supports_seed", False))

    def _sample_physical(self, h, couplers, j, num_reads, seed, schedule):
        hd = {q: v for q, v in enumerate(h) if v != 0.0}
        jd = {(u, v): x for (u, v), x in zip(couplers, j)}
        kw = dict(self.sampler_kwargs)
        kw["num_reads"] = num_reads
        if self._seeded:
            kw["seed"] = seed
        if schedule and schedule.get("points") and "anneal_schedule" not in kw:
            kw["anneal_schedule"] = [list(p) for p in schedule["points"]]
        res = self.sampler.sample_ising(hd, jd, **kw)
        if hasattr(res, "resolve"):
            res.resolve()
        return _rows_by_qubit(res, self.num_qubits)

    def sample(self, model, **opts):
        """Embedded physical sampling of a qising BQM / HUBO (opts as qising.sample)."""
        opts["backend"] = "ext_physical_qpu"
        return core.sample(self.ctx, model, **opts)

    @property
    def embed_calls(self):
        return self.ctx.embedding_stats()[0]

    @property
    def cache_hits(self):
        return self.ctx.embedding_stats()[1]

    def embedding(self, bqm):
        return core.embedding(self.ctx, bqm)
