fail: RE-AUDIT #1 (7152dd0) — 10 hold / 3 broken identically on Air, laptop-01 (GCC 11.4 OpenMP ASan), and laptop-02 (Clang ASan). All 10 Wave-1 probes (P01-P10) hold and deferred NATIVE_SV body-sharing is confirmed non-blocking; 3 Wave-2 blockers remain: relax_params expm1 overflow regression -> DM=nan at tau=370us / 1.8e-2 trace loss at 400us (P11), ang_base=INT32_MAX signed 32-bit overflow crash in get_plan (P12), 2Q calibrate div-by-zero & 0/0=NaN when s0==0 or s1==0 (P13).

Evidence: audit.md (same folder). Reproduce: `sh sim/tests/run_polemos_sim.sh`.
Striker suites pass on Air (8,959 checks) and laptop-01 GCC OpenMP ASan (8,959 checks).
Re-run gate: 13 hold / 0 broken on Air, laptop-01 (GCC OpenMP ASan), and laptop-02 (Clang ASan).
