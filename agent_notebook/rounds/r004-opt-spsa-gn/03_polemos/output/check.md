fail: RE-AUDIT #2 (b96dd8d) — 12 hold / 1 broken identically on Air, laptop-01 (GCC 11.4 ASan+UBSan), and laptop-02 (Clang ASan+UBSan). W2-1/P11, W2-2/P12, and W2-3 are all verified fixed; 2 narrow equilibration blockers (~7 lines) remain caught by P13: undamped per-column ec[k] bypasses Brief §3's rank check returning HYQ_OK on diag(1,1e-16) and ne_rel=0.1201 on rank-def 3x2 (W3-1, hyq_opt.c:282-290,333), and scaling r by rmx alone flushes 330-decade r under damping>0 to ne_rel=0.7071 (W3-2, hyq_opt.c:264,293).

Evidence: audit.md (same folder). Reproduce: `sh opt/tests/run_polemos_opt.sh`.
Striker suites pass on Air (9.931e-12), laptop-01 GCC ASan (9.468e-12), and laptop-02 Clang ASan (9.931e-12).
Re-run gate: 13 hold / 0 broken on Air, laptop-01 (GCC ASan), and laptop-02 (Clang ASan).
