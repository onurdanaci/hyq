"""Run results: `Report` / `Cost` dataclasses, JSON serialization, and `HyqError`. Never holds credentials."""
from __future__ import annotations

import json
from dataclasses import asdict, dataclass, field
from typing import List, Optional

from . import _abi

FLAG_NAMES = {_abi.HYQ_FLAG_EXACT: "EXACT", _abi.HYQ_FLAG_NOISELESS: "NOISELESS", _abi.HYQ_FLAG_MITIGATED: "MITIGATED",
              _abi.HYQ_FLAG_SYNTHETIC_SHOTS: "SYNTHETIC_SHOTS", _abi.HYQ_FLAG_ZNE_FALLBACK: "ZNE_FALLBACK"}


@dataclass
class Cost:
    circuits: int = 0
    shots: int = 0
    two_qubit_gates: int = 0
    seconds: float = 0.0

    @classmethod
    def from_c(cls, c: _abi.HyqCost) -> "Cost":
        return cls(int(c.circuits), int(c.shots), int(c.two_qubit_gates), float(c.seconds))


@dataclass
class Report:
    converged: int
    flags: int
    error: float
    problem_size: int
    quantum_size: int
    values: List[float] = field(default_factory=list)
    cost: Cost = field(default_factory=Cost)

    @property
    def flag_names(self) -> List[str]:
        return [n for bit, n in sorted(FLAG_NAMES.items()) if self.flags & bit]

    @property
    def qpu_equivalent(self) -> bool:
        """False whenever an exact or synthetic-shot shortcut was consumed (honesty rule 1)."""
        return not self.flags & (_abi.HYQ_FLAG_EXACT | _abi.HYQ_FLAG_SYNTHETIC_SHOTS)

    def to_dict(self) -> dict:
        d = asdict(self)
        d["flag_names"] = self.flag_names
        return d

    def to_json(self, indent: Optional[int] = 2) -> str:
        """Floats are written with repr precision, so a JSON round trip is bit-exact."""
        return json.dumps(self.to_dict(), indent=indent, sort_keys=True, allow_nan=False)

    @classmethod
    def from_json(cls, text: str) -> "Report":
        d = json.loads(text, parse_constant=_reject_constant)  # NaN / Infinity are not JSON (to_json never writes them)
        d.pop("flag_names", None)
        d["cost"] = Cost(**d["cost"])
        return cls(**d)


def _reject_constant(token: str):
    raise ValueError("non-standard JSON constant %r in a hyq report" % token)


class HyqError(RuntimeError):
    """A hyq call returned status < 0. `rc` is the status, `cost` the cost accumulated before the failure."""

    def __init__(self, rc: int, message: str = "", cost: Optional[Cost] = None):
        self.rc = int(rc)
        self.message = message
        self.cost = cost if cost is not None else Cost()
        super().__init__("%s (%d): %s" % (_abi.STATUS_NAMES.get(self.rc, "status"), self.rc, message))
