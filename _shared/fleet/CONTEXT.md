# _shared/fleet — Tailscale laptop and HPC cluster dispatch rules

One job: route builds, sanitizer runs, calibration fetches, and multi-qubit benchmarks across the 5 permitted compute targets while keeping raw logs out of git and agent context windows.

## Permitted Targets

| Target ID | Card | Primary Role |
|---|---|---|
| `local` | *(current machine)* | Fast C99 compile, unit tests, `_tools/links.py`, `_tools/check_boundaries.py` |
| `laptop-01` | [laptop-01.md](laptop-01.md) | Tailscale SSH: ASan + UBSan builds, `core/` and `alg/` unit gates (<= 10 qubits) |
| `laptop-02` | [laptop-02.md](laptop-02.md) | Tailscale SSH: Qiskit C `2.6.3`, TKET C++, daily IBM calibration (`fetch_ibm_cal.py`) |
| `laptop-03` | [laptop-03.md](laptop-03.md) | Tailscale SSH: Qulacs `0.6.14`, Scaluq `0.2.0`, Qiskit Aer `0.18.4`, PRIMA referee parity |
| `alice` | [alice.md](alice.md) | Leiden `alice3` / `alice4` Slurm: 12–14Q noisy $4^n$ PTM & multi-seed ensembles |
| `delftblue` | [delftblue.md](delftblue.md) | TU Delft `delftblue` Slurm: high-RAM 14Q dense $16\times 16$ superops & 20–26Q noiseless runs |

## Hard Fleet Guardrails

1. **NEVER USE SURF SNELLIUS:** Any host or target containing `snellius` is strictly forbidden (SBUs reserved for another project). `_tools/dispatch.py` hard-aborts on `snellius`.
2. **Use `_tools/dispatch.py`:** Run `python3 _tools/dispatch.py --target <id> --round <round-id> --cmd "<command>"` so every execution stamps a uniform record in `runs/` (`summary.md` + `metrics.json` + `check.md`) and leaves bulky stdout on machine scratch.
3. **Isolated Python `.venv`:** Every laptop and cluster account maintains a dedicated `.venv` (Python >= 3.11) outside the repo tree so Dropbox/git sync never replicates virtualenvs.
