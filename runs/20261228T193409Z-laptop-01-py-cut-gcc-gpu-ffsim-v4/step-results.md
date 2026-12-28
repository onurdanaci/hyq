# Step results: laptop-01 r027b re-strike 2 fleet run

One line per step, read from the remote `/tmp/q027b_*.log` files (the summary keeps only the tail). gcc 11.4, RTX 3050 Ti sm_86, Python 3.10.12; cut-ffsim uses the ffsim 0.0.80 venv. The examples step includes the re-struck r027c `cut_forge_workflows.py` (G7 TRAJECTORIES: 6 / 6 quantities, max 1.69 sigma).

| Step | Result |
|---|---|
| build | build passed |
| bounds | All library #include boundaries and domain-word firewalls verified clean. |
| py_bindings | py_bindings checks: 149, failures: 0 |
| cal | test_cal.py: 67 checks, 0 failures |
| qaoa | test_qaoa.py: 59 checks, 0 failures |
| shadows | test_shadows.py: 157 checks, 0 failures (13.29 s) |
| primitives | test_primitives.py: 146 checks, 0 failures (0.43 s) |
| ansatz | test_ansatz.py: 109 checks, 0 failures (0.44 s) |
| excited | test_excited.py: 156 checks, 0 failures (10.71 s) |
| adaptive | test_adaptive.py: 90 checks, 0 failures (7.42 s) |
| optimizers | test_optimizers.py: 169 checks, 0 failures (52.72 s) |
| draw | test_draw.py: 184 checks, 0 failures |
| providers | test_providers: 629 checks, 0 failures, 2.66 s (python 3.10.12) |
| polemos_py | polemos py: 91 hold, 0 broken |
| dqe | test_dqe.py: 194 checks, 0 failures (151.60 s) |
| gpu | R021A G6 PY: PASS (83 checks, 0 failures) |
| gpu-present | gpu_available True passed |
| qising-py | test_qising (3.10.12, libqising.so): 99 passed, 0 failed, 0 skipped, 2.8 s |
| examples | all demo checks passed in 313.6 s |
| acceptance | acceptance: 124 passed, 0 failed in 38.3 s (87 arms) -> build/acceptance-odanaci-Creator-M16-A11UD.json |
| cut | test_cut.py: 357 checks, 0 failures (6.78 s) |
| cut-ffsim | test_cut.py: 368 checks, 0 failures (8.21 s) |
