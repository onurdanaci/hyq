"""CloudQpuAdapter: a `PythonQpuBackend` that turns hyq requests into paid cloud jobs (r023a, wiki/10 Gaps B-E).

Per request the adapter (1) validates every item before any network call (EXACT_STATE -> E_UNSUPPORTED, shots == 0 ->
E_ARG, mitigation-owner conflicts -> E_ARG), (2) plans jobs: one COUNTS job per (item, QWC clique, twirl instance)
or one expectation job per (item, twirl instance) when the transport has an Estimator, (3) quotes the NEW spend
(jobs not already in the manifest) and enforces max_usd / max_credits / max_two_qubit_gates (E_BUDGET, nothing
submitted), (4) runs the manifest state machine per job (completed -> stored payload, 0 calls; submitted -> poll the
stored job_id, never resubmit; absent -> submit, commit "submitted", poll, commit "completed"), and (5) aggregates
counts / unbiased means + variances of the mean per item.

A transport is any object with submit(CloudJob) -> job_id, poll(job_id) -> JobStatus and a bool attribute
supports_expectations. Provider SDK adapters (ibm_runtime, braket, ionq, iqm) supply real transports; the
MockCloudTransport here emulates a remote queue on a local hyq simulator for tests.
"""
from __future__ import annotations

import bisect
import ctypes
import hashlib
import math
import random
import time
from dataclasses import dataclass, field
from typing import Callable, Dict, List, Optional, Sequence, Tuple

from .. import _abi
from ..backends import ItemResult, PythonQpuBackend, Request, TransientBackendError
from ..draw import NANGLES, NativeSnapshot
from ..report import Cost, HyqError, Report
from .manifest import JobManifest, compute_item_fingerprint, options_sha256
from .translate import (IROp, TranslatedCircuit, _op, emit_qasm3, fold_two_qubit, slice_physical_readout,
                        translate_item)

MITIGATION_OWNERS = ("hyq", "provider")
#: provider-side mitigation switches, refused under mitigation_owner="hyq"
PROVIDER_MITIGATION_KEYS = frozenset({
    "resilience_level", "resilience", "twirling", "dynamical_decoupling", "measure_mitigation", "zne_mitigation",
    "pec_mitigation", "zne", "pec", "trex", "enable_twirling", "dd", "error_mitigation", "debias"})
_OUT_FLAGS = _abi.HYQ_FLAG_NOISELESS | _abi.HYQ_FLAG_MITIGATED | _abi.HYQ_FLAG_SYNTHETIC_SHOTS | _abi.HYQ_FLAG_EXACT


# ================================================================== transport protocol
@dataclass(frozen=True)
class CloudJob:
    fingerprint: str
    provider: str
    backend: str
    ir: TranslatedCircuit
    shots: int
    program: object = None
    #: expectation jobs only: per observable, PHYSICAL (x, z, coeff) terms
    observables: Tuple[Tuple[Tuple[int, int, float], ...], ...] = ()
    options: dict = field(default_factory=dict)


@dataclass
class JobStatus:
    state: str  # "queued" | "running" | "done" | "failed"
    counts: Optional[Dict[int, int]] = None  # logical bitstring (bit l = logical qubit l) -> count
    mean: Optional[List[float]] = None
    var: Optional[List[float]] = None
    queue_seconds: float = 0.0
    billed_qpu_seconds: float = 0.0
    flags: int = 0
    error: str = ""


# ================================================================== cost model
def _nonneg(name: str, v) -> float:
    f = _abi.check_float(name, v)
    if not (math.isfinite(f) and f >= 0.0):
        raise ValueError("%s must be finite and >= 0, got %r" % (name, v))
    return f


@dataclass(frozen=True)
class RateCard:
    """Billing model: per_task_usd per job + per_shot_usd per shot + per_minute_usd per estimated QPU minute; gate /
    readout / reset durations (us) give the serial per-shot time estimate."""
    per_task_usd: float = 0.0
    per_shot_usd: float = 0.0
    per_minute_usd: float = 0.0
    gate_1q_us: float = 0.05
    gate_2q_us: float = 0.5
    readout_us: float = 1.0
    reset_us: float = 1.0
    credit_per_usd: float = 1.0

    def __post_init__(self):
        for k in ("per_task_usd", "per_shot_usd", "per_minute_usd", "gate_1q_us", "gate_2q_us", "readout_us",
                  "reset_us", "credit_per_usd"):
            _nonneg(k, getattr(self, k))

    @classmethod
    def preset(cls, name: str) -> "RateCard":
        """ILLUSTRATIVE public list-price snapshots (2025 pricing pages, USD): verify against the provider before any
        spend decision. Durations are order-of-magnitude device figures, not calibrated."""
        cards = {
            "ibm_payg": cls(per_minute_usd=96.0, gate_1q_us=0.06, gate_2q_us=0.08, readout_us=1.6, reset_us=1.0),
            "braket_sv1": cls(per_minute_usd=0.075, gate_1q_us=0.0, gate_2q_us=0.0, readout_us=0.0, reset_us=0.0),
            "braket_ankaa": cls(per_task_usd=0.30, per_shot_usd=0.0009, gate_1q_us=0.04, gate_2q_us=0.07, readout_us=1.0),
            "braket_aria": cls(per_task_usd=0.30, per_shot_usd=0.03, gate_1q_us=135.0, gate_2q_us=600.0, readout_us=300.0,
                               reset_us=50.0),
            "braket_garnet": cls(per_task_usd=0.30, per_shot_usd=0.00145, gate_1q_us=0.02, gate_2q_us=0.04,
                                 readout_us=1.5),
            "ionq_aria": cls(per_shot_usd=0.03, gate_1q_us=135.0, gate_2q_us=600.0, readout_us=300.0, reset_us=50.0),
            "iqm_garnet": cls(per_shot_usd=0.00145, gate_1q_us=0.02, gate_2q_us=0.04, readout_us=1.5),
            "free": cls(),
        }
        if name not in cards:
            raise ValueError("unknown rate card %r (have: %s)" % (name, ", ".join(sorted(cards))))
        return cards[name]


@dataclass(frozen=True)
class CostQuote:
    circuits: int = 0
    shots: int = 0
    two_qubit_gates: int = 0
    est_qpu_seconds: float = 0.0
    est_usd: float = 0.0
    est_credits: float = 0.0

    def as_cost(self) -> Cost:
        return Cost(self.circuits, self.shots, self.two_qubit_gates, self.est_qpu_seconds)

    def __add__(self, o: "CostQuote") -> "CostQuote":
        return CostQuote(self.circuits + o.circuits, self.shots + o.shots, self.two_qubit_gates + o.two_qubit_gates,
                         self.est_qpu_seconds + o.est_qpu_seconds, self.est_usd + o.est_usd, self.est_credits + o.est_credits)


