# Run Summary — `20261228T235758Z-laptop-02-ux-doctor-portal-appleclang`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r028a-ux-portal-doctor` · **Commit:** `6420f40`
- **Exit Code:** `1` · **Walltime:** `14.863s`
- **Command:** `set -o pipefail; LOGDIR=/tmp sh /tmp/r028a_run.sh ~/hyq_work/qiskit_scaluq_c 0`

## Output Tail (<= 45 lines)

```text
[ux]   File "/Users/danac001/hyq_work/qiskit_scaluq_c/_tools/tests/test_onboarding_ux.py", line 172, in test_c_unbuilt_qising_is_warn_and_strict_exits_exactly_1
[ux]     self.assertEqual([k for k, v in c.items() if v["status"] == "warn"], ["C08_libqising_abi"])
[ux] AssertionError: Lists differ: ['C02_python_stdlib', 'C08_libqising_abi'] != ['C08_libqising_abi']
[ux] 
[ux] First differing element 0:
[ux] 'C02_python_stdlib'
[ux] 'C08_libqising_abi'
[ux] 
[ux] First list contains 1 additional elements.
[ux] First extra element 1:
[ux] 'C08_libqising_abi'
[ux] 
[ux] - ['C02_python_stdlib', 'C08_libqising_abi']
[ux] + ['C08_libqising_abi']
[ux] 
[ux] ----------------------------------------------------------------------
[ux] Ran 33 tests in 11.410s
[ux] 
[ux] FAILED (failures=1)
[ux] FAILED rc=1
test_append_only_phony_block (test_onboarding_ux.MakefileTargets) ... ok

======================================================================
FAIL: test_c_unbuilt_qising_is_warn_and_strict_exits_exactly_1 (test_onboarding_ux.G1DoctorLive)
----------------------------------------------------------------------
Traceback (most recent call last):
  File "/Users/danac001/hyq_work/qiskit_scaluq_c/_tools/tests/test_onboarding_ux.py", line 172, in test_c_unbuilt_qising_is_warn_and_strict_exits_exactly_1
    self.assertEqual([k for k, v in c.items() if v["status"] == "warn"], ["C08_libqising_abi"])
AssertionError: Lists differ: ['C02_python_stdlib', 'C08_libqising_abi'] != ['C08_libqising_abi']

First differing element 0:
'C02_python_stdlib'
'C08_libqising_abi'

First list contains 1 additional elements.
First extra element 1:
'C08_libqising_abi'

- ['C02_python_stdlib', 'C08_libqising_abi']
+ ['C08_libqising_abi']

----------------------------------------------------------------------
Ran 33 tests in 11.410s

FAILED (failures=1)
```
