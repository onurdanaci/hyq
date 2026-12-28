# Run Summary — `20261228T203210Z-laptop-01-tutorial-4-17-gpu-exec-polemos`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r027d-cut-docs-tutorial` · **Commit:** `bb71a8c`
- **Exit Code:** `0` · **Walltime:** `27.14s`
- **Command:** `set -o pipefail; cd ~/hyq_work/qiskit_scaluq_c/wiki/jupyter_tutorials && export PATH=/tmp/r027d_audit_venv/bin:/usr/local/cuda/bin:$PATH HYQ_USE_GPU=1 && jupyter nbconvert --to notebook --execute --ExecutePreprocessor.timeout=1800 --output-dir /tmp/r027d_audit --output gpu_exec2.ipynb 17_circuit_cutting_and_entanglement_forging.ipynb 2>&1 | tail -2 && /tmp/r027d_audit_venv/bin/python -c "import json;b=json.load(open(\"/tmp/r027d_audit/gpu_exec2.ipynb\"));[print(\"\".join(o[\"text\"]).rstrip()) for i in (1,19,20) for o in b[\"cells\"][i].get(\"outputs\",[]) if o.get(\"output_type\")==\"stream\"]" | grep -E "USE_GPU|gpu_info|Live CUDA|Verified GPU|Handles|ALL ASSERT|runtime"`

## Output Tail (<= 45 lines)

```text
[IPKernelApp] WARNING | Kernel is running over TCP without encryption. All communication (including code and outputs) is sent in plain text and is susceptible to eavesdropping. Use IPC transport or launch with kernel manager-provisioned CurveZMQ keys to enable transport encryption.
[NbConvertApp] Writing 1289077 bytes to /tmp/r027d_audit/gpu_exec2.ipynb
HYQ_USE_GPU             : 1 -> active USE_GPU=True
gpu_info                : GpuInfo(NVIDIA GeForce RTX 3050 Ti Laptop GPU, sm_86, 3895 MiB total, 3803 MiB free, device 0 of 1)
HYQ_USE_GPU=1 active on GpuInfo(NVIDIA GeForce RTX 3050 Ti Laptop GPU, sm_86, 3895 MiB total, 3803 MiB free, device 0 of 1) — running live CUDA parity check!
Live CUDA quick parity: cpu=+1.000000000000, gpu=+1.000000000000, |diff|=0.00e+00 (full 12-qty / 6-TRAJ dataset below).
Verified GPU host: laptop-01 (odanaci-Creator-M16-A11UD) | GpuInfo(NVIDIA GeForce RTX 3050 Ti Laptop GPU, sm_86, 3895 MiB total, 3803 MiB free, device 0 of 1)
Handles closed      : 207 / 207 (100% closed, alive == 0)
Total CPU runtime   : 23.96 s
ALL ASSERTIONS PASSED.
```
