# Run Summary — `20261229T000011Z-laptop-02-ux-doctor-portal-appleclang-v2`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r028a-ux-portal-doctor` · **Commit:** `6420f40`
- **Exit Code:** `1` · **Walltime:** `13.507s`
- **Command:** `set -o pipefail; LOGDIR=/tmp sh /tmp/r028a_run.sh ~/hyq_work/qiskit_scaluq_c 0`

## Output Tail (<= 45 lines)

```text
[ux] test_baseline_fixture_passes (test_onboarding_ux.G8Check) ... ok
[ux] test_c_qising_lesson_never_imports_hyq (test_onboarding_ux.G8Check) ... ok
[ux] test_d_banned_word_forms (test_onboarding_ux.G8Check) ... ok
[ux] test_e_stub_lifecycle (test_onboarding_ux.G8Check) ... ok
[ux] test_real_repository_check_passes_without_require (test_onboarding_ux.G8Check) ... ok
[ux] test_append_only_phony_block (test_onboarding_ux.MakefileTargets) ... ok
[ux] 
[ux] ======================================================================
[ux] FAIL: test_h15_no_check_out_flag (test_onboarding_ux.G1DoctorPins)
[ux] ----------------------------------------------------------------------
[ux] Traceback (most recent call last):
[ux]   File "/Users/danac001/hyq_work/qiskit_scaluq_c/_tools/tests/test_onboarding_ux.py", line 234, in test_h15_no_check_out_flag
[ux]     self.assertFalse((ROOT / "agent_notebook" / "portal_test_out").exists())
[ux] AssertionError: True is not false
[ux] 
[ux] ----------------------------------------------------------------------
[ux] Ran 33 tests in 11.477s
[ux] 
[ux] FAILED (failures=1)
[ux] FAILED rc=1
test_jail (test_onboarding_ux.G6Serve) ... ok
test_methods (test_onboarding_ux.G6Serve) ... ok
test_ok_with_headers (test_onboarding_ux.G6Serve) ... ok
test_bitwise_identical_builds (test_onboarding_ux.G7Reproducible) ... ok
test_a_links_and_schemes (test_onboarding_ux.G8Check) ... ok
test_b_notebook_execution_gates (test_onboarding_ux.G8Check) ... ok
test_baseline_fixture_passes (test_onboarding_ux.G8Check) ... ok
test_c_qising_lesson_never_imports_hyq (test_onboarding_ux.G8Check) ... ok
test_d_banned_word_forms (test_onboarding_ux.G8Check) ... ok
test_e_stub_lifecycle (test_onboarding_ux.G8Check) ... ok
test_real_repository_check_passes_without_require (test_onboarding_ux.G8Check) ... ok
test_append_only_phony_block (test_onboarding_ux.MakefileTargets) ... ok

======================================================================
FAIL: test_h15_no_check_out_flag (test_onboarding_ux.G1DoctorPins)
----------------------------------------------------------------------
Traceback (most recent call last):
  File "/Users/danac001/hyq_work/qiskit_scaluq_c/_tools/tests/test_onboarding_ux.py", line 234, in test_h15_no_check_out_flag
    self.assertFalse((ROOT / "agent_notebook" / "portal_test_out").exists())
AssertionError: True is not false

----------------------------------------------------------------------
Ran 33 tests in 11.477s

FAILED (failures=1)
```
