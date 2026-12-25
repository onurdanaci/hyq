"""hyq.providers: cloud QPU adapters (r023a). Importing this package needs only the standard library; provider SDKs
(qiskit-ibm-runtime, amazon-braket-sdk, iqm-client) load only when a real transport is constructed."""
from __future__ import annotations

from .base import (CloudJob, CloudQpuAdapter, CostEstimator, CostQuote, JobStatus, MockCloudTransport, RateCard,
                   SimulatedCrash, WarmStartPipeline, WarmStartResult, build_request, qwc_cliques)
from .manifest import JobManifest, ManifestEntry, compute_item_fingerprint, options_sha256
from .translate import (IROp, NativeOp, NativeProgram, TranslatedCircuit, check_readout_layout, emit_qasm3,
                        fold_two_qubit, logical_key, lower_native, lower_pauli_rot, lower_to_cx,
                        slice_physical_readout, translate_item)

_LAZY = {"IbmRuntimeAdapter": ".ibm_runtime", "BraketAdapter": ".braket", "IonQAdapter": ".ionq", "IqmAdapter": ".iqm"}
_NAMES = {"ibm": "IbmRuntimeAdapter", "braket": "BraketAdapter", "ionq": "IonQAdapter", "iqm": "IqmAdapter"}


def __getattr__(name: str):
    if name in _LAZY:
        import importlib
        return getattr(importlib.import_module(_LAZY[name], __name__), name)
    raise AttributeError("module %r has no attribute %r" % (__name__, name))


def get_provider(name: str, **kw) -> CloudQpuAdapter:
    """Adapter by provider name: "ibm", "braket", "ionq", "iqm", or "mock" (needs sim_backend=; extra MockCloudTransport
    keywords go in mock_options=)."""
    if name == "mock":
        sim = kw.pop("sim_backend")
        transport = MockCloudTransport(sim, **kw.pop("mock_options", {}))
        kw.setdefault("backend_name", "mock")
        return CloudQpuAdapter(transport, **kw)
    if name not in _NAMES:
        raise ValueError("unknown provider %r (have: mock, %s)" % (name, ", ".join(sorted(_NAMES))))
    return __getattr__(_NAMES[name])(**kw)


__all__ = ["CloudJob", "CloudQpuAdapter", "CostEstimator", "CostQuote", "IROp", "JobManifest", "JobStatus",
           "ManifestEntry", "MockCloudTransport", "NativeOp", "NativeProgram", "RateCard", "SimulatedCrash",
           "TranslatedCircuit", "WarmStartPipeline", "WarmStartResult", "build_request", "check_readout_layout",
           "compute_item_fingerprint", "emit_qasm3", "fold_two_qubit", "get_provider", "logical_key", "lower_native",
           "lower_pauli_rot", "lower_to_cx", "options_sha256", "qwc_cliques", "slice_physical_readout",
           "translate_item", "IbmRuntimeAdapter", "BraketAdapter", "IonQAdapter", "IqmAdapter"]
