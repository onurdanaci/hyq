"""LeapHybridProvider: one-shot passthrough to the Leap hybrid solvers, returning a normalized HybridResult.

kind 'bqm' -> dwave.system.LeapHybridSampler.sample, 'cqm' -> LeapHybridCQMSampler.sample_cqm,
'nl' -> LeapHybridNLSampler.sample (dwave-optimization model). SDKs are imported lazily on construction unless
a sampler is injected; a qising.BQM is converted to a dimod.BinaryQuadraticModel on the way out.
"""

from .. import core

_HINT = "qising.providers.LeapHybridProvider(%r) needs %s: pip install qising[dwave] (or pass sampler=...)"
_KINDS = {"bqm": ("dwave.system", "LeapHybridSampler", "dwave-system"),
          "cqm": ("dwave.system", "LeapHybridCQMSampler", "dwave-system"),
          "nl": ("dwave.system", "LeapHybridNLSampler", "dwave-system and dwave-optimization")}


class HybridResult:
    """samples: list of {variable: value}; energies: list (None where the solver reports none); info: dict."""

    def __init__(self, samples, energies, info, raw=None):
        self.samples, self.energies, self.info, self.raw = samples, energies, info, raw

    def lowest(self):
        known = [k for k, e in enumerate(self.energies) if e is not None]
        if not known:
            return (self.samples[0] if self.samples else None), None
        k = min(known, key=lambda i: self.energies[i])
        return self.samples[k], self.energies[k]


def _normalize(res):
    if hasattr(res, "result") and callable(res.result) and not hasattr(res, "record"):
        res = res.result()  # NL solver future
    if hasattr(res, "resolve"):
        res.resolve()
    info = dict(getattr(res, "info", {}) or {})
    if hasattr(res, "record") and hasattr(res, "variables"):
        vs = list(res.variables)
        samples = [{v: int(x) for v, x in zip(vs, row)} for row in res.record.sample]
        energies = [float(e) for e in getattr(res.record, "energy", [None] * len(samples))]
        return HybridResult(samples, energies, info, res)
    return HybridResult([], [], info, res)


class LeapHybridProvider:
    def __init__(self, kind="bqm", sampler=None, **sampler_init):
        if kind not in _KINDS:
            raise ValueError("kind must be one of %s" % ", ".join(sorted(_KINDS)))
        self.kind = kind
        if sampler is None:
            mod, cls, pkg = _KINDS[kind]
            try:
                m = __import__(mod, fromlist=[cls])
                if kind == "nl":
                    __import__("dwave.optimization")
                sampler = getattr(m, cls)(**sampler_init)
            except (ImportError, AttributeError) as exc:
                raise ImportError(_HINT % (kind, pkg)) from exc
        self.sampler = sampler

    @staticmethod
    def _to_dimod(bqm):
        try:
            import dimod  # lazy
        except ImportError as exc:
            raise ImportError("qising: converting a qising.BQM for Leap needs dimod: pip install qising[dwave]") from exc
        h, J, off = bqm.export_ising()
        return dimod.BinaryQuadraticModel.from_ising(dict(enumerate(h)), J, off)

    def solve(self, model, **kw):
        if self.kind == "bqm":
            if isinstance(model, core.BQM):
                model = self._to_dimod(model)
            return _normalize(self.sampler.sample(model, **kw))
        if self.kind == "cqm":
            return _normalize(self.sampler.sample_cqm(model, **kw))
        return _normalize(self.sampler.sample(model, **kw))
