---
title: alice (Leiden University ALICE Cluster — alice3 / alice4)
type: fleet-target
status: configure-via-questionnaire
---

# alice — Leiden ALICE HPC cluster (`alice3` / `alice4`)

- **Transport:** SSH + Slurm (`HYQ_HOST_ALICE`, login `alice3` or `alice4`)
- **Scratch Path:** `/data1/$USER/hyq_runs` (raw Slurm stdout/stderr stay here; only `summary.md` + `metrics.json` sync back to `runs/`)
- **Python Venv:** `~/venvs/hyq-alice/bin/python`
- **Modules:** `GCC`, `CMake`, `OpenBLAS` (set exact versions after `setup/questionnaire.md`)
- **Slurm Defaults:** `--partition=cpu-short` (smoke/12Q) or `--partition=cpu-medium` (14Q PTM ensembles), `--cpus-per-task=16`, `OMP_NUM_THREADS=16`, `OMP_PROC_BIND=close`.
- **Assigned Workloads:** 12–14 qubit noisy $4^n$ PTM sweeps (2.15 GB/rank), 40-matrix x 10-seed VQLS/RT-QKLS statistical benchmarks.
