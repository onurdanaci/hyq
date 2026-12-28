# Run Summary — `20261228T172132Z-laptop-02-cut-workflows-cpu-examples`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r027c-cut-workflows-gpu` · **Commit:** `b0de444`
- **Exit Code:** `0` · **Walltime:** `28.184s`
- **Command:** `set -o pipefail; cd $HOME/hyq_work/qiskit_scaluq_c && HYQ_USE_GPU=0 PYTHONPATH=py python3 examples/cut_forge_workflows.py 2>&1 | tail -45 && make -s test-examples 2>&1 | grep -E '^== |passed|FAIL|failed' | tail -12`

## Output Tail (<= 45 lines)

```text

[W3] 8Q real-time Krylov on a 3-cluster TFIM: J_intra 1.0, J_bridge 0.35 (cut), h_x 0.7, dt 0.40
    E0 (Lanczos) -7.448788, reference RY(0.65)^8: E -7.001416; only the 2 bridge RZZs per Trotter step are cut
        M k_cut(max)    T_a T_b    width                E_QKD  err removed
        2          2         16       4Q            -7.186132        41.3%
        3          4        256       4Q            -7.197681        43.9%
        4          6       4096       4Q            -7.217007        48.2%
    cut vs uncut 8Q Gram elements max |diff| 2.4e-14 (0.2 s); zero variational parameters
    Toeplitz shortcut H_d = <ref|H U^d|ref> (T_a = 1, T_b <= 64) at M = 4: -7.719420, below E0: not variational
    under Trotter error, so the exact two-sided Gram above is the one reported
    (W3: 4.7 s)

[W4] 8Q QAOA Max-Cut, 3 clusters (3+3+2: two triangles + a dimer, bridges (2,3), (5,6) at weight 0.5)
    exact Max-Cut 6.2000 (brute force over 256 cuts)
       p  k_cut   T^2  dedup  width        <H_C>   ratio  |cut-8Q|
       1      2    16     16     4Q    -5.572792  0.8988   1.8e-15
       2      4   256    156     4Q    -5.846103  0.9429   8.9e-15
    4 x 2Q chain (4 dimers, 3 bridges, Max-Cut 5.5), p = 1 over MuxBackend of 4 x 3Q nodes: k_cuts 3, T^2 64, dedup 26, width 3Q
      <H_C> -4.523716, ratio 0.8225, |cut - 8Q| 3.6e-15, 3146 sub-circuits run
    (W4: 0.6 s)

[N] Noisy 5-qubit IBM Ourense (2019-09-29), SUPEROP_2N through the hyq compiler
      quantity (register)                   noiseless        noisy readout-free   ReadoutFix (shots)   sigma
      W4 p=1 cut <H_C> (4Q)                  -5.57279     -5.39495     -5.49027     -5.49293 +- 0.0045   0.59
      W1 4+4 cut <H> (5Q)                   -74.96283    -74.79659    -74.88715    -74.44192 +- 0.6910   0.64
      W1 forged E (4Q): noiseless -74.99412, noisy -74.15273, readout-free -74.20863, readout-free + ZNE(1,3,5) -74.76032
      W4 p=1 cut <H_C> with ZNE(1,3,5): -5.46710 (raw -5.39495, noiseless -5.57279)
      two noisy Ourense devices behind MuxBackend: -5.394946118876 == single device -5.394946118876

[G] CPU vs GPU parity
    no CUDA device: skipped

all demo checks passed in 8.0 s
== c_hydraulic_vqls (O2 + UBSan)
== c_molecule_vqe_skqd (O2 + UBSan)
== c_gpu_bench (O2 + UBSan)
== py_ourense_qkernel.py
== py_fault_tolerant_vqe.py
== py_gpu_quickstart.py
== py_gpu_all_algorithms.py
== vqa_optimizer_shootout.py
== dqe_cooling_demo.py
all demo checks passed in 6.2 s
== cut_forge_workflows.py
all demo checks passed in 8.2 s
```
