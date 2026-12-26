"""Amazon Braket adapter (r023a): OpenQASM 3 programs, native gates inside a `#pragma braket verbatim` box on
physical `$p` qubits for QPU presets, Braket gate names (cnot / si / v) for the SV1 simulator.

Presets: sv1 (simulator, no verbatim), ankaa (Rigetti: rx(pi/2 | pi), rz, cz), aria (IonQ: gpi, gpi2, ms),
garnet (IQM: prx, cz). Before a verbatim submission the transport compares the used gates with the device's
reported native gate set and refuses (E_UNSUPPORTED) on any mismatch. amazon-braket-sdk is imported lazily;
AWS credentials stay in the SDK's own credential chain and are never logged by hyq.
"""
from __future__ import annotations

from typing import Dict, List, Optional

from .. import _abi
from ..report import HyqError
from .base import CloudJob, CloudQpuAdapter, JobStatus
from .translate import TranslatedCircuit, emit_qasm3, fmt_angle, lower_native, lower_to_cx

PRESETS = {
    "sv1": {"arn": "arn:aws:braket:::device/quantum-simulator/amazon/sv1", "target": None},
    "ankaa": {"arn": "arn:aws:braket:us-west-1::device/qpu/rigetti/Ankaa-3", "target": "rx_rz_cz"},
    "aria": {"arn": "arn:aws:braket:us-east-1::device/qpu/ionq/Aria-1", "target": "gpi_ms"},
    "garnet": {"arn": "arn:aws:braket:eu-north-1::device/qpu/iqm/Garnet", "target": "prx_cz"},
}
_SV1_NAMES = {"cx": "cnot", "sdg": "si", "sx": "v"}
_SV1_NATIVE = ("h", "x", "y", "z", "s", "rx", "ry", "rz", "cz", "swap")


def braket_program(ir: TranslatedCircuit, preset: str, verbatim: bool = True) -> str:
    if preset not in PRESETS:
        raise ValueError("unknown Braket preset %r (have: %s)" % (preset, ", ".join(sorted(PRESETS))))
    if not isinstance(verbatim, bool):
        raise TypeError("verbatim must be a bool")
    target = PRESETS[preset]["target"]
    if target is None:
        return emit_qasm3(lower_to_cx(ir, keep=("cz", "swap")), stdgates=False, native_gates=_SV1_NATIVE,
                          gate_names=_SV1_NAMES, delay_mode="none")
    if not verbatim:
        raise HyqError(_abi.HYQ_E_UNSUPPORTED, "QPU presets are emitted verbatim only (no provider re-compilation)")
    nat = lower_native(ir, target)
    lines = ["OPENQASM 3.0;", "bit[%d] c;" % ir.nlogical, "#pragma braket verbatim", "box {"]
    for o in nat.ops:
        args = "(%s)" % ", ".join(fmt_angle(p) for p in o.params) if o.params else ""
        lines.append("    %s%s %s;" % (o.name, args, ", ".join("$%d" % q for q in o.qubits)))
    lines.append("}")
    lines += ["c[%d] = measure $%d;" % (l, p) for l, p in enumerate(ir.layout)]
    return "\n".join(lines) + "\n"


def used_gates(program: str) -> List[str]:
    out = set()
    inside = False
    for ln in program.splitlines():
        s = ln.strip()
        if s.startswith("box"):
            inside = True
            continue
        if s == "}":
            inside = False
        elif inside and s:
            out.add(s.split("(")[0].split()[0])
    return sorted(out)


def measurement_counts_to_logical(counts: Dict[str, int]) -> Dict[int, int]:
    """Braket measurement_counts keys list the measured classical bits in order c[0] c[1] ...: bit l = key[l]."""
    out: Dict[int, int] = {}
    for s, v in counts.items():
        k = sum(1 << l for l, ch in enumerate(s) if ch == "1")
        out[k] = out.get(k, 0) + int(v)
    return out


class BraketTransport:  # pragma: no cover - needs amazon-braket-sdk and AWS access
    supports_expectations = False

    def __init__(self, arn: str, verbatim_check: bool = True):
        try:
            from braket.aws import AwsDevice, AwsQuantumTask  # noqa: F401
            from braket.ir.openqasm import Program  # noqa: F401
        except ImportError as exc:
            raise ImportError("BraketAdapter needs amazon-braket-sdk: pip install 'hyq[braket]'") from exc
        from braket.aws import AwsDevice
        self._device = AwsDevice(arn)
        self._check = verbatim_check

    def __repr__(self) -> str:
        return "BraketTransport()"

    def submit(self, job: CloudJob) -> str:
        from braket.ir.openqasm import Program
        if self._check and "verbatim" in job.program:
            native = {g.lower() for g in self._device.properties.paradigm.nativeGateSet}
            missing = [g for g in used_gates(job.program) if g not in native]
            if missing:
                raise HyqError(_abi.HYQ_E_UNSUPPORTED, "device native gate set lacks %s" % missing)
        task = self._device.run(Program(source=job.program), shots=job.shots)
        return task.id

    def poll(self, job_id: str) -> JobStatus:
        from braket.aws import AwsQuantumTask
        task = AwsQuantumTask(job_id)
        st = task.state()
        if st == "COMPLETED":
            return JobStatus("done", counts=measurement_counts_to_logical(task.result().measurement_counts))
        if st in ("FAILED", "CANCELLED"):
            return JobStatus("failed", error=st)
        return JobStatus("running" if st == "RUNNING" else "queued")


class BraketAdapter(CloudQpuAdapter):
    provider_name = "braket"

    def __init__(self, preset: str = "sv1", *, transport=None, verbatim: bool = True, mitigation_owner: str = "hyq",
                 arn: Optional[str] = None, **kw):
        if preset not in PRESETS:
            raise ValueError("unknown Braket preset %r (have: %s)" % (preset, ", ".join(sorted(PRESETS))))
        if not isinstance(verbatim, bool):
            raise TypeError("verbatim must be a bool")
        self.preset, self.verbatim = preset, verbatim
        arn = arn or PRESETS[preset]["arn"]
        super().__init__(transport if transport is not None else BraketTransport(arn), backend_name=preset,
                         mitigation_owner=mitigation_owner, **kw)

    HONORED_MITIGATION_KEYS = frozenset()  # braket_program carries no provider mitigation switch

    def build_program(self, ir, shots, observables=()):
        return braket_program(ir, self.preset, self.verbatim)
