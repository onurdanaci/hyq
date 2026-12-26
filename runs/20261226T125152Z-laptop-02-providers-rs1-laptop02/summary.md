# Run Summary — `20261226T125152Z-laptop-02-providers-rs1-laptop02`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r023a-cloud-qpu-providers` · **Commit:** `7b3ec3e`
- **Exit Code:** `0` · **Walltime:** `66.675s`
- **Command:** `sh ~/hyq_work/r023a_gates.sh /opt/homebrew/bin/python3.12`

## Output Tail (<= 45 lines)

```text
py_bindings checks: 149, failures: 0
gate_3 worst errors: braket_ankaa 3.6e-15, braket_aria 1.9e-14, braket_garnet 1.3e-14, braket_sv1 2.6e-15, ionq 1.9e-14, iqm 1.3e-14, ir_state 2.1e-15, layout_dist 2.6e-15, native_gpi_ms 1.9e-14, native_prx_cz 1.3e-14, native_raw_gpi_ms 1.7e-14, native_raw_prx_cz 4.5e-15, native_raw_rx_rz_cz 2.9e-15, native_rx_rz_cz 3.6e-15, qasm3_dist 2.6e-15, qasm3_infid 3.9e-15, qiskit_ops 2.6e-15, raw_ir_dist 1.1e-15
readout: physical slice err 1.347e-03, naive slice err 6.908e-01
test_providers: 618 checks, 0 failures, 1.10 s (python 3.12.16)
test_cal.py: 67 checks, 0 failures
test_qaoa.py: 59 checks, 0 failures
test_shadows.py: 151 checks, 0 failures (3.25 s)
test_primitives.py: 141 checks, 0 failures (0.12 s)
test_ansatz.py: 105 checks, 0 failures (0.06 s)
test_draw.py: 184 checks, 0 failures
All library #include boundaries and domain-word firewalls verified clean.
1318 files, 2551 links and inputs checked, 1 broken
r023a gates rc=0
```
