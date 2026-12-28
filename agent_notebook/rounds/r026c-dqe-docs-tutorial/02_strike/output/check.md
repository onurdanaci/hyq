pass: r026c re-strike 1 answers Opus 2668ed0 (0 BLOCKER, 4 MEDIUM, 9 NIT). All 13 findings are resolved and re-verified live.
- MEDIUM-01: wiki/14 Mode A 2Q table updated to measured auto N_q=37 (593/4,145/6,587/11,915) and tuned triangle N_q=106 (11,873).
- MEDIUM-02: reachability/zero-overlap/frustration-floor claims conditioned on symmetry-breaking pool & gap_est (wiki/14, wiki/06, Tutorial 4.16); Probe P1 added.
- MEDIUM-03: E9 alias reconciled to 6.704e-04 discrete / 4.105e-04 library effective + <= 1.6e-7 bound at N_q=100 (wiki/14, Tutorial 4.16).
- MEDIUM-04: scale-invariance qualified across README, glossary, map, wiki/14; Probe P2 added.
- NIT-01..NIT-09 all fixed (128.5 KiB, conj(A_0l), step-logs.md diffs, 72/72 inline map citations, erf_auto_params mirroring dq_lind_setup, |F_init|<=1e-15, shared-GPU caveat, per-engine CPU fallback times, tested vs untested backends).
- Tutorial 4.16 re-executed live: Air CPU 38.03 s (111/111 closed, 0 err, 0 stderr) + laptop-01 GPU 94.75 s (141/141 closed, 0 err, 0 stderr, 5.70x SO).
- Hygiene: check_boundaries.py pass, links.py 0 broken, 0 new banned words, HYQ_ABI = 3 untouched.
