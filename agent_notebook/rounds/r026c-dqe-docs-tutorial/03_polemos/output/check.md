pass: r026c Re-audit #1 of Helium re-strike c5e6ea4: 0 BLOCKER, 0 MEDIUM, 1 NIT (non-blocking).
- MEDIUM-01 fixed: all 7 Mode A budget rows match my measured 2Q-op counts exactly (auto N_q 37, tuned 106).
- MEDIUM-02 fixed: the pool and gap condition is stated in all 7 places, and probe P1 is in the honest-limits list.
- MEDIUM-03 fixed: E9 quotes 6.704e-4 (discrete sum) and 4.105e-4 (library), matching the tutorial output.
- MEDIUM-04 fixed: the scale-invariance claims are qualified in README, glossary, map card and wiki/14, and probe P2 is added.
- All 9 NITs fixed. Map card citations: 73/73 resolve.
- Tutorial 4.16 re-executed fresh: 0 errors, 0 stderr, 111/111 handles closed on Air CPU and 141/141 on laptop-01 GPU. Prose matches the outputs, and the speedups reproduce (1.91x / 5.76x).
- Hygiene passes. Remaining NIT: the CPU-fallback self-comparison row (SUPEROP_2N vs itself) in tutorial cell 9.
