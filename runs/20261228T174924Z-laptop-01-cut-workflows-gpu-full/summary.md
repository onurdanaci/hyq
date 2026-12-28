# Run Summary — `20261228T174924Z-laptop-01-cut-workflows-gpu-full`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r027c-cut-workflows-gpu` · **Commit:** `ad36a22`
- **Exit Code:** `0` · **Walltime:** `501.693s`
- **Command:** `set -o pipefail; cd $HOME/hyq_work/qiskit_scaluq_c && export PATH=/usr/local/cuda/bin:$PATH && HYQ_USE_GPU=1 PYTHONPATH=py python3 examples/cut_forge_workflows.py 2>&1 | grep -vE '^      ' | tail -40`

## Output Tail (<= 45 lines)

```text
census: 185 terms = 1 identity + 28 A-only + 28 B-only + 128 A x B
    E_RHF -74.96292721   E_FCI (2a,2b sector, 36 x 36 Jacobi) -74.99542977   correlation 32.502558 mHa  (0.34 s)
    Track (a) 4Q+4Q forging, EDDINS_CZ x 3 layers (9 params), 8 COBYLA starts (91.6 s):
    Track (b) the same Schmidt state as one 8Q circuit: label prep in A, 2 CX copy it across the 4Q|4Q cut,
    local decode, then U (x) U. k_cuts 2, T^2 16, dedup 20 sub-circuits, max width 5Q, over MuxBackend(2 x 5Q):
    4 x 2Q generic RY-CZ circuit, 3 cut bridge CZs over MuxBackend(4 x 3Q): k_cuts 3, T^2 64, dedup 26, width 3Q
    (W1: 99.5 s)

[W2] 8Q VQLS: A = 2.5 I - 0.25 sum X - 0.20 (Z0Z1+Z2Z3+Z4Z5+Z6Z7) - 0.15 (Z1Z2+Z3Z4+Z5Z6), b = H^8|0>
    4 x 2Q blocks, 3 cut bridge CZs: k_cuts 3, T^2 64, dedup 26 sub-circuits, max width 3Q
    cost per sweep: 0.99836  0.74278  0.40537  0.27376  0.22417  0.20203  0.19226  0.18515  0.17947  (768 (num, den) evaluations, 7.0 s)
    fidelity |<x*|psi(theta*)>|^2 = 0.977535; equal-budget random control (768 draws): best-cost draw 0.1919, median 0.0004
    cut vs uncut 8Q (num, den) |diff| 2.5e-15; cost vs stdlib statevector |diff| 1.1e-14
    companion 4Q+4Q: k_cuts 1, T^2 4, dedup 6, width 5Q: cost 0.179468 (|d| vs 4 x 2Q 5.4e-15)
    (W2: 14.7 s)

[W3] 8Q real-time Krylov on a 3-cluster TFIM: J_intra 1.0, J_bridge 0.35 (cut), h_x 0.7, dt 0.40
    E0 (Lanczos) -7.448788, reference RY(0.65)^8: E -7.001416; only the 2 bridge RZZs per Trotter step are cut
    cut vs uncut 8Q Gram elements max |diff| 4.9e-14 (3.7 s); zero variational parameters
    Toeplitz shortcut H_d = <ref|H U^d|ref> (T_a = 1, T_b <= 64) at M = 4: -7.719420, below E0: not variational
    under Trotter error, so the exact two-sided Gram above is the one reported
    (W3: 11.7 s)

[W4] 8Q QAOA Max-Cut, 3 clusters (3+3+2: two triangles + a dimer, bridges (2,3), (5,6) at weight 0.5)
    exact Max-Cut 6.2000 (brute force over 256 cuts)
    4 x 2Q chain (4 dimers, 3 bridges, Max-Cut 5.5), p = 1 over MuxBackend of 4 x 3Q nodes: k_cuts 3, T^2 64, dedup 26, width 3Q
    (W4: 73.7 s)

[N] Noisy 5-qubit IBM Ourense (2019-09-29), SUPEROP_2N through the hyq compiler

[G] CPU vs GPU parity
    GpuInfo(NVIDIA GeForce RTX 3050 Ti Laptop GPU, sm_86, 3895 MiB total, 3799 MiB free, device 0 of 1)
    noiseless NATIVE_SV   12 quantities, GPU == CPU max |diff| 1.4e-14
    noiseless PTM_PAULI   12 quantities, GPU == CPU max |diff| 1.4e-14
    noiseless SUPEROP_2N  12 quantities, GPU == CPU max |diff| 4.3e-14
    Ourense   PTM_PAULI   12 quantities, GPU == CPU max |diff| 1.4e-14
    Ourense   SUPEROP_2N  12 quantities, GPU == CPU max |diff| 1.4e-14
    Ourense   TRAJECTORIES (4000 shots/group, independent seeds) 5 quantities, max |CPU - GPU| = 1.69 sigma

all demo checks passed in 501.3 s
```
