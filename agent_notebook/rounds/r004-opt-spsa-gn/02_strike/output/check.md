pass

Re-strike 2 fixes Carbon's Wave-2 blockers (W2-1/P11, W2-2/P12, W2-3) with per-column equilibration of the augmented columns, an underflow-safe FMA-split damping term, a semi-normal candidate for the huge-relative-damping regime, and scaled norms.

- `run_polemos_opt.sh` gives 12 hold / 0 broken on the Air (UBSan + Guard Malloc), laptop-01 (gcc ASan+UBSan) and laptop-02 (clang ASan+UBSan).
- My r004 gate holds: GN worst 9.93e-12 (≤ 1e-11, still 0.5 ulp from exact); SPSA 2.26e-2 (≤ 5e-2) with a 20/20 seed sweep; bitwise determinism; bitwise scale-equivariance.
- New regression tests fail on the previous source.
- Open: alice3 unreachable.
