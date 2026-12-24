# r016 · 02_strike — strike report (Claude Opus Hitman)

- **Brief:** [01_brief/output/brief.md](../../01_brief/output/brief.md)
- **Scope:** additive `include/hyq/qaoa.h` (includes `core.h` and `opt.h` only), `alg/src/qaoa.c`, `alg/tests/test_qaoa.c`, alg and root build wiring, the Python `QAOA` / `qaoa_eval_cost` wrapper, and `py/tests/test_qaoa.py`.
- **Frozen surfaces:** zero diff to the frozen HYQ_ABI = 3 headers, to `py/hyq/_abi.py` (still 30/30 structs) and to the existing core/compile/sim/opt/cal sources.

## 1. What was built

| File | Lines | Content |
|---|---|---|
| `include/hyq/qaoa.h` | 49 | `HYQ_QAOA_MIXER_X` = 1, `HYQ_QAOA_MIXER_XY_RING` = 2, `HYQ_QAOA_MAX_DEPTH` = 65536, `hyq_qaoa_options`, `options_init` / `new` / `eval_cost`. C99 and C++17 header check passes. |
| `alg/src/qaoa.c` | ~455 | Merge and validate the cost; lower the circuit; content-hash its id; run the optimizer loop, the final evaluation and the `HYQ_COUNTS` decode; validate replies (Traps #19 / #20 / #31 / #35 / #39). |
| `alg/tests/test_qaoa.c` | ~580 | 583 checks: brief §4 gates 1–3, validation, malformed replies, optimizer failures, replay. |
| `py/hyq/algorithms.py`, `__init__.py` | +95 | `QAOA`, `qaoa_eval_cost`, `HyqQaoaOptions` (layout checked at import against the C `struct_size`), `QAOA.unpack(report)`. |
| `py/tests/test_qaoa.py` | ~165 | 43 checks: validation, M₈, exact cover (XY), replay, Trap #38. |
| `alg/Makefile`, `alg/CMakeLists.txt`, root `Makefile` / `CMakeLists.txt` | small | `qaoa.c` added to `libhyq` and `hyq_alg`; `test-qaoa` / `test-qaoa-asan` targets, root `make test-qaoa` (C + Python); `qaoa.h` added to the header check; ctest `alg_qaoa_kill_gate`. |

**Lowering, as in brief §2.**
- **Identity part:** the identity coefficient is kept apart as a classical constant `e_const` and added once. Duplicate z masks are merged; merged terms that sum to exactly zero are dropped.
- **Initial state:** `H` on every qubit for MIXER_X; `X` on each set bit of `init_bitstring` for XY_RING.
- **Cost layer, angle 2cγ_l:** `RZ` for weight-1 terms, `RZZ` for weight-2. Weight ≥ 3: a CX ladder into the highest bit, then `RZ`, then the ladder reversed.
- **Mixer, MIXER_X:** `RX(2β_l)` on every qubit.
- **Mixer, XY_RING:** for each ring bond, even q first then odd q (n = 2 has the single bond (0,1)), `PAULI_ROT(XX)` then `PAULI_ROT(YY)`, both at angle β_l. Because XX and YY commute, this is exactly exp(−iβ_l(XX+YY)/2).
- **Measurement:** one `HYQ_AVERAGES` item per optimizer point.
- **Final evaluation:** at `opt->best`, reusing a bitwise-matching point from the last batch when possible. If `final_sample_shots > 0`, it also carries a `HYQ_COUNTS` item. The decode picks the minimum `hyq_qaoa_eval_cost` (computed on the caller's original terms, so `values[2]` matches `hyq_qaoa_eval_cost` bitwise); ties go to the larger count, then the smaller key.

## 2. Kill gates (records `runs/20261224T150803Z-*-strike-*`)

| Gate | laptop-01: GCC 11.4 + OpenMP, ASan+UBSan+LSan | laptop-02: Apple clang 21, ASan+UBSan | Air: Apple clang 15, UBSan |
|---|---|---|---|
| test_qaoa (plain / sanitized) | 583/0 · 583/0 | 583/0 · 583/0 | 583/0 · 583/0 |
| test_qaoa.py | 43/0 | 43/0 | 43/0 |
| §4.1 M₈ ratio, p = 2 / p = 3 (≥ 0.88) | 0.9473 / 0.9859 | 0.9473 / 0.9859 | 0.9473 / 0.9859 |
| §4.1 optimal cut decoded (C = C_min = −9.6) | yes / yes | yes / yes | yes / yes |
| §4.2 exact cover p = 3, X / XY_RING: z* = 75, C = 0.0 | yes / yes | yes / yes | yes / yes |
| §4.3 1Q..4Q statevector parity (amplitudes / energy) | 1.08e-15 / 4.22e-15 | 1.19e-15 / 2.44e-15 | 1.19e-15 / 2.44e-15 |
| §4.3 XY_RING Hamming leakage, n = 2, 3, 4, 8 (< 1e-14) | 2.52e-32 | 2.22e-32 | 2.22e-32 |
| Existing alg suites, plain + sanitized (vqls 4778, vqe+skqd 73, rtqkls 95, hhl 202, qkernel 213) | pass | pass | pass |
| `make test`, sim 48552/0, cal 517/0, test-py 149/0, boundaries | pass | pass | pass |

**Other checks:**
- CMake (Air, cmake 4.5.1 from a scratchpad venv): the build is clean and ctest passes 16/16, including `alg_qaoa_kill_gate` (1.2 s).
- `links.py`: 0 broken.

**What M₈ beats:** the p = 0 / uniform-random ratio is (C_max − ⟨C⟩_uniform)/(C_max − C_min) = 0.5862, so p = 2 improves on it by 0.36. A numpy prototype (scratch, not shipped) found global optima of 0.9417 (p = 2) and 0.9926 (p = 3) with BFGS from 60 starts, which bounds what the test's multi-start COBYLA can reach. The C suite uses 10 starts × 600 evaluations; the Python suite uses 10 starts and reaches 0.9299 at p = 2.

**Cross-host note:** laptop-01's M₈ p = 3 optimum is −9.273847 against −9.273757 on clang. That is GCC versus clang floating-point divergence along the COBYLA path. Within a host, replay is bitwise; this is checked with SPSA and shot sampling.

### 2.1 What the tests exercise
- **Parity:** the circuit's exact state from `ref_sim` (`HYQ_EXACT_STATE`) is compared amplitude by amplitude with an independent reference. The reference applies exp(−iγC′(z)) diagonally plus the mixer matrices, with no gate decomposition. The cases cover n = 1..4, both mixers, p = 1..3, and random costs including duplicate masks, an identity term and a weight-n term (so the CNOT ladder runs for n ≥ 3). The alg's own reported energy is checked against the reference ⟨H_C⟩ at the same angles.
- **Malformed replies, through a hand-written next/run/feed driver:** `hyq_run` itself returns a failed item's status without feeding, so the alg's Trap #20 path is reached only this way. Cases: COUNTS with `nkeys = 0`, NULL keys or counts, a key ≥ 2^n, a sum different from the shots, an overflow-sized count, out-of-order or duplicate keys, and status < 0 with a NULL payload. AVERAGES with `var = NULL` in shot mode, a NaN, NULL or negative variance, status < 0 with a NULL payload, and mean + e_const overflowing. Each returns the expected code, and `report()` afterwards returns it too.
- **Optimizer misbehaviour:** `best() < 0`, a non-finite best, a non-finite asked point, and `npts = SIZE_MAX/4` (rejected with `HYQ_E_MEMORY` before any multiplication can overflow).
- **Misc:** a constant cost (identity only) does no quantum work in the loop and still decodes. Content-hash circuit ids differ between costs.
- **Python:** bool / float / str integers, negative or > 2^64 − 1 uint64 values and unknown keywords are rejected. C-side rejections surface as `HyqError(HYQ_E_ARG)`. An optimizer whose dimension is not 2·depth_p is rejected; C cannot see the dimension, and a mismatch would over-read the optimizer's point buffer.
- **Trap #38:** after `opt.close()`, the QAOA refuses to run and the optimizer's C object stays alive until the QAOA is closed.

## 3. Deviations and decisions

| ID | What | Why |
|---|---|---|
| D-1 | `HYQ_QAOA_MAX_DEPTH = 65536`, documented in `qaoa.h`. | The brief gives no upper bound; the cap keeps 2p and the op count far from int32 / size_t overflow. It is documented in the header so it is not undocumented (compare r015 MEDIUM-01). |
| D-2 | The XY_RING bond is `PAULI_ROT(XX)` · `PAULI_ROT(YY)`. | The brief allowed any standard XX+YY decomposition. This one is exact (XX and YY commute), uses two ABI ops, and is supported by `ref_sim`, `sim` and `compile`. |
| D-3 | `alg/Makefile` `test` target: `test_rtqkls` / `test_hhl` / `test_qkernel` changed to the existing hyphenated rules. | Pre-existing: `make -C alg test` stopped with "No rule to make target `test_rtqkls`", so rtqkls, hhl and qkernel never ran under that target. `alg/Makefile` is an allowed r016 file and the brief requires the existing alg suites to pass. |
| D-4 | COUNTS keys must be strictly ascending. | Stricter than Trap #31; `core.h` documents keys as ascending, and duplicates would double-count. |
| D-5 | `values[1]` is exact only for nqubits ≤ 53. | It is a double per the brief's report layout. Documented in `qaoa.h`. |
| D-6 | The gate-2 XY start is the Néel state `0x55`, not `0x0F`. | From any basis state, β = 0 is a stationary point (⟨[M, C]⟩ = 0). `0x0F` has C = 3, far below the weight-4 mean of 7.857, so it is a local minimum no optimizer leaves; the numpy prototype gives E = 3.0000 and P(z*) = 0. `0x55` (C = 9) is the standard XY-mixer start and is chosen without knowing z*; P(z*) ≈ 3%. The trap is documented in the test. |
| D-7 | Python `seed` defaults to 1, as in the brief; C `hyq_qaoa_options_init` sets 0. | Brief §3 and §1 respectively. |

## 4. Process notes
- An early version of the test mock returned `HYQ_OK` from `ask` with points. Since `HYQ_OK == HYQ_DONE == 0`, that means "no more points", and the NaN-point test passed vacuously. The mock now returns `HYQ_NEED_DATA`, as the real optimizers do (`opt/src/hyq_opt.c:64`), and the batch path is exercised.
- The two Trap #20 cases first went through `hyq_run`, which never feeds a failed item to the alg. They now use the manual driver.

## 5. Re-strike #1 (answers [03_polemos audit](../../03_polemos/output/audit.md) FAIL on `6abb182`)

Code commit `55b23b2`. Only `alg/src/qaoa.c`, `alg/tests/test_qaoa.c` and `py/tests/test_qaoa.py` changed. Frozen headers, `qaoa.h`, `_abi.py` and the core/compile/sim/opt/cal sources have zero diff.

### BLOCKER-01: non-finite gate angles
- **Construction:** `hyq_qaoa_new` now returns NULL when any kept merged term has a non-finite `2.0 * coeff` (for example, coeff = 1e308). It also records `max_sc = max_t |2 c_t|`.
- **New check `qa_theta_ok(s, th)`:** for every layer l it requires all of the following:
  - `gamma_l` and `beta_l` are finite;
  - `max_sc * gamma_l` is finite, whenever there is at least one cost term;
  - `2 * beta_l` is finite under MIXER_X.
  - XY_RING applies `beta_l` at scale 1, so any finite beta is a legal angle there. A test runs beta = 9e307 under XY_RING to completion.
  - Since |2 c_t γ| ≤ max_sc·|γ|, checking the largest scale covers every emitted RZ/RZZ angle.
- **Where it runs:** on every asked point, replacing the old per-element `isfinite`, and on `opt->best` before the final sampling batch. A failure returns `HYQ_E_NUMERIC` with "… gate angle(s)" before any request is issued.
- **Outcome:** a ±Inf angle can no longer reach a backend, so the NaN-CDF |1…1⟩ collapse with HYQ_OK cannot occur.

### MEDIUM-01: heap address in the circuit id
- The circuit id hash now starts from `qa_h64(0x9A0A, seed)`; the handle address is gone. The rest is unchanged: it covers every circuit-defining op, and the Trap #35 clamp still applies.
- Identical content plus identical seed means the identical circuit, so the same id is correct. Different content still hashes differently.

### NON-BLOCKING items
- **NON-BLOCKING-01:** done. Added Python MIXER_X exact cover (z* = 75 decoded), a `run_python_loop` vs `hyq_run` equality check, and a strict-JSON `to_json` check.
- **NON-BLOCKING-02:** done. `qa_opt_fail` now guards a NULL optimizer error string.
- **NON-BLOCKING-03:** done. The code was committed before the gates ran, so all three re-strike run records stamp the exact tested commit, `55b23b2`.
- **NON-BLOCKING-04:** not changed. `qaoa.h` already documents the nq ≤ 53 exactness of `values[1]`. The Python docstring is left for a later touch to avoid scope creep.

### Regressions (C 583 → 591, Py 43 → 59)
| Case | C (`ref_sim`) | Py (RefStatevector + NoiselessSim, `run` + `run_python_loop`) |
|---|---|---|
| coeff 1e308 → NULL / raise; 8e307 accepted | ✓ | ✓ |
| coeff 8e307, γ = 10 (2cγ overflows) → E_NUMERIC | ✓ | ✓ |
| H = −Z₀, β = 9e307, 100 shots (Carbon's reproducer) → E_NUMERIC | ✓ | ✓ |
| `opt->best` with β = 9e307 → E_NUMERIC | ✓ | — |
| XY_RING β = 9e307 runs (finite angle) | ✓ | — |
| two live handles, same content and seed → same id; different seed → different id | ✓ | ✓ (in-process) |
| cross-process Pauli-twirled NoisySim (ourense, `pauli_twirl_2q=1`, `twirl_samples=2`, seed 99) bitwise replay, heap shifted between processes | — | ✓ |

**Old code fails the new tests.** Built `6abb182` in a scratch worktree with the new test files:
- C: 5 failures (1e308 accepted; 2cγ, β and best "no error"; ids differ across live handles).
- Py: 8 failures, including the `values=[1.0, 1.0, 1.0, 0.0, 9e+307]` collapse with converged = 1 and error = 0.0 on both simulators, and cross-process twirl values −0.74190… vs −0.74316….

### Gates (records `runs/20261224T154848Z-*-restrike1-*`, all `pass`, commit `55b23b2`)
| Host | Toolchain | Walltime | test_qaoa | test_qaoa.py | M₈ p=2 / p=3 | Exact cover X / XY |
|---|---|---|---|---|---|---|
| laptop-01 | GCC 11.4, OMP + ASan + UBSan + LSan | 347.8 s | 591/0 | 59/0 | 0.9473 / 0.9859 | z = 75 / z = 75 |
| laptop-02 | Apple clang 21, ASan + UBSan | 194.7 s | 591/0 | 59/0 | 0.9473 / 0.9859 | z = 75 / z = 75 |
| Air | Apple clang, UBSan (no ASan, Trap #23) | 208.3 s | 591/0 | 59/0 | 0.9473 / 0.9859 | z = 75 / z = 75 |

On every host:
- sim 48552/0, cal 517/0, test-py 149/0;
- all alg kill gates R005–R009 pass;
- boundaries check clean.

On Air only: CMake ctest 16/16, and links.py 0 broken (810 files).