class CostEstimator:
    """Quote = sum over planned jobs. two_qubit_gates counts 2Q gate executions per circuit (fold included, x shots
    NOT applied), matching hyq_cost.two_qubit_gates of a QPU that runs every job independently."""

    def __init__(self, rate_card: Optional[RateCard] = None):
        self.rate = rate_card if rate_card is not None else RateCard()
        if not isinstance(self.rate, RateCard):
            raise TypeError("rate_card must be a RateCard")

    def job_quote(self, ir: TranslatedCircuit, shots: int) -> CostQuote:
        r = self.rate
        n2 = ir.two_qubit_gates
        n1 = len(ir.ops) - n2
        per_shot_us = n1 * r.gate_1q_us + n2 * r.gate_2q_us + r.readout_us + r.reset_us
        sec = shots * per_shot_us * 1e-6
        usd = r.per_task_usd + r.per_shot_usd * shots + r.per_minute_usd * sec / 60.0
        return CostQuote(1, shots, n2, sec, usd, usd * r.credit_per_usd)

    def quote_jobs(self, jobs: Sequence["_JobSpec"]) -> CostQuote:
        total = CostQuote()
        for j in jobs:
            total = total + self.job_quote(j.ir, j.shots)
        return total

    def quote(self, req, compiler=None, twirl_samples: int = 1, *, layout=None, nphysical=None,
              provider: str = "quote", backend: str = "quote", mitigation_owner: str = "hyq") -> CostQuote:
        """Quote a Request (or POINTER(HyqRequest)) as the adapter would execute it (all jobs, no manifest)."""
        planner = _Planner(provider, backend, mitigation_owner, options_sha256({}), compiler, twirl_samples, layout,
                           nphysical, True, False)
        r = req if isinstance(req, Request) else Request(req)
        return self.quote_jobs([j for plan in planner.plan(r) for j in plan.jobs])


# ================================================================== planning
@dataclass(frozen=True)
class _JobSpec:
    item: int
    ir: TranslatedCircuit
    shots: int
    twirl_instance: int
    clique: Optional[int]  # index into the item's clique list (COUNTS-estimated AVERAGES)
    fingerprint: str
    expect: bool = False


@dataclass
class _ItemPlan:
    index: int
    kind: int
    shots: int
    jobs: List[_JobSpec]
    layout: Tuple[int, ...] = ()
    #: AVERAGES: per observable, list of (x, z, coeff); cliques: list of (basis letters per logical qubit, terms)
    observables: List[List[Tuple[int, int, float]]] = field(default_factory=list)
    cliques: List[Tuple[Tuple[str, ...], Tuple[Tuple[int, int], ...]]] = field(default_factory=list)


def _letter(x: int, z: int, q: int) -> str:
    xb, zb = (x >> q) & 1, (z >> q) & 1
    return "Y" if xb and zb else "X" if xb else "Z" if zb else "I"


def qwc_cliques(paulis: Sequence[Tuple[int, int]], nqubits: int) -> List[Tuple[Tuple[str, ...], Tuple[Tuple[int, int], ...]]]:
    """Greedy qubit-wise-commuting grouping (deterministic: heaviest first, then by masks). Returns, per clique, the
    measurement basis letter per qubit ("Z" where unconstrained) and its member Paulis."""
    uniq = sorted({(int(x), int(z)) for x, z in paulis if (x | z)},
                  key=lambda p: (-bin(p[0] | p[1]).count("1"), p[0] | p[1], p[0], p[1]))
    groups: List[Tuple[List[str], List[Tuple[int, int]]]] = []
    for x, z in uniq:
        lets = [_letter(x, z, q) for q in range(nqubits)]
        for basis, members in groups:
            if all(l == "I" or b == "I" or l == b for l, b in zip(lets, basis)):
                for q, l in enumerate(lets):
                    if l != "I":
                        basis[q] = l
                members.append((x, z))
                break
        else:
            groups.append((lets, [(x, z)]))
    return [(tuple("Z" if b == "I" else b for b in basis), tuple(m)) for basis, m in groups]


def _basis_ops(basis: Sequence[str]) -> List[Tuple[int, int]]:
    """(gate, logical qubit) tail rotating X / Y eigenbases onto Z: X -> H; Y -> SDG then H."""
    out = []
    for q, b in enumerate(basis):
        if b == "X":
            out.append((_abi.HYQ_H, q))
        elif b == "Y":
            out += [(_abi.HYQ_SDG, q), (_abi.HYQ_H, q)]
    return out


def _item_terms(it) -> List[List[Tuple[int, int, float]]]:
    out = []
    for i in range(int(it.nobs)):
        ob = it.obs[i]
        out.append([(int(ob.terms[k].x), int(ob.terms[k].z), float(ob.terms[k].coeff)) for k in range(int(ob.nterms))])
    return out


def _tail_with_basis(nq: int, tail_ptr, basis_ops):
    """Parameter-free hyq Circuit = item tail ops + basis-change ops (compiled together by a hyq Compiler)."""
    from ..algorithms import Circuit
    c = Circuit(nq, 0)
    if tail_ptr:
        t = tail_ptr.contents
        for i in range(int(t.nops)):
            op = t.ops[i]
            g = int(op.gate)
            na = NANGLES[g] if 0 <= g < len(NANGLES) else 0
            c.add(g, int(op.q[0]), int(op.q[1]), [float(op.a[k].shift) for k in range(na)], int(op.x), int(op.z))
    for g, q in basis_ops:
        c.add(g, q)
    return c


