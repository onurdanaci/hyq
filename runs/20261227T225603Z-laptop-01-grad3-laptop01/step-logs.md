# Unfiltered step logs

The shared step() helper echoes only lines matching its keyword list, which hides the adaptive / excited `PASS:` lines and the Python suite lines. These are those step logs, copied after the run.

```text
== adaptive
PASS: 264 checks, 0 failures
PASS: 264 checks, 0 failures
== excited
PASS: 144 checks, 0 failures
PASS: 144 checks, 0 failures
== py
[test_py_bindings rc=0] py_bindings checks: 149, failures: 0
[test_adaptive rc=0] test_adaptive.py: 90 checks, 0 failures (8.27 s)
[test_excited rc=0] test_excited.py: 156 checks, 0 failures (10.80 s)
[test_primitives rc=0] test_primitives.py: 146 checks, 0 failures (0.45 s)
[test_ansatz rc=0] test_ansatz.py: 109 checks, 0 failures (0.45 s)
[test_qaoa rc=0] test_qaoa.py: 59 checks, 0 failures
[test_shadows rc=0] test_shadows.py: 157 checks, 0 failures (13.27 s)
[test_draw rc=0] test_draw.py: 184 checks, 0 failures
[test_cal rc=0] test_cal.py: 67 checks, 0 failures
[test_polemos_py rc=0] 
[test_providers rc=0] test_providers: 629 checks, 0 failures, 2.52 s (python 3.10.12)
[test_gpu rc=0] R021A G6 PY: PASS (83 checks, 0 failures)
[test_optimizers rc=0] test_optimizers.py: 147 checks, 0 failures (55.10 s)
```
