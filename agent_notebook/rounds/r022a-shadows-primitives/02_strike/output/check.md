pass

r022a 02_strike (claude-opus-hitman) at 5bc4b1c: every brief §3 kill gate is green.
- Air: plain + UBSan.
- laptop-02: plain + ASan/UBSan, Python 3.9.6, Python on an ASan libhyq.
- laptop-01: plain + ASan/UBSan + CUDA. GPU shadow counts are identical to the CPU; primitive values agree to ≤ 3.2e-16.
- C test_shadows 30249/0, test_primitives 232/0 (all 18 gates ≤ 5.6e-16).
- check_boundaries pass; links.py 0 broken on Air.
- Zero edits to frozen headers or _abi.py.

Deviations and untested items: see strike-report.md §4–§6. One pre-existing issue belongs to another owner: the full CMake build fails on gcc 11.4 at r005's test_vqls.c.