class _Planner:
    def __init__(self, provider, backend, owner, digest, compiler, twirl_samples, layout, nphysical, keep_rzz,
                 use_expectations):
        self.provider, self.backend, self.owner, self.digest = provider, backend, owner, digest
        self.compiler = compiler
        self.twirl_samples = _abi.check_int("twirl_samples", twirl_samples, 1, 1 << 20)
        if self.twirl_samples > 1 and compiler is None:
            raise HyqError(_abi.HYQ_E_ARG, "twirl_samples > 1 needs a hyq Compiler (Pauli twirling happens in Pass 3)")
        self.layout = None if layout is None else tuple(layout)
        self.nphysical = nphysical
        self.keep_rzz = keep_rzz
        self.use_expectations = use_expectations

    def validate(self, req: Request) -> None:
        for i in range(req.nitems):
            it = req.item(i)
            kind = int(it.kind)
            if kind == _abi.HYQ_EXACT_STATE:
                raise HyqError(_abi.HYQ_E_UNSUPPORTED, "item %d: a cloud QPU cannot return EXACT_STATE" % i)
            if kind not in (_abi.HYQ_AVERAGES, _abi.HYQ_COUNTS):
                raise HyqError(_abi.HYQ_E_UNSUPPORTED, "item %d: kind %d is not supported by cloud adapters" % (i, kind))
            if int(it.shots) == 0:
                raise HyqError(_abi.HYQ_E_ARG, "item %d: Cloud QPU requires shots > 0 (shots = 0 means exact moments)" % i)
            if not it.circuit:
                raise HyqError(_abi.HYQ_E_ARG, "item %d: NULL circuit" % i)
            fold = int(it.fold)
            if fold < 1 or fold % 2 == 0:
                raise HyqError(_abi.HYQ_E_ARG, "item %d: fold must be odd >= 1, got %d" % (i, fold))
            if self.owner == "provider" and fold > 1:
                raise HyqError(_abi.HYQ_E_ARG, "item %d: fold = %d under mitigation_owner='provider' (hyq ZNE would "
                                               "stack on provider mitigation)" % (i, fold))
            if kind == _abi.HYQ_AVERAGES:
                nq = int(it.circuit.contents.nqubits)
                if int(it.nobs) == 0 or not it.obs:
                    raise HyqError(_abi.HYQ_E_ARG, "item %d: AVERAGES needs nobs > 0" % i)
                for terms in _item_terms(it):
                    for x, z, c in terms:
                        if nq >= 64 or (x | z) >> nq:  # Trap #19
                            raise HyqError(_abi.HYQ_E_ARG, "item %d: Pauli 0x%x/0x%x outside %d qubits" % (i, x, z, nq))
                        if not math.isfinite(c):
                            raise HyqError(_abi.HYQ_E_ARG, "item %d: non-finite observable coefficient" % i)

    def _theta(self, it) -> Optional[List[float]]:
        n = int(it.circuit.contents.nparams)
        if n == 0:
            return None
        if not it.theta:
            raise HyqError(_abi.HYQ_E_ARG, "NULL theta for nparams = %d" % n)
        return [float(it.theta[k]) for k in range(n)]

    def _ir(self, it, theta, extra_basis, twirl: int) -> Tuple[TranslatedCircuit, object, object]:
        """IR + (fingerprint body, fingerprint tail) for one job."""
        nq = int(it.circuit.contents.nqubits)
        fold = int(it.fold)
        tail = it.tail if it.tail else None
        if self.compiler is not None:
            tail_c = _tail_with_basis(nq, tail, extra_basis) if extra_basis else tail
            snap = self.compiler.compile_snapshot(it.circuit, tail=tail_c, fold=fold, twirl_instance=twirl, theta=theta)
            if self.owner == "provider" and (snap.folded_count or snap.twirled_count or snap.dd_count):
                raise HyqError(_abi.HYQ_E_ARG, "compiled snapshot has folded=%d twirled=%d dd=%d gates under "
                                               "mitigation_owner='provider'" % (snap.folded_count, snap.twirled_count,
                                                                                snap.dd_count))
            return translate_item(snap, theta, keep_rzz=self.keep_rzz), snap, None
        ir = translate_item(it.circuit, theta, tail, layout=self.layout, nphysical=self.nphysical,
                            keep_rzz=self.keep_rzz)
        if extra_basis:
            ops = list(ir.ops) + [_op(g, (ir.layout[q],)) for g, q in extra_basis]
            ir = TranslatedCircuit(ir.nphysical, ir.nlogical, tuple(ops), ir.layout, ir.two_qubit_gates, ir.fold,
                                   ir.twirl_instance)
        return fold_two_qubit(ir, fold), it.circuit, tail

    def plan(self, req: Request) -> List[_ItemPlan]:
        self.validate(req)
        plans: List[_ItemPlan] = []
        seen: Dict[str, int] = {}
        S = self.twirl_samples
        for i in range(req.nitems):
            it = req.item(i)
            kind, shots = int(it.kind), int(it.shots)
            theta = self._theta(it)
            nq = int(it.circuit.contents.nqubits)
            plan = _ItemPlan(i, kind, shots, [])
            q, r = divmod(shots, S)
            realizations = [(0 if S == 1 else t + 1, q + (1 if t < r else 0)) for t in range(S)]
            realizations = [(t, s) for t, s in realizations if s > 0]
            if kind == _abi.HYQ_AVERAGES:
                plan.observables = _item_terms(it)
                if self.use_expectations:
                    groups = [(None, None, plan.observables)]
                else:
                    plan.cliques = qwc_cliques([(x, z) for ob in plan.observables for x, z, _ in ob], nq)
                    groups = [(k, _basis_ops(b), [[(x, z, 1.0) for x, z in members]])
                              for k, (b, members) in enumerate(plan.cliques)]
            else:
                groups = [(None, None, ())]
            layout0 = None
            for clique, basis, fp_obs in groups:
                for twirl, s in realizations:
                    ir, fbody, ftail = self._ir(it, theta, basis, twirl)
                    if layout0 is None:
                        layout0 = ir.layout
                    elif ir.layout != layout0:  # Trap #50: readout calibration must stay on the same wires
                        raise HyqError(_abi.HYQ_E_BACKEND, "item %d: layout drift %r -> %r across twirl instances / "
                                                           "measurement bases" % (i, layout0, ir.layout))
                    base = dict(provider_name=self.provider, backend_name=self.backend, mitigation_owner=self.owner,
                                options_digest=self.digest, body=fbody, theta=theta, kind=kind, fold=int(it.fold),
                                twirl_instance=twirl, shots=s, tail=ftail, observables=fp_obs)
                    fp0 = compute_item_fingerprint(**base)
                    occ = seen.get(fp0, 0)
                    seen[fp0] = occ + 1
                    fp = fp0 if occ == 0 else compute_item_fingerprint(occurrence=occ, **base)
                    plan.jobs.append(_JobSpec(i, ir, s, twirl, clique, fp, expect=bool(self.use_expectations and
                                                                                        kind == _abi.HYQ_AVERAGES)))
            plan.layout = layout0 or ()
            plans.append(plan)
        return plans


