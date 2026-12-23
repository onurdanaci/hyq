#!/usr/bin/env python3
"""Validate a hardware_configs/<record>/hardware.json calibration table for Complete Positivity (CP).

Checks per _shared/noise-math.md:
  1. T1[q] > 0, T2[q] > 0, and T2[q] <= 2 * T1[q] (within 1e-9 tolerance)
  2. 1Q depolarizing residual L1[q] = 3*(1 - 2*eps1[q]) / (e1 + 2*e2) in [0, 1]
  3. 2Q depolarizing residual L2[p] = 5*(3 - 4*eps2[p]) / ((1 + s_a)*(1 + s_b) - 1) in [0, 1]
  4. Readout errors ro_u[q], ro_d[q] in [0, 1) and ro_u[q] + ro_d[q] < 1.

Writes report_cp.md and check.md inside the record directory.
"""
import argparse
import json
import math
import sys
from pathlib import Path


def check_hardware(hw: dict):
    n = int(hw["nqubits"])
    T1, T2 = hw["T1"], hw["T2"]
    T2s = hw.get("T2star") or T2
    eps1, t1 = hw["eps1"], hw["t1"]
    ro_u, ro_d = hw["ro_u"], hw["ro_d"]
    pairs, eps2, t2 = hw["pairs"], hw["eps2"], hw["t2"]

    issues = []
    q_rows = []
    for q in range(n):
        if T1[q] <= 0 or T2[q] <= 0 or T2s[q] <= 0:
            issues.append(f"qubit {q}: non-positive T1/T2/T2star")
            continue
        if T2[q] > 2.0 * T1[q] + 1e-9:
            issues.append(f"qubit {q}: T2 ({T2[q]:.3f} us) > 2*T1 ({2*T1[q]:.3f} us)")
        e1 = math.exp(-t1[q] / T1[q]) if t1[q] > 0 else 1.0
        e2 = math.exp(-t1[q] / T2[q]) if t1[q] > 0 else 1.0
        L1 = 3.0 * (1.0 - 2.0 * eps1[q]) / (e1 + 2.0 * e2)
        q_rows.append((q, T1[q], T2[q], eps1[q], t1[q], L1))
        if L1 > 1.0 + 1e-12 or L1 < 0.0:
            issues.append(f"qubit {q}: non-CP 1Q depolarizing factor L1={L1:.6f} (eps1={eps1[q]:.3e} below T1/T2 floor)")
        if not (0.0 <= ro_u[q] < 1.0 and 0.0 <= ro_d[q] < 1.0 and ro_u[q] + ro_d[q] < 1.0):
            issues.append(f"qubit {q}: invalid readout errors ro_u={ro_u[q]}, ro_d={ro_d[q]}")

    p_rows = []
    npairs = int(hw["npairs"])
    for idx in range(npairs):
        qa, qb = int(pairs[2 * idx]), int(pairs[2 * idx + 1])
        dt = t2[idx]
        sa = math.exp(-dt / T1[qa]) + 2.0 * math.exp(-dt / T2[qa])
        sb = math.exp(-dt / T1[qb]) + 2.0 * math.exp(-dt / T2[qb])
        L2 = 5.0 * (3.0 - 4.0 * eps2[idx]) / ((1.0 + sa) * (1.0 + sb) - 1.0)
        p_rows.append((idx, qa, qb, eps2[idx], dt, L2))
        if L2 > 1.0 + 1e-12 or L2 < 0.0:
            issues.append(f"pair ({qa},{qb}): non-CP 2Q depolarizing factor L2={L2:.6f} (eps2={eps2[idx]:.3e} below T1/T2 floor)")

    return issues, q_rows, p_rows


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("record_dir", type=Path, help="Path to hardware_configs/<record>/")
    args = ap.parse_args()

    hw_path = args.record_dir / "hardware.json"
    if not hw_path.is_file():
        sys.exit(f"missing {hw_path}")

    hw = json.loads(hw_path.read_text(encoding="utf-8"))
    issues, q_rows, p_rows = check_hardware(hw)

    max_l1 = max((r[5] for r in q_rows), default=0.0)
    min_l1 = min((r[5] for r in q_rows), default=0.0)
    max_l2 = max((r[5] for r in p_rows), default=0.0)
    min_l2 = min((r[5] for r in p_rows), default=0.0)

    report = [
        f"# CP-Positivity Report — `{hw.get('device_name', args.record_dir.name)}`",
        "",
        f"- **Captured UTC:** `{hw.get('calibration_timestamp', 'unknown')}`",
        f"- **Qubits:** {hw['nqubits']} · **Coupled Edges:** {hw['npairs']}",
        f"- **1Q Depolarizing Factor $L_1$ Range:** `[{min_l1:.6f}, {max_l1:.6f}]`",
        f"- **2Q Depolarizing Factor $L_2$ Range:** `[{min_l2:.6f}, {max_l2:.6f}]`",
        f"- **CP Violations Found:** {len(issues)}",
        "",
    ]
    if issues:
        report.append("## Violations (Requires `HYQ_CP_CLIP_AER`, `HYQ_CP_RESCALE_TIME`, or Subgraph Selection)")
        report.extend(f"- {msg}" for msg in issues)

    (args.record_dir / "report_cp.md").write_text("\n".join(report) + "\n", encoding="utf-8")

    if issues:
        verdict = f"fail: {len(issues)} CP violation(s); first: {issues[0]}"
    else:
        verdict = "pass"
    (args.record_dir / "check.md").write_text(
        f"{verdict}\n\nL1 in [{min_l1:.6f}, {max_l1:.6f}], L2 in [{min_l2:.6f}, {max_l2:.6f}].\n",
        encoding="utf-8",
    )
    print(f"{args.record_dir.name}: {verdict}")
    sys.exit(1 if issues else 0)


if __name__ == "__main__":
    main()
