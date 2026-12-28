# Run Summary — `20261228T172124Z-laptop-01-cut-workflows-gpu`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r027c-cut-workflows-gpu` · **Commit:** `b0de444`
- **Exit Code:** `0` · **Walltime:** `451.239s`
- **Command:** `set -o pipefail; cd $HOME/hyq_work/qiskit_scaluq_c && export PATH=/usr/local/cuda/bin:$PATH && nvidia-smi --query-gpu=name,driver_version --format=csv,noheader && HYQ_USE_GPU=1 PYTHONPATH=py python3 examples/cut_forge_workflows.py 2>&1 | tee /tmp/q027c_gpu.log | tail -40`

## Output Tail (<= 45 lines)

```text
NVIDIA GeForce RTX 3050 Ti Laptop GPU, 550.144.03
    (W2: 14.6 s)

[W3] 8Q real-time Krylov on a 3-cluster TFIM: J_intra 1.0, J_bridge 0.35 (cut), h_x 0.7, dt 0.40
    E0 (Lanczos) -7.448788, reference RY(0.65)^8: E -7.001416; only the 2 bridge RZZs per Trotter step are cut
        M k_cut(max)    T_a T_b    width                E_QKD  err removed
        2          2         16       4Q            -7.186132        41.3%
        3          4        256       4Q            -7.197681        43.9%
        4          6       4096       4Q            -7.217007        48.2%
    cut vs uncut 8Q Gram elements max |diff| 4.9e-14 (3.6 s); zero variational parameters
    Toeplitz shortcut H_d = <ref|H U^d|ref> (T_a = 1, T_b <= 64) at M = 4: -7.719420, below E0: not variational
    under Trotter error, so the exact two-sided Gram above is the one reported
    (W3: 10.9 s)

[W4] 8Q QAOA Max-Cut, 3 clusters (3+3+2: two triangles + a dimer, bridges (2,3), (5,6) at weight 0.5)
    exact Max-Cut 6.2000 (brute force over 256 cuts)
       p  k_cut   T^2  dedup  width        <H_C>   ratio  |cut-8Q|
       1      2    16     16     4Q    -5.572792  0.8988   3.6e-15
       2      4   256    156     4Q    -5.846103  0.9429   1.2e-14
    4 x 2Q chain (4 dimers, 3 bridges, Max-Cut 5.5), p = 1 over MuxBackend of 4 x 3Q nodes: k_cuts 3, T^2 64, dedup 26, width 3Q
      <H_C> -4.523716, ratio 0.8225, |cut - 8Q| 6.2e-15, 3848 sub-circuits run
    (W4: 75.3 s)

[N] Noisy 5-qubit IBM Ourense (2019-09-29), SUPEROP_2N through the hyq compiler
      quantity (register)                   noiseless        noisy readout-free   ReadoutFix (shots)   sigma
      W4 p=1 cut <H_C> (4Q)                  -5.57279     -5.39495     -5.49027     -5.49293 +- 0.0045   0.59
      W1 4+4 cut <H> (5Q)                   -74.96284    -74.79637    -74.88697    -74.44190 +- 0.6907   0.64
      W1 forged E (4Q): noiseless -74.99412, noisy -74.15295, readout-free -74.20885, readout-free + ZNE(1,3,5) -74.76033
      W4 p=1 cut <H_C> with ZNE(1,3,5): -5.46710 (raw -5.39495, noiseless -5.57279)
      two noisy Ourense devices behind MuxBackend: -5.394946118018 == single device -5.394946118018

[G] CPU vs GPU parity
    GpuInfo(NVIDIA GeForce RTX 3050 Ti Laptop GPU, sm_86, 3895 MiB total, 3799 MiB free, device 0 of 1)
    noiseless NATIVE_SV   12 quantities, GPU == CPU max |diff| 1.3e-14
    noiseless PTM_PAULI   12 quantities, GPU == CPU max |diff| 4.4e-15
    noiseless SUPEROP_2N  12 quantities, GPU == CPU max |diff| 2.8e-14
    Ourense   PTM_PAULI   12 quantities, GPU == CPU max |diff| 1.4e-14
    Ourense   SUPEROP_2N  12 quantities, GPU == CPU max |diff| 2.8e-14
    Ourense   TRAJECTORIES (4000 shots/group, independent seeds) 5 quantities, max |CPU - GPU| = 1.69 sigma

all demo checks passed in 450.7 s
```
