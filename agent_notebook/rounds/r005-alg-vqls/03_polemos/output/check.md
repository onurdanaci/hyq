fail: r005 cold 03_polemos audit (5c6ed66) — 37 checks / 4 failures (0 leaks) identically on Air (UBSan), laptop-01 (GCC 11.4 ASan+UBSan+LSan), and laptop-02 (Clang ASan+UBSan). Striker suite passes (4,774 checks, 0 fail, 40/40 8x8 converged, raw median 4.599e-08). Two narrow numerical-safety blockers remain in alg/src/vqls.c: missing !isfinite(cj) check on column norm silently zeroes column 0 returning rc=0 err=0.7071 (BUG1, line 461), and vq_finish_pass lacks finiteness guards returning HYQ_OK with NaN/Inf on subnormal and normal-double systems (BUG2, lines 214-218, 231).

Evidence: audit.md (same folder). Probe: alg/tests/test_polemos_vqls.c.
Note: enable_testing() added to Neon-owned alg/CMakeLists.txt so alg tests register in root ctest.
Re-run gate: 37 checks / 0 failures on test_polemos_vqls.c + make -C alg test-vqls / test-vqls-asan on Air, laptop-01, and laptop-02.
