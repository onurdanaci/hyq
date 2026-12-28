# Unfiltered step logs

The step() helper echoes only the lines that match its keyword list. These are the full step logs, copied from the host's /tmp after the run.

## build

```text
build passed
```

## bounds

```text
pass

All library #include boundaries and domain-word firewalls verified clean.
```

## py_bindings

```text
gate 1: HYQ_ABI 3, 30/30 struct sizes match (LP64)
gate 2: C hyq_run vs Python run_python_loop (bitwise; cost.seconds excluded)
  VQE      nvalues   3  circuits   82  shots  41000  2q    41  flags  2  converged 1  error 2.227e-02   values[0] 0.75                   IDENTICAL
  VQLS     nvalues   2  circuits   14  shots      0  2q     0  flags  3  converged 1  error 3.805e-07   values[0] 0.5714286801552279     IDENTICAL
  SKQD     nvalues   2  circuits    3  shots   1500  2q     6  flags  2  converged 1  error 3.527e-16   values[0] -1.28062484748657      IDENTICAL
  RTQKLS   nvalues  12  circuits   42  shots  42000  2q   140  flags  2  converged 1  error 0.000e+00   values[0] 0.3099775776262614     IDENTICAL
  HHL      nvalues   9  circuits    9  shots  18000  2q   284  flags  2  converged 1  error 0.000e+00   values[0] 0.0023888888888888887  IDENTICAL
  QKernel  nvalues   2  circuits   14  shots   4200  2q     0  flags  2  converged 1  error 0.000e+00   values[0] 1.0930358086966603     IDENTICAL
gate 3: 21 requests; crash at request 10; resume served 9 from the log and 12 live; bitwise equal
gate 4: 3 configs load; 15 malformed tables rejected; ourense CP_STRICT -> HYQ_E_CALIBRATION, CP_CLIP_AER -> HYQ_OK
gate 5: py -> Compiler -> NoisySim(PTM_PAULI, CP_CLIP_AER, ibmq-ourense) -> QKernel SWAP_CLASSIFIER (5Q)
  exact <Z_a Z_l> ['0.3718', '-0.3530', '0.4486', '-0.4555']
  noisy <Z_a Z_l> ['0.3078', '-0.2305', '0.3604', '-0.3103']
  contrast a: noiseless 1.000000000000000 | noisy 0.7428 | ZNE(1,3,5) 0.8922
  accuracy vs cluster truth (4 test rows): exact 1.00 | noisy 1.00 | ZNE 1.00 | classical 1-NN control 1.00
  cost noisy analytic : circuits 4, shots 0, 2q 88, flags EXACT, qpu_equivalent False
  cost ZNE analytic   : circuits 12, shots 0, 2q 792, flags EXACT|MITIGATED, qpu_equivalent False
  equal shots 3600/entry: unmitigated a = 0.7458 +- 0.0163 (circuits 4, shots 14400, 2q 88, flags -, qpu_equivalent True)
                          ZNE 3x1200   a = 0.7621 +- 0.0647 (circuits 12, shots 14400, 2q 792, flags MITIGATED, qpu_equivalent True)
re-strike 1: borrow-counted close, length/range validation, gate arity, budget + error-path parity
py_bindings checks: 149, failures: 0
```

## cal

```text
  plug-in: ourense CLIP_AER swap-classifier QKernel raw vs DIRECT_PTM max |diff| = 0.000e+00
test_cal.py: 67 checks, 0 failures
```

## qaoa

```text
  M_8 p=2: <H_C> = -7.972753, ratio 0.9299, decoded z=165 (cost -9.6 = C_min)
  exact cover p=3 XY_RING: <H_C> = 6.2865, decoded z=75 C = 0.0
test_qaoa.py: 59 checks, 0 failures
```

## shadows

```text
hyq shadows (r022a) — lib /home/odanaci/hyq_work/qiskit_scaluq_c/build/libhyq.so
  NoiselessSim 3Q, 6000 x 3: collect 0.013 s | 63 Paulis max |z| 2.72 rms 0.91 | 2-RDM err 0.0414 -> 0.0351 projected
  U-statistics: Bell purity 0.5012 / 1.0343, S2 1.0000 bits | overlap 0.9228 indep, 0.9161 shared, exact 0.9111
  noisy ourense: SUPEROP_2N ZZ 0.9304 (exact 0.9234) XX 0.8381 (exact 0.9181) mitigated ZZ 1.0012 | fold 3 ZZ 0.9495 (exact 0.9161) | TRAJ ZZ 0.8550
  16Q GHZ, 600 x 8 on NoiselessSim: 9.952 s | Z0Z15 0.8250 | purity(q7) 0.5011 | 4-RDM err 0.776 -> 0.703 projected
  GPU: GpuNoiselessSim (3 methods) + GpuNoisySim (3 methods) shadow counts compared to CPU
test_shadows.py: 157 checks, 0 failures (13.73 s)
```

## primitives

```text
hyq primitives (r022a) — lib /home/odanaci/hyq_work/qiskit_scaluq_c/build/libhyq.so
  18Q Helstrom on NoiselessSim: 5.905e-02 vs 5.905e-02 (|d| 7.0e-15), 0.345 s, 213 ops
  noisy ourense SUPEROP_2N destructive SWAP: exact 0.731868 | parity(exact dist) |d| 0.0e+00 | COUNTS 20k 0.73190 (0.01 sigma) | AVERAGES 20k 0.01 sigma
  GPU: exact worst |d| 3.24e-16; shot results bitwise identical
test_primitives.py: 146 checks, 0 failures (0.43 s)
```

## ansatz

```text
hyq ansatz (r022b) — lib /home/odanaci/hyq_work/qiskit_scaluq_c/build/libhyq.so
  GPU: exact worst |d| 2.50e-16; shadow Gram bitwise identical; noisy |d| 1.1e-16
test_ansatz.py: 109 checks, 0 failures (0.45 s)
```

## excited

```text
hyq excited (r023b) — lib /home/odanaci/hyq_work/qiskit_scaluq_c/build/libhyq.so
  GEVP: worst rel err 3.84e-15 over 1 / 1e-150 / 1e150 scales (rank 4 of 6)
  TF-Heisenberg: Krylov QSE err 1.7e-11 (cond 1.0e+06, ctl 9.0e-01); Z-string QSE err 1.4e-14 (ctl 3.8e-03); NO-QKD err 9.8e-15 (cond 66 / 2.9, ctl 4.2e+00)
    sampled Z-string QSE ungrouped       rms z 1.02, max |z| 2.00
    sampled Z-string QSE QWC             rms z 1.05, max |z| 2.48
    sampled NO-QKD ungrouped             rms z 0.98, max |z| 1.90
    sampled NO-QKD QWC + measured S_ii   rms z 0.93, max |z| 1.93
  JW fermion chain: Krylov QSE err 1.8e-11 (cond 1.6e+05, ctl 7.5e-01); Z-string QSE err 1.4e-14 (ctl 1.1e+00); NO-QKD err 9.3e-15 (cond 12 / 2.2, ctl 2.1e+00)
    sampled Z-string QSE ungrouped       rms z 1.01, max |z| 2.02
    sampled Z-string QSE QWC             rms z 0.71, max |z| 1.65
    sampled NO-QKD ungrouped             rms z 0.84, max |z| 1.78
    sampled NO-QKD QWC + measured S_ii   rms z 0.84, max |z| 1.49
  VQD adjoint          worst err 2.1e-09, overlap 1.8e-11 over 4 seeds (0.82 s)
  VQD destructive_swap worst err 2.1e-09, overlap 1.8e-11 over 4 seeds (3.66 s)
  VQD swap_test        worst err 2.1e-09, overlap 1.8e-11 over 4 seeds (2.19 s)
  SSVQE w=[3,2,1] worst err 5.3e-15 over 3 seeds (1.33 s)
  GPU: QSE / NO-QKD / VQD parity worst |d| 8.20e-12
test_excited.py: 156 checks, 0 failures (11.20 s)
```

## adaptive

```text
hyq adaptive (r023c) — lib /home/odanaci/hyq_work/qiskit_scaluq_c/build/libhyq.so
  identity: worst theta_1 |diff| 1.44e-15
  VarQITE: max |E - E_exact| 2.472e-03 (dtau 0.01), 1.234e-03 (0.005)
  QNG vs GD: iterations {'gd': 90, 'qng': 8}, circuit ratio 9.14
  ADAPT: exact <= 4 ops; shadow seeds 1-3 pass; readout-inverse run flags 7
  GPU: QNG / VarQITE / ADAPT parity worst |d| 4.27e-15
test_adaptive.py: 90 checks, 0 failures (7.49 s)
```

## optimizers

