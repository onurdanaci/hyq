"""SDK-neutral circuit IR for cloud providers (r023a, wiki/10 Gap A): exact lowering, OpenQASM 3, layout guard.

A request item (logical `hyq_circuit` + bound theta + parameter-free tail) or a compiled `NativeSnapshot` becomes a
`TranslatedCircuit`: a flat tuple of `IROp` with every angle bound to a finite float. No regex-patched QASM strings
are ever produced: `emit_qasm3` and the provider adapters render the IR directly.

Exact lowering (gate conventions of include/hyq/core.h, matched by core/src/ref_sim.c):
  PAULI_ROT(a; x, z) = exp(-i a/2 P): weight 0 -> nothing; weight 1 -> RX / RY / RZ; Z_q0 Z_q1 -> RZZ (keep_rzz);
                       otherwise basis change (X: H; Y: SDG, H), CX parity ladder, RZ(a) on the top qubit, ladder back,
                       basis change back (X: H; Y: H, S).
  PRX(a0, a1)        = RZ(a1) RX(a0) RZ(-a1)   -> time order RZ(-a1); RX(a0); RZ(a1)
  U3(a0, a1, a2)     = RZ(a1) RY(a0) RZ(a2)    -> time order RZ(a2); RY(a0); RZ(a1)
All three are exact including the global phase.
"""
from __future__ import annotations

import math
from dataclasses import dataclass
from typing import List, Optional, Sequence, Tuple

from .. import _abi
from ..draw import NANGLES, TWO_QUBIT_GATES, NativeSnapshot
from ..report import HyqError

G = _abi
NAMES = tuple(n.lower() for n in _abi.GATES)
ONE_QUBIT_GATES = frozenset(range(_abi.HYQ_H, _abi.HYQ_U3 + 1))
#: NativeSnapshot op_flags bits (device.h)
FLAG_TWIRLED, FLAG_DD, FLAG_FOLDED = 1, 2, 4
#: gates OpenQASM 3 stdgates.inc already defines (never redefined)
STDGATES = frozenset({"h", "x", "y", "z", "s", "sdg", "sx", "rx", "ry", "rz", "cx", "cz", "swap", "u3"})


@dataclass(frozen=True)
class IROp:
    gate: int
    name: str
    qubits: Tuple[int, ...]
    angles: Tuple[float, ...] = ()
    idle_before_us: Tuple[float, float] = (0.0, 0.0)
    flags: int = 0


@dataclass(frozen=True)
class TranslatedCircuit:
    nphysical: int
    nlogical: int
    ops: Tuple[IROp, ...]
    layout: Tuple[int, ...]
    two_qubit_gates: int
    fold: int = 1
    twirl_instance: int = 0

    @property
    def one_qubit_gates(self) -> int:
        return sum(1 for o in self.ops if len(o.qubits) == 1)


def _op(g: int, qubits, angles=(), idle=(0.0, 0.0), flags: int = 0) -> IROp:
    return IROp(g, NAMES[g], tuple(int(q) for q in qubits), tuple(float(a) for a in angles),
                (float(idle[0]), float(idle[1])), int(flags))


def _finite(v: float, what: str) -> float:
    if not math.isfinite(v):
        raise HyqError(_abi.HYQ_E_NUMERIC, "%s is not finite (%r): bound gate angle overflows binary64 (Trap #48)" % (what, v))
    return v


