pass

r007 02_strike: hyq_rtqkls, kill gate 87/0 on the Air (UBSan+gmalloc), laptop-01 (gcc, ASan+UBSan), laptop-02 (clang, ASan+UBSan); root ctest 9/9; check_boundaries + links clean. True residual <= 0.03 on 4Q SPD + indefinite systems, exact (full/Toeplitz) and shots (full/Toeplitz, no SYNTHETIC_SHOTS), 5.8x-27x below the equal-K random control; cutoff-floor run matches the exact classical Krylov optimum. See strike-report.md (disclosures 1-7: shot-mode systems are better conditioned, narrow-band worst seed 2.94e-2, shot-mode report.error biased low).