```text
hyq optimizers (r025c) — lib /home/odanaci/hyq_work/qiskit_scaluq_c/build/libhyq.so
  gate_abi: 15 struct layouts checked (12 options structs via *_options_init, 3 fixed)
  [gate_abi 0.0 s]
  gate_loops Adam (PSROpt)              E = -2.786560608895  circuits   2760  shots         0  bitwise
  gate_loops LBFGS (PSROpt)             E = -2.786586850674  circuits    667  shots         0  bitwise
  gate_loops LBFGS (FDGradOpt)          E = -2.786586850674  circuits    667  shots         0  bitwise
  gate_loops SPSA2                      E = -2.597870671360  circuits    801  shots         0  bitwise
  gate_loops SPSA2 sampled              E = -2.518554687500  circuits    802  shots    821248  bitwise
  gate_loops Powell                     E = -2.786556633372  circuits   1501  shots         0  bitwise
  gate_loops NelderMead                 E = -2.786586850621  circuits   1501  shots         0  bitwise
  gate_loops RotosolveOpt               E = -2.786586850674  circuits    530  shots         0  bitwise
  gate_loops RotosolveOpt QAOA          E = -2.000000000000  circuits     34  shots         0  bitwise
  gate_loops PSROpt sampled             E = -2.717578125000  circuits   1842  shots    943104  bitwise
  gate_loops QNSPSA                     E = +0.406515922191  circuits    361  shots         0  bitwise
  gate_loops QNSPSA sampled + blocking  E = -2.644921875000  circuits    362  shots    370688  bitwise
  gate_loops GradVQE Adam               E = -2.780479195837  circuits   1840  shots         0  bitwise
  gate_loops GradVQE LBFGS natural      E = -2.786586850674  circuits   1092  shots         0  bitwise
  gate_loops GradVQE sampled            E = -2.787890625000  circuits   1382  shots    707584  bitwise
  [gate_loops 0.2 s]
  gate_matrix RefStatevector  VQE+PSROpt(LBFGS)      |E - exact| = 1.78e-15  (0.00 s)
  gate_matrix RefStatevector  QAOA+RotosolveOpt      |E - exact| = 8.88e-16  (0.00 s)
  gate_matrix RefStatevector  VQD lbfgs_psr          |E - exact| = 2.22e-15  (0.00 s)
  gate_matrix RefStatevector  SSVQE+PSROpt(LBFGS)    |E - exact| = 2.22e-15  (0.00 s)
  gate_matrix RefStatevector  ShadowAdapt lbfgs_psr  |E - exact| = 2.06e-10  (0.00 s)
  gate_matrix RefStatevector  GradVQE LBFGS natural  |E - exact| = 1.78e-15  (0.00 s)
  gate_matrix RefStatevector  QNSPSA                 |E - exact| = 8.59e-05  (0.06 s)
  gate_matrix NoiselessSim    VQE+PSROpt(LBFGS)      |E - exact| = 1.78e-15  (0.00 s)
  gate_matrix NoiselessSim    QAOA+RotosolveOpt      |E - exact| = 8.88e-16  (0.00 s)
  gate_matrix NoiselessSim    VQD lbfgs_psr          |E - exact| = 2.22e-15  (0.01 s)
  gate_matrix NoiselessSim    SSVQE+PSROpt(LBFGS)    |E - exact| = 2.22e-15  (0.02 s)
  gate_matrix NoiselessSim    ShadowAdapt lbfgs_psr  |E - exact| = 2.06e-10  (0.00 s)
  gate_matrix NoiselessSim    GradVQE LBFGS natural  |E - exact| = 1.78e-15  (0.00 s)
  gate_matrix NoiselessSim    QNSPSA                 |E - exact| = 8.59e-05  (0.09 s)
  gate_matrix NoisySim        VQE+PSROpt(LBFGS)      E - E0 = +1.732e-01  (0.38 s)
  gate_matrix NoisySim        QAOA+RotosolveOpt      E - E0 = +2.373e+00  (0.02 s)
  gate_matrix NoisySim        VQD lbfgs_psr          E - E0 = +1.808e-01, +6.447e-01  (1.34 s)
  gate_matrix NoisySim        SSVQE+PSROpt(LBFGS)    E - E0 = +2.282e-01, +6.586e-01  (2.25 s)
  gate_matrix NoisySim        ShadowAdapt lbfgs_psr  E - E0 = +1.716e-01  (0.08 s)
  gate_matrix NoisySim        GradVQE LBFGS natural  E - E0 = +1.732e-01  (13.23 s)
  gate_matrix NoisySim        QNSPSA                 E - E0 = +2.366e-01  (2.27 s)
  gate_matrix GpuNoiselessSim VQE+PSROpt(LBFGS)      |E - exact| = 2.22e-15  (0.12 s)
  gate_matrix GpuNoiselessSim QAOA+RotosolveOpt      |E - exact| = 1.78e-15  (0.00 s)
  gate_matrix GpuNoiselessSim VQD lbfgs_psr          |E - exact| = 8.88e-16  (0.18 s)
  gate_matrix GpuNoiselessSim SSVQE+PSROpt(LBFGS)    |E - exact| = 8.88e-16  (0.48 s)
  gate_matrix GpuNoiselessSim ShadowAdapt lbfgs_psr  |E - exact| = 2.06e-10  (0.01 s)
  gate_matrix GpuNoiselessSim GradVQE LBFGS natural  |E - exact| = 1.78e-15  (0.17 s)
  gate_matrix GpuNoiselessSim QNSPSA                 |E - exact| = 8.59e-05  (0.83 s)
  gate_matrix GpuNoisySim     VQE+PSROpt(LBFGS)      E - E0 = +1.732e-01  (0.57 s)
  gate_matrix GpuNoisySim     QAOA+RotosolveOpt      E - E0 = +2.373e+00  (0.02 s)
  gate_matrix GpuNoisySim     VQD lbfgs_psr          E - E0 = +1.808e-01, +6.447e-01  (2.10 s)
  gate_matrix GpuNoisySim     SSVQE+PSROpt(LBFGS)    E - E0 = +2.282e-01, +6.586e-01  (3.35 s)
  gate_matrix GpuNoisySim     ShadowAdapt lbfgs_psr  E - E0 = +1.716e-01  (0.17 s)
  gate_matrix GpuNoisySim     GradVQE LBFGS natural  E - E0 = +1.732e-01  (23.90 s)
  gate_matrix GpuNoisySim     QNSPSA                 E - E0 = +2.366e-01  (2.73 s)
  gate_matrix GpuNoiselessSim vs NoiselessSim: worst |d| 2.49e-14
  gate_matrix GpuNoisySim vs NoisySim: worst |d| 4.73e-09
  [gate_matrix 54.4 s]
  gate_enums: ADAPT inner 5..9 worst |E - E0| 1.80e-07
  [gate_enums 0.4 s]
  [gate_positive 0.1 s]
test_optimizers.py: 169 checks, 0 failures (55.04 s)
```

## draw

```text
  matplotlib not installed: mpl tier skipped
test_draw.py: 184 checks, 0 failures
```

## providers

```text
s27: pass
s27: pass
live: pass
gate_1 done in 0.73 s (25 checks so far, 0 failures)
gate_2 done in 0.01 s (66 checks so far, 0 failures)
gate_3 done in 1.39 s (448 checks so far, 0 failures)
gate_4 done in 0.07 s (459 checks so far, 0 failures)
gate_5 done in 0.06 s (487 checks so far, 0 failures)
gate_6 done in 0.12 s (524 checks so far, 0 failures)
gate_7 done in 0.16 s (629 checks so far, 0 failures)
gate_3 worst errors: braket_ankaa 2.7e-15, braket_aria 2.0e-14, braket_garnet 1.3e-14, braket_sv1 2.6e-15, ionq 1.9e-14, iqm 1.3e-14, ir_state 1.8e-15, layout_dist 2.6e-15, native_gpi_ms 2.0e-14, native_prx_cz 1.3e-14, native_raw_gpi_ms 1.7e-14, native_raw_prx_cz 4.9e-15, native_raw_rx_rz_cz 2.1e-15, native_rx_rz_cz 2.7e-15, qasm3_dist 2.6e-15, qasm3_infid 3.8e-15, qiskit_ops 2.6e-15, raw_ir_dist 1.1e-15
readout: physical slice err 1.347e-03, naive slice err 6.908e-01
test_providers: 629 checks, 0 failures, 2.55 s (python 3.10.12)
```

## polemos_py

```text
polemos py: 91 hold, 0 broken
```

## gpu

