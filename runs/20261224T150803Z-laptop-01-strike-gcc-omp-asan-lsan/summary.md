# Run Summary — `20261224T150803Z-laptop-01-strike-gcc-omp-asan-lsan`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r016-alg-qaoa` · **Commit:** `c01fda4`
- **Exit Code:** `0` · **Walltime:** `319.96s`
- **Command:** `cd ~/hyq_work/qiskit_scaluq_c && sh ~/hyq_work/r016_gates.sh so`

## Output Tail (<= 45 lines)

```text
All library #include boundaries and domain-word firewalls verified clean.
sim checks: 48552, failures: 0
R003 KILL GATE: PASS
  parity: 36 configurations x 3 engines; worst table 4.33e-15, superop 4.44e-16, DIRECT_PTM plug-in 7.11e-15
test_cal: 517 checks, 0 failures (17.2 s)
py_bindings checks: 149, failures: 0
All library #include boundaries and domain-word firewalls verified clean.
vqls checks: 4778, failures: 0
R005 KILL GATE: PASS
vqe+skqd checks: 73, failures: 0
R006 KILL GATE: PASS
rtqkls checks: 95, failures: 0
R007 KILL GATE: PASS
hhl checks: 202, failures: 0
R008 KILL GATE: PASS
qkernel checks: 213, failures: 0
R009 KILL GATE: PASS
  parity: 1Q..4Q amplitudes 1.08e-15, energy 4.22e-15; XY_RING worst Hamming leakage 2.52e-32 (n = 2, 3, 4, 8)
  replay: SPSA + shots (2048/eval, 512 final) bitwise identical; <H_C> = 1.6672 +- 0.0882, decoded z=150
  M_8 p=2: <H_C> = -8.377098, ratio 0.9473 (p=0 / uniform 0.5862), decoded z=210 cut cost -9.6 = C_min -9.6, max cut 11.6
  M_8 p=3: <H_C> = -9.273847, ratio 0.9859 (p=0 / uniform 0.5862), decoded z=180 cut cost -9.6 = C_min -9.6, max cut 11.6
  exact cover p=3 MIXER_X      : <H_C> = 4.2965 (uniform over all z 10.0000), decoded z=75 C(z) = 0
  exact cover p=3 MIXER_XY_RING: <H_C> = 6.5276 (uniform over weight 4 7.8571), decoded z=75 C(z) = 0
test_qaoa: 583 checks, 0 failures
vqls checks: 4778, failures: 0
R005 KILL GATE: PASS
vqe+skqd checks: 73, failures: 0
R006 KILL GATE: PASS
rtqkls checks: 95, failures: 0
R007 KILL GATE: PASS
hhl checks: 202, failures: 0
R008 KILL GATE: PASS
qkernel checks: 213, failures: 0
R009 KILL GATE: PASS
  parity: 1Q..4Q amplitudes 1.08e-15, energy 4.22e-15; XY_RING worst Hamming leakage 2.52e-32 (n = 2, 3, 4, 8)
  replay: SPSA + shots (2048/eval, 512 final) bitwise identical; <H_C> = 1.6672 +- 0.0882, decoded z=150
  M_8 p=2: <H_C> = -8.377098, ratio 0.9473 (p=0 / uniform 0.5862), decoded z=210 cut cost -9.6 = C_min -9.6, max cut 11.6
  M_8 p=3: <H_C> = -9.273847, ratio 0.9859 (p=0 / uniform 0.5862), decoded z=180 cut cost -9.6 = C_min -9.6, max cut 11.6
  exact cover p=3 MIXER_X      : <H_C> = 4.2965 (uniform over all z 10.0000), decoded z=75 C(z) = 0
  exact cover p=3 MIXER_XY_RING: <H_C> = 6.5276 (uniform over weight 4 7.8571), decoded z=75 C(z) = 0
test_qaoa: 583 checks, 0 failures
  M_8 p=2: <H_C> = -7.972753, ratio 0.9299, decoded z=165 (cost -9.6 = C_min)
  exact cover p=3 XY_RING: <H_C> = 6.2865, decoded z=75 C = 0.0
test_qaoa.py: 43 checks, 0 failures
exit=0
```