# ------------------------------------------------------------------ exact lowering
def lower_pauli_rot(alpha: float, x: int, z: int, keep_rzz: bool = True, idle=(0.0, 0.0), flags: int = 0) -> List[IROp]:
    """exp(-i alpha/2 P) for P = (x, z) masks (Y where both bits are set) as RX / RY / RZ / RZZ / H / S / SDG / CX."""
    if not isinstance(keep_rzz, bool):
        raise TypeError("keep_rzz must be a bool")
    supp = x | z
    if supp == 0:
        return []
    qs = [q for q in range(supp.bit_length()) if (supp >> q) & 1]
    kind = ["Y" if (x >> q) & 1 and (z >> q) & 1 else "X" if (x >> q) & 1 else "Z" for q in qs]
    if len(qs) == 1:
        g = {"X": G.HYQ_RX, "Y": G.HYQ_RY, "Z": G.HYQ_RZ}[kind[0]]
        return [_op(g, qs, (alpha,), idle, flags)]
    if len(qs) == 2 and keep_rzz and kind == ["Z", "Z"]:
        return [_op(G.HYQ_RZZ, qs, (alpha,), idle, flags)]
    out: List[IROp] = []
    for q, k in zip(qs, kind):
        if k == "X":
            out.append(_op(G.HYQ_H, (q,)))
        elif k == "Y":
            out += [_op(G.HYQ_SDG, (q,)), _op(G.HYQ_H, (q,))]
    ladder = [_op(G.HYQ_CX, (qs[i], qs[i + 1])) for i in range(len(qs) - 1)]
    out += ladder + [_op(G.HYQ_RZ, (qs[-1],), (alpha,), idle, flags)] + ladder[::-1]
    for q, k in zip(qs, kind):
        if k == "X":
            out.append(_op(G.HYQ_H, (q,)))
        elif k == "Y":
            out += [_op(G.HYQ_H, (q,)), _op(G.HYQ_S, (q,))]
    return out


def _lower(g: int, qubits, angles, idle, flags, keep_rzz: bool, x: int = 0, z: int = 0) -> List[IROp]:
    if g == G.HYQ_PAULI_ROT:
        return lower_pauli_rot(angles[0], x, z, keep_rzz, idle, flags)
    if g == G.HYQ_PRX:
        a0, a1 = angles
        q = qubits[0]
        return [_op(G.HYQ_RZ, (q,), (-a1,), idle, flags), _op(G.HYQ_RX, (q,), (a0,), (0.0, 0.0), flags),
                _op(G.HYQ_RZ, (q,), (a1,), (0.0, 0.0), flags)]
    if g == G.HYQ_U3:
        a0, a1, a2 = angles
        q = qubits[0]
        return [_op(G.HYQ_RZ, (q,), (a2,), idle, flags), _op(G.HYQ_RY, (q,), (a0,), (0.0, 0.0), flags),
                _op(G.HYQ_RZ, (q,), (a1,), (0.0, 0.0), flags)]
    return [_op(g, qubits, angles, idle, flags)]


# ------------------------------------------------------------------ translation
def _theta_list(theta, nparams: int) -> Optional[List[float]]:
    if nparams == 0:
        return None
    if theta is None:
        raise HyqError(_abi.HYQ_E_ARG, "theta is required: the circuit has nparams = %d" % nparams)
    if hasattr(theta, "contents") or type(theta).__name__.startswith("LP_"):  # ctypes POINTER(c_double)
        if not theta:
            raise HyqError(_abi.HYQ_E_ARG, "NULL theta for nparams = %d" % nparams)
        vals = [float(theta[i]) for i in range(nparams)]
    else:
        vals = [_abi.check_float("theta[%d]" % i, v) for i, v in enumerate(theta)]
        if len(vals) != nparams:
            raise HyqError(_abi.HYQ_E_ARG, "theta has %d values, the circuit needs nparams = %d" % (len(vals), nparams))
    for i, v in enumerate(vals):
        if not math.isfinite(v):
            raise HyqError(_abi.HYQ_E_ARG, "theta[%d] must be finite, got %r" % (i, v))
    return vals


def _cptr(c):
    from ..backends import _circuit_ptr  # local import keeps the module import graph acyclic
    pins: list = []
    p = _circuit_ptr(c, pins)
    return p, pins


