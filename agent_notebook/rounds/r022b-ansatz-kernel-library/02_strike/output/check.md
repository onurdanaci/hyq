pass

r022b 02_strike Re-Strike #1 (claude-opus-hitman) at 509bccd fixes Carbon's FAIL 501490a: BLOCKER-01..04, MEDIUM-01/02, NB-01 and NB-03. NB-02 (optional FWHT speed-up) is not done.
- Each audit reproducer is now a regression check. Against 744c55e: 7 C and 30 Python checks fail. On 509bccd: C test_ansatz 1201/0, Python test_ansatz 105/0 on CPU and 109/0 with CUDA.
- Fleet, 9/9 pass on 509bccd:
  - Air: plain + UBSan.
  - laptop-02: plain, ASan/UBSan, Python on an ASan libhyq.
  - laptop-01: CUDA parity (worst |d| 3.2e-16), ASan/UBSan, Python on an ASan libhyq, CMake ctest 3/3.
- make test on Air: pass. check_boundaries.py: pass.
- Deviations D14-D16 and the fix table are in strike-report.md §8.

Previous: pass at f3c14d4 (strike), then 03_polemos FAIL 501490a.
