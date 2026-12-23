fail: 7/10 adversarial sim probes broken (3 hold, 7 broken) on both MacBook Air and laptop-01 GCC 11.4 OpenMP ASan: Kraus T2=2*T1 cancellation DM=<Z>=-1.125 vs PTM=-1.0 (P01), overrot denom<=0 CP_CLIP_AER returns -7 (P02), twirl_samples=5 underbills quote/run 1 circ/6 2Q vs 5/30 (P03), shots=2^61+1 quote OK -> run std::vector exception (P04), unvalidated CSR ptr crashes UBSan (P05), HYQ_RX shift=NAN returns HYQ_OK (P06), diagonal variance cancels 1.75e-2 vs 2.44e-4 (P10).

Evidence: audit.md (same folder). Reproduce: `sh sim/tests/run_polemos_sim.sh`.
laptop-01 ASan+OMP record: runs/20261223T184504Z-laptop-01-polemos-probes-asan-gcc-omp-v2/summary.md.
Re-run gate: 10 hold / 0 broken on Air, laptop-01 (GCC OpenMP ASan), and laptop-02 (Clang ASan).