```text
r021a G6: hyq.gpu from Python
info: GpuInfo(NVIDIA GeForce RTX 3050 Ti Laptop GPU, sm_86, 3895 MiB total, 3803 MiB free, device 0 of 1)
algorithms: CPU NoiselessSim vs GpuNoiselessSim, same seed
  NATIVE_SV  VQE        nvalues   3 circuits   82 shots   41000  max |d| 0.00e+00  BITWISE
  NATIVE_SV  VQE-exact  nvalues   3 circuits   41 (exact) lockstep:   41 requests compared, worst |d| 2.22e-16  | free-running final |d| 1.11e-16 (circuits 41 vs 41)
  NATIVE_SV  VQLS       nvalues   2 circuits   14 (exact) lockstep:   14 requests compared, worst |d| 0.00e+00  | free-running final |d| 0.00e+00 (circuits 14 vs 14)
  NATIVE_SV  SKQD       nvalues   2 circuits    3 shots    1500  max |d| 0.00e+00  BITWISE
  NATIVE_SV  RTQKLS     nvalues  12 circuits   42 shots   42000  max |d| 0.00e+00  BITWISE
  NATIVE_SV  HHL        nvalues   9 circuits    9 shots   18000  max |d| 0.00e+00  BITWISE
  NATIVE_SV  QKernel    nvalues   2 circuits   14 shots    4200  max |d| 0.00e+00  BITWISE
  NATIVE_SV  QAOA       nvalues   7 circuits   62 shots   62720  max |d| 0.00e+00  BITWISE
  NATIVE_SV  QAOA-exact nvalues   7 circuits   60 (exact) lockstep:   60 requests compared, worst |d| 1.42e-14  | free-running final |d| 1.04e-01 (circuits 60 vs 60)
  PTM_PAULI  VQE        nvalues   3 circuits   82 shots   41000  max |d| 0.00e+00  BITWISE
  PTM_PAULI  VQE-exact  nvalues   3 circuits   41 (exact) lockstep:   41 requests compared, worst |d| 0.00e+00  | free-running final |d| 0.00e+00 (circuits 41 vs 41)
  PTM_PAULI  VQLS       nvalues   2 circuits   14 (exact) lockstep:   14 requests compared, worst |d| 0.00e+00  | free-running final |d| 0.00e+00 (circuits 14 vs 14)
  PTM_PAULI  SKQD       nvalues   2 circuits    3 shots    1500  max |d| 0.00e+00  BITWISE
  PTM_PAULI  RTQKLS     nvalues  12 circuits   42 shots   42000  max |d| 0.00e+00  BITWISE
  PTM_PAULI  HHL        nvalues   9 circuits    9 shots   18000  max |d| 0.00e+00  BITWISE
  PTM_PAULI  QKernel    nvalues   2 circuits   14 shots    4200  max |d| 0.00e+00  BITWISE
  PTM_PAULI  QAOA       nvalues   7 circuits   62 shots   62720  max |d| 0.00e+00  BITWISE
  PTM_PAULI  QAOA-exact nvalues   7 circuits   61 (exact) lockstep:   61 requests compared, worst |d| 1.78e-15  | free-running final |d| 1.45e-14 (circuits 61 vs 61)
  SUPEROP_2N VQE        nvalues   3 circuits   82 shots   41000  max |d| 0.00e+00  BITWISE
  SUPEROP_2N VQE-exact  nvalues   3 circuits   41 (exact) lockstep:   41 requests compared, worst |d| 2.22e-16  | free-running final |d| 1.11e-16 (circuits 41 vs 41)
  SUPEROP_2N VQLS       nvalues   2 circuits   14 (exact) lockstep:   14 requests compared, worst |d| 0.00e+00  | free-running final |d| 0.00e+00 (circuits 14 vs 14)
  SUPEROP_2N SKQD       nvalues   2 circuits    3 shots    1500  max |d| 0.00e+00  BITWISE
  SUPEROP_2N RTQKLS     nvalues  12 circuits   42 shots   42000  max |d| 0.00e+00  BITWISE
  SUPEROP_2N HHL        nvalues   9 circuits    9 shots   18000  max |d| 0.00e+00  BITWISE
  SUPEROP_2N QKernel    nvalues   2 circuits   14 shots    4200  max |d| 0.00e+00  BITWISE
  SUPEROP_2N QAOA       nvalues   7 circuits   62 shots   62720  max |d| 0.00e+00  BITWISE
  SUPEROP_2N QAOA-exact nvalues   7 circuits   60 (exact) lockstep:   60 requests compared, worst |d| 4.44e-15  | free-running final |d| 6.64e-02 (circuits 60 vs 60)
noisy: ibmq-ourense CP_CLIP_AER, QKernel SWAP_CLASSIFIER (5Q)
  PTM_PAULI  analytic |d| 2.22e-16 | shots bitwise True | ZNE |d| 1.67e-16 | ReadoutFix bitwise True | values ['0.3078', '-0.2305', '0.3604', '-0.3103']
  SUPEROP_2N analytic |d| 1.11e-16 | shots bitwise True | ZNE |d| 3.33e-16 | ReadoutFix bitwise True | values ['0.3078', '-0.2305', '0.3604', '-0.3103']
  CircuitTap 1 circuits | Record->Replay bitwise | TRAJ 4096: worst 1.07 sigma vs exact PTM, error 0.0152
calbundle: DIRECT_PTM plug-in on the GPU |d| 2.22e-16; Trap #38 deferred destroys hold
vram: HYQ_E_MEMORY surfaces as HyqError(-6); backend recovers
R021A G6 PY: PASS (83 checks, 0 failures)
```

## qising-py

```text
  GIL: 0.42 s CPU_SA call, watchdog 792 ticks, max gap 0.6 ms
  mock Zephyr(3) [-2,1]: K12 min E -39.500 (exact -39.500), chain breaks 0.0000, embed_calls 2, QPU calls 2
  Ax=b over mock QPU: rel 1.13e-04 in 15 steps; LNS N=40: E -52.0; one embedding each
test_qising (3.10.12, libqising.so): 99 passed, 0 failed, 0 skipped, 2.8 s
```

## examples

```text
== c_hydraulic_vqls (O2 + UBSan)
hydraulic network: 8 junctions (3 qubits), 28 nonzeros, non-symmetric (pump row 3)
| solver | residual ||Ah-d||/||d|| | fidelity vs A^-1 d | circuits | shots | flags | qpu_equivalent |
| VQLS raw (refine 0) | 7.780e-03 | 0.999933 | 4664 | 9328000 | 0x2 | yes |
| VQLS refined (refine 8) | 6.427e-07 | 1.000000000 | 13760 | 27520000 | 0x2 | yes |
| untrained control, best of 583 draws | 5.469e-01 | - | 4664 | - | - | - |
| classical Gaussian elimination | 1.007e-16 | 1 | 0 | 0 | - | - |
junction heads (refined VQLS vs exact): 0.2904/0.2904 0.1920/0.1920 0.0541/0.0541 0.2855/0.2855 0.1480/0.1480 -0.0777/-0.0777 0.1422/0.1422 0.1435/0.1435
PASS c_hydraulic_vqls
== c_molecule_vqe_skqd (O2 + UBSan)
H2 / STO-3G / R = 0.7414 A / JW 4 qubits: exact E0 = -1.13727017 Ha (Jacobi), Hartree-Fock -1.11668439 Ha
| method | energy reported (Ha) | exact <H> at final angle | error (mHa) | circuits | shots | flags | qpu_eq |
| VQE CMA-ES from HF, exact <H> | -1.13727017 | -1.13727017 | 0.0000 | 121 | 0 | 0x3 | no |
| VQE CMA-ES from HF, 2000 shots/group | -1.13934792 | -1.13718837 | 0.0818 | 605 | 1210000 | 0x2 | yes |
| untrained at HF, exact | -1.11668439 | -1.11668439 | 20.5858 | 120 | 0 | 0x3 | no |
| untrained at HF, 2000 shots/group | -1.11473553 | -1.11668439 | 20.5858 | 605 | 1210000 | 0x2 | yes |
| untrained random angle x7, exact (median / best) | - | -0.23538874 / -0.84041690 | 901.8814 | 120 each | 0 | - | no |
| untrained random angle x7, 2000 shots/group (median) | -0.27468137 | -0.23538874 / -0.84041690 | 901.8814 | 600 each | 1200000 each | - | yes |
| SKQD K=4, 1000 shots/step (dim 2) | -1.13727017 | - | -0.0000 | 4 | 4000 | 0x2 | yes |
| random symmetry-matched 2-state control (median of 21) | -1.11668439 | - | 20.5858 | 0 | 0 | - | - |
| Hartree-Fock determinant | -1.11668439 | - | 20.5858 | 0 | 0 | - | - |
PASS c_molecule_vqe_skqd
== c_gpu_bench (O2 + UBSan)
GPU: NVIDIA GeForce RTX 3050 Ti Laptop GPU (sm_86, 3895 MiB total, 3803 MiB free)
method        nQ     cpu_ms     gpu_ms    |GPU-CPU|
NATIVE_SV     12      0.363      0.776     0.00e+00
NATIVE_SV     16      7.132      0.687     0.00e+00
NATIVE_SV     18     32.633      2.264     0.00e+00
PTM_PAULI      4      6.549      0.240     0.00e+00
PASS: all GPU vs CPU checks within 1e-12
== py_ourense_qkernel.py
ibmq_ourense: 5 qubits, CP_STRICT -> HYQ_E_CALIBRATION, so CP_CLIP_AER is used
| arm | <Z_a Z_l> (first 4 test rows) | contrast a | accuracy (8 rows) | circuits | shots | 2q gates | flags | qpu_equivalent |
| exact statevector | +0.372 -0.353 +0.449 -0.456 | 1.0000 | 1.00 | 8 | 0 | 104 | EXACT|NOISELESS | False |
| Ourense noisy, analytic | +0.288 -0.242 +0.341 -0.319 | 0.7308 | 1.00 | 8 | 0 | 176 | EXACT | False |
| ZNE EXP (1,3,5), analytic | +0.332 -0.339 +0.400 -0.427 | 0.9227 | 1.00 | 24 | 0 | 1584 | EXACT|MITIGATED | False |
| Ourense noisy, 8192 shots/entry | +0.289 -0.238 +0.360 -0.324 | 0.7432 | 1.00 | 8 | 65536 | 176 | - | True |
| classical 1-NN control | - | - | 1.00 | 0 | 0 | 0 | - | - |
8192-shot std-error of <Z_a Z_l>: 0.0108
PASS py_ourense_qkernel
== py_fault_tolerant_vqe.py
| session | outcome | device calls | transient drops (retried) | shots paid |
| uninterrupted reference | E = 1.582800 | 41 | 0 | 162000 |
| 1: flaky device, 40% shot allocation | HYQ_E_BUDGET after 64000 shots | 19 | 3 | 64000 |
| 2: resume Record(Replay(log, fallback=qpu)) | E = 1.582800 | 31 | 6 | 98000 |
resumed == uninterrupted bitwise: True; promote_log: True; total shots paid 162000 vs 162000 uninterrupted
report: circuits 162, shots 162000, 2q gates 2916, flags -, qpu_equivalent True
permanent failure -> HYQ_E_BACKEND: offline-qpu: RuntimeError: device offline for maintenance
PASS py_fault_tolerant_vqe
== py_gpu_quickstart.py
gpu_available: True
gpu_info:      GpuInfo(NVIDIA GeForce RTX 3050 Ti Laptop GPU, sm_86, 3895 MiB total, 3803 MiB free, device 0 of 1)
Noiseless NATIVE_SV | <ZZ> CPU=1.000000 GPU=1.000000 |d|=0.00e+00 | counts_match=True
Noisy PTM_PAULI    | <ZZ> CPU=0.951694 GPU=0.951694 |d|=1.11e-16
Noisy SUPEROP_2N   | <ZZ> CPU=0.951694 GPU=0.951694 |d|=1.11e-16
Noisy TRAJECTORIES  | <ZZ> GPU=0.968750 (1024 shots)
Note: requests exceeding free VRAM minus the 128 MiB reserve raise HyqError(HYQ_E_MEMORY = -6); the backend stays usable afterwards.
== py_gpu_all_algorithms.py
Running all 7 algorithms on GpuInfo(NVIDIA GeForce RTX 3050 Ti Laptop GPU, sm_86, 3895 MiB total, 3803 MiB free, device 0 of 1)
algorithm | nval | circ |   shots | qpu_eq |   value[0] | flags
VQLS      |    2 |   14 |       0 |  False |   +0.57143 | EXACT|NOISELESS
VQE       |    3 |   82 |   41000 |   True |   +0.75400 | NOISELESS
SKQD      |    2 |    3 |    1500 |   True |   -1.28062 | NOISELESS
RTQKLS    |   12 |   42 |   42000 |   True |   +0.33028 | NOISELESS
HHL       |    9 |    9 |   18000 |   True |   +0.00300 | NOISELESS
QKernel   |    2 |   14 |    4200 |   True |   -4.17514 | NOISELESS
QAOA      |    7 |   62 |   62720 |   True |   -4.65156 | NOISELESS
== vqa_optimizer_shootout.py
TFIM n = 8, RY-CZ P = 40, budget <= 6000 circuits per arm, shots 0 (1 circuit(s) per energy), exact E0 = -8.3056109659, GPU: NVIDIA GeForce RTX 3050 Ti Laptop GPU
E(x0) untrained start         1.280906e+01   (reference: the shared start x0, not a contender)
optimizer                           E - E0  units circuits       shots     2Q gates     cpu s       gpu s   |dE| g/c   flags (qpu_equivalent)
random control (untrained)    3.640736e+00   5999     5999           0        95984     0.619       1.336   8.88e-16   EXACT|NOISELESS (no)
COBYLA                        4.109729e-02   5999     6000           0        96000     0.965       1.653   2.11e-03   EXACT|NOISELESS (no)
SPSA (1st order)              4.638199e-02   5999     5999           0        95984     0.595       1.293   8.88e-15   EXACT|NOISELESS (no)
SPSA2 (2nd order)             5.215719e-02   5999     5997           0        95952     1.688       2.534   9.30e-05   EXACT|NOISELESS (no)
Powell                        3.905707e-02   5999     6000           0        96000     0.596       1.309   1.78e-04   EXACT|NOISELESS (no)
Nelder-Mead                   3.742420e-02   5999     6000           0        96000     0.615       1.311   5.33e-15   EXACT|NOISELESS (no)
Rotosolve                     3.496197e-02   5999     6000           0        96000     0.596       1.298   1.78e-15   EXACT|NOISELESS (no)
PSR + L-BFGS                  3.249503e-02     74     5994           0        95904     0.597       1.294   5.36e-12   EXACT|NOISELESS (no)
PSR + Adam                    4.339256e-02     74     5994           0        95904     0.595       1.294   5.33e-15   EXACT|NOISELESS (no)
FD + L-BFGS                   3.248923e-02     74     5994           0        95904     0.594       1.295   8.38e-06   EXACT|NOISELESS (no)
GradVQE Adam (natural)        5.183064e-02     68     5916           0        91664     0.578       1.386   1.78e-15   EXACT|NOISELESS (no)
QN-SPSA                       4.660978e-02    999     5995           0       159856     2.510       3.717   1.29e-04   EXACT|NOISELESS (no)
```

