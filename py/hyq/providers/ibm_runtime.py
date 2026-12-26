"""IBM Quantum (qiskit-ibm-runtime) adapter (r023a): SamplerV2 for COUNTS (and QWC-estimated AVERAGES), EstimatorV2
for provider-owned expectation values.

The IR (already native when a hyq Compiler pinned the layout) is rebuilt as a QuantumCircuit gate by gate
(qiskit_ops is the pure, tested mapping), transpiled with optimization_level = 0 onto initial_layout =
physical_qubit_map (compiled wire p -> device qubit; from fetch_ibm_cal's fetch_meta.json when the calibration was
a selected subgraph). Under mitigation_owner="hyq" every runtime mitigation (twirling, DD, resilience) is off;
under "provider" the caller's ResilienceOptionsV2 / TwirlingOptions dicts pass through. qiskit and
qiskit-ibm-runtime are imported lazily; tokens come from IBM_QUANTUM_TOKEN / QISKIT_IBM_TOKEN or a saved account
and are never logged or serialised.
"""
from __future__ import annotations

import os
from typing import Dict, List, Optional, Sequence, Tuple

from .. import _abi
from ..report import HyqError
from .base import CloudJob, CloudQpuAdapter, JobStatus
from .translate import TranslatedCircuit

QISKIT_NAMES = {"h": "h", "x": "x", "y": "y", "z": "z", "s": "s", "sdg": "sdg", "sx": "sx", "rx": "rx", "ry": "ry",
                "rz": "rz", "u3": "u", "cx": "cx", "cz": "cz", "ecr": "ecr", "swap": "swap", "rzz": "rzz"}


def ibm_runtime_options(mitigation_owner: str, provider_options: Optional[dict] = None) -> Dict[str, dict]:
    """{"sampler": ..., "estimator": ..., "transpile": ...} option dicts for the V2 primitives."""
    if not isinstance(mitigation_owner, str) or mitigation_owner not in ("hyq", "provider"):
        raise ValueError("mitigation_owner must be 'hyq' or 'provider'")
    po = dict(provider_options or {})
    if mitigation_owner == "hyq":
        off = {"dynamical_decoupling": {"enable": False},
               "twirling": {"enable_gates": False, "enable_measure": False}}
        return {"sampler": dict(off), "estimator": dict(off, resilience_level=0),
                "transpile": {"optimization_level": 0}}
    sampler = {k: po[k] for k in ("dynamical_decoupling", "twirling") if k in po}
    estimator = {k: po[k] for k in ("dynamical_decoupling", "twirling", "resilience", "resilience_level") if k in po}
    level = po.get("optimization_level", 0)
    return {"sampler": sampler, "estimator": estimator, "transpile": {"optimization_level": level}}


def qiskit_ops(ir: TranslatedCircuit) -> List[Tuple[str, Tuple[int, ...], Tuple[float, ...]]]:
    """IR -> (qiskit gate name, qubits, params); prx is pre-lowered by translate (exact), u3 maps to qiskit `u`
    (U(t, p, l) = RZ(p) RY(t) RZ(l) up to global phase)."""
    out = []
    for o in ir.ops:
        name = QISKIT_NAMES.get(o.name)
        if name is None:
            raise HyqError(_abi.HYQ_E_UNSUPPORTED, "no qiskit mapping for %s" % o.name)
        out.append((name, o.qubits, o.angles))
    return out


def qiskit_counts_to_logical(counts: Dict[str, int]) -> Dict[int, int]:
    """Qiskit keys are big-endian over the classical register (leftmost = c[n-1]); c[l] = logical qubit l."""
    out: Dict[int, int] = {}
    for s, v in counts.items():
        k = int(s.replace(" ", ""), 2)
        out[k] = out.get(k, 0) + int(v)
    return out


