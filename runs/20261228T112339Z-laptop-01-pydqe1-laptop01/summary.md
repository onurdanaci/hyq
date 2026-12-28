# Run Summary — `20261228T112339Z-laptop-01-pydqe1-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r026b-py-dqe` · **Commit:** `5461261`
- **Exit Code:** `0` · **Walltime:** `449.853s`
- **Command:** `sh ~/hyq_work/r026b_run.sh ~/hyq_work/qiskit_scaluq_c 1`

## Output Tail (<= 45 lines)

```text
[demo-gpu]     less energy to remove; single rounds vary with the pool operator, so compare averages)
[demo-gpu] 
[demo-gpu] [2] 3-qubit XXZ triangle (XY 0.5, Z 0.4, h_z 0.2), from |000>  (E = +1.8, zero ground overlap)
[demo-gpu]     E0 -1.60000, gap 0.4000, pool {X_j, Y_j}, gap_est 0.4, tau 2
[demo-gpu]     DQELindblad (filtered)         anc   E          F_gs    jump
[demo-gpu]                                      0   +1.80000   0.0000    -
[demo-gpu]                                      1   -0.35924   0.0002  0.7145
[demo-gpu]                                      2   -1.01962   0.1058  0.3557
[demo-gpu]                                      3   -1.41440   0.6642  0.5967
[demo-gpu]                                      4   -1.44770   0.7706  0.1214
[demo-gpu]                                      5   -1.54056   0.9372  0.1759
[demo-gpu]                                      6   -1.56417   0.9692  0.0416
[demo-gpu]     unfiltered bath (control)        6   +1.52608   0.0043
[demo-gpu] 
[demo-gpu] [3] Mode A (Lindblad, filtered) vs Mode B (local weak-measurement, no filter)
[demo-gpu]     model                                      Mode A (R 6, {X_j, Y_j}) Mode B
[demo-gpu]     ferro Ising + Z field 3Q, |101> (E0 -3.50) E -3.49491 F 0.9984   E -3.50000 F 1.0000 (S 10, strength 1)
[demo-gpu]     XXZ triangle from |000> (E0 -1.60)         E -1.56417 F 0.9692   E -0.34196 F 0.4050 (S 12, defaults)
[demo-gpu]     frustration-free: every local term can be cooled at once, so Mode B is exact without any time
[demo-gpu]     evolution under H; frustrated: local projectors fight each other and Mode B only precools
[demo-gpu]     (63% of the gap closed), while Mode A's energy filter reaches the ground state
[demo-gpu] 
[demo-gpu] [4] One DQELocal step on the triangle (system q0..q2, ancilla q3):
[demo-gpu]     q0: -------------[X:P(π/4)]--*--
[demo-gpu]                          |       |
[demo-gpu]     q1: ----------------[X]------+--
[demo-gpu]                          |       |
[demo-gpu]     q2: -----------------+-------+--
[demo-gpu]                          |       |
[demo-gpu]     q3: --[RY(π/4)]-----[Y]------*--
[demo-gpu] 
[demo-gpu] [5] Noisy resilience: 2Q problem  H = Z0Z1 + 0.7 (X0 + X1) + 0.2 Z0, pool {Y0, Z1}, R 3 (N 5) on Ourense
[demo-gpu]     noiseless                          +1.2000  -0.4926  -0.7258  -1.2357
[demo-gpu]     Ourense PTM_PAULI                  +1.1221  +0.1769  +0.2025  +0.1621
[demo-gpu]     Ourense SUPEROP_2N                 +1.1221  +0.1769  +0.2025  +0.1621
[demo-gpu]     Ourense TRAJECTORIES (4000 shots/group) +1.1017  +0.2031  +0.2005  +0.1420  (final +- 0.0229)
[demo-gpu]     the bath keeps removing energy under noise; gate errors set a floor above E0 = -1.7649
[demo-gpu] 
[demo-gpu] [6] CPU vs GPU parity
[demo-gpu]     NATIVE_SV   GPU == CPU  max |diff| 1.3e-12
[demo-gpu]     PTM_PAULI   GPU == CPU  max |diff| 6.4e-15
[demo-gpu]     SUPEROP_2N  GPU == CPU  max |diff| 2.5e-13
[demo-gpu] 
[demo-gpu] all demo checks passed in 49.0 s
r026b fleet run: all steps passed
```
