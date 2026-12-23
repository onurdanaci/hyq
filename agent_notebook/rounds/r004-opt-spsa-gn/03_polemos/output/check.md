fail: RE-AUDIT #1 (a3393a8) — 10 hold / 2 broken identically on Air, laptop-01 (GCC 11.4 ASan), and laptop-02 (Clang ASan). All 10 Wave-1 probes (P01-P10) hold and SPSA is 100% clean; 2 Wave-2 blockers introduced by 8eecb5e remain: isinf(lam) fast-path returns HYQ_OK with -inf and mutates step_out on overflow (P11), global ej + lam=nextafter(0,1) clamp inflates damping returning ne_rel=1.0 HYQ_OK on diag(1e170,1) lam=1 (P12); plus minor unscaled xn overflow advisory W2-3 (hyq_opt.c:341,346).

Evidence: audit.md (same folder). Reproduce: `sh opt/tests/run_polemos_opt.sh`.
Striker suites pass on Air (9.931e-12 worst NE) and laptop-01 GCC ASan (9.468e-12 worst NE).
Re-run gate: 12 hold / 0 broken on Air, laptop-01 (GCC ASan), and laptop-02 (Clang ASan).
