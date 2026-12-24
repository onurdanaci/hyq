"""Immutable circuit snapshots and a three-tier renderer: plain text, SVG, and (lazily imported) matplotlib.

Snapshots deep-copy every field they show, so they stay valid after the source `Circuit`, `Compiler`, algorithm or
request is closed, destroyed or reused. Module load imports only the Python standard library; matplotlib is imported
inside `draw_mpl()` alone.

Two snapshot kinds:
  CircuitSnapshot  logical `hyq_circuit` (plus optional parameter-free tail), angles `scale * theta[param] + shift`.
  NativeSnapshot   compiled `hyq_native` (physical wires, op flags, idle windows), angles fully affine in theta.
"""
from __future__ import annotations

import ctypes
import dataclasses
import math
import sys
import types
from ctypes import POINTER
from dataclasses import dataclass
from typing import Dict, List, Optional, Sequence, Tuple, Union
from xml.sax.saxutils import escape

from . import _abi

#: angle operands per gate, indexed by the ABI gate enum (PRX 2, U3 3, PAULI_ROT 1)
NANGLES = (0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 2, 3, 0, 0, 0, 0, 1, 1)
TWO_QUBIT_GATES = frozenset((_abi.HYQ_CX, _abi.HYQ_CZ, _abi.HYQ_ECR, _abi.HYQ_SWAP, _abi.HYQ_RZZ))
CLIFFORD_1Q = frozenset((_abi.HYQ_H, _abi.HYQ_X, _abi.HYQ_Y, _abi.HYQ_Z, _abi.HYQ_S, _abi.HYQ_SDG, _abi.HYQ_SX))
U64 = (1 << 64) - 1

# palette (SVG and matplotlib share it)
C_CLIFFORD, C_PARAM, C_RZZ_ECR, C_CX, C_DARK = "#4C72B0", "#8172B3", "#C44E52", "#55A868", "#222222"
C_PAULI, C_DD, C_FOLD, C_WIRE = "#DD8452", "#CCB974", "#64B5CD", "#888888"


# ================================================================== angles
def _fmt(v: float) -> str:
    """Compact number: small rational multiples of pi as 'π/2', '-3π/4'; otherwise 4 significant digits."""
    if not math.isfinite(v):
        return repr(v)
    if v == 0.0:
        return "0"
    for k in (1, 2, 3, 4, 6, 8):
        n = v * k / math.pi
        r = round(n)
        if r != 0 and abs(r) <= 64 and abs(n - r) < 1e-9 * max(1.0, abs(n)):
            num = "π" if abs(r) == 1 else "%dπ" % abs(r)
            return ("-" if r < 0 else "") + num + ("" if k == 1 else "/%d" % k)
    return "%.4g" % v


def _affine_str(terms: Sequence[Tuple[int, float]], off: float) -> str:
    out = ""
    for idx, c in terms:
        mag = "" if abs(c) == 1.0 else _fmt(abs(c)) + "*"
        sign = "-" if c < 0 else ("+" if out else "")
        out += "%s%sθ[%d]" % (sign, mag, idx)
    if not out:
        return _fmt(off)
    if off != 0.0:
        out += ("-" if off < 0 else "+") + _fmt(abs(off))
    return out


def _theta_at(theta: Sequence[float], i: int) -> float:
    if not 0 <= i < len(theta):
        raise ValueError("angle refers to theta[%d] but only %d parameters were supplied" % (i, len(theta)))
    return float(theta[i])


@dataclass(frozen=True)
class AngleExpr:
    """Logical `hyq_angle`: `scale * theta[param] + shift` when param >= 0, else the constant `shift` (core.h)."""
    param: int
    scale: float = 1.0
    shift: float = 0.0

    def eval(self, theta: Optional[Sequence[float]] = None) -> Union[float, str]:
        """Radians when constant or `theta` is given (same float expression as C), else the symbolic string."""
        if self.param < 0:
            return self.shift
        if theta is None:
            return str(self)
        return self.scale * _theta_at(theta, self.param) + self.shift

    @property
    def is_constant(self) -> bool:
        return self.param < 0

    def __str__(self) -> str:
        return _fmt(self.shift) if self.param < 0 else _affine_str(((self.param, self.scale),), self.shift)


@dataclass(frozen=True)
class AffineAngle:
    """Compiled `hyq_native` angle: `off + sum(coef * theta[idx])`, summed in CSR order like the C evaluator."""
    terms: Tuple[Tuple[int, float], ...]
    off: float = 0.0

    def eval(self, theta: Optional[Sequence[float]] = None) -> Union[float, str]:
        if not self.terms:
            return self.off
        if theta is None:
            return str(self)
        v = self.off
        for idx, c in self.terms:
            v += c * _theta_at(theta, idx)
        return v

    @property
    def is_constant(self) -> bool:
        return not self.terms

    def __str__(self) -> str:
        return _affine_str(self.terms, self.off)


