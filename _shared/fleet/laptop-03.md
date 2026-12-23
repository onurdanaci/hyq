---
title: laptop-03 (Tailscale Independent Referee Node)
type: fleet-target
status: configure-via-questionnaire
---

# laptop-03 — Tailscale independent referee node

- **Transport:** Tailscale SSH (`HYQ_HOST_LAPTOP_03`, default SSH alias `laptop-03`)
- **Workspace Path:** `~/hyq_work/qiskit_scaluq_c`
- **Python Venv:** `~/venvs/hyq-referee/bin/python` (`qulacs==0.6.14`, `scaluq==0.2.0`, `qiskit-aer==0.18.4`, `cma`, `scipy`, `prima`)
- **Assigned Workloads:** Cross-checking `sim/` noiseless/noisy states to $10^{-10}$ / $10^{-9}$ and `opt/` convergence against external referees during `03_polemos`.
