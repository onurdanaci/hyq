# hardware_configs — daily cloud QPU calibration and synthetic topology library

One job: store validated, timestamped hardware calibration snapshots consumed identically by `compile` (noise-aware placement, routing, DD) and `sim` (AOT dressed superoperator/PTM fusion).

## Inputs
- Reference (every run): `../_shared/noise-math.md`
- Reference (every run): `../include/hyq/device.h`

## Process
1. Pull live IBM Heron (`ibm_torino` / `ibm_fez`: `CZ, SX, RZ`) or Eagle (`ibm_brisbane`: `ECR, SX, RZ`) calibration on `laptop-02`:
   Run `python3 _tools/fetch_ibm_cal.py --device ibm_torino`
2. Or stamp deterministic 14-qubit reference profiles offline:
   Run `python3 _tools/fetch_ibm_cal.py --preset heron-14q` and `python3 _tools/fetch_ibm_cal.py --preset eagle-14q`
3. Index is auto-rebuilt at [_index.md](_index.md) via `python3 -I _tools/index.py hardware_configs`.

## Outputs
- `<device>-<date>/hardware.json`, `report_cp.md`, `CONTEXT.md`, and `check.md`

## Check
`python3 _tools/verify_cal_cp.py hardware_configs/<record>` confirms $T_2 \le 2 T_1$, $0 \le L_1 \le 1$, and $0 \le L_2 \le 1$, writing `check.md` (`pass` or `fail: <why>`).