Angle = Union[AngleExpr, AffineAngle]


# ================================================================== ops
@dataclass(frozen=True)
class OpRecord:
    """One gate. `qubits` are the acted-on wires (for PAULI_ROT: the sorted set bits of x | z).
    `op_flags` / `idle_before` are only populated for compiled (native) ops; `raw_q` keeps the original `q[2]`."""
    gate: int
    name: str
    qubits: Tuple[int, ...]
    angles: Tuple[Angle, ...] = ()
    x: int = 0
    z: int = 0
    op_flags: int = 0
    idle_before: Tuple[float, float] = (0.0, 0.0)
    raw_q: Tuple[int, int] = (-1, -1)

    @property
    def twirled(self) -> bool:
        return bool(self.op_flags & 1)

    @property
    def is_dd(self) -> bool:
        return bool(self.op_flags & 2)

    @property
    def is_folded(self) -> bool:
        return bool(self.op_flags & 4)

    @property
    def pauli(self) -> str:
        """For PAULI_ROT: one letter per entry of `qubits` (X, Y when both mask bits are set, Z); else ''."""
        if self.gate != _abi.HYQ_PAULI_ROT:
            return ""
        return "".join("Y" if (self.x >> q) & (self.z >> q) & 1 else ("X" if (self.x >> q) & 1 else "Z")
                       for q in self.qubits)


def _gate_name(g: int) -> str:
    return _abi.GATES[g] if 0 <= g < len(_abi.GATES) else "G%d" % g


def _op_from_hyq(op) -> OpRecord:
    g, q0, q1 = int(op.gate), int(op.q[0]), int(op.q[1])
    x, z = int(op.x), int(op.z)
    if g == _abi.HYQ_PAULI_ROT:
        m = x | z
        qubits = tuple(i for i in range(64) if (m >> i) & 1)
    elif g in TWO_QUBIT_GATES:
        qubits = (q0, q1)
    else:
        qubits = (q0,)
    n = NANGLES[g] if 0 <= g < len(NANGLES) else 0
    angles = tuple(AngleExpr(int(op.a[i].param), float(op.a[i].scale), float(op.a[i].shift)) for i in range(n))
    return OpRecord(g, _gate_name(g), qubits, angles, x, z, 0, (0.0, 0.0), (q0, q1))


def _hyq_op(rec: OpRecord):
    op = _abi.HyqOp(gate=rec.gate, x=rec.x, z=rec.z)
    q = rec.raw_q
    if q == (-1, -1) and rec.qubits:
        q = (rec.qubits[0], rec.qubits[1] if len(rec.qubits) > 1 and rec.gate != _abi.HYQ_PAULI_ROT else -1)
    op.q[0], op.q[1] = q
    for i in range(3):  # unused slots are constant 0 with param = -1 (Trap #39)
        a = rec.angles[i] if i < len(rec.angles) else None
        if isinstance(a, AngleExpr):
            op.a[i] = _abi.HyqAngle(a.param, 0, a.scale, a.shift)
        elif a is None:
            op.a[i] = _abi.HyqAngle(-1, 0, 0.0, 0.0)
        else:
            raise TypeError("native AffineAngle cannot be lowered to a logical hyq_op")
    return op


class CCircuit:
    """A pinned `hyq_circuit` rebuilt from a snapshot with its ORIGINAL id; keep it alive while C uses `.ptr`."""

    def __init__(self, snap: "CircuitSnapshot"):
        n = len(snap.ops)
        self._ops = (_abi.HyqOp * max(1, n))(*[_hyq_op(r) for r in snap.ops])
        self._c = _abi.HyqCircuit(id=snap.circuit_id, nqubits=snap.nqubits, nparams=snap.nparams, nops=n,
                                  ops=ctypes.cast(self._ops, POINTER(_abi.HyqOp)))
        self.ptr = ctypes.pointer(self._c)


def _is_ptr(obj) -> bool:
    return isinstance(obj, ctypes._Pointer)  # noqa: SLF001 - the documented ctypes pointer base


def _copy_theta(theta, nparams: int) -> Optional[Tuple[float, ...]]:
    """Copies exactly nparams values; a theta pointer is never dereferenced when nparams == 0."""
    if theta is None or nparams == 0:
        if theta is not None and not _is_ptr(theta) and len(theta) != 0:
            raise ValueError("theta has %d values but the circuit has no parameters" % len(theta))
        return None
    if _is_ptr(theta):
        if not theta:
            raise ValueError("NULL theta for a circuit with %d parameters" % nparams)
        return tuple(float(v) for v in theta[:nparams])
    vals = tuple(float(v) for v in theta)
    if len(vals) != nparams:
        raise ValueError("theta has %d values, the circuit needs nparams = %d" % (len(vals), nparams))
    return vals


