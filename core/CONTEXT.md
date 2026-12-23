# core — shared execution loop, wrappers, and 180-line reference simulator

One job: implement `hyq_run`, the four composable backend wrappers (`record`, `replay`, `zne`, `readout_fix`), and the unoptimized reference statevector referee (`hyq_ref_statevector_new`).

## Inputs
- Reference (every run): `../include/hyq/core.h`
- Reference (every run): `../_shared/abi-rules.md`
- Reference (every run): `../_shared/honesty-rules.md`

Do NOT load: `device.h`, `opt.h`, `compile/`, `sim/`, `alg/`, `py/`, or `_shared/blueprint.md`.

## Process
1. Build purely against C99 stdlib and `include/hyq/core.h`.
2. Enforce pre-request budget checks, request-id matching, `%a` hex-float lossless `record`/`replay`, Richardson/linear `zne` (refusing `HYQ_COUNTS` when `fold > 1`), exact asymmetric `readout_fix`, and keyed stateless SplitMix64 RNG.
3. Run `make test-asan` and `python3 _tools/check_boundaries.py`.

## Outputs
- `libhyq_core.a` and shared library `libhyq_core.{dylib,so}` -> `../build/`

## Check
`make test-asan` (C unit suite + Python `ctypes` bitwise parity test) and `python3 _tools/check_boundaries.py` both exit 0.
