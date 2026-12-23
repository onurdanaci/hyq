# examples — domain callers (chemistry, linear systems, ML datasets)

One job: hold thin example callers demonstrating molecules, hydraulic/engineering linear systems, and ML kernel datasets calling public `hyq` APIs. Domain vocabulary (`molecule`, `orbital`, `epanet`, etc.) is permitted here and in `acceptance/`, nowhere else.

## Inputs
- Reference (every run): `../include/hyq/core.h`
- Reference (every run): `../include/hyq/alg.h`

## Process
1. Keep examples small, self-contained, and strictly consumer-side (public headers only).

## Outputs
- Runnable C and Python example programs inside `examples/`

## Check
Examples compile cleanly against `build/libhyq_*` and `python3 _tools/check_boundaries.py` confirms zero domain leakage into core libraries.
