# Run Summary — `20261228T194828Z-laptop-01-cut-workflows-gpu-default-v2`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r027c-cut-workflows-gpu` · **Commit:** `d33c9d6`
- **Exit Code:** `0` · **Walltime:** `314.943s`
- **Command:** `set -o pipefail; cd ~/hyq_work/qiskit_scaluq_c && export PATH=/usr/local/cuda/bin:$PATH && PYTHONPATH=py LD_LIBRARY_PATH=build HYQ_LIB=$PWD/build/libhyq.so python3 -B examples/cut_forge_workflows.py 2>&1 | grep -vE "^\s*$" | sed -n "/\[N\]/,\$p"`

## Output Tail (<= 45 lines)

```text
[N] Noisy 5-qubit IBM Ourense (2019-09-29), SUPEROP_2N through the hyq compiler
      quantity (register)                   noiseless        noisy readout-free   ReadoutFix (shots)   sigma
      W1 forged E (4Q, Track a)             -74.99412    -74.15273    -74.20863    -74.20957 +- 0.0072   0.13
      W4 p=1 cut <H_C> (4Q, Track b)         -5.57279     -5.39491     -5.49023     -5.49553 +- 0.0045   1.17
      W1 4+4 cut <H> (5Q, Track b)          -74.99412    -73.86401    -73.92702    -74.27818 +- 0.4513   0.78
      W1 forged E (4Q): noiseless -74.99412, noisy -74.15273, readout-free -74.20863, readout-free + ZNE(1,3,5) -74.76032
      W4 p=1 cut <H_C> with ZNE(1,3,5): -5.46710 (raw -5.39491, noiseless -5.57279)
      two noisy Ourense devices behind MuxBackend: -5.394911563095 == single device -5.394911563095
[G] CPU vs GPU parity
    GpuInfo(NVIDIA GeForce RTX 3050 Ti Laptop GPU, sm_86, 3895 MiB total, 3803 MiB free, device 0 of 1)
    noiseless NATIVE_SV   12 quantities, GPU == CPU max |diff| 1.4e-14
    noiseless PTM_PAULI   12 quantities, GPU == CPU max |diff| 1.4e-14
    noiseless SUPEROP_2N  12 quantities, GPU == CPU max |diff| 4.3e-14
    Ourense   PTM_PAULI   12 quantities, GPU == CPU max |diff| 1.4e-14
    Ourense   SUPEROP_2N  12 quantities, GPU == CPU max |diff| 1.4e-14
    Ourense   TRAJECTORIES (4000 shots/group, independent seeds) 6 / 6 quantities (forged + cut), max |CPU - GPU| = 1.69 sigma
      W1 forged E  CPU -74.120451 +- 0.015234  GPU -74.152972 +- 0.015216
      W1 cut 4+4   CPU -73.178925 +- 0.885574  GPU -74.811358 +- 0.890298
      W1 cut 4x2   CPU -76.613960 +- 2.181613  GPU -74.795769 +- 2.171057
      W2 <A^2>     CPU 0.443692 +- 0.046349  GPU 0.557128 +- 0.048774
      W4 p=1       CPU -5.421932 +- 0.010575  GPU -5.400268 +- 0.010755
      W4 p=2       CPU -5.521907 +- 0.016251  GPU -5.527672 +- 0.016121
all demo checks passed in 314.5 s
```
