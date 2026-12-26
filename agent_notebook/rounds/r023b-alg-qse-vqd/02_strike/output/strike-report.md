# r023b strike report: excited states (GEVP, QSE, NO-QKD, VQD, SSVQE)

Striker: Claude Opus (Hitman). Code commits: `893169f` (implementation), `a84380e` (kill gates made portable across libm).
Auditor: Carbon (cold). No agent audits its own strike.

## Delivered (owned files only)

| File | Lines | What |
|---|---|---|
| `include/hyq/excited.h` | 133 | Additive ABI header (includes core.h, opt.h, primitives.h only). It has the brief's enums, options structs and signatures, plus the documented report layouts. |
| `alg/src/ex_internal.h` | 46 | Private helpers shared by qse.c and vqd.c: Pauli product, QWC grouping, content-hashed basis tails, the `<H>` plan, and the Trap #48 check. |
| `alg/src/qse.c` | 1071 | Regularized Hermitian GEVP, linear S/H model with first-order σ, QSE, NO-QKD, `hyq_qse_diagnostics`. |
| `alg/src/vqd.c` | 542 | VQD (ADJOINT / DESTRUCTIVE_SWAP / SWAP_TEST, internal or borrowed optimizers), SSVQE, `hyq_vqd_max_overlap`. |
| `py/hyq/excited.py` | 352 | `gevp_solve`, `QSE`, `NOQKD`, `VQD`, `SSVQE`, `subspace_split`. Import-time struct_size checks; strict options (Trap #47 / #38). |
| `alg/tests/test_excited.c` | 489 | C kill gate (105 checks). Oracle: dense Pauli matrices plus an independent real-symmetric Jacobi on the 2N embedding. |
| `py/tests/test_excited.py` | 475 | Python kill gate (153 checks, 154 on a CUDA build). Oracle: `_pysv` dense matrices, stdlib Jacobi, and a single-qubit Pauli table. |

Build registration covers all 4 build files:
- root Makefile: `UNIFIED_C_SRCS`, per-object header dependencies, `header_check.stamp`, and a `test-excited` target;
- `alg/Makefile`: `ALG_SRC`, `test-excited` / `-asan` / `-ubsan`, the aggregates, and `clean`;
- `alg/CMakeLists.txt`: sources, plus `alg_excited_kill_gate`;
- root `CMakeLists.txt`: `hyq_shared`.

`py/hyq/__init__.py` re-exports the new API.

Frozen headers and `_abi.py` are untouched; HYQ_ABI stays 3. The domain-word firewall grep over all 7 files finds nothing.

## Kill gates (measured)

### 1. GEVP rank deficiency and scale invariance (C and Python)
- **Test problem:** 6 vectors in C⁴, including a duplicate and a collinear `2i·v1`, so det S = 0.
- **Rank:** the kept rank is 4 at scales 1, 1e-150·H and 1e+150·H, and again with S at 1e-150 (E scales by 1e+150).
- **Accuracy:** worst relative error 1.8e-15, against a requirement of < 1e-10.
  - Unused eigenvalue slots are exactly 0.
  - Residual ‖(H − E S)c‖ < 1e-10.
  - c†Sc = 1 to within 1e-10.
- **Edge cases:** S == 0 gives E_NUMERIC with rank 0. NaN in H or S gives E_NUMERIC. H == 0 gives E = 0 (Trap #30).
- **Truncation:** a direction with σ = 1e-9 below sv_tol = 1e-8 is dropped; with sv_tol = 1e-10 it is kept.

### 2. QSE and NO-QKD physics (Python; 4Q TF-Heisenberg chain and 4-mode JW spinless-fermion chain)

| Construction | Exact error E0..E2 | cond(S) | Equal-budget random control |
|---|---|---|---|
| Krylov QSE {I, H, H²} on (v0+v1+v2)/√3, rank 3 | 2.2e-11 / 1.7e-11 | 1.0e6 / 1.6e5 | 3 random Paulis: 0.90 / 0.75 |
| Z-string Pauli QSE (16 ops) on \|+⟩⁴ | 8.9e-15 / 1.2e-14 | 1.000 | 16 random Paulis: 3.8e-3 / 1.1 |
| 4-state NO-QKD, random / near-orthogonal mixtures of v0..v3 | 7.1e-15 / 1.1e-14 | 66, 2.9 / 12, 2.2 | 4 random states: 4.2 / 2.1 |

Sampled runs at shots_per_group = 8192 always clear the EXACT flag. Each configuration was run over 10 backend seeds, and the table gives z = (E_m − exact)/σ_m over E0..E2 (30 values per row):

| Configuration | rms z (Heis / JW) | max \|z\| (Heis / JW) |
|---|---|---|
| Z-string QSE, ungrouped | 1.02 / 1.01 | 2.00 / 2.02 |
| Z-string QSE, QWC cliques | 1.05 / 0.71 | 2.48 / 1.65 |
| NO-QKD near-orthogonal, ungrouped | 0.98 / 0.84 | 1.90 / 1.78 |
| NO-QKD, QWC + measured S_ii | 0.93 / 0.84 | 1.93 / 1.49 |

The gate requires max |z| < 3.5 and rms z in (0.5, 1.5). Every row passes.

### 3. VQD and SSVQE (C and Python; 3Q non-commuting H, ry_cz)

| Run | Worst error E0..E2 | Max off-diagonal overlap | Time on Air |
|---|---|---|---|
| VQD ADJOINT | 4.6e-10 (Air) / 2.1e-09 (laptop-01) | 5.3e-12 | 0.49 s |
| VQD DESTRUCTIVE_SWAP | same as ADJOINT | same as ADJOINT | 2.7 s |
| VQD SWAP_TEST | same as ADJOINT | same as ADJOINT | 1.25 s |
| SSVQE w = [3, 2, 1] | 4.2e-15 | — | 0.71 s |

- **VQD setup:** 8 bonds, internal CMA-ES, 4 seeds per mode.
- **SSVQE setup:** 12 bonds, 3 seeds.
- **Independent overlap check:** `max_overlap` equals the independent r022a SWAP-test fidelity at θ* to within 1e-9. At deliberately non-orthogonal points (F > 1e-2), all 3 exact estimators match it to within 1e-12, for both real `ry_cz` and complex `hea` ry_rz states.
- **Sampled overlaps:** the histogram estimators (ADJOINT key 0, DESTRUCTIVE_SWAP parity) agree with the exact fidelity at θ* to within 5σ.
- **Weights [2, 2]:** raise ValueError in Python, and C `hyq_ssvqe_new` returns NULL.

### 4. Build, sanitizers, GPU and firewall (run records)

| Host | Record | Commit | Result |
|---|---|---|---|
| Air (UBSan, Guard Malloc; py 3.9.6 / 3.12.0 / 3.13) | `20261225T222240Z-local-excited-air` | a84380e | pass |
| Air: `make test` plus full CMake ctest (20/20, `alg_excited_kill_gate`; 11 exported r023b symbols) | `20261225T222413Z-local-excited-make-ctest-air` | a84380e | pass |
| laptop-01 (CUDA sm_86 build; C at O2, UBSan, gcc ASan+UBSan+LSan; py 3.10 with GPU parity 8.2e-12; ctest `-R excited`) | `20261225T222049Z-laptop-01-excited-laptop01` | a84380e | pass |
| laptop-01: Python kill gate against an ASan+UBSan libhyq (LD_PRELOAD) | `20261225T221805Z-laptop-01-excited-pyasan-laptop01` | a84380e | pass (153/0) |
| laptop-02 (macOS arm64, Apple clang; C at O2, UBSan, ASan+UBSan 105/0 each; py 3.12 153/0; test_primitives, test_ansatz; boundaries; links) | `20261226T080148Z-laptop-02-excited-laptop02` | 79bea4c (r023b code unchanged since a84380e) | pass |
| laptop-02: Python kill gate against an ASan+UBSan libhyq (DYLD_INSERT_LIBRARIES, non-SIP uv CPython 3.12.16) | `20261226T080217Z-laptop-02-excited-pyasan-laptop02` | 79bea4c | pass (153/0, no sanitizer report) |

**Records that are history, not evidence:**
- `20261225T221304Z-laptop-01-excited-laptop01` (on 893169f) is a fail record. It caught the SSVQE seed fragility and the GPU-parity design flaw (D5, D6).
- `221638Z` and `221921Z` are superseded. 221921Z is an honest fail caused by the env-only link.

`check_boundaries.py`: pass. `links.py` on the Air: 0 broken.

**Mutation testing:** 16 of 16 mutants are killed by C and/or Python; the log is in the scratchpad.

| Area | Mutation |
|---|---|
| Pauli product | sign term |
| Jacobi | phase sign |
| GEVP | no truncation; descending sort |
| σ propagation | dropped −E dS |
| NO-QKD | exact Im sign; Y-anc taken as Re; Y basis measured as X; dropped H_ii offset |
| QSE | e2 phase |
| Bound angles | Trap #48 check removed |
| VQD | penalty ignored; ADJOINT key 1; DSWAP ZZ sign |
| SSVQE | weights ignored; C accepts equal weights |

## Deviations and design decisions

1. **D1 Report layout (header-documented).**
   - QSE / NO-QKD: values = [E_0..E_{k−1}, σ_0..σ_{k−1}] with k = min(n_states, rank). `error` is max σ when sampled, otherwise the GEVP residual.
   - VQD: values = [E, θ*_0, …, θ*_{K−1}].
   - SSVQE: values = [E (input order), θ*].
2. **D2 Shared internal helpers.** These are non-static `hyq__ex_*` functions declared in `alg/src/ex_internal.h`, so they are exported from libhyq, as `qk_internal.h` already does. They are not part of any public header.
3. **D3 σ is first order and ignores intra-QWC-group covariance** (AVERAGES replies carry no covariances). The calibration in gate 2 shows rms z between 0.71 and 1.05 even with QWC grouping.
4. **D4 σ is only trustworthy for well-conditioned subspaces.**
   - The Krylov power basis (cond 1e5–1e6) loses rank under 8192-shot noise, so it is used in exact mode only.
   - Random NO-QKD mixtures (cond 66–340) gave z up to 15 at 8192 shots. The bias is consistent: the same configurations stay under |z| = 1.6 at 524288 shots. It is second-order GEVP nonlinearity, not a code error.
   - The sampled gate therefore uses Z-string QSE (S = I by construction) and near-orthogonal NO-QKD (cond 2–3).
   - Users should check `hyq_qse_diagnostics` (cond) before trusting σ.
5. **D5 Optimizer choice in the tests.**
   - VQD: internal COBYLA (the header default, unchanged) stalls the third state on 2 of 8 seeds, with errors of 1e-2 to 3e-2. The gate therefore uses `default_opt_kind = CMAES` with 6000 evaluations; CMA-ES was exact on 24 of 24 runs.
   - GPU parity compares VQD at fixed points (2 evaluations with init_thetas), because optimizer trajectories legitimately diverge at the ULP level.
6. **D6 SSVQE needs 12 ry_cz bonds**, because one unitary must map |0⟩, |1⟩, |2⟩ onto v0, v1, v2. With 8 bonds it stalls on 1–2 of 6 seeds under both macOS and glibc libm.
7. **D7 Overlap-mode limits** (the constructor returns NULL otherwise).

   | Mode | Exact (shots = 0) | Sampled |
   |---|---|---|
   | ADJOINT | 2^n-term projector, n ≤ 12 | COUNTS key 0, p(1−p)/(N−1) |
   | DESTRUCTIVE_SWAP | 4^n-term observable, n ≤ 6 | COUNTS parity via `hyq_prim_destructive_swap_parity`; n ≤ 31 |
   | SWAP_TEST | ⟨Z_anc⟩ | ⟨Z_anc⟩; needs 2n+1 ≤ 62 |

8. **D8 Final batches.** VQD and SSVQE always re-measure at θ* in one final request per state; there is no reuse of the last batch. The reported E_k is the unpenalized ⟨H⟩, and `max_overlap` comes from those final requests.
9. **D9 Measured S_ii.** With `measure_diagonal = 1`, S_ii = Re⟨ψ_i|ψ_i⟩ from a CTRL_BOTH(U_i, U_i) Hadamard body, measuring X_anc only.
10. **D10 Size bounds.**
    - VQD / SSVQE: n_states ≤ min(1024, 2^n).
    - NO-QKD: ≤ 256 states, n ≤ 61.
    - QSE: n_ops ≤ 4096.
    - GEVP: dim ≤ 4096.
11. **D11 Unused `seed` fields.** The QSE / NO-QKD `seed` fields are unused because these algorithms have no randomness; they are reserved.
12. **D12 Default β.** The default penalty is β = 2.5·‖H_non-id‖₁ + 1, which exceeds the spectral width.
13. **D13 Real-amplitude blind spot found and closed.** The conjugate-type DESTRUCTIVE_SWAP mutant computes |ψᵀφ|², which equals |⟨ψ|φ⟩|² for real states. The complex HEA check was added to cover it.

## Findings outside my files (not edited)

- **F1 Pre-existing CMake failure, owner r005.** Full CMake Release on laptop-01 (gcc 11.4) fails because `alg/tests/test_vqls.c:347` triggers `-Werror=maybe-uninitialized` on `psi`. The laptop-01 ctest leg therefore builds `hyq_shared test_excited` only. Full ctest passes on the Air (20/20).
- **F2 Environment-only link.** `blueprint.md` links an absolute Air-only path (`/Users/odanaci/.gemini/...png`), so `links.py` reports 1 broken on every other host.
  - My r023a fleet script piped `links.py | tail -1`, which masked that exit status on the laptops. The r023b gate script now checks every step's own exit status.
  - On remote hosts it treats only Air-absolute `/Users/...` targets as env-only; any other broken link still fails.
  - This does not change any r023a test outcome.

## NOT tested

- **Noisy or mitigated backends:** no NoisySim, ZNE or readout-fix composition with QSE / NO-QKD / VQD, and no real QPU.
- **Scale:** subspace physics beyond 4 qubits; GEVP dimension beyond 16 in tests.
- **Overlap limits:** the sampled ADJOINT path for n > 12; DESTRUCTIVE_SWAP COUNTS for n > 6.
- **Optimizer coverage:** VQD with SPSA was run but not checked for accuracy. VQD with borrowed optimizers was tested with CMA-ES only.
- **GPU:** the parity check covers exact modes only, not sampled modes.
- **Concurrency:** no concurrent use of one algorithm object.

## Reproduce

```
make test-excited                  # C kill gate + Python kill gate
make -C alg test-excited-ubsan     # Air (Trap #23: no ASan)
make -C alg test-excited-asan      # laptops
```

## Re-Strike #1 (answers Carbon FAIL `f668370`; code `c53d8c1`)

### Findings and fixes

| Finding | Fix (owned files only) | Regression (`alg/tests/test_excited.c` `test_restrike1`, `py/tests/test_excited.py`) |
|---|---|---|
| BLOCKER-01: identity-only H builds zero items, `feed` offsets NULL; `vq_concat` int32 shift overflow; K·np in int | ≥ 1 item slot, and a static zero `hyq_result` when `rep->nitems == 0`. `vq_concat` refuses `vshift < 0` or `nparams + vshift > INT32_MAX` and checks each shifted param → HYQ_E_ARG. K·np loops and init-theta indexing use size_t | Identity H for VQD and SSVQE through a scripted backend answering empty replies with `results = NULL`. Old code: UBSan "src/vqd.c:228:62 applying zero offset to null pointer" |
| BLOCKER-02: GEVP threshold relative to max sigma, and S not PSD accepted | τ uses `max|σ|`. Any σ < −τ (S not PSD) → HYQ_E_NUMERIC | Negative-semidefinite and indefinite S, plus 20 random ±vv† cases |
| BLOCKER-03: residual and sigma overflow at large scale | Residual accumulated in units of max(‖H‖, ‖S‖·|E|), and sigma as a scaled 2-norm (t_k = |g_k|·√v_k). A non-finite value → HYQ_E_NUMERIC (no more HUGE_VAL) | QSE exact and sampled at a 1e180 scale: E and sigma scale exactly, residual finite |
| BLOCKER-04: VQD COUNTS overlap replies unvalidated (Traps #19 / #31) | Whole reply validated first (key range, ascending, count ≥ 1, total == shots) → HYQ_E_BACKEND | Malformed COUNTS cmodes → HYQ_E_BACKEND |
| MEDIUM-01: unused theta slots unchecked | `hyq__ex_angles_finite` checks every theta[0..nparams−1] | NaN in an unused ref_theta slot → HYQ_E_NUMERIC |
| MEDIUM-02: `max_overlap` readable mid-run | Only after the run (`VQ_DONE`); the doc in `excited.h` says so | Before the run → error (C and Python) |
| MEDIUM-03: incomplete or shared optimizer vtables; default beta can overflow | `vq_opt_ok` requires abi, ask, tell, best and error, and duplicate optimizers are refused (C, and Python by id and address). The default beta must be finite and > 0 | Duplicate, no-best and no-error optimizers refused; a single 1e308 term refused for the default beta |
| NB-01: QSE / NO-QKD / SSVQE ignore `opts->seed` | **Declined.** Mixing the seed into request ids would shift every seeded sampled stream the calibrated sigma / z-score tests depend on. The seed still selects the RNG wherever the algorithm draws its own numbers | — |
| NB-02: hide `hyq__ex_*`, even-length check in `subspace_split`, off-diagonal S checks | Deferred: the symbols follow the existing internal-export pattern (`qk_internal.h`); the other two are test-only additions for a later round | — |

Header edits are confined to my own `include/hyq/excited.h` (GEVP τ rule and S not PSD; max_overlap "or the run has not finished"; VQD optimizers "borrowed, distinct, complete vtable"). HYQ_ABI stays 3; no frozen header was touched.

### Evidence

- **Old code fails the new tests:** 22 failures, plus the UBSan report above.
- **Mutation score:** 16/16 killed.
- **gcc 11 `-Werror`:** clean at -O0 to -O3 on laptop-01.

| Host | Result | Record |
|---|---|---|
| laptop-01 (CUDA sm_86): C ×3 (plain, UBSan, ASan+UBSan+LSan), GPU parity, Python, ctest | 144/0 ×3; GPU parity worst 8.20e-12; py 156/0 | `runs/20261226T093854Z-laptop-01-excited-rs1-laptop01` |
| laptop-01: Python against an ASan+UBSan libhyq | 155/0, no sanitizer report | `runs/20261226T094024Z-laptop-01-excited-rs1-pyasan-laptop01` |
| Air: C (plain, UBSan), Python ×3 interpreters, ctest, links | 144/0; py 155/0 ×3; ctest 21/21; links 0 broken | `runs/20261226T094124Z-local-excited-rs1-air` |
| laptop-02 (macOS arm64): C ×3 (plain, UBSan, ASan+UBSan), Python, neighbouring suites; Python against an ASan+UBSan libhyq | 144/0 ×3; py 155/0; ASan py 155/0, no sanitizer report | `runs/20261226T125315Z-laptop-02-excited-rs1-laptop02`, `runs/20261226T125344Z-laptop-02-excited-rs1-pyasan-laptop02` (on 7b3ec3e) |