## acceptance

```text
hyq r012 acceptance on odanaci-Creator-M16-A11UD (Linux x86_64, Python 3.10.12)

A1.1 VQE 4Q (SPSA / CMAES / COBYLA) vs exact diagonalization, untrained control at equal budget
  [ok] VQE SPSA exact arm: reported E -3.7797080061 == stdlib statevector <H>(theta) -3.7797080061
  [ok] VQE SPSA shots 0 labelled qpu_equivalent False
  [ok] VQE SPSA shots 1000 labelled qpu_equivalent True
  [ok] VQE CMAES exact arm: reported E -4.1088845217 == stdlib statevector <H>(theta) -4.1088845217
  [ok] VQE CMAES shots 0 labelled qpu_equivalent False
  [ok] VQE CMAES shots 1000 labelled qpu_equivalent True
  [ok] VQE COBYLA exact arm: reported E -4.1178432769 == stdlib statevector <H>(theta) -4.1178432769
  [ok] VQE COBYLA shots 0 labelled qpu_equivalent False
  [ok] VQE COBYLA shots 1000 labelled qpu_equivalent True
  [ok] VQE untrained exact arm: reported E 0.2483440415 == stdlib statevector <H>(theta) 0.2483440415
  [ok] VQE untrained shots 0 labelled qpu_equivalent False
  [ok] VQE untrained shots 1000 labelled qpu_equivalent True
  | arm | shots/group | E reported | <H>(theta) exact | error vs E0=-4.156847 | circuits | shots | flags | qpu_eq |
  | SPSA | 0 | -3.77971 | -3.77971 | 0.3771 | 601 | 0 | EXACT|NOISELESS | False |
  | SPSA | 1000 | -3.75020 | -3.75201 | 0.4048 | 1202 | 1202000 | NOISELESS | True |
  | CMAES | 0 | -4.10888 | -4.10888 | 0.0480 | 601 | 0 | EXACT|NOISELESS | False |
  | CMAES | 1000 | -3.94980 | -4.08931 | 0.0675 | 1202 | 1202000 | NOISELESS | True |
  | COBYLA | 0 | -4.11784 | -4.11784 | 0.0390 | 600 | 0 | EXACT|NOISELESS | False |
  | COBYLA | 1000 | -3.33380 | -3.32138 | 0.8355 | 750 | 750000 | NOISELESS | True |
  | untrained | 0 | 0.24834 | 0.24834 | 4.4052 | 600 | 0 | EXACT|NOISELESS | False |
  | untrained | 1000 | 0.32780 | 0.24834 | 4.4052 | 1202 | 1202000 | NOISELESS | True |
  [ok] VQE SPSA shots 0: error 0.3771 < half the untrained control 4.4052
  [ok] VQE CMAES shots 0: error 0.0480 < half the untrained control 4.4052
  [ok] VQE COBYLA shots 0: error 0.0390 < half the untrained control 4.4052
  [ok] VQE SPSA shots 1000: error 0.4048 < half the untrained control 4.4052
  [ok] VQE CMAES shots 1000: error 0.0675 < half the untrained control 4.4052
  [ok] VQE COBYLA shots 1000: error 0.8355 < half the untrained control 4.4052
  [ok] VQE best exact-arm error 0.0390 <= 0.1
  random search, 600 uniform draws scored exactly: best error 1.2076
  [ok] VQE CMAES shots 0: error 0.0480 < best of 600 exact-scored random draws 1.2076
  [ok] VQE CMAES shots 1000: error 0.0675 < best of 600 exact-scored random draws 1.2076
  [ok] VQE COBYLA shots 0: error 0.0390 < best of 600 exact-scored random draws 1.2076
  [ok] VQE COBYLA shots 1000: error 0.8355 < best of 600 exact-scored random draws 1.2076
  [ok] VQE SPSA shots 0: error 0.3771 < best of 600 exact-scored random draws 1.2076
  [ok] VQE SPSA shots 1000: error 0.4048 < best of 600 exact-scored random draws 1.2076

A1.2 VQLS 8x8 non-symmetric (3Q), shots_per_setting 2000
  [ok] A is non-symmetric
  [ok] VQLS raw: reported residual 1.251e-02 == stdlib ||Ax-b||/||b|| 1.251e-02
  [ok] VQLS raw-purify: reported residual 8.481e-03 == stdlib ||Ax-b||/||b|| 8.481e-03
  [ok] VQLS refined: reported residual 2.521e-08 == stdlib ||Ax-b||/||b|| 2.521e-08
  [ok] VQLS refined-purify: reported residual 5.602e-07 == stdlib ||Ax-b||/||b|| 5.602e-07
  [ok] VQLS untrained: reported residual 9.743e-01 == stdlib ||Ax-b||/||b|| 9.743e-01
  | arm | residual ||Ax-b||/||b|| | fidelity vs A^-1 b | circuits | shots | flags | qpu_eq |
  | raw | 1.251e-02 | 0.999886 | 4536 | 9072000 | NOISELESS | True |
  | raw-purify | 8.481e-03 | 0.999943 | 4640 | 9280000 | NOISELESS | True |
  | refined | 2.521e-08 | 1.000000 | 18096 | 36192000 | NOISELESS | True |
  | refined-purify | 5.602e-07 | 1.000000 | 13744 | 27488000 | NOISELESS | True |
  | untrained | 9.743e-01 | 0.000014 | 8 | 16000 | NOISELESS | True |
  | random x567 (equal circuits) | best 5.032e-01 / median 9.671e-01 | - | 4536 | - | - | - |
  [ok] VQLS raw (refine 0) residual 1.251e-02 <= 0.05
  [ok] VQLS refined (refine 8) residual 2.521e-08 <= 1e-6
  [ok] VQLS purify_state 1 arms: raw 8.481e-03 <= 0.05, refined 5.602e-07 <= 1e-6
  [ok] VQLS untrained (max_iters 0) residual 9.743e-01 > 10x trained raw
  [ok] VQLS trained raw 1.251e-02 beats the best of 567 random draws at equal circuits (5.032e-01)

A1.3 SKQD 8Q number-conserving (4 particles, 70-state sector) vs exact diag + symmetry-matched random control
  [ok] SKQD shots 500: variational (E -2.864139 >= E0 -2.864572)
  [ok] SKQD shots 500: error 0.433 mHa <= 1.0 mHa
  [ok] SKQD shots 500: >= 10x better than 16-dim random symmetry-matched control (median 11.448 mHa, ratio 26.4)
  [ok] SKQD shots 2000: variational (E -2.864488 >= E0 -2.864572)
  [ok] SKQD shots 2000: error 0.084 mHa <= 1.0 mHa
  [ok] SKQD shots 2000: >= 10x better than 18-dim random symmetry-matched control (median 11.290 mHa, ratio 134.2)
  | shots/step | E | error (mHa) vs E0=-2.864572 | subspace dim | random median (mHa) | random best (mHa) | ratio | circuits | shots | flags | qpu_eq |
  | 500 | -2.864139 | 0.433 | 16 | 11.448 | 5.221 | 26.4 | 8 | 4000 | NOISELESS | True |
  | 2000 | -2.864488 | 0.084 | 18 | 11.290 | 5.218 | 134.2 | 8 | 16000 | NOISELESS | True |
  | reference determinant only | -2.850000 | 14.572 | 1 | - | - | - | 0 | 0 | - | - |

A1.4 RT-QKLS 3Q (ZNE off) vs exact classical Krylov and equal-dimension random subspace projection
  | shots/circuit | residual (x rebuilt from c_k by stdlib e^{-iAk dt}) | exact Krylov K=6 | random K-dim median | circuits | shots | flags | qpu_eq | gate |
  | 0 | 1.5397e-02 | 4.54e-05 | 3.162e-01 | 21 | 0 | EXACT|NOISELESS | False | gated |
  | 200000 | 2.8387e-02 | 4.54e-05 | 3.162e-01 | 210 | 42000000 | NOISELESS | True | reported (not gated) |
  [ok] RT-QKLS exact arm (EXACT, qpu_equivalent False) residual 0.0154 <= 0.03
  [ok] RT-QKLS residual 0.0154 < 1/10 of random 6-dim subspace median 0.316
  [ok] exact classical Krylov 4.54e-05 <= quantum residual (Trotter + regularization floor)
  [ok] RT-QKLS 200k-shot arm (reported, regression bound only) residual 0.0284 < random median / 3

A1.5 HHL 5Q (1 system + 3 clock + 1 ancilla) vs exact A^-1 b / ||A^-1 b||; t0 = pi / ||A||_1 (signed-QPE Nyquist)
  [ok] HHL 1q-a: lambda_max t0 = 2.756 <= pi
  [ok] HHL 1q-a b=H m=3: fidelity 0.9587 beats no-inversion control 0.7353
  [ok] HHL 1q-a b=RY(1.2) m=3: fidelity 0.9375 beats no-inversion control 0.8235
  [ok] HHL 1q-a b=RY(2.0) m=3: fidelity 0.9878 beats no-inversion control 0.7470
  [ok] HHL 1q-b: lambda_max t0 = 2.800 <= pi
  [ok] HHL 1q-b b=H m=3: fidelity 0.9881 beats no-inversion control 0.6400
  [ok] HHL 1q-b b=RY(1.2) m=3: fidelity 0.9107 beats no-inversion control 0.6277
  [ok] HHL 1q-b b=RY(2.0) m=3: fidelity 0.9991 beats no-inversion control 0.7279
  [ok] HHL 1q-c: lambda_max t0 = 2.763 <= pi
  [ok] HHL 1q-c b=H m=3: fidelity 0.9989 beats no-inversion control 0.6622
  [ok] HHL gated 1q-c b=H 5Q shots 0: fidelity 0.99892 >= 0.96 (no-inversion control 0.6622 < 0.90), survival 0.3378, qpu_equivalent False
  [ok] HHL gated 1q-c b=H 5Q shots 4096: fidelity 0.99537 >= 0.93 (no-inversion control 0.6622 < 0.90), survival 0.3367, qpu_equivalent True
  [ok] HHL 1q-c b=RY(1.2) m=3: fidelity 0.9642 beats no-inversion control 0.6949
  [ok] HHL 1q-c b=RY(2.0) m=3: fidelity 0.9997 beats no-inversion control 0.7226
  [ok] HHL 1q-d: lambda_max t0 = 2.617 <= pi
  [ok] HHL 1q-d b=H m=3: fidelity 0.9584 beats no-inversion control 0.6753
  [ok] HHL 1q-d b=RY(1.2) m=3: fidelity 0.9003 beats no-inversion control 0.6802
  [ok] HHL 1q-d b=RY(2.0) m=3: fidelity 0.9876 beats no-inversion control 0.7431
  | system | eigenvalues | b | circuit qubits | shots | fidelity | survival values[0] | no-inversion control | circuits | shots | flags | qpu_eq | role |
  | 1q-a | 0.719, 2.281 | H | 5 | 0 | 0.95868 | 0.3542 | 0.7353 | 1 | 0 | EXACT|NOISELESS | False | sweep |
  | 1q-a | 0.719, 2.281 | H | 4 | 0 | 0.74669 | 0.1890 | 0.7353 | 1 | 0 | EXACT|NOISELESS | False | reported |
  | 1q-a | 0.719, 2.281 | H | 6 | 0 | 0.98619 | 0.2990 | 0.7353 | 1 | 0 | EXACT|NOISELESS | False | reported |
  | 1q-a | 0.719, 2.281 | RY(1.2) | 5 | 0 | 0.93755 | 0.2662 | 0.8235 | 1 | 0 | EXACT|NOISELESS | False | sweep |
  | 1q-a | 0.719, 2.281 | RY(1.2) | 4 | 0 | 0.80474 | 0.1748 | 0.8235 | 1 | 0 | EXACT|NOISELESS | False | reported |
  | 1q-a | 0.719, 2.281 | RY(1.2) | 6 | 0 | 0.98377 | 0.2055 | 0.8235 | 1 | 0 | EXACT|NOISELESS | False | reported |
  | 1q-a | 0.719, 2.281 | RY(2.0) | 5 | 0 | 0.98780 | 0.4962 | 0.7470 | 1 | 0 | EXACT|NOISELESS | False | sweep |
  | 1q-a | 0.719, 2.281 | RY(2.0) | 4 | 0 | 0.85372 | 0.2119 | 0.7470 | 1 | 0 | EXACT|NOISELESS | False | reported |
  | 1q-a | 0.719, 2.281 | RY(2.0) | 6 | 0 | 0.99261 | 0.4500 | 0.7470 | 1 | 0 | EXACT|NOISELESS | False | reported |
  | 1q-b | 0.615, 2.585 | H | 5 | 0 | 0.98806 | 0.4024 | 0.6400 | 1 | 0 | EXACT|NOISELESS | False | sweep |
  | 1q-b | 0.615, 2.585 | H | 4 | 0 | 0.60143 | 0.1347 | 0.6400 | 1 | 0 | EXACT|NOISELESS | False | reported |
  | 1q-b | 0.615, 2.585 | H | 6 | 0 | 0.98252 | 0.3663 | 0.6400 | 1 | 0 | EXACT|NOISELESS | False | reported |
  | 1q-b | 0.615, 2.585 | RY(1.2) | 5 | 0 | 0.91067 | 0.2856 | 0.6277 | 1 | 0 | EXACT|NOISELESS | False | sweep |
  | 1q-b | 0.615, 2.585 | RY(1.2) | 4 | 0 | 0.54942 | 0.1305 | 0.6277 | 1 | 0 | EXACT|NOISELESS | False | reported |
  | 1q-b | 0.615, 2.585 | RY(1.2) | 6 | 0 | 0.95805 | 0.2452 | 0.6277 | 1 | 0 | EXACT|NOISELESS | False | reported |
  | 1q-b | 0.615, 2.585 | RY(2.0) | 5 | 0 | 0.99909 | 0.5632 | 0.7279 | 1 | 0 | EXACT|NOISELESS | False | sweep |
  | 1q-b | 0.615, 2.585 | RY(2.0) | 4 | 0 | 0.79612 | 0.1405 | 0.7279 | 1 | 0 | EXACT|NOISELESS | False | reported |
  | 1q-b | 0.615, 2.585 | RY(2.0) | 6 | 0 | 0.99352 | 0.5332 | 0.7279 | 1 | 0 | EXACT|NOISELESS | False | reported |
  | 1q-c | 0.834, 3.166 | H | 5 | 0 | 0.99892 | 0.3378 | 0.6622 | 1 | 0 | EXACT|NOISELESS | False | GATED |
  | 1q-c | 0.834, 3.166 | H | 5 | 4096 | 0.99537 | 0.3367 | 0.6622 | 3 | 12288 | NOISELESS | True | GATED |
  | 1q-c | 0.834, 3.166 | H | 4 | 0 | 0.62544 | 0.0934 | 0.6622 | 1 | 0 | EXACT|NOISELESS | False | reported |
  | 1q-c | 0.834, 3.166 | H | 6 | 0 | 0.99901 | 0.2964 | 0.6622 | 1 | 0 | EXACT|NOISELESS | False | reported |
  | 1q-c | 0.834, 3.166 | RY(1.2) | 5 | 0 | 0.96415 | 0.2206 | 0.6949 | 1 | 0 | EXACT|NOISELESS | False | sweep |
  | 1q-c | 0.834, 3.166 | RY(1.2) | 4 | 0 | 0.63175 | 0.0895 | 0.6949 | 1 | 0 | EXACT|NOISELESS | False | reported |
  | 1q-c | 0.834, 3.166 | RY(1.2) | 6 | 0 | 0.99782 | 0.1739 | 0.6949 | 1 | 0 | EXACT|NOISELESS | False | reported |
  | 1q-c | 0.834, 3.166 | RY(2.0) | 5 | 0 | 0.99968 | 0.5098 | 0.7226 | 1 | 0 | EXACT|NOISELESS | False | sweep |
  | 1q-c | 0.834, 3.166 | RY(2.0) | 4 | 0 | 0.79175 | 0.0993 | 0.7226 | 1 | 0 | EXACT|NOISELESS | False | reported |
  | 1q-c | 0.834, 3.166 | RY(2.0) | 6 | 0 | 0.99961 | 0.4762 | 0.7226 | 1 | 0 | EXACT|NOISELESS | False | reported |
  | 1q-d | 0.592, 2.208 | H | 5 | 0 | 0.95843 | 0.4378 | 0.6753 | 1 | 0 | EXACT|NOISELESS | False | sweep |
  | 1q-d | 0.592, 2.208 | H | 4 | 0 | 0.52762 | 0.1980 | 0.6753 | 1 | 0 | EXACT|NOISELESS | False | reported |
  | 1q-d | 0.592, 2.208 | H | 6 | 0 | 0.97147 | 0.4071 | 0.6753 | 1 | 0 | EXACT|NOISELESS | False | reported |
  | 1q-d | 0.592, 2.208 | RY(1.2) | 5 | 0 | 0.90032 | 0.3317 | 0.6802 | 1 | 0 | EXACT|NOISELESS | False | sweep |
  | 1q-d | 0.592, 2.208 | RY(1.2) | 4 | 0 | 0.52952 | 0.1974 | 0.6802 | 1 | 0 | EXACT|NOISELESS | False | reported |
  | 1q-d | 0.592, 2.208 | RY(1.2) | 6 | 0 | 0.93634 | 0.2968 | 0.6802 | 1 | 0 | EXACT|NOISELESS | False | reported |
  | 1q-d | 0.592, 2.208 | RY(2.0) | 5 | 0 | 0.98763 | 0.5871 | 0.7431 | 1 | 0 | EXACT|NOISELESS | False | sweep |
  | 1q-d | 0.592, 2.208 | RY(2.0) | 4 | 0 | 0.73659 | 0.1989 | 0.7431 | 1 | 0 | EXACT|NOISELESS | False | reported |
  | 1q-d | 0.592, 2.208 | RY(2.0) | 6 | 0 | 0.98992 | 0.5623 | 0.7431 | 1 | 0 | EXACT|NOISELESS | False | reported |
  | 2q non-commuting | 1.127..2.873 | H H | 5 | 0 | 0.96534 | 0.2691 | 0.9096 | 1 | 0 | EXACT|NOISELESS | False | reported (t0 = pi/||A||_1) (lambda_max t0 = 0.94 pi) |
  | 2q non-commuting | 1.127..2.873 | X X | 5 | 0 | 0.08064 | 0.5332 | 0.9633 | 1 | 0 | EXACT|NOISELESS | False | reported: t0 = pi/2 violates |lambda|_max t0 <= pi (lambda_max t0 = 1.44 pi) |
  [ok] HHL 5Q sweep (4 systems x 3 inputs, m=3, exact): median fidelity 0.9759 >= 0.95 (min 0.9003, max 0.9997)

A1.6 QKernel FIDELITY / PROJECTED (2Q, 24 train / 16 test) and 5Q SWAP_CLASSIFIER vs RBF / linear / 1-NN
  [ok] FIDELITY KRR exact == stdlib Gram |<phi_i|phi_j>|^2 + stdlib ridge solve (max diff 1.55e-14)
  [ok] FIDELITY KRR shots 0: one decision value per test row
  [ok] FIDELITY KRR shots 2000: one decision value per test row
  [ok] FIDELITY SVM shots 0: one decision value per test row
  [ok] FIDELITY SVM shots 2000: one decision value per test row
  [ok] PROJECTED KRR shots 0: one decision value per test row
  [ok] PROJECTED KRR shots 2000: one decision value per test row
  [ok] PROJECTED SVM shots 0: one decision value per test row
  [ok] PROJECTED SVM shots 2000: one decision value per test row
  | model | shots/entry | test accuracy (16 rows) | circuits | shots | flags | qpu_eq |
  | FIDELITY KRR | 0 | 0.938 | 660 | 0 | EXACT|NOISELESS | False |
  | FIDELITY KRR | 2000 | 1.000 | 660 | 1320000 | NOISELESS | True |
  | FIDELITY SVM | 0 | 0.938 | 660 | 0 | EXACT|NOISELESS | False |
  | FIDELITY SVM | 2000 | 0.938 | 660 | 1320000 | NOISELESS | True |
  | PROJECTED KRR | 0 | 0.938 | 120 | 0 | EXACT|NOISELESS | False |
  | PROJECTED KRR | 2000 | 0.938 | 120 | 240000 | NOISELESS | True |
  | PROJECTED SVM | 0 | 0.938 | 120 | 0 | EXACT|NOISELESS | False |
  | PROJECTED SVM | 2000 | 0.938 | 120 | 240000 | NOISELESS | True |
  | classical RBF KRR (gamma 1) | - | 0.938 | 0 | 0 | - | - |
  | classical RBF SVM (gamma 1) | - | 1.000 | 0 | 0 | - | - |
  | classical linear KRR | - | 0.625 | 0 | 0 | - | - |
  | classical linear SVM | - | 0.688 | 0 | 0 | - | - |
  | classical 1-NN | - | 0.938 | 0 | 0 | - | - |
  | majority class | - | 0.625 | 0 | 0 | - | - |
  [ok] FIDELITY KRR shots 0: accuracy 0.938 > majority-class 0.625
  [ok] FIDELITY KRR shots 2000: accuracy 1.000 > majority-class 0.625
  [ok] FIDELITY SVM shots 0: accuracy 0.938 > majority-class 0.625
  [ok] FIDELITY SVM shots 2000: accuracy 0.938 > majority-class 0.625
  [ok] PROJECTED KRR shots 0: accuracy 0.938 > majority-class 0.625
  [ok] PROJECTED KRR shots 2000: accuracy 0.938 > majority-class 0.625
  [ok] PROJECTED SVM shots 0: accuracy 0.938 > majority-class 0.625
  [ok] PROJECTED SVM shots 2000: accuracy 0.938 > majority-class 0.625
  SWAP_CLASSIFIER/HELSTROM 5Q exact: accuracy 1.00 (1-NN control 1.00); circ 8 shots 0 2q 104 flags EXACT|NOISELESS qpu_eq False
  [ok] SWAP Helstrom exact <Z_a Z_l> == stdlib sum_m w_m y_m |<phi_m|phi~>|^2 (max diff 6.11e-16)
  [ok] SWAP Helstrom exact classifies all 8 test rows (1-NN control 1.00)

A2.1 PTM_PAULI vs DENSITY_MAT, ReadoutFix (compiled layout), Record/Replay bitwise resume
  [ok] ibmq-ourense-2019-09-29 twirl 0: PTM_PAULI == DENSITY_MAT on the 5Q SWAP classifier (max diff 1.28e-15)
  [ok] ibmq-ourense-2019-09-29 twirl 1: PTM_PAULI == DENSITY_MAT on the 5Q SWAP classifier (max diff 1.11e-15)
  [ok] synthetic-eagle-14q twirl 0: PTM_PAULI == DENSITY_MAT on the 5Q SWAP classifier (max diff 2.00e-15)
  [ok] synthetic-eagle-14q twirl 1: PTM_PAULI == DENSITY_MAT on the 5Q SWAP classifier (max diff 1.19e-15)
  [ok] synthetic-heron-14q twirl 0: PTM_PAULI == DENSITY_MAT on the 5Q SWAP classifier (max diff 2.11e-15)
  [ok] synthetic-heron-14q twirl 1: PTM_PAULI == DENSITY_MAT on the 5Q SWAP classifier (max diff 1.83e-15)
  | config | pauli_twirl_2q | max |PTM - DM| (5Q SWAP classifier) | noisy contrast a |
  | ibmq-ourense-2019-09-29 | 0 | 1.28e-15 | 0.7427 |
  | ibmq-ourense-2019-09-29 | 1 | 1.11e-15 | 0.7308 |
  | synthetic-eagle-14q | 0 | 2.00e-15 | 0.5825 |
  | synthetic-eagle-14q | 1 | 1.19e-15 | 0.5851 |
  | synthetic-heron-14q | 0 | 2.11e-15 | 0.8147 |
  | synthetic-heron-14q | 1 | 1.83e-15 | 0.8134 |
  [ok] heron-14q native RZZ twirl 0: PTM 2.044575056254 == DM 2.044575056254 (noiseless 2.089115)
  [ok] heron-14q native RZZ twirl 1: PTM 2.025995905550 == DM 2.025995905550 (noiseless 2.089115)
  [ok] hyq_compiler_run on the readout probe circuit (rc 0)
  [ok] readout probe routes to a non-identity layout [0, 3, 2, 1]
  | ourense 4Q star probe | <Z_0> .. <Z_3> | max dev from readout-free |
  | readout-free reference | 0.96047 -0.93778 0.94209 -0.93518 | - |
  | raw (readout error on) | 0.92590 -0.88526 0.92137 -0.90152 | 5.25e-02 |
  | ReadoutFix(layout [0, 3, 2, 1]) | 0.96047 -0.93778 0.94209 -0.93518 | 0.00e+00 |
  | ReadoutFix(reversed layout) | 0.96047 -0.90518 0.97602 -0.93518 | 3.39e-02 |
  | raw 200k shots | 0.92698 -0.88466 0.92159 -0.90238 | 5.31e-02 |
  | ReadoutFix 200k shots | 0.96160 -0.93714 0.94232 -0.93608 | 1.12e-03 |
  [ok] ReadoutFix with compiled layout recovers the readout-free <Z_q> (max dev 0.00e+00; raw 5.25e-02)
  [ok] a reversed layout mapping does not recover it (dev 3.39e-02)
  [ok] ReadoutFix sets MITIGATED
  [ok] ReadoutFix on 200k shots within 5 sigma of the readout-free value
  [ok] Replay(log) without fallback reproduces the recorded noisy VQE bitwise (E 1.8960000000000004)
  [ok] budget stop mid-run -> HYQ_E_BUDGET (-5)
  [ok] resume = Record(Replay(crash, fallback=live), part) + promote_log: bitwise equal to the uninterrupted run (promoted True)
  [ok] promoted log now replays the whole run with no fallback

A2.2 ibmq-ourense-2019-09-29 5Q SWAP_CLASSIFIER: CP_STRICT, CLIP_AER, ZNE, over-rotation, equal-shot arm
  [ok] ourense CP_STRICT -> HYQ_E_CALIBRATION (-7) (got -7)
  | pauli_twirl_2q | XY over-rotation (rad) | contrast a raw | a ZNE EXP(1,3,5) | acc raw | acc ZNE | cost raw | cost ZNE |
  | 0 | 0.00 | 0.7427 | 0.9790 | 1.00 | 1.00 | circ 8 shots 0 2q 176 flags EXACT qpu_eq False | circ 24 shots 0 2q 1584 flags EXACT|MITIGATED qpu_eq False |
  | 0 | 0.10 | 0.7359 | 1.0318 | 1.00 | 1.00 | circ 8 shots 0 2q 176 flags EXACT qpu_eq False | circ 24 shots 0 2q 1584 flags EXACT|MITIGATED qpu_eq False |
  | 1 | 0.00 | 0.7308 | 0.9227 | 1.00 | 1.00 | circ 8 shots 0 2q 176 flags EXACT qpu_eq False | circ 24 shots 0 2q 1584 flags EXACT|MITIGATED qpu_eq False |
  | 1 | 0.10 | 0.7242 | 0.9728 | 1.00 | 1.00 | circ 8 shots 0 2q 176 flags EXACT qpu_eq False | circ 24 shots 0 2q 1584 flags EXACT|MITIGATED qpu_eq False |
  [ok] tw0-orot0.00: ZNE EXP(1,3,5) moves the contrast toward 1 (0.7427 -> 0.9790)
  [ok] tw0-orot0.10: ZNE EXP(1,3,5) moves the contrast toward 1 (0.7359 -> 1.0318)
  [ok] tw1-orot0.00: ZNE EXP(1,3,5) moves the contrast toward 1 (0.7308 -> 0.9227)
  [ok] tw1-orot0.10: ZNE EXP(1,3,5) moves the contrast toward 1 (0.7242 -> 0.9728)
  [ok] over-rotation 0.10: twirled ZNE contrast 0.9728 within 0.05 of 1 (untwirled ZNE 1.0318: coherent error is not an exponential decay)
  [ok] ZNE LINEAR equal-shot arm: 240000 shots == unmitigated 240000, both QPU-equivalent
  [ok] LINEAR (1,3) variance inflation 5.016 ~ predicted 5.0
  [ok] ZNE EXPONENTIAL equal-shot arm: 240000 shots == unmitigated 240000, both QPU-equivalent
  | arm (total shots per entry 30000) | contrast a | std-error | variance ratio vs raw | cost |
  | unmitigated 30000/entry | 0.7366 | 0.00565 | 1.000 | circ 8 shots 240000 2q 176 flags - qpu_eq True |
  | ZNE LINEAR (1,3) 15000/fold | 0.8516 (analytic 0.8576) | 0.01265 | 5.016 | circ 16 shots 240000 2q 704 flags MITIGATED qpu_eq True |
  | ZNE EXPONENTIAL (1,3) 15000/fold | 0.9118 (analytic 0.9106) | 0.02168 | 14.728 | circ 16 shots 240000 2q 704 flags MITIGATED qpu_eq True |
  | empirical over 24 backend seeds (LINEAR) | raw mean 0.7296 / ZNE mean 0.8607 | sd 0.00455 / 0.00953 | 4.39 | - |
  [ok] empirical LINEAR variance ratio over 24 seeds 4.39 consistent with 5.0

A2.3 synthetic-eagle-14q (ECR) / synthetic-heron-14q (CZ, RZZ): CP_STRICT, noisy 10Q VQE, 6Q DM spot check
  [ok] synthetic-eagle-14q: re-evaluated noisy <H>(theta*) == VQE best (-8.254118)
  [ok] synthetic-eagle-14q: trained noisy E -8.2541 below the untrained control 7.3641 at equal evals
  [ok] synthetic-eagle-14q: ZNE EXP(1,3,5) -8.9709 closer to noiseless <H>(theta*) -9.3523 than raw -8.2541
  [ok] synthetic-eagle-14q 6Q: PTM_PAULI 4.663853602663 == DENSITY_MAT 4.663853602663
  [ok] synthetic-heron-14q: re-evaluated noisy <H>(theta*) == VQE best (-8.768641)
  [ok] synthetic-heron-14q: trained noisy E -8.7686 below the untrained control 7.9318 at equal evals
  [ok] synthetic-heron-14q: ZNE EXP(1,3,5) -9.0137 closer to noiseless <H>(theta*) -9.4066 than raw -8.7686
  [ok] synthetic-heron-14q 6Q: PTM_PAULI 4.814976138882 == DENSITY_MAT 4.814976138882
  | config | noisy VQE E | untrained control | ZNE EXP(1,3,5) at theta* | noiseless <H>(theta*) | E0 | circuits | 2q gates | flags | wall |
  | synthetic-eagle-14q | -8.2541 | 7.3641 | -8.9709 | -9.3523 | -11.0675 | 401 | 7218 | EXACT | 4.4 s |
  | synthetic-heron-14q | -8.7686 | 7.9318 | -9.0137 | -9.4066 | -11.0675 | 400 | 7200 | EXACT | 3.7 s |

A2.4 PTM_PAULI fold scaling (heron-14q, cache_block_qubits 6, shots 0, twirl 1, twirl_samples 0)
  | qubits | fuse_superops | t fold 1 (s) | t fold 3 | t fold 5 | t5/t1 (median of 15 interleaved hot) |
  | 10 | 1 | 0.0085 | 0.0093 | 0.0101 | 1.192 |
  | 12 | 1 | 0.2549 | 0.2568 | 0.2578 | 1.011 |
  | 10 | 0 | 0.0167 | 0.0389 | 0.0608 | 3.639 |
  [ok] 10Q fused t5/t1 1.192 <= 1.55
  [ok] 12Q fused t5/t1 1.011 <= 1.55
  [ok] 10Q unfused reference t5/t1 3.639 >= 2.5 (folding is real work without fusion)
  [ok] A4: 87 arms emit valid Report.to_json() with honest flags / qpu_equivalent / sizes / cost

acceptance: 124 passed, 0 failed in 39.9 s (87 arms) -> build/acceptance-odanaci-Creator-M16-A11UD.json
```

