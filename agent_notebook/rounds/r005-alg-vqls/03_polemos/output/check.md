pass

RE-AUDIT #1 (5cc1627) — 37 checks / 0 failures (0 leaks) on test_polemos_vqls.c and 4,778 checks / 0 failures on test-vqls / test-vqls-asan identically across Air (UBSan), laptop-01 (GCC 11.4 ASan+UBSan+LSan), and laptop-02 (Clang ASan+UBSan). BUG1 (!isfinite(cj) column norm check) and BUG2 (equilibrated refinement update + sticky HYQ_E_NUMERIC on non-finite values) are verified fixed with zero ABI changes or regressions.

Evidence: audit.md (same folder). Probe: alg/tests/test_polemos_vqls.c.
Open (non-blocking): alice3 SSH gateway timed out; minor vq_error(NULL) & step NaN clip hardening notes.
