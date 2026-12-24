# r014 strike report — `HYQ_SIM_TRAJECTORIES` (Claude Opus Hitman)

Scope kept to `sim/` + `runs/` + this folder. No edits to `include/hyq/*.h` (`HYQ_ABI = 3`), the root build, or any other library.
Final records: [Air](../../../../../runs/20261224T100915Z-local-strike-air-ubsan-gmalloc-final/CONTEXT.md) · [laptop-01](../../../../../runs/20261224T100423Z-laptop-01-strike-gcc-omp-asan-final/CONTEXT.md) ·
[laptop-02](../../../../../runs/20261224T100423Z-laptop-02-strike-appleclang-asan-final/CONTEXT.md) · [delftblue](../../../../../runs/20261224T100423Z-delftblue-strike-xeon-omp-final/CONTEXT.md).

## 1. What was built

| File | Change |
|---|---|
| `sim/src/trajectories.hpp` (new, 711 lines) | the engine: a textual fragment included inside `hyq_sim.cpp`'s anonymous namespace right before `do_run` (same pattern as r013's `superop_2n.hpp`) |
| `sim/src/hyq_sim.cpp` (+12/−3) | `MAX_TRAJ_Q = 24`; `check_item`: `shots == 0` on TRAJECTORIES → `-2`; `get_plan` limit; `#include "trajectories.hpp"`; per-item dispatch in `do_run`; `noisy_new` accepts method 7. `noiseless_new(7)` still returns `NULL` |
| `sim/tests/test_sim.c` | 6 new test groups (§2–§4); line 426 (`noisy_new(TRAJECTORIES) == NULL`, "deferred TRAJ") flipped to `!= NULL` because noisy TRAJECTORIES now exists. Line 430 (`noiseless_new(TRAJECTORIES) == NULL`) is unchanged, as the brief requires |
| `sim/tests/bench_traj.c` (new) | 18Q execution gate T1, nthreads determinism T2, `--nq N` up to 24 |
| `sim/Makefile` | `trajectories.hpp` dependency on the three `hyq_sim.o` builds; `bench-traj`, `bench-traj-asan`, `bench-traj-ubsan`; clean entries |

### Design

