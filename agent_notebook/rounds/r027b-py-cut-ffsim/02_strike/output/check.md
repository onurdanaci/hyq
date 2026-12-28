pass

- r027b strike: `py/hyq/cut.py` (stdlib ctypes; all 22 cut.h exports, 7 struct sizes + 75 offsetof checked), `py/hyq/cut_ffsim.py` (lazy, zero hard deps), `__init__.py` re-exports, and `py/tests/test_cut.py`.
- test_cut.py: 292 checks / 0 failures without ffsim and 303 / 0 with it, on laptop-01 (gcc, CUDA, ffsim 0.0.80), laptop-02 (Apple clang, no ffsim) and Air (ffsim 0.0.87).
- Zero regressions: all 14 existing py suites, qising-py, examples and acceptance (124/0) pass on all three hosts; GPU present and its suite passes on laptop-01.
- `check_boundaries.py` and `polemos_py` (91 hold) clean; the stdlib `meta_path` firewall prints FIREWALL-OK.
- Disclosed in strike-report.md section 4:
  - what "bitwise" means;
  - the ffsim single-factorization PSD caveat;
  - the hop sign convention (C phi = -2 theta_ffsim);
  - Heisenberg refused for U != V;
  - the ReadoutFix reference;
  - the Qiskit C path not exercised;
  - the shared-state lane limit.
