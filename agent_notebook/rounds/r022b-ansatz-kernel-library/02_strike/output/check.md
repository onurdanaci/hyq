pass

r022b 02_strike (claude-opus-hitman) at f3c14d4: every brief §4 kill gate is green.
- Air: plain + UBSan.
- laptop-02 (Py 3.9.6): plain + ASan/UBSan + Python on an ASan libhyq.
- laptop-01: plain + CUDA GPU parity, ASan/UBSan, Python on an ASan libhyq, CMake ctest.
- C test_ansatz: 1171/0. Python test_ansatz: 52/0 on CPU, 56/0 with CUDA.
- Regressions: qkernel 213/0, vqls 4778/0, shadows, primitives and qaoa all green.
- check_boundaries.py: pass. links.py: 0 broken.
- Deviations D1-D13 and the NOT-tested list are in strike-report.md.
