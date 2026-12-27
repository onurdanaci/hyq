# Unfiltered step logs

The shared step() helper echoes only lines matching its keyword list, which hides some Python suite lines. This is the full per-suite result list, copied after the run.

```text
[test_py_bindings rc=0] py_bindings checks: 149, failures: 0
[test_adaptive rc=0] test_adaptive.py: 90 checks, 0 failures (8.33 s)
[test_excited rc=0] test_excited.py: 156 checks, 0 failures (10.52 s)
[test_primitives rc=0] test_primitives.py: 146 checks, 0 failures (0.44 s)
[test_ansatz rc=0] test_ansatz.py: 109 checks, 0 failures (0.45 s)
[test_qaoa rc=0] test_qaoa.py: 59 checks, 0 failures
[test_shadows rc=0] test_shadows.py: 157 checks, 0 failures (13.93 s)
[test_draw rc=0] test_draw.py: 184 checks, 0 failures
[test_cal rc=0] test_cal.py: 67 checks, 0 failures
[test_polemos_py rc=0] 
[test_providers rc=0] test_providers: 629 checks, 0 failures, 2.58 s (python 3.10.12)
[test_gpu rc=0] R021A G6 PY: PASS (83 checks, 0 failures)
[test_optimizers rc=0] test_optimizers.py: 169 checks, 0 failures (53.32 s)
```
