fail: acceptance 98/1 (10Q fused fold scaling t5/t1 = 1.634 > 1.55, sequential 7-eval blocks under OpenMP jitter) and the GCC 11 build of examples/c_hydraulic_vqls.c stopped on -Werror=stringop-overflow (array parameters). The dispatcher stamped `pass` because the grep pipeline ran without `pipefail`; this file corrects that stamp.

Fixed in the r012 strike: fold timings interleaved over 15 hot evals; array parameters rewritten as pointer-to-row. Superseded by [20261224T010001Z-laptop-01-accept2-gcc-omp-asan](../20261224T010001Z-laptop-01-accept2-gcc-omp-asan/check.md).
