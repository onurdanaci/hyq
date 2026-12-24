# cal — standalone calibration parser & pre-fused noisy-gate superoperator cache

One job: parse IBM-Q cloud JSON/CSV and canonical `hardware.json` snapshots into validated `hyq_hardware` tables, and synthesize/persist pre-fused noisy native-gate superoperators (`4x4`/`16x16` real PTM and column-major complex `vec(rho)`).

## Inputs
- Reference (every run): `../include/hyq/core.h`
- Reference (every run): `../include/hyq/device.h`
- Reference (every run): `../include/hyq/sim.h`
- Reference (every run): `../_shared/noise-math.md`
- Reference (every run): `../_shared/abi-rules.md`

Do NOT load: `opt/`, `compile/`, `alg/`, `py/`, or `_shared/roadmap-v2.md`.

## Process
1. Parse canonical `hardware.json`, IBM `backend_properties` JSON, Qiskit v2 `Target` / Runtime REST JSON, and IBM Quantum Dashboard `.csv` exports with pure C99 (zero external dependencies) and full Trap #6/#24/#25 CP policy checks.
2. Pre-synthesize standalone noise channels and folded noisy native-gate superoperators per physical qubit `j` and directed coupler `(j, k)` in both Pauli-Liouville PTM and computational-basis column-major `vec(rho)` representations.
3. Persist and verify two-file on-disk caches (`manifest.json` + FNV-1a-64 checksummed little-endian `gates.hyqcal`) for instant load-and-run simulation.

```mermaid
flowchart LR
    F["4 input formats (hardware.json, backend_properties, Target REST, .csv)"] --> P["hyq_cal_parse_file"]
    P --> B["hyq_cal_bundle"]
    B --> C["{manifest.json, gates.hyqcal}"]
    B --> S["DIRECT_PTM"]
```

```python
from hyq import CalBundle, Compiler, NoisySim, _abi
with CalBundle.from_file("hardware_configs/ibmq-ourense-2019-09-29", cp_policy=_abi.HYQ_CP_CLIP_AER) as b:
    sim = NoisySim(b.hardware, Compiler(b.hardware), noise_order=_abi.HYQ_NOISE_DIRECT_PTM)
    b.save_cache("/tmp/ourense_cache")
```

## Docs & Glossary
- [Glossary — Calibration Cache](../glossary/cal.md)
- [Wiki 03 — Noise Physics & Complete Positivity](../wiki/03-noise-physics-and-cp.md)

## Outputs
- `libhyq_cal` -> `../build/` (and linked into unified `libhyq`)

## Check
4-format parsing, CP policy parity, `<= 1e-14` superoperator & `DIRECT_PTM` simulation parity, bit-exact cache round-trip, 133Q `< 50 ms` load, ASan/UBSan clean.
