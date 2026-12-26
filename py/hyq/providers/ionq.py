"""IonQ adapter (r023a): native gpi / gpi2 / ms circuits (ionq.circuit.v0, phases in turns) over the stdlib REST API.

Lowering: translate.lower_native(ir, "gpi_ms") (exact up to global phase on the measured distribution; virtual-Z
frames dropped before readout). Results: IonQ histograms are keyed by the integer measurement word with qubit 0 as
the LEAST significant bit; ionq_histogram_to_counts maps bit layout[l] -> logical bit l and rounds probabilities to
integer counts by the largest-remainder rule (exact when the histogram came from shots / shots).
The API key is read from the IONQ_API_KEY environment variable (or passed in) and is never logged or serialised.
"""
from __future__ import annotations

import json
import math
import os
import urllib.request
from typing import Dict, Optional, Sequence

from .. import _abi
from ..report import HyqError
from .base import CloudJob, CloudQpuAdapter, JobStatus
from .translate import NativeProgram, TranslatedCircuit, logical_key, lower_native

_TURN = 2.0 * math.pi


def _turns(rad: float) -> float:
    t = math.fmod(rad / _TURN, 1.0)
    return t + 1.0 if t < 0 else t


def ionq_program(ir: TranslatedCircuit, shots: int, target: str = "simulator", noise_model: Optional[str] = None) -> dict:
    nat: NativeProgram = lower_native(ir, "gpi_ms")
    circuit = []
    for o in nat.ops:
        if o.name in ("gpi", "gpi2"):
            circuit.append({"gate": o.name, "target": o.qubits[0], "phase": _turns(o.params[0])})
        elif o.name == "ms":
            circuit.append({"gate": "ms", "targets": list(o.qubits), "phases": [_turns(p) for p in o.params]})
        else:
            raise HyqError(_abi.HYQ_E_UNSUPPORTED, "IonQ native program got %s" % o.name)
    body = {"target": target, "shots": int(shots),
            "input": {"format": "ionq.circuit.v0", "gateset": "native", "qubits": ir.nphysical, "circuit": circuit}}
    if noise_model is not None:
        body["noise"] = {"model": noise_model}
    return body


def ionq_histogram_to_counts(histogram: Dict[str, float], layout: Sequence[int], shots: int) -> Dict[int, int]:
    """{"5": 0.25, ...} (LSB = physical qubit 0) -> {logical key: count} summing to shots (largest remainder)."""
    probs: Dict[int, float] = {}
    for k, p in histogram.items():
        pk = logical_key(int(k), layout)
        probs[pk] = probs.get(pk, 0.0) + float(p)
    tot = math.fsum(probs.values())
    if not tot > 0:
        raise HyqError(_abi.HYQ_E_BACKEND, "IonQ returned an empty histogram")
    raw = {k: shots * p / tot for k, p in probs.items()}
    counts = {k: int(math.floor(v)) for k, v in raw.items()}
    rest = shots - sum(counts.values())
    for k in sorted(raw, key=lambda k: (-(raw[k] - counts[k]), k))[:rest]:
        counts[k] += 1
    return {k: v for k, v in counts.items() if v}


class IonQRestTransport:
    supports_expectations = False
    _STATE = {"completed": "done", "failed": "failed", "canceled": "failed", "running": "running",
              "ready": "queued", "submitted": "queued"}

    def __init__(self, api_key: Optional[str] = None, base_url: str = "https://api.ionq.co/v0.3", timeout_s: float = 60.0):
        self._key = api_key or os.environ.get("IONQ_API_KEY")
        if not self._key:
            raise HyqError(_abi.HYQ_E_BACKEND, "IonQ needs an API key (IONQ_API_KEY)")
        self.base_url, self.timeout_s = base_url.rstrip("/"), float(timeout_s)
        self._layouts: Dict[str, tuple] = {}

    def __repr__(self) -> str:
        return "IonQRestTransport(%s)" % self.base_url  # never the key

    def _req(self, method: str, path: str, body: Optional[dict] = None) -> dict:
        data = json.dumps(body).encode("utf-8") if body is not None else None
        r = urllib.request.Request(self.base_url + path, data=data, method=method,
                                   headers={"Authorization": "apiKey " + self._key, "Content-Type": "application/json"})
        with urllib.request.urlopen(r, timeout=self.timeout_s) as resp:  # noqa: S310 - fixed https endpoint
            return json.loads(resp.read().decode("utf-8"))

    def submit(self, job: CloudJob) -> str:
        out = self._req("POST", "/jobs", job.program)
        jid = str(out["id"])
        self._layouts[jid] = (job.ir.layout, job.shots)
        return jid

    def bind_job(self, job_id: str, layout, shots: int) -> None:
        """Layout / shots of a job submitted earlier (e.g. by another process, resumed from a JobManifest)."""
        self._layouts[str(job_id)] = (tuple(layout), _abi.check_int("shots", shots, 1, (1 << 63) - 1))

    def poll(self, job_id: str) -> JobStatus:
        info = self._req("GET", "/jobs/%s" % job_id)
        state = self._STATE.get(str(info.get("status")), "queued")
        if state != "done":
            return JobStatus(state, error=str(info.get("failure", "")) if state == "failed" else "")
        if job_id not in self._layouts:
            raise HyqError(_abi.HYQ_E_BACKEND, "IonQ job %s was submitted by another process: pass its layout" % job_id)
        layout, shots = self._layouts[job_id]
        hist = self._req("GET", "/jobs/%s/results" % job_id)
        return JobStatus("done", counts=ionq_histogram_to_counts(hist, layout, shots),
                         billed_qpu_seconds=float(info.get("execution_time", 0.0)) / 1000.0)


class IonQAdapter(CloudQpuAdapter):
    provider_name = "ionq"

    def __init__(self, target: str = "simulator", *, transport=None, api_key: Optional[str] = None,
                 noise_model: Optional[str] = None, mitigation_owner: str = "hyq", **kw):
        self.target, self.noise_model = target, noise_model
        super().__init__(transport if transport is not None else IonQRestTransport(api_key), backend_name=target,
                         mitigation_owner=mitigation_owner, **kw)

    HONORED_MITIGATION_KEYS = frozenset({"error_mitigation", "debias"})

    def build_program(self, ir, shots, observables=()):
        body = ionq_program(ir, shots, self.target, self.noise_model)
        # IonQ debiasing is on by default on some targets: hyq-owned mitigation switches it off explicitly; the
        # provider owner forwards error_mitigation (dict) and / or debias (bool)
        em = {"debias": False}
        if self.mitigation_owner == "provider":
            po = self.provider_options
            if isinstance(po.get("error_mitigation"), dict):
                em = dict(po["error_mitigation"])
            elif po.get("error_mitigation") not in (None, False, 0):
                em = {"debias": True}
            if "debias" in po:
                if not isinstance(po["debias"], bool):
                    raise ValueError("provider_options['debias'] must be a bool")
                em["debias"] = po["debias"]
        body["error_mitigation"] = em
        return body
