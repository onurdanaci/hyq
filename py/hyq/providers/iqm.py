"""IQM adapter (r023a): native prx + cz circuits (prx angles in turns, IQM PRX(t, p) = RZ(p) RX(t) RZ(-p)).

Lowering: translate.lower_native(ir, "prx_cz"), virtual-Z phase frames folded into the PRX phases. One terminal
measure instruction (key "m") lists the physical wires in LOGICAL order, so shot bit l is logical qubit l.
The SDK (iqm-client) is imported lazily; tokens come from the client's own environment handling and are never
logged by hyq.
"""
from __future__ import annotations

import math
from typing import Dict, List, Optional, Sequence

from .. import _abi
from ..report import HyqError
from .base import CloudJob, CloudQpuAdapter, JobStatus
from .translate import TranslatedCircuit, lower_native

_TURN = 2.0 * math.pi


def qubit_name(p: int) -> str:
    return "QB%d" % (p + 1)


def iqm_program(ir: TranslatedCircuit, name: str = "hyq", qubit_names: Optional[Sequence[str]] = None) -> dict:
    names = list(qubit_names) if qubit_names is not None else [qubit_name(p) for p in range(ir.nphysical)]
    if len(names) < ir.nphysical:
        raise HyqError(_abi.HYQ_E_ARG, "IQM qubit_names covers %d of %d wires" % (len(names), ir.nphysical))
    instr: List[dict] = []
    for o in lower_native(ir, "prx_cz").ops:
        if o.name == "prx":
            instr.append({"name": "prx", "qubits": [names[o.qubits[0]]],
                          "args": {"angle_t": o.params[0] / _TURN, "phase_t": o.params[1] / _TURN}})
        elif o.name == "cz":
            instr.append({"name": "cz", "qubits": [names[q] for q in o.qubits], "args": {}})
        else:
            raise HyqError(_abi.HYQ_E_UNSUPPORTED, "IQM native program got %s" % o.name)
    instr.append({"name": "measure", "qubits": [names[p] for p in ir.layout], "args": {"key": "m"}})
    return {"name": name, "instructions": instr}


def iqm_shots_to_counts(shots: Sequence[Sequence[int]]) -> Dict[int, int]:
    """Per-shot bit lists (logical order, from the single "m" measurement) -> {logical key: count}."""
    counts: Dict[int, int] = {}
    for bits in shots:
        k = 0
        for l, b in enumerate(bits):
            if b not in (0, 1):
                raise HyqError(_abi.HYQ_E_BACKEND, "IQM measurement bit %r" % (b,))
            k |= int(b) << l
        counts[k] = counts.get(k, 0) + 1
    return counts


class IqmClientTransport:  # pragma: no cover - needs iqm-client and a live server
    supports_expectations = False

    def __init__(self, url: str, **client_kw):
        try:
            from iqm.iqm_client import Circuit, IQMClient  # noqa: F401
        except ImportError as exc:
            raise ImportError("IqmAdapter needs iqm-client: pip install 'hyq[iqm]' (or iqm-client)") from exc
        self._mod = __import__("iqm.iqm_client", fromlist=["IQMClient", "Circuit", "Instruction"])
        self._client = self._mod.IQMClient(url, **client_kw)

    def __repr__(self) -> str:
        return "IqmClientTransport()"

    def submit(self, job: CloudJob) -> str:
        m = self._mod
        prog = job.program
        circ = m.Circuit(name=prog["name"], instructions=[m.Instruction(**i) for i in prog["instructions"]])
        return str(self._client.submit_circuits([circ], shots=job.shots))

    def poll(self, job_id: str) -> JobStatus:
        import uuid
        res = self._client.get_run(uuid.UUID(job_id))
        status = str(getattr(res.status, "value", res.status)).lower()
        if status in ("ready", "completed"):
            shots = res.measurements[0]["m"]
            return JobStatus("done", counts=iqm_shots_to_counts(shots))
        if status in ("failed", "aborted", "deleted"):
            return JobStatus("failed", error=str(getattr(res, "message", status)))
        return JobStatus("queued")


class IqmAdapter(CloudQpuAdapter):
    provider_name = "iqm"

    def __init__(self, url: Optional[str] = None, *, transport=None, backend_name: str = "iqm",
                 qubit_names: Optional[Sequence[str]] = None, mitigation_owner: str = "hyq", client_kw=None, **kw):
        self.qubit_names = qubit_names
        if transport is None:
            if url is None:
                raise ValueError("IqmAdapter needs url= (or a transport)")
            transport = IqmClientTransport(url, **(client_kw or {}))
        super().__init__(transport, backend_name=backend_name, mitigation_owner=mitigation_owner, **kw)

    HONORED_MITIGATION_KEYS = frozenset()  # iqm_program carries no provider mitigation switch

    def build_program(self, ir, shots, observables=()):
        return iqm_program(ir, qubit_names=self.qubit_names)
