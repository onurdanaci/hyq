# Step results: laptop-02 r027b re-strike 2 fleet run

One line per step, read from the remote `/tmp/q027b_*.log` files (the summary keeps only the tail). Apple clang, Python 3.9.6, no ffsim.

| Step | Result |
|---|---|
| build | build passed |
| bounds | All library #include boundaries and domain-word firewalls verified clean. |
| py_bindings | py_bindings checks: 149, failures: 0 |
| cal | test_cal.py: 67 checks, 0 failures |
| qaoa | test_qaoa.py: 59 checks, 0 failures |
| shadows | test_shadows.py: 151 checks, 0 failures (3.25 s) |
| primitives | test_primitives.py: 141 checks, 0 failures (0.12 s) |
| ansatz | test_ansatz.py: 105 checks, 0 failures (0.06 s) |
| excited | test_excited.py: 155 checks, 0 failures (5.63 s) |
| adaptive | test_adaptive.py: 88 checks, 0 failures (6.62 s) |
| optimizers | test_optimizers.py: 153 checks, 0 failures (4.34 s) |
| draw | test_draw.py: 184 checks, 0 failures |
| providers | test_providers: 629 checks, 0 failures, 2.37 s (python 3.9.6) |
| polemos_py | polemos py: 91 hold, 0 broken |
| dqe | test_dqe.py: 190 checks, 0 failures (53.97 s) |
| gpu | R021A G6 PY: PASS (12 checks, 0 failures) |
| qising-py | test_qising (3.9.6, libqising.dylib): 78 passed, 0 failed, 2 skipped, 2.4 s |
| examples | all demo checks passed in 11.7 s |
| acceptance | acceptance: 124 passed, 0 failed in 37.7 s (87 arms) -> build/acceptance-M26FDJ73JND24.json |
| cut | test_cut.py: 357 checks, 0 failures (2.64 s) |
