# Run Summary — `20261228T210552Z-laptop-01-tutorial-4-17-gpu-exec-reaudit1`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r027d-cut-docs-tutorial` · **Commit:** `ae33e44`
- **Exit Code:** `0` · **Walltime:** `27.151s`
- **Command:** `set -o pipefail; cd ~/hyq_work/qiskit_scaluq_c/wiki/jupyter_tutorials && export PATH=/tmp/r027d_audit_venv/bin:/usr/local/cuda/bin:$PATH HYQ_USE_GPU=1 && jupyter nbconvert --to notebook --execute --ExecutePreprocessor.timeout=1800 --output-dir /tmp/r027d_audit --output gpu_exec3.ipynb 17_circuit_cutting_and_entanglement_forging.ipynb 2>&1 | tail -1 && /tmp/r027d_audit_venv/bin/python -c "import json;b=json.load(open(\"/tmp/r027d_audit/gpu_exec3.ipynb\"));[print(\"\".join(o[\"text\"]).rstrip()) for i in (19,20) for o in b[\"cells\"][i].get(\"outputs\",[]) if o.get(\"output_type\")==\"stream\"]" | grep -vE "^\s*$" | head -40`

## Output Tail (<= 45 lines)

```text
[NbConvertApp] Writing 1291627 bytes to /tmp/r027d_audit/gpu_exec3.ipynb
ParallelMultiQpuBackend: <Z_0>=0.955336489126 (exact cos(0.3)=0.955336489126), independent lanes=[0, 1], shared-sim collapsed lanes=[0, 0], _bound=[False, False], max |diff vs MuxBackend|=0.0e+00
HYQ_USE_GPU=1 active on GpuInfo(NVIDIA GeForce RTX 3050 Ti Laptop GPU, sm_86, 3895 MiB total, 3803 MiB free, device 0 of 1) — running live CUDA parity check!
Live CUDA <Z_0> parity : cpu=0.955336489126, gpu=0.955336489126, cos(0.3)=0.955336489126, |cpu-gpu|=0.00e+00
Live CUDA W1 forged    : cpu=-74.9941207707, gpu=-74.9941207707, |cpu-gpu|=0.00e+00
Recorded live run (r027c laptop-01 RTX 3050 Ti, runs/20261228T194828Z-laptop-01-cut-workflows-gpu-default-v2/summary.md):
Recorded GPU host: laptop-01 (odanaci-Creator-M16-A11UD) | GpuInfo(NVIDIA GeForce RTX 3050 Ti Laptop GPU, sm_86, 3895 MiB total, 3803 MiB free, device 0 of 1)
Engine                 N_qty  CPU (s)  GPU (s)   max |diff|
Noiseless NATIVE_SV       12     0.43     3.52     1.42e-14
Noiseless PTM_PAULI       12    24.70    19.98     1.42e-14
Noiseless SUPEROP_2N      12    13.54    11.61     4.26e-14
Ourense PTM_PAULI         12    57.17    49.50     1.42e-14
Ourense SUPEROP_2N        12    34.64    29.10     1.42e-14
Ourense TRAJECTORIES (4000 shots/group, CPU seed=9 vs GPU seed=11, CPU 6.14s / GPU 40.88s):
  W1 forged E : CPU -74.12045 ± 0.01523 | GPU -74.15297 ± 0.01522 | z = 1.51σ
  W1 cut 4+4  : CPU -73.17893 ± 0.88557 | GPU -74.81136 ± 0.89030 | z = 1.30σ
  W1 cut 4x2  : CPU -76.61396 ± 2.18161 | GPU -74.79577 ± 2.17106 | z = 0.59σ
  W2 <A^2>    : CPU +0.44369 ± 0.04635 | GPU +0.55713 ± 0.04877 | z = 1.69σ
  W4 p=1      : CPU -5.42193 ± 0.01058 | GPU -5.40027 ± 0.01076 | z = 1.44σ
  W4 p=2      : CPU -5.52191 ± 0.01625 | GPU -5.52767 ± 0.01612 | z = 0.25σ
  max z = 1.69σ  (all 6/6 <= 3.5σ!)
==========================================================================
TUTORIAL 4.17 — VERIFICATION SUMMARY
==========================================================================
HYQ_ABI             : 3 (frozen, untouched)
qising imported?    : False
W1 forged k=3 gap   : 1.3090 mHa (|mirror|=1.4e-13, |4+4 cut|=3.4e-13)
G4.1 / G4.2 PSD     : -2.0000 / -1.118034 (is_psd=0) vs SPM_DIAG (is_psd=1)
G5 RZZ(0.9) bias    : SIGN -1.412308 vs HOMOTOPY -1.448932 (+0.0366)
W2 VQLS fidelity    : 0.9775 (5.09× best random, |cut-8Q|=2.3e-15)
W3 RT-QK (M=4)      : -7.217007 (48.2% err removed) vs Toeplitz -7.719420 < E0
W4 QAOA ratios      : EDGES3 p1=0.8988, p2=0.9429; EDGES4 4×2Q=0.8225
G6 ReadoutFix gap   : forged 4Q ±7.2 mHa vs 4+4 5Q ±451.3 mHa
G7 PMux <Z_0> (live): 0.955336489126 (|diff vs cos(0.3)|=1.1e-16) | live GPU: PASS (<Z_0> |cpu-gpu|=0.00e+00, |gpu-cos(0.3)|=1.11e-16, W1 forged |cpu-gpu|=0.00e+00)
G7 RTX 3050 Ti      : det <= 4.3e-14 | TRAJ 6/6 max z=1.69σ (recorded: r027c laptop-01)
Handles closed      : 208 / 208 (100% closed, alive == 0)
Saved figures       : 0
Total CPU runtime   : 23.96 s
ALL ASSERTIONS PASSED.
```