- **Noise model is `dm_run`'s, op by op.** The order is idle relaxation per wire (T2 or T2* by `DD_PULSE`), then the gate (over-rotation folded in, nothing for virtual RZ), then gate noise.
  - **1Q, and 2Q `LOCAL_DEPOL`:** every channel is one composed `(u, d, c)` channel. It is realised as the brief's identity-first set: `K0 = sqrt(w) I`, `K1 = diag(k10, k11)`, `K2 = sqrt(u)|1><0|`, `K3 = sqrt(d)|0><1|`. It uses the cancellation-free `dac_p` / `omc` form. I checked symbolically that `w + k10² = 1-u`, `w + k11² = 1-d` and `w + k10·k11 = c` in both orders.
  - **`P(K0) = w` is state independent,** so a skip costs one keyed draw. Only a jump reads the wire's populations. Those are taken from the reduced 2×2 with the wire's pending unitary applied, so no flush is needed.
  - **`CORRELATED_DEPOL` and the exact twirl** are 16-Pauli draws, folded lazily as 1Q Paulis.
    - The twirl probabilities are `q_b = (1/16) Σ_a (-1)^<a,b> N16[a,a]`, clamped at 0 and normalised.
    - Correlated depol uses `w2 = 1 - 15 p2/16` and is composed with per-wire relaxation in `DEPOL_FIRST` / `THERMAL_FIRST` order.
    - `twirl_samples > 0` runs trajectory `t` on plan `t % ns`.
  - **`DIRECT_PTM`:** Choi matrix → complex Jacobi eigendecomposition with a relative stopping rule (Trap #33) → clip negative eigenvalues → Kraus operators sorted by weight → right-whitening by `S^-1/2`. These operators are state dependent: 1Q folds into the pending unitary; 2Q is one dense 4×4 pass.
- **Lazy 1Q fusion.** Each wire keeps a pending 2×2 product. It is absorbed by the next 2Q gate (`U (P0 ⊗ P1)`), by a Kraus jump, or by the final flush.
- **Shared noise-free prefix ("walker"):**
  - Whether trajectory `t` has any non-identity event before op `i` is a function of its keyed draws only (`key6(seed ^ TAG, req, item, t, op, sub)`). A draw-only prescan gives each trajectory its first-event op `f_t`.
  - Trajectories in a chunk are sorted by `(plan, f_t, t)` and dealt round-robin to threads, so each thread's sequence is monotone in `f_t` and the load is balanced.
  - Each thread advances a private noise-free walker statevector. It copies the walker at `f_t` and runs only the suffix.
  - Event-free trajectories share the walker's final state, which is turned in place into a CDF (COUNTS / QWC) or into cached expectations (Bernoulli / analytic).
  - This is where the speed comes from at realistic error rates: most trajectories are event-free. Every per-trajectory result depends only on its keys and the fixed op sequence, never on the thread count or partition.
- **Reductions.** Trajectories run in chunks of `B = 4096`. Per-trajectory outcomes / values go to a chunk buffer and are reduced sequentially in trajectory order:
  - integer histogram into a sorted `std::map`, then two-pass mean / variance;
  - or sequential Welford.
  - No floating-point OpenMP reduction anywhere.
- **Memory.** All buffers are allocated before the OpenMP regions, so `std::bad_alloc` becomes `-6` in `v_run`. Nothing inside a region allocates or throws.
- **Honesty Rule #1 flags:**

  | Request | Flags |
  |---|---|
  | COUNTS: 1 trajectory + readout flip per shot | none |
  | AVERAGES, all terms QWC: rotated draw per trajectory | none |
  | AVERAGES, non-QWC: per-term Bernoulli | `SYNTHETIC_SHOTS` |
  | `analytic_shots = 1` | `SYNTHETIC_SHOTS` |

  QWC means one joint basis across every term of every observable; the rotation is `H` for X and `H·S†` for Y, with zero gates when all terms are Z. For `analytic_shots`, `var = s²/N + Σ_t Σ c²(1 - e_t²)/N²`, as in the brief.

### Choices the brief left open (flag for Polemos)

1. **`shots == 0` returns `-2` for every item kind, COUNTS included.** The brief says "shots == 0 on TRAJECTORIES → `-2`" without naming a kind. Every other backend keeps COUNTS `shots == 0` at `-1`.
2. **The default-thread memory cap counts two statevectors per thread** (walker + trajectory): `nt · 2 · (16 << n) ≤ 2 GiB` when `nthreads == 0 && n ≥ 21`, so 4 threads at 24Q. An explicit `nthreads > 0` is honoured.
3. **Histograms use a per-chunk outcome buffer merged in trajectory order** instead of per-thread `unordered_map`s. Same integer determinism, and no allocation inside the region.
4. **Bernoulli `var` is the sample variance of the per-trajectory observable value divided by `N`** (Welford). The brief gives no formula for it.
5. **An AVERAGES item with `nobs == 0` runs no trajectories.** Its `cost.shots` is still billed by `cost_of`.

## 2. Statistical parity (brief §4.1) — `make -C sim test`

The device is `dev5` (5 physical / 4 logical qubits, permuted layout, strong noise: eps1 1e-2, eps2 ≈ 9%, readout on). References are DM, PTM and SUPEROP evaluated exactly. TRAJECTORIES runs 20,000 shots and each comparison must satisfy `|d| ≤ max(4·sqrt(var), 0.015)`.

- **Configurations:**
  - `{DEPOL_FIRST, THERMAL_FIRST} × {CORRELATED, LOCAL} × {CLIP_AER, RESCALE_TIME}` plus `DIRECT_PTM`;
  - each in 2 variants cycling `overrot_axis` (none / XY / Z) and the mock's TWIRL_2Q tags, with `twirl_samples ∈ {0, 4}`;
  - `fold ∈ {1, 3}`, idles with T2 / T2* (DD tags).
  - That is 18 configurations × 2 folds = 36 runs.
- **Per run, four modes:**
  - 16 diagonal Z observables (QWC, flags 0);
  - an X0 Y1 Z2 X3 QWC set (rotated basis, flags 0);
  - 14 random two-term non-QWC observables (Bernoulli, `SYNTHETIC_SHOTS`);
  - all 30 with `analytic_shots` (`SYNTHETIC_SHOTS`).
- **8Q line test:** a weak-noise identity-layout device (mostly event-free trajectories, so the walker path) with 70 ops. It checks Z / ZZ, 12 random X/Y/Z Paulis as one non-QWC request (Bernoulli), each as its own QWC request (rotated), and analytic.

| Host (compiler) | comparisons | worst `|d|/tol` | COUNTS χ² min p (4 configs) | tail-item COUNTS χ² min p |
|---|---|---|---|---|
| Air (Apple clang 15) | 4227 | 0.871 | 0.574 | 0.316 |
| laptop-02 (AppleClang 21) | 4227 | 0.871 | 0.574 | 0.316 |
| laptop-01 (GCC 11.4) | 4227 | 0.879 | 0.068 | 0.413 |
| delftblue (GCC 11.5) | 4227 | 0.879 | 0.068 | 0.413 |

- **The clang and GCC rows differ because the circuits differ.**
  - The pre-existing test helper `rang()` makes two `urand()` calls in one function call's arguments, and argument evaluation order is unspecified in C.
  - So GCC and clang draw different random circuits. Each build is deterministic.
- **COUNTS:** 4 configurations (DEPOL / CORRELATED, THERMAL / LOCAL, DIRECT_PTM fold 3, RESCALE + `twirl_samples 4`). Keys are ascending, counts sum to shots, and flags are 0.
- **Tail items:** one request with three adjacent items on one body and tails {none, H, SDG H} (the HHL tomography shape), each checked against its exact DM distribution.
- **Multiple-comparison caveat (for Neon / Carbon).** The brief's 4σ bound is applied per comparison across about 4,200 strongly correlated comparisons, roughly 1,400 independent ones.
  - At that count a correct engine fails at least one comparison in a fresh random-circuit stream with probability of order 5–10%.
  - The fixed seeds make every build reproducible, and all four pass. A future compiler or random-circuit change could still trip the gate with no engine defect behind it.
  - I kept the brief's bound unchanged.

## 3. Determinism, rejections, flags (brief §4.2)

- **Bitwise identity.**
  - With 9,001 shots (3 chunks of 4096), `twirl_samples 3`, THERMAL_FIRST + XY over-rotation, and `DIRECT_PTM` + `analytic_shots`, the COUNTS keys/counts and the QWC, Bernoulli and analytic mean and var are bitwise identical at `nthreads` 1/2/4/4 on every host.
  - The 8Q line (1 vs 4 threads) and bench T2 (1 thread vs default: 16 on laptop-01, 24 on delftblue) are also identical.
  - Air and laptop-02 have no OpenMP, so laptop-01 and delftblue carry the real multi-thread evidence.
- **Contracts:**
  - `shots == 0` (AVERAGES and COUNTS) and `EXACT_STATE` return `-2` from both `run` and `quote`;
  - a `CP_STRICT` sub-floor device returns `-7`;
  - `noiseless_new(TRAJECTORIES)` and noisy `nthreads = -1` return `NULL`;
  - `quote` bills `cost.shots`; a 1-shot COUNTS returns 1 key.

## 4. 18Q execution gate (brief §4.3) — `make -C sim bench-traj[-asan|-ubsan]`

Setup: 18Q line device with heron-like rates (eps1 3e-4, eps2 3e-3, T1 ≈ 180–330 µs). A 60-gate brick circuit with CORRELATED_DEPOL, exact twirl, idles, DD tags and readout. One COUNTS request of 128 shots = 128 trajectories. Times are the median of 3 hot runs after 1 warmup, at the default thread count; the gate is `< 2.0 s`.

| Host | optimized | sanitizer build | nthreads 1 (both items) | 22Q / 24Q (reported, optimized) |
|---|---|---|---|---|
| Air (1 thread) | 0.107 s | UBSan 0.313 s; UBSan+gmalloc 0.312 s | — | — |
| laptop-02 (1 thread) | 0.056 s | ASan+UBSan 0.193 s | 0.118 s | — |
| laptop-01 (16 threads) | 0.224 s | ASan+UBSan 0.897 s | 0.378 s | 5.24 s / 10.29 s (4 threads, memory cap) |
| delftblue (24 CPUs) | 0.272 s | — | 0.417 s | 4.02 s / 9.50 s (4 threads, memory cap) |

- **Threading gives little at 128 trajectories.**
  - The nthreads-1 column covers both items, so compare it with COUNTS + AVERAGES at the default thread count.
  - At 18Q the default is no faster than 1 thread: laptop-01 0.441 s vs 0.378 s, delftblue 0.543 s vs 0.417 s. Every thread replays the noise-free prefix once, and team start-up dominates at 1.5–3 ms per trajectory.
  - At 24Q the default, capped at 4 threads, is 1.56× faster on laptop-01 (20.6 s vs 32.1 s) and 1.92× on delftblue (19.0 s vs 36.5 s).
  - Better scaling would need intra-trajectory (amplitude-level) parallelism. That is not in this round.
- **The 2.0 s gate holds everywhere,** including the sanitizer builds.

## 5. Sanitizers and regressions (brief §4.4)

- **Sanitizers:** clean on every host.
  - laptop-01: ASan + UBSan + LSan with OpenMP, full test plus bench.
  - laptop-02: AppleClang 21 ASan + UBSan.
  - Air: UBSan + `libgmalloc` + `MallocScribble` (ASan is broken there, Trap #23).
- **Regressions:** `polemos_sim` 13 hold / 0 broken on all three laptops. `make test-py`: 149/0 on Air and laptop-01.
- **Python smoke** (`py_traj_smoke.py`, scratchpad; run on Air and laptop-01, same result): HHL through the real `Compiler` on `synthetic-heron-14q`, TRAJECTORIES at 20k shots against exact DM. `p_succ` 0.1505 vs 0.1484, `|d|` 0.0020 against a 0.005 gate. The sampled-PTM sd over 12 seeds is 0.001.
  - **What happened.** My first smoke compared every HHL output. It failed on Im x1: −0.279 against exact −0.088.
  - **What it turned out to be.** Two seed studies (`NoisySim(seed=…)`, 20k shots) show this is the HHL tomography estimator's own spread, not a bias.
    - PTM over 12 seeds: mean −0.104, sd 0.110.
    - TRAJECTORIES over seeds 1–4: −0.279, −0.075, −0.134, −0.028 (mean −0.129, sd 0.095).
    - `p_succ`: TRAJECTORIES 0.149 ± 0.001 against the PTM-sampled 0.148 ± 0.001 and exact 0.1484.
  - **Direct check of the engine.** A raw COUNTS item through the real compiler (heron, 4Q, 30 gates, 40k shots) agrees with DM in every outcome (worst z 1.7).
  - **Disclosure.** To read the HHL value layout I grepped `alg/src/hhl.c` and looked at `py/hyq/{algorithms,backends,_abi}.py`. Both directories are on this stage's Do-NOT-load list. I edited nothing there.
- **`links.py`:** 0 broken. **`check_boundaries.py`:** pass.

## 6. Hand-off notes (outside my write scope)

- **Results banner:** `test_sim.c` still prints the legacy `R003 KILL GATE` banner for the whole sim suite; it covers r014 as well.
- **Gate behaviour:** §2's multiple-comparison note applies if Neon wants a family-wise version of the 4σ gate, for example a Bonferroni-scaled bound or a fixed reference stream.
- **HHL `seed` option:** it does not reach the simulator's RNG (`NoisySim(seed=…)` does), so repeated HHL runs with different `seed=` on one simulator return identical values. That is an alg/py matter, noted for whoever owns it.
