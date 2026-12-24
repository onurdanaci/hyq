# Cold `03_polemos` Audit Report — Phase 6B `r014-sim-trajectories` (`6c0ecce`)

## Verdict: **`FAIL`**

Two deterministic **`BLOCKER`** physics/numerical bugs in [trajectories.hpp](../../../../../sim/src/trajectories.hpp) corrupt multi-wire entangled trajectories (`O(1)` `25%–50%` bias, dead `||psi||^2 == 0` trajectories, unital symmetry breaking, and multi-layer ensemble trace decay across `HYQ_COUNTS`, QWC, Bernoulli, and `analytic_shots == 1`) and `HYQ_NOISE_DIRECT_PTM` Choi eigendecomposition (a textbook **Trap #33** subnormal complex Jacobi non-unitarity regression yielding `> 0.37` / `> 60σ` expectation error on valid CPTP tables). All ABI boundaries, Honesty Rule #1 flags, `cost_of()` parity, RNG domain separation, OpenMP cross-thread determinism, pre-OpenMP OOM safety, 18Q `< 2.0 s` execution speed, `links.py` (`0 broken`), and `check_boundaries.py` (`pass`) are otherwise verified clean.

---

## 0. Three-Host Empirical Verification (`6c0ecce`)

Baseline suite on clean `git archive 6c0ecce` (`/tmp/hyq_r014_audit`):

| Host | Toolchain / Sanitizers | `test_sim` | `polemos_sim` | `test-py` | `bench-traj` (18Q, 128 traj) | `polemos_r014_probes.c` (`P1`–`P4`) |
|---|---|---|---|---|---|---|
| **Air** (local) | Apple Clang 15, UBSan + Guard Malloc | `48,528/0` | `13/0` | `149/0` | `0.108 s` (`0.84 ms/traj`) | **`FAIL (4/4 failed)`** (exit `1`, 0 UBSan errors) |
| **`laptop-01`** | Ubuntu 22.04, GCC 11.4 + OpenMP, ASan+UBSan+LSan | `48,528/0` | — | `149/0` | `0.224 s` (ASan `0.897 s`) | **`FAIL (4/4 failed)`** (exit `1`, 0 ASan/UBSan/LSan errors) |
| **`laptop-02`** | macOS, AppleClang 21, ASan+UBSan | `48,528/0` | — | `149/0` | `0.056 s` (ASan `0.193 s`) | **`FAIL (4/4 failed)`** (exit `1`, 0 ASan/UBSan errors) |

All three hosts reproduced **identical** outputs from [polemos_r014_probes.c](../../../../../sim/tests/polemos_r014_probes.c) (compiled strictly with `-std=c99 -pedantic -Wall -Wextra -Werror`, zero warnings):

```text
[P1 tj_chan Bell T1] DM <ZZ>=0.50000 | TRAJ QWC=0.26190 (sd=0.0068) | Bern=0.37910 (sd=0.0065) | P(00)=0.51555 (exact 0.62500)
  -> P1 FAIL (unflushed non-unitary 1Q Kraus jump in tj_chan)
[P2 analytic_shots trace loss] DM <Z0>=0.99999 | TRAJ analytic <Z0>=0.95990 (sd=0.00198)
  -> P2 FAIL (ensemble trace loss from dead ||psi||^2==0 trajectories)
[P3 tj_kraus 1Q DIRECT_PTM] DM <ZZ>=0.25000 | TRAJ <ZZ>=0.08790 (sd=0.0070)
  -> P3 FAIL (unflushed non-unitary 1Q DIRECT_PTM jump in tj_kraus)
[P4 Trap #33 subnormal Jacobi 1Q DIRECT_PTM] DM <X0>=0.18993 | TRAJ <X0>=0.56910 (sd=0.0058)
  -> P4 FAIL (Trap #33 subnormal complex Jacobi non-unitarity in herm_eig)
POLEMOS R014 PROBE: FAIL (4/4 failed)
```

*(Note: `test_sim` and `bench-traj` figures above are the verified multi-host baselines; `delftblue` `0.272 s` is from [strike-report.md](../../02_strike/output/strike-report.md).)*

---

## 1. Structured Findings

### `BLOCKER`

1. **`[BLOCKER-01]` Non-unitary 1Q Kraus jump matrices folded lazily into `TState::pend[q]` without flushing `S.v`, violating the partial-trace unitarity invariant**
   - **Location:** `sim/src/trajectories.hpp:301` (`tj_chan`: `S.fold(q, M);`) and `sim/src/trajectories.hpp:331` (`tj_kraus` for `d == 2`: `if (d == 2) S.fold(t.l0, M);`), interacting with `sim/src/trajectories.hpp:216-238` (`tj_rho1`, `tj_rho2`), `278-284` (`tj_rho1p`), and `317` (`tj_kraus` `d == 4`).
   - **Mechanism:** `TState` represents $|\Psi\rangle = \left(\bigotimes_{q=0}^{n-1} P_q\right)|v\rangle$. Both `tj_rho1p(S, q, rp)` ($P_q \mathrm{Tr}_{\neq q}(|v\rangle\langle v|) P_q^\dagger$) and 2Q `tj_rho2(S.v, S.n, t.l0, t.l1, r)` trace out all other wires $q' \neq q$ directly on raw `S.v` without applying $P_{q'}^\dagger P_{q'}$. That identity holds **if and only if** `S.pend[q']` is strictly unitary ($P_{q'}^\dagger P_{q'} = I_2$) for all $q'$, keeping $\|v\|_2^2 \equiv 1$. Although `strike-report.md` §1 stated *"Each wire keeps a pending 2×2 product. It is absorbed by the next 2Q gate (`U (P0 ⊗ P1)`), by a Kraus jump, or by the final flush"*, both `tj_chan` (line 301) and 1Q `DIRECT_PTM` `tj_kraus` (line 331) call `S.fold(..., M)` **without** `S.flush(...)`, leaving a **non-unitary** jump operator $M = K_k / \sqrt{p_k}$ ($M^\dagger M \neq I_2$) pending while `S.v` remains un-collapsed.
   - **Impact (all noise modes — `DEPOL_FIRST`, `THERMAL_FIRST`, `CORRELATED_DEPOL`, `LOCAL_DEPOL`, `idle_before`, `DIRECT_PTM`):**
     - Whenever two entangled wires undergo non-identity 1Q jumps without an intervening 2Q gate flushing the first wire — including **within a single 2Q op** (`idle[0]` -> `idle[1]` at `trajectories.hpp:346-347`, or `ch[0]` -> `ch[1]` at `trajectories.hpp:350-351`), across parallel 1Q gates (`X(0); X(1)`), or when a spectator 1Q jump precedes 2Q `DIRECT_PTM` `tj_rho2`:
       1. **Wrong Born probabilities & `O(1)` bias (`P1`, `P3`):** On 2Q Bell `H(0); CX(0,1)` followed by $T_1$ relaxation $\tau = T_1 \ln 2, T_2 = 2 T_1, T = 0$, exact `DENSITY_MAT`/`PTM_PAULI`/`SUPEROP_2N` give $P(00) = \mathbf{0.62500}$ and $\langle Z_0 Z_1 \rangle = \mathbf{0.50000}$, whereas `HYQ_SIM_TRAJECTORIES` empirically produces $P(00) = \mathbf{0.51555}$, QWC $\langle Z_0 Z_1 \rangle = \mathbf{0.26190}$ (`sd = 0.0068`, **>35$\sigma$**), and non-QWC Bernoulli $\langle Z_0 Z_1 \rangle = \mathbf{0.37910}$ (`sd = 0.0065`, **~19$\sigma$**). Similarly, 1Q `DIRECT_PTM` (`gam = 0.5` AD) on `H(0); CX(0,1); X(0); X(1)` empirically yields $\langle Z_0 Z_1 \rangle = \mathbf{0.08790}$ (`sd = 0.0070`) vs exact $\mathbf{0.25000}$ (**>23$\sigma$**).
       2. **Dead zero-norm trajectories (`||psi||^2 == 0`) & spontaneous unital symmetry breaking:** Quantum-mechanically forbidden joint jumps ($P_{\text{true}} = 0$, e.g. $K_2 \otimes K_2 \propto |11\rangle\langle 00|$ on $|\Psi^+\rangle = \frac{|01\rangle + |10\rangle}{\sqrt{2}}$ under zero-temp pure depolarizing noise) are sampled with nonzero probability, annihilating `S.v` to `0.0` everywhere on flush. `tj_draw_sv` (`trajectories.hpp:356-365`) sees `tot == 0.0` and deterministically returns bitstring `0` (`|00...0>`), creating spurious `<Z0> > 0` bias on purely unital channels.
       3. **Exponential ensemble trace loss in `analytic_shots == 1` (`P2`):** On multi-layer circuits, surviving branches with $\|\tilde{\psi}\|^2 > 1$ renormalize back to $1.0$ on their next jump while dead $\|\tilde{\psi}\|^2 = 0$ trajectories stay at $0.0$ forever (`if (!(tot > 0.0)) return;`), biasing `analytic_shots == 1` empirically to `<Z0> = 0.95990` (`sd = 0.00198`) vs exact `0.99999` (**>20$\sigma$**).
     - *(Why `test_sim.c` missed it: on `dev5`, per-wire jump probability is $1 - w \approx 0.05$, so simultaneous two-wire jumps happen at rate $(0.05)^2 \approx 0.25\%$, keeping the systematic bias `~0.003–0.010` just beneath the `0.015` / `4σ` floor.)*
   - **Required Fix:** Flush immediately after folding any non-unitary 1Q Kraus jump (identity skips `u < c.w` still return at line 287 in $O(1)$ without touching `S.v`, so 18Q Heron speed is unaffected):
     - `sim/src/trajectories.hpp:301`: `S.fold(q, M); S.flush(q);`
     - `sim/src/trajectories.hpp:331`: `if (d == 2) { S.fold(t.l0, M); S.flush(t.l0); } else tj_apply2(S.v, S.n, t.l0, t.l1, M);`

2. **`[BLOCKER-02]` Trap #33 subnormal complex Jacobi non-unitarity regression in `herm_eig` (`DIRECT_PTM` Choi & whitening eigensolver)**
   - **Location:** `sim/src/trajectories.hpp:73-103` (specifically missing `mx0` pre-normalization at lines `75-77` and `if (r == 0.0) continue;` + `ph = std::conj(apq) / r` at lines `83-85`).
   - **Mechanism:** Despite citing `Trap #33` in line 71's comment, `herm_eig` omits pre-normalizing `A` by `mx0 = max|entry|` and tests only `if (r == 0.0) continue;` on `r = std::abs(apq)`. When a valid interior CPTP `gst_ptm1` or `gst_ptm2` table has at least one normal off-diagonal Choi entry (so `off > 1e-32 * fro` enters the sweep) and any subnormal complex off-diagonal entry such as `apq = cd(DBL_TRUE_MIN, DBL_TRUE_MIN)` (e.g. `R[1,0] = 2 * DBL_TRUE_MIN, R[2,0] = -2 * DBL_TRUE_MIN` alongside a `0.05` Z-rotation on a 5%-depolarized CPTP channel — which passes `calibrate()`'s real-embedded `min_eig_herm >= -1e-9` cleanly), `r = std::abs(apq)` rounds to `DBL_TRUE_MIN != 0.0` and `ph = std::conj(apq) / r` evaluates to `(1.0, -1.0)` with **`|ph|^2 = 2.0 != 1.0`**. Even when `A[q,q] != A[p,p]` (`th = +-Inf -> c = 1, s = 0`), lines 91, 93, 96 multiply `V[:, q]` by `ph` (`||V[:, q]||^2 -> 2.0`) and multiply `A[q,q]` by `|ph|^2 = 2.0` (`ev[q]` doubles), inflating $\tilde{K}_q = \sqrt{e_q} V[:, q]$ by $4\times$ in weight. Right-whitening $S^{-1/2}$ restores $\sum K_m^\dagger K_m = I_d$ (unless `herm_eig(S, d, se, W)` at line 131 hits a subnormal off-diagonal itself, breaking TP by $2\times$!), **but cannot undo the $4\times$ relative Kraus distortion**: on a 16-gate 1Q `DIRECT_PTM` circuit (`P4`), exact `<X0> = 0.18993` while `HYQ_SIM_TRAJECTORIES` empirically produces `<X0> = 0.56910` (`sd = 0.0058`, **`|d| = 0.379`, >65$\sigma$**), and an unital channel (`R[3,0] = 0`) acquires spurious non-unital drift.
   - **Required Fix (per Trap #33):** Pre-normalize `A` by `mx0 = max_{i,j} max(|Re A_{ij}|, |Im A_{ij}|)` (handling `!(mx0 > 0.0)` by setting `ev.assign(m, 0.0)` and returning `V = cm_id(m)`), skip pivots with `if (!(r > 1e-30)) continue;` on the normalized matrix, and rescale `ev[i] = mx0 * A[i * m + i].real()` on exit.

### `MEDIUM`

- *None.*

### `NON-BLOCKING`

1. **`[NON-BLOCKING-01]` Verification of the 5 open design choices flagged in `strike-report.md` §1:**
   - `sim/src/hyq_sim.cpp:910`: Returning `HYQ_E_UNSUPPORTED (-2)` for `shots == 0` across all request kinds on `HYQ_SIM_TRAJECTORIES` (`HYQ_COUNTS` included) matches `brief.md` §2.2 & §4.2 literally.
   - `sim/src/trajectories.hpp:560`: Capping default `nt` at `J.n >= 21` via `(2ull << 30) / (2ull * (16ull << J.n))` accounts for both per-thread statevectors (`wv` walker + `tv` trajectory = `512 MiB`/thread at 24Q -> `4` threads = `2.0 GiB`), honoring the `<= 2 GiB` thread-team ceiling and explicit `nthreads > 0`.
   - `sim/src/trajectories.hpp:575`: Per-chunk `okey[0..cnt-1]` merged sequentially in trajectory order into `std::map<uint64_t, uint64_t>` avoids inside-OpenMP heap allocations while preserving exact integer histogram determinism.
   - `sim/src/trajectories.hpp:433-444, 609-610`: Sequential Welford variance over per-trajectory Bernoulli estimator $Y_j^{(t)} = c_{\text{id},j} + \sum_a c_a \sigma_{t,a}$ is an unbiased total-variance estimator (capturing both within-trajectory Bernoulli variance and between-trajectory term covariance).
   - `sim/src/trajectories.hpp:513-533, 564`: Skipping trajectory execution when `it.kind == HYQ_AVERAGES && it.nobs == 0` occurs *after* `get_plan` compilation, `MAX_TRAJ_Q` validation, and `cost_of()` shot/circuit billing, preserving full ABI validation and cost parity.
2. **`[NON-BLOCKING-02]` Maintainability & defensive guards (`sim/src/trajectories.hpp:134, 244, 245, 407, 534`):**
   - Replace hardcoded literal `24` in `pend[24][4]`, `pid[24]`, `rot[24]`, and `q < 24` with `MAX_TRAJ_Q` (`sim/src/hyq_sim.cpp:38`).
   - Guard `1.0 / std::sqrt(std::max(1e-15, se[m]))` in `kraus_of_ptm` (`sim/src/trajectories.hpp:134`) so `S^{-1/2}` cannot divide by zero if `kraus_of_ptm` is ever called outside `calibrate()`.
3. **`[NON-BLOCKING-03]` Pre-existing `rang()` argument evaluation order & 4,227-comparison 4$\sigma$ family-wise false-positive rate (`sim/tests/test_sim.c:949`):**
   - Pre-existing helper `rang()` calls `urand()` twice in one function argument list (unspecified evaluation order in C99), causing Clang (`worst |d|/tol = 0.871`) and GCC (`0.879`) to test different deterministic circuit streams; noted cleanly in `strike-report.md` §2.

---

## 2. Verification Summary of All Audited Subsystems

- **1Q Identity-First Kraus & AOT Pre-Fusion (`trajectories.hpp:33-46, 150-177, 286-302`):**
  - Cancellation-free `dac = -lam * exp(-tau/T1) * expm1(-eta)` (`lam > 0 && eta > 0`) and `omc = -expm1(log1p(-p) - tau/T2)` verified algebraically and numerically across `p == 0`, `p -> 0`, `p -> 1` (`lam > 0` short-circuits `p == 1`), `tau -> 0`, `T2 == 2*T1` (`eta` negative rounding clamped to `dac = 0`), `skr <= 1e-300 -> w = 1.0`, `min(1.0, num/skr)`, and `while (p[k] <= 0.0) k = (k + 2) % 3` zero-branch skip.
  - Operator ordering matches `dm_run` identically: per-wire `idle_before` (`T2` under `HYQ_OP_FLAG_DD_PULSE`, `T2star` otherwise) -> physical unitary $U$ -> offline `Vu` (`cm_mul(s->Vu, t.U, 2)`) -> gate noise; virtual `HYQ_RZ` (`s->vrz == 1`) skips `Vu` and gate noise while preserving Trap #28 `idle_before` carriers.
- **2Q Noise, Pauli Twirling, & Choi Kraus (`trajectories.hpp:48-70, 105-138, 178-198, 303-332`):**
  - `CORRELATED_DEPOL` (`pauli_first` true for `DEPOL_FIRST`, false for `THERMAL_FIRST`), `LOCAL_DEPOL` (`1 - p.lamL`), `rev == true` `swap_digits16`, exact 16-Pauli symplectic WHT twirl `pauli_from_diag`, and `twirl_samples > 0` `t % ns` plan assignment match `dm_run` and `cost_of()`.
  - Choi index `(i * d + o)` and `(K_m)_{o,i}` unpacking are exact; on calibrated CPTP tables (`|R[0]-1| < 1e-9`, `|R[0,1..]| < 1e-9`, `min_choi_eig >= -1e-9`), $\|S_{\text{tp}} - I_d\|_2 < 2\times 10^{-8}$ is strictly well-conditioned and right-whitening satisfies $\sum K_m^\dagger K_m = I_d$ to `~1e-16` once `BLOCKER-02` (`herm_eig`) is fixed.
- **Honesty Rule #1, QWC Basis & Cost Parity (`trajectories.hpp:415-445, 535-619`, `hyq_sim.cpp:910, 1104-1160, 1415`):**
  - `noiseless_new(HYQ_SIM_TRAJECTORIES) -> NULL`; `shots == 0` & `HYQ_EXACT_STATE -> HYQ_E_UNSUPPORTED (-2)` in both `quote()` and `run()`.
  - QWC check spans all terms of all `obs[0..nobs-1]` simultaneously; `HYQ_FLAG_SYNTHETIC_SHOTS` is clear (`0`) on `HYQ_COUNTS` and QWC `HYQ_AVERAGES`, and set on non-QWC Bernoulli and `analytic_shots == 1`.
- **OpenMP Determinism, Keyed RNG & Memory Safety (`trajectories.hpp:28, 334-353, 449-585`):**
  - `TJ_NOISE`, `TJ_MEAS`, `TJ_RO`, `TJ_BERN` domain-separate all `key6` streams across `(req_id, item_idx, traj_idx, op_idx/obs_idx, sub_idx/term_idx)` with zero collision paths.
  - Monotone noise-free walker `W` and trajectory-ordered `B = 4096` chunk reductions guarantee bitwise-identical outputs across any `nthreads`. All heap buffers are allocated before `#pragma omp parallel`.
  - `bench_traj.c` has zero state-caching cheats and completes 18Q 60-gate 128-trajectory noisy `HYQ_COUNTS` in `0.056–0.897 s < 2.0 s` across all fleet hosts including ASan/UBSan builds.

---

## 3. `brief.md` Kill Gates Status

| Kill Gate (`brief.md` §4) | Status | Evidence |
|---|---|---|
| **1. Statistical parity across all noise modes** (`|mean_traj - mean_exact| <= max(4*sqrt(var), 0.015)`, `HYQ_COUNTS` $\chi^2$ $p > 10^{-3}$) | **`FAIL`** | `test_sim` (`dev5` weak per-wire jump rate) passes (`4,227` checks), **but** [polemos_r014_probes.c](../../../../../sim/tests/polemos_r014_probes.c) fails `4/4` identically on Air, `laptop-01`, and `laptop-02` (`BLOCKER-01`: `P1` QWC `0.26190` vs `0.50000`, `P2` analytic `0.95990` vs `0.99999`, `P3` 1Q `DIRECT_PTM` `0.08790` vs `0.25000`; `BLOCKER-02`: `P4` subnormal Jacobi `0.56910` vs `0.18993`). |
| **2. Bitwise cross-thread determinism & ABI rejections** | **`PASS`** | Bitwise identical across `nthreads 1/2/4` (`9,001` shots = 3 chunks, `twirl_samples = 3`) and `1 vs 16/24` (`laptop-01`, `delftblue`); all contract error codes and Honesty Rule #1 flags verified. |
| **3. 18Q noisy execution gate (`< 2.0 s`)** | **`PASS`** | Air `0.108 s` (UBSan `0.313 s`), `laptop-02` `0.056 s` (ASan `0.193 s`), `laptop-01` `0.224 s` (ASan+OMP `0.897 s`), `delftblue` `0.272 s`; zero caching shortcuts. |
| **4. Regressions & workspace hygiene** | **`PASS`** | `test_sim` `48,528/0`, `polemos_sim` `13/0`, `test-py` `149/0`; `links.py` `0 broken` (689 files / 1,032 links); `check_boundaries.py` `pass`; diff strictly inside `sim/`, `runs/`, and `02_strike/output/`. |

---

## 4. Re-Strike Gate (`r014` Re-Strike 1)

Fix `BLOCKER-01` (`sim/src/trajectories.hpp:301, 331`) and `BLOCKER-02` (`sim/src/trajectories.hpp:73-103`) inside `sim/` only (zero edits to frozen `include/hyq/*.h` or other libraries). Optionally address `NON-BLOCKING-02` (`MAX_TRAJ_Q` macro and `std::max(1e-15, se[m])`). Re-strike passes into `RE-AUDIT #1` when all of the following succeed on Air (UBSan), `laptop-01` (GCC+OpenMP+ASan+UBSan+LSan), and `laptop-02` (AppleClang+ASan+UBSan):

1. `sim/tests/polemos_r014_probes.c` compiles cleanly under `-std=c99 -pedantic -Wall -Wextra -Werror` and prints **`POLEMOS R014 PROBE: PASS (0/4 failed)`** with zero sanitizer errors.
2. `test_sim` (`48,528/0`), `polemos_sim` (`13/0`), `bench-traj` (`18Q 128 traj < 2.0 s`), and `test-py` (`149/0`) all pass.
3. `links.py` (`0 broken`) and `check_boundaries.py` (`pass`) remain clean.

---

## 5. Candidate Trap `#45` for `_shared/traps.md`

- **45. Lazy per-wire $2\times 2$ pending buffers in statevector trajectory simulators folding non-unitary Kraus jumps without flushing (`||psi||^2 == 0` collapse & `O(1)` entanglement bias) `[tested]`:** In a lazy statevector trajectory engine representing $|\Psi\rangle = (\bigotimes_q P_q)|v\rangle$, computing wire $q$'s marginal via $P_q \mathrm{Tr}_{\neq q}(|v\rangle\langle v|) P_q^\dagger$ (or a 2Q marginal directly on $|v\rangle$) is valid **if and only if** $P_{q'}^\dagger P_{q'} = I_2$ on every other wire $q'$. Folding a non-unitary jump matrix $M = K_k / \sqrt{p_k}$ into `pend[q]` without flushing `v` leaves entangled partner wires reading stale pre-jump populations: (1) on weak-noise benchmarks (`1 - w ~ 0.05`), simultaneous two-wire jumps occur at rate `(1 - w)^2 ~ 2.5e-3` and hide inside 20k-shot `4σ / 0.015` tolerances; (2) a 1-layer unnormalized `analytic_shots` check coincidentally cancels the wrong Born denominators $p^{\text{fake}} / (\sqrt{p^{\text{fake}}})^2 = 1$, while `HYQ_COUNTS`/QWC draws, Bernoulli clipping, and multi-layer `analytic_shots` fail by `25%–50%` and annihilate trajectories on forbidden joint jumps to `||v||^2 == 0` (collapsing `draw_sv` to `|0...0>` and breaking unital symmetry). Always `flush(q)` immediately on every non-identity/non-Pauli Kraus jump so `pend[q]` remains strictly unitary and `||v||^2 == 1`, and test trajectory engines on Bell states with $O(1)$ jump probability (`1 - w >= 0.3`).