## dqe

```text
[gate_layout] 0.0 s
  note: C == Py parity: 32 configurations (Mode A 24, Mode B 8)
  note: G2 E6 -1.608957, J1-J2 E6 -2.507686 via Python == r026a C
[gate_parity] 0.6 s
  note: G5 NATIVE_SV   Mode A (N 8, 7 ckpts, E + jump) 0.0e+00 | Mode B 0.0e+00 | random-H Pauli probes 0.0e+00
  note: G5 PTM_PAULI   Mode A (N 8, 7 ckpts, E + jump) 1.4e-13 | Mode B 4.1e-15 | random-H Pauli probes 1.1e-14
  note: G5 SUPEROP_2N  Mode A (N 8, 7 ckpts, E + jump) 2.5e-13 | Mode B 3.9e-15 | random-H Pauli probes 8.5e-15
  note: G5 DENSITY_MAT Mode A (N 8, 7 ckpts, E + jump) 5.7e-13 | Mode B 1.9e-15 | random-H Pauli probes 4.9e-15
  note: G5 GPU NATIVE_SV   == CPU: max 2.2e-13 (Mode A + Mode B, energies and jump rates)
  note: G5 GPU PTM_PAULI   == CPU: max 1.5e-15 (Mode A + Mode B, energies and jump rates)
  note: G5 GPU SUPEROP_2N  == CPU: max 4.4e-15 (Mode A + Mode B, energies and jump rates)
[gate_engines] 150.5 s
  note: G3 Mode B triangle (defaults, S 20, N 23): 1.8000 -> -0.3420 -> -0.6599 -> precool 72.3% (3.1 s)
  note: G3 Mode B ferro 4Q (strength 1, S 14, N 18) from |1010>: E -5.000000000000 (E0 -5)
[gate_wide_modeb] 3.1 s
  note: G5 Ourense SUPEROP_2N (G2 pool, R 3, N 5): 1.1221 -> 0.1769 -> 0.2025 -> 0.1621 (noiseless final -1.2357, E0 -1.7649)
  note: G5 Ourense TRAJECTORIES 4000 shots: 0.1420 +- 0.0229 vs exact noisy 0.1621 (0.88 sigma)
  note: G5 Ourense ZNE(1,3,5) Richardson: 0.1135 (raw 0.1621, noiseless -1.2357)
  note: G5 Ourense ReadoutFix(n_sys = 2), 20000 shots: 0.1625 +- 0.0106
  note: ReadoutFix(n_sys) + measure_ancilla_jumps -> HyqError rc -1 (dqe.h: default 0 is the ReadoutFix(n_sys)-safe setting)
  note: G5 GPU noisy SUPEROP_2N == CPU: 3.3e-16
[gate_noisy] 4.6 s
  1-step DQELocal on the triangle (RY; PAULI_ROT(Y_a x P_b); kick):
    q0: -------------[X:P(π/4)]--*--
                         |       |
    q1: ----------------[X]------+--
                         |       |
    q2: -----------------+-------+--
                         |       |
    q3: --[RY(π/4)]-----[Y]------*--
  note: providers mock cloud (Mode A R 2 + Mode B S 3, 4000 shots, jumps on): worst 1.68 sigma vs exact
[gate_tools] 0.3 s
[gate_validation] 0.0 s
test_dqe.py: 194 checks, 0 failures (159.22 s)
```

