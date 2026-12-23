# r008 02_strike report: `hyq_hhl` (Claude Opus Hitman)

`hyq_hhl` is implemented in `alg/src/hhl.c` against the frozen `HYQ_ABI = 3` headers. The kill gate is `alg/tests/test_hhl.c`, which gives **169 checks / 0 failures** everywhere:

| Host | Toolchain | Builds tested | Result |
|---|---|---|---|
| Air | clang | UBSan + libgmalloc/MallocScribble (Air ASan is broken) | 169/0 |
| laptop-01 | gcc | normal, ASan+UBSan | 169/0 |
| laptop-02 | clang | normal, ASan+UBSan | 169/0 |

- Root `ctest` on laptop-02 passes 10/10, including `alg_hhl_kill_gate` (0.85 s).
- `check_boundaries.py` is clean, and no banned words appear.
- Every printed number is bit-identical across gcc, clang and Air.

## Implementation (follows `brief.md` §1–§3)

### Circuit
The qubit layout is: system `0..n_sys-1`, clock `c_j = n_sys + j`, ancilla `n_sys + m`.

- `A_pauli` is merged (duplicates summed, sorted by `(x, z)`), and the base slice is `tau = t0 / trotter_steps`.
- **Forward QPE:** clock `H`, then for each j, `2^j` copies of `U(t0)`.
  - Each slice applies, per term, `PAULI_ROT(P, -tau c)` then `PAULI_ROT(Z_{c_j} P, +tau c)`, which equals `Ctrl e^{+i tau c P}`.
  - The identity part is `RZ(+2^j t0 c_0)` on `c_j`.
  - Then the inverse QFT, exactly as the brief specifies: swaps, then `CP(-pi/2^(j-l))` decomposed as RZ, RZ, CX, RZ, CX, then `H`.
  - Before coding, I checked numerically (laptop-01, numpy) that this QFT† maps `sum_y e^{2 pi i k y / 2^m}|y>` to `|k>` for m = 1..4.
- **Reciprocal rotation:** signed two's-complement `k_s`, `lambda_k = 2 pi k_s / (2^m t0)`, `theta_k = 2 asin(clamp(C / lambda_k))`, `theta_0 = 0`.
  - The rotation is applied as a Gray-ordered Walsh `UCR_Y`: `2^m` (RY, CX) pairs, with no Toffolis. A Python check of this identity gives error 1.7e-15.
  - `test_layout` reconstructs the net angle `sum_r (-1)^popc(k & g_r) alpha_r = theta_k` for every k.
- **Uncompute:** the exact adjoint of the forward QPE (reversed op list, negated `RZ`/`PAULI_ROT` angles). The test checks it op by op.

### Read-out, conditioned on `anc = 1`
- **`shots == 0`:** 1 `HYQ_AVERAGES` item, `{P, P Z_anc}` for all `4^n_sys` Paulis, `HYQ_FLAG_EXACT`.
  - `p_succ = (1 - <Z_anc>)/2`, and `p_succ <= 1e-15` gives `HYQ_E_NUMERIC`.
  - `r_P = (<P> - <P Z_anc>)/(2 p_succ)`.