def _logical_ops(cp, theta, nq: int, what: str, keep_rzz: bool, lower: bool) -> List[IROp]:
    c = cp.contents
    out: List[IROp] = []
    for i in range(int(c.nops)):
        op = c.ops[i]
        g = int(op.gate)
        if not 0 <= g <= G.HYQ_PAULI_ROT:
            raise HyqError(_abi.HYQ_E_ARG, "%s op %d: unknown gate %d" % (what, i, g))
        q0, q1 = int(op.q[0]), int(op.q[1])
        if g == G.HYQ_PAULI_ROT:
            x, z = int(op.x), int(op.z)
            if (x | z) == 0 or nq >= 64 or (x | z) >> nq:  # Trap #19: never mask out-of-range bits
                raise HyqError(_abi.HYQ_E_ARG, "%s op %d: PAULI_ROT support 0x%x out of range for %d qubits" % (what, i, x | z, nq))
            qubits: Tuple[int, ...] = ()
        else:
            x = z = 0
            if not 0 <= q0 < nq:
                raise HyqError(_abi.HYQ_E_ARG, "%s op %d (%s): qubit %d outside [0, %d)" % (what, i, NAMES[g], q0, nq))
            if g in TWO_QUBIT_GATES:
                if not 0 <= q1 < nq or q1 == q0:
                    raise HyqError(_abi.HYQ_E_ARG, "%s op %d (%s): bad second qubit %d" % (what, i, NAMES[g], q1))
                qubits = (q0, q1)
            else:
                qubits = (q0,)
        angles = []
        for k in range(NANGLES[g]):  # Trap #39: the arity table decides which slots are angles
            a = op.a[k]
            if a.param >= 0:
                if theta is None or a.param >= len(theta):
                    raise HyqError(_abi.HYQ_E_ARG, "%s op %d angle %d refers to theta[%d] outside nparams" % (what, i, k, a.param))
                v = a.scale * theta[a.param] + a.shift
            else:
                v = a.shift
            angles.append(_finite(v, "%s op %d (%s) angle %d" % (what, i, NAMES[g], k)))
        if lower:
            out += _lower(g, qubits, angles, (0.0, 0.0), 0, keep_rzz, x, z)
        elif g == G.HYQ_PAULI_ROT:
            raise HyqError(_abi.HYQ_E_UNSUPPORTED, "PAULI_ROT needs lower=True (no provider accepts it natively)")
        else:
            out.append(_op(g, qubits, angles))
    return out


def check_readout_layout(layout: Sequence[int], nlogical: int, nphysical: int) -> Tuple[int, ...]:
    """len(layout) == nlogical and injective physical indices in [0, nphysical) (wiki/10 Gap A, Trap #42)."""
    lay = tuple(_abi.check_int("layout[%d]" % i, v, 0, 2 ** 31 - 1) for i, v in enumerate(layout))
    if len(lay) != nlogical:
        raise HyqError(_abi.HYQ_E_ARG, "layout has %d entries for %d logical qubits" % (len(lay), nlogical))
    if any(p >= nphysical for p in lay):
        raise HyqError(_abi.HYQ_E_ARG, "layout %r has a physical qubit >= nphysical = %d" % (lay, nphysical))
    if len(set(lay)) != len(lay):
        raise HyqError(_abi.HYQ_E_ARG, "layout %r is not injective" % (lay,))
    return lay


