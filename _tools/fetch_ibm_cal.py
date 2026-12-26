#!/usr/bin/env python3
"""Fetch daily IBM Quantum calibration data (Heron CZ or Eagle ECR) or generate a synthetic reference snapshot.

Usage from workspace root:
    python3 _tools/fetch_ibm_cal.py --device ibm_torino
    python3 _tools/fetch_ibm_cal.py --device ibm_brisbane
    python3 _tools/fetch_ibm_cal.py --preset heron-14q
    python3 _tools/fetch_ibm_cal.py --preset eagle-14q
    python3 _tools/fetch_ibm_cal.py --offline-json /path/to/backend_properties.json --device ibm_torino
    python3 _tools/fetch_ibm_cal.py --offline-json /path/to/target.json --device ibm_torino --out-dir /tmp/cal

Large chips: a connected low-error subgraph of --max-qubits qubits is selected greedily by 2Q error (never the
first n qubit indices); faulty / uncalibrated qubits and edges are excluded; the chosen device qubits are recorded
as fetch_meta.json "physical_qubit_map" (compiled wire i -> device qubit) next to hardware.json, whose schema is
strict. T2star is written only when the device reports it (never copied from T2); fetch_meta.json records
"t2star_measured". Offline JSON is auto-detected: IBM BackendProperties.to_dict() ("qubits" + "gates") or the
hyq Qiskit-Target dump ("schema": "hyq-qiskit-target-v1", see target_to_dict). On Heron targets rzz / rx entries
with "error": null are skipped when cz / ecr / cx and sx calibrate the same pair / wire (Trap #47).

Never reads or writes credentials on disk; live mode uses IBM_QUANTUM_TOKEN / QISKIT_IBM_TOKEN from env.
"""
import argparse
import datetime as dt
import json
import math
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# Core.h gate bit indices: HYQ_X=1, HYQ_SX=6, HYQ_RZ=9, HYQ_PRX=10, HYQ_U3=11, HYQ_CX=12, HYQ_CZ=13, HYQ_ECR=14, HYQ_RZZ=16
GATE_BITS = {"X": 1, "SX": 6, "RZ": 9, "PRX": 10, "U3": 11, "CX": 12, "CZ": 13, "ECR": 14, "RZZ": 16}


def mask_for(gates):
    m = 0
    for g in gates:
        m |= 1 << GATE_BITS[g]
    return m


def build_ourense_2019():
    """Published 5-qubit calibration from Blank et al. (arXiv:1909.02611v2), Suppl. Table I (2019-09-29 11:48:14 UTC).
    Note: Q1 and Q4 have reported 1Q error below the T1/T2 relaxation floor (requires HYQ_CP_CLIP_AER or RESCALE_TIME)."""
    native_gates = ["RZ", "SX", "X", "U3", "CX"]
    ro = [0.0180, 0.0180, 0.0110, 0.0280, 0.0310]
    edges = [
        (0, 1, 0.005685, 0.235), (1, 0, 0.005685, 0.235),
        (1, 2, 0.007304, 0.391), (2, 1, 0.007304, 0.391),
        (1, 3, 0.011624, 0.576), (3, 1, 0.011624, 0.576),
        (3, 4, 0.006492, 0.270), (4, 3, 0.006492, 0.270),
    ]
    pairs = []
    for u, v, _, _ in edges:
        pairs.extend([u, v])
    return {
        "device_name": "ibmq_ourense",
        "calibration_timestamp": "2019-09-29T11:48:14Z",
        "native_gates": native_gates,
        "native_mask": mask_for(native_gates),
        "virtual_rz": 1,
        "temperature_k": 0.0,
        "freq_ghz": [4.8195, 4.8911, 4.7169, 4.7890, 5.0237],
        "nqubits": 5,
        "npairs": len(edges),
        "T1": [94.9785, 101.3888, 179.9652, 128.7045, 73.0632],
        "T2": [93.2334, 36.7808, 134.4074, 112.0798, 39.0842],
        "T2star": [93.2334, 36.7808, 134.4074, 112.0798, 39.0842],
        "eps1": [0.000318, 0.000376, 0.000290, 0.000305, 0.000337],
        "t1": [0.036, 0.036, 0.036, 0.036, 0.036],
        "ro_u": ro,
        "ro_d": ro,
        "pairs": pairs,
        "eps2": [e[2] for e in edges],
        "t2": [e[3] for e in edges],
    }


