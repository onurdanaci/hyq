# Run Summary — `20261226T125315Z-laptop-02-excited-rs1-laptop02`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r023b-alg-qse-vqd` · **Commit:** `7b3ec3e`
- **Exit Code:** `0` · **Walltime:** `28.933s`
- **Command:** `HYQ_ASAN=1 sh ~/hyq_work/r023b_gates.sh /opt/homebrew/bin/python3.12`

## Output Tail (<= 45 lines)

```text
py_bindings checks: 149, failures: 0
PASS: 144 checks, 0 failures
PASS: 144 checks, 0 failures
PASS: 144 checks, 0 failures
  VQD adjoint          worst err 2.5e-09, overlap 1.1e-10 over 4 seeds (0.37 s)
  VQD destructive_swap worst err 2.5e-09, overlap 1.1e-10 over 4 seeds (2.37 s)
  VQD swap_test        worst err 2.5e-09, overlap 1.1e-10 over 4 seeds (1.00 s)
  SSVQE w=[3,2,1] worst err 3.6e-15 over 3 seeds (0.57 s)
  GPU: CPU-only build or no device -> GPU parity skipped
test_excited.py: 155 checks, 0 failures (5.65 s)
test_primitives.py: 141 checks, 0 failures (0.12 s)
test_ansatz.py: 105 checks, 0 failures (0.06 s)
All library #include boundaries and domain-word firewalls verified clean.
1318 files, 2551 links and inputs checked, 1 broken
links: only Air-absolute targets unresolved on this host:
blueprint.md: /Users/odanaci/.gemini/antigravity/brain/6e9004ab-4024-4fd7-9100-a5b01e384916/architecture_loop.png
r023b gates rc=0
```