def translate_item(circuit, theta=None, tail=None, *, fold: int = 1, twirl_instance: int = 0, layout=None,
                   nphysical: Optional[int] = None, lower: bool = True, keep_rzz: bool = True) -> TranslatedCircuit:
    """IR of one request item. `circuit` is a NativeSnapshot (physical, compiled: `tail` must be None, its own
    layout / fold / twirl_instance are used) or a logical circuit (hyq Circuit, OwnedCircuit, CircuitSnapshot or
    POINTER(HyqCircuit)) placed on `nphysical` wires via `layout` (default identity)."""
    for name, v in (("lower", lower), ("keep_rzz", keep_rzz)):
        if not isinstance(v, bool):
            raise TypeError("%s must be a bool" % name)
    if isinstance(circuit, NativeSnapshot):
        if tail is not None:
            raise HyqError(_abi.HYQ_E_ARG, "a NativeSnapshot already contains its compiled tail")
        th = _theta_list(theta if theta is not None else circuit.theta, circuit.nparams)
        ops: List[IROp] = []
        npy = circuit.nphysical
        for i, o in enumerate(circuit.ops):
            g = o.gate
            if not 0 <= g <= G.HYQ_PAULI_ROT or any(not 0 <= q < npy for q in o.qubits):
                raise HyqError(_abi.HYQ_E_ARG, "native op %d: bad gate %d or qubits %r for %d wires" % (i, g, o.qubits, npy))
            if g in TWO_QUBIT_GATES and (len(o.qubits) != 2 or o.qubits[0] == o.qubits[1]):
                raise HyqError(_abi.HYQ_E_ARG, "native op %d (%s): bad qubit pair %r" % (i, NAMES[g], o.qubits))
            if len(o.angles) != NANGLES[g]:
                raise HyqError(_abi.HYQ_E_ARG, "native op %d (%s): %d angles, arity %d" % (i, NAMES[g], len(o.angles), NANGLES[g]))
            angles = []
            for k, a in enumerate(o.angles):
                v = a.off
                for idx, coef in a.terms:
                    if th is None or not 0 <= idx < len(th):
                        raise HyqError(_abi.HYQ_E_ARG, "native op %d angle %d refers to theta[%d]" % (i, k, idx))
                    v += coef * th[idx]
                angles.append(_finite(v, "native op %d (%s) angle %d" % (i, NAMES[g], k)))
            if g == G.HYQ_PAULI_ROT:
                raise HyqError(_abi.HYQ_E_UNSUPPORTED, "native circuit contains PAULI_ROT (compile.h forbids it)")
            if lower:
                ops += _lower(g, o.qubits, angles, o.idle_before, o.op_flags, keep_rzz)
            else:
                ops.append(_op(g, o.qubits, angles, o.idle_before, o.op_flags))
        lay = check_readout_layout(circuit.layout or tuple(range(circuit.nlogical)), circuit.nlogical, npy)
        return TranslatedCircuit(npy, circuit.nlogical, tuple(ops), lay, sum(len(o.qubits) == 2 for o in ops),
                                 circuit.fold, circuit.twirl_instance)
    cp, _pins = _cptr(circuit)
    c = cp.contents
    nq, npar = int(c.nqubits), int(c.nparams)
    if not 1 <= nq <= 62:
        raise HyqError(_abi.HYQ_E_ARG, "circuit nqubits = %d outside [1, 62]" % nq)
    th = _theta_list(theta, npar)
    ops = _logical_ops(cp, th, nq, "circuit", keep_rzz, lower)
    if tail is not None:
        tp, _tpins = _cptr(tail)
        if int(tp.contents.nparams) != 0:
            raise HyqError(_abi.HYQ_E_ARG, "tail must be parameter-free (core.h), it has nparams = %d" % int(tp.contents.nparams))
        if int(tp.contents.nqubits) != nq:
            raise HyqError(_abi.HYQ_E_ARG, "tail has %d qubits, circuit %d" % (int(tp.contents.nqubits), nq))
        ops += _logical_ops(tp, None, nq, "tail", keep_rzz, lower)
    npy = nq if nphysical is None else _abi.check_int("nphysical", nphysical, nq, 62)
    lay = check_readout_layout(tuple(range(nq)) if layout is None else layout, nq, npy)
    if layout is not None:
        ops = [IROp(o.gate, o.name, tuple(lay[q] for q in o.qubits), o.angles, o.idle_before_us, o.flags) for o in ops]
    return TranslatedCircuit(npy, nq, tuple(ops), lay, sum(len(o.qubits) == 2 for o in ops),
                             _abi.check_int("fold", fold, 1, 2 ** 31 - 1), _abi.check_int("twirl_instance", twirl_instance, 0, 2 ** 64 - 1))


# ------------------------------------------------------------------ OpenQASM 3
_DEFS = {
    "rzz": "gate rzz(t) a, b { cx a, b; rz(t) b; cx a, b; }",
    # ECR = RZX(pi/4) X_a RZX(-pi/4) (= Qiskit ECRGate = (X_a - Y_a X_b) / sqrt(2) up to global phase)
    "ecr": "gate ecr a, b { h b; cx a, b; rz(pi/4) b; cx a, b; h b; x a; h b; cx a, b; rz(-pi/4) b; cx a, b; h b; }",
    "prx": "gate prx(t, f) a { rz(-f) a; rx(t) a; rz(f) a; }",
}