def build_preset(preset: str, date_str: str):
    n = 14
    is_heron = "heron" in preset
    native_gates = ["RZ", "SX", "X", "CZ", "RZZ"] if is_heron else ["RZ", "SX", "X", "ECR"]
    # Heavy-hex inspired 14-qubit connected subgraph (ring + 2 cross chords)
    undirected = [(i, i + 1) for i in range(n - 1)] + [(0, 7), (3, 10), (5, 12)]
    pairs = []
    eps2 = []
    t2_dur = []
    for k, (u, v) in enumerate(undirected):
        pairs.extend([u, v])
        eps2.append(round((0.0028 if is_heron else 0.0072) + 0.00015 * (k % 5), 6))
        t2_dur.append(0.068 if is_heron else 0.540)
        if not is_heron:  # ECR is directed; include reverse only where native or keep directed edge
            pass

    T1 = [round(185.0 + 9.0 * ((q * 3) % 7), 2) for q in range(n)]
    T2 = [round(min(1.65 * T1[q], 145.0 + 8.0 * ((q * 5) % 6)), 2) for q in range(n)]
    T2star = [round(0.62 * T2[q], 2) for q in range(n)]
    eps1 = [round((0.00024 if is_heron else 0.00032) + 0.00002 * (q % 4), 6) for q in range(n)]
    t1_dur = [0.032 if is_heron else 0.056 for _ in range(n)]
    ro_u = [round(0.008 + 0.001 * (q % 4), 4) for q in range(n)]
    ro_d = [round(0.012 + 0.001 * ((q + 1) % 4), 4) for q in range(n)]

    return {
        "device_name": f"synthetic_{preset.replace('-', '_')}",
        "calibration_timestamp": f"{date_str}T00:00:00Z",
        "native_gates": native_gates,
        "native_mask": mask_for(native_gates),
        "virtual_rz": 1,
        "temperature_k": 0.0,
        "freq_ghz": [round(4.75 + 0.04 * (q % 6), 4) for q in range(n)],
        "nqubits": n,
        "npairs": len(eps2),
        "T1": T1,
        "T2": T2,
        "T2star": T2star,
        "eps1": eps1,
        "t1": t1_dur,
        "ro_u": ro_u,
        "ro_d": ro_d,
        "pairs": pairs,
        "eps2": eps2,
        "t2": t2_dur,
    }


TARGET_SCHEMA = "hyq-qiskit-target-v1"
TWO_Q_PREFERENCE = ("CZ", "ECR", "CX", "RZZ")  # calibrated entangler kept per directed pair, best first


def _num(v):
    """float or None (null / NaN / non-numeric -> None)."""
    if v is None or isinstance(v, bool):
        return None
    try:
        f = float(v)
    except (TypeError, ValueError):
        return None
    return f if f == f and f not in (float("inf"), float("-inf")) else None


def _us(value, unit):
    v = _num(value)
    if v is None:
        return None
    return {"s": v * 1e6, "ms": v * 1e3, "us": v, "µs": v, "ns": v * 1e-3}.get(unit or "s", v)


def _ghz(value, unit):
    v = _num(value)
    if v is None:
        return None
    return {"Hz": v * 1e-9, "kHz": v * 1e-6, "MHz": v * 1e-3, "GHz": v}.get(unit or "GHz", v)


