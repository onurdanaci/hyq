# 01_brief - scope single-folder tactical specification

One job: write a self-contained <8,000-token work order with an unambiguous numeric kill-gate.

## Inputs
- Reference (every run): `../../../../_shared/polemos-protocol.md`
- Reference (every run): `../../../../_shared/traps.md`

Do NOT load: unrelated library source trees or old rounds.

## Process
1. Name the single writable folder, the exact <= 6 input files, and the explicit `Do NOT load` list.
2. Specify the exact build, sanitizer, boundary, and numeric acceptance commands.
3. Write `output/brief.md` and `output/check.md` (`pass` once all referenced input paths exist).

## Outputs
- `brief.md` -> `output/`
- `check.md` -> `output/`

## Check
Run `python3 -I _tools/links.py` from workspace root; write `output/check.md` (`pass` or `fail: <why>`).