def _ops_metrics(ops: Sequence[OpRecord]) -> Tuple[int, Dict[str, int], int]:
    level: Dict[int, int] = {}
    counts: Dict[str, int] = {}
    two = 0
    for op in ops:
        counts[op.name] = counts.get(op.name, 0) + 1
        two += len(op.qubits) >= 2
        if op.qubits:
            d = max(level.get(q, 0) for q in op.qubits) + 1
            for q in op.qubits:
                level[q] = d
    return max(level.values(), default=0), counts, two


class _Drawable:
    """Shared drawing / metric methods of both snapshot kinds."""

    def _all_ops(self) -> Tuple[OpRecord, ...]:
        return self.ops

    @property
    def depth(self) -> int:
        """Circuit depth over the acted-on qubits only (the drawing may use more columns: spans never cross)."""
        return _ops_metrics(self._all_ops())[0]

    def gate_counts(self) -> Dict[str, int]:
        return _ops_metrics(self._all_ops())[1]

    @property
    def two_qubit_count(self) -> int:
        """Ops acting on two or more qubits (PAULI_ROT of weight >= 2 included)."""
        return _ops_metrics(self._all_ops())[2]

    def draw(self, output: str = "auto", **kw):
        return draw(self, output, **kw)

    def draw_text(self, **kw) -> str:
        return draw_text(self, **kw)

    def draw_svg(self, **kw) -> str:
        return draw_svg(self, **kw)

    def draw_mpl(self, **kw):
        return draw_mpl(self, **kw)

    def _repr_svg_(self) -> str:
        return draw_svg(self)


@dataclass(frozen=True)
class CircuitSnapshot(_Drawable):
    """Deep copy of one logical circuit (and the request item metadata it was captured with, when known)."""
    circuit_id: int
    nqubits: int
    nparams: int
    ops: Tuple[OpRecord, ...]
    tail: Optional["CircuitSnapshot"] = None
    theta: Optional[Tuple[float, ...]] = None
    fold: int = 1
    kind: Optional[int] = None
    shots: Optional[int] = None
    req_id: Optional[int] = None
    item_idx: Optional[int] = None
    alg_step: Optional[int] = None
    label: str = ""

    def __post_init__(self):
        object.__setattr__(self, "ops", tuple(self.ops))
        if self.theta is not None:
            object.__setattr__(self, "theta", _copy_theta(self.theta, self.nparams))

    def _all_ops(self) -> Tuple[OpRecord, ...]:
        return self.ops + (self.tail.ops if self.tail is not None else ())

    @classmethod
    def from_hyq_circuit_ptr(cls, ptr, *, theta=None, tail_ptr=None, **meta) -> "CircuitSnapshot":
        """Deep-copies a live POINTER(hyq_circuit); `theta` may be a POINTER(c_double) (read only if nparams > 0)."""
        if not ptr:
            raise ValueError("NULL hyq_circuit pointer")
        c = ptr.contents
        n, nq, npar = int(c.nops), int(c.nqubits), int(c.nparams)
        if n and not c.ops:
            raise ValueError("hyq_circuit has nops = %d but a NULL ops pointer" % n)
        ops = tuple(_op_from_hyq(c.ops[i]) for i in range(n))
        tail = cls.from_hyq_circuit_ptr(tail_ptr) if tail_ptr else None
        return cls(int(c.id), nq, npar, ops, tail, _copy_theta(theta, npar), **meta)

    @classmethod
    def from_circuit(cls, circ, *, theta=None, tail=None, **meta) -> "CircuitSnapshot":
        """From a hyq `Circuit` (not frozen by this call), a POINTER(hyq_circuit), or another snapshot.
        A tail must be parameter-free (core.h)."""
        tail_snap = None if tail is None else cls.from_circuit(tail)
        if tail_snap is not None and tail_snap.nparams != 0:
            raise ValueError("tail must be parameter-free (core.h), it has nparams = %d" % tail_snap.nparams)
        if isinstance(circ, CircuitSnapshot):
            upd = dict(meta)
            if theta is not None:
                upd["theta"] = _copy_theta(theta, circ.nparams)
            if tail is not None:
                upd["tail"] = tail_snap
            return dataclasses.replace(circ, **upd)
        if _is_ptr(circ):
            snap = cls.from_hyq_circuit_ptr(circ, theta=theta, **meta)
            return dataclasses.replace(snap, tail=tail_snap) if tail is not None else snap
        if hasattr(circ, "_ops") and hasattr(circ, "_content_id"):
            ops = tuple(_op_from_hyq(o) for o in circ._ops)
            return cls(circ._content_id(), circ.nqubits, circ.nparams, ops, tail_snap,
                       _copy_theta(theta, circ.nparams), **meta)
        raise TypeError("expected a hyq Circuit, POINTER(HyqCircuit) or CircuitSnapshot, got %s" % type(circ).__name__)

    def to_c(self) -> CCircuit:
        """Rebuild a `hyq_circuit` with the original id (backends keyed on circuit id replay identically)."""
        return CCircuit(self)


