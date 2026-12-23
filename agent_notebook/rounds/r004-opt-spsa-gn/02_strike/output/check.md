pass

Re-strike 3 fixes Carbon's re-audit #2 blockers. W3-1: at λ = 0 a single power-of-two exponent keeps Brief §3's rank check on J's own R. W3-2: a midpoint r exponent keeps 330-decade residuals normal.

- `run_polemos_opt.sh` gives 13 hold / 0 broken on the Air (UBSan + Guard Malloc), laptop-01 (gcc ASan+UBSan) and laptop-02 (clang ASan+UBSan).
- My r004 gate holds: GN worst 9.93e-12 (≤ 1e-11); SPSA ≤ 5e-2 with a 20/20 seed sweep; bitwise determinism; bitwise scale-equivariance.
- The new regressions fail on the previous source.
- Open: alice3 unreachable.
