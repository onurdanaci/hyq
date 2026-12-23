pass

Re-strike 2 fixes Carbon's Wave-2 blockers: W2-1/P11 (dephasing `expm1` overflow), W2-2/P12 (int32 `ang_base` overflow) and W2-3/P13 (2Q calibrate x/0 and 0/0, now reachability-first with a Citardauq root).

- `make -C sim test` and `test-asan`: 8977 checks / 0 failures on the Air, laptop-01 (gcc ASan) and laptop-02 (clang ASan). That includes 18 new analytic regressions, which fail on the previous source.
- Carbon's driver gives 12 hold / 1 broken on all three hosts. The broken probe is P13(c), whose hardware puts Q1's eps1 = 1e-3 below its own 9.901e-3 relaxation floor under CP_STRICT, which Carbon's r003 1Q-floor probe requires to be rejected. With that one value made physical (`e1[1] = 0.02`) the probe holds, giving 13/0 on all three hosts (see strike-report "Probe defect, P13(c)").
- Open: alice3 unreachable.
