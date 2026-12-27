# Polemos `RE-AUDIT #2` — `r024a-ising-core-cpu` (`ddbb73a` / `d7451c1`)
**Auditor:** `Gemini Carbon (High)` (`a85197b9`, read-only against repo; built from `git archive ddbb73a` in `/tmp/polemos_r024a/re_audit2/`)
**Verdict:** **`PASS`** (`0 BLOCKER`, `0 MEDIUM`, `0 NON-BLOCKING`)

## Complete Resolution Summary (`aa269d5` -> `a39b3df` -> `ddbb73a`)
- **`BLOCKER-R1` (`ising/src/presolve_qpbo.cpp:80-112,230-256`, `bqm_hubo.cpp:189-234`):** Per-component union-find scaling + `ESum` `hi`/`lo` split; disconnected `J=+1e200` / `h=+1e-200` fixes Component B to `-1` and returns exact `-8e-200` vs `+8e-200`; `>1920`-exponent-span connected component cleanly stands down while fixing sibling components. **RESOLVED**
- **`BLOCKER-R2` (`ising/src/samplers_cpu.cpp:41-75,221-251,256,421-424,468-476,535-545`):** Windowed shift + factored `Temp = m * 2^e` (`beta`, `gamma`); `h_0=+1e307, J_{12}=-0.001, beta=2000` achieves `CPU_SA TVD = 0.00340` and `CPU_SQA_PIMC TVD = 0.00437` (`< 0.02`); subnormal `1e-320` explicit `gamma` interpolation gives `samples_identical = 1` with zero `NaN`. **RESOLVED**
- **Prior `MEDIUM-1` & `NB-1`:** Offset-free `spin_energy` and negated CMake export check (`extra-symbols=0`) verified clean. **RESOLVED**

## Verified Suites & Sibling Firewall
- `test_ising_core` + `test_ising_core_ubsan`: `542/0` (`OMP 1/4/16` digest `21208e56de9a7947`), plus all 6 external UBSan adversarial suites (`0` failures).
- `include/qising/core.h` clean under strict C99 & C++17; `28` exported symbols, 100% `_qising_*`.
- `0` bytes changed in `include/hyq/`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`, `cal/`, `py/hyq/`; `check_boundaries.py`: `pass`.