def fmt_angle(v: float) -> str:
    """Shortest round-trip decimal (bit-exact on re-parse)."""
    return repr(float(v))


def emit_qasm3(ir: TranslatedCircuit, *, include_measurements: bool = True, delay_mode: str = "dt",
               dt_us: float = 0.000222, stdgates: bool = True, native_gates: Sequence[str] = (),
               physical_names: bool = False, gate_names: Optional[dict] = None) -> str:
    """OpenQASM 3 for the IR. Never redefines a stdgates.inc gate; defines rzz / ecr / prx only when used and not in
    `native_gates`. delay_mode: "dt" (delay[<int>dt], round(us / dt_us), skipped when 0), "ns" (delay[<int>ns]) or
    "none". gate_names renames IR gates for a dialect (e.g. {"cx": "cnot", "sdg": "si", "sx": "v"}; a renamed gate
    counts as native). Terminal measurement maps c[l] <- physical wire layout[l] (bitstrings stay in logical order); omit it for
    Estimator-style APIs. physical_names writes $p instead of q[p] (e.g. Braket verbatim boxes)."""
    for name, v in (("include_measurements", include_measurements), ("stdgates", stdgates),
                    ("physical_names", physical_names)):
        if not isinstance(v, bool):
            raise TypeError("%s must be a bool" % name)
    if delay_mode not in ("dt", "ns", "none"):
        raise ValueError("delay_mode must be 'dt', 'ns' or 'none', got %r" % (delay_mode,))
    dt = _abi.check_float("dt_us", dt_us)
    if not (dt > 0.0 and math.isfinite(dt)):
        raise ValueError("dt_us must be finite and > 0")
    rename = dict(gate_names or {})
    native = frozenset(n.lower() for n in native_gates) | frozenset(rename)
    used = sorted({o.name for o in ir.ops})
    if "pauli_rot" in used:
        raise HyqError(_abi.HYQ_E_UNSUPPORTED, "PAULI_ROT cannot be emitted: translate with lower=True")
    lines = ["OPENQASM 3.0;"]
    if stdgates:
        lines.append('include "stdgates.inc";')
    for n in used:
        if n in native or (stdgates and n in STDGATES):
            continue
        if n not in _DEFS or (not stdgates and n != "prx"):
            raise HyqError(_abi.HYQ_E_UNSUPPORTED, "gate %r needs stdgates.inc or must be listed in native_gates" % n)
        lines.append(_DEFS[n])

    def w(p: int) -> str:
        return "$%d" % p if physical_names else "q[%d]" % p

    if not physical_names:
        lines.append("qubit[%d] q;" % ir.nphysical)
    if include_measurements:
        lines.append("bit[%d] c;" % ir.nlogical)
    for o in ir.ops:
        if delay_mode != "none":
            for k, q in enumerate(o.qubits):
                us = o.idle_before_us[k] if k < 2 else 0.0
                if us > 0.0:
                    if delay_mode == "dt":
                        n = int(round(us / dt))
                        if n > 0:
                            lines.append("delay[%ddt] %s;" % (n, w(q)))
                    else:
                        n = int(round(us * 1000.0))
                        if n > 0:
                            lines.append("delay[%dns] %s;" % (n, w(q)))
        args = "(%s)" % ", ".join(fmt_angle(a) for a in o.angles) if o.angles else ""
        lines.append("%s%s %s;" % (rename.get(o.name, o.name), args, ", ".join(w(q) for q in o.qubits)))
    if include_measurements:
        for l, p in enumerate(ir.layout):
            lines.append("c[%d] = measure %s;" % (l, w(p)))
    return "\n".join(lines) + "\n"


