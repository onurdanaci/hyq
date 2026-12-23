pass

r008 02_strike re-strike 1 (answers 03_polemos fail b64e21a): #1 hh_heig pre-normalized by max|entry| (r <= 1e-30 skip, eigenvalues rescaled), #2 C/lambda_k via frexp/ldexp, #3 MT==0 guard, #4 coverage n_sys=3,4 / m=1 / fixed-t0 off-grid sweep added; tag clamp + report message. test_hhl 202/0 and Carbon probe test_polemos_hhl 171 hold / 0 broken on Air (UBSan+gmalloc), laptop-01 (gcc ASan+UBSan), laptop-02 (clang ASan+UBSan), zero sanitizer findings. See strike-report.md "Re-strike 1".