@dataclass(frozen=True)
class NativeSnapshot(_Drawable):
    """Deep copy of one compiled `hyq_native` (the compiler overwrites its buffer on the next compile call)."""
    nphysical: int
    nlogical: int
    nparams: int
    ops: Tuple[OpRecord, ...]
    layout: Tuple[int, ...]
    fold: int = 1
    twirl_instance: int = 0
    body_id: int = 0
    tail_id: Optional[int] = None
    theta: Optional[Tuple[float, ...]] = None
    qasm3: Optional[str] = None
    nangles: int = 0

    @classmethod
    def from_native_ptr(cls, ptr, *, fold: int = 1, twirl_instance: int = 0, body_id: int = 0,
                        tail_id: Optional[int] = None, theta=None, qasm3: Optional[str] = None) -> "NativeSnapshot":
        if not ptr:
            raise ValueError("NULL hyq_native pointer")
        nat = ptr.contents
        n, npar, nang = int(nat.nops), int(nat.nparams), int(nat.nangles)
        if n and not (nat.gate and nat.q0 and nat.q1):
            raise ValueError("hyq_native has nops = %d but NULL gate / q0 / q1 arrays" % n)
        ab = nat.ang_base if nat.ang_base else None
        fl = nat.op_flags if nat.op_flags else None
        idle = nat.idle_before if nat.idle_before else None  # NULL => 0 (device.h)
        ops: List[OpRecord] = []
        for i in range(n):
            g, q0, q1 = int(nat.gate[i]), int(nat.q0[i]), int(nat.q1[i])
            base = int(ab[i]) if ab is not None else -1
            angles: Tuple[Angle, ...] = ()
            if base >= 0:
                cnt = NANGLES[g] if 0 <= g < len(NANGLES) else 0
                if base + cnt > nang or not (nat.ptr and nat.off):
                    raise ValueError("hyq_native op %d: angles [%d, %d) outside nangles = %d" % (i, base, base + cnt, nang))
                lst = []
                for j in range(base, base + cnt):
                    lo, hi = int(nat.ptr[j]), int(nat.ptr[j + 1])
                    if lo < 0 or hi < lo or (hi > lo and not (nat.idx and nat.coef)):
                        raise ValueError("hyq_native angle %d: CSR range [%d, %d) invalid or idx / coef NULL" % (j, lo, hi))
                    terms = tuple((int(nat.idx[k]), float(nat.coef[k])) for k in range(lo, hi)) if hi > lo else ()
                    lst.append(AffineAngle(terms, float(nat.off[j])))
                angles = tuple(lst)
            ops.append(OpRecord(g, _gate_name(g), (q0, q1) if g in TWO_QUBIT_GATES else (q0,), angles, 0, 0,
                                int(fl[i]) if fl is not None else 0,
                                (float(idle[2 * i]), float(idle[2 * i + 1])) if idle is not None else (0.0, 0.0),
                                (q0, q1)))
        nlog = int(nat.nlogical)
        layout = tuple(int(nat.layout[l]) for l in range(nlog)) if nat.layout and nlog > 0 else ()
        return cls(int(nat.nphysical), nlog, npar, tuple(ops), layout, int(fold), int(twirl_instance), int(body_id),
                   tail_id, _copy_theta(theta, npar), qasm3, nang)

    @property
    def total_idle_us(self) -> float:
        return sum(a + b for a, b in (op.idle_before for op in self.ops))

    @property
    def dd_count(self) -> int:
        return sum(op.is_dd for op in self.ops)

    @property
    def folded_count(self) -> int:
        return sum(op.is_folded for op in self.ops)

    @property
    def twirled_count(self) -> int:
        return sum(op.twirled for op in self.ops)


Snapshot = Union[CircuitSnapshot, NativeSnapshot]


# ================================================================== layout
def _schedule_columns(ops: Sequence[OpRecord], nqubits: int, row: Optional[Dict[int, int]] = None,
                      start: Optional[List[int]] = None) -> Tuple[List[int], List[int]]:
    """ASAP column per op. Multi-qubit ops reserve the contiguous row span [min, max], so boxes never cross.
    `row` maps wire -> row (identity by default); returns (columns, per-row next free column)."""
    level = list(start) if start is not None else [0] * nqubits
    cols = []
    for op in ops:
        rs = [row[q] if row is not None else q for q in op.qubits]
        if not rs:
            c = max(level, default=0)
            cols.append(c)
            continue
        lo, hi = min(rs), max(rs)
        c = max(level[lo:hi + 1])
        for r in range(lo, hi + 1):
            level[r] = c + 1
        cols.append(c)
    return cols, level


