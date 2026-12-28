# r026a strike report: Dissipative Quantum Eigensolver in C (claude-opus)

- **Code commit:** see `git log -- alg/src/dqe.c` (`r026a(strike)`). Fleet runs below were made on that exact tree.
- **ABI:** `HYQ_ABI = 3` untouched.
  - `git diff` of `include/hyq/{core,device,opt,compile,sim,alg}.h` and `py/hyq/_abi.py` is empty.
  - `include/hyq/dqe.h` is byte-identical to blueprint §4.1: `diff` of blueprint lines 433–586 against the header is empty.
- **Untouched:** `core/`, `compile/`, `sim/`, `cal/`, `opt/`, `ising/`, `py/`, `wiki/` and the 6 dirty `.gitkeep`s.

## What was built

| File | Contents |
|---|---|
| `include/hyq/dqe.h` (new) | Blueprint §4.1 verbatim. Includes `core.h` and `primitives.h` only. |
| `alg/src/dqe.c` (new, 915 lines) | Mode A (Ding–Chen–Lin quadrature-filtered Lindblad, ERF / GAUSSIAN, Strang / first-order walk), Mode B (Cubitt 3-op local weak measurement), the 9 exports, checkpoint scheduling, measurement through the r023b `hyq__ex_hplan` (QWC cliques, tails built at each checkpoint width), `measure_ancilla_jumps`. |
| `alg/tests/test_dqe.c` (new) | 146 checks on the reference statevector oracle. Details under "Kill gates". |
| `alg/Makefile` | `dqe.c` in `ALG_SRC`; `test-dqe`, `test-dqe-asan`, `test-dqe-ubsan`; hooked into `test`, `test-asan` and `clean`. |
| `Makefile` | `dqe.c` in `UNIFIED_C_SRCS` (so in `libhyq.{dylib,so}`); header dependency line; `make test-dqe`. |
| `CMakeLists.txt` | `dqe.c` in `hyq_shared`. |
| `alg/CMakeLists.txt` | `dqe.c` in `hyq_alg`; `test_dqe` and CTest `alg_dqe_kill_gate`. **Scope note:** the brief lists "`CMakeLists.txt`" for wiring `libhyq_alg`, and that library is defined in `alg/CMakeLists.txt`. The edit is wiring only (6 lines). |

How it was built:
1. A numpy prototype (scratch, not committed) emits exactly the op sequences of §3. It was used to check every anchor and gate before any C was written.
2. The C code was then checked against that prototype. The C notes reproduce the prototype's numbers to the printed digit (e.g. G2 `E6 = -1.6090`, `F = 0.8948`).

## Kill gates (reference oracle, `make test-dqe`: 146 passed, 0 failed)

**G1. Pass.**
- **Anchor 1** (ideal lowering filter, `H = -Z/2`, `A = X`):
  - Realised as a resolved narrow Gaussian: `w0 = 1`, `sigma = 0.2`, `S_max = 50`, `quad_order = 100`, which gives `kappa_- = 1` and `kappa_+ = 1e-17`.
  - All three §2.8 cases (`tau = 0.25, R = 1`; `tau = 1, R = 4`; `tau = pi^2/4, R = 1`) match under both splits.
  - Worst error is 2.2e-13 for F and 1.1e-13 for E (limit 1e-12).
  - The automatic `N_q` (22) aliases `kappa_+` up to 2e-3, so this anchor needs an explicit `quad_order` (see red-team item 4).
