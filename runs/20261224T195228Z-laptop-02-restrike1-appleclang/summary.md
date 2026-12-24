# Run Summary — `20261224T195228Z-laptop-02-restrike1-appleclang`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r020a-py-circuit-draw-tap` · **Commit:** `423cfcd`
- **Exit Code:** `0` · **Walltime:** `47.649s`
- **Command:** `sh ~/hyq_work/r020a_gates.sh`

## Output Tail (<= 45 lines)

```text
Apple clang version 21.0.0 (clang-2100.4.1.1)
Python 3.9.6
matplotlib absent (mpl tier skipped)
libhyq_core: ALL PHASE-0 C99 ACCEPTANCE TESTS PASSED.
libhyq_core: ALL PHASE-0 C99 ACCEPTANCE TESTS PASSED.
All library #include boundaries and domain-word firewalls verified clean.
py_bindings checks: 149, failures: 0
  matplotlib not installed: mpl tier skipped
test_draw.py: 184 checks, 0 failures
test_cal: 517 checks, 0 failures (24.4 s)
test_cal.py: 67 checks, 0 failures
  M_8 p=2: <H_C> = -8.377098, ratio 0.9473 (p=0 / uniform 0.5862), decoded z=210 cut cost -9.6 = C_min -9.6, max cut 11.6
  M_8 p=3: <H_C> = -9.273757, ratio 0.9859 (p=0 / uniform 0.5862), decoded z=180 cut cost -9.6 = C_min -9.6, max cut 11.6
  exact cover p=3 MIXER_X      : <H_C> = 4.2965 (uniform over all z 10.0000), decoded z=75 C(z) = 0
  exact cover p=3 MIXER_XY_RING: <H_C> = 6.5276 (uniform over weight 4 7.8571), decoded z=75 C(z) = 0
test_qaoa: 591 checks, 0 failures
  M_8 p=2: <H_C> = -7.972753, ratio 0.9299, decoded z=45 (cost -9.6 = C_min)
  exact cover p=3 XY_RING: <H_C> = 6.2865, decoded z=75 C = 0.0
test_qaoa.py: 59 checks, 0 failures
All library #include boundaries and domain-word firewalls verified clean.
866 files, 1714 links and inputs checked, 1 broken
links: the only broken link is blueprint.md's absolute /Users/odanaci/.gemini path (exists on the Air only; outside r020a scope)
exit=0
```
