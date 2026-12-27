# `r025c-py-optimizers-benchmarks` — `03_polemos` Cold Red-Team Audit (`d4c2b6f`, `d9e48c4`, `78a5007`)

**Auditor:** Cold `Gemini Carbon (High)` (`a858749b-83f7-4f92-a967-358ee1b63c8c`), read-only  
**Verdict:** **`FAIL (1 BLOCKER / 2 MEDIUM / 3 NB)`**

## What Passed Cleanly (`0` ABI / Memory / UAF Defects in `py/hyq/`)
- **Stdlib-Only & Firewall:** `import hyq, hyq.optimizers` passes with `numpy=None, scipy=None`. Zero edits to frozen `HYQ_ABI = 3` headers, `opt/`, `alg/`, `qising`, or the 6 dirty `.gitkeep`s. `check_boundaries.py` `pass`, `links.py` `0 broken`, zero banned words.
- **15-Struct `ctypes` ABI Parity (`optimizers.py:61-222`):** All 3 fixed structs (`56/32/64 B`) and 12 options structs (`120/96/104/32/96/48/48/48/32/48/128/56 B`) match `opt_ext.h`/`grad.h` field-for-field; `ShadowAdapt` (`5..9`) & `VQD` (`5..8`) enums and 16 re-exports match.
- **Trap `#47` & Trap `#38`:** Strict `bool`/range/`NaN`/`Inf`/length guards; `owns_*` locked in `_HIDDEN`; failed-constructor borrow unwind (`_borrowers == 0`), double-close, post-close `ValueError`, deep-copied output buffers, and independent FD verification of `eval_psr_gradient` & `eval_fubini_study` (`adjoint`/`destructive_swap`/`swap_test`) all clean.
- **Callback-Free & `C == Python Loop` Bitwise Determinism:** `15/15` non-vacuous cases match bit-for-bit across all 9 required classes. Re-ran `test_optimizers.py` (`131/0`), `test_polemos_py.py` (`91/0`), `test_adaptive.py` (`88/0`), `test_excited.py` (`155/0`) on Air.

## Findings (`1 BLOCKER / 2 MEDIUM / 3 NB`)

### `BLOCKER` (1)
- **`B1` — `examples/vqa_optimizer_shootout.py:43-62, 88-114` (Honesty Rules #1 & #2 / Trap `#2`):**
  1. Ships 11 VQE optimizer arms with **zero untrained random control** (neither `E(x0)` nor equal-budget random-parameter draws). At `--qubits 6 --budget 600 --shots 256`, `FD + L-BFGS` (`+5.41`) and `GradVQE Adam (natural)` (`+0.089`) both lose to untrained random draws (`~ -4.5`).
  2. Never prints or serializes `rep.flags` / `rep.flag_names` (`EXACT|NOISELESS` vs `NOISELESS`) or `rep.qpu_equivalent` in stdout or `--json`.
  - **Fix:** Add an equal-budget untrained random control row (plus `E(x0)`), and print/serialize `flags`, `qpu_equivalent`, and `two_qubit_gates` in both stdout and `--json`.

### `MEDIUM` (2)
- **`M1` — `examples/vqa_optimizer_shootout.py:47-61` (Unequal circuit & shot budgets):**
  - At `--shots 0` (`10Q, budget=4000`), `GradVQE Adam (natural)` uses `budget // (4*P)` (`20` steps → **`2,140` circuits = `53.5%` of budget**) instead of actual `1 + 2*P + n_blocks = 107` circuits/step.
  - At `--shots > 0` (`6Q, budget=600, shots=256`), `contenders()` ignores QWC clique multiplicity (`C=2` for open-chain TFIM): `COBYLA`/`SPSA`/`SPSA2`/`Powell`/`NM`/`Rotosolve` spend **`1,202` circuits (`2.0×`)**, `PSR`/`FD` spend **`1,098–1,100` (`1.83×`)**, `QN-SPSA` spends **`802` (`33%` less)**, and `GradVQE Adam (natural)` spends **`640` (`47%` less)**.
  - **Fix:** Compute exact `c_per_e = 1 if shots == 0 else n_qwc_cliques`, `gv_c_per_step = (1 + 2*U)*c_per_e + n_metric_items`, and `qnspsa_c_per_step = 2*c_per_e + 4` so all contenders receive equal circuit/shot budgets.
- **`M2` — `py/tests/test_optimizers.py:195, 201-205` (0% positive coverage of 4/16 public APIs + finite-bound `LBFGS`):**
  - `eval_psr_gradient` (only bad-length test), `eval_fubini_study` (only `metric="none"`), `AMSGrad` (`0` references), `SGD` (only `[True, 0.0]`), and finite-bound `LBFGS` (`L-BFGS-B`) have zero valid-input execution in `test_optimizers.py`.
  - **Fix:** Add positive referee checks for all 5 (incl. `shots_per_group > 0`, all 3 metrics × 3 overlap modes, `AMSGrad` + `TypeError`, `SGD` momentum/Nesterov, box-feasible `LBFGS`), plus `assert g._borrowers == 0` unwind checks after failed `NULL`-return constructors.

### `NB` (3)
- **`N1` — Docstrings (`py/hyq/optimizers.py:553, 580`, `py/hyq/excited.py:267`):** Clarify `QNSPSA.trajectory()` records `(E_+ + E_-)/2` at *every* step (incl. blocked), `GradVQE.trajectory()` records every value-bearing request (`0` when `track_value=False`), and `VQD` `"rotosolve"` also rejects incommensurate ansatze.
- **`N2` — `bytes`/`bytearray` guards (`py/hyq/optimizers.py:280, 290, 373, 379`):** Reject `(str, bytes, bytearray)` in `_finite()`, `_bounds()`, and `GradOpt.tell()`.
- **`N3` — `examples/vqa_optimizer_shootout.py:67-77, 114` & `examples/README.md`:** Validate CLI args (`--qubits >= 2`, `--budget >= 1`, `--shots >= 0`, `--bonds >= 0`), add sanity asserts before `return 0`, and register the script in `examples/README.md` / `examples/CONTEXT.md`.

## Coupling with Pending `r025b` Re-Strike (`48f7173`)
- `r025b` `B1` (`GradVQE` + `Adam(track_value=False)` returning `nan`) is live-reproducible through Python today. Once `r025b` fixes `B1`–`B3`, `M1`–`M3`, add Python regressions for `GradVQE(track_value=False)` and `RotosolveOpt(np_fabric givens)` and re-run the 3-host `r025c` suite on the final `libhyq`.

Verdict: **FAIL (1/2/3)**
