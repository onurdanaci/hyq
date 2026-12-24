---
title: delftblue (TU Delft DelftBlue Supercomputer)
type: fleet-target
status: verified
---

# delftblue — TU Delft DelftBlue HPC cluster

- **Transport:** SSH + Slurm (`HYQ_HOST_DELFTBLUE`, alias `delftblue`, verified `login01.delftblue.tudelft.net` over eduVPN tunnel)
- **Hardware:** `x86_64`, 32 CPUs (`Intel(R) Xeon(R) Gold 6226R CPU @ 2.90GHz`, dual-socket NUMA)
- **Toolchain:** `/usr/bin/g++`, `/usr/bin/python3`, `/usr/bin/sbatch`
- **Scratch Path:** `/scratch/$USER/hyq_runs`
- **Python Venv:** `/scratch/$USER/venvs/hyq-db/bin/python`
- **Modules:** `2024r1`, `gcc`, `cmake`, `openblas`, `python`
- **Slurm Defaults:** `--partition=compute`, `--cpus-per-task=24`, `--mem-per-cpu=3900M` *(Slurm enforces `<= 3996 MB/CPU`; `4G` is rejected)* (sufficient for 14Q dense $16\times 16$ $2n$-qubit superoperators & 24Q+ statevectors).
- **Assigned Workloads:** Dense untwirled $16 \times 16$ superoperator vs twirled PTM scaling, `LiH` (12Q) & larger chemistry SKQD/VQE noisy campaigns.
- **Note:** eduVPN tunnel required for access (verified working 2026-12-24; Leiden `alice3` still unreachable).