- **`shots > 0`:** `3^n_sys` adjacent `HYQ_COUNTS` items that share the body. Tails are `H` for X, `SDG, H` for Y, and none (`tail = NULL`) for the all-Z setting.
  - **COUNTS validation (Trap #31):** `status < 0` is checked first, across all items, before any payload is read. Each of these gives `HYQ_E_BACKEND`:
    - `nkeys == 0`;
    - `!keys` or `!counts`;
    - `keys >> n_tot != 0`;
    - overflow-safe `counts > shots - sum`;
    - `sum != shots`.
  - **Post-selection:** the anc bit must be 1. If no shot survives in some setting, the result is `HYQ_E_NUMERIC`.
  - `<P>` pools every basis setting compatible with P. Post-selected counts are first binned per system bitstring, so the cost is `O(3^n · 4^n · 2^n)`, not `O(nkeys · 4^n)`.

### Solution and report
- `rho = 2^-n sum_P r_P P` is Hermitized and decomposed with a scale-safe complex Jacobi (Trap #30).
- `x` is the leading unit eigenvector, with its phase fixed so the largest `|x_i|` is real and positive.
- `values = {p_succ, Re x_0, Im x_0, ...}` (`nvalues = 1 + 2^(n+1)`) and `error = max(0, 1 - lambda_max)`.
- `problem_size = quantum_size = 2^n` and `converged = 1`.
- Flags are the OR of every consumed result. Circuit ids are `splitmix64(self ^ tag ^ seed) + slot`.
- Failures are sticky, and `error(NULL)` is guarded.

### Validation (returns NULL)
- every condition the brief lists;
- every circuit angle is checked for finiteness, so `t0 = 1e308` overflows `2^j t0 c0` and returns NULL;
- a merged coefficient that overflows;
- an op budget of `nb + 2 nF + 2^(m+1) <= 2e7` ops (so `m = 12` with `steps = 2^20` returns NULL instead of allocating gigabytes).

## Kill-gate results (backend seed 11)

### Test design
- **Test operators:** `A = R D R^dagger`, where `D = c0 + d1 Z0 + d2 Z1 + d3 Z0 Z1`.
  - Each qubit is rotated as `Z_q -> cos(phi_q) Z_q + sin(phi_q) X_q`.
  - This gives up to 9 Pauli terms that do not commute, so Trotter error is real, while the eigenvalues are known integers.
  - With `t0 = 2 pi / 2^m`, those integers lie on the QPE grid.
  - The 1-qubit identity term is split into two duplicates to exercise the merge.
- **Truth:** `|b>` comes from `b_prep` alone through `HYQ_EXACT_STATE`, and `x_exact = A^-1 b` from dense complex Gaussian elimination. `fidelity = |<x_exact|x_hhl>|^2 / |x_exact|^2`.

### Results

| System (eigenvalues) | n_tot | m | steps | C | Fidelity, exact | Fidelity, 4000 shots | p_succ exact / theory `C^2‖A^-1 b‖^2` | p_succ, shots |
|---|---|---|---|---|---|---|---|---|
| 1Q SPD {1, 2}, c0 = 1.5 | 4 | 2 | 8 | 1 | 0.999996 | 0.999724 | 0.27216 / 0.27241 | 0.26550 |
| 1Q indefinite {-1, 2}, c0 = 0.5 | 4 | 2 | 8 | 1 | 0.997044 | 0.997028 | 0.27111 / 0.27241 | 0.26475 |
| 2Q SPD {1, 2, 3, 4}, c0 = 2.5 | 6 | 3 | 8 | 1 | 0.999968 | 0.999625 | 0.16562 / 0.16398 | 0.16392 |
| 2Q indefinite {-2, -1, 1, 3}, c0 = 0.25 | 6 | 3 | 8 | 1 | 0.999604 | 0.999632 | 0.31984 / 0.31903 | 0.31800 |
| 2Q SPD {2, 3, 5, 7}, c0 = 4.25 | 7 | 4 | 16 | 2 | 0.999999 | 0.999305 | 0.20238 / 0.20212 | 0.20206 |
| 2Q indefinite {-5, -2, 3, 6}, c0 = 0.5 | 7 | 4 | 16 | 2 | 0.999966 | 0.999774 | 0.29009 / 0.29012 | 0.28822 |

- **Gate:** fidelity ≥ 0.96 on every row. The lowest value is 0.99703.
- **p_succ tolerance, exact mode:** 1% relative for 1Q and 2% for 2Q. The largest deviation is 1.0% (2Q SPD m = 3), so the margin is about 2x. The deviation is Trotter error at steps = 8; with a commuting A it vanishes (see below).
- **p_succ tolerance, shot mode:** 5% plus 4 binomial standard errors over `3^n × 4000` draws.
- **Shot-mode flags:** neither `HYQ_FLAG_EXACT` nor `HYQ_FLAG_SYNTHETIC_SHOTS` is set; these are real Z-basis COUNTS draws.
- **Commuting control:** an all-Z A with eigenvalues {1, 2, 3, 4} (6Q, m = 3, steps = 1) makes Trotter exact and puts the eigenvalues on the grid. HHL is then exact: fidelity 1.000000000000000, p_succ 0.104663868470205 against theory 0.104663868470205, and error 1e-15. This shows the circuit, the inverse QFT, the UCR_Y, the uncompute and the tomography are exact, and that the deviations above come from Trotterization alone.

### Depolarizing sweep (exact read-out, 2Q SPD, 6Q, m = 3, steps = 8)
The test wraps `ref_sim` in a Monte-Carlo Pauli-trajectory channel:
- After every gate, each qubit the gate touches gets a uniformly random X, Y or Z with probability p.
- Results are averaged over 200 trajectories, with common random numbers across p.
- The body has 3006 qubit-gate touches.

| p | Expected errors per trajectory | Fidelity | p_succ | report.error |
|---|---|---|---|---|
| 0 | 0 | 0.999968 | 0.16562 | 8.1e-05 |
| 1e-5 | 0.03 | 0.999961 | 0.16585 | 1.6e-02 |
| 3e-5 | 0.09 | 0.999939 | 0.16650 | 3.7e-02 |
| 1e-4 | 0.30 | 0.998758 | 0.17261 | 1.74e-01 |
| 3e-4 | 0.90 | 0.991252 | 0.19112 | 4.16e-01 |
| 1e-3 | 3.01 | 0.640975 | 0.22721 | 6.48e-01 |

Fidelity decays strictly and monotonically, and the gate checks that. At p = 0 the wrapper reproduces the noiseless fidelity to 1e-12. Noisy runs clear `HYQ_FLAG_NOISELESS`. `report.error = 1 - lambda_max` rises with p as well: it reports the mixedness of the post-selected state.

## Disclosures

1. **Palindromic slice order** (as in r007). Within every `U(t0)`, even slices visit the terms in ascending `(x, z)` order and odd slices in reverse. The gate content per term is exactly the brief's. Every copy of `U(t0)` is the same unitary, so `U(2^j t0) = U(t0)^(2^j)` holds exactly and the uncompute stays exact. This is stated in the source header and checked by `test_layout`.
2. **On-grid eigenvalues.** The gated systems have eigenvalues on the QPE grid, the textbook HHL regime. With off-grid eigenvalues, QPE leakage and reciprocal-angle binning bias the result. The test prints a diagnostic, not gated, for spectrum {1.3, 2.7} with C = 1:

   | m | Fidelity | p_succ | Theory p_succ |
   |---|---|---|---|
   | 2 | 0.655 | 0.830 | 0.170 |
   | 3 | 0.99993 | 0.208 | 0.170 |
   | 4 | 0.99921 | 0.198 | 0.170 |
   | 5 | 0.99898 | 0.196 | 0.170 |

   At m = 2, the eigenvalue 2.7 lies outside the grid's positive range (at most `2^(m-1)` = 2) and aliases to −1. When eigenvalues are off-grid, `values[0]` should not be read as `C^2‖A^-1 b‖^2`.
3. **Noise model.** The depolarizing model is a test-side Monte-Carlo wrapper, not a core channel: the ABI has no noise backend. It is gate-level, local and per touched qubit. At realistic hardware rates (about 1e-3 per qubit-gate), this 6Q HHL body already drops to fidelity 0.64, which is an honest picture of HHL depth.
4. **Shot-mode `report.error`** is clipped to 0 when the tomographic `lambda_max` exceeds 1 because of statistical noise (3 of 6 shot rows).
5. **Op budget.** The 2e7-op cap (`HH_MAX_OPS`) is my choice: about 2 GB of `hyq_op`. The brief does not fix one.
6. **Runtime.** The suite takes about 1.3 s normally, about 1.2 s under UBSan with gmalloc, and a few seconds under ASan.

## Runs
- [laptop-01 gcc, normal + ASan+UBSan, 169/0](../../../../../runs/20261223T220444Z-laptop-01-strike-hhl-gcc/summary.md)
- [laptop-02 clang, normal + ASan+UBSan, 169/0](../../../../../runs/20261223T220444Z-laptop-02-strike-hhl-clang/summary.md)
- [laptop-02 root ctest, 10/10](../../../../../runs/20261223T220504Z-laptop-02-strike-hhl-root-ctest/summary.md)
- Air: clang UBSan + libgmalloc, 169/0, run locally.

---

## Re-strike 1 (answers Carbon's `03_polemos` fail at `b64e21a`)

Defects #1–#3 are fixed in `alg/src/hhl.c`, and #4 (coverage) is closed in `alg/tests/test_hhl.c`.
- My suite runs **202 checks / 0 failures** on all three hosts (normal + sanitizers).
- **Carbon's probe `alg/tests/test_polemos_hhl.c` (unmodified): 171 hold / 0 broken** on Air (UBSan + gmalloc), laptop-01 (gcc ASan+UBSan) and laptop-02 (clang ASan+UBSan), with no sanitizer findings. The gate asked for 167/0; the probe now has 171 checks.
- Every original gate number is unchanged bit for bit.

| # | Finding | Fix | Regression in `test_hhl.c` |
|---|---|---|---|
| 1 | BLOCKER, Trap #30: unnormalized `hh_heig` | The matrix is scaled by `mx0 = max\|entry\|` before the sweeps (all-zero or non-finite input returns at once). Rotations skip `r <= 1e-30` on the scaled matrix. Eigenvalues are scaled back by `mx0`. | Carbon's subnormal-ρ feeds (`R[0,1] = mu + i mu`, `mu = DBL_TRUE_MIN`): ρ₁ and ρ₂ give the exact leading vector and `error = 1 - lambda_max`. `R(1)` and `R(1e308)` give the same vector (fidelity ≥ 1 - 1e-10). |
| 2 | MEDIUM: premature `2^m t0` / `lambda` overflow | `r = C / lambda_k = C 2^m t0 / (2 pi k_s)` is formed from `frexp` mantissas and `ldexp`, with `isnan` rejected. The clamp handles ±Inf. | `(sA, sC, t0/s)` at s = 5e-308 and 7e307 constructs, and gives the same `p_succ` and x as s = 1 (to 1e-12). |
| 3 | MEDIUM: `MT == 0` loop spin | The slice loop is guarded by `MT > 0`. | `A = 2.5 I`, `m = 12`, `trotter_steps = INT32_MAX` constructs immediately. |
| 4 | MEDIUM: coverage | Added tests for **n_sys = 3** (8Q) and **n_sys = 4** (9Q), **m = 1**, and an **off-grid sweep with t0 fixed at pi/4** (the grid refines as m grows). | Tables below. |
| notes | | The circuit-id `tag` is clamped (never 0, no wraparound over body plus `3^n` tail ids). `report` before the solve sets an error message. | |

**New coverage (seed 11, identical on all hosts).**

Eigenvalues {1..7} use per-qubit-rotated `A = c0 + sum d_q (cos phi Z_q + sin phi X_q)`, so X and Z on the same qubit do not commute.

| Case | Fidelity | p_succ (theory) |
|---|---|---|
| 3Q SPD, n_tot 8, m 4, exact | 1.000000 | 0.038445 (0.038442) |
| 3Q SPD, 4000 shots, 27 COUNTS items | 0.994702 | 0.038667 |
| 4Q SPD, n_tot 9, m 4, exact | 1.000000 | 0.038400 (0.038403) |
| m = 1, A = I | 1.000000000000000 | 0.25 = C² |

Off-grid {1.3, 2.7} with `t0 = pi/4` fixed:

| m | Fidelity | p_succ (theory 0.1705) |
|---|---|---|
| 3 | 0.999933 | 0.2079 |
| 4 | 0.986814 | 0.2012 |
| 5 | 0.999979 | 0.1752 |
| 6 | 0.999860 | 0.1780 |

The gate is fidelity ≥ 0.99 at m = 6. This replaces the frozen-Δλ reading of Disclosure #2. The original shrinking-t0 diagnostic is kept, labelled as such.

**One more disclosure.** My first fleet run of this re-strike had a bug in the test, not in `hhl.c`: the scale-invariance helper wrote a 5-value report (`1 + 2·2`) into 3-double stack arrays.
- laptop-01's ASan build caught it (`store ... insufficient space`, `test_hhl.c:407`).
- Air's UBSan -O1 layout showed it as a wrong comparison value.
- On laptop-02 the -O2 binary hung, so I killed my own process.

The arrays are now sized `1 + 2·DMAX`, and every host was re-run clean. The two runs below that show this are kept as a record.

**Runs (re-strike 1):**
- [laptop-01 gcc, first attempt (ASan catches the test overflow)](../../../../../runs/20261223T223701Z-laptop-01-restrike1-gcc/summary.md)
- [laptop-02 clang, first attempt (hung -O2 test binary, killed)](../../../../../runs/20261223T223701Z-laptop-02-restrike1-clang/summary.md)
- [laptop-01 gcc, normal + ASan, 202/0, probe 171/0](../../../../../runs/20261223T224759Z-laptop-01-restrike1-gcc2/summary.md)
- [laptop-02 clang, normal + ASan, 202/0, probe 171/0](../../../../../runs/20261223T224759Z-laptop-02-restrike1-clang2/summary.md)
- Air: UBSan + libgmalloc, suite 202/0, probe 171/0, run locally.