# ================================================================== estimators
def _parity(key: int, x: int, z: int) -> int:
    return -1 if bin(key & (x | z)).count("1") & 1 else 1


def _clique_moments(counts: Dict[int, int], terms: Sequence[Tuple[int, int, float]]) -> Tuple[float, float, int]:
    """Per-shot value v = sum_j c_j * (+-1)_j over one clique's shots: (mean, unbiased variance of the mean, N)."""
    n = sum(counts.values())
    if n <= 0:
        raise HyqError(_abi.HYQ_E_BACKEND, "provider returned no shots")
    s1 = s2 = 0.0
    for key, c in counts.items():
        v = math.fsum(coef * _parity(key, x, z) for x, z, coef in terms)
        s1 += c * v
        s2 += c * v * v
    mean = s1 / n
    if n == 1:
        return mean, 0.0, n
    var = max(0.0, (s2 - n * mean * mean) / (n - 1))
    return mean, var / n, n


def _check_counts(counts, nlogical: int, shots: int) -> Dict[int, int]:
    if not isinstance(counts, dict):
        raise HyqError(_abi.HYQ_E_BACKEND, "provider counts must be a dict")
    out: Dict[int, int] = {}
    for k, v in counts.items():
        if isinstance(k, bool) or not isinstance(k, int) or not 0 <= k < (1 << nlogical):  # Trap #31
            raise HyqError(_abi.HYQ_E_BACKEND, "provider bitstring %r outside %d logical bits" % (k, nlogical))
        if isinstance(v, bool) or not isinstance(v, int) or v < 0:
            raise HyqError(_abi.HYQ_E_BACKEND, "provider count %r is not a non-negative int" % (v,))
        if v:
            out[k] = out.get(k, 0) + v
    if sum(out.values()) != shots:
        raise HyqError(_abi.HYQ_E_BACKEND, "provider returned %d shots, %d requested" % (sum(out.values()), shots))
    return out