class _Cell:
    __slots__ = ("row", "role", "text", "badges", "idle")

    def __init__(self, row, role, text, badges, idle):
        self.row, self.role, self.text, self.badges, self.idle = row, role, text, badges, idle


class _Placed:
    __slots__ = ("col", "lo", "hi", "gate", "cells", "tail")

    def __init__(self, col, lo, hi, gate, cells, tail):
        self.col, self.lo, self.hi, self.gate, self.cells, self.tail = col, lo, hi, gate, cells, tail


def _angle_text(a: Angle, theta) -> str:
    v = a.eval(theta) if theta is not None else a.eval()
    return v if isinstance(v, str) else _fmt(v)


def _cells(op: OpRecord, row: Dict[int, int], theta, show_params: bool, show_idle: bool) -> List[_Cell]:
    g, qs = op.gate, op.qubits
    params = "(" + ",".join(_angle_text(a, theta) for a in op.angles) + ")" if show_params and op.angles else ""
    badges = tuple(b for b, on in (("T", op.twirled), ("DD", op.is_dd), ("F", op.is_folded)) if on)

    def idle(k):
        return op.idle_before[k] if show_idle and k < 2 else 0.0

    if g == _abi.HYQ_CX:
        spec = [(qs[0], "ctrl", ""), (qs[1], "target", "")]
    elif g == _abi.HYQ_CZ:
        spec = [(qs[0], "ctrl", ""), (qs[1], "ctrl", "")]
    elif g == _abi.HYQ_SWAP:
        spec = [(qs[0], "swap", ""), (qs[1], "swap", "")]
    elif g in (_abi.HYQ_ECR, _abi.HYQ_RZZ):
        spec = [(qs[0], "box", op.name + params), (qs[1], "box", op.name + params)]
    elif g == _abi.HYQ_PAULI_ROT:
        p = op.pauli
        spec = [(q, "box", p[i] + (":P" + params if i == 0 else "")) for i, q in enumerate(qs)]
    else:
        spec = [(q, "box", op.name + params) for q in qs[:1]]
    return [_Cell(row[q], role, text, badges, idle(k)) for k, (q, role, text) in enumerate(spec)]


class _Grid:
    """Wire rows, op columns and the body/tail barrier shared by every renderer."""

    def __init__(self, snap: Snapshot, show_params: bool, show_idle: bool):
        if isinstance(snap, NativeSnapshot):
            inv = {p: l for l, p in enumerate(snap.layout)}
            ids = sorted(set(inv) | {q for op in snap.ops for q in op.qubits})
            self.labels = ["q%d -> P%d" % (inv[p], p) if p in inv else "P%d" % p for p in ids]
            sections = [(snap.ops, False)]
        elif isinstance(snap, CircuitSnapshot):
            ids = sorted(set(range(snap.nqubits)) | {q for op in snap._all_ops() for q in op.qubits})
            self.labels = ["q%d" % q for q in ids]
            sections = [(snap.ops, False)] + ([(snap.tail.ops, True)] if snap.tail is not None else [])
        else:
            raise TypeError("expected a CircuitSnapshot or NativeSnapshot, got %s" % type(snap).__name__)
        self.row = {q: i for i, q in enumerate(ids)}
        self.nrows = len(ids)
        self.placed: List[_Placed] = []
        self.barrier: Optional[int] = None
        level = [0] * self.nrows
        for ops, is_tail in sections:
            if is_tail:
                self.barrier = max(level, default=0)
                level = [self.barrier + 1] * self.nrows
            cols, level = _schedule_columns(ops, self.nrows, self.row, level)
            for op, c in zip(ops, cols):
                rs = [self.row[q] for q in op.qubits]
                self.placed.append(_Placed(c, min(rs, default=0), max(rs, default=0), op.gate,
                                           _cells(op, self.row, snap.theta, show_params, show_idle), is_tail))
        self.ncols = max(level, default=0)
        if self.barrier is not None:
            self.ncols = max(self.ncols, self.barrier + 1)


def _check_flag(name: str, v) -> bool:
    if not isinstance(v, bool):
        raise TypeError("%s must be a bool" % name)
    return v