## demo-cpu

```text
hyq DQE demo | backend: NoiselessSim(NATIVE_SV) | HYQ_USE_GPU=0 | CUDA available: True

[1] 2-qubit TFIM  H = -Z0Z1 - 0.8 (X0 + X1), from |+->  (X0X1 = -1: zero ground-state overlap)
    E0 -1.88680, gap 0.8868, default pool {Z, X, Y} per qubit, tau 1, auto filter
    DQELindblad (filtered)         anc   E          F_gs    jump
                                     0   +0.00000   -0.0000    -
                                     1   +0.11541   0.0243  0.0243
                                     2   -0.68651   0.0242  0.4012
                                     3   -1.20775   0.3845  0.3612
                                     4   -1.52868   0.7050  0.3220
                                     5   -1.58743   0.7035  0.0326
                                     6   -1.68389   0.7952  0.0908
                                     7   -1.73606   0.8804  0.0865
                                     8   -1.75777   0.8792  0.0136
                                     9   -1.80308   0.9187  0.0386
                                    10   -1.82975   0.9556  0.0382
    unfiltered bath (control)       10   -0.08165   0.2722
    jump witness: mean ancilla jump rate 0.2282 over rounds 1-5 -> 0.0535 over rounds 6-10 (the bath finds
    less energy to remove; single rounds vary with the pool operator, so compare averages)

[2] 3-qubit XXZ triangle (XY 0.5, Z 0.4, h_z 0.2), from |000>  (E = +1.8, zero ground overlap)
    E0 -1.60000, gap 0.4000, pool {X_j, Y_j}, gap_est 0.4, tau 2
    DQELindblad (filtered)         anc   E          F_gs    jump
                                     0   +1.80000   0.0000    -
                                     1   -0.35924   0.0002  0.7145
                                     2   -1.01962   0.1058  0.3557
                                     3   -1.41440   0.6642  0.5967
                                     4   -1.44770   0.7706  0.1214
                                     5   -1.54056   0.9372  0.1759
                                     6   -1.56417   0.9692  0.0416
    unfiltered bath (control)        6   +1.52608   0.0043

[3] Mode A (Lindblad, filtered) vs Mode B (local weak-measurement, no filter)
    model                                      Mode A (R 6, {X_j, Y_j}) Mode B
    ferro Ising + Z field 3Q, |101> (E0 -3.50) E -3.49491 F 0.9984   E -3.50000 F 1.0000 (S 10, strength 1)
    XXZ triangle from |000> (E0 -1.60)         E -1.56417 F 0.9692   E -0.34196 F 0.4050 (S 12, defaults)
    frustration-free: every local term can be cooled at once, so Mode B is exact without any time
    evolution under H; frustrated: local projectors fight each other and Mode B only precools
    (63% of the gap closed), while Mode A's energy filter reaches the ground state

[4] One DQELocal step on the triangle (system q0..q2, ancilla q3):
    q0: -------------[X:P(π/4)]--*--
                         |       |
    q1: ----------------[X]------+--
                         |       |
    q2: -----------------+-------+--
                         |       |
    q3: --[RY(π/4)]-----[Y]------*--

[5] Noisy resilience: 2Q problem  H = Z0Z1 + 0.7 (X0 + X1) + 0.2 Z0, pool {Y0, Z1}, R 3 (N 5) on Ourense
    noiseless                          +1.2000  -0.4926  -0.7258  -1.2357
    Ourense PTM_PAULI                  +1.1221  +0.1769  +0.2025  +0.1621
    Ourense SUPEROP_2N                 +1.1221  +0.1769  +0.2025  +0.1621
    Ourense TRAJECTORIES (4000 shots/group) +1.1017  +0.2031  +0.2005  +0.1420  (final +- 0.0229)
    the bath keeps removing energy under noise; gate errors set a floor above E0 = -1.7649

[6] CPU vs GPU parity
    NATIVE_SV   GPU == CPU  max |diff| 1.4e-12
    PTM_PAULI   GPU == CPU  max |diff| 5.8e-15
    SUPEROP_2N  GPU == CPU  max |diff| 2.6e-13

all demo checks passed in 50.1 s
```

