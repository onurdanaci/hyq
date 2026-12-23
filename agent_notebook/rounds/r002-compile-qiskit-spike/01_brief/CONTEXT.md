# 01_brief - scope r002 symbolic compiler and Qiskit C spike

One job: write a self-contained <8,000-token work order for `compile/` with an unambiguous numeric kill-gate.

## Inputs
- Reference (every run): `../../../../_shared/polemos-protocol.md`
- Reference (every run): `../../../../_shared/traps.md`

Do NOT load: unrelated library source trees or old rounds.

## Process
1. Name `compile/` as the single writable library folder, list <= 6 input files (<8,000 tokens total), and inline Carbon-vetted invariants.
2. Specify dual Pass 1 (`-DHYQ_HAVE_QISKIT_C=1` + self-contained C fallback), 6-step pass order, error contracts, and unitary kill-gate.
3. Write `output/brief.md` and `output/check.md` (`pass`).

## Outputs
- `brief.md` -> `output/`
- `check.md` -> `output/`

## Check
Run `python3 -I _tools/links.py` from workspace root; write `output/check.md` (`pass` or `fail: <why>`).
