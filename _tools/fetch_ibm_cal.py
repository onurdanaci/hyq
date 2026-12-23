#!/usr/bin/env python3
"""Fetch daily IBM Quantum calibration data (Heron CZ or Eagle ECR) or generate a synthetic reference snapshot.

Usage from workspace root:
    python3 _tools/fetch_ibm_cal.py --device ibm_torino
    python3 _tools/fetch_ibm_cal.py --device ibm_brisbane
    python3 _tools/fetch_ibm_cal.py --preset heron-14q
    python3 _tools/fetch_ibm_cal.py --preset eagle-14q
    python3 _tools/fetch_ibm_cal.py --offline-json /path/to/backend_properties.json --device ibm_torino

Never reads or writes credentials on disk; live mode uses IBM_QUANTUM_TOKEN / QISKIT_IBM_TOKEN from env.
"""
import argparse
import datetime as dt
import json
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


def extract_from_qiskit_props(props_dict: dict, device_name: str, max_qubits: int):
    qubits_raw = props_dict["qubits"][:max_qubits]
    n = len(qubits_raw)

    def qmetric(qlist, name, scale=1.0, default=100.0):
        for item in qlist:
            if item.get("name") == name:
                return float(item["value"]) * scale
        return default

    # IBM backend properties store T1/T2 in seconds or microseconds depending on unit field
    def unit_us(item_list, name, fallback_us):
        for item in item_list:
            if item.get("name") == name:
                val = float(item["value"])
                unit = item.get("unit", "s")
                if unit == "s":
                    return val * 1e6
                if unit == "ns":
                    return val * 1e-3
                if unit == "ms":
                    return val * 1e3
                return val
        return fallback_us

    T1 = [round(unit_us(q, "T1", 150.0), 4) for q in qubits_raw]
    T2 = [round(unit_us(q, "T2", 100.0), 4) for q in qubits_raw]
    ro_d = [round(qmetric(q, "prob_meas0_prep1", 1.0, 0.015), 6) for q in qubits_raw]
    ro_u = [round(qmetric(q, "prob_meas1_prep0", 1.0, 0.010), 6) for q in qubits_raw]

    eps1 = [0.00035] * n
    t1_dur = [0.036] * n
    pairs, eps2, t2_dur = [], [], []
    seen_2q = set()

    for g in props_dict.get("gates", []):
        gname = g.get("gate", "").upper()
        qs = g.get("qubits", [])
        params = g.get("parameters", [])
        if len(qs) == 1 and qs[0] < n and gname in {"SX", "X"}:
            if gname == "SX":
                eps1[qs[0]] = qmetric(params, "gate_error", 1.0, eps1[qs[0]])
                t1_dur[qs[0]] = unit_us(params, "gate_length", t1_dur[qs[0]])
        elif len(qs) == 2 and qs[0] < n and qs[1] < n and gname in {"CZ", "ECR", "CX", "RZZ"}:
            seen_2q.add(gname)
            pairs.extend([int(qs[0]), int(qs[1])])
            eps2.append(qmetric(params, "gate_error", 1.0, 0.005))
            t2_dur.append(unit_us(params, "gate_length", 0.080))

    native_gates = sorted({"RZ", "SX", "X"} | (seen_2q or {"CZ"}))
    return {
        "device_name": device_name,
        "calibration_timestamp": props_dict.get("last_update_date", dt.datetime.now(dt.timezone.utc).isoformat()),
        "native_gates": native_gates,
        "native_mask": mask_for(native_gates),
        "virtual_rz": 1,
        "temperature_k": 0.0,
        "freq_ghz": [round(4.75 + 0.04 * (q % 6), 4) for q in range(n)],
        "nqubits": n,
        "npairs": len(eps2),
        "T1": T1,
        "T2": T2,
        "T2star": T2,
        "eps1": eps1,
        "t1": t1_dur,
        "ro_u": ro_u,
        "ro_d": ro_d,
        "pairs": pairs,
        "eps2": eps2,
        "t2": t2_dur,
    }


def fetch_live_ibm(device_name: str, max_qubits: int):
    token = os.environ.get("IBM_QUANTUM_TOKEN") or os.environ.get("QISKIT_IBM_TOKEN")
    try:
        from qiskit_ibm_runtime import QiskitRuntimeService
    except ImportError as exc:
        sys.exit(f"qiskit-ibm-runtime is not installed in this Python env ({exc}); run on laptop-02 or use --preset / --offline-json.")

    svc = QiskitRuntimeService(token=token) if token else QiskitRuntimeService()
    backend = svc.backend(device_name)
    props = backend.properties()
    if props is None:
        sys.exit(f"Backend {device_name} returned no calibration properties.")
    return props.to_dict(), extract_from_qiskit_props(props.to_dict(), device_name, max_qubits)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--device", default="ibm_torino", help="IBM Quantum backend name (default: ibm_torino Heron CZ)")
    ap.add_argument("--preset", choices=["heron-14q", "eagle-14q", "ourense-5q"], default=None, help="Stamp deterministic reference profile")
    ap.add_argument("--allow-cp-clip", action="store_true", help="Exit 0 even when snapshot needs HYQ_CP_CLIP_AER (e.g. ibmq_ourense Q1/Q4)")
    ap.add_argument("--offline-json", type=Path, default=None, help="Parse saved IBM backend_properties.json offline")
    ap.add_argument("--max-qubits", type=int, default=14, help="Subgraph size to extract for noisy 4^n simulation")
    args = ap.parse_args()

    today = dt.datetime.now(dt.timezone.utc).strftime("%Y-%m-%d")
    raw_props = None
    if args.preset == "ourense-5q":
        slug = "ibmq-ourense-2019-09-29"
        hw = build_ourense_2019()
    elif args.preset:
        slug = f"synthetic-{args.preset}"
        hw = build_preset(args.preset, today)
    elif args.offline_json:
        raw_props = json.loads(args.offline_json.read_text(encoding="utf-8"))
        slug = f"{args.device.replace('_', '-')}-{today}"
        hw = extract_from_qiskit_props(raw_props, args.device, args.max_qubits)
    else:
        raw_props, hw = fetch_live_ibm(args.device, args.max_qubits)
        slug = f"{args.device.replace('_', '-')}-{today}"

    rec_dir = ROOT / "hardware_configs" / slug
    rec_dir.mkdir(parents=True, exist_ok=True)
    if raw_props is not None:
        (rec_dir / "raw_props.json").write_text(json.dumps(raw_props, indent=2) + "\n", encoding="utf-8")
    (rec_dir / "hardware.json").write_text(json.dumps(hw, indent=2) + "\n", encoding="utf-8")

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
    (rec_dir / "CONTEXT.md").write_text("\n".join(ctx) + "\n", encoding="utf-8")
    subprocess.run([sys.executable, "-I", str(ROOT / "_tools" / "index.py"), "hardware_configs"], check=True)
    sys.exit(0 if args.allow_cp_clip else cp_proc.returncode)


if __name__ == "__main__":
    main()
