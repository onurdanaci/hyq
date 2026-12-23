---
title: "{device}-{date}"
description: "Calibration snapshot ({nqubits}Q, native {native_gates})"
status: verified
device: "{device}"
captured_utc: "{timestamp}"
---

# {device}-{date} — hardware calibration record

- **Files:** `hardware.json` (consumed by `compile` and `sim`), `report_cp.md`, `check.md`
- **Validation:** Checked by `python3 _tools/verify_cal_cp.py` ($T_2 \le 2 T_1$, $L_1 \le 1$, $L_2 \le 1$).
