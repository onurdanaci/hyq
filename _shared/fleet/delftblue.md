---
title: delftblue (TU Delft DelftBlue Supercomputer)
type: fleet-target
status: configure-via-questionnaire
---

# delftblue — TU Delft DelftBlue HPC cluster

- **Transport:** SSH + Slurm (`HYQ_HOST_DELFTBLUE`, alias `delftblue`)
- **Scratch Path:** `/scratch/$USER/hyq_runs`
- **Python Venv:** `/scratch/$USER/venvs/hyq-db/bin/python`
- **Modules:** `2024r1`, `gcc`, `cmake`, `openblas`, `python`
- **Slurm Defaults:** `--partition=compute`, `--cpus-per-task=24`, `--mem-per-cpu=4G` (sufficient for 14Q dense $16\times 16$ $2n$-qubit superoperators & 24Q+ statevectors).
- **Assigned Workloads:** Dense untwirled $16 \times 16$ superoperator vs twirled PTM scaling, `LiH` (12Q) & larger chemistry SKQD/VQE noisy campaigns.