# ================================================================== adapter
class CloudQpuAdapter(PythonQpuBackend):
    """Cloud QPU backend. Subclasses set `provider_name` and may override `build_program(ir, shots, observables)`.

    mitigation_owner="hyq": provider optimisation_level forced to 0 (Trap #12) and every provider mitigation switch
    (PROVIDER_MITIGATION_KEYS) refused with E_ARG; hyq ZNE / ReadoutFix / twirling / DD wrap or feed this adapter.
    mitigation_owner="provider": fold > 1 items and compiled snapshots with folded / twirled / DD gates are refused
    (E_ARG); twirl_samples must be 1; results carry HYQ_FLAG_MITIGATED when provider resilience is active. A
    ReadoutFix wrapped around a provider-owned adapter cannot be detected here (documented limitation).
    """

    provider_name = "cloud"

    #: provider mitigation switches this adapter forwards (generic transports: the caller's transport owns them)
    HONORED_MITIGATION_KEYS = PROVIDER_MITIGATION_KEYS

    def __init__(self, transport, *, backend_name: str, mitigation_owner: str, manifest: Optional[JobManifest] = None,
                 compiler=None, layout: Optional[Sequence[int]] = None, nphysical: Optional[int] = None,
                 twirl_samples: int = 1, rate_card: Optional[RateCard] = None, max_usd: Optional[float] = None,
                 max_credits: Optional[float] = None, max_two_qubit_gates: Optional[int] = None,
                 provider_options: Optional[dict] = None, use_expectations: Optional[bool] = None,
                 keep_rzz: bool = True, retry_failed: bool = False, poll_interval_s: float = 5.0,
                 max_polls: int = 100000, max_retries: int = 3, base_backoff_s: float = 1.0,
                 max_backoff_s: float = 60.0, sleep_fn: Callable[[float], None] = time.sleep, seed: int = 0,
                 name: Optional[str] = None):
        if not isinstance(mitigation_owner, str) or mitigation_owner not in MITIGATION_OWNERS:
            raise ValueError("mitigation_owner must be the str 'hyq' or 'provider', got %r" % (mitigation_owner,))
        if not isinstance(backend_name, str) or not backend_name:
            raise ValueError("backend_name must be a non-empty str")
        for k, v in (("keep_rzz", keep_rzz), ("retry_failed", retry_failed)):
            if not isinstance(v, bool):  # Trap #47
                raise TypeError("%s must be a bool" % k)
        if use_expectations is not None and not isinstance(use_expectations, bool):
            raise TypeError("use_expectations must be a bool or None")
        if manifest is not None and not isinstance(manifest, JobManifest):
            raise TypeError("manifest must be a JobManifest")
        opts = dict(provider_options or {})
        if mitigation_owner == "hyq":
            bad = sorted(k for k in opts if k in PROVIDER_MITIGATION_KEYS and opts[k] not in (None, False, 0))
            if bad:
                raise HyqError(_abi.HYQ_E_ARG, "mitigation_owner='hyq' refuses provider mitigation options %s" % bad)
            if opts.get("optimization_level", 0) not in (0, None) or isinstance(opts.get("optimization_level"), bool):
                raise HyqError(_abi.HYQ_E_ARG, "mitigation_owner='hyq' forces optimization_level = 0 (Trap #12: higher "
                                               "levels cancel folded gates), got %r" % (opts["optimization_level"],))
            opts["optimization_level"] = 0
        elif _abi.check_int("twirl_samples", twirl_samples, 1, 1 << 20) != 1:
            raise HyqError(_abi.HYQ_E_ARG, "twirl_samples > 1 under mitigation_owner='provider' (provider twirling owns it)")
        if mitigation_owner == "provider":
            # HYQ_FLAG_MITIGATED is stamped only for switches this adapter actually forwards to the provider:
            # an active switch it would silently drop is refused instead of reported as applied
            honored = frozenset(getattr(self, "honored_mitigation_keys", self.HONORED_MITIGATION_KEYS))
            ignored = sorted(k for k in opts if k in PROVIDER_MITIGATION_KEYS and opts[k] not in (None, False, 0)
                             and k not in honored)
            if ignored:
                raise HyqError(_abi.HYQ_E_UNSUPPORTED, "%s does not forward provider mitigation options %s (honored: %s)"
                               % (type(self).__name__, ignored, sorted(honored) or "none"))
        self.transport = transport
        self.backend_name, self.mitigation_owner = backend_name, mitigation_owner
        self.provider_options = opts
        self.manifest, self.compiler, self.retry_failed = manifest, compiler, retry_failed
        self._forbid_hyq_mitigation = mitigation_owner == "provider"
        self.provider_mitigation_active = mitigation_owner == "provider" and any(
            opts.get(k) not in (None, False, 0) for k in PROVIDER_MITIGATION_KEYS)
        supports = bool(getattr(transport, "supports_expectations", False))
        if use_expectations and not supports:
            raise HyqError(_abi.HYQ_E_UNSUPPORTED, "transport has no expectation-value (Estimator) primitive")
        self.use_expectations = supports if use_expectations is None else use_expectations
        self.estimator = CostEstimator(rate_card)
        self.max_usd = None if max_usd is None else _nonneg("max_usd", max_usd)
        self.max_credits = None if max_credits is None else _nonneg("max_credits", max_credits)
        self.max_two_qubit_gates = None if max_two_qubit_gates is None else \
            _abi.check_int("max_two_qubit_gates", max_two_qubit_gates, 0, (1 << 64) - 1)
        self.poll_interval_s = _nonneg("poll_interval_s", poll_interval_s)
        self.max_polls = _abi.check_int("max_polls", max_polls, 1, 1 << 40)
        self.max_cloud_retries = _abi.check_int("max_retries", max_retries, 0, 1000)
        self.base_backoff_s = _nonneg("base_backoff_s", base_backoff_s)
        self.max_backoff_s = _nonneg("max_backoff_s", max_backoff_s)
        self.sleep_fn = sleep_fn
        self._rng = random.Random(_abi.check_int("seed", seed, 0, (1 << 64) - 1))
        layout = None if layout is None else tuple(layout)  # a generator is read once (digest + planner)
        digest = options_sha256({"provider_options": opts, "layout": None if layout is None else list(layout),
                                 "nphysical": nphysical, "compiled": compiler is not None, "keep_rzz": keep_rzz,
                                 "expectations": bool(self.use_expectations)})
        self.options_digest = digest
        self._planner = _Planner(self.provider_name, backend_name, mitigation_owner, digest, compiler, twirl_samples,
                                 layout, nphysical, keep_rzz, bool(self.use_expectations))
        self.last_layouts: List[Tuple[int, ...]] = []
        self.last_spend = CostQuote()
        self.total_spend = CostQuote()
        self.network_calls = 0
        super().__init__(self._execute, quote=self._quote_request, max_retries=0,
                         name=name or "%s:%s" % (self.provider_name, backend_name))

    # ---- program rendering (override per provider)
    def build_program(self, ir: TranslatedCircuit, shots: int, observables=()) -> object:
        return emit_qasm3(ir, include_measurements=not observables)

    @property
    def layout(self) -> Tuple[int, ...]:
        return self._planner.layout if self._planner.layout is not None else ()

    def layout_for(self, circ, tail=None) -> Tuple[int, ...]:
        """Physical wires measured for the logical qubits of `circ` (pinned compiler layout or the fixed layout)."""
        if self.compiler is not None:
            return tuple(self.compiler.layout(circ, tail=tail))
        from ..backends import _circuit_ptr
        nq = int(_circuit_ptr(circ, []).contents.nqubits)
        return self._planner.layout if self._planner.layout is not None else tuple(range(nq))

    # ---- quote / budget
    def _quote_request(self, req: Request) -> Cost:
        plans = self._planner.plan(req)
        return self.estimator.quote_jobs([j for p in plans for j in p.jobs]).as_cost()

    def _new_spend(self, plans: Sequence[_ItemPlan]) -> CostQuote:
        jobs = []
        for p in plans:
            for j in p.jobs:
                rec = self.manifest.get(j.fingerprint) if self.manifest is not None else None
                if rec is None or (rec["status"] == "failed" and self.retry_failed):
                    jobs.append(j)
        return self.estimator.quote_jobs(jobs)

    def _check_budget(self, q: CostQuote) -> None:
        if self.max_usd is not None and q.est_usd > self.max_usd:
            raise HyqError(_abi.HYQ_E_BUDGET, "quote $%.4f exceeds max_usd $%.4f (nothing submitted)" % (q.est_usd, self.max_usd))
        if self.max_credits is not None and q.est_credits > self.max_credits:
            raise HyqError(_abi.HYQ_E_BUDGET, "quote %.4f credits exceeds max_credits %.4f (nothing submitted)"
                           % (q.est_credits, self.max_credits))
        if self.max_two_qubit_gates is not None and q.two_qubit_gates > self.max_two_qubit_gates:
            raise HyqError(_abi.HYQ_E_BUDGET, "quote %d two-qubit gates exceeds max_two_qubit_gates %d (nothing submitted)"
                           % (q.two_qubit_gates, self.max_two_qubit_gates))

    # ---- network with backoff
    def _call(self, fn, *args):
        attempt = 0
        while True:
            try:
                self.network_calls += 1
                return fn(*args)
            except TransientBackendError:
                if attempt >= self.max_cloud_retries:
                    raise
                self.retries += 1
                self.sleep_fn(self._rng.uniform(0.0, min(self.max_backoff_s, self.base_backoff_s * (2.0 ** attempt))))
                attempt += 1

    def _physical_observables(self, plan: _ItemPlan, ir: TranslatedCircuit):
        out = []
        for ob in plan.observables:
            terms = []
            for x, z, c in ob:
                px = pz = 0
                for l, p in enumerate(ir.layout):
                    px |= ((x >> l) & 1) << p
                    pz |= ((z >> l) & 1) << p
                terms.append((px, pz, c))
            out.append(tuple(terms))
        return tuple(out)

    def _run_job(self, plan: _ItemPlan, j: _JobSpec) -> Tuple[dict, bool]:
        """Manifest state machine for one job: (payload, fetched_from_provider_now)."""
        m = self.manifest
        rec = m.get(j.fingerprint) if m is not None else None
        if rec is not None and rec["status"] == "completed":
            return rec["payload"], False
        if rec is not None and rec["status"] == "failed" and not self.retry_failed:
            raise HyqError(_abi.HYQ_E_BACKEND, "job %s failed earlier (%s); pass retry_failed=True to pay for a new "
                                               "submission" % (rec["job_id"], rec["error_text"]))
        if rec is not None and rec["status"] == "submitted":
            job_id = rec["job_id"]  # never resubmit an in-flight paid job
            bind = getattr(self.transport, "bind_job", None)
            if callable(bind):  # a resumed job (possibly another process): hand the transport its layout / shots
                bind(job_id, j.ir.layout, j.shots)
        else:
            obs = self._physical_observables(plan, j.ir) if j.expect else ()
            job = CloudJob(j.fingerprint, self.provider_name, self.backend_name, j.ir, j.shots,
                           self.build_program(j.ir, j.shots, obs), obs, dict(self.provider_options))
            job_id = self._call(self.transport.submit, job)
            if not isinstance(job_id, str) or not job_id:
                raise HyqError(_abi.HYQ_E_BACKEND, "transport returned an invalid job id %r" % (job_id,))
            q = self.estimator.job_quote(j.ir, j.shots)
            self.last_spend = self.last_spend + q
            if m is not None:
                m.mark_submitted(j.fingerprint, provider=self.provider_name, backend=self.backend_name, job_id=job_id,
                                 shots=j.shots, two_qubit_gates=j.ir.two_qubit_gates, estimated_usd=q.est_usd)
        for npoll in range(self.max_polls):
            st = self._call(self.transport.poll, job_id)
            if st.state == "done":
                break
            if st.state == "failed":
                if m is not None:
                    m.mark_failed(j.fingerprint, st.error or "provider reported failure")
                raise HyqError(_abi.HYQ_E_BACKEND, "job %s failed: %s" % (job_id, st.error or "provider reported failure"))
            if st.state not in ("queued", "running"):
                raise HyqError(_abi.HYQ_E_BACKEND, "job %s: unknown state %r" % (job_id, st.state))
            self.sleep_fn(self.poll_interval_s)
        else:
            raise HyqError(_abi.HYQ_E_BACKEND, "job %s still pending after %d polls (manifest keeps it 'submitted')"
                           % (job_id, self.max_polls))
        flags = int(st.flags) & _OUT_FLAGS
        if j.expect:
            n = len(plan.observables)
            mean, var = list(st.mean or ()), list(st.var or ())
            if len(mean) != n or len(var) != n or not all(math.isfinite(v) for v in mean + var):
                raise HyqError(_abi.HYQ_E_BACKEND, "job %s: expectation payload does not match %d observables" % (job_id, n))
            payload = {"mean": mean, "var": var, "flags": flags}
        else:
            counts = _check_counts(st.counts, j.ir.nlogical, j.shots)
            payload = {"counts": sorted([k, v] for k, v in counts.items()), "flags": flags}
        payload.update(queue_seconds=float(st.queue_seconds), billed_qpu_seconds=float(st.billed_qpu_seconds))
        if m is not None:
            m.mark_completed(j.fingerprint, payload=payload, queue_seconds=st.queue_seconds,
                             billed_qpu_seconds=st.billed_qpu_seconds, flags=flags)
        return payload, True

    def _aggregate(self, plan: _ItemPlan, payloads: List[dict]) -> ItemResult:
        flags = 0
        for p in payloads:
            flags |= int(p.get("flags", 0))
        flags &= ~_abi.HYQ_FLAG_EXACT  # sampled shots are never exact
        if self.provider_mitigation_active:
            flags |= _abi.HYQ_FLAG_MITIGATED
        if plan.kind == _abi.HYQ_COUNTS:
            tot: Dict[int, int] = {}
            for p in payloads:
                for k, v in p["counts"]:
                    tot[k] = tot.get(k, 0) + v
            keys = sorted(tot)
            return ItemResult(status=0, flags=flags, keys=keys, counts=[tot[k] for k in keys])
        nobs = len(plan.observables)
        if plan.jobs and plan.jobs[0].expect:
            W = float(plan.shots)
            mean = [0.0] * nobs
            var = [0.0] * nobs
            ws = [j.shots / W for j in plan.jobs]
            sw2 = math.fsum(w * w for w in ws)
            for w, p in zip(ws, payloads):
                for o in range(nobs):
                    mean[o] += w * p["mean"][o]
                    var[o] += w * w * p["var"][o]
            if len(payloads) >= 2 and sw2 < 1.0:
                # between-instance (twirl) variance, one-way ANOVA with weights w_j: with m_j = mu + b_j + e_j,
                # E[sum_j w_j (m_j - m)^2] = tau^2 (1 - sum w_j^2) + sum_j w_j (1 - w_j) v_j, so tau^2 is estimated
                # unbiasedly (then clamped at 0) and adds sum_j w_j^2 tau^2 to the variance of the mean. This keeps
                # the error honest when per-instance variances are degenerate (e.g. 1 shot per twirl).
                for o in range(nobs):
                    S = math.fsum(w * (p["mean"][o] - mean[o]) ** 2 for w, p in zip(ws, payloads))
                    within = math.fsum(w * (1.0 - w) * p["var"][o] for w, p in zip(ws, payloads))
                    tau2 = max(0.0, (S - within) / (1.0 - sw2))
                    var[o] += sw2 * tau2
            return ItemResult(status=0, flags=flags, mean=mean, var=var)
        # COUNTS-estimated: pool every twirl instance of a clique, then sum independent cliques
        per_clique: Dict[int, Dict[int, int]] = {}
        for j, p in zip(plan.jobs, payloads):
            d = per_clique.setdefault(j.clique, {})
            for k, v in p["counts"]:
                d[k] = d.get(k, 0) + v
        mean, var = [], []
        for ob in plan.observables:
            m_o = math.fsum(c for x, z, c in ob if not (x | z))
            v_o = 0.0
            for k, (_basis, members) in enumerate(plan.cliques):
                ms = set(members)
                terms = [(x, z, c) for x, z, c in ob if (x, z) in ms]
                if terms:
                    m, v, _n = _clique_moments(per_clique[k], terms)
                    m_o += m
                    v_o += v
            mean.append(m_o)
            var.append(v_o)
        return ItemResult(status=0, flags=flags, mean=mean, var=var)

    def _execute(self, req: Request):
        plans = self._planner.plan(req)
        self._check_budget(self._new_spend(plans))  # before any network call: $0.00 spent on refusal
        self.last_spend = CostQuote()
        results, circuits, shots, gates, seconds = [], 0, 0, 0, 0.0
        self.last_layouts = [p.layout for p in plans]
        for plan in plans:
            payloads = []
            for j in plan.jobs:
                payload, fetched = self._run_job(plan, j)
                payloads.append(payload)
                if fetched:  # work obtained from the provider in this call (new or resumed)
                    circuits += 1
                    shots += j.shots
                    gates += j.ir.two_qubit_gates
                    seconds += float(payload.get("billed_qpu_seconds", 0.0))
            results.append(self._aggregate(plan, payloads))
        self.total_spend = self.total_spend + self.last_spend
        return results, Cost(circuits, shots, gates, seconds)


