"""Job-ID manifest for paid cloud QPU items (r023a, wiki/10 Gap B): canonical SHA-256 fingerprints and a
crash-mid-batch resume state machine that never pays twice.

Fingerprint: SHA-256 over b"hyq-cloud-item-v1\\x00" + a canonical big-endian binary stream (never repr(float);
-0.0 is canonicalized to +0.0 before struct.pack(">d"), Traps #35 / #49): provider, backend, mitigation owner,
options digest, the full body / tail content (or the NativeSnapshot), bound theta, kind, fold, twirl instance,
shots, AVERAGES observables, and the occurrence index (k-th identical item of a session, so a deliberately
repeated circuit is sampled again instead of being served from the manifest).

States per fingerprint: absent -> "submitted" (job_id committed BEFORE polling) -> "completed" (payload) | "failed".
SQLite (default): WAL journal, synchronous=FULL, one autocommitted statement per transition. JSON: the whole table is
rewritten to <path>.tmp.<pid>, flushed, fsync'ed and os.replace'd on every transition.
"""
from __future__ import annotations

import datetime as _dt
import hashlib
import json
import math
import os
import sqlite3
import struct
from dataclasses import dataclass
from typing import Dict, Iterable, Optional, Sequence, Tuple

from .. import _abi
from ..draw import NANGLES, NativeSnapshot

DOMAIN = b"hyq-cloud-item-v1\x00"
STATUSES = ("submitted", "completed", "failed")


# ------------------------------------------------------------------ canonical encoding
def _d64(v) -> bytes:
    v = _abi.check_float("fingerprint value", v)  # bool rejected
    if not math.isfinite(v):
        raise ValueError("fingerprint values must be finite, got %r" % v)
    return struct.pack(">d", 0.0 if v == 0.0 else v)  # -0.0 and +0.0 hash alike


def _str(s: str) -> bytes:
    b = s.encode("utf-8")
    return struct.pack(">I", len(b)) + b


def _circuit_bytes(c) -> bytes:
    if c is None:
        return b"0"
    if isinstance(c, NativeSnapshot):
        out = [b"N", struct.pack(">iii", c.nphysical, c.nlogical, c.nparams), struct.pack(">I", len(c.layout))]
        out += [struct.pack(">i", p) for p in c.layout]
        out.append(struct.pack(">Q", len(c.ops)))
        for o in c.ops:
            out.append(struct.pack(">iI", o.gate, len(o.qubits)) + b"".join(struct.pack(">i", q) for q in o.qubits))
            out.append(struct.pack(">I", len(o.angles)))
            for a in o.angles:
                out.append(struct.pack(">I", len(a.terms)) + b"".join(struct.pack(">i", i) + _d64(k) for i, k in a.terms) + _d64(a.off))
            out.append(_d64(o.idle_before[0]) + _d64(o.idle_before[1]) + struct.pack(">I", o.op_flags))
        return b"".join(out)
    from .translate import _cptr
    p, _pins = _cptr(c)
    cc = p.contents
    out = [b"C", struct.pack(">iiQ", int(cc.nqubits), int(cc.nparams), int(cc.nops))]
    for i in range(int(cc.nops)):
        op = cc.ops[i]
        g = int(op.gate)
        out.append(struct.pack(">iii", g, int(op.q[0]), int(op.q[1])))
        for k in range(NANGLES[g] if 0 <= g < len(NANGLES) else 0):  # unused slots never enter the hash
            a = op.a[k]
            out.append(struct.pack(">i", int(a.param)) + _d64(a.scale) + _d64(a.shift))
        out.append(struct.pack(">QQ", int(op.x), int(op.z)))
    return b"".join(out)


def _observables_bytes(observables) -> bytes:
    """observables: sequence of sequences of (x, z, coeff), or ctypes HyqObservable pointers / Observable objects."""
    out = [struct.pack(">Q", len(observables))]
    for ob in observables:
        terms = _terms(ob)
        out.append(struct.pack(">Q", len(terms)))
        out += [struct.pack(">QQ", x, z) + _d64(c) for x, z, c in terms]
    return b"".join(out)


