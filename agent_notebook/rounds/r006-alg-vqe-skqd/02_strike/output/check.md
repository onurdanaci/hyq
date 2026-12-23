pass

r006 02_strike re-strike 1 (answers 7a9ce45): S1-S5 + V1-V3b fixed, b_ref in the 12Q control (6237x). test_polemos_vqe_skqd.c 33/0 with -DPOLEMOS_TEST_NULL_ERROR (the S5 check is unreachable once S4 rejects dt=1e308 at construction, as the audit prescribed; S5 covered in test_vqe_skqd.c), test_vqe_skqd 73/0 on the Air (UBSan+gmalloc), laptop-01 (gcc ASan+UBSan), laptop-02 (clang ASan+UBSan); root ctest 8/8. See strike-report.md "Re-strike 1".
