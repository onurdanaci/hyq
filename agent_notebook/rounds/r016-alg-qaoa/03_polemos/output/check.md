fail: r016 03_polemos FAIL on 6abb182 — 1 BLOCKER (BLOCKER-01 unchecked 2*coeff and 2*c*gamma / 2*beta overflow causing silent NaN-CDF |11...1> shot collapse with HYQ_OK in alg/src/qaoa.c:171,181,355,375,415) + 1 MEDIUM (MEDIUM-01 (uintptr_t)s mixed into circ.id breaks ASLR/multi-handle Pauli-twirl replay at alg/src/qaoa.c:424). Fleet baseline test_qaoa 583/0 + test_qaoa.py 43/0 + M_8 0.9473/0.9859 + Exact Cover z*=75 clean.

Report: [audit.md](audit.md)
