# Run Summary — `20261228T170507Z-local-py-cut-air-ffsim-v2`

- **Target:** `local` (`localhost`)
- **Round:** `r027b-py-cut-ffsim` · **Commit:** `619c345`
- **Exit Code:** `0` · **Walltime:** `214.291s`
- **Command:** `set -o pipefail; LOGDIR=/private/tmp/claude-501/s/305095304063/scratchpad FFPY=/private/tmp/claude-501/s/305095304063/scratchpad/ffvenv/bin/python sh /private/tmp/claude-501/s/305095304063/scratchpad/r027b_run.sh /Users/odanaci/Dropbox/SURF/qiskit_scaluq_c 0`

## Output Tail (<= 45 lines)

```text
[cut-ffsim] [gate_track_b] 0.2 s
[cut-ffsim]   note: blocked_jw_from_fermion_tensors: 185 terms == r027a H185 table, max |diff| 1.1e-13 (0.011 s, pure Python)
[cut-ffsim]   note: G3.2 8Q active space: forged E(theta*) -74.994118570955 == 2N-qubit mirror -74.994118570955 (|dE| 2.8e-14, |dh| 3.1e-13); 1.3112 mHa above FCI
[cut-ffsim]   note: U != V open-shell (bitstrings_B, spin_symmetric 0): forged -73.907667218777 == mirror (|dE| 2.8e-14); product prep |dE| 0.0e+00; Heisenberg refused (E_ARG, V == U only)
[cut-ffsim]   note: compile_forged_subcircuits: 4 Ourense snapshots (Compiler default backend_kind QISKIT_C -> built-in pass unless USE_QISKIT_C=1), 2Q counts [60, 60, 61, 61]
[cut-ffsim] [gate_track_a] 0.0 s
[cut-ffsim]   note: C hyq_run == run_python_loop bitwise: CutVQE (SPSA 60) E 0.322055666384, CutBlockVQE (HOMOTOPY 3 sweeps) E -0.452595220151, ForgedVQE (COBYLA 40) E -74.9935132483
[cut-ffsim]   note: cut value and forged energy bitwise identical through PythonQpuBackend(forward_to), MuxBackend round-robin, MuxBackend tightest-fit, ParallelMultiQpuBackend, ParallelMultiQpuBackend tightest-fit, CircuitTap
[cut-ffsim] [gate_bitwise] 0.0 s
[cut-ffsim]   note: MuxBackend partial spend: inner backend 1 failed (-4) after 1 inner backend(s) ran; partial spend circuits=10 shots=0 two_qubit_gates=28 seconds=5e-06; inner error: PythonQpuBa
[cut-ffsim]   note: ParallelMultiQpuBackend partial spend: inner backend 1 failed (-4): PythonQpuBackend: injected device failure after 1 inner backend(s) completed; partial spend circuits=10 shots=0 two_qubit
[cut-ffsim]   note: Mux over two 0.25 s devices: wall 0.52 s (overlap -0.00 s)
[cut-ffsim]   note: Parallel over two 0.25 s devices: wall 0.26 s (overlap 0.25 s)
[cut-ffsim] [gate_mux] 1.3 s
[cut-ffsim]   block 0 sub-circuit, branch pair (0, 1), REAL part:
[cut-ffsim]     q0: --[RY(θ[3]+0.2)]------------[H]--------------*---[SDG]--*--
[cut-ffsim]                                                      |          |
[cut-ffsim]     q1: --[RY(θ[5]+0.2)]--[RZ(0.6684*θ[8]-0.2692)]--(+)---------+--
[cut-ffsim]                                                                 |
[cut-ffsim]     q2: -------[H]----------------------------------------------*--
[cut-ffsim]     
[cut-ffsim]     q0: --[RX(0.8417*θ[11]-0.2741)]---[RY(1.201*θ[17]-0.2128)]---
[cut-ffsim]     
[cut-ffsim]     q1: -------------[H]-------------[RY(0.5542*θ[18]+0.03304)]--
[cut-ffsim]     
[cut-ffsim]     q2: -------------[H]-----------------------------------------
[cut-ffsim]   note: Ourense SUPEROP_2N cut value 0.2320 (readout-free 0.2090, noiseless 0.1854); ReadoutFix(3), 20000 shots: 0.2044 +- 0.0054 = 0.85 sigma from readout-free (narrower 2-qubit bodies included)
[cut-ffsim]   note: Ourense ZNE(1,3,5) cut value 0.2159 (raw 0.2320, noiseless 0.1854)
[cut-ffsim]   note: mock cloud (4000 shots/group): 0.1905 +- 0.0124 (0.41 sigma); 2 mock QPUs in parallel 0.1905 +- 0.0124 (0.41 sigma); exact 0.1854
[cut-ffsim] [gate_tools] 0.3 s
[cut-ffsim]   note: stdlib firewall (numpy / scipy / qiskit / ffsim blocked): import hyq + hyq.cut + hyq.cut_ffsim, blocked JW, adapter and forging run: FIREWALL-OK 25 terms 1.608784276735
[cut-ffsim] [gate_ffsim_mock] 0.1 s
[cut-ffsim]   note: ffsim 0.0.87, numpy 2.5.5
[cut-ffsim]   note: hop gate (p, q) / (q, p), 3 references: |hyq - ffsim| <= 2.0e-13
[cut-ffsim]   note: multireference_state_prod adjacent, closed shell:     E -73.439852977952, |hyq - ffsim| 2.1e-13
[cut-ffsim]   note: multireference_state_prod non-adjacent, closed shell: E -73.701698694200, |hyq - ffsim| 2.0e-13
[cut-ffsim]   note: multireference_state_prod U != V, open shell:         E -73.868989779905, |hyq - ffsim| 7.1e-14
[cut-ffsim]   note: multireference_state_prod U == V, open shell:         E -73.753038101949, |hyq - ffsim| 0.0e+00
[cut-ffsim]   note: G3.2 theta* through ffsim.multireference_state_prod: -74.994118570955 (|d| 1.6e-13 vs C forging)
[cut-ffsim]   note: random PSD N = 3 tensors, 118 terms: |hyq - multireference_state_prod| 1.6e-15, |hyq - linear_operator| 3.6e-15
[cut-ffsim]   note: random PSD N = 5 tensors, 876 terms: |hyq - multireference_state_prod| 1.8e-15, |hyq - linear_operator| 5.8e-15
[cut-ffsim] [gate_ffsim_real] 1.0 s
[cut-ffsim] [gate_validation] 0.0 s
[cut-ffsim] test_cut.py: 303 checks, 0 failures (2.96 s)
r027b fleet run: all steps passed
```
