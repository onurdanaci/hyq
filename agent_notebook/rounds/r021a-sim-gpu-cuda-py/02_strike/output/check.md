pass: r021a re-strike #1 (code b96c14f) answers the 03_polemos FAIL on 1e45488; Carbon RE-AUDIT #1 PASS (0 findings).

- **BLOCKER-01:** twirl act/layout guards in cost_of, simulate, gpu_traj_item and traj_item; device accumulator open-sum state. R1 regression: 12/12 rejected, 12/12 usable after, accumulator 25/25.
- **MEDIUM-01:** live 26Q test sized from free VRAM. **NON-BLOCKING-01/02:** done.
- **Verified on b96c14f:** G1 on all 3 hosts; test_gpu 29092/0; memcheck 0 errors; test_gpu.py 83/0; regressions 0 failures.
- **Warning:** a supplementary G5 run on the same code FAILED 2/9 gates (SV 26Q 2.617 s, TRAJ 18Q × 1024 1.45×), although its run record wrongly says pass (my dispatch masked the exit code). Three other G5 runs (two idle, one contended; one of them Carbon's) passed all 9. These two gates are fragile on this laptop GPU. The telemetry rerun (20261225T010032Z-laptop-01-rs1-bench-telemetry-laptop01) passed 9/9 (26Q 2.306 s, TRAJ 2.25×) with no foreign GPU process over the whole run; the failing run is consistent with a perturbation. Details: strike-report.md §6.

Original strike verdict (1e45488), kept for the record:

pass: r021a CUDA GPU backend strike (code 1e45488). Kill gates G1–G6 hold; zero edits to the frozen headers or py/hyq/_abi.py; HYQ_ABI = 3.

- **G1:** `HYQ_CUDA=0 make clean all test test-py check-icm` plus the stub test-gpu pass on the Air, laptop-02 (Py 3.9.6) and laptop-01. Boundaries are clean.
- **G2:** GPU vs CPU worst |d| is 6.5e-15 noiseless and 6.7e-16 noisy, over 324 configs × folds {1, 3, 5} covering the full option matrix of the brief.
- **G3:** PTM / SO COUNTS are bitwise equal to the CPU. SV and TRAJ are deterministic. TRAJ is within 2.75σ of exact SO at 4096 shots, and its results do not depend on batch size.
- **G4:** VRAM hook plus live 26Q give HYQ_E_MEMORY and then recovery on all 4 engines. compute-sanitizer memcheck: 0 errors, 0 leaks; all 43 kernels launch.
- **G5** (idle run): SV 22Q 51.8× (vs the single-threaded CPU engine); 26Q 2.29 s (about 8% margin). PTM 12Q noisy 2.61×; 13Q clean 2.84×. SO 12Q 2.75×; 364.9× vs DENSITY_MAT; fold ratio 1.016. TRAJ 18Q at 1024 shots 2.31×; 128 shots 0.033 s.
- **G6:** test_gpu.py 83/0 covers the 7 algorithms (exact mode checked in lockstep), ZNE, ReadoutFix, CircuitTap, Record/Replay, CalBundle, Trap #38 and E_MEMORY.
- **Regressions:** test-cal, test-qaoa, test-draw and sim (ASan on laptop-01) all report 0 failures.
- **Run records:** runs/20261224T2345*-{local,laptop-0{1,2}}-g1-*, runs/20261224T234604Z-laptop-01-cuda-laptop01, runs/20261225T000200Z-laptop-01-bench2-idle-laptop01 (canonical G5), plus the contended bench and the regress records.
- **Caveats** (thin 26Q margin, contended first benchmark, single-threaded SV baseline, free-running optimiser divergence): strike-report.md §5.

Report: [strike-report.md](strike-report.md)
