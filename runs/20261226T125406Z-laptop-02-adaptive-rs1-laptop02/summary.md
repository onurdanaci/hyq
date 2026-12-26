# Run Summary — `20261226T125406Z-laptop-02-adaptive-rs1-laptop02`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r023c-alg-qng-adapt` · **Commit:** `7b3ec3e`
- **Exit Code:** `0` · **Walltime:** `46.976s`
- **Command:** `HYQ_ASAN=1 sh ~/hyq_work/r023c_gates.sh /opt/homebrew/bin/python3.12`

## Output Tail (<= 45 lines)

```text
py_bindings checks: 149, failures: 0
PASS: 264 checks, 0 failures
PASS: 264 checks, 0 failures
PASS: 264 checks, 0 failures
  identity: worst theta_1 |diff| 1.55e-15
  VarQITE: max |E - E_exact| 2.472e-03 (dtau 0.01), 1.234e-03 (0.005)
  QNG vs GD: iterations {'gd': 90, 'qng': 8}, circuit ratio 9.14
  ADAPT: exact <= 4 ops; shadow seeds 1-3 pass; readout-inverse run flags 7
  GPU: CPU-only build or no device -> GPU parity skipped
test_adaptive.py: 88 checks, 0 failures (6.62 s)
test_excited.py: 155 checks, 0 failures (5.66 s)
test_shadows.py: 151 checks, 0 failures (3.27 s)
test_primitives.py: 141 checks, 0 failures (0.12 s)
All library #include boundaries and domain-word firewalls verified clean.
1318 files, 2551 links and inputs checked, 1 broken
links: only Air-absolute targets unresolved on this host:
blueprint.md: /Users/odanaci/.gemini/antigravity/brain/6e9004ab-4024-4fd7-9100-a5b01e384916/architecture_loop.png
r023c gates rc=0
```
