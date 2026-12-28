# Run Summary — `20261228T173709Z-laptop-01-cut-workflows-gpu-default`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r027c-cut-workflows-gpu` · **Commit:** `ad36a22`
- **Exit Code:** `0` · **Walltime:** `735.224s`
- **Command:** `set -o pipefail; cd $HOME/hyq_work/qiskit_scaluq_c && export PATH=/usr/local/cuda/bin:$PATH && md5sum examples/cut_forge_workflows.py && PYTHONPATH=py python3 examples/cut_forge_workflows.py 2>&1 | tail -44 && make -s test-examples 2>&1 | grep -E 'passed|FAIL|failed' | tail -12`

## Output Tail (<= 45 lines)

```text
    fidelity |<x*|psi(theta*)>|^2 = 0.977535; equal-budget random control (768 draws): best-cost draw 0.1919, median 0.0004
    cut vs uncut 8Q (num, den) |diff| 2.3e-15; cost vs stdlib statevector |diff| 7.7e-15
    companion 4Q+4Q: k_cuts 1, T^2 4, dedup 6, width 5Q: cost 0.179468 (|d| vs 4 x 2Q 1.2e-14)
    (W2: 1.7 s)

[W3] 8Q real-time Krylov on a 3-cluster TFIM: J_intra 1.0, J_bridge 0.35 (cut), h_x 0.7, dt 0.40
    E0 (Lanczos) -7.448788, reference RY(0.65)^8: E -7.001416; only the 2 bridge RZZs per Trotter step are cut
        M k_cut(max)    T_a T_b    width                E_QKD  err removed
        2          2         16       4Q            -7.186132        41.3%
        3          4        256       4Q            -7.197681        43.9%
        4          6       4096       4Q            -7.217007        48.2%
    cut vs uncut 8Q Gram elements max |diff| 2.3e-14 (0.5 s); zero variational parameters
    Toeplitz shortcut H_d = <ref|H U^d|ref> (T_a = 1, T_b <= 64) at M = 4: -7.719420, below E0: not variational
    under Trotter error, so the exact two-sided Gram above is the one reported
    (W3: 8.1 s)

[W4] 8Q QAOA Max-Cut, 3 clusters (3+3+2: two triangles + a dimer, bridges (2,3), (5,6) at weight 0.5)
    exact Max-Cut 6.2000 (brute force over 256 cuts)
       p  k_cut   T^2  dedup  width        <H_C>   ratio  |cut-8Q|
       1      2    16     16     4Q    -5.572792  0.8988   8.9e-16
       2      4   256    156     4Q    -5.846103  0.9429   0.0e+00
    4 x 2Q chain (4 dimers, 3 bridges, Max-Cut 5.5), p = 1 over MuxBackend of 4 x 3Q nodes: k_cuts 3, T^2 64, dedup 26, width 3Q
      <H_C> -4.523716, ratio 0.8225, |cut - 8Q| 4.4e-15, 3848 sub-circuits run
    (W4: 1.5 s)

[N] Noisy 5-qubit IBM Ourense (2019-09-29), SUPEROP_2N through the hyq compiler
      quantity (register)                   noiseless        noisy readout-free   ReadoutFix (shots)   sigma
      W4 p=1 cut <H_C> (4Q)                  -5.57279     -5.39491     -5.49023     -5.49553 +- 0.0045   1.17
      W1 4+4 cut <H> (5Q)                   -74.99412    -73.86401    -73.92702    -74.27818 +- 0.4513   0.78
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
    Ourense   TRAJECTORIES (4000 shots/group, independent seeds) 5 quantities, max |CPU - GPU| = 1.69 sigma

all demo checks passed in 319.0 s
all demo checks passed in 52.0 s
all demo checks passed in 327.5 s
```
