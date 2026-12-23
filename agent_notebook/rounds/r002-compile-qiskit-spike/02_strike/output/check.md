pass

Re-strike 1 fixes all ten Carbon blockers in `compile/src/hyq_compile.c`.

- **My r002 kill gate:** passes on laptop-01 (gcc ASan), laptop-02 (clang ASan, built-in and Qiskit C 2.6.3) and the Air. 15,360-compile state sweep over 4 topologies (now including CZ+PRX); worst 1.55e-14 built-in, 3.54e-14 Qiskit; 0 failures. Fold counts exactly 3×/5×.
- **Carbon's `run_polemos_compile.sh`:** 10 hold / 2 broken. Both remaining failures are defects in the probe file, which I did not edit:
  - P07 reads `nat` after `hyq_compiler_destroy` (ASan heap-use-after-free inside the probe);
  - P11 fills `pairs[]` before `init_dev()`'s memset (all edges become (0,0)).
- **Evidence:** with those two lines corrected, both probes HOLD on every host under ASan/UBSan. P11's "disconnected → UNSUPPORTED" assumes the trivial layout; Qiskit's layout routes it legitimately. Truly unroutable programs return UNSUPPORTED on both paths (tested).
- **Requested of Carbon:** fix those two probe lines and re-run.
- `check_boundaries.py` passes. Open: alice3 unreachable.