# ================================================================== request builder (quotes, tests, scripts)
def build_request(items: Sequence[dict], req_id: int = 1) -> Tuple[Request, list]:
    """Request from dicts {circuit, theta=None, tail=None, kind, fold=1, shots, observables=()}; keep `pins` alive."""
    from ..backends import _circuit_ptr, _theta_values
    # Traps #38 / #47: every integer is range-checked (no modulo-2^64 wrap, bool / float rejected) and theta has
    # exactly nparams finite values, so the C side never reads past the theta array.
    req_id = _abi.check_int("req_id", req_id, 0, (1 << 64) - 1)
    pins: list = []
    arr = (_abi.HyqItem * max(1, len(items)))()
    for i, d in enumerate(items):
        if d.get("circuit") is None:
            raise ValueError("items[%d]: circuit is required" % i)
        bp = _circuit_ptr(d["circuit"], pins)
        tp = _circuit_ptr(d.get("tail"), pins)
        if tp and tp.contents.nparams != 0:
            raise ValueError("items[%d]: tail must be parameter-free (nparams = %d)" % (i, tp.contents.nparams))
        thv = _theta_values(d.get("theta"), int(bp.contents.nparams))
        tharr = _abi.doubles(thv) if thv is not None else None
        pins.append(tharr)
        kind = _abi.check_int("items[%d].kind" % i, d.get("kind"), _abi.HYQ_AVERAGES, _abi.HYQ_ANALOG)
        fold = _abi.check_int("items[%d].fold" % i, d.get("fold", 1), 1, (1 << 31) - 1)
        shots = _abi.check_int("items[%d].shots" % i, d.get("shots"), 0, (1 << 64) - 1)
        it = arr[i]
        it.circuit, it.tail = bp, tp
        it.theta = ctypes.cast(tharr, ctypes.POINTER(ctypes.c_double)) if tharr is not None else None
        it.kind, it.fold, it.shots = kind, fold, shots
        obs = list(d.get("observables", ()))
        if obs:
            oarr = (_abi.HyqObservable * len(obs))(*[o._obs for o in obs])
            pins += [obs, oarr]
            it.nobs, it.obs = len(obs), ctypes.cast(oarr, ctypes.POINTER(_abi.HyqObservable))
    req = _abi.HyqRequest(id=req_id, nitems=len(items), items=ctypes.cast(arr, ctypes.POINTER(_abi.HyqItem)))
    pins += [arr, req]
    return Request(ctypes.pointer(req)), pins


