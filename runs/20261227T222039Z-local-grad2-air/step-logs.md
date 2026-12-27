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
lib build/libhyq.dylib cudart linked: 0
[test_py_bindings rc=0] py_bindings checks: 149, failures: 0
[test_adaptive rc=0] test_adaptive.py: 88 checks, 0 failures (8.90 s)
[test_excited rc=0] test_excited.py: 155 checks, 0 failures (7.24 s)
[test_primitives rc=0] test_primitives.py: 141 checks, 0 failures (0.23 s)
[test_ansatz rc=0] test_ansatz.py: 105 checks, 0 failures (0.10 s)
[test_qaoa rc=0] test_qaoa.py: 59 checks, 0 failures
[test_shadows rc=0] test_shadows.py: 151 checks, 0 failures (6.05 s)
[test_draw rc=0] test_draw.py: 186 checks, 0 failures
[test_cal rc=0] test_cal.py: 67 checks, 0 failures
[test_polemos_py rc=0] 
[test_providers rc=0] test_providers: 627 checks, 0 failures, 2.10 s (python 3.12.0)
[test_gpu rc=0] R021A G6 PY: PASS (12 checks, 0 failures)
[test_optimizers rc=0] test_optimizers.py: 131 checks, 0 failures (10.16 s)
```
