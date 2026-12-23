# 01_brief - scope r004 SPSA and damped Gauss-Newton optimizer

One job: write a self-contained <8,000-token work order for `opt/` with an unambiguous numeric kill-gate.

## Inputs
- Reference (every run): `../../../../_shared/polemos-protocol.md`
- Reference (every run): `../../../../_shared/traps.md`

Do NOT load: unrelated library source trees or old rounds.

## Process
1. Name `opt/` as the single writable library folder, list <= 6 input files (<8,000 tokens total), and inline Carbon-vetted math/protocol contracts.
2. Specify pure-C99 SPSA, augmented Householder QR Gauss-Newton, CMA-ES/COBYLA stubs, error codes, and numeric kill-gate.
3. Write `output/brief.md` and `output/check.md` (`pass`).

## Outputs
- `brief.md` -> `output/`
- `check.md` -> `output/`

## Check
Run `python3 -I _tools/links.py` from workspace root; write `output/check.md` (`pass` or `fail: <why>`).
