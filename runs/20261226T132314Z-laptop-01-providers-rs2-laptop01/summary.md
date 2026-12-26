# Run Summary — `20261226T132314Z-laptop-01-providers-rs2-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r023a-cloud-qpu-providers` · **Commit:** `c725e30`
- **Exit Code:** `0` · **Walltime:** `79.654s`
- **Command:** `sh ~/hyq_work/r023a_gates.sh /usr/bin/python3.10`

## Output Tail (<= 45 lines)

```text
py_bindings checks: 149, failures: 0
gate_3 worst errors: braket_ankaa 2.7e-15, braket_aria 2.0e-14, braket_garnet 1.3e-14, braket_sv1 2.6e-15, ionq 1.9e-14, iqm 1.3e-14, ir_state 1.8e-15, layout_dist 2.6e-15, native_gpi_ms 2.0e-14, native_prx_cz 1.3e-14, native_raw_gpi_ms 1.7e-14, native_raw_prx_cz 4.9e-15, native_raw_rx_rz_cz 2.1e-15, native_rx_rz_cz 2.7e-15, qasm3_dist 2.6e-15, qasm3_infid 3.8e-15, qiskit_ops 2.6e-15, raw_ir_dist 1.1e-15
readout: physical slice err 1.347e-03, naive slice err 6.908e-01
test_providers: 629 checks, 0 failures, 2.49 s (python 3.10.12)
test_cal.py: 67 checks, 0 failures
test_qaoa.py: 59 checks, 0 failures
test_shadows.py: 157 checks, 0 failures (13.13 s)
test_primitives.py: 146 checks, 0 failures (0.43 s)
test_ansatz.py: 109 checks, 0 failures (0.45 s)
test_draw.py: 184 checks, 0 failures
All library #include boundaries and domain-word firewalls verified clean.
2238 files, 2575 links and inputs checked, 1 broken
r023a gates rc=0
```
