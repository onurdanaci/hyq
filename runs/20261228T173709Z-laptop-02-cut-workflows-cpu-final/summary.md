# Run Summary — `20261228T173709Z-laptop-02-cut-workflows-cpu-final`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r027c-cut-workflows-gpu` · **Commit:** `ad36a22`
- **Exit Code:** `0` · **Walltime:** `35.492s`
- **Command:** `set -o pipefail; cd $HOME/hyq_work/qiskit_scaluq_c && md5 -q examples/cut_forge_workflows.py && HYQ_USE_GPU=0 PYTHONPATH=py python3 examples/cut_forge_workflows.py 2>&1 | tail -44 && make -s test-examples 2>&1 | grep -E 'passed|FAIL|failed' | tail -12`

## Output Tail (<= 45 lines)

```text
      cut vs uncut 8Q at 5 parameter points: max |diff| 1.7e-13
    4 x 2Q generic RY-CZ circuit, 3 cut bridge CZs over MuxBackend(4 x 3Q): k_cuts 3, T^2 64, dedup 26, width 3Q
      HOMOTOPY block VQE (10 sweeps): E -74.96212758, 0.7996 mHa above RHF (the determinant is a stationary point of this
      number-breaking ansatz, so it routes and reconstructs exactly but finds no correlation); |cut - 8Q| 1.1e-13
    (W1: 4.3 s)

[W2] 8Q VQLS: A = 2.5 I - 0.25 sum X - 0.20 (Z0Z1+Z2Z3+Z4Z5+Z6Z7) - 0.15 (Z1Z2+Z3Z4+Z5Z6), b = H^8|0>
    4 x 2Q blocks, 3 cut bridge CZs: k_cuts 3, T^2 64, dedup 26 sub-circuits, max width 3Q
    cost per sweep: 0.99836  0.74278  0.40537  0.27376  0.22417  0.20203  0.19226  0.18515  0.17947  (768 (num, den) evaluations, 0.2 s)
    fidelity |<x*|psi(theta*)>|^2 = 0.977535; equal-budget random control (768 draws): best-cost draw 0.1919, median 0.0004
    cut vs uncut 8Q (num, den) |diff| 2.0e-15; cost vs stdlib statevector |diff| 8.3e-15
    companion 4Q+4Q: k_cuts 1, T^2 4, dedup 6, width 5Q: cost 0.179468 (|d| vs 4 x 2Q 1.1e-14)
    (W2: 0.9 s)

[W3] 8Q real-time Krylov on a 3-cluster TFIM: J_intra 1.0, J_bridge 0.35 (cut), h_x 0.7, dt 0.40
    E0 (Lanczos) -7.448788, reference RY(0.65)^8: E -7.001416; only the 2 bridge RZZs per Trotter step are cut
        M k_cut(max)    T_a T_b    width                E_QKD  err removed
        2          2         16       4Q            -7.186132        41.3%
        3          4        256       4Q            -7.197681        43.9%
        4          6       4096       4Q            -7.217007        48.2%
    cut vs uncut 8Q Gram elements max |diff| 2.4e-14 (0.2 s); zero variational parameters
    Toeplitz shortcut H_d = <ref|H U^d|ref> (T_a = 1, T_b <= 64) at M = 4: -7.719420, below E0: not variational
    under Trotter error, so the exact two-sided Gram above is the one reported
    (W3: 4.8 s)

[W4] 8Q QAOA Max-Cut, 3 clusters (3+3+2: two triangles + a dimer, bridges (2,3), (5,6) at weight 0.5)
    exact Max-Cut 6.2000 (brute force over 256 cuts)
       p  k_cut   T^2  dedup  width        <H_C>   ratio  |cut-8Q|
       1      2    16     16     4Q    -5.572792  0.8988   1.8e-15
       2      4   256    156     4Q    -5.846103  0.9429   8.9e-15
    4 x 2Q chain (4 dimers, 3 bridges, Max-Cut 5.5), p = 1 over MuxBackend of 4 x 3Q nodes: k_cuts 3, T^2 64, dedup 26, width 3Q
      <H_C> -4.523716, ratio 0.8225, |cut - 8Q| 3.6e-15, 3146 sub-circuits run
    (W4: 0.7 s)

[N] Noisy 5-qubit IBM Ourense (2019-09-29), SUPEROP_2N through the hyq compiler
      quantity (register)                   noiseless        noisy readout-free   ReadoutFix (shots)   sigma
      W4 p=1 cut <H_C> (4Q)                  -5.57279     -5.39495     -5.49027     -5.49293 +- 0.0045   0.59
      W1 4+4 cut <H> (5Q)                   -74.99412    -73.86403    -73.92703    -74.27833 +- 0.4513   0.78
      W1 forged E (4Q): noiseless -74.99412, noisy -74.15273, readout-free -74.20863, readout-free + ZNE(1,3,5) -74.76032
      W4 p=1 cut <H_C> with ZNE(1,3,5): -5.46710 (raw -5.39495, noiseless -5.57279)
      two noisy Ourense devices behind MuxBackend: -5.394946118876 == single device -5.394946118876

all demo checks passed in 11.4 s
all demo checks passed in 6.2 s
all demo checks passed in 11.4 s
```