# ------------------------------------------------------------------ readout calibration on the right wires
def _readout_tables(cal) -> Tuple[List[float], List[float]]:
    if isinstance(cal, (tuple, list)) and len(cal) == 2:
        return [float(v) for v in cal[0]], [float(v) for v in cal[1]]
    if isinstance(cal, dict):
        return [float(v) for v in cal["ro_u"]], [float(v) for v in cal["ro_d"]]
    if hasattr(cal, "hardware") and hasattr(cal.hardware, "table"):  # CalBundle
        h = cal.hardware
        return list(h.table("ro_u")), list(h.table("ro_d"))
    if hasattr(cal, "struct") and hasattr(cal, "nqubits"):  # Hardware
        s, n = cal.struct, int(cal.nqubits)
        return [float(s.ro_u[i]) for i in range(n)], [float(s.ro_d[i]) for i in range(n)]
    raise TypeError("cal_bundle must be a CalBundle, Hardware, hardware.json dict or (ro_u, ro_d) pair")


def slice_physical_readout(cal_bundle, layout: Sequence[int]) -> Tuple[List[float], List[float]]:
    """Per-LOGICAL-qubit readout errors: ro[l] = physical ro[layout[l]] (never the first nlogical entries)."""
    ro_u, ro_d = _readout_tables(cal_bundle)
    if len(ro_u) != len(ro_d):
        raise HyqError(_abi.HYQ_E_CALIBRATION, "ro_u / ro_d lengths differ (%d vs %d)" % (len(ro_u), len(ro_d)))
    raw = tuple(layout)  # materialize once: a generator layout must not be consumed twice
    lay = check_readout_layout(raw, len(raw), len(ro_u))
    return [ro_u[p] for p in lay], [ro_d[p] for p in lay]


# ------------------------------------------------------------------ provider-native lowering
_P = math.pi


def lower_to_cx(ir: TranslatedCircuit, keep=("cz",)) -> TranslatedCircuit:
    """Rewrite RZZ / SWAP / ECR (and CZ unless kept) into CX + one-qubit gates, exactly up to global phase:
    RZZ(t) = CX; RZ(t)_b; CX.  SWAP = CX(a,b) CX(b,a) CX(a,b).  CZ = H_b CX H_b.
    ECR(a,b) = RZX(pi/4); X_a; RZX(-pi/4) with RZX(t) = H_b CX RZ(t)_b CX H_b."""
    keep = frozenset(keep)
    out: List[IROp] = []
    for o in ir.ops:
        if len(o.qubits) != 2 or o.name in keep or o.gate == G.HYQ_CX:
            out.append(o)
            continue
        a, b = o.qubits
        first = [True]

        def e(g, qs, angles=()):
            idle = o.idle_before_us if first[0] else (0.0, 0.0)
            first[0] = False
            out.append(_op(g, qs, angles, idle, o.flags))

        if o.gate == G.HYQ_RZZ:
            e(G.HYQ_CX, (a, b)); e(G.HYQ_RZ, (b,), o.angles); e(G.HYQ_CX, (a, b))
        elif o.gate == G.HYQ_SWAP:
            e(G.HYQ_CX, (a, b)); e(G.HYQ_CX, (b, a)); e(G.HYQ_CX, (a, b))
        elif o.gate == G.HYQ_CZ:
            e(G.HYQ_H, (b,)); e(G.HYQ_CX, (a, b)); e(G.HYQ_H, (b,))
        elif o.gate == G.HYQ_ECR:
            for t, mid in ((_P / 4, True), (-_P / 4, False)):
                e(G.HYQ_H, (b,)); e(G.HYQ_CX, (a, b)); e(G.HYQ_RZ, (b,), (t,)); e(G.HYQ_CX, (a, b)); e(G.HYQ_H, (b,))
                if mid:
                    e(G.HYQ_X, (a,))
        else:
            raise HyqError(_abi.HYQ_E_UNSUPPORTED, "lower_to_cx: unexpected two-qubit gate %s" % o.name)
    return TranslatedCircuit(ir.nphysical, ir.nlogical, tuple(out), ir.layout, sum(len(o.qubits) == 2 for o in out),
                             ir.fold, ir.twirl_instance)


