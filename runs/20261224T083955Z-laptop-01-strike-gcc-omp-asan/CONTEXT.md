---
title: "20261224T083955Z-laptop-01-strike-gcc-omp-asan"
description: "laptop-01 (r013-sim-superop-2n): strike-gcc-omp-asan [159.659s]"
status: fail
target: "laptop-01"
round: "r013-sim-superop-2n"
commit: "75ef584"
---

# 20261224T083955Z-laptop-01-strike-gcc-omp-asan — hardware execution record

- **Summary:** [summary.md](summary.md)
- **Check Verdict:** [check.md](check.md)
- **Metrics JSON:** `metrics.json`

> **Superseded (perf gate only):** every correctness / ASan+UBSan+LSan / polemos line in this run passed (the `&&` chain stopped at the bench, so `make test-py` and the py smoke did NOT run here; see [20261224T085602Z-laptop-01-strike-gcc-testpy](../20261224T085602Z-laptop-01-strike-gcc-testpy/CONTEXT.md): 149/0 + py smoke pass); the exit code 2 is `R013 PERF GATES: FAIL (1)` from the first bench revision, whose unfused 12Q contrast (`>= 2.5`) was measured at 16 OpenMP threads (2.421). The bench now gates that contrast at `nthreads = 1` (fused `<= 1.60` at both); re-run: [20261224T084341Z-laptop-01-strike-gcc-omp-bench](../20261224T084341Z-laptop-01-strike-gcc-omp-bench/CONTEXT.md). Verdict kept as `fail` for the record.