class IbmRuntimeTransport:  # pragma: no cover - needs qiskit-ibm-runtime and an IBM Quantum account
    def __init__(self, backend, mitigation_owner: str, provider_options: Optional[dict] = None,
                 physical_qubit_map: Optional[Sequence[int]] = None, use_estimator: bool = False):
        try:
            import qiskit  # noqa: F401
            import qiskit_ibm_runtime  # noqa: F401
        except ImportError as exc:
            raise ImportError("IbmRuntimeAdapter needs qiskit + qiskit-ibm-runtime: pip install 'hyq[ibm]'") from exc
        self._service = None
        self._jobs: dict = {}  # job_id -> job handle from submit (local / fake PrimitiveJobs exist only here)
        if isinstance(backend, str):
            backend = self._get_service().backend(backend)
        self._backend = backend
        self._opts = ibm_runtime_options(mitigation_owner, provider_options)
        self._map = None if physical_qubit_map is None else list(physical_qubit_map)
        self.supports_expectations = bool(use_estimator)

    def __repr__(self) -> str:
        return "IbmRuntimeTransport()"

    def _get_service(self):
        """One cached QiskitRuntimeService, built with the env token when set (never logged or serialized)."""
        if self._service is None:
            from qiskit_ibm_runtime import QiskitRuntimeService
            token = os.environ.get("IBM_QUANTUM_TOKEN") or os.environ.get("QISKIT_IBM_TOKEN")
            self._service = QiskitRuntimeService(token=token) if token else QiskitRuntimeService()
        return self._service

    def _isa(self, ir: TranslatedCircuit, measure: bool):
        from qiskit import QuantumCircuit
        from qiskit.transpiler import generate_preset_pass_manager
        qc = QuantumCircuit(ir.nphysical, ir.nlogical if measure else 0)
        for name, qs, params in qiskit_ops(ir):
            getattr(qc, name)(*params, *qs)
        if measure:
            for l, p in enumerate(ir.layout):
                qc.measure(p, l)
        layout = self._map[:ir.nphysical] if self._map is not None else list(range(ir.nphysical))
        pm = generate_preset_pass_manager(optimization_level=self._opts["transpile"]["optimization_level"],
                                          backend=self._backend, initial_layout=layout)
        return pm.run(qc)

    def submit(self, job: CloudJob) -> str:
        from qiskit_ibm_runtime import EstimatorV2, SamplerV2
        if job.observables:
            from qiskit.quantum_info import SparsePauliOp
            isa = self._isa(job.ir, measure=False)
            n = job.ir.nphysical
            obs = []
            for ob in job.observables:
                labels = []
                for x, z, c in ob:
                    lab = "".join("Y" if (x >> q) & 1 and (z >> q) & 1 else "X" if (x >> q) & 1 else
                                  "Z" if (z >> q) & 1 else "I" for q in reversed(range(n)))
                    labels.append((lab, c))
                obs.append(SparsePauliOp.from_list(labels).apply_layout(isa.layout))
            est = EstimatorV2(mode=self._backend, options=self._opts["estimator"])
            est.options.default_shots = job.shots
            h = est.run([(isa, obs)])
        else:
            isa = self._isa(job.ir, measure=True)
            smp = SamplerV2(mode=self._backend, options=self._opts["sampler"])
            h = smp.run([isa], shots=job.shots)
        jid = h.job_id()
        self._jobs[jid] = h
        return jid

    def poll(self, job_id: str) -> JobStatus:
        job = self._jobs.get(job_id)
        if job is None:  # submitted by another process: look it up through the (token-carrying) cached service
            job = self._get_service().job(job_id)
            self._jobs[job_id] = job
        st = str(job.status()).upper()
        if "DONE" in st:
            res = job.result()[0]
            usage = getattr(job, "usage", lambda: 0.0)()
            if hasattr(res.data, "evs"):
                import numpy  # noqa: F401 - comes with qiskit
                ev, sd = list(map(float, res.data.evs)), list(map(float, res.data.stds))
                return JobStatus("done", mean=ev, var=[s * s for s in sd], billed_qpu_seconds=float(usage or 0.0))
            reg = next(iter(res.data.__dict__.values()))
            return JobStatus("done", counts=qiskit_counts_to_logical(reg.get_counts()),
                             billed_qpu_seconds=float(usage or 0.0))
        if "ERROR" in st or "CANCEL" in st:
            return JobStatus("failed", error=st)
        return JobStatus("running" if "RUNNING" in st else "queued")


class IbmRuntimeAdapter(CloudQpuAdapter):
    provider_name = "ibm"

    def __init__(self, backend=None, *, transport=None, backend_name: Optional[str] = None,
                 physical_qubit_map: Optional[Sequence[int]] = None, mitigation_owner: str = "hyq",
                 provider_options: Optional[dict] = None, use_expectations: Optional[bool] = None, **kw):
        name = backend_name or (backend if isinstance(backend, str) else getattr(backend, "name", None))
        if not name:
            raise ValueError("IbmRuntimeAdapter needs backend= (name or qiskit backend) or backend_name=")
        if transport is None:
            if backend is None:
                raise ValueError("IbmRuntimeAdapter needs backend= when no transport is given")
            transport = IbmRuntimeTransport(backend, mitigation_owner, provider_options, physical_qubit_map,
                                            use_estimator=bool(use_expectations))
        self.physical_qubit_map = None if physical_qubit_map is None else tuple(physical_qubit_map)
        # SamplerV2 takes DD / twirling only; resilience is an EstimatorV2 option
        self.honored_mitigation_keys = frozenset({"dynamical_decoupling", "twirling"} |
                                                 ({"resilience", "resilience_level"} if use_expectations else set()))
        super().__init__(transport, backend_name=name, mitigation_owner=mitigation_owner,
                         provider_options=provider_options, use_expectations=use_expectations, **kw)

    def build_program(self, ir, shots, observables=()):
        return qiskit_ops(ir)