# ================================================================== text
def draw_text(snap: Snapshot, *, fold_width: Optional[int] = 80, show_params: bool = True,
              show_idle: bool = False) -> str:
    """ASCII-style wire diagram ('*' control, '(+)' target, 'x' swap, '+' a crossed wire, ':' the tail barrier;
    badges {T} twirled, {DD} dynamical decoupling, {F} folded; with show_idle, '<1.2us>' idle before an op)."""
    if fold_width is not None and (isinstance(fold_width, bool) or not isinstance(fold_width, int) or fold_width < 1):
        raise ValueError("fold_width must be a positive int or None")
    grid = _Grid(snap, _check_flag("show_params", show_params), _check_flag("show_idle", show_idle))
    cells: List[Dict[int, str]] = [dict() for _ in range(grid.ncols)]
    conn: List[set] = [set() for _ in range(grid.ncols)]
    for p in grid.placed:
        active = set()
        for c in p.cells:
            s = {"ctrl": "*", "target": "(+)", "swap": "x"}.get(c.role, "[%s]" % c.text)
            s += "".join("{%s}" % b for b in c.badges)
            if c.idle > 0.0:
                s = "<%sus>%s" % (_fmt_us(c.idle), s)
            cells[p.col][c.row] = s
            active.add(c.row)
        for r in range(p.lo, p.hi):
            conn[p.col].add(r)
        for r in range(p.lo + 1, p.hi):
            if r not in active:
                cells[p.col][r] = "+"
    widths = [max([len(s) for s in cells[c].values()] + [1]) + 2 for c in range(grid.ncols)]
    if grid.barrier is not None:
        widths[grid.barrier] = 3
    lw = max([len(s) for s in grid.labels] + [1])
    avail = None if fold_width is None else fold_width - lw - 4
    blocks, cur, used = [], [], 0
    for c in range(grid.ncols):
        if cur and avail is not None and used + widths[c] > avail:
            blocks.append(cur)
            cur, used = [], 0
        cur.append(c)
        used += widths[c]
    blocks.append(cur)
    out = [snap.label] if getattr(snap, "label", "") else []
    for bi, cols in enumerate(blocks):
        if bi:
            out.append("")
        for r in range(grid.nrows):
            line = grid.labels[r].rjust(lw) + ": -"
            for c in cols:
                ch = ":" if c == grid.barrier else cells[c].get(r, "")
                line += ch.center(widths[c], "-")
            out.append(line + "-")
            if r + 1 < grid.nrows:
                line = " " * (lw + 3)
                for c in cols:
                    ch = ":" if c == grid.barrier else ("|" if r in conn[c] else "")
                    line += ch.center(widths[c])
                out.append(line.rstrip())
    return "\n".join(out)


def _fmt_us(v: float) -> str:
    return "%.3g" % v


# ================================================================== shared vector geometry (SVG + matplotlib)
_ROW_H, _CHAR_W, _PAD = 48.0, 7.2, 14.0


def _box_w(text: str) -> float:
    return max(30.0, _CHAR_W * len(text) + _PAD)


def _fill(gate: int) -> str:
    if gate in CLIFFORD_1Q:
        return C_CLIFFORD
    if gate in (_abi.HYQ_RZZ, _abi.HYQ_ECR):
        return C_RZZ_ECR
    if gate == _abi.HYQ_PAULI_ROT:
        return C_PAULI
    if gate in (_abi.HYQ_CX, _abi.HYQ_CZ, _abi.HYQ_SWAP):
        return C_CX
    return C_PARAM