## demo-gpu

```text
NVIDIA GeForce RTX 3050 Ti Laptop GPU, 100 %, 8 MiB
hyq DQE demo | backend: GpuNoiselessSim(NATIVE_SV) | HYQ_USE_GPU=1 | CUDA available: True

[1] 2-qubit TFIM  H = -Z0Z1 - 0.8 (X0 + X1), from |+->  (X0X1 = -1: zero ground-state overlap)
    E0 -1.88680, gap 0.8868, default pool {Z, X, Y} per qubit, tau 1, auto filter
    DQELindblad (filtered)         anc   E          F_gs    jump
                                     0   +0.00000   -0.0000    -
                                     1   +0.11541   0.0243  0.0243
                                     2   -0.68651   0.0242  0.4012
                                     3   -1.20775   0.3845  0.3612
                                     4   -1.52868   0.7050  0.3220
                                     5   -1.58743   0.7035  0.0326
                                     6   -1.68389   0.7952  0.0908
                                     7   -1.73606   0.8804  0.0865
                                     8   -1.75777   0.8792  0.0136
                                     9   -1.80308   0.9187  0.0386
                                    10   -1.82975   0.9556  0.0382
    unfiltered bath (control)       10   -0.08165   0.2722
    jump witness: mean ancilla jump rate 0.2282 over rounds 1-5 -> 0.0535 over rounds 6-10 (the bath finds
    less energy to remove; single rounds vary with the pool operator, so compare averages)

[2] 3-qubit XXZ triangle (XY 0.5, Z 0.4, h_z 0.2), from |000>  (E = +1.8, zero ground overlap)
    E0 -1.60000, gap 0.4000, pool {X_j, Y_j}, gap_est 0.4, tau 2
    DQELindblad (filtered)         anc   E          F_gs    jump
                                     0   +1.80000   0.0000    -
                                     1   -0.35924   0.0002  0.7145
                                     2   -1.01962   0.1058  0.3557
                                     3   -1.41440   0.6642  0.5967
                                     4   -1.44770   0.7706  0.1214
                                     5   -1.54056   0.9372  0.1759
                                     6   -1.56417   0.9692  0.0416
    unfiltered bath (control)        6   +1.52608   0.0043

[3] Mode A (Lindblad, filtered) vs Mode B (local weak-measurement, no filter)
    model                                      Mode A (R 6, {X_j, Y_j}) Mode B
    ferro Ising + Z field 3Q, |101> (E0 -3.50) E -3.49491 F 0.9984   E -3.50000 F 1.0000 (S 10, strength 1)
    XXZ triangle from |000> (E0 -1.60)         E -1.56417 F 0.9692   E -0.34196 F 0.4050 (S 12, defaults)
    frustration-free: every local term can be cooled at once, so Mode B is exact without any time
    evolution under H; frustrated: local projectors fight each other and Mode B only precools
    (63% of the gap closed), while Mode A's energy filter reaches the ground state

[4] One DQELocal step on the triangle (system q0..q2, ancilla q3):
    q0: -------------[X:P(π/4)]--*--
                         |       |
    q1: ----------------[X]------+--
                         |       |
    q2: -----------------+-------+--
                         |       |
    q3: --[RY(π/4)]-----[Y]------*--

[5] Noisy resilience: 2Q problem  H = Z0Z1 + 0.7 (X0 + X1) + 0.2 Z0, pool {Y0, Z1}, R 3 (N 5) on Ourense
    noiseless                          +1.2000  -0.4926  -0.7258  -1.2357
    Ourense PTM_PAULI                  +1.1221  +0.1769  +0.2025  +0.1621
    Ourense SUPEROP_2N                 +1.1221  +0.1769  +0.2025  +0.1621
    Ourense TRAJECTORIES (4000 shots/group) +1.1017  +0.2031  +0.2005  +0.1420  (final +- 0.0229)
    the bath keeps removing energy under noise; gate errors set a floor above E0 = -1.7649

[6] CPU vs GPU parity
    NATIVE_SV   GPU == CPU  max |diff| 1.4e-12
    PTM_PAULI   GPU == CPU  max |diff| 5.8e-15
    SUPEROP_2N  GPU == CPU  max |diff| 2.6e-13

all demo checks passed in 48.0 s
```

