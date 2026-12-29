# r028c Strike Report — Cozy Beginner-to-Practitioner Manuals `00`–`04` (`Wave 2A`)

- **Wave / Round:** `Wave 2A`, `r028c-manuals-foundations-00-04` (`status: ready for claude-opus-hitman reciprocal 03_polemos audit`)
- **Agents:** `5` strictly disjoint parallel `helium_writer`s (`W0`–`W4`), orchestrated & verified by Neon
- **Scope / ABI:** Strictly `manual/00_install_and_doctor/` .. `manual/04_error_mitigation_and_inspection/` (ownership transferred from `r028b` `04_aufhebung` `45402c0` per `Q6`). Frozen `HYQ_ABI = 3` and `QISING_ABI = 1` strictly untouched.

## 1. Per-Folder Execution Receipts (Air CPU, `HYQ_USE_GPU=0`, `0` Errors, `0` Stderr)

| Folder | Writer | `lesson.md` | `lesson.ipynb` | Runtime | Handles Closed (`ExitStack`) | PNGs Inspected | Key Highlights |
|---|---|---:|---:|---:|---:|---:|---|
| `00_install_and_doctor` | `W0` | `182` L | `9` cells | `3.03 s` | `1/1` (`sim.closed`) | `1` (2 passes) | Live `hyq_doctor.py --json --skip-gpu` (`10 pass / 1 warn / 0 fail / 1 skip`), `LIB_ABI == 3` (`H8`), `2Q` Bell handshake, closed-handle `ValueError` |
| `01_qubits_gates_and_first_circuit` | `W1` | `240` L | `16` cells | `1.48 s` | `4/4` | `1` (2 passes) | `H->H`, `25`-angle `RY` sweep (`2.22e-16`, `Trap #8`), `Bell` `draw("text"|"svg")`, `Trap #48` overflow, `shots=0` vs `1024` flag receipts |
| `02_compiling_and_hardware_configs` | `W2` | `193` L | `12` cells | `1.83 s` | `9/9` | `2` | `3Q` on `5Q` `ibmq_ourense` & `14Q` `synthetic-heron-14q` (`compile_snapshot` + `QASM3`), `CalBundle` `HYQ_CP_CLIP_AER` (`Trap #6`), `6Q`-on-`5Q` & unbound `to_qasm3` |
| `03_noiseless_vs_noisy_simulators` | `W3` | `193` L | `18` cells | `0.88 s` | `19/19` | `2` (2 passes) | All `5` engines (`|SUPEROP_2N - DENSITY_MAT| <= 1.11e-16` Heron / `0.0` Ourense), `HYQ_USE_GPU` helper (`H11`), `GpuNoiselessSim` `HYQ_E_UNSUPPORTED` |
| `04_error_mitigation_and_inspection` | `W4` | `231` L | `16` cells | `0.85 s` | `23/23` | `2` (2 passes) | `5`-arm Ourense mitigation, `ZNE(1,3)` `2.263x` vs $\sqrt{5}$ theory (`Trap #41`/`#42`/`#15`), `CircuitTap` fold `1`/`3`, `Record`/`Replay`/`promote_log` |

## 2. Verification Summary
- All `5/5` folders upgraded from `status: stub` to `status: verified` in both `CONTEXT.md` and `lesson.md` (`0` stubs remaining in `00`–`04`).
- All `5/5` notebooks assert `"qising" not in sys.modules`, execute in `0.85–3.03 s` (`< 10 s`), have `0` errors / `0` stderr, and embed visually inspected `dpi=140` `matplotlib` PNGs.
- All `5/5` folders passed banned-domain-word regex (`0` hits incl. plural/adjectival forms, excluding base64 PNGs), condescending-word scan (`0` hits), prose rhythm check (`<= 28`-word sentences, `<= 4`-sentence paragraphs), `check_boundaries.py` (`pass`), and `links.py` (`0` broken).
- `manual/_index.md` and `manual/TOC.md` will be updated in parallel `r028d` closeout once `05`–`08` land, followed by `hyq_portal.py check --strict --require-manuals` and `make docs-build`.

## 3. Re-Strike 1 (Answering `claude-opus-hitman` Reciprocal Audit `fa91313`: `B1`)
- **`B1` (`manual/03_noiseless_vs_noisy_simulators/{lesson.md,lesson.ipynb}`):** Guarded `make_noisy_backend` with `GPU_NOISY_METHODS = (_abi.HYQ_SIM_PTM_PAULI, _abi.HYQ_SIM_SUPEROP_2N, _abi.HYQ_SIM_TRAJECTORIES)` so `DENSITY_MAT` stays on CPU `hyq.NoisySim` instead of hitting `HYQ_E_UNSUPPORTED` on `GpuNoisySim`; added one warm 17-word sentence in `lesson.md` §4.
- **Air CPU (`HYQ_USE_GPU=0`):** `0.83 s`, `0` errors, `0` stderr, `19/19` handles closed, `"qising" not in sys.modules`.
- **`laptop-01` Live CUDA (`RTX 3050 Ti` `sm_86`, `/tmp/r028c_reexec_03/`):**
  - `HYQ_USE_GPU=1`: `2.91 s`, `0` errors, `19/19` handles closed; Heron `max|SUPEROP_2N - DM| = 1.110e-16`, `max|PTM - DM| = 6.661e-16`; Ourense `1.110e-16` / `5.551e-16`.
  - `HYQ_USE_GPU` unset: `1.85 s`, `0` errors, `19/19` handles closed; Heron `2.220e-16` / `6.661e-16`; Ourense `0.000e+00` / `5.551e-16`.
- **Checks:** `0` banned words, `0` condescending phrases, `hyq_portal.py check --strict --require-manuals` `pass (31 files, 0 errors)`.