def _geometry(snap: Snapshot, show_params: bool, show_idle: bool, max_cols: Optional[int], title: Optional[str]):
    """Primitive list [(kind, ...)] in pixel coordinates (y down) plus the canvas size."""
    if max_cols is not None and (isinstance(max_cols, bool) or not isinstance(max_cols, int) or max_cols < 1):
        raise ValueError("max_cols must be a positive int or None")
    grid = _Grid(snap, _check_flag("show_params", show_params), _check_flag("show_idle", show_idle))
    ncols = grid.ncols if max_cols is None else min(grid.ncols, max_cols)
    colw = [46.0] * ncols
    for p in grid.placed:
        if p.col < ncols:
            for c in p.cells:
                w = _box_w(c.text) if c.role == "box" else 30.0
                colw[p.col] = max(colw[p.col], w + 18.0)
    if grid.barrier is not None and grid.barrier < ncols:
        colw[grid.barrier] = 24.0
    title = title if title is not None else (getattr(snap, "label", "") or None)
    top = 34.0 if title else 14.0
    lw = _CHAR_W * max([len(s) for s in grid.labels] + [1]) + 16.0
    xs, x = [], lw + 10.0
    for w in colw:
        xs.append(x + w / 2)
        x += w
    truncated = grid.ncols - ncols
    W = x + (90.0 if truncated else 16.0)
    H = top + _ROW_H * max(grid.nrows, 1) + 8.0
    y = [top + _ROW_H * (r + 0.5) for r in range(grid.nrows)]
    P: list = []
    if title:
        P.append(("text", 8.0, 18.0, title, 13.0, "#000000", "start", True))
    for r in range(grid.nrows):
        P.append(("line", lw, y[r], W - 8.0, y[r], C_WIRE, 1.2, False))
        P.append(("text", lw - 6.0, y[r], grid.labels[r], 12.0, "#000000", "end", False))
    if grid.barrier is not None and grid.barrier < ncols:
        bx = xs[grid.barrier]
        P.append(("line", bx, top + 4.0, bx, H - 8.0, "#999999", 1.2, True))
        P.append(("text", bx, top - 2.0, "tail", 9.0, "#666666", "middle", False))
    for p in grid.placed:
        if p.col >= ncols:
            continue
        cx = xs[p.col]
        line_c = C_PAULI if p.gate == _abi.HYQ_PAULI_ROT else (C_RZZ_ECR if p.gate in (_abi.HYQ_RZZ, _abi.HYQ_ECR)
                                                               else C_DARK)
        if p.hi > p.lo:
            P.append(("line", cx, y[p.lo], cx, y[p.hi], line_c, 2.0, False))
        for c in p.cells:
            cy = y[c.row]
            half = (_box_w(c.text) if c.role == "box" else 22.0) / 2
            if c.role == "box":
                folded = "F" in c.badges
                P.append(("rect", cx - half, cy - 14.0, 2 * half, 28.0, _fill(p.gate),
                          C_FOLD if folded else None, 3.0 if folded else 0.0, 4.0))
                P.append(("text", cx, cy, c.text, 12.0, "#FFFFFF", "middle", False))
            elif c.role == "ctrl":
                P.append(("circle", cx, cy, 5.5, C_DARK, C_FOLD if "F" in c.badges else None, 2.5))
            elif c.role == "target":
                P.append(("circle", cx, cy, 11.0, C_CX, C_FOLD if "F" in c.badges else C_DARK, 2.5))
                P.append(("line", cx - 7.0, cy, cx + 7.0, cy, "#FFFFFF", 2.0, False))
                P.append(("line", cx, cy - 7.0, cx, cy + 7.0, "#FFFFFF", 2.0, False))
            else:  # swap
                col = C_FOLD if "F" in c.badges else C_DARK
                P.append(("line", cx - 7.0, cy - 7.0, cx + 7.0, cy + 7.0, col, 2.5, False))
                P.append(("line", cx - 7.0, cy + 7.0, cx + 7.0, cy - 7.0, col, 2.5, False))
            if "T" in c.badges:
                P.append(("rect", cx - half - 5.0, cy - 19.0, 11.0, 11.0, C_DARK, None, 0.0, 2.0))
                P.append(("text", cx - half + 0.5, cy - 13.5, "T", 8.0, "#FFFFFF", "middle", True))
            if "DD" in c.badges:
                P.append(("rect", cx + half - 12.0, cy - 19.0, 17.0, 11.0, C_DD, None, 0.0, 2.0))
                P.append(("text", cx + half - 3.5, cy - 13.5, "DD", 7.0, C_DARK, "middle", True))
            if c.idle > 0.0:
                P.append(("text", cx - colw[p.col] / 2 + 2.0, cy - 17.0, _fmt_us(c.idle) + "µs", 8.0, "#666666",
                          "start", False))
    if truncated:
        P.append(("text", x + 8.0, top + 10.0, "… +%d cols" % truncated, 11.0, "#666666", "start", False))
    return P, W, H


def _xml(s: str) -> str:
    return escape(s, {'"': "&quot;", "'": "&apos;"})


def draw_svg(snap: Snapshot, *, show_params: bool = True, show_idle: bool = False, max_cols: Optional[int] = None,
             title: Optional[str] = None) -> str:
    """Self-contained SVG document (all text XML-escaped)."""
    P, W, H = _geometry(snap, show_params, show_idle, max_cols, title)
    out = ['<svg xmlns="http://www.w3.org/2000/svg" width="%.0f" height="%.0f" viewBox="0 0 %.1f %.1f" '
           'font-family="monospace">' % (W, H, W, H), '<rect width="100%" height="100%" fill="#FFFFFF"/>']
    for p in P:
        k = p[0]
        if k == "line":
            _, x1, y1, x2, y2, col, w, dash = p
            out.append('<line x1="%.1f" y1="%.1f" x2="%.1f" y2="%.1f" stroke="%s" stroke-width="%.1f"%s/>'
                       % (x1, y1, x2, y2, col, w, ' stroke-dasharray="4,3"' if dash else ""))
        elif k == "rect":
            _, x, y, w, h, fill, stroke, sw, rx = p
            st = ' stroke="%s" stroke-width="%.1f"' % (stroke, sw) if stroke else ""
            out.append('<rect x="%.1f" y="%.1f" width="%.1f" height="%.1f" rx="%.1f" fill="%s"%s/>'
                       % (x, y, w, h, rx, fill, st))
        elif k == "circle":
            _, cx, cy, r, fill, stroke, sw = p
            st = ' stroke="%s" stroke-width="%.1f"' % (stroke, sw) if stroke else ""
            out.append('<circle cx="%.1f" cy="%.1f" r="%.1f" fill="%s"%s/>' % (cx, cy, r, fill, st))
        else:
            _, x, y, s, size, col, anchor, bold = p
            out.append('<text x="%.1f" y="%.1f" font-size="%.1f" fill="%s" text-anchor="%s" '
                       'dominant-baseline="central"%s>%s</text>'
                       % (x, y, size, col, anchor, ' font-weight="bold"' if bold else "", _xml(s)))
    out.append("</svg>")
    return "\n".join(out)