def _terms(ob) -> Tuple[Tuple[int, int, float], ...]:
    if hasattr(ob, "ptr"):  # hyq Observable
        ob = ob.ptr
    if hasattr(ob, "contents"):
        ob = ob.contents
    if hasattr(ob, "nterms"):
        return tuple((int(ob.terms[i].x), int(ob.terms[i].z), float(ob.terms[i].coeff)) for i in range(int(ob.nterms)))
    return tuple((int(x), int(z), float(c)) for x, z, c in ob)


def _canon(v, path: str = "options"):
    """JSON-safe canonical copy: finite floats with -0.0 -> 0.0, str keys, lists for tuples. Any other type is
    refused (Trap #49: default=str would hash reprs that can carry per-process addresses)."""
    if v is None or isinstance(v, (bool, str)):
        return v
    if isinstance(v, int):
        return int(v)
    if isinstance(v, float):
        if not math.isfinite(v):
            raise ValueError("%s: non-finite float %r" % (path, v))
        return 0.0 if v == 0.0 else v
    if isinstance(v, (list, tuple)):
        return [_canon(x, "%s[%d]" % (path, i)) for i, x in enumerate(v)]
    if isinstance(v, dict):
        out = {}
        for k, x in v.items():
            if not isinstance(k, str):
                raise TypeError("%s: keys must be str, got %s" % (path, type(k).__name__))
            out[k] = _canon(x, "%s.%s" % (path, k))
        return out
    raise TypeError("%s: unsupported option type %s (use JSON scalars, lists and dicts)" % (path, type(v).__name__))


def options_sha256(options: Optional[dict]) -> str:
    """Digest of provider options as canonical JSON (sorted keys, no whitespace); never include credentials."""
    return hashlib.sha256(json.dumps(_canon(options or {}), sort_keys=True, separators=(",", ":"),
                                     allow_nan=False).encode("utf-8")).hexdigest()


def compute_item_fingerprint(provider_name: str, backend_name: str, mitigation_owner: str, options_digest: str,
                             body, theta: Optional[Sequence[float]], kind: int, fold: int, twirl_instance: int,
                             shots: int, tail=None, observables: Sequence = (), occurrence: int = 0) -> str:
    """SHA-256 hex digest of one item (see the module docstring); never trusts circuit.id across processes."""
    h = hashlib.sha256(DOMAIN)
    h.update(_str(provider_name) + _str(backend_name) + _str(mitigation_owner) + _str(options_digest))
    h.update(_circuit_bytes(body))
    h.update(_circuit_bytes(tail))
    th = list(theta) if theta is not None else []
    h.update(struct.pack(">Q", len(th)) + b"".join(_d64(v) for v in th))
    U64 = (1 << 64) - 1
    h.update(struct.pack(">ii", _abi.check_int("kind", kind, 0, (1 << 31) - 1), _abi.check_int("fold", fold, 1, (1 << 31) - 1)))
    h.update(struct.pack(">QQ", _abi.check_int("twirl_instance", twirl_instance, 0, U64), _abi.check_int("shots", shots, 0, U64)))
    if int(kind) == _abi.HYQ_AVERAGES:
        h.update(_observables_bytes(observables))
    h.update(struct.pack(">Q", _abi.check_int("occurrence", occurrence, 0, (1 << 64) - 1)))
    return h.hexdigest()


