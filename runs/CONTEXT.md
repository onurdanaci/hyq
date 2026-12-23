# runs — multi-hardware execution and benchmark record library

One job: hold compact, uniform execution records across `local`, the 3 Tailscale laptops (`laptop-01..03`), Leiden `alice` (`alice3`/`alice4`), and TU Delft `delftblue`.

## Inputs
- Reference (every run): `../_shared/fleet/CONTEXT.md`

## Process
1. Never hand-create folders here; always execute via:
   Run `python3 _tools/dispatch.py --target <target> --round <round-id> --slug <label> --cmd "<command>"`
2. Bulky Slurm/CTest stdout stays on target scratch; only `CONTEXT.md`, `summary.md` (<= 45-line tail), `metrics.json`, and `check.md` live here.
3. Browse active records via [_index.md](_index.md) (rebuilt automatically by `_tools/index.py`).

## Outputs
- `<timestamp>-<target>-<slug>/{CONTEXT.md, summary.md, metrics.json, check.md}`

## Check
Each record's `check.md` line 1 is `pass` when `exit_code == 0`, else `fail: <exit_code>`.
