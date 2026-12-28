# r026c Strike Report — Re-Strike 1 (Answers Opus `2668ed0`: `0B / 4M / 9N`)

- **Builders (`02_strike` Re-Strike 1):** Gemini Helium Writers (`helium_writer` Writer A & Writer B in parallel)
- **Reciprocal Auditor (`03_polemos`):** `claude-opus-hitman` (`2668ed0` → ready for RE-AUDIT #1)
- **Frozen ABI & Code:** `HYQ_ABI = 3` untouched; `include/`, `alg/`, `py/hyq/` untouched.

## Closure Matrix (`4/4 MEDIUM`, `9/9 NIT` Fixed)

| ID | File(s) | Exact Fix |
|---|---|---|
| `MEDIUM-01` | `wiki/14-dissipative-quantum-eigensolver.md` | Mode A 2Q-op budget table updated to measured library auto-Nyquist `N_q = 37` (`1Q: 149`, `2Q TFIM: 593`, `4Q TFIM: 1,481`, `3Q XXZ tri: 4,145`, `4Q open J1-J2: 6,587`, `6Q open J1-J2: 11,915`) and tuned `3Q XXZ tri N_q = 106` (`11,873`), verified via `r026c_probes.py` (P3) & `dqe_lindblad_circuit`; sub-Nyquist formula note clearly separated; §6 item 8 softened to "hundreds to thousands of 2Q gates". |
| `MEDIUM-02` | `wiki/14`, `wiki/06`, Tutorial `4.16` md 2 | Every reachability, orthogonality-breaking, zero-overlap, and frustration-floor claim conditioned on symmetry-breaking coupling pool connectivity (`|<psi_g|A_m|psi_init>| != 0`) and gap-resolving `gap_est`. Probe P1 (`default {Z,X,Y}` `0.955618` vs `{X0,X1}` `0.000000` vs `{X0X1,Z0Z1}` `0.000000`) added to `wiki/14` §6 item 9. |
| `MEDIUM-03` | `wiki/14`, Tutorial `4.16` md 2 | Replaced `~2e-3` with exact discrete-sum **`6.704e-04`** (P4 `6.7036e-04`) and library effective **`4.105e-04`** (`sqrt(P_heat)` at auto `N_q = 22`). Clarified `~2e-17` at `N_q = 100` (`2.194e-17` Air CPU, `2.082e-17` `laptop-01` GPU) is the discrete-sum value, while library observable bounds it at `<= 1.6e-7` (`P_heat = 2.66e-14` roundoff floor). |
| `MEDIUM-04` | `README.md`, `glossary/dissipative-quantum-eigensolver.md`, `map/objects/abi/hyq-dqe.md`, `wiki/14` | Qualified every scale-invariance sentence: `1e-300..1e300` holds with `coherent_drift = 0` and explicit `gap_est`/`spec_bound`/`filter_sigma`/`quad_s_max`/`tau` scaled with `H`, or under auto defaults only for `||H_nid||_1 >= 0.4` due to the absolute `0.1` auto `gap_est` floor. Probe P2 (`0.9556 / 0.9175 / 0.0184 / 0.00014` at `alpha = 1 / 0.1 / 0.01 / 0.001`; scaled `gap_est` restores `0.9645`) added to `wiki/14` §6 item 10. |
| `NIT-01` | `wiki/14` | `TRAJ` RAM for `N=5, B=256` corrected from `131.5 KiB` to **`128.5 KiB`** (`131,584 B`). |
| `NIT-02` | `wiki/14` | Added `A_{l0} = conj(A_{0l})` in the `K^dagger |psi_0>` / `D_K` expansion. |
| `NIT-03` | `wiki/14` | Replaced `3.0e-13` with exact `pydqe2` `step-logs.md` numbers (`Air`/`laptop-02` Mode A `7.1e-15 / 1.3e-13 / 2.6e-13 / 5.8e-13`, `laptop-01` `0.0 / 1.4e-13 / 2.5e-13 / 5.7e-13`) and linked all three `step-logs.md` files. |
| `NIT-04` | `map/objects/abi/hyq-dqe.md` | Attached all `72/72` unique `path:line` citations inline to their claims/symbols (`73` total, `0` bad); changed `dq_feed` `"resets"` → `"recomputes from the plateau run"`. |
| `NIT-05` | Tutorial `4.16` cell 3 | `erf_auto_params()` now mirrors `dq_lind_setup` (`alg/src/dqe.c:267-302`) verbatim (`sigma = 0.22 * Delta`, Nyquist `N_q = 37` / `106`, halved trapezoidal endpoints). |
| `NIT-06` | Tutorial `4.16` md 4, md 11 | Replaced run-dependent `F_init = 5.551e-17` with `|F_init| <= 1e-15`. |
| `NIT-07` | Tutorial `4.16` md 11 | Added single-run shared-GPU / not-a-benchmark caveat pointing to Tutorial `4.10`. |
| `NIT-08` | Tutorial `4.16` cell 9 | CPU-fallback table and Fig 4B now print/plot each engine's actual measured CPU time (`SV 0.0587 s`, `PTM 4.7267 s`, `SO 16.3604 s`, `Noisy PTM 0.0938 s`, `Noisy SO 0.0982 s` on Air). |
| `NIT-09` | `wiki/14` §1 | Separated engines exercised with DQE in `r026a`/`r026b` from ABI-compatible backends not yet run with DQE (`SCALUQ_SV`, `QULACS_SV`, `record/replay`, Qiskit C/TKET, live cloud QPUs). |

## Live Tutorial `4.16` Re-Execution
- **`Air` CPU (`HYQ_USE_GPU=0`):** `0` errors, `0` stderr, **`111/111`** handles closed (`100%`), `38.03 s`.
- **`laptop-01` RTX 3050 Ti (`HYQ_USE_GPU=1`, saved back into repo):** `0` errors, `0` stderr, **`141/141`** handles closed (`100%`), `94.75 s` (`PTM 1.89x`, `SO 5.70x`, noisy `SO 1.42x`; `md 11` synced `19/19` tokens verbatim to embedded stdout).
- **Visual inspection:** Updated `fig_1_filter_and_scaling.png` and `fig_4_noisy_mitigation_and_parity.png` inspected on both Air and GPU (`0` overlaps, `0` clipping).
