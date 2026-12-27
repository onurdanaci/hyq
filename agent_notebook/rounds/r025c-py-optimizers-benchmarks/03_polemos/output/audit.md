# `r025c-py-optimizers-benchmarks` — `03_polemos` `RE-AUDIT #1` (`fd54587` + `27445c6`)

**Auditor:** Cold `Gemini Carbon (High)` (`a858749b-83f7-4f92-a967-358ee1b63c8c`), read-only  
**Audit Progression:** `AUDIT #1` (`d4c2b6f+d9e48c4+78a5007`) `FAIL (1/2/3)` → **`RE-AUDIT #1` (`fd54587+27445c6`) `PASS (0/0/0)`**.

## Verified Resolved Findings (`6/6` + `r025b` Coupling)
1. **`B1` (`examples/vqa_optimizer_shootout.py:52-53, 114, 124-162`) — RESOLVED:** Equal-budget untrained random control (`CMAES` single `u`-sample generation) + `E(x0)` reference row; prints and JSON-serializes `units`, `circuits`, `shots`, `two_qubit_gates`, `flags`, `qpu_equivalent`, and `circuits_per_energy`. Honestly reports `10Q` exact (all 11 trained arms `<= 0.48` vs random `5.56`) and `6Q` 256-shot sampled (only `Powell`/`Rotosolve`/`SPSA`/`PSR+L-BFGS` clearly beat random `3.11`).
2. **`M1` (`examples/vqa_optimizer_shootout.py:72-87, 110-113, 154`) — RESOLVED:** Measured `c_per_e` (`1` exact, `2` QWC on TFIM sampled) + 2-point linear probe `C(u) = base + per * u`. At `10Q, budget=4000, shots=0`, `GradVQE Adam (natural)` gets `37` steps = `3,959` circuits (`E - E0: 2.61 -> 0.48`), all 12 arms in `3,939–4,000`. At `6Q, budget=600, shots=256`, eval arms + `QN-SPSA` in `594–600`, gradient arms in `488–512` (`<= budget` asserted).
3. **`M2` & `r025b` Coupling (`py/tests/test_optimizers.py:424-530`) — RESOLVED:** `gate_positive()` adds `22` checks (`153/0` Air & `laptop-02`, `169/0` CUDA `laptop-01`) covering `eval_psr_gradient` (exact + `4096` shots), `eval_fubini_study` (`3×3` metric × overlap), `AMSGrad`, `SGD` (momentum/Nesterov), box-feasible `L-BFGS-B`, `_borrowers == 0` unwinds, `GradVQE(track_value=False)`, and `RotosolveOpt(np_fabric givens)`.
4. **`N1`–`N3` — RESOLVED:** Accurate `QNSPSA`/`GradVQE` trajectory & `VQD` `rotosolve` docstrings; `_seq()` rejects `(str, bytes, bytearray, memoryview)`; CLI validation, sanity asserts, and `examples/{README,CONTEXT}.md` entries added.

## Verified Fleet & Regression Gates
- All 3 fleet runs (`20261227T231529Z-laptop-01-py-opt3-laptop01`, `20261227T231531Z-laptop-02-py-opt3-laptop02`, `20261227T231533Z-local-py-opt3-air`) passed (`13` py suites × `3` hosts).
- Air re-runs: `test_optimizers.py 153/0`, `test_polemos_py.py 91/0`, `test_py_bindings.py 149/0`, `check_boundaries.py pass`, `links.py 1739/3293/0 broken`, stdlib-only `import hyq` clean. Zero edits to `HYQ_ABI = 3`, `opt/`, `alg/`, `qising`, or the 6 dirty `.gitkeep`s.

Verdict: **PASS (0/0/0)**