# ================================================================== mock transport
class SimulatedCrash(Exception):
    """Raised by MockCloudTransport on a configured call number (a process crash mid-batch)."""


def _wht(v: List[float]) -> List[float]:
    v = list(v)
    h = 1
    while h < len(v):
        for i in range(0, len(v), 2 * h):
            for k in range(i, i + h):
                a, b = v[k], v[k + h]
                v[k], v[k + h] = a + b, a - b
        h *= 2
    return v


class MockCloudTransport:
    """Remote-queue emulator over a local hyq simulator backend. Jobs persist in this object (the "provider"), so a
    new adapter + reopened manifest can resume against it after a SimulatedCrash. Every submit and poll is one call;
    calls listed in fail_on_calls (1-based) raise SimulatedCrash instead of acting. Counts are sampled from the
    simulator's exact Z-string moments on the measured wires (Walsh transform), optional physical readout error
    (ro_u = P(1|0), ro_d = P(0|1) per PHYSICAL wire), with an RNG seeded from the job fingerprint: identical jobs give
    bit-identical counts in any process."""

    def __init__(self, sim_backend, fail_on_calls: Sequence[int] = (), poll_ticks_before_ready: int = 2,
                 queue_s: float = 1.5, qpu_s_per_shot: float = 2e-4, readout: Optional[Tuple[Sequence[float], Sequence[float]]] = None,
                 seed: int = 0, supports_expectations: bool = False, max_measured: int = 12):
        if not isinstance(supports_expectations, bool):
            raise TypeError("supports_expectations must be a bool")
        self.sim = sim_backend
        self.fail_on_calls = set(_abi.check_int("fail_on_calls[]", c, 1, 1 << 40) for c in fail_on_calls)
        self.ticks = _abi.check_int("poll_ticks_before_ready", poll_ticks_before_ready, 0, 1 << 20)
        self.queue_s, self.qpu_s_per_shot = _nonneg("queue_s", queue_s), _nonneg("qpu_s_per_shot", qpu_s_per_shot)
        self.readout = None if readout is None else ([float(v) for v in readout[0]], [float(v) for v in readout[1]])
        self.seed = _abi.check_int("seed", seed, 0, (1 << 64) - 1)
        self.supports_expectations = supports_expectations
        self.max_measured = max_measured
        self.calls = self.submit_count = self.poll_count = 0
        self.jobs: Dict[str, dict] = {}
        self.submitted: List[CloudJob] = []

    def _tick(self) -> None:
        self.calls += 1
        if self.calls in self.fail_on_calls:
            raise SimulatedCrash("simulated crash at transport call %d" % self.calls)

    def _compact(self, ir: TranslatedCircuit):
        from ..algorithms import Circuit
        active = sorted({q for o in ir.ops for q in o.qubits} | set(ir.layout))
        idx = {p: i for i, p in enumerate(active)}
        c = Circuit(len(active), 0)
        for o in ir.ops:
            qs = [idx[q] for q in o.qubits]
            c.add(o.gate, qs[0], qs[1] if len(qs) > 1 else -1, list(o.angles))
        return c, idx

    def _probabilities(self, ir: TranslatedCircuit) -> Tuple[List[float], int]:
        from ..algorithms import Observable
        m = ir.nlogical
        if m > self.max_measured:
            raise HyqError(_abi.HYQ_E_UNSUPPORTED, "mock transport samples at most %d measured qubits" % self.max_measured)
        circ, idx = self._compact(ir)
        wires = [idx[p] for p in ir.layout]
        obs = []
        for S in range(1, 1 << m):
            zm = 0
            for l in range(m):
                if (S >> l) & 1:
                    zm |= 1 << wires[l]
            obs.append(Observable([(0, zm, 1.0)]))
        means, _v, flags, _c = self.sim.eval_averages(circ, obs, shots=0)
        E = [1.0] + list(means)
        p = [max(0.0, v / (1 << m)) for v in _wht(E)]
        if self.readout is not None:
            ro_u, ro_d = self.readout
            for l, phys in enumerate(ir.layout):
                u, d = ro_u[phys], ro_d[phys]
                b = 1 << l
                for k in range(1 << m):
                    if not k & b:
                        p0, p1 = p[k], p[k | b]
                        p[k], p[k | b] = (1.0 - u) * p0 + d * p1, u * p0 + (1.0 - d) * p1
        s = math.fsum(p)
        return [v / s for v in p], int(flags)

    def submit(self, job: CloudJob) -> str:
        self._tick()
        self.submit_count += 1
        self.submitted.append(job)
        key = int.from_bytes(hashlib.sha256(("%s:%d" % (job.fingerprint, self.seed)).encode()).digest()[:8], "big")
        rng = random.Random(key)
        rec = {"ticks": 0, "shots": job.shots}
        if job.observables:
            if not self.supports_expectations:
                raise HyqError(_abi.HYQ_E_UNSUPPORTED, "mock transport configured without expectations")
            from ..algorithms import Observable
            circ, idx = self._compact(job.ir)

            def remap(mask: int) -> int:
                out = 0
                for p, i in idx.items():
                    out |= ((mask >> p) & 1) << i
                return out
            obs = [Observable([(remap(x), remap(z), c) for x, z, c in ob]) for ob in job.observables]
            # Trap #8: shot noise keyed per job (fingerprint, seed), never one fixed request id for every job
            mean, var, flags, _c = self.sim.eval_averages(circ, obs, shots=job.shots, req_id=key or 1)
            rec.update(mean=list(mean), var=list(var),
                       flags=int(flags) & (_abi.HYQ_FLAG_NOISELESS | _abi.HYQ_FLAG_SYNTHETIC_SHOTS | _abi.HYQ_FLAG_EXACT))
        else:
            p, flags = self._probabilities(job.ir)
            cdf, acc = [], 0.0
            for v in p:
                acc += v
                cdf.append(acc)
            counts: Dict[int, int] = {}
            top = len(p) - 1
            for _ in range(job.shots):
                k = min(bisect.bisect_right(cdf, rng.random() * acc), top)
                counts[k] = counts.get(k, 0) + 1
            rec.update(counts=counts, flags=int(flags) & _abi.HYQ_FLAG_NOISELESS)
        job_id = "mock-" + hashlib.sha256(("%s#%d" % (job.fingerprint, self.submit_count)).encode()).hexdigest()[:24]
        self.jobs[job_id] = rec
        return job_id

    def poll(self, job_id: str) -> JobStatus:
        self._tick()
        self.poll_count += 1
        rec = self.jobs.get(job_id)
        if rec is None:
            return JobStatus("failed", error="unknown job id %s" % job_id)
        if rec["ticks"] < self.ticks:
            rec["ticks"] += 1
            return JobStatus("queued")
        return JobStatus("done", counts=dict(rec["counts"]) if "counts" in rec else None, mean=rec.get("mean"),
                         var=rec.get("var"), queue_seconds=self.queue_s,
                         billed_qpu_seconds=rec["shots"] * self.qpu_s_per_shot, flags=rec["flags"])


