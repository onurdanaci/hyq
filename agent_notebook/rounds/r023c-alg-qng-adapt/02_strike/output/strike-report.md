# r023c strike report: QNG, McLachlan VarQITE, shadow-pool ADAPT-VQE

Striker: Claude Opus (Hitman). Code commits: `aafb973` (implementation), `406959c` (gcc 11 `-Werror` portability; the fleet runs on this commit). Auditor: Carbon (cold). No agent audits its own strike.

## Delivered (owned files only)

| File | Lines | What |
|---|---|---|
| `include/hyq/adaptive.h` | 142 | Additive ABI header (includes core.h, opt.h, shadows.h, primitives.h). It carries the brief's enums, option structs and signatures, plus `HYQ_ADAPT_INNER_*` and a conventions block documenting the lowering, metric, step, stopping and report semantics. |
| `alg/src/qng_varqite.c` | 763 | Untied Pauli-rotation lowering, parameter-shift gradient, metrics (DIAG / BLOCK_DIAG / FULL), PSD solve, QNG / VarQITE state machine, `hyq_qng_trajectory`. |
| `alg/src/shadow_adapt.c` | 491 | Commutators C_k, shadow or exact screening, tied PAULI_ROT appends, embedded `hyq_vqe` / `hyq_qng` inner loop, `hyq_shadow_adapt_circuit`, `hyq_shadow_adapt_history`. |
| `alg/src/adaptive_internal.h` | 11 | `hyq__qng_last`: a test hook giving read-only access to the last metric and gradient. Not part of any public header. |
| `py/hyq/adaptive.py` | 251 | `QNG`, `VarQITE`, `ShadowAdapt` (`.trajectory()`, `.history()`, `.circuit()`). Import-time struct_size checks; strict options (Trap #47 / #38). |
| `alg/tests/test_adaptive.c` | 969 | C kill gate (233 checks). |
| `py/tests/test_adaptive.py` | 609 | Python kill gate (88 checks; 89 on a CUDA build). |

**Oracles.** Both test files use the same kind of oracle, independent of `alg/src`:
- a complex statevector written from the core.h gate matrices;
- exact slot tangents U_{>i}(∂G_i/∂a_j)U_{<i}|0⟩ from analytic matrix derivatives, with no finite differences and no lowering;
- the slot-space Fubini-Study metric g̃_uv = Re[⟨T_u|T_v⟩ − ⟨T_u|ψ⟩⟨ψ|T_v⟩], which is gauge invariant;
- RK4 imaginary-time integration on the dense H;
- JW operators built from Pauli algebra and checked against the canonical anticommutation relations.

**Build registration** covers all 4 build files:
- root Makefile: `UNIFIED_C_SRCS`, per-object header dependencies, `header_check.stamp`, and a `test-adaptive` target;
- `alg/Makefile`: `ALG_SRC`, `test-adaptive` / `-asan` / `-ubsan`, the aggregates, and `clean`;
- `alg/CMakeLists.txt`: sources plus `alg_adaptive_kill_gate`;
- root `CMakeLists.txt`: `hyq_shared`.

`py/hyq/__init__.py` re-exports `QNG`, `VarQITE`, `ShadowAdapt` and `adaptive`.

**Untouched:** frozen headers and `_abi.py` (HYQ_ABI stays 3), and every r023b file, which is still under audit. ex_internal.h helpers are linked, not edited. The domain-word firewall grep over all 7 files finds nothing.

## Kill gates (measured)

### 1. Exact gradient and metric identity (C and Python)

**Test circuits:**
- **C1**, FULL: 3 qubits, P = 4. Tied parameters; scales −0.5 and 2.3; non-zero shifts; U3 with three parameterized slots; two PRX, one with a constant angle; PAULI_ROT X0·Y2; RZZ; constant RX; SX.
- **C2**, DIAG / BLOCK_DIAG: 3 qubits, P = 5. The same features without PRX. PRX has a tied slot spread over two RZ occurrences, so the slot-space DIAG oracle does not apply to it.

**H:** 3 qubits with X, Y and Z terms, a Y0·X2 term and an identity offset, so states are complex.

**C results:**

| Check | Worst \|diff\| | Required |
|---|---|---|
| Metric, all of FULL (ADJOINT / DSWAP / SWAP_TEST), DIAG (ADJOINT / SWAP_TEST), BLOCK_DIAG | ≤ 2.0e-15 | < 1e-11 |
| Gradient | ≤ 6.9e-16 | < 1e-11 |
| One QNG step vs the oracle solve, λ ∈ {1, 0.05, 0.01} | < 1e-10 | |
| E(θ₁) and trajectory E₀ | < 1e-11 | |

**Python:** the same step identity has a worst \|diff\| of 1.6e-15.

**g₀₀(RZ(θ)|0⟩):** exactly 0 (< 1e-15) for every metric kind, and θ₀ stays frozen with no NaN.

**Sampled paths** (400 000 shots; QWC ⟨H⟩, BLOCK_DIAG basis tails, ADJOINT COUNTS key 0, DSWAP COUNTS parity, SWAP_TEST ⟨Z_anc⟩): metric within 3e-3 and gradient within 6e-3 of the oracle. The EXACT flag is clear.

### 2. McLachlan VarQITE trajectory; QNG vs gradient descent

**Setup:** 2 qubits; H = 0.5(XX+YY) + 0.3 ZZ + 0.4 X1 − 0.6 Z0 + 0.1; ry_cz ansatz with 6 parameters (expressive over real states); FULL metric, λ = 1e-8.

**State tracking:** the worst infidelity against exact normalized e^{−τH}|ψ₀⟩ at τ ∈ {0.25, 0.5, 1.0, 1.5} is 4.1e-6 at dτ = 0.01. The requirement is < 1e-3.

**Energy tracking:** max |E − E_exact| over τ ≤ 1.5:

| dτ | Error |
|---|---|
| 0.01 | 2.47e-3 |
| 0.005 | 1.23e-3 |
| 0.0025 | 6.2e-4 |

The ratios are 2.00 and 2.00, so the error is pure first-order Euler (see D1). The trajectory is monotone at every dτ.

**QNG (BLOCK_DIAG) vs gradient descent:**
- **Metric:** circuits to reach a ground error below 1e-5, counting 1 + 2U energy circuits per iteration, plus the 3 layer items for QNG.
- **Step size:** each method uses its best η on the same √2 grid from 0.025 to 1.6.
- **Gradient descent** is the same object with λ = 1e8 and step η·λ, so Δθ = −η∇E(1 + O(1e-8)).

| Ansatz | GD iterations | QNG iterations | Circuit ratio |
|---|---|---|---|
| Heterogeneous scales [2.3, −0.5, 1, 0.4, 3, −0.25] (gated, ≥ 3×) | 90 | 8 | **9.14** |
| 2Q RY/RZ HEA, unscaled (reported) | 36 | 19 | 1.53 |
| Uniform real RY (reported) | 6 | 7 | 0.70 |

See D2 for why the gate uses the scaled ansatz.

**enforce_monotonic:** at η = 1.6 the run oscillates without it (control). With it, and up to 12 halving backtracks, it descends monotonically over 40 steps.

### 3. Shadow-pool ADAPT-VQE (C and Python)

**Problem:** 4-mode (n_modes = 4) JW Hamiltonian with on-site ε_p, six hoppings and four n_p·n_q couplings. The JW encoding is checked against the canonical anticommutation relations.

**Pool (20 operators):**

| Group | Count | Generators | Terms each |
|---|---|---|---|
| Single excitations | 6 | i(a_p†a_q − h.c.) | 2 commuting terms |
| Pair excitations | 3 | i(a_p†a_q†a_r a_s − h.c.) | 8 commuting terms |
| Symmetry-breaking | 11 | Y_q, X_q, Y_q·Y_{q+1} | 1 |

**Reference:** the 1-particle sector state |0001⟩.

**Exact screening** (`use_exact_gradients = 1`):

| Inner optimizer | Operators | Error vs dense sector ground |
|---|---|---|
| COBYLA | 3 | 2.2e-13 |
| CMA-ES | 3 | −1.3e-15 |
| QNG | 3 | 2.4e-14 |
| SPSA (only has to improve) | — | 1.7e-7 |

- Only number-conserving operators are chosen. The run stops on grad_tol; the history ends with the stopping screening.
- The first screening's max |g| equals the oracle max_k |Im⟨A_kψ|Hψ⟩| to within 1e-12.
- The report energy equals the oracle energy of the returned circuit to within 1e-10.

**Shadow screening** (S = 1500, mom_k = 5, max_ops = 4, seeds 1–3):
- **Requests:** exactly 1 HYQ_COUNTS request of 1500 settings per macro-step, counted by a wrapping backend. Shadow replies never carry HYQ_FLAG_EXACT. Settings differ between consecutive macro-steps (Trap #8, checked through tail-id signatures).
- **Choices:** every choice made while the state is off the ground (screening-state error > 1e-9) is a single excitation, the only operators with true non-zero gradients. After the ground is reached, the 4th choice is noise-limited (see D4).
- **Final error:** 1.1e-13 to 2.1e-13.
- **Random control:** the median of 15 equal-depth random-pool runs is 0.85 to 1.14, a margin far above 10×.

**Fully sampled run** (shadow screening plus 20 000-shot inner VQE): no EXACT flag anywhere; error < 0.05.

**Readout inverse** (ro_u / ro_d): sets HYQ_FLAG_MITIGATED (Python).

**2-particle sector (reported):** exact ADAPT reaches 1.05e-12 with 6 operators (D4).

### 4. Build, sanitizers, GPU, firewall

**Fleet results on `406959c`:**

| Host / leg | Result | Run record |
|---|---|---|
| Air (macOS, clang 15): C kill gate at O2 and UBSan; Guard Malloc + MallocScribble on the UBSan binary | 233/0 (all three) | `runs/20261225T231232Z-local-adaptive-air` |
| Air: Python 3.9.6 / 3.12.0 / 3.13 | 88/0 on each | same |
| Air: py_bindings, test_excited, test_shadows, test_primitives | 149 / 153 / 151 / 141, 0 failures | same |
| Air: full CMake Release + ctest | 21/21, incl. `alg_adaptive_kill_gate` | same |
| Air: boundaries, links | clean, 0 broken | same |
| laptop-01 (Ubuntu 22.04, gcc 11.4, CUDA 12.4 sm_86): C at O2, UBSan, gcc ASan+UBSan+LSan | 233/0 (all three) | `runs/20261225T231105Z-laptop-01-adaptive-laptop01` |
| laptop-01: Python 3.10 on the CUDA build, incl. GPU parity (QNG FULL / BLOCK_DIAG step, VarQITE, exact ADAPT with inner QNG, GpuNoiselessSim vs NoiselessSim) | 90/0, worst \|d\| 4.3e-15 | same |
| laptop-01: neighbouring suites; ctest `-R adaptive` | pass | same |
| laptop-01: Python against an ASan+UBSan libhyq (LD_PRELOAD libasan) | 88/0, no sanitizer report | `runs/20261225T231338Z-laptop-01-adaptive-pyasan-laptop01` |
| laptop-02 (macOS arm64, Apple clang): C at O2, UBSan, ASan+UBSan; py 3.12; neighbouring suites; boundaries; links | 233/0 (all three); 88/0; 153 / 151 / 141, 0 failures | `runs/20261226T080010Z-laptop-02-adaptive-laptop02` (on 79bea4c; r023c code unchanged since 406959c) |
| laptop-02: Python against an ASan+UBSan libhyq (DYLD_INSERT_LIBRARIES, non-SIP uv CPython 3.12.16) | 88/0, no sanitizer report | `runs/20261226T080120Z-laptop-02-adaptive-pyasan-laptop02` |

**History:** `runs/20261225T230819Z-laptop-01-adaptive-laptop01` (fail, on `aafb973`). gcc 11 rejected two `x * y ? a : b` allocation sizes (`-Werror=int-in-bool-context`, which the Air's clang accepts) and a misleading-indentation line in the test oracle. These were fixed in `406959c`; nothing else changed. I now compile with gcc `-Werror` at -O0 to -O3 on laptop-01 before pushing new C.

**Firewall and boundaries:** the domain-word grep over all 7 owned files finds nothing. `check_boundaries.py` passes on both hosts. On laptop-01, `links.py` reports only the known Air-absolute `blueprint.md` image (env-only, see the r023b strike report F2).

### Mutation testing: 23 of 24 killed

Killed (C and/or Python):
- **Gradient:** shift π/4; factor 1/2 dropped; chain-rule scale dropped.
- **Metric:** DIAG fidelity shift π/2; FULL 4-shift sign; BLOCK covariance without ⟨P_a⟩⟨P_b⟩; BLOCK prefix missing the previous layer; metric chain rule with one scale.
- **Step:** VarQITE α = dτ; monotone guard disabled; backtracking that never halves; grad_tol stop ignored.
- **Fidelities and lowering:** ADJOINT COUNTS reading key 1; DSWAP ZZ sign; PRX lowering sign; sampled BLOCK Z mask.
- **ADAPT:** commutator phase sign dropped; commutator keeping commuting pairs; pool coefficients ignored; shadow seed not keyed per step; readout inverse dropped; screening energy reported as the final energy; non-commuting pool accepted.

**Survived: `clip_psd` removed.** Exact metrics are PSD up to roundoff, so clipping is a no-op on every gated path. It only acts on noisy sampled metrics with λ below the noise; see NOT tested.

## Deviations and design decisions

1. **D1 How "within 1e-3" is read.** I read the brief's "tracks exact normalized e^{−τH}|ψ₀⟩ within < 1e-3" as a statement about the state, and gate infidelity < 1e-3 (measured 4.1e-6). McLachlan's step rule α = Δτ/2 (header, brief) is explicit Euler, so the energy error is O(dτ):
   - 2.5e-3 at dτ = 0.01 (gated < 3e-3);
   - an exact factor-2 reduction per halving (gated 1.8–2.2);
   - 6.2e-4 < 1e-3 at dτ = 0.0025 (gated).

   A higher-order integrator would need more than one request per step and break the header's one-request-per-iteration contract. That is left to Neon.
2. **D2 QNG vs GD and parameter scaling.** QNG's advantage is reparametrization invariance. On uniform real RY ansätze the FS metric is exactly ¼·I, because ⟨Y⟩ = 0 on real states, so QNG is GD with a rescaled step and gains nothing (0.70×). On a 2Q HEA it gains 1.53×. The ≥ 3× gate is run on a heterogeneously scaled ansatz (9.14×) and all three numbers are reported. Both methods get the same step grid and the best η.
3. **D3 Lowering and metric bookkeeping.**
   - Every active slot (param ≥ 0, scale ≠ 0) becomes one occurrence u with θ̃_u = s_u θ_p + b_u.
   - PRX's a1 gives two occurrences with signs −1 and +1. U3's slots map one-to-one, in time order a2, a0, a1.
   - Constant angles stay as constant ops; they still occupy ASAP time.
   - BLOCK_DIAG layers are ASAP layers over the lowered ops, so ops in a layer act on disjoint qubits. The prefix circuit is the ops with time < t, a valid reordering. In sampled mode each layer is one QWC item in its own basis tail.
4. **D4 ADAPT stopping and shadow noise.**
   - The stop rule uses |g_{k*}|, where k* excludes k_prev unless allow_repeat_adjacent or pool_size = 1 (brief). History max_grads is max over all k.
   - With S = 1500, the estimates of truly zero gradients reach 0.1–0.27, so shadow screening cannot stop on a small grad_tol. It runs to max_ops, and the extra choices made after convergence are harmless noise.
   - For the same reason, in the 2-particle sector shadow screening picks symmetry-breaking operators once the true gradients fall below about 0.05, ending at a 2.1e-2 error. The gate uses the 1-particle sector. The 2-particle sector is reported in exact mode (6 operators, 1e-12).
5. **D5 Reported ADAPT energy.** E_final and the stopping-history energy are the last inner-optimizer energy. The screened estimate is used only before anything is appended. A first draft reported the shadow estimate; this was found by the oracle cross-check and fixed (also a mutant).
6. **D6 Inner QNG inside ADAPT.** It uses BLOCK_DIAG with `enforce_monotonic = 1` and 8 backtracks. inner_max_evals is max_steps and inner_rhobeg is the step size (documented in the header). A first version without the guard let the energy rise in the 2-particle sector.
7. **D7 Pool restrictions.**
   - Pool terms must commute pairwise, must not be the identity, and need finite non-zero coefficients; otherwise the constructor returns NULL.
   - C_k coefficients are checked with `isfinite(2·c)` (Trap #48).
   - An exactly vanishing C_k is stored as 0·I and is never chosen (tested).
8. **D8 Overlap-mode limits** for DIAG / FULL fidelities (the constructor returns NULL otherwise):

   | Mode | Exact | Sampled |
   |---|---|---|
   | ADJOINT | 2^n projector, n ≤ 12 | COUNTS key 0 |
   | DESTRUCTIVE_SWAP | 4^n observable, n ≤ 6 | COUNTS parity, n ≤ 31 |
   | SWAP_TEST | ⟨Z_anc⟩, 2n+1 ≤ 62 | ⟨Z_anc⟩, 2n+1 ≤ 62 |

9. **D9 Fidelity helpers.** The ADJOINT concatenation and the overlap observables are re-implemented in qng_varqite.c rather than shared with vqd.c, so that r023b files stay untouched while Carbon audits them. Only the existing `hyq__ex_*` helpers (⟨H⟩ plan, tails, Pauli product) are linked.
10. **D10 Test hook.** `hyq__qng_last` (alg/src/adaptive_internal.h) is exported from libhyq in the same way as `hyq__ex_*` / `qk_internal.h`. It is not in a public header and the Python wrappers do not use it.

## NOT tested

- **clip_psd effect:** with noisy sampled metrics at small λ (the surviving mutant). No deterministic noisy-metric case was built.
- **Noisy / mitigated backends:** no NoisySim, ZNE or readout-fix composition with QNG / VarQITE / ADAPT apart from the shadow readout inverse; no real QPU.
- **Scale:** QNG / VarQITE beyond 3 qubits; ADAPT beyond 4 qubits or 20 pool operators. The memory bound O(M|H| + S n) is reasoned, not measured.
- **Inner optimizers:** SPSA in ADAPT was checked only to improve (1.7e-7).
- **VarQITE with sampled metrics:** not tested.
- **GPU:** the parity check covers exact modes only.
- **Concurrency:** no concurrent use of one algorithm object.

## Reproduce

```
make test-adaptive                  # C kill gate + Python kill gate
make -C alg test-adaptive-ubsan     # Air (Trap #23: no ASan)
make -C alg test-adaptive-asan      # laptops
```

## 8. Re-Strike #1 (answers Carbon FAIL `b990bf1`; code `69ed62c`)

### Findings and fixes

| Finding | Fix (owned files only) | Regression (`alg/tests/test_adaptive.c` `test_restrike1`) |
|---|---|---|
| BLOCKER-01: U == 0 and H = c0·I build zero items, and `feed` takes `rep->results + 0` on NULL | `qn_build` allocates ≥ 1 item and ≥ 1 theta slot. `qn_feed` reads a static zero `hyq_result` when `rep->nitems == 0`, so an empty reply is never offset | U == 0 with H = 0.75·I for metric modes 1–3 and VarQITE, through a scripted backend that answers empty replies with `results = NULL`. Old code: UBSan "applying zero offset to null pointer" abort |
| BLOCKER-02: Trap #48 — pool coefficient 2c overflows, and inner/shadow bound angles go non-finite | Construction refuses `!isfinite(2c)`. New `sa_req_finite` checks every forwarded collector/inner item (circuit + tail) with `hyq__ex_angles_finite`; on failure it sets `*out = NULL` and returns HYQ_E_NUMERIC | Pool 1.5e308 refused. Pool 5e307·Y with sampled inner shots (1000) and rhobeg 4: COBYLA → HYQ_E_NUMERIC; SPSA → HYQ_E_NUMERIC or an all-finite OK |
| BLOCKER-03: COUNTS overlap replies used unvalidated (Traps #19 / #31) | `qn_overlap_value` validates the whole reply first: nbits = 2nq for the swap test (nq otherwise), nkeys > 0, non-NULL arrays, key < 2^nbits, strictly ascending keys, count ≥ 1, overflow-safe total == shots. Any violation, or a negative DSWAP parity, → HYQ_E_BACKEND | COUNTS cmodes 1–5 (key out of range, zero count, total ≠ shots, descending keys, empty) for overlap modes 1 and 2 → HYQ_E_BACKEND; cmode 0 (valid) → OK |
| MEDIUM-01: clip_psd had no discriminating test | Scripted metric [[0.1, 0.2], [0.2, 0.1]] (indefinite), grad (0.3, −0.1), λ = 0.05, η = 0.1, FULL and SWAP_TEST: clip_psd 0 and 1 give the two hand-computed steps | Kills the mutant that survived Strike 1 |
| NB-01 | `report` gives NaN energy before the first feed | Checked |
| NB-02 | `adaptive.h` trajectory lifetime: "valid until the next feed or destroy: the array grows by realloc" | Doc only |

Header edits are confined to my own `include/hyq/adaptive.h` (trajectory lifetime; pool contract "non-identity terms, each coefficient c != 0 with 2c finite"). HYQ_ABI stays 3; no frozen header was touched.

### Evidence

- **Old code fails the new tests:** 13 failures plain, plus the UBSan abort for BLOCKER-01.
- **Mutation score:** 24/24 killed, up from 23/24.
- **gcc 11 `-Werror`:** clean at -O0 to -O3 on laptop-01.

| Host | Result | Record |
|---|---|---|
| laptop-01 (CUDA sm_86): C ×3 (plain, UBSan, ASan+UBSan+LSan), GPU parity, Python, ctest | 264/0 ×3; GPU parity worst 4.27e-15; py 90/0 | `runs/20261226T092136Z-laptop-01-adaptive-rs1-laptop01` |
| laptop-01: Python against an ASan+UBSan libhyq | 88/0, no sanitizer report | `runs/20261226T092354Z-laptop-01-adaptive-rs1-pyasan-laptop01` |
| Air: C (plain, UBSan, Guard Malloc), Python ×3 interpreters, ctest, links | 264/0; py 88/0 ×3; ctest 21/21; links 0 broken | `runs/20261226T092454Z-local-adaptive-rs1-air` |
| laptop-02 (macOS arm64): C ×3 (plain, UBSan, ASan+UBSan), Python, neighbouring suites; Python against an ASan+UBSan libhyq | 264/0 ×3; py 88/0; ASan py 88/0, no sanitizer report | `runs/20261226T125406Z-laptop-02-adaptive-rs1-laptop02`, `runs/20261226T125453Z-laptop-02-adaptive-rs1-pyasan-laptop02` (on 7b3ec3e) |