def _utc_timestamp_31(val=None):
    """UTC "YYYY-MM-DDTHH:MM:SSZ" (20 bytes: fits Hardware.calibration_timestamp, char[32] = <= 31 bytes).
    val: None (now), a datetime (naive = UTC) or an ISO-8601 string (a trailing Z is accepted)."""
    if val is None:
        d = dt.datetime.now(dt.timezone.utc)
    elif isinstance(val, dt.datetime):
        d = val
    elif isinstance(val, str):
        s = val.strip()
        if s.endswith("Z") or s.endswith("z"):
            s = s[:-1] + "+00:00"
        try:
            d = dt.datetime.fromisoformat(s)
        except ValueError:
            raise SystemExit("unparseable calibration timestamp %r" % (val,))
    else:
        raise SystemExit("calibration timestamp must be a string or datetime, got %s" % type(val).__name__)
    if d.tzinfo is None:
        d = d.replace(tzinfo=dt.timezone.utc)
    return d.astimezone(dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def _date_or_none(val):
    return None if val is None else _utc_timestamp_31(val)


def normalize_props(props_dict):
    """IBM BackendProperties dict -> {"n", "qubits": {q: {...}}, "gates": [(NAME, qubits, error, length_us)], "date"}."""
    qubits = {}
    for q, items in enumerate(props_dict["qubits"]):
        d = {"T1": None, "T2": None, "T2star": None, "ro_u": None, "ro_d": None, "ro": None, "freq": None, "operational": True}
        for it in items:
            name, unit, val = it.get("name"), it.get("unit"), it.get("value")
            if name == "T1":
                d["T1"] = _us(val, unit)
            elif name == "T2":
                d["T2"] = _us(val, unit)
            elif name in ("T2star", "T2*", "t2star"):
                d["T2star"] = _us(val, unit)
            elif name == "prob_meas1_prep0":
                d["ro_u"] = _num(val)
            elif name == "prob_meas0_prep1":
                d["ro_d"] = _num(val)
            elif name == "readout_error":
                d["ro"] = _num(val)
            elif name == "frequency":
                d["freq"] = _ghz(val, unit)
            elif name == "operational":
                d["operational"] = bool(_num(val)) if _num(val) is not None else True
        qubits[q] = d
    gates = []
    for g in props_dict.get("gates", []):
        err = length = None
        for prm in g.get("parameters", []):
            if prm.get("name") == "gate_error":
                err = _num(prm.get("value"))
            elif prm.get("name") == "gate_length":
                length = _us(prm.get("value"), prm.get("unit", "ns"))
            elif prm.get("name") == "operational" and _num(prm.get("value")) == 0:
                err = None
        gates.append((str(g.get("gate", "")).upper(), tuple(int(q) for q in g.get("qubits", [])), err, length))
    return {"n": len(qubits), "qubits": qubits, "gates": gates, "date": _date_or_none(props_dict.get("last_update_date"))}


def target_to_dict(target, backend_name=""):
    """Live qiskit Target -> the hyq-qiskit-target-v1 JSON dump read by normalize_target (durations s, freq Hz)."""
    qp = []
    for p in (target.qubit_properties or [None] * target.num_qubits):
        qp.append({"t1": getattr(p, "t1", None), "t2": getattr(p, "t2", None), "frequency": getattr(p, "frequency", None)})
    ops = {}
    for name in target.operation_names:
        entry = {}
        for qargs, props in (target[name] or {}).items():
            if qargs is None:
                continue
            entry[",".join(str(q) for q in qargs)] = {"error": getattr(props, "error", None) if props else None,
                                                      "duration": getattr(props, "duration", None) if props else None}
        ops[name] = entry
    return {"schema": TARGET_SCHEMA, "backend_name": backend_name, "num_qubits": target.num_qubits,
            "qubit_properties": qp, "operations": ops}


def normalize_target(td):
    """hyq-qiskit-target-v1 dict -> the normalize_props form. Target readout is symmetric (measure error)."""
    n = int(td["num_qubits"])
    qps = td.get("qubit_properties") or [{}] * n
    qubits = {}
    for q in range(n):
        p = qps[q] or {}
        qubits[q] = {"T1": _us(p.get("t1"), "s"), "T2": _us(p.get("t2"), "s"),
                     "T2star": _us(p.get("t2star"), "s") if p.get("t2star") is not None else None,
                     "ro_u": None, "ro_d": None, "ro": None, "freq": _ghz(p.get("frequency"), "Hz"), "operational": True}
    gates = []
    for name, entries in td.get("operations", {}).items():
        for key, props in (entries or {}).items():
            qs = tuple(int(x) for x in str(key).strip("()[] ").replace(" ", "").split(",") if x != "")
            props = props or {}
            if name == "measure" and len(qs) == 1:
                qubits[qs[0]]["ro"] = _num(props.get("error"))
                continue
            gates.append((name.upper(), qs, _num(props.get("error")), _us(props.get("duration"), "s")))
    return {"n": n, "qubits": qubits, "gates": gates, "date": _date_or_none(td.get("last_update_date"))}


def detect_schema(data):
    if isinstance(data, dict) and (data.get("schema") == TARGET_SCHEMA or ("operations" in data and "num_qubits" in data)):
        return "target"
    if isinstance(data, dict) and "qubits" in data and "gates" in data:
        return "properties"
    raise SystemExit("offline JSON is neither IBM BackendProperties (qubits + gates) nor %s" % TARGET_SCHEMA)


def _pos(v):
    return v is not None and isinstance(v, (int, float)) and not isinstance(v, bool) and math.isfinite(v) and v > 0


def calibrated_tables(norm, max_readout_error=0.2, max_1q_error=0.05, max_2q_error=0.1):
    """Per-qubit 1Q data and per-directed-pair best calibrated entangler; faulty / uncalibrated entries excluded."""
    q1 = {}
    for name, qs, err, length in norm["gates"]:
        if len(qs) == 1 and name in ("SX", "X", "RX"):
            cur = q1.get(qs[0])
            rank = {"SX": 0, "X": 1, "RX": 2}[name]
            if err is None or not (err >= 0.0):  # Trap #47: null (e.g. Heron rx) / negative error never counts
                continue
            if cur is None or rank < cur[0]:
                q1[qs[0]] = (rank, err, length)
    edges, offered = {}, set()
    for name, qs, err, length in norm["gates"]:
        if len(qs) != 2 or name not in TWO_Q_PREFERENCE:
            continue
        offered.add(name)
        if err is None or not (err >= 0.0) or qs[0] == qs[1]:  # rzz "error": null on Heron: cz carries it
            continue
        cur = edges.get(qs)
        rank = TWO_Q_PREFERENCE.index(name)
        if cur is None or rank < cur[0]:
            edges[qs] = (rank, name, err, length)
    bad_q, why = set(), {}
    for q, d in norm["qubits"].items():
        ro_u = d["ro_u"] if d["ro_u"] is not None else d["ro"]
        ro_d = d["ro_d"] if d["ro_d"] is not None else d["ro"]
        reason = None
        if not d["operational"]:
            reason = "not operational"
        elif not (_pos(d["T1"]) and _pos(d["T2"])):
            reason = "T1/T2 missing or not finite > 0"
        elif d["T2"] > 2.0 * d["T1"]:
            reason = "T2 = %g > 2 * T1 = %g (unphysical)" % (d["T2"], 2.0 * d["T1"])
        elif d.get("T2star") is not None and not (_pos(d["T2star"]) and d["T2star"] <= 2.0 * d["T1"]):
            reason = "T2star = %s invalid (must be finite, > 0, <= 2 * T1)" % d["T2star"]
        elif ro_u is None or ro_d is None or not (0.0 <= ro_u < 1.0 and 0.0 <= ro_d < 1.0) or ro_u + ro_d >= 1.0:
            reason = "readout error (%s, %s) invalid (each in [0, 1), sum < 1)" % (ro_u, ro_d)
        elif max(ro_u, ro_d) > max_readout_error:
            reason = "readout error %s > %g" % (max(ro_u, ro_d), max_readout_error)
        elif q not in q1 or q1[q][1] >= max_1q_error:
            reason = "1Q gate uncalibrated or error >= %g" % max_1q_error
        if reason:
            bad_q.add(q)
            why[q] = reason
    good_edges = {e: v for e, v in edges.items() if e[0] not in bad_q and e[1] not in bad_q and v[2] < max_2q_error}
    bad_edges = sorted(set(edges) - set(good_edges))
    return q1, good_edges, bad_q, why, bad_edges, offered


def select_connected_subgraph(n, good_edges, bad_qubits, k):
    """Greedy best-fidelity growth: seed on the lowest-error edge, then repeatedly add the frontier qubit joined by
    the lowest-error edge (ties: lower qubit index). Seeds are tried in error order until one component reaches k.
    Returns the sorted device qubits (wire i -> device qubit map[i]); asserts the induced subgraph is connected."""
    if k < 1:
        raise SystemExit("--max-qubits must be >= 1")
    und = {}
    for (u, v), val in good_edges.items():
        key = (min(u, v), max(u, v))
        und[key] = min(und.get(key, 1.0), val[2])
    adj = {}
    for (u, v), e in und.items():
        adj.setdefault(u, []).append((e, v))
        adj.setdefault(v, []).append((e, u))
    if k == 1:
        cands = sorted(q for q in range(n) if q not in bad_qubits)
        if not cands:
            raise SystemExit("no usable qubit")
        return [cands[0]]
    for e0, (u0, v0) in sorted((e, key) for key, e in und.items()):
        chosen = {u0, v0}
        while len(chosen) < k:
            best = None
            for q in chosen:
                for e, w in adj.get(q, ()):
                    if w not in chosen and (best is None or (e, w) < best):
                        best = (e, w)
            if best is None:
                break
            chosen.add(best[1])
        if len(chosen) == k:
            sub = sorted(chosen)
            visited, stack = {sub[0]}, [sub[0]]
            while stack:
                q = stack.pop()
                for _e, w in adj.get(q, ()):
                    if w in chosen and w not in visited:
                        visited.add(w)
                        stack.append(w)
            assert len(visited) == k, "selected subgraph is not connected"
            return sub
    raise SystemExit("no connected %d-qubit subgraph of calibrated, non-faulty qubits exists" % k)


def build_hardware(norm, device_name, max_qubits, max_readout_error=0.2, max_1q_error=0.05, max_2q_error=0.1):
    """(hardware.json dict, fetch_meta dict) for the selected connected subgraph."""
    if isinstance(max_qubits, bool) or not isinstance(max_qubits, int) or max_qubits < 1:
        raise SystemExit("--max-qubits must be an integer >= 1")
    q1, good_edges, bad_q, why, bad_edges, offered = calibrated_tables(norm, max_readout_error, max_1q_error, max_2q_error)
    good = [q for q in range(norm["n"]) if q not in bad_q]
    adj = {q: set() for q in good}
    for (u, v) in good_edges:
        adj[u].add(v)
        adj[v].add(u)
    max_comp, seen = 0, set()
    for q in good:  # largest connected component of calibrated, non-faulty qubits
        if q in seen:
            continue
        size, stack = 0, [q]
        seen.add(q)
        while stack:
            x = stack.pop()
            size += 1
            for w in adj[x]:
                if w not in seen:
                    seen.add(w)
                    stack.append(w)
        max_comp = max(max_comp, size)
    if max_comp == 0:
        raise SystemExit("no calibrated, non-faulty qubits exist")
    k = min(max_qubits, max_comp)
    sub = select_connected_subgraph(norm["n"], good_edges, bad_q, k)
    idx = {q: i for i, q in enumerate(sub)}
    Q = norm["qubits"]
    T2s = [Q[q]["T2star"] for q in sub]
    measured = all(v is not None and v > 0 for v in T2s)
    pairs, eps2, t2 = [], [], []
    for (u, v) in sorted(good_edges):
        if u in idx and v in idx:
            _rank, _name, err, length = good_edges[(u, v)]
            pairs += [idx[u], idx[v]]
            eps2.append(err)
            t2.append(length if _pos(length) else 0.08)
    used2q = sorted({good_edges[e][1] for e in good_edges if e[0] in idx and e[1] in idx} - {"RZZ"})
    native = sorted({"RZ", "SX", "X"} | set(used2q or ["CZ"]) | ({"RZZ"} if "RZZ" in offered else set()))
    hw = {
        "device_name": device_name,
        "calibration_timestamp": _utc_timestamp_31(norm["date"]),
        "native_gates": native,
        "native_mask": mask_for(native),
        "virtual_rz": 1,
        "temperature_k": 0.0,
        "freq_ghz": [Q[q]["freq"] for q in sub] if all(_pos(Q[q]["freq"]) for q in sub) else None,  # Heron redacts 0
        "nqubits": len(sub),
        "npairs": len(eps2),
        "T1": [round(Q[q]["T1"], 4) for q in sub],
        "T2": [round(Q[q]["T2"], 4) for q in sub],
        "eps1": [q1[q][1] for q in sub],
        "t1": [q1[q][2] if _pos(q1[q][2]) else 0.036 for q in sub],
        "ro_u": [Q[q]["ro_u"] if Q[q]["ro_u"] is not None else Q[q]["ro"] for q in sub],
        "ro_d": [Q[q]["ro_d"] if Q[q]["ro_d"] is not None else Q[q]["ro"] for q in sub],
        "pairs": pairs,
        "eps2": eps2,
        "t2": t2,
    }
    if measured:
        hw["T2star"] = [round(v, 4) for v in T2s]
    if hw["freq_ghz"] is None:
        del hw["freq_ghz"]
    meta = {"physical_qubit_map": sub, "t2star_measured": measured, "device_nqubits": norm["n"],
            "excluded_qubits": {str(q): why[q] for q in sorted(why)},
            "excluded_edges": [list(e) for e in bad_edges],
            "selection": "greedy lowest-eps2 connected growth, k = %d" % len(sub)}
    return hw, meta


def extract_from_qiskit_props(props_dict, device_name, max_qubits, **thresholds):
    return build_hardware(normalize_props(props_dict), device_name, max_qubits, **thresholds)


def extract_from_qiskit_target(target_dict, device_name, max_qubits, **thresholds):
    return build_hardware(normalize_target(target_dict), device_name, max_qubits, **thresholds)


def fetch_live_ibm(device_name, max_qubits, **thresholds):
    token = os.environ.get("IBM_QUANTUM_TOKEN") or os.environ.get("QISKIT_IBM_TOKEN")
    try:
        from qiskit_ibm_runtime import QiskitRuntimeService
    except ImportError as exc:
        sys.exit(f"qiskit-ibm-runtime is not installed in this Python env ({exc}); run on laptop-02 or use --preset / --offline-json.")

    svc = QiskitRuntimeService(token=token) if token else QiskitRuntimeService()
    backend = svc.backend(device_name)
    target = getattr(backend, "target", None)
    if target is not None:
        raw = target_to_dict(target, device_name)
        hw, meta = extract_from_qiskit_target(raw, device_name, max_qubits, **thresholds)
        meta["source_schema"] = "target"
        return raw, hw, meta
    props = backend.properties()
    if props is None:
        sys.exit(f"Backend {device_name} returned neither a Target nor calibration properties.")
    raw = props.to_dict()
    hw, meta = extract_from_qiskit_props(raw, device_name, max_qubits, **thresholds)
    meta["source_schema"] = "properties"
    return raw, hw, meta


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("--device", default="ibm_torino", help="IBM Quantum backend name (default: ibm_torino Heron CZ)")
    ap.add_argument("--preset", choices=["heron-14q", "eagle-14q", "ourense-5q"], default=None, help="Stamp deterministic reference profile")
    ap.add_argument("--allow-cp-clip", action="store_true", help="Exit 0 even when snapshot needs HYQ_CP_CLIP_AER (e.g. ibmq_ourense Q1/Q4)")
    ap.add_argument("--offline-json", type=Path, default=None, help="Parse a saved BackendProperties or hyq Target JSON offline")
    ap.add_argument("--max-qubits", type=int, default=14, help="Connected subgraph size to select for noisy 4^n simulation")
    ap.add_argument("--max-readout-error", type=float, default=0.2, help="Exclude qubits with a larger readout error")
    ap.add_argument("--max-1q-error", type=float, default=0.05, help="Exclude qubits whose sx error is at least this")
    ap.add_argument("--max-2q-error", type=float, default=0.1, help="Exclude couplers whose 2Q error is at least this")
    ap.add_argument("--out-dir", type=Path, default=None, help="Parent folder for the record (default: hardware_configs/)")
    ap.add_argument("--slug", default=None, help="Record folder name (default: <device>-<UTC date>)")
    args = ap.parse_args(argv)
    th = {"max_readout_error": args.max_readout_error, "max_1q_error": args.max_1q_error, "max_2q_error": args.max_2q_error}

    today = dt.datetime.now(dt.timezone.utc).strftime("%Y-%m-%d")
    raw_props = meta = None
    if args.preset == "ourense-5q":
        slug = "ibmq-ourense-2019-09-29"
        hw = build_ourense_2019()
    elif args.preset:
        slug = f"synthetic-{args.preset}"
        hw = build_preset(args.preset, today)
    elif args.offline_json:
        raw_props = json.loads(args.offline_json.read_text(encoding="utf-8"))
        slug = f"{args.device.replace('_', '-')}-{today}"
        schema = detect_schema(raw_props)
        if schema == "target":
            hw, meta = extract_from_qiskit_target(raw_props, args.device, args.max_qubits, **th)
        else:
            hw, meta = extract_from_qiskit_props(raw_props, args.device, args.max_qubits, **th)
        meta["source_schema"] = schema
    else:
        raw_props, hw, meta = fetch_live_ibm(args.device, args.max_qubits, **th)
        slug = f"{args.device.replace('_', '-')}-{today}"
    slug = args.slug or slug

    parent = args.out_dir if args.out_dir is not None else ROOT / "hardware_configs"
    rec_dir = parent / slug
    rec_dir.mkdir(parents=True, exist_ok=True)
    if raw_props is not None:
        (rec_dir / "raw_props.json").write_text(json.dumps(raw_props, indent=2, default=str) + "\n", encoding="utf-8")
    (rec_dir / "hardware.json").write_text(json.dumps(hw, indent=2) + "\n", encoding="utf-8")
    if meta is not None:
        (rec_dir / "fetch_meta.json").write_text(json.dumps(meta, indent=2) + "\n", encoding="utf-8")

    cp_proc = subprocess.run([sys.executable, str(ROOT / "_tools" / "verify_cal_cp.py"), str(rec_dir)])
    status = "verified" if cp_proc.returncode == 0 else "cp-warning"

    ctx = [
        "---",
        f'title: "{slug}"',
        f'description: "{hw["nqubits"]}Q calibration ({", ".join(hw["native_gates"])})"',
        f"status: {status}",
        f'device: "{hw["device_name"]}"',
        f'captured_utc: "{hw["calibration_timestamp"]}"',
        "---",
        "",
        f"# {slug} — hardware calibration snapshot",
        "",
        f"- **Device:** `{hw['device_name']}` ({hw['nqubits']} qubits, {hw['npairs']} coupled edges)",
        f"- **Native Basis:** `{', '.join(hw['native_gates'])}` (`virtual_rz = {hw['virtual_rz']}`)",
        "- **Artifacts:** `hardware.json`, [report_cp.md](report_cp.md), [check.md](check.md)",
    ]
    if meta is not None:
        ctx.append(f"- **Subgraph:** device qubits `{meta['physical_qubit_map']}` (`fetch_meta.json`; "
                   f"T2star measured: `{str(meta['t2star_measured']).lower()}`)")
    (rec_dir / "CONTEXT.md").write_text("\n".join(ctx) + "\n", encoding="utf-8")
    if args.out_dir is None:
        subprocess.run([sys.executable, "-I", str(ROOT / "_tools" / "index.py"), "hardware_configs"], check=True)
    return 0 if args.allow_cp_clip else cp_proc.returncode


if __name__ == "__main__":
    sys.exit(main())
