fail: Carbon-High (732c349b) 03_polemos audit of r022a (1668cc2/05c2042) found 2 BLOCKERs (BLOCKER-01 Trap #47 shared_bases=False->SHARED & bool/float/non-bool bypasses; BLOCKER-02 U-statistic var_mean==0.0 false CI at nb=2 / 1x1 + finite-block DOF correction), 1 MEDIUM (unused non-finite theta, param<0 scale NaN scrub, struct_size checks), and 1 NON-BLOCKING (OwnedCircuit(Handle), -0.0 renyi2). Physics/18-gate lowering/ABI/banned-word firewalls verified clean.

See [audit.md](audit.md) for exact citations and minimal fix prescriptions for Re-Strike #1.
