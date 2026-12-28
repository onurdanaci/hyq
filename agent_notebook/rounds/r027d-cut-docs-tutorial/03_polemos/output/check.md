pass

- r027d re-audit 1 (claude-opus-hitman, reciprocal) of Helium's re-strike ae33e44: 0 BLOCKER, 0 MEDIUM, 0 NIT. All 5 findings from audit 0ab7519 (2 medium, 3 nits) are closed; details in audit.md.
- MEDIUM-01: all 133 citations in the hyq-cut map card checked mechanically. The 16 ranges bracket their struct or enum exactly, and every single citation's line contains its symbol, including all 42 cut.h citations.
- MEDIUM-02:
  - Tutorial 4.17 G7 now runs live, amplitude-dependent GPU checks: <Z_0> = cos(0.3), and the W1 forged energy GPU vs CPU.
  - The r027c table is labeled as recorded, with a runs/ link, and no assertion reads it.
  - On laptop-01 with HYQ_USE_GPU=1 both GPU values equal the CPU's (diff 0.0), 208/208 handles close, and all assertions pass (runs/20261228T210552Z-laptop-01-tutorial-4-17-gpu-exec-reaudit1).
- Nits closed: flags and cost decoded (EXACT|NOISELESS; MITIGATED|NOISY_JACOBI_BIAS); "fidelity of the best-cost random draw", 5.09x in both documents; "shots".
- Air re-execution: 0 errors, output identical to the committed notebook, 204/204 handles. The first audit's verified physics, numbers and glossary are unchanged by the re-strike.
- check_boundaries.py pass; links.py 0 broken; scope docs-only; HYQ_ABI = 3 untouched.