# ------------------------------------------------------------------ manifest store
def _now() -> str:
    return _dt.datetime.now(_dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%S.%fZ")


_COLS = ("fingerprint", "provider", "backend", "job_id", "status", "shots", "two_qubit_gates", "estimated_usd",
         "queue_seconds", "billed_qpu_seconds", "flags", "payload_json", "error_text", "created_utc", "updated_utc")


@dataclass(frozen=True)
class ManifestEntry:
    """One manifest row (typed view of JobManifest.get)."""
    fingerprint: str
    provider: str
    backend: str
    job_id: str
    status: str
    shots: Optional[int]
    two_qubit_gates: Optional[int]
    estimated_usd: Optional[float]
    queue_seconds: Optional[float]
    billed_qpu_seconds: Optional[float]
    flags: Optional[int]
    payload: Optional[dict]
    error_text: Optional[str]
    created_utc: str
    updated_utc: str

    @classmethod
    def from_record(cls, rec: dict) -> "ManifestEntry":
        return cls(**{k: rec.get(k) for k in cls.__dataclass_fields__})


class JobManifest:
    """Durable fingerprint -> job record table (fmt "sqlite" or "json"). Records are plain dicts with the columns above;
    `payload` is the decoded payload_json (ItemResult fields)."""

    def __init__(self, path, fmt: str = "sqlite"):
        if fmt not in ("sqlite", "json"):
            raise ValueError("fmt must be 'sqlite' or 'json', got %r" % (fmt,))
        self.path, self.fmt = os.fspath(path), fmt
        self._db = None
        self._rows: Dict[str, dict] = {}
        if fmt == "sqlite":
            self._db = sqlite3.connect(self.path, isolation_level=None)
            self._db.execute("PRAGMA journal_mode=WAL")
            self._db.execute("PRAGMA synchronous=FULL")
            self._db.execute(
                "CREATE TABLE IF NOT EXISTS jobs(fingerprint TEXT PRIMARY KEY, provider TEXT, backend TEXT, "
                "job_id TEXT NOT NULL, status TEXT CHECK(status IN ('submitted','completed','failed')), shots INT, "
                "two_qubit_gates INT, estimated_usd REAL, queue_seconds REAL, billed_qpu_seconds REAL, flags INT, "
                "payload_json TEXT, error_text TEXT, created_utc TEXT, updated_utc TEXT)")
        elif os.path.exists(self.path):
            with open(self.path, "r", encoding="utf-8") as fh:
                data = json.load(fh)
            if not isinstance(data, dict) or data.get("format") != "hyq-cloud-manifest-v1":
                raise ValueError("%s is not a hyq cloud manifest" % self.path)
            jobs = data.get("jobs")
            if not isinstance(jobs, dict) or not all(isinstance(r, dict) for r in jobs.values()):
                raise ValueError("%s: corrupt hyq cloud manifest (no 'jobs' table)" % self.path)
            self._rows = {fp: dict(r) for fp, r in jobs.items()}

    # ---- persistence
    def _flush_json(self) -> None:
        tmp = "%s.tmp.%d" % (self.path, os.getpid())
        with open(tmp, "w", encoding="utf-8") as fh:
            json.dump({"format": "hyq-cloud-manifest-v1", "jobs": self._rows}, fh, sort_keys=True, allow_nan=False)
            fh.flush()
            os.fsync(fh.fileno())
        os.replace(tmp, self.path)

    def _commit_row(self, fingerprint: str, row: dict) -> None:
        """Replace one JSON row and flush; on a failed flush the in-memory table is restored (never half-updated)."""
        old = self._rows.get(fingerprint)
        self._rows[fingerprint] = row
        try:
            self._flush_json()
        except BaseException:
            if old is None:
                del self._rows[fingerprint]
            else:
                self._rows[fingerprint] = old
            raise

    def get(self, fingerprint: str) -> Optional[dict]:
        if self._db is not None:
            cur = self._db.execute("SELECT %s FROM jobs WHERE fingerprint = ?" % ", ".join(_COLS), (fingerprint,))
            row = cur.fetchone()
            if row is None:
                return None
            rec = dict(zip(_COLS, row))
        else:
            rec = self._rows.get(fingerprint)
            if rec is None:
                return None
            rec = dict(rec)
        rec["payload"] = json.loads(rec["payload_json"]) if rec.get("payload_json") else None
        return rec

    def mark_submitted(self, fingerprint: str, *, provider: str, backend: str, job_id: str, shots: int,
                       two_qubit_gates: int, estimated_usd: float) -> None:
        if not isinstance(job_id, str) or not job_id:
            raise ValueError("job_id must be a non-empty str")
        shots = _abi.check_int("shots", shots, 0, (1 << 63) - 1)
        two_qubit_gates = _abi.check_int("two_qubit_gates", two_qubit_gates, 0, (1 << 63) - 1)
        estimated_usd = _abi.check_float("estimated_usd", estimated_usd)
        if not (math.isfinite(estimated_usd) and estimated_usd >= 0.0):
            raise ValueError("estimated_usd must be finite and >= 0, got %r" % estimated_usd)
        now = _now()
        if self._db is not None:
            self._db.execute(
                "INSERT INTO jobs(fingerprint, provider, backend, job_id, status, shots, two_qubit_gates, estimated_usd, "
                "created_utc, updated_utc) VALUES (?, ?, ?, ?, 'submitted', ?, ?, ?, ?, ?) ON CONFLICT(fingerprint) DO "
                "UPDATE SET job_id = excluded.job_id, status = 'submitted', error_text = NULL, payload_json = NULL, "
                "updated_utc = excluded.updated_utc",
                (fingerprint, provider, backend, job_id, int(shots), int(two_qubit_gates), float(estimated_usd), now, now))
            return
        old = self._rows.get(fingerprint, {})
        self._commit_row(fingerprint, dict(fingerprint=fingerprint, provider=provider, backend=backend, job_id=job_id,
                                           status="submitted", shots=shots, two_qubit_gates=two_qubit_gates,
                                           estimated_usd=estimated_usd, queue_seconds=None, billed_qpu_seconds=None,
                                           flags=None, payload_json=None, error_text=None,
                                           created_utc=old.get("created_utc", now), updated_utc=now))

    def mark_completed(self, fingerprint: str, *, payload: dict, queue_seconds: float = 0.0,
                       billed_qpu_seconds: float = 0.0, flags: int = 0) -> None:
        text = json.dumps(payload, sort_keys=True, allow_nan=False)  # repr floats: bit-exact round trip
        now = _now()
        if self._db is not None:
            cur = self._db.execute(
                "UPDATE jobs SET status = 'completed', payload_json = ?, queue_seconds = ?, billed_qpu_seconds = ?, "
                "flags = ?, updated_utc = ? WHERE fingerprint = ? AND status = 'submitted'",
                (text, float(queue_seconds), float(billed_qpu_seconds), int(flags), now, fingerprint))
            if cur.rowcount != 1:
                raise RuntimeError("manifest: %s is not in state 'submitted'" % fingerprint[:16])
            return
        rec = self._rows.get(fingerprint)
        if rec is None or rec["status"] != "submitted":
            raise RuntimeError("manifest: %s is not in state 'submitted'" % fingerprint[:16])
        new = dict(rec)
        new.update(status="completed", payload_json=text, queue_seconds=float(queue_seconds),
                   billed_qpu_seconds=float(billed_qpu_seconds), flags=int(flags), updated_utc=now)
        self._commit_row(fingerprint, new)

    def mark_failed(self, fingerprint: str, error_text: str) -> None:
        now = _now()
        if self._db is not None:
            self._db.execute("UPDATE jobs SET status = 'failed', error_text = ?, updated_utc = ? WHERE fingerprint = ?",
                             (str(error_text)[:2000], now, fingerprint))
            return
        rec = self._rows.get(fingerprint)
        if rec is not None:
            new = dict(rec)
            new.update(status="failed", error_text=str(error_text)[:2000], updated_utc=now)
            self._commit_row(fingerprint, new)

    def entry(self, fingerprint: str) -> Optional[ManifestEntry]:
        rec = self.get(fingerprint)
        return None if rec is None else ManifestEntry.from_record(rec)

    def records(self) -> Iterable[dict]:
        if self._db is not None:
            for fp, in self._db.execute("SELECT fingerprint FROM jobs ORDER BY created_utc, fingerprint").fetchall():
                yield self.get(fp)
        else:
            for fp in sorted(self._rows, key=lambda k: (self._rows[k]["created_utc"], k)):
                yield self.get(fp)

    def __len__(self) -> int:
        if self._db is not None:
            return int(self._db.execute("SELECT COUNT(*) FROM jobs").fetchone()[0])
        return len(self._rows)

    def close(self) -> None:
        if self._db is not None:
            self._db.close()
            self._db = None

    def __enter__(self):
        return self

    def __exit__(self, *exc) -> None:
        self.close()
