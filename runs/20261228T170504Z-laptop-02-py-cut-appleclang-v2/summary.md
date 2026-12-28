# Run Summary — `20261228T170504Z-laptop-02-py-cut-appleclang-v2`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r027b-py-cut-ffsim` · **Commit:** `619c345`
- **Exit Code:** `0` · **Walltime:** `133.559s`
- **Command:** `set -o pipefail; LOGDIR=/tmp sh $HOME/hyq_work/r027b_run.sh $HOME/hyq_work/qiskit_scaluq_c 0`

## Output Tail (<= 45 lines)

```text
[examples]     no CUDA device: skipped
[examples] all demo checks passed in 6.2 s
[acceptance] acceptance: 124 passed, 0 failed in 37.8 s (87 arms) -> build/acceptance-M26FDJ73JND24.json
[cut]   note: layout: 22 exports, 7 structs, 75 offsetof comments == ctypes
[cut] [gate_layout] 0.0 s
[cut]   note: Track (b) multi-cut: 27 cases (K 2/3/4 x k_cuts 1/2/3): |cut - uncut| <= 7.8e-16, |C - Py mirror| <= 1.9e-16
[cut]   note: spm_cross: mirror Tr M = -1.1e-18, NORM_TRACE refused with HYQ_E_NUMERIC as cut.h specifies
[cut]   note: SPM_DIAG / CROSS / CUSTOM (+ NORM_TRACE) == Python mirror; cut overlap / <a|O|b> == uncut primitives: 1.4e-16 / 2.2e-16
[cut] [gate_track_b] 0.1 s
[cut]   note: blocked_jw_from_fermion_tensors: 185 terms == r027a H185 table, max |diff| 1.1e-13 (0.014 s, pure Python)
[cut]   note: G3.2 8Q active space: forged E(theta*) -74.994118570955 == 2N-qubit mirror -74.994118570955 (|dE| 1.4e-14, |dh| 2.2e-13); 1.3112 mHa above FCI
[cut]   note: U != V open-shell (bitstrings_B, spin_symmetric 0): forged -73.907667218777 == mirror (|dE| 1.4e-14); product prep |dE| 0.0e+00; Heisenberg refused (E_ARG, V == U only)
[cut]   note: compile_forged_subcircuits: 4 Ourense snapshots (Compiler default backend_kind QISKIT_C -> built-in pass unless USE_QISKIT_C=1), 2Q counts [60, 60, 61, 61]
[cut] [gate_track_a] 0.0 s
[cut]   note: C hyq_run == run_python_loop bitwise: CutVQE (SPSA 60) E 0.322055666384, CutBlockVQE (HOMOTOPY 3 sweeps) E -0.452595220151, ForgedVQE (COBYLA 40) E -74.9935132483
[cut]   note: cut value and forged energy bitwise identical through PythonQpuBackend(forward_to), MuxBackend round-robin, MuxBackend tightest-fit, ParallelMultiQpuBackend, ParallelMultiQpuBackend tightest-fit, CircuitTap
[cut] [gate_bitwise] 0.0 s
[cut]   note: MuxBackend partial spend: inner backend 1 failed (-4) after 1 inner backend(s) ran; partial spend circuits=10 shots=0 two_qubit_gates=28 seconds=3e-06; inner error: PythonQpuBa
[cut]   note: ParallelMultiQpuBackend partial spend: inner backend 1 failed (-4): PythonQpuBackend: injected device failure after 1 inner backend(s) completed; partial spend circuits=10 shots=0 two_qubit
[cut]   note: Mux over two 0.25 s devices: wall 0.51 s (overlap -0.00 s)
[cut]   note: Parallel over two 0.25 s devices: wall 0.26 s (overlap 0.26 s)
[cut] [gate_mux] 1.3 s
[cut]   block 0 sub-circuit, branch pair (0, 1), REAL part:
[cut]     q0: --[RY(θ[3]+0.2)]------------[H]--------------*---[SDG]--*--
[cut]                                                      |          |
[cut]     q1: --[RY(θ[5]+0.2)]--[RZ(0.6684*θ[8]-0.2692)]--(+)---------+--
[cut]                                                                 |
[cut]     q2: -------[H]----------------------------------------------*--
[cut]     
[cut]     q0: --[RX(0.8417*θ[11]-0.2741)]---[RY(1.201*θ[17]-0.2128)]---
[cut]     
[cut]     q1: -------------[H]-------------[RY(0.5542*θ[18]+0.03304)]--
[cut]     
[cut]     q2: -------------[H]-----------------------------------------
[cut]   note: Ourense SUPEROP_2N cut value 0.2320 (readout-free 0.2090, noiseless 0.1854); ReadoutFix(3), 20000 shots: 0.2044 +- 0.0054 = 0.85 sigma from readout-free (narrower 2-qubit bodies included)
[cut]   note: Ourense ZNE(1,3,5) cut value 0.2159 (raw 0.2320, noiseless 0.1854)
[cut]   note: mock cloud (4000 shots/group): 0.1905 +- 0.0124 (0.41 sigma); 2 mock QPUs in parallel 0.1905 +- 0.0124 (0.41 sigma); exact 0.1854
[cut] [gate_tools] 0.3 s
[cut]   note: stdlib firewall (numpy / scipy / qiskit / ffsim blocked): import hyq + hyq.cut + hyq.cut_ffsim, blocked JW, adapter and forging run: FIREWALL-OK 25 terms 1.608784276735
[cut] [gate_ffsim_mock] 0.1 s
[cut]   note: ffsim / numpy not importable in /Library/Developer/CommandLineTools/usr/bin/python3: gate_ffsim_real skipped (run with an ffsim venv)
[cut] [gate_ffsim_real] 0.0 s
[cut] [gate_validation] 0.0 s
[cut] test_cut.py: 292 checks, 0 failures (1.91 s)
r027b fleet run: all steps passed
```
