# Unfiltered step logs

The shared step() helper echoes only lines matching its keyword list, which hides the test notes (measured values) and the other alg suites. These are those step logs, copied after the run.

```text
== dqe
  note: Mode B circuit vs host Kraus iteration (n = 1..3, 18 cases): max entry error 4.11e-15
  note: item 3 STRANG, A = X0 + Z0/2 (anticommuting): errs 2.00e-05 4.83e-06 1.11e-06 2.29e-07 ratios 4.15 4.34 4.85
  note: G1 STRANG (k_t=64) errs 8.48e-05 2.10e-05 5.08e-06 1.18e-06 ratios 4.04 4.13 4.30
  note: G1 FIRST  (k_t=64) errs 1.43e-02 7.24e-03 3.64e-03 1.83e-03 ratios 1.98 1.99 1.99
  note: G2 blueprint defaults (pool {Z,X,Y}, tau 1): E6 -1.4708 F_gs 0.712 closed 0.917 (below the gate: disclosed)
  note: G2 pool {Y0, Z1}, tau 1, R 6 (N 8): E6 -1.6090 F_gs 0.8948 closed 0.9558 control -0.1272 margin 1.4818
  note: G3 triangle blueprint defaults: E6 -1.0686 F_gs 0.015 (auto gap 1.2 >> true gap 0.4: below the gate, disclosed)
  note: G3 triangle (pool X0 Y0 X1 Y1 X2 Y2, gap_est 0.4, tau 2, R 6, N 9): E6 -1.5642 F_gs 0.9692
  note: G3 J1-J2 blueprint defaults (tau 1): E6 -2.1881 F_gs 0.552 (below the gate, disclosed)
  note: G3 J1-J2 (default pool, tau 2, R 6, N 10): E6 -2.5077 F_gs 0.7419
  note: G3 6Q TFIM (defaults, R 4, N 10): 5.0000 -> 4.6469 -> 3.7029 -> 2.9514 -> 2.8328 (E0 -5.5220)
  note: G3 Mode B ferro 3Q (strength 1, S 10, N 13) from |101>: E -3.500000000000 (E0 -3.5)
  note: G4 20000 shots/clique: E -0.72012 +- 0.00999 vs exact -0.72576 (0.56 sigma)
  note: item 6: 6Q J1-J2 Mode B: checkpoint widths 6, 33, 60; 16-qubit oracle stops with rc -2 after 1 checkpoint(s)
  note: item 7: triangle Mode B per-step E (B 12): 1.800 1.449 1.200 0.786 0.562 0.245 0.102 -0.138 -0.268 -0.350 -0.371 -0.390 -0.342 -0.475; 1 uphill steps
test_dqe: 146 passed, 0 failed
== dqe-asan
  note: Mode B circuit vs host Kraus iteration (n = 1..3, 18 cases): max entry error 4.11e-15
  note: item 3 STRANG, A = X0 + Z0/2 (anticommuting): errs 2.00e-05 4.83e-06 1.11e-06 2.29e-07 ratios 4.15 4.34 4.85
  note: G1 STRANG (k_t=64) errs 8.48e-05 2.10e-05 5.08e-06 1.18e-06 ratios 4.04 4.13 4.30
  note: G1 FIRST  (k_t=64) errs 1.43e-02 7.24e-03 3.64e-03 1.83e-03 ratios 1.98 1.99 1.99
  note: G2 blueprint defaults (pool {Z,X,Y}, tau 1): E6 -1.4708 F_gs 0.712 closed 0.917 (below the gate: disclosed)
  note: G2 pool {Y0, Z1}, tau 1, R 6 (N 8): E6 -1.6090 F_gs 0.8948 closed 0.9558 control -0.1272 margin 1.4818
  note: G3 triangle blueprint defaults: E6 -1.0686 F_gs 0.015 (auto gap 1.2 >> true gap 0.4: below the gate, disclosed)
  note: G3 triangle (pool X0 Y0 X1 Y1 X2 Y2, gap_est 0.4, tau 2, R 6, N 9): E6 -1.5642 F_gs 0.9692
  note: G3 J1-J2 blueprint defaults (tau 1): E6 -2.1881 F_gs 0.552 (below the gate, disclosed)
  note: G3 J1-J2 (default pool, tau 2, R 6, N 10): E6 -2.5077 F_gs 0.7419
  note: G3 6Q TFIM (defaults, R 4, N 10): 5.0000 -> 4.6469 -> 3.7029 -> 2.9514 -> 2.8328 (E0 -5.5220)
  note: G3 Mode B ferro 3Q (strength 1, S 10, N 13) from |101>: E -3.500000000000 (E0 -3.5)
  note: G4 20000 shots/clique: E -0.72012 +- 0.00999 vs exact -0.72576 (0.56 sigma)
  note: item 6: 6Q J1-J2 Mode B: checkpoint widths 6, 33, 60; 16-qubit oracle stops with rc -2 after 1 checkpoint(s)
  note: item 7: triangle Mode B per-step E (B 12): 1.800 1.449 1.200 0.786 0.562 0.245 0.102 -0.138 -0.268 -0.350 -0.371 -0.390 -0.342 -0.475; 1 uphill steps
test_dqe: 146 passed, 0 failed
== dqe-ubsan
  note: Mode B circuit vs host Kraus iteration (n = 1..3, 18 cases): max entry error 4.11e-15
  note: item 3 STRANG, A = X0 + Z0/2 (anticommuting): errs 2.00e-05 4.83e-06 1.11e-06 2.29e-07 ratios 4.15 4.34 4.85
  note: G1 STRANG (k_t=64) errs 8.48e-05 2.10e-05 5.08e-06 1.18e-06 ratios 4.04 4.13 4.30
  note: G1 FIRST  (k_t=64) errs 1.43e-02 7.24e-03 3.64e-03 1.83e-03 ratios 1.98 1.99 1.99
  note: G2 blueprint defaults (pool {Z,X,Y}, tau 1): E6 -1.4708 F_gs 0.712 closed 0.917 (below the gate: disclosed)
  note: G2 pool {Y0, Z1}, tau 1, R 6 (N 8): E6 -1.6090 F_gs 0.8948 closed 0.9558 control -0.1272 margin 1.4818
  note: G3 triangle blueprint defaults: E6 -1.0686 F_gs 0.015 (auto gap 1.2 >> true gap 0.4: below the gate, disclosed)
  note: G3 triangle (pool X0 Y0 X1 Y1 X2 Y2, gap_est 0.4, tau 2, R 6, N 9): E6 -1.5642 F_gs 0.9692
  note: G3 J1-J2 blueprint defaults (tau 1): E6 -2.1881 F_gs 0.552 (below the gate, disclosed)
  note: G3 J1-J2 (default pool, tau 2, R 6, N 10): E6 -2.5077 F_gs 0.7419
  note: G3 6Q TFIM (defaults, R 4, N 10): 5.0000 -> 4.6469 -> 3.7029 -> 2.9514 -> 2.8328 (E0 -5.5220)
  note: G3 Mode B ferro 3Q (strength 1, S 10, N 13) from |101>: E -3.500000000000 (E0 -3.5)
  note: G4 20000 shots/clique: E -0.72012 +- 0.00999 vs exact -0.72576 (0.56 sigma)
  note: item 6: 6Q J1-J2 Mode B: checkpoint widths 6, 33, 60; 16-qubit oracle stops with rc -2 after 1 checkpoint(s)
  note: item 7: triangle Mode B per-step E (B 12): 1.800 1.449 1.200 0.786 0.562 0.245 0.102 -0.138 -0.268 -0.350 -0.371 -0.390 -0.342 -0.475; 1 uphill steps
test_dqe: 146 passed, 0 failed
== alg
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
test_qaoa: 591 checks, 0 failures
test_shadows: 30277 checks, 0 failures
test_primitives: 234 checks, 0 failures
test_ansatz: 1201 checks, 0 failures
PASS: 144 checks, 0 failures
PASS: 264 checks, 0 failures
test_grad: 281 passed, 0 failed
  note: Mode B circuit vs host Kraus iteration (n = 1..3, 18 cases): max entry error 4.11e-15
  note: item 3 STRANG, A = X0 + Z0/2 (anticommuting): errs 2.00e-05 4.83e-06 1.11e-06 2.29e-07 ratios 4.15 4.34 4.85
  note: G1 STRANG (k_t=64) errs 8.48e-05 2.10e-05 5.08e-06 1.18e-06 ratios 4.04 4.13 4.30
  note: G1 FIRST  (k_t=64) errs 1.43e-02 7.24e-03 3.64e-03 1.83e-03 ratios 1.98 1.99 1.99
  note: G2 blueprint defaults (pool {Z,X,Y}, tau 1): E6 -1.4708 F_gs 0.712 closed 0.917 (below the gate: disclosed)
  note: G2 pool {Y0, Z1}, tau 1, R 6 (N 8): E6 -1.6090 F_gs 0.8948 closed 0.9558 control -0.1272 margin 1.4818
  note: G3 triangle blueprint defaults: E6 -1.0686 F_gs 0.015 (auto gap 1.2 >> true gap 0.4: below the gate, disclosed)
  note: G3 triangle (pool X0 Y0 X1 Y1 X2 Y2, gap_est 0.4, tau 2, R 6, N 9): E6 -1.5642 F_gs 0.9692
  note: G3 J1-J2 blueprint defaults (tau 1): E6 -2.1881 F_gs 0.552 (below the gate, disclosed)
  note: G3 J1-J2 (default pool, tau 2, R 6, N 10): E6 -2.5077 F_gs 0.7419
  note: G3 6Q TFIM (defaults, R 4, N 10): 5.0000 -> 4.6469 -> 3.7029 -> 2.9514 -> 2.8328 (E0 -5.5220)
  note: G3 Mode B ferro 3Q (strength 1, S 10, N 13) from |101>: E -3.500000000000 (E0 -3.5)
  note: G4 20000 shots/clique: E -0.72012 +- 0.00999 vs exact -0.72576 (0.56 sigma)
  note: item 6: 6Q J1-J2 Mode B: checkpoint widths 6, 33, 60; 16-qubit oracle stops with rc -2 after 1 checkpoint(s)
  note: item 7: triangle Mode B per-step E (B 12): 1.800 1.449 1.200 0.786 0.562 0.245 0.102 -0.138 -0.268 -0.350 -0.371 -0.390 -0.342 -0.475; 1 uphill steps
test_dqe: 146 passed, 0 failed
== engine
  note: Mode B circuit vs host Kraus iteration (n = 1..3, 18 cases): max entry error 4.11e-15
  note: G1 STRANG (k_t=64) errs 8.48e-05 2.10e-05 5.08e-06 1.18e-06 ratios 4.04 4.13 4.30
  note: G1 FIRST  (k_t=64) errs 1.43e-02 7.24e-03 3.64e-03 1.83e-03 ratios 1.98 1.99 1.99
  note: G2 blueprint defaults (pool {Z,X,Y}, tau 1): E6 -1.4708 F_gs 0.712 closed 0.917 (below the gate: disclosed)
  note: G2 pool {Y0, Z1}, tau 1, R 6 (N 8): E6 -1.6090 F_gs 0.8948 closed 0.9558 control -0.1272 margin 1.4818
  note: G3 triangle blueprint defaults: E6 -1.0686 F_gs 0.015 (auto gap 1.2 >> true gap 0.4: below the gate, disclosed)
  note: G3 triangle (pool X0 Y0 X1 Y1 X2 Y2, gap_est 0.4, tau 2, R 6, N 9): E6 -1.5642 F_gs 0.9692
  note: G3 J1-J2 blueprint defaults (tau 1): E6 -2.1881 F_gs 0.552 (below the gate, disclosed)
  note: G3 J1-J2 (default pool, tau 2, R 6, N 10): E6 -2.5077 F_gs 0.7419
  note: G3 6Q TFIM (defaults, R 4, N 10): 5.0000 -> 4.6469 -> 3.7029 -> 2.9514 -> 2.8328 (E0 -5.5220)
  note: G3 Mode B ferro 3Q (strength 1, S 10, N 13) from |101>: E -3.500000000000 (E0 -3.5)
  note: G4 20000 shots/clique: E -0.72012 +- 0.00999 vs exact -0.72576 (0.56 sigma)
  note: G5 NATIVE_SV              Mode A N 8: max |E_k - E_k(ref)| = 0.00e+00 over 7 checkpoints
  note: G5 NATIVE_SV              Mode B N 8: max |E_k - E_k(ref)| = 0.00e+00 over 3 checkpoints
  note: G5 PTM_PAULI              Mode A N 8: max |E_k - E_k(ref)| = 1.21e-13 over 7 checkpoints
  note: G5 PTM_PAULI              Mode B N 8: max |E_k - E_k(ref)| = 4.11e-15 over 3 checkpoints
  note: G5 SUPEROP_2N             Mode A N 8: max |E_k - E_k(ref)| = 3.11e-13 over 7 checkpoints
  note: G5 SUPEROP_2N             Mode B N 8: max |E_k - E_k(ref)| = 3.89e-15 over 3 checkpoints
  note: G5 DENSITY_MAT            Mode A N 8: max |E_k - E_k(ref)| = 5.92e-13 over 7 checkpoints
  note: G5 DENSITY_MAT            Mode B N 8: max |E_k - E_k(ref)| = 1.89e-15 over 3 checkpoints
  note: TRAJECTORIES is a noisy-only engine: covered on Ourense below
  note: G5 GPU NATIVE_SV          Mode A N 8: max |E_k - E_k(ref)| = 2.77e-13 over 7 checkpoints
  note: G5 GPU NATIVE_SV          Mode B N 8: max |E_k - E_k(ref)| = 1.11e-16 over 3 checkpoints
  note: G5 GPU PTM_PAULI          Mode A N 8: max |E_k - E_k(ref)| = 1.21e-13 over 7 checkpoints
  note: G5 GPU PTM_PAULI          Mode B N 8: max |E_k - E_k(ref)| = 4.11e-15 over 3 checkpoints
  note: G5 GPU SUPEROP_2N         Mode A N 8: max |E_k - E_k(ref)| = 3.12e-13 over 7 checkpoints
  note: G5 GPU SUPEROP_2N         Mode B N 8: max |E_k - E_k(ref)| = 4.00e-15 over 3 checkpoints
  note: GPU DENSITY_MAT: no GPU engine for this method
  note: G3 Mode B triangle (defaults, S 20, N 23) from |000>: E 1.8000 -> -0.6599, precool 72.3% (E0 -1.6)
  note: G3 Mode B ferro 4Q (strength 1, S 14, N 18) from |1010>: E 3.0000 -> -5.000000000000 (E0 -5)
  note: G5 Ourense SUPEROP_2N (G2 pool, R 3, N 5): E 1.1221 -> 0.1621 (noiseless -1.2357, E0 -1.7649)
  note: G5 Ourense TRAJECTORIES 4000 shots/clique: 0.1420 +- 0.0229 vs exact noisy 0.1621 (0.88 sigma)
  note: G5 Ourense ZNE(1,3,5) Richardson: 0.1135 (raw 0.1621, noiseless -1.2357)
  note: G5 Ourense ReadoutFix(n_sys = 2), 20000 shots/clique: 0.1625 +- 0.0106
  note: ReadoutFix(n_sys) with measure_ancilla_jumps = 1 -> rc -1 (why the default is 0, Trap #42)
test_dqe: 167 passed, 0 failed
== memcheck
  note: G5 GPU NATIVE_SV          Mode A N 8: max |E_k - E_k(ref)| = 2.77e-13 over 7 checkpoints
  note: G5 GPU NATIVE_SV          Mode B N 8: max |E_k - E_k(ref)| = 1.11e-16 over 3 checkpoints
  note: G5 GPU PTM_PAULI          Mode A N 8: max |E_k - E_k(ref)| = 1.21e-13 over 7 checkpoints
  note: G5 GPU PTM_PAULI          Mode B N 8: max |E_k - E_k(ref)| = 4.11e-15 over 3 checkpoints
  note: G5 GPU SUPEROP_2N         Mode A N 8: max |E_k - E_k(ref)| = 3.12e-13 over 7 checkpoints
  note: G5 GPU SUPEROP_2N         Mode B N 8: max |E_k - E_k(ref)| = 4.00e-15 over 3 checkpoints
  note: GPU DENSITY_MAT: no GPU engine for this method
test_dqe: 167 passed, 0 failed
========= LEAK SUMMARY: 0 bytes leaked in 0 allocations
========= ERROR SUMMARY: 0 errors
```
