fail: 0 BLOCKER, 4 MEDIUM, 9 NIT. Reproducible with r026c_probes.py.
- MEDIUM-01: wiki/14 2Q-op budget table (L276-287) priced at N_q 10/14; the library's auto N_q is 37 (106 when tuned). Measured 593 vs 161 (2Q TFIM) and 4,145 vs 1,569 (triangle); the tuned triangle needs 11,873.
- MEDIUM-02: "no reachability bottleneck" and "orthogonality breaking" are stated without their condition. A symmetry-preserving pool {X0,X1} on the 2Q TFIM from |+-> stays at F_gs 0.000000 (default pool reaches 0.9556).
- MEDIUM-03: E9 prose says kappa_+ ~ 2e-3 at N_q 22, but the tutorial prints 6.704e-04 (discrete sum) and the library gives 4.1e-4 (effective).
- MEDIUM-04: the 1e-300..1e300 scale-invariance claim is unqualified, but auto gap_est has an absolute 0.1 floor. Under defaults F_gs is 0.9556 / 0.0184 / 0.00014 at alpha 1 / 0.01 / 0.001.
Tutorial 4.16 itself passes: 0 errors, 0 stderr, 111/111 handles closed (Air CPU) and 141/141 (laptop-01 GPU), speedups reproduced within 3%. Glossary card (39/39 offsets) and map card (72/72 citations) are exact. Hygiene passes. See audit.md.
