pass

RE-AUDIT #2 (78e0dfc) — 13 hold / 0 broken identically on Air (UBSan + Guard Malloc), laptop-01 (GCC 11.4 OpenMP ASan+UBSan), and laptop-02 (Clang ASan+UBSan). All striker suites pass (8,977 checks, 0 failures; worst |PTM-DM| <= 1.243e-14). W2-1 (dephasing expm1 overflow), W2-2 (int32 ang_base overflow), and W2-3 (2Q calibrate reachability-first + Citardauq root) are verified fixed with zero ABI changes or regressions. Probe P13(c) updated to physical e1[1]=0.02 (above Q1's 9.901e-3 1Q relaxation floor).

Evidence: audit.md (same folder). Reproduce: `sh sim/tests/run_polemos_sim.sh`.
Open (non-blocking): alice3 SSH gateway timed out; deferred NATIVE_SV adjacent body-sharing permitted by core.h:118.
