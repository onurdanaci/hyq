---
title: "Manual 08: Sibling Ising, QUBO, HUBO & D-Wave (qising)"
description: "Standalone sibling track (QISING_ABI = 1, zero cross-track import): BQM/HUBO, cpu_sa/tabu/sqa_pimc, Ax=b, and Zephyr embedding."
status: verified
level: 2
owner_after_r028b: "r028d (W8)"
---

# 08_sibling_ising_qubo_dwave (`status: verified`)

One job: teach standalone `qising` (`QISING_ABI = 1`, zero gate-model coupling) using BQM/HUBO models, deterministic CPU samplers, defect-corrected `Ax = b`, and offline D-Wave Zephyr minor-embedding.

## Inputs

- [Master TOC](../TOC.md)
- [Install Guide](../../INSTALL.md)
- [qising Glossary Card](../../glossary/ising.md)
- [Wiki 12 — Ising, QUBO, HUBO & D-Wave](../../wiki/12-ising-qubo-hubo-and-dwave-annealing.md)
- [Tutorial 4.13 — Ising, QUBO, HUBO & D-Wave](../../wiki/jupyter_tutorials/13_ising_qubo_hubo_boltzmann_dwave.ipynb)
- [Tutorial 4.14 — Linear Systems, L0 & LNS](../../wiki/jupyter_tutorials/14_ising_linear_systems_l0_lns.ipynb)

Do NOT load: other `manual/0X_*/` folders, `py/hyq/`, or raw C/C++/CUDA `src/` trees. Stay under `< 8,000` tokens.

## Outputs

- [lesson.md](lesson.md) (`status: verified`, cozy guide + verified metrics + jump box)
- [lesson.ipynb](lesson.ipynb) (live-executed CPU notebook, `USE_CUDA=0`, `0` errors, `0` stderr, `11/11` handles closed)

## Hard Invariants

- Standalone `qising` only: assert `"hyq" not in sys.modules and qising.QISING_ABI == 1 and qising.abi_version() == 1`.
- Pass `ctx` as the first argument to `qising.BQM(ctx, ...)` and `qising.HUBO(ctx, ...)`.
- Enter every C-backed handle (`Context`, `BQM`, `HUBO`, `LinearSolver`, `MockDWaveTransport._ctx`) via `contextlib.ExitStack`.
- Keep zero banned domain words, zero condescending phrases, and zero cross-track imports in every file inside this folder.

## Check

Run `python3 -I _tools/links.py`, `python3 -B _tools/check_boundaries.py`, and re-execute `lesson.ipynb` (`< 10 s` on CPU, `0` errors, `0` stderr).