- **Anchor 2** (blueprint's GAUSS `w0 = 1`, `sigma = 0.4`, `S_max = 3`, `N_q = 2`, `tau = 1`, no drift):
  - F1 = 0.4703657384503570 and E1 = 0.0296342615496428, both within 1e-12 of the exact values.
  - The test also builds the 5-node Strang product of `exp(-i eta/2 G_j)` explicitly from 4x4 matrices; it agrees to 1e-12.
- **Mode B vs host Kraus iteration** (`rho -> W0 rho W0^+ + W1 rho W1^+`):
  - 18 cases: n = 1..3, random non-commuting H with a duplicate term to merge, both option sets (cycle / first qubit, weighted / flat, decay).
  - Worst density-matrix entry error is 4.6e-15.
- **O(tau^2) vs O(tau)** (n = 2 TFIM `Z0Z1 + 0.7 X0 + 0.6 X1 + 0.3 Z0`, `A = X0`, `trotter_steps_ds = 64`):
  - The reference is the exact `Tr_a exp(-i sqrt(tau) G_Q)` with `G_Q = [[0, K^+], [K, 0]]`.
  - STRANG halving ratios: 4.04, 4.13, 4.30 (>= 3.7).
  - FIRST halving ratios: 1.98, 1.99, 1.99.
  - Why: the first-order commutator `[G_j, G_k]` keeps the ancilla in `|0>`, an O(eta^2) error in the dominant branch. The Strang remainder flips the ancilla, so the reduced error is O(eta^4) = O(tau^2).
  - Engine parity of the Kraus check (`NATIVE_SV` / `PTM_PAULI` / `SUPEROP_2N`) is in G5 below.

**G2. Pass, with a non-default coupling pool (disclosed).**
- **The Hamiltonian is not stated in the blueprint.** `H = Z0Z1 + 0.7 X0 + 0.7 X1 + 0.2 Z0` reproduces `E = +-1.76491` (spectrum ±1.764907, ±0.961823).
- **Initial state:** the top eigenvector through `hyq_prep_amplitudes_new`.
- **With the pool `{Y0, Z1}`** (tau 1, R 6, N 8):
  - E6 = -1.6090, F_gs = 0.8948 (>= 0.80), closed 95.6% (>= 92%).
  - The unfiltered control (`K = A`, same ancillas and pool, no drift) ends at -0.1272: a margin of 1.4818 (>= 1.40).
- **With the blueprint defaults** (pool `{Z, X, Y}`, tau 1) the gate fails: E6 = -1.4708, F = 0.712, closed 91.7%.
  - Default-pool variants tried in the prototype (tau 2; gap_est 0.8) gave F = 0.69–0.72. The pool choice is what moves F here.
  - The test prints both rows.

**G3. Pass, with disclosed non-default settings for the two Mode A rows.**
- **XXZ triangle, Mode A.**
  - E0 = -1.60 is a doublet. The next level is -1.20, so the true gap is 0.40.
  - The blueprint's automatic `gap_est = 0.25 ||H||_1 = 1.2` is three times the real gap. The filter then cannot see the -1.2 -> -1.6 transition.
  - Defaults: E6 = -1.0686, F = 0.015 (fail).
  - With `gap_est = 0.4`, `tau = 2`, pool X0 Y0 X1 Y1 X2 Y2 (R 6, N 9): E6 = -1.5642, F_gs = 0.9692 (gate: F >= 0.85, E6 <= -1.48).
- **J1–J2 4Q, Mode A.**
  - This is an **open chain** (J1 = 0.5, J2 = 0.25, XX+YY+ZZ; 15 terms). The ring gives E0 = -3.5 and Néel E = -1.5, which do not match the blueprint; the open chain gives -3.00 and -1.00.
  - Defaults (tau 1): E6 = -2.1881, F = 0.552 (fail).
  - With tau 2 and the default pool (R 6, N 10): E6 = -2.5077, F_gs = 0.7419 (gate: E6 <= -2.45, F >= 0.70).
- **6Q ferromagnetic TFIM, Mode A**
  - Setup: `-sum Z Z - 0.5 sum X`, from `|010101>`, defaults, R 4, N 10.
  - Energies are monotone: 5.0000 -> 4.6469 -> 3.7029 -> 2.9514 -> 2.8328 (E0 = -5.522).
- **Mode B, frustration-free 3Q ferro Ising** (`-Z0Z1 - Z1Z2 - 0.5 sum Z`, strength 1, S 10, N 13, from `|101>`): E = -3.500000000000, which is exact.
  - The 4Q ferro (N 18) and the frustrated-triangle precool (N 23) exceed the 16-qubit oracle. They are in the engine tier (G5 below): 4Q reaches -5.000000000000 exactly, the triangle precools 72.3% (>= 70%).

**G4. Pass.**
- **Sampling** (20000 shots per clique on the reference oracle): -0.72012 ± 0.00999 vs exact -0.72576, which is 0.56 sigma.
  - `FLAG_EXACT` is clear when sampled and set when exact.
  - `problem_size = 4`, `quantum_size = 16`.
- **Budget:** `max_circuits = 2` gives `HYQ_E_BUDGET` after 2 checkpoints. The interim `report()` (`quantum_size = 8`) and the 2-point history stay valid.
- **Early stop:** `energy_tol` with `stall_rounds = 2` gives `converged = 1` after 3 checkpoints.
- **Schedules:** PROGRESSIVE, BATCH_ALL and FINAL_ONLY give bit-identical energies (`==`). FINAL_ONLY reports error 0.
- **Request inspection** through a spy backend:
  - All items are `HYQ_AVERAGES`; every tail has the circuit's width.
  - System observables never touch a bath bit.
  - The jump observable is exactly `+Z_{N-1}` on 4 checkpoints.
  - The 5 request ids are distinct and nonzero.
- **Anchor 2 jump rate:** equals F1 to 1e-12. The invariant subspace `{|1,0>, |0,1>}` forces this.

**G5. Split between r026a and r026b. Engine numbers below come from a scratch harness.**
- **Why split:** `_tools/check_boundaries.py` forbids `sim.h`, `gpu.h` and `compile.h` in `alg/` (tests included). The engine tier therefore cannot live in `alg/tests/test_dqe.c`.
- The blueprint labels G5 "(`r026a`/`r026b`)", and the r026b brief explicitly owns ZNE + ReadoutFix and GPU parity in `py/tests/test_dqe.py`. That is where the committed engine regression will land.
- Before splitting, I ran the same checks as a C harness against `libhyq` (`$S/dqe_engine_harness.c`, not committed). The fleet re-ran it; results are under "Fleet".
- **Noiseless parity** (Mode A, G2 config, R 6, N 8, 7 checkpoints, `measure_ancilla_jumps = 1`; Mode B S 6):

  | Engine | Mode A max error | Mode B max error |
  |---|---|---|
  | NATIVE_SV | 7.1e-15 | 2.2e-16 |
  | PTM_PAULI | 1.3e-13 | 3.8e-15 |
  | SUPEROP_2N | 3.0e-13 | 3.8e-15 |
  | DENSITY_MAT | 5.8e-13 | 1.3e-15 |

  `TRAJECTORIES` has no noiseless constructor, so it is checked on the noisy run.
- **Noisy Ourense** (`hardware_configs/ibmq-ourense-2019-09-29`, CP clip, the real compiler, SUPEROP_2N exact channel; G2 pool, R 3, N 5):
  - Cools from E_init 1.1221 to 0.1621. The noiseless value is -1.2357; the result stays above E0.
  - `TRAJECTORIES`, 4000 shots per clique: 0.1420 ± 0.0229, which is 0.88 sigma.
  - `ZNE(1,3,5)` Richardson: 0.1135, with `FLAG_MITIGATED`.
  - `ReadoutFix(n_sys = 2)`, 20000 shots: 0.1625 ± 0.0106, with `FLAG_MITIGATED`.
  - `ReadoutFix(n_sys)` with `measure_ancilla_jumps = 1` returns `HYQ_E_ARG`. That is the reason the default is 0 (Trap #42).
- **Ourense depth caveat:** this is a 5-qubit 2019 device. Each round is thousands of 2Q gates (6 Nq walks), so the noisy floor is high and ZNE helps little. The run shows cooling plus a bounded floor, not accuracy.

**G6. See "Fleet".**
- `-std=c99 -pedantic -Wall -Wextra -Werror` is clean under Apple clang and gcc.

**G7. Pass.**
- `check_boundaries.py` is clean and `links.py` reports 0 broken links.
- No banned words appear in any r026a file.
- The frozen-ABI diff is empty.

## Deviations and decisions (each is a blueprint gap or conflict, resolved as stated)

1. **The blueprint defaults miss G2 and G3.** I kept them verbatim in the header, since the header is the spec, and met the gates with disclosed options. The measured pattern:
   - `tau = 1` underperforms `tau = 2` in every case tried.
   - The automatic `gap_est = 0.25 ||H||_1` overestimates small gaps: the triangle's is 1.2 against a true 0.4.

   Recommendation for Carbon / Neon: either move the default `tau` to 2.0 and document that `gap_est` should be supplied, or restate G2/G3 as "with tuned pool / gap". This is a header-default change, which is outside my firewall.
2. **ERF automatic `a`.** §2.3 says `a = W_est`; §4.2 says `max(2 ||H||_1, 1.5 Delta)`. I used §4.2, the only form that guarantees `b < a`.
3. **`eta`.** §2.4 says `eta = sqrt(tau / m_G)`; §3.3 says `sqrt(tau) / m_G`. I used `sqrt(tau) / m_G`, the only choice for which `m_G` sub-steps compose to `exp(-i sqrt(tau) G)`.
4. **Anchor 2's 16th digit.** The blueprint quotes the circuit F1 as `…567`. The circuit gives `…570`, and the exact value is `…572`.
5. **Triangle E0 in §2.6.** It is quoted as -3.10 "unscaled", with floor -1.52, while G3 uses -1.60. The H as written has E0 = -1.60, and that is what is tested.
6. **The J1–J2 chain is open** (see G3).
7. **`converged`.** It is 1 only when the `energy_tol` plateau rule fires: `stall_rounds` consecutive checkpoints with `|E_k - E_{k-1}| <= energy_tol * max(1, |E_k|)`.
   - PROGRESSIVE stops there. BATCH_ALL applies the same rule after the fact. FINAL_ONLY never converges.
   - Finishing the schedule does not set it. `report()` before any feed returns `nvalues = 0`.
8. **Replies.** A reply that does not match the outstanding request is `HYQ_E_BACKEND` (Trap #20 / #31 table). A failed item propagates its status, and a non-finite payload is `HYQ_E_NUMERIC`. Failures are sticky.
   - `hyq_run` already screens id and status itself, so the test also feeds those replies to the algorithm directly.
9. **Size guard.** The whole schedule is estimated before anything is built. Over `2^26` gates it returns `HYQ_E_MEMORY`.
10. **Couplings** may contain an identity term, emitted as an ancilla-only rotation, but need at least one non-zero non-identity term.
11. **`reserved`** must be 0.
12. **`hyq_dqe_eval_round`** requires `nparams == 0`, because the signature has no theta. It passes `request_id` through unchanged.
13. **Manual `quad_order`** that violates Nyquist is accepted, because the caller owns that choice. Only the automatic `N_q > 512` is rejected (see item 4 below).

## §6.3 red-team answers

1. **Trotter floor.**
   - Cooling quality barely depends on `trotter_steps_ds`. On the G3 triangle, k_t = 1, 2, 4 give F = 0.9692, 0.9686, 0.9682 at 1x, 1.9x and 3.8x the gates.
   - The floor matters only for the G1 referee: with k_t = 1 or 8 the tau-halving ratio falls to about 2 (an O(tau eps_T) floor); k_t = 64 restores >= 4. The default of 1 is right for cooling.
2. **Signs.** Both splits reproduce Anchor 1 to 2e-13 and the exact `exp(-i sqrt(tau) G_Q)` at O(tau^2) / O(tau).
   - The RZ sandwich gives `cos(phi) X + sin(phi) Y`.
   - The FIRST walk's two `U^+` boundaries are correct: the time-ordered product carries `e^{+iH s_{+Nq}}` on the left.
3. **Multi-term `A` (L_A > 1).** With `A = X0 + Z0/2` (anticommuting), STRANG halving ratios are 4.15, 4.34, 4.85. The commuting case `X0 + X1/2` gives 4.02, 4.09, 4.21 (prototype). O(tau^2) survives in both, and the anticommuting case is now a C regression.
4. **Manual `quad_order`.** Accepted, as in decision 13. Anchor 1 needs an explicit `quad_order` above the automatic one.
5. **Rabi over-rotation.** A coupling coefficient of 1e300 builds (angles stay finite) and runs with a finite energy (C regression).
   - 2c overflow (1e308 + 1e308) is rejected (Trap #48).
   - Over-rotation past pi/2 is physics, not a fault. `tau` in [0.8, 2.5] stays below it for unit Paulis.
6. **N > 26.** 6Q J1–J2 Mode B has B = 27 terms, so S = 54 and N = 60.
   - It constructs, with checkpoint widths 6, 33 and 60.
   - On the 16-qubit oracle `hyq_run` returns the backend's `HYQ_E_UNSUPPORTED` at the N = 33 checkpoint, keeping the 1-point history.
   - `max_steps` caps N; `n + S > 62` is rejected (C regression).
7. **Mode B ripple: confirmed, and stronger than predicted.** Per-step energies on the triangle (B = 12) go uphill inside a sweep: -0.390 -> -0.342 at step 12.
   - The prototype also shows ripple *across* sweep boundaries. E at sweeps 1..5 is -0.342, -0.533, -0.527, -0.537, -0.527, and S = 24 precools 68.6% while S = 20 precools 72.3%.
   - So sweep-boundary checkpoints are **not** monotone on frustrated H. G3's "precool >= 70%" holds at S = 20, not at every S.
   - `cooling_decay = 1` damps it (71.3% at S = 24).
8. **PROGRESSIVE vs FINAL_ONLY.** Bit-identical E_final on exact backends (G4). PROGRESSIVE costs (K+1)x the requests of FINAL_ONLY. Request ids are mixed per request, so shot noise is independent across checkpoints (Trap #8).

## What was NOT tested here

- The committed engine regression (G5 parity, noisy, ZNE, ReadoutFix, GPU) is r026b `py/tests/test_dqe.py`. The engine numbers above are a pre-binding cross-check from a scratch harness.
- No QPU and no cloud provider.
- The Mode B gates wider than 16 qubits are not in the committed C test (harness only).
- Performance and op-count tables (§3.6) were not benchmarked.
- The prototype-only rows (red-team 1, 3-commuting, 7 across sweeps) are not C regressions.

## Fleet (G6)

The runs were made on HEAD `2ad6341` plus the uncommitted r026a files, checksum-verified identical on all three hosts. That tree is exactly what the `r026a(strike)` commit contains.

| Run | Host | Result |
|---|---|---|
| [20261228T105144Z-laptop-01-dqe1-laptop01](../../../../../runs/20261228T105144Z-laptop-01-dqe1-laptop01/CONTEXT.md) | laptop-01 (Ubuntu gcc, RTX 3050 Ti) | **pass**, details below |
| [20261228T105931Z-laptop-02-dqe2-laptop02](../../../../../runs/20261228T105931Z-laptop-02-dqe2-laptop02/CONTEXT.md) | laptop-02 (Apple clang) | **pass**, details below |
| [20261228T105148Z-local-dqe1-air](../../../../../runs/20261228T105148Z-local-dqe1-air/CONTEXT.md) | Air (Apple clang) | **pass**, details below |
| [20261228T105146Z-laptop-02-dqe1-laptop02](../../../../../runs/20261228T105146Z-laptop-02-dqe1-laptop02/CONTEXT.md) | laptop-02 | **fail**, kept as the honest record. My script set `ASAN_OPTIONS=detect_leaks=1`, and Apple clang's ASan aborts on that ("detect_leaks is not supported on this platform"). That was a script error, not a code fault; `dqe2` is the same run without the flag. |

**laptop-01 (`dqe1`)**
- `test_dqe` 146/0 in plain, ASan+UBSan+LSan and UBSan builds (gcc, `-std=c99 -pedantic -Werror`).
- Root `make test` passes, and the whole alg suite passes under `make -C alg test`.
- CMake/CTest `alg_dqe_kill_gate` passes.
- 9 `hyq_dqe_*` exports in both `libhyq.so` builds (Make and CMake).
- `check_boundaries.py` passes.
- Engine harness: 167/0, including the GPU rows.
- `compute-sanitizer --tool memcheck`: 0 errors, 0 bytes leaked.

**laptop-02 (`dqe2`)**
- `test_dqe` 146/0 in plain, ASan+UBSan and UBSan builds.
- Root `make test` and the alg suite pass.
- CTest passes, with 9 exports.
- Engine harness: 161/0 (no CUDA).
- Apple clang has no LSan on macOS. Leak coverage comes from laptop-01 LSan plus compute-sanitizer.

**Air (`dqe1`)**
- `test_dqe` 146/0 in plain and UBSan builds, and 146/0 under Guard Malloc (`libgmalloc`, `MALLOC_PROTECT_BEFORE=1`).
- Root `make test`, the alg suite, `check_boundaries.py` and `links.py` all pass.
- 9 exports; engine harness 161/0.

**GPU parity on laptop-01** (harness; Mode A N 8, 7 checkpoints / Mode B 3 checkpoints, against the reference oracle):

| GPU engine | Mode A max error | Mode B max error |
|---|---|---|
| SV | 2.8e-13 | 1.1e-16 |
| PTM | 1.2e-13 | 4.1e-15 |
| SO | 3.1e-13 | 4.0e-15 |

There is no GPU DENSITY_MAT engine. On this host, the CPU NATIVE_SV error is 0.

Each run folder has a `step-logs.md` with the unfiltered step output, including every measured `note:` line.

## Re-strike 1: answers to the Polemos audit `5461261` (`fail: 0 BLOCKER, 2 MEDIUM, 3 NIT`)

All five findings are fixed as the audit asked. No header changed: `include/hyq/dqe.h` and `HYQ_ABI = 3` are untouched, so the r026b bindings need nothing. Diff: `alg/src/dqe.c` +39/−14, `alg/tests/test_dqe.c` +181 (26 new checks, 146 → 172), `Makefile` 1 token.

| Finding | Fix in `alg/src/dqe.c` | Regression in `t_polemos` |
|---|---|---|
| MEDIUM-01 (1): no `backend->abi` check | `hyq_dqe_eval_round` returns `HYQ_E_ARG` when `backend->abi != HYQ_ABI`, before any request. | abi 2 and abi 4 → `HYQ_E_ARG`, 0 requests issued. |
| MEDIUM-01 (2): cooled circuit not validated | New `dq_cooled_ok`, run before planning: a non-finite constant angle → `HYQ_E_NUMERIC` (Trap #48); any other defect → the `hyq_owned_circuit_new` validator's `HYQ_E_ARG` (Trap #19). | 7 malformed circuits (NaN, −inf, qubit 99, param slot with `nparams` 0, Pauli mask bit 5 on 3 qubits, CX with control = target, gate 99) are each rejected with 0 requests; the valid control issues exactly 1. |
| MEDIUM-01 (3): `cost.seconds` NaN / negative accepted | `dq_reply_ok` requires `isfinite(cost.seconds) && cost.seconds >= 0`. It is shared by `eval_round` and `feed`, so both paths now refuse it. | NaN and −5: `eval_round` → `HYQ_E_BACKEND`; `hyq_run` → `HYQ_E_BACKEND`; feeding the same reply directly → sticky `HYQ_E_BACKEND`. |
| MEDIUM-02: dimensional `\|s\| < 1e-12` sinc guard; `sig*sig` overflow | `dq_fval` is replaced by `dq_wval`, which returns the weight `ds·f(s)` from dimensionless products only: `z = σs`, `u = ½(a−b)s` with the guard `\|u\| < 1e-8 → 1 − u²/6`, `σ·ds`, `½(a−b)·ds`, and `(½a + ½b)·s`. The separate `re *= ds` step is gone. | 1Q `H = −(α/2)Z`, `A = X`, from \|1⟩, drift 0, ERF and GAUSSIAN: `<Z>` after one round is unchanged to ≤ 2.6e-15 for α ∈ {1e-100, 1e-6, 1e6, 1e12, 1e13, 1e14, 1e100, 1e156}. |
| MEDIUM-02: drift-step guard applied without drift | `drift_steps` is computed and guarded only when `coherent_drift = 1`; the guard is `!(steps <= INT32_MAX)`, so NaN is caught too. | drift 0 with τ/ds = 4e10 now builds (< 200 ops); drift 1 with the same settings is still `HYQ_E_MEMORY`. |
| NIT-01: `BATCH_ALL` converged stays set | For the one-batch schedules, `converged = tol > 0 && hits >= stall` after the batch, i.e. the run of plateau hits that ends at the reported checkpoint. PROGRESSIVE is unchanged (it stops at the first plateau). | A spy backend scripts the checkpoint energies. Plateau then uphill → `converged 0` (was 1). Plateau at the tail → `converged 1`. |
| NIT-02: `-0.0` signbit kept | `dq_bind_init` maps `shift == 0.0` to `+0.0` for every angle slot, bound or constant. | Bound `θ = −0.0` with `shift −0.0`, and a constant `RZ(−0.0)`: both built ops have `signbit 0`. |
| NIT-03: `dqe.h` not a `header_check.stamp` prerequisite | Added to the `Makefile` rule. | The rule's recipe is silent (`@`), so it was checked with make's what-if flag, which never touches the frozen header. With the stamp fresh, `make -q -W include/hyq/dqe.h build/header_check.stamp` gives rc 1 (out of date: the check reruns); the same command with the pre-fix `Makefile` gives rc 0. |

**Scale invariance with drift on.** `coherent_drift = 1` adds `exp(−iαHτ)` with τ fixed, which depends on α by definition. With drift on:

- **α ≤ 1e6:** results match to ≤ 5e-12 (checked at 1e-10). The extra error is the rounding accumulated over about α·τ/ds drift Trotter steps.
- **α ≥ 1e12:** the run needs more than 2^31 drift steps and correctly fails loudly with `HYQ_E_MEMORY`, never a silent result. The test asserts this.

**The new tests catch the original bugs.** I compiled `test_dqe.c` against the pre-fix `dqe.c` (`git show 00aabc3:alg/src/dqe.c`):

- **Old code as committed:** 152 passed, 20 failed. Every new regression fails.
- **Old code with only the drift guard fixed** (so the spurious `HYQ_E_MEMORY` no longer hides the rest):
  - The ERF sinc corruption shows up as a 0.946 error in `<Z>`.
  - The `σ²` overflow shows up as `rc −3` at α = 1e156.

**Bit-level effect on existing values.** The weights are now computed by a different but algebraically identical formula. All 146 earlier checks still pass at their original tolerances, and the r026b C == Python parity is unaffected because it compares one library with itself. The G2 / G3 notes are unchanged in the printed digits: G2 E6 −1.6090, triangle −1.5642, J1–J2 −2.5077.

**Audit §5 blueprint errata E1–E9.** These are for r026c Wave 2 and need no r026a code change. E8 (the dimensionless sinc guard) is the formula now implemented.

### Re-strike fleet

Tree: HEAD `5461261` plus the re-strike files, checksum-verified identical on all three hosts. Each run folder has a `step-logs.md` with the unfiltered output.

| Run | Host | Result |
|---|---|---|
| [20261228T115034Z-laptop-01-dqe3-restrike-laptop01](../../../../../runs/20261228T115034Z-laptop-01-dqe3-restrike-laptop01/CONTEXT.md) | laptop-01 (Ubuntu gcc, RTX 3050 Ti) | **pass**. `test_dqe` 172/0 in plain, ASan+UBSan+LSan (`detect_leaks=1`) and UBSan builds. CTest `alg_dqe_kill_gate` passes, 9 exports. Root `make test` and the alg suite pass. Engine harness 167/0. `compute-sanitizer` memcheck: 0 errors, 0 bytes leaked. |
| [20261228T115037Z-laptop-02-dqe3-restrike-laptop02](../../../../../runs/20261228T115037Z-laptop-02-dqe3-restrike-laptop02/CONTEXT.md) | laptop-02 (Apple clang) | **pass**. `test_dqe` 172/0 in plain, ASan+UBSan and UBSan builds. CTest passes, 9 exports. Root and alg suites pass. Engine harness 161/0. |
| [20261228T115043Z-local-dqe3-restrike-air](../../../../../runs/20261228T115043Z-local-dqe3-restrike-air/CONTEXT.md) | Air (Apple clang) | **pass**. `test_dqe` 172/0 in plain and UBSan builds and under Guard Malloc. Root `make test` (fresh header-check stamp) and the alg suite pass. Boundaries and links clean. 9 exports. Engine harness 161/0. |

The r026b runs on the same tree (`pydqe2`, all three hosts) exercise the fixed library from Python, GPU included; see r026b's strike report.
