# r027b strike report: Python cutting bindings and the lazy ffsim adapter

Strike agent: `claude-opus-hitman`. C base: the r027a strike v2 (`619c345`, Carbon's fail findings fixed; 887/887 there). The writable scope was not exceeded. `include/`, `alg/`, `_abi.py` and the other frozen trees are untouched.

## 1. Files

| File | Lines | What |
|---|---|---|
| `py/hyq/cut.py` | 1021 (1007 at `cd6c7be`, 953 at `3acce0f`) | Stdlib `ctypes` wrappers for all 22 `cut.h` exports. `HAVE_CUT_SYMBOLS` probe and `_layout_check()` (7 struct sizes 72/80/48/80/88/104/72 B plus every `offsetof`). `CutPlan` is a `Handle` with `close()`/`with`. Also `CutVQE`, `CutBlockVQE`, `ForgedVQE`, `cut_eval_*`, `cut_check_trace_psd`, `forge_*`, `MuxBackend` (wraps the C mux) and `ParallelMultiQpuBackend` (Python threads). |
| `py/hyq/cut_ffsim.py` | 318 (263 at `3acce0f`; the first report said 243, which was wrong) | Optional adapter with no import-time dependencies: `blocked_jw_from_fermion_tensors`, `hop_circuit`, `from_ffsim_hop_operator` (duck-typed, never imports ffsim), `occupations_to_bitstrings`, `xor_offset` (the H3 constant-XOR-offset caveat) and `compile_forged_subcircuits`. |
| `py/hyq/__init__.py` | +20 | Re-exports the `cut` names. Module `__getattr__` loads `hyq.cut_ffsim` lazily; it is not in `__all__`, so `import hyq` stays stdlib-only. |
| `py/tests/test_cut.py` | 1283 (1190 at `cd6c7be`, 1044 at `3acce0f`) | Ten gates: the nine in section 2 plus `gate_audit` (sections 7 and 8). 357 checks without ffsim, 368 with it (347 / 358 at `cd6c7be`, 292 / 303 at `3acce0f`). |

## 2. Gates (measured on Air; the fleet repeats them in section 5)

| Gate | Result |
|---|---|
| `gate_layout` | 22 exports parsed from `cut.h`. The 75 offset comments equal the `ctypes` layout. |
| `gate_track_b` | 27 multi-cut cases (K = 2/3/4 × k_cuts = 1/2/3, CZ/CX/RZZ/PAULI_ROT/ECR/SWAP). \|cut − uncut\| ≤ 7.5e-16; \|C − independent Python mirror\| ≤ 1.9e-16. SPM_DIAG/CROSS/CUSTOM (+NORM_TRACE) equal the mirror; a ~0 trace is refused with `E_NUMERIC`, as cut.h specifies. Cut overlap and ⟨a\|O\|b⟩ equal the uncut primitives to 1.4e-16 / 2.2e-16. PSD reports and auto-partition match a brute force over non-empty blocks. |
| `gate_track_a` | `blocked_jw_from_fermion_tensors` reproduces the r027a 185-term table to 1.1e-13 (pure Python, 0.011 s). G3.2, the 8-qubit active-space system at θ*: forged E = −74.994118570955, equal to a 2N-qubit superposition mirror (\|dE\| 2.8e-14, \|dh\| 3.1e-13), 1.3112 mHa above FCI. The U ≠ V open-shell case (`bitstrings_B`, `spin_symmetric 0`) agrees to 2.8e-14, as does product prep. Heisenberg with U ≠ V is refused with `E_ARG` (H3). |
| `gate_bitwise` | `hyq_run` (C loop) gives the same bits as `run_python_loop` for CutVQE (SPSA, 60 evals), CutBlockVQE (HOMOTOPY, 3 sweeps) and ForgedVQE (COBYLA, 40). The value, the iterates and the cost counts (circuits, shots, two-qubit gates) are identical; wall seconds differ by construction and are not compared. The cut value and forged energy are bitwise identical through `PythonQpuBackend(forward_to)`, through the round-robin and tightest-fit routing of both muxes, and through `CircuitTap`. |
| `gate_mux` | Atomic budget: `{"max_circuits": 3}` refuses with `E_BUDGET` before any inner backend runs. The summed `quote()` and the partial-spend error message both report the completed inner spend. With two 0.25 s inner devices, `ParallelMultiQpuBackend` overlaps them (wall 0.26 s); `MuxBackend` runs them in order (0.52 s). Over-width items are refused. Shared-state lanes are covered in section 3. |
| `gate_tools` | `CircuitTap` and `hyq.draw` on cut subcircuits. Noiseless `ZNE` equals the raw value. On Ourense with `SUPEROP_2N` noise, the cut value is 0.2320 against a readout-free reference of 0.2090 (noiseless 0.1854). `ReadoutFix(3)` at 20000 shots gives 0.2044 ± 0.0054, 0.85σ from the readout-free reference; `ZNE(1,3,5)` gives 0.2159. Mock cloud provider at 4000 shots per group: 0.1905 ± 0.0124 (0.41σ). Two mock QPUs behind `ParallelMultiQpuBackend` give the same. |
| `gate_ffsim_mock` | A `sys.meta_path` firewall subprocess blocks numpy/scipy/qiskit/ffsim and then runs `import hyq` + `hyq.cut` + `hyq.cut_ffsim`, blocked JW, the duck-typed adapter and a forging evaluation. Output: `FIREWALL-OK`. Validation: any set operator field other than `norb`/`interaction_pairs`/`thetas` gives `NotImplementedError`; this is generic, so the py/ domain-word firewall holds. p == q pairs, bool and out-of-range inputs give TypeError/ValueError. A NaN, ±Inf or 1e308 hop θ gives ValueError: φ = 2θ must stay finite (Trap #48). The first fleet run caught both gaps (section 5). |
| `gate_ffsim_real` | Only when ffsim imports (0.0.87 on Air, 0.0.80 on laptop-01). Hop gates over every pair and orientation, against 3 references: ≤ 2.0e-13. `multireference_state_prod` in 4 cases (adjacent / non-adjacent closed shell, U ≠ V open shell, U = V open shell): ≤ 2.1e-13. θ* through ffsim: 1.6e-13 from C forging. A real `HopGateAnsatzOperator` with its final basis-rotation field set is refused, never silently dropped. Random PSD two-body tensors at N = 3 (118 terms) and N = 5 (876 terms): ≤ 1.8e-15 against `multireference_state_prod` and ≤ 5.8e-15 against `linear_operator`. |
| `gate_validation` | Trap #38: bool is rejected for int, enum and switch fields. Trap #47: out-of-range and negative inputs, and wrong θ/bitstring lengths. Trap #48: NaN and ±Inf θ, and a bound angle 2 × 9e307 that overflows, in exact and shot modes (`E_NUMERIC` from C). Closed-handle use is rejected. |

## 3. Shared-state lanes in `ParallelMultiQpuBackend`

This is the Python analogue of r027a BLOCKER-01. A C backend's `run()` is not re-entrant and its reply payload is borrowed, so two threads must never drive one simulator. The first draft refused aliased inner objects. That missed wrappers: `[ZNE(sim), sim]` would have run `sim` on two threads.

- **Lanes.** Inner backends are now grouped into lanes by union-find over their `Handle._deps` closures, so the same object twice or a wrapper and its inner backend share a lane. A lane runs its sub-requests in order, and each reply is deep-copied before the next run.
- **Tests.** `[sim, sim]` and `[ZNE(sim), sim]` each share one lane, and their values equal the single-backend value to ≤ 1e-12. Independent backends get separate lanes, and still overlap (above). `serialize=True` forces one lane, and the inner backends run in order.
- **Limit (disclosed).** A backend captured only inside a Python executor closure, such as a `PythonQpuBackend(fn)` whose `fn` calls `sim`, is invisible to the dependency graph. The docstring tells users to give such backends their own simulators or pass `serialize=True`.

The Python quote now matches r027a M1/M2: over-width items give `E_UNSUPPORTED`, quote sums are checked with no saturation (overflow gives `E_ARG`), and non-finite or negative inner seconds give `E_BACKEND`.

## 4. Deviations and disclosures

1. **What "C == Py bitwise" means.** There are two different claims.
   - Bitwise: the C optimizer loop (`hyq_run`) against the Python loop (`run_python_loop`) over the same C library, and every routing or wrapper layer against a direct call.
   - Not bitwise: the Track (b) and Track (a) "mirrors" are independent pure-Python statevector re-derivations. They agree to ≤ 1e-12 (measured ≤ 1.9e-16 and ≤ 3.1e-13), not bit for bit; summation order differs.
2. **ffsim single-factorization caveat.** `ffsim.multireference_state_prod` evaluates the Hamiltonian through `SingleFactorizedHamiltonian` (tol 1e-8), which assumes a PSD two-body tensor. For a random non-PSD tensor it is wrong: `linear_operator` gives 2.437351414559, the factorized path gives 7.097674319983, and hyq agrees with `linear_operator`. Parity tests therefore build G = Σ_k L_k ⊗ L_k (PSD) and cross-check both ffsim paths.
3. **Hop-gate sign convention.** ffsim's hop is NN(π)·exp(θ(a†_p a_q − h.c.)). Since a†_lo a_hi − h.c. = (i/2)(X_lo Y_hi − Y_lo X_hi) Z_mid, the gate maps to a CZ plus `PAULI_ROT` X Y Z_mid (scale −½) and Y X Z_mid (scale +½) on φ = 2θ, with the sign flipped for p > q. The C `EDDINS_CZ` ansatz uses the opposite scales, so C φ = −2·θ_ffsim on the same pair. `from_ffsim_hop_operator` returns its own circuit and angles; it never reuses the C ansatz angles.
4. **H3 and XOR offset.** Heisenberg requires V == U. The adapter computes `xor_offset(A, B)` and exposes it, but an open-shell U ≠ V state must use Schrödinger forging with `bitstrings_B`. Heisenberg with U ≠ V is refused with `E_ARG`, as cut.h specifies.
5. **ReadoutFix reference.** The exact `SUPEROP_2N` value includes readout error. The correct ReadoutFix target is the same calibration with readout errors zeroed, compiled by the same compiler (so the layout is the same), not the noiseless value.
6. **Qiskit hook.** `compile_forged_subcircuits(hw)` builds `Compiler(hw)`. Its default `backend_kind` is QISKIT_C, which falls back to the built-in pass unless the library was built with `USE_QISKIT_C=1`. None of the fleet builds here link Qiskit C, so the fallback was tested and the Qiskit C path was not.
7. **Qiskit spin-sector operators.** The brief mentions "Qiskit spin-sector product operators". The adapter takes occupation lists or bitstrings and duck-typed hop operators. It does not parse qiskit-nature objects, because the stdlib-only rule forbids importing them.

## 5. Fleet runs (`$S/r027b_run.sh`: build, boundaries, all 14 existing `py/tests`, qising-py, examples, acceptance, test_cut, test_cut under ffsim)

| Run | Host / toolchain | Result |
|---|---|---|
| [laptop-01 v2](../../../../../runs/20261228T170504Z-laptop-01-py-cut-gcc-gpu-ffsim-v2/step-results.md) | Ubuntu, gcc 11.4, Python 3.10.12, CUDA RTX 3050 Ti, ffsim 0.0.80 / numpy 2.2.6 | 22/22 steps pass. `gpu_available True`, GPU suite 83/0. All 14 existing py suites 0 failures, qising-py 99/0, examples, acceptance 124/0, test_cut 292/0, under ffsim 303/0. |
| [laptop-02 v2](../../../../../runs/20261228T170504Z-laptop-02-py-cut-appleclang-v2/step-results.md) | macOS, Apple clang, Python 3.9.6, no ffsim | 20/20 steps pass. test_cut 292/0 (the ffsim gate skips cleanly), acceptance 124/0, qising-py 78/0 with 2 skipped. |
| [Air v2](../../../../../runs/20261228T170507Z-local-py-cut-air-ffsim-v2/step-results.md) | macOS, Apple clang, Python 3.12.0, ffsim 0.0.87 / numpy 2.5.5 | 21/21 steps pass. test_cut 292/0, under ffsim 303/0. |

The first fleet attempt (`runs/20261228T1701*-py-cut-*`, fail) broke at `polemos_py` on all three hosts. The py/ domain-word firewall matched the ffsim field name inside an identifier, which `check_boundaries.py` does not match. The fix is the generic extra-field refusal (section 2). Tightening a lenient `or e is None` test in the same pass exposed an accepted NaN hop θ; that is fixed and tested too.

**Cross-platform note.** CutBlockVQE after 3 HOMOTOPY sweeps reaches E = −0.452595220151 on Apple clang and −0.453430362935 on gcc 11.4. The bitwise C == Python-loop claim holds on each host; across compilers the iterates differ, most likely from FMA contraction or libm differences in the C coefficient fits (not bisected). Every value-level gate (≤ 1e-12 against the mirrors) passes on both.

## 6. What was NOT tested

- Real cloud QPUs: only the offline mock provider was used, and no credentials were touched.
- The `USE_QISKIT_C=1` compile path (section 4.6).
- ffsim on laptop-02 (there is no ffsim venv there; the ffsim gate skips cleanly).
- Translating ffsim's final basis rotation: refused with `NotImplementedError`.
- ffsim builds other than 0.0.80 and 0.0.87.
- `ParallelMultiQpuBackend` with backends hidden inside Python closures (the section 3 limit).
- Sanitizers on the Python layer itself. The C library under it was ASan/LSan/UBSan-clean in r027a v2.

## 7. Re-strike 1: answers to Carbon's 03_polemos fail (3 blockers, 5 medium, 3 nits)

Every finding was reproduced. The new `gate_audit` (`py/tests/test_cut.py`) fails 14 checks on the audited `3acce0f` Python files, and its SQLite step crashes with the reported `ProgrammingError`. On the fixed files it fails none. The C library, `_abi.py` and the other frozen trees are unchanged.

| Finding | Fix | Regression in `gate_audit` |
|---|---|---|
| BLOCKER-01: `CutVQE` / `ForgedVQE` did not check `opt.n`, so C over-read `ask()` and overflowed `best()` (Trap #38) | `_opt(opt, nparams, what)` requires a `HyqOpt` (SPSA, CMAES, COBYLA) and `opt.n == nparams`. A `GradOpt` gives TypeError. `CutVQE` needs `plan.nparams`. `ForgedVQE` needs `npA + (0 if spin_symmetric == 1 else npB)`, where npB is `circuit_B`'s count or npA, mirroring `forge.c:1151`. | Both mismatch directions refused for `CutVQE` and for the 3 forging layouts (9, 18, 12 parameters), with matched sizes running. `GradOpt` gives TypeError. On laptop-01 the whole suite also runs against a GCC ASan+UBSan `libhyq` ([run](../../../../../runs/20261228T181706Z-laptop-01-py-cut-gcc-asan-so/summary.md)): 347 / 358 checks, 0 failures, 0 sanitizer reports. |
| BLOCKER-02: retain leak on a failed init; inner `close()` bypassed; cloud adapter state missing from the lanes | Inner backends are retained in `try/except` with rollback (the `CircuitTap` pattern), and then `self._deps = tuple(bs)`, so `Handle._check_usable` and `_destroy_now` cover them; the bespoke `_retained` path is gone. `_execute` checks every inner backend before anything runs. `_closure` also walks `compiler`, `manifest`, `transport` and `transport.sim`, and keys a manifest by `realpath` of its file. | `[live, closed]`: ValueError, live borrowers back to 0, and live is really destroyed on close. Closing `b0` makes the parallel mux raise "closed". Adapters sharing a transport simulator or a `Compiler` share a lane. |
| BLOCKER-03: SQLite WAL `JobManifest` adapters crashed in worker threads | Any lane whose dependency graph holds an open `sqlite3` manifest (`_db`) runs on the calling thread, still overlapping the worker lanes. sqlite3 connections are bound to the thread that opened them. | Two adapters with separate SQLite manifests plus one free simulator: value within 4.5σ, jobs recorded in both. A restarted process (fresh adapters on the same files, same request) returns the identical value with 0 new jobs (crash-safe resume). |
| MEDIUM-01: `cut_ffsim` coerced with `int()`/`float()` (Trap #47) and swallowed NaN | New `_int` (bool refused, `operator.index`, range), `_real` (bool/str/bytes refused, finite) and `_pairs` (pair shape, range, p ≠ q, non-empty). Used in `_hop_pairs`, `hop_circuit` (also `cz` must be bool), `_occ_mask`, `occupations_to_bitstrings` and `xor_offset` (non-empty, equal lengths, non-negative ints). `core_energy` must be finite; `tol` finite and ≥ 0. | All 10 of Carbon's reproducers, plus `tol < 0`, `core_energy=True`, `cz=1` and `xor_offset([-1], [1])`. |
| MEDIUM-02: `polish_true_cost` rejected bools | Passed as a switch. | False/True/0/1 run; 2 refused. |
| MEDIUM-03: `custom_pairs` silently ignored unless `model='spm_custom'` | Both mismatches give ValueError. | Both directions. |
| MEDIUM-04: bogus integer `policy` accepted by the Python mux | `_enum` accepts only the header constants, for every enum. `policy=0`, which C maps to the default, is refused in Python too; use the name. | 999, −5 and 0 refused by both muxes. |
| MEDIUM-05: `hyq.draw(OwnedCircuit)` advertised but `TypeError` | Docstring now says `sub.draw("text")`. `hyq.draw` takes `sub.to_circuit().snapshot()`; `py/hyq/draw.py` is outside this round's scope. | The test draws `plan.subcircuit` through both routes, renamed honestly. |
| NIT-01: tautological `or True` | Removed; `raises((ValueError, TypeError), ...)`. | Itself. |
| NIT-02: temporary `Compiler` and circuits left to GC | `compile_forged_subcircuits` closes the compiler it created in `finally`, and on failure closes every circuit made so far. | The existing compile gate still passes, including snapshots read after return. |
| NIT-03: wrong line count; partial-spend text could be truncated | §1 counts corrected. The Python mux error now reads "N inner backend(s) completed; partial spend ...; inner error: ...", the C `mux_run` order. | A 700-byte inner error: "partial spend" appears before it. |

**Scope disclosure (BLOCKER-03).** Running SQLite-manifest lanes on the calling thread removes the crash and keeps crash-safe resume. Two SQLite-manifest adapters then submit one after the other, not concurrently. Truly concurrent submission needs `JobManifest` to open with `check_same_thread=False` behind a per-manifest lock. That is in `py/hyq/providers/manifest.py`, outside r027b's writable scope (Carbon's note asks for the same scope decision). I did not touch it. If Neon or Carbon grant the scope in 04_aufhebung, the change is small and the lane rule here can then drop the calling-thread case.

**Re-strike runs** (the fleet script is unchanged: all 14 existing py suites, qising-py, examples, acceptance, and test_cut with and without ffsim):

| Run | Result |
|---|---|
| [laptop-02 v3](../../../../../runs/20261228T181241Z-laptop-02-py-cut-appleclang-v3/step-results.md) (Apple clang, no ffsim) | all steps pass; test_cut 347/0 |
| [Air v3](../../../../../runs/20261228T181241Z-local-py-cut-air-ffsim-v3/step-results.md) (Apple clang, ffsim 0.0.87) | all steps pass; test_cut 347/0, under ffsim 358/0 |
| [laptop-01 GCC ASan+UBSan libhyq](../../../../../runs/20261228T181706Z-laptop-01-py-cut-gcc-asan-so/summary.md) | test_cut 347/0, under ffsim 0.0.80 358/0, 0 sanitizer reports |
| [laptop-01 v3](../../../../../runs/20261228T184512Z-laptop-01-py-cut-gcc-gpu-ffsim-v3/step-results.md) (gcc 11.4, RTX 3050 Ti, ffsim 0.0.80) | 22/22 steps pass: GPU suite 83/0, `gpu_available True`, examples (incl. r027c on the re-struck Python, GPU parity <= 4.3e-14), acceptance 124/0, test_cut 347/0, under ffsim 358/0 |

## 8. Re-strike 2: answers to Carbon's re-audit 1 (1 blocker, 1 nit)

Both findings reproduced. Carbon's `repro_lane_split_race2.py` ran clean for 10/10 trials on the fixed `cut.py`; its assertion was changed in a scratchpad copy to expect the new `_bound == [True, True]`. Carbon's `probe_reaudit_r027b.py` passes 244/0 on Air. The C library and the other frozen trees are unchanged. The only file changed outside the tests is `py/hyq/cut.py` (1021 lines).

| Finding | Fix | Regression (`reaudit_lanes` in `py/tests/test_cut.py`, 1283 lines) |
|---|---|---|
| NEW-BLOCKER-01: `_bound` was per backend, so one shared-state lane (or lane 0 under `serialize=True`) could split between the calling thread and a worker thread, racing non-re-entrant C state | New `_bound_lanes()`: a lane is thread-bound if any of its members is, and then every member runs in order on the calling thread. `_execute` re-derives it for every request into a local variable, so concurrent `run()` calls never write shared state. | `[SQLite adapter(sim), sim]`: one lane, `_bound == [True, True]`, 4 shot runs within 4.5σ. Two adapters sharing one Ourense `Compiler` (one with an SQLite manifest, one without), with and without `serialize=True`: one lane, both bound, values within 4.5σ. `serialize=True` with a Python-closure device: every device call ran on the calling thread. |
| NEW-NIT-01: `max_workers=1` ran a worker beside the calling thread, and an idle pool was built when only the calling thread had work | The calling thread counts against `max_workers`. With no worker lanes, or no slot left, every lane runs in order on the calling thread and no `ThreadPoolExecutor` is created. | `max_workers=1` beside an SQLite lane: the independent device ran on the calling thread only. With the default `max_workers` it still runs on a worker thread, so concurrency is kept. A spied `ThreadPoolExecutor` is never built for a calling-thread-only request, but is built when a worker lane exists. |

On the `cd6c7be` `cut.py`, 8 of the 10 new checks fail. The two shared-Compiler cases there raise `HYQ_E_BACKEND` from a raced, corrupted native circuit; that is the race Carbon reproduced. The two checks that pass on the old code are the shared-simulator value check (this run did not hit the race) and the default-workers overlap check.

The docstring now states the whole-lane rule and that `max_workers` counts the calling thread. Carbon accepted the BLOCKER-03 scope ruling, so the change to `providers/manifest.py` stays a 04_aufhebung option.

**Re-strike 2 runs** (the fleet script is unchanged):

| Run | Result |
|---|---|
| Air (Apple clang, Python 3.12.0; ffsim 0.0.87 venv) | all 16 py suites pass; test_cut 357/0, under ffsim 368/0; `make test-examples` pass (W1–W4 example 14.1 s); `check_boundaries.py` clean |
| [laptop-02 v4](../../../../../runs/20261228T193409Z-laptop-02-py-cut-appleclang-v4/step-results.md) (Apple clang, Python 3.9.6, no ffsim) | 21/21 steps pass: test_cut 357/0, examples, acceptance 124/0 |
| [laptop-01 v4](../../../../../runs/20261228T193409Z-laptop-01-py-cut-gcc-gpu-ffsim-v4/step-results.md) (gcc 11.4, RTX 3050 Ti, ffsim 0.0.80) | 22/22 steps pass: GPU suite 83/0, `gpu_available True`, examples (incl. the re-struck r027c workflows, 313.6 s), acceptance 124/0, test_cut 357/0, under ffsim 368/0 |
| [laptop-01 GCC ASan+UBSan libhyq v2](../../../../../runs/20261228T194712Z-laptop-01-py-cut-gcc-asan-so-v2/summary.md) (`halt_on_error=1`) | test_cut 357/0, under ffsim 368/0, 0 sanitizer reports. This covers the shared-`Compiler` `serialize=True` case that hit the ASan SEGV at `hyq_compile.c:607` in Carbon's audit. |
