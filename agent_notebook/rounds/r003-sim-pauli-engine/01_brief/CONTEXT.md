# 01_brief - scope r003 Pauli-PTM and density-matrix simulators

One job: write a self-contained <8,000-token work order for `sim/` with an unambiguous numeric kill-gate.

## Inputs
- Reference (every run): `../../../../_shared/polemos-protocol.md`
- Reference (every run): `../../../../_shared/traps.md`

Do NOT load: unrelated library source trees or old rounds.

## Process
1. Name `sim/` as the single writable library folder, list <= 6 input files (<8,000 tokens total), and inline Carbon-vetted invariants.
2. Specify `PTM_PAULI`, `DENSITY_MAT`, `NATIVE_SV`, exact noise math, sticky `HYQ_E_CALIBRATION`, OpenMP portability, and `<= 1e-12` parity kill-gate.
3. Write `output/brief.md` and `output/check.md` (`pass`).

## Outputs
- `brief.md` -> `output/`
- `check.md` -> `output/`

## Check
Run `python3 -I _tools/links.py` from workspace root; write `output/check.md` (`pass` or `fail: <why>`).
