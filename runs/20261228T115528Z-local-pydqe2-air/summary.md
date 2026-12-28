# Run Summary — `20261228T115528Z-local-pydqe2-air`

- **Target:** `local` (`localhost`)
- **Round:** `r026b-py-dqe` · **Commit:** `5461261`
- **Exit Code:** `0` · **Walltime:** `210.572s`
- **Command:** `sh /private/tmp/claude-501/s/305095304063/scratchpad/r026b_run.sh /Users/odanaci/Dropbox/SURF/qiskit_scaluq_c 0`

## Output Tail (<= 45 lines)

```text
[demo-cpu]     unfiltered bath (control)       10   -0.08165   0.2722
[demo-cpu]     jump witness: mean ancilla jump rate 0.2282 over rounds 1-5 -> 0.0535 over rounds 6-10 (the bath finds
[demo-cpu]     less energy to remove; single rounds vary with the pool operator, so compare averages)
[demo-cpu] 
[demo-cpu] [2] 3-qubit XXZ triangle (XY 0.5, Z 0.4, h_z 0.2), from |000>  (E = +1.8, zero ground overlap)
[demo-cpu]     E0 -1.60000, gap 0.4000, pool {X_j, Y_j}, gap_est 0.4, tau 2
[demo-cpu]     DQELindblad (filtered)         anc   E          F_gs    jump
[demo-cpu]                                      0   +1.80000   0.0000    -
[demo-cpu]                                      1   -0.35924   0.0002  0.7145
[demo-cpu]                                      2   -1.01962   0.1058  0.3557
[demo-cpu]                                      3   -1.41440   0.6642  0.5967
[demo-cpu]                                      4   -1.44770   0.7706  0.1214
[demo-cpu]                                      5   -1.54056   0.9372  0.1759
[demo-cpu]                                      6   -1.56417   0.9692  0.0416
[demo-cpu]     unfiltered bath (control)        6   +1.52608   0.0043
[demo-cpu] 
[demo-cpu] [3] Mode A (Lindblad, filtered) vs Mode B (local weak-measurement, no filter)
[demo-cpu]     model                                      Mode A (R 6, {X_j, Y_j}) Mode B
[demo-cpu]     ferro Ising + Z field 3Q, |101> (E0 -3.50) E -3.49491 F 0.9984   E -3.50000 F 1.0000 (S 10, strength 1)
[demo-cpu]     XXZ triangle from |000> (E0 -1.60)         E -1.56417 F 0.9692   E -0.34196 F 0.4050 (S 12, defaults)
[demo-cpu]     frustration-free: every local term can be cooled at once, so Mode B is exact without any time
[demo-cpu]     evolution under H; frustrated: local projectors fight each other and Mode B only precools
[demo-cpu]     (63% of the gap closed), while Mode A's energy filter reaches the ground state
[demo-cpu] 
[demo-cpu] [4] One DQELocal step on the triangle (system q0..q2, ancilla q3):
[demo-cpu]     q0: -------------[X:P(π/4)]--*--
[demo-cpu]                          |       |
[demo-cpu]     q1: ----------------[X]------+--
[demo-cpu]                          |       |
[demo-cpu]     q2: -----------------+-------+--
[demo-cpu]                          |       |
[demo-cpu]     q3: --[RY(π/4)]-----[Y]------*--
[demo-cpu] 
[demo-cpu] [5] Noisy resilience: 2Q problem  H = Z0Z1 + 0.7 (X0 + X1) + 0.2 Z0, pool {Y0, Z1}, R 3 (N 5) on Ourense
[demo-cpu]     noiseless                          +1.2000  -0.4926  -0.7258  -1.2357
[demo-cpu]     Ourense PTM_PAULI                  +1.1221  +0.1769  +0.2025  +0.1621
[demo-cpu]     Ourense SUPEROP_2N                 +1.1221  +0.1769  +0.2025  +0.1621
[demo-cpu]     Ourense TRAJECTORIES (4000 shots/group) +1.1017  +0.2031  +0.2005  +0.1420  (final +- 0.0229)
[demo-cpu]     the bath keeps removing energy under noise; gate errors set a floor above E0 = -1.7649
[demo-cpu] 
[demo-cpu] [6] CPU vs GPU parity
[demo-cpu]     no CUDA device: skipped
[demo-cpu] 
[demo-cpu] all demo checks passed in 9.8 s
r026b fleet run: all steps passed
```