# ================================================================== warm start -> QPU verification (wiki/10 Gap D)
@dataclass
class WarmStartResult:
    theta: List[float]
    local_report: Optional[Report]
    local_cost: Cost
    local_means: List[float]
    qpu_means: List[float]
    qpu_vars: List[float]
    qpu_report: Report
    qpu_cost: Cost
    layout: Tuple[int, ...]
    readout_fixed: bool


class WarmStartPipeline:
    """Optimise on a local (GPU / CPU) simulator, then verify theta* once on the cloud QPU with the pinned layout.
    With a cal_bundle and mitigation_owner="hyq", the QPU estimate is readout-corrected with the PHYSICAL readout
    errors of the measured wires (slice_physical_readout), never the first n entries of the calibration."""

    def __init__(self, local_backend, qpu_adapter: CloudQpuAdapter, compiler=None, cal_bundle=None):
        if not isinstance(qpu_adapter, CloudQpuAdapter):
            raise TypeError("qpu_adapter must be a CloudQpuAdapter")
        if compiler is not None and qpu_adapter.compiler is not compiler:
            raise ValueError("compiler must be the adapter's own pinned Compiler (or None)")
        self.local, self.qpu, self.compiler, self.cal = local_backend, qpu_adapter, compiler, cal_bundle

    def run(self, ansatz, observables, *, local_alg=None, theta_from: Optional[Callable[[Report], Sequence[float]]] = None,
            theta: Optional[Sequence[float]] = None, local_budget=None, shots: int = 4096) -> WarmStartResult:
        from ..algorithms import run as hyq_run
        from ..backends import ReadoutFix, _circuit_ptr
        local_report = None
        local_cost = Cost()
        if local_alg is not None:
            if theta_from is None:
                raise ValueError("theta_from(report) is required with local_alg")
            local_report = hyq_run(local_alg, self.local, local_budget)
            local_cost = local_report.cost
            theta = list(theta_from(local_report))
        if theta is None and int(_circuit_ptr(ansatz, []).contents.nparams) > 0:
            raise ValueError("give theta or local_alg + theta_from")
        theta = None if theta is None else [float(v) for v in theta]
        lm, _lv, _lf, lc = self.local.eval_averages(ansatz, observables, theta=theta, shots=0)
        local_cost = Cost(local_cost.circuits + lc.circuits, local_cost.shots + lc.shots,
                          local_cost.two_qubit_gates + lc.two_qubit_gates, local_cost.seconds + lc.seconds)
        layout = self.qpu.layout_for(ansatz)
        backend, fixed = self.qpu, False
        if self.cal is not None and self.qpu.mitigation_owner == "hyq":
            ro_u, ro_d = slice_physical_readout(self.cal, layout)
            backend, fixed = ReadoutFix(self.qpu, ro_u, ro_d, len(layout)), True
        qm, qv, qf, qc = backend.eval_averages(ansatz, observables, theta=theta, shots=shots)
        if fixed:
            qf |= _abi.HYQ_FLAG_MITIGATED
        err = max((math.sqrt(max(v, 0.0)) for v in qv), default=0.0)
        rep = Report(converged=1, flags=qf, error=err, problem_size=len(theta or ()), quantum_size=len(layout),
                     values=list(qm), cost=qc)
        return WarmStartResult(theta or [], local_report, local_cost, list(lm), list(qm), list(qv), rep, qc, layout, fixed)