def draw_mpl(snap: Snapshot, *, ax=None, figsize=None, show_params: bool = True, show_idle: bool = False,
             max_cols: Optional[int] = None, title: Optional[str] = None):
    """Matplotlib rendering of the same geometry as draw_svg. Returns (fig, ax) when ax is None, else ax."""
    try:
        import matplotlib.patches as mpatches
        import matplotlib.pyplot as plt
    except ImportError as exc:  # matplotlib is optional: the text and SVG tiers never need it
        raise ImportError("draw_mpl() requires matplotlib (pip install matplotlib); "
                          "draw_text() and draw_svg() work without it") from exc
    P, W, H = _geometry(snap, show_params, show_idle, max_cols, title)
    fig = None
    if ax is None:
        fig, ax = plt.subplots(figsize=figsize or (W / 96.0, H / 96.0), dpi=96)
    ax.set_xlim(0, W)
    ax.set_ylim(H, 0)
    ax.set_aspect("equal")
    ax.axis("off")
    ha = {"start": "left", "middle": "center", "end": "right"}
    for z, p in enumerate(P):
        k = p[0]
        if k == "line":
            _, x1, y1, x2, y2, col, w, dash = p
            ax.plot([x1, x2], [y1, y2], color=col, lw=w * 0.75, ls="--" if dash else "-", zorder=z)
        elif k == "rect":
            _, x, y, w, h, fill, stroke, sw, _rx = p
            ax.add_patch(mpatches.Rectangle((x, y), w, h, facecolor=fill, edgecolor=stroke or "none",
                                            linewidth=sw * 0.75, zorder=z))
        elif k == "circle":
            _, cx, cy, r, fill, stroke, sw = p
            ax.add_patch(mpatches.Circle((cx, cy), r, facecolor=fill, edgecolor=stroke or "none",
                                         linewidth=sw * 0.75, zorder=z))
        else:
            _, x, y, s, size, col, anchor, bold = p
            ax.text(x, y, s, fontsize=size * 0.75, color=col, ha=ha[anchor], va="center", family="monospace",
                    fontweight="bold" if bold else "normal", zorder=z)
    return (fig, ax) if fig is not None else ax


# ================================================================== dispatch
class SvgDrawing:
    """Jupyter shows `_repr_svg_()`; a terminal repr falls back to the text diagram."""

    def __init__(self, svg: str, text: str):
        self.svg, self.text = svg, text

    def _repr_svg_(self) -> str:
        return self.svg

    def __repr__(self) -> str:
        return self.text

    __str__ = __repr__


def _in_ipython() -> bool:
    ip = sys.modules.get("IPython")
    try:
        return ip is not None and ip.get_ipython() is not None
    except Exception:  # noqa: BLE001 - a half-initialised IPython is treated as absent
        return False


_TEXT_KW = {"fold_width", "show_params", "show_idle"}
_SVG_KW = {"show_params", "show_idle", "max_cols", "title"}


def draw(snap: Snapshot, output: str = "auto", **kw):
    """output: 'text' (str), 'svg' (str), 'mpl' ((fig, ax) or ax), or 'auto' (an SvgDrawing inside IPython /
    Jupyter, else the text diagram)."""
    if output == "text":
        return draw_text(snap, **kw)
    if output == "svg":
        return draw_svg(snap, **kw)
    if output == "mpl":
        return draw_mpl(snap, **kw)
    if output != "auto":
        raise ValueError("output must be 'auto', 'text', 'svg' or 'mpl', got %r" % (output,))
    bad = set(kw) - (_TEXT_KW | _SVG_KW)
    if bad:
        raise TypeError("unknown draw option(s): %s" % ", ".join(sorted(bad)))
    text = draw_text(snap, **{k: v for k, v in kw.items() if k in _TEXT_KW})
    if _in_ipython():
        return SvgDrawing(draw_svg(snap, **{k: v for k, v in kw.items() if k in _SVG_KW}), text)
    return text


class _DrawModule(types.ModuleType):
    """`hyq.draw` is this module AND callable: `hyq.draw(snap, ...)` is `hyq.draw.draw(snap, ...)`, while
    `import hyq.draw as hd; hd.CircuitSnapshot` keeps working (no function shadows the submodule)."""

    def __call__(self, snap: Snapshot, output: str = "auto", **kw):
        return draw(snap, output, **kw)


sys.modules[__name__].__class__ = _DrawModule
