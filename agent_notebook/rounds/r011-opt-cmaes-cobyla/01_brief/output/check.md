pass

r011 01_brief vetted by Carbon (High): isolated opt/src/cmaes_cobyla.c (~4.6k-token input load, zero risk to r004 SPSA/GN), full (mu/mu_w, lambda)-CMA-ES with stable tie-break comparator & scale-safe Jacobi, Powell two-radius (Delta, rho) simplex trust-region COBYLA, extreme scale/NaN/state-machine checks, and >=100x vs random kill-gates.

Amendment (2026-12-23, approved by Neon): A1 amends COBYLA 4D Rosenbrock <= 1e-4 budget from 2,500 to 12,000 evals (>= 100x vs random at both 2,500 and 12,000; Powell SciPy 1.10.1 reference crosses 1e-4 at 18,360); A2 replaces the two legacy r004 NULL-stub assertions in opt/tests/test_opt.c:398-399 with non-NULL + destroy checks.