def fold_two_qubit(ir: TranslatedCircuit, fold: int) -> TranslatedCircuit:
    """Local unitary folding G -> G (G^-1 G)^((fold-1)/2) of every two-qubit gate (odd fold >= 1; used only when no
    hyq Compiler folds natively). CX / CZ / SWAP / ECR are self-inverse, RZZ(t)^-1 = RZZ(-t). Nothing ever cancels the
    inserted pairs (no optimisation pass runs on the IR, Trap #12)."""
    f = _abi.check_int("fold", fold, 1, 2 ** 31 - 1)
    if f % 2 == 0:
        raise HyqError(_abi.HYQ_E_ARG, "fold must be odd, got %d" % f)
    if f == 1:
        return ir
    out: List[IROp] = []
    for o in ir.ops:
        out.append(o)
        if len(o.qubits) == 2:
            inv = IROp(o.gate, o.name, o.qubits, tuple(-a for a in o.angles), (0.0, 0.0), o.flags | FLAG_FOLDED)
            same = IROp(o.gate, o.name, o.qubits, o.angles, (0.0, 0.0), o.flags | FLAG_FOLDED)
            out += [inv, same] * ((f - 1) // 2)
    return TranslatedCircuit(ir.nphysical, ir.nlogical, tuple(out), ir.layout, sum(len(o.qubits) == 2 for o in out),
                             f, ir.twirl_instance)


@dataclass(frozen=True)
class NativeOp:
    """One provider-native instruction; angles in radians (renderers convert to turns where an API wants them)."""
    name: str
    qubits: Tuple[int, ...]
    params: Tuple[float, ...] = ()


@dataclass(frozen=True)
class NativeProgram:
    target: str
    nphysical: int
    nlogical: int
    ops: Tuple[NativeOp, ...]
    layout: Tuple[int, ...]

    @property
    def two_qubit_gates(self) -> int:
        return sum(1 for o in self.ops if len(o.qubits) == 2)


def _one_qubit_pieces(o: IROp) -> List[tuple]:
    """Exact (up to global phase) ("rz", t) / ("prx", theta, phi) pieces, time order."""
    g = o.gate
    a = o.angles
    if g == G.HYQ_RZ:
        return [("rz", a[0])]
    if g == G.HYQ_Z:
        return [("rz", _P)]
    if g == G.HYQ_S:
        return [("rz", _P / 2)]
    if g == G.HYQ_SDG:
        return [("rz", -_P / 2)]
    if g == G.HYQ_RX:
        return [("prx", a[0], 0.0)]
    if g == G.HYQ_RY:
        return [("prx", a[0], _P / 2)]
    if g == G.HYQ_X:
        return [("prx", _P, 0.0)]
    if g == G.HYQ_Y:
        return [("prx", _P, _P / 2)]
    if g == G.HYQ_SX:
        return [("prx", _P / 2, 0.0)]
    if g == G.HYQ_H:
        return [("rz", _P), ("prx", _P / 2, _P / 2)]
    if g == G.HYQ_PRX:
        return [("prx", a[0], a[1])]
    if g == G.HYQ_U3:
        return [("rz", a[2]), ("prx", a[0], _P / 2), ("rz", a[1])]
    raise HyqError(_abi.HYQ_E_UNSUPPORTED, "no one-qubit lowering for %s" % o.name)


def _canon_prx(theta: float, phi: float) -> Tuple[float, float]:
    """PRX(theta, phi) == PRX(theta', phi') up to global phase with theta' in [0, pi]."""
    t = math.fmod(theta, 2 * _P)
    if t < 0:
        t += 2 * _P
    if t > _P:
        t, phi = 2 * _P - t, phi + _P
    return t, math.remainder(phi, 2 * _P)


def lower_native(ir: TranslatedCircuit, target: str, *, tol: float = 1e-15) -> NativeProgram:
    """Provider-native program, exact up to global phase on the measured Z distribution (frames before Z readout are
    dropped). Targets:
      "prx_cz"  (IQM):      prx(theta, phi) + cz, virtual Z tracked as a phase frame: PRX(t, p) RZ(f) = RZ(f) PRX(t, p - f)
      "gpi_ms"  (IonQ):     gpi(phi) = PRX(pi, phi), gpi2(phi) = PRX(pi/2, phi), ms(p0, p1) = exp(-i pi/4 s(p0) s(p1)),
                            s(p) = cos p X + sin p Y; MS(p0, p1) (RZ(f0) RZ(f1)) = (RZ RZ) MS(p0 - f0, p1 - f1);
                            CX(c, t) = RY(pi/2)_c; MS(0, 0); RX(-pi/2)_c RX(-pi/2)_t; RY(-pi/2)_c
      "rx_rz_cz" (Rigetti): rx(+-pi/2, pi) + rz + cz (rz explicit, virtual on the device)
    A general PRX(t, p) becomes PRX(pi/2, p - pi/2); RZ(t); PRX(pi/2, p + pi/2) where only pi/2, pi pulses exist."""
    if target not in ("prx_cz", "gpi_ms", "rx_rz_cz"):
        raise ValueError("target must be 'prx_cz', 'gpi_ms' or 'rx_rz_cz', got %r" % (target,))
    keep = ("cz",) if target != "gpi_ms" else ()
    base = lower_to_cx(ir, keep=keep)
    frame = [0.0] * ir.nphysical
    out: List[NativeOp] = []

    def near(x: float, y: float) -> bool:
        return abs(math.remainder(x - y, 2 * _P)) <= tol

    def prx(q: int, theta: float, phi: float) -> None:
        t, p = _canon_prx(theta, phi)
        if t <= tol:
            return
        if target == "prx_cz":
            out.append(NativeOp("prx", (q,), (t, math.remainder(p - frame[q], 2 * _P))))
            return
        if near(t, _P / 2) or near(t, _P):
            if target == "gpi_ms":
                out.append(NativeOp("gpi2" if near(t, _P / 2) else "gpi", (q,), (math.remainder(p - frame[q], 2 * _P),)))
            else:  # explicit rz: rz(-p); rx(t); rz(p)
                out.extend([NativeOp("rz", (q,), (math.remainder(-p, 2 * _P),)), NativeOp("rx", (q,), (_P / 2 if near(t, _P / 2) else _P,)),
                        NativeOp("rz", (q,), (math.remainder(p, 2 * _P),))])
            return
        prx(q, _P / 2, p - _P / 2)
        rz(q, t)
        prx(q, _P / 2, p + _P / 2)

    def rz(q: int, t: float) -> None:
        if target == "rx_rz_cz":
            out.append(NativeOp("rz", (q,), (math.remainder(t, 2 * _P),)))
        else:
            frame[q] += t

    for o in base.ops:
        if len(o.qubits) == 1:
            q = o.qubits[0]
            for piece in _one_qubit_pieces(o):
                if piece[0] == "rz":
                    rz(q, piece[1])
                else:
                    prx(q, piece[1], piece[2])
        elif o.name == "cz":
            out.append(NativeOp("cz", o.qubits))
        elif o.gate == G.HYQ_CX:
            c, t = o.qubits
            if target == "gpi_ms":
                prx(c, _P / 2, _P / 2)
                out.append(NativeOp("ms", (c, t), (math.remainder(-frame[c], 2 * _P), math.remainder(-frame[t], 2 * _P))))
                prx(c, _P / 2, _P)
                prx(t, _P / 2, _P)
                prx(c, _P / 2, -_P / 2)
            else:  # CX = H_t CZ H_t
                for piece in _one_qubit_pieces(_op(G.HYQ_H, (t,))):
                    rz(t, piece[1]) if piece[0] == "rz" else prx(t, piece[1], piece[2])
                out.append(NativeOp("cz", (c, t)))
                for piece in _one_qubit_pieces(_op(G.HYQ_H, (t,))):
                    rz(t, piece[1]) if piece[0] == "rz" else prx(t, piece[1], piece[2])
        else:
            raise HyqError(_abi.HYQ_E_UNSUPPORTED, "lower_native: unexpected %s after lower_to_cx" % o.name)
    return NativeProgram(target, ir.nphysical, ir.nlogical, tuple(out), ir.layout)


def logical_key(physical_bits: int, layout: Sequence[int]) -> int:
    """Physical measurement word (bit p = wire p) -> logical bitstring (bit l = layout[l])."""
    k = 0
    for l, p in enumerate(layout):
        k |= ((physical_bits >> p) & 1) << l
    return k
