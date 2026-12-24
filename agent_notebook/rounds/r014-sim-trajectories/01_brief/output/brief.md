# `r014-sim-trajectories` — `01_brief` (Carbon Pre-Vetted)

- **Owner:** Orchestrator (Neon) + Carbon (High) · **Assigned `02_strike`:** Claude Opus Hitman · **Auditor `03_polemos`:** Carbon
- **Hard Constraint:** **ZERO edits** to `include/hyq/*.h` (`HYQ_ABI = 3` frozen) or any folder outside `sim/` (plus stamped run records in `runs/` and `02_strike/output/`).
- **Goal:** Implement **`HYQ_SIM_TRAJECTORIES = 7`** in **`sim/src/trajectories.hpp`** (`#include`d by `sim/src/hyq_sim.cpp`; root `Makefile` already watches `$(wildcard sim/src/*.hpp)`) for **`n > 14Q` noisy simulation** (up to `MAX_TRAJ_Q = 24`) with $O(1)$ identity-first Kraus skips, right-whitened `DIRECT_PTM` Choi Kraus sets, Honesty Rule #1 flag discipline, and bitwise-identical OpenMP execution across `1..32` threads.
- **Fleet:** Verify on Air (UBSan, **NO ASan**, Trap #23), `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`, GCC 11.4 + OpenMP + ASan+UBSan+LSan), `laptop-02` (`danac001@surf-macbookpro`, AppleClang 21 + ASan+UBSan), and optionally `delftblue` (`login01.delftblue.tudelft.net`, `--mem-per-cpu=3900M` per Trap #44). **NEVER use `snellius`.**

---

## 1. Exact Mathematical Specs (Carbon-Vetted)

### 1.1 Cancellation-Free Identity-First 1Q Kraus Set (`p >= 0`, Both Orders, `T2 == 2*T1`, `tau -> 0`)
- Because $K_0 = \sqrt{w}\, I_2$, Born probability $P(K_0) = w$ is **strictly state-independent** and `u_draw < w` skips touching the $2^n$ statevector in **$O(1)$** with zero renormalization!
- Do NOT sample 1Q depol and relaxation separately, and do NOT compute $(1-u)(1-d) - c^2$ directly. With $\lambda = 1 - p$, $(u, d, c)$ from `composed_udc`, and $\eta = -\mathrm{log1p}(-p) + \tau(2/T_2 - 1/T_1) \ge 0$:
  - `dac_p = (lam > 0 && eta > 0) ? -lam * exp(-tau / T1) * expm1(-eta) : 0.0`
  - `omc = -expm1(log1p(-p) - tau / T2)`
  - `num = dac_p + u * d`, `s_kr = dac_p + omc * omc`
  - If `s_kr <= 1e-300`: `w = 1.0`. Else: `w = min(1.0, num / s_kr)`, `k10 = (omc - u) / sqrt(s_kr)`, `k11 = (d - omc) / sqrt(s_kr)`.
- On jump (`u_draw >= w`): scan $|\psi\rangle$ in **one** linear pass for $N_0 = \sum_{(i\gg q)\&1=0}|\psi_i|^2$, $N_1 = \sum_{(i\gg q)\&1=1}|\psi_i|^2$. Then $p_1 = k_{10}^2 N_0 + k_{11}^2 N_1$, $p_2 = u N_0$, $p_3 = d N_1$ ($w + p_1 + p_2 + p_3 \equiv 1$):
  - $K_1$: scale $q=0$ by $k_{10}/\sqrt{p_1}$ and $q=1$ by $k_{11}/\sqrt{p_1}$;
  - $K_2$ (`|1><0|`): $\psi_{i|2^q} \leftarrow \psi_i / \sqrt{N_0},\ \psi_i \leftarrow 0$;
  - $K_3$ (`|0><1|`): $\psi_i \leftarrow \psi_{i|2^q} / \sqrt{N_1},\ \psi_{i|2^q} \leftarrow 0$.
- **AOT 1Q unitary pre-fusion:** Fuse zero-error virtual `HYQ_RZ` (`s->vrz == 1`) + physical 1Q unitary $U$ + offline coherent `overrot` $V(\delta)$ into one $2\times 2$ unitary before each physical 1Q noise check.

### 1.2 2Q Noise, Pauli Twirling (`twirl_samples`), & Right-Whitened `DIRECT_PTM` Choi Kraus
- **`CORRELATED_DEPOL`:** 2Q depol has state-independent $w_2 = 1 - \frac{15}{16}p_2$ ($O(1)$ skip!) + 15 unitary 2Q Paulis ($p_2/16$ each, zero norm scan), composed before (`DEPOL_FIRST`) or after (`THERMAL_FIRST`) two per-wire 1Q identity-first relaxation channels.
- **`LOCAL_DEPOL`:** Two independent per-wire composed 1Q identity-first channels (`1 - p.lamL`).
- **Pauli twirling (`HYQ_OP_FLAG_TWIRL_2Q`):**
  - `twirl_samples == 0`: precompute exact 16 Pauli probabilities $q_b = \frac{1}{16}\sum_{a=0}^{15} (-1)^{\langle a,b\rangle_{\text{symp}}} N_{16}[a,a]$ offline from `p.N16`'s diagonal (clamp tiny `-1e-15` to `0`, normalize). Every twirled 2Q noise step is a state-independent 16-Pauli draw with $O(1)$ identity skip $q_0$!
  - `twirl_samples > 0`: assign trajectory `t` to pre-compiled plan `smp = (int)(t % (uint64_t)ns)` matching `cost_of()`.
- **`DIRECT_PTM` (`gst_ptm1` / `gst_ptm2`):** Build Choi matrix $J$ ($d \in \{2, 4\}$), diagonalize offline via scale-safe Hermitian Jacobi (Trap #33), clip `eig_m = max(0.0, lam_m)`, unpack $(\tilde{K}_m)_{o,i} = \sqrt{\text{eig}_m}(v_m)_{i d + o}$ sorted descending, and **right-whiten $K_m = \tilde{K}_m S_{\text{tp}}^{-1/2}$** where $S_{\text{tp}} = \sum_m \tilde{K}_m^\dagger \tilde{K}_m$ so $\sum_m K_m^\dagger K_m \equiv I_d$ to `1e-16`.

---

## 2. Honesty Rule #1 & ABI Contracts

1. **`hyq_sim_noiseless_new(HYQ_SIM_TRAJECTORIES, ...)` -> return `NULL`** (`test_sim.c:430` stays unchanged!).
2. **`shots == 0` on `HYQ_SIM_TRAJECTORIES` -> return `HYQ_E_UNSUPPORTED (-2)`** in `check_item()` (both `quote()` and `run()`). `HYQ_EXACT_STATE` -> `HYQ_E_UNSUPPORTED (-2)`.
3. **`HYQ_COUNTS` (`shots > 0`):** 1 trajectory per shot -> draw 1 bitstring from $|\psi^{(t)}|^2$ -> map via `cx.lmap` -> per-wire `(ru[k], rd[k])` readout bit-flip -> histogram (**`HYQ_FLAG_EXACT` and `HYQ_FLAG_SYNTHETIC_SHOTS` both clear**, `qpu_equivalent == True`).
4. **`HYQ_AVERAGES` (`shots > 0`, `cost.shots += it.shots`):**
   - `analytic_shots == 0` & all terms across `obs[0..nobs-1]` are QWC: rotate scratch copy of $|\psi^{(t)}\rangle$ into joint QWC basis (`H` on `X`, `SDG; H` on `Y`; zero gates when all-`Z`), draw 1 bitstring + readout flips per trajectory, accumulate integer outcome histogram, two-pass mean + sample variance (**`HYQ_FLAG_SYNTHETIC_SHOTS` clear**, `qpu_equivalent == True`).
   - `analytic_shots == 0` & non-QWC multi-term `obs`: per non-identity term Bernoulli $\pm 1$ draw with $p_+^{(t)} = (1 + \text{expect\_ro}(\psi^{(t)}, cx, x, z))/2$ -> **set `HYQ_FLAG_SYNTHETIC_SHOTS`**.
   - `analytic_shots == 1`: evaluate exact `expect_ro(psi_t)` per trajectory (within-traj variance $\frac{1}{N^2}\sum_t (1 - e_t^2)$ + between-traj sample variance) -> **set `HYQ_FLAG_SYNTHETIC_SHOTS`**.

---

## 3. OpenMP Determinism & `MAX_TRAJ_Q = 24` Memory Safety

- **`MAX_TRAJ_Q = 24`** (`256 MB`/thr at 24Q, `64 MB`/thr at 22Q, `4 MB`/thr at 18Q). When `opts.nthreads == 0 && n >= 21`, cap default `nt_eff` so `nt_eff * (16ULL << n) <= 2 GB` (honoring explicit `opts.nthreads > 0`).
- **Pre-allocate `thr_sv[nt_eff]` OUTSIDE `#pragma omp parallel`** so `std::bad_alloc` returns `HYQ_E_MEMORY (-6)` cleanly instead of `std::terminate()`.
- **Stateless keyed RNG:** `key6(seed ^ TAG, req_id, item_idx, traj_idx, op_idx, sub_idx)`.
- **Order-independent reductions (never OpenMP `reduction(+:double)`!):**
  - Histograms (`HYQ_COUNTS` / QWC `HYQ_AVERAGES`): merge per-thread integer `unordered_map<uint64_t, uint64_t>` into sorted `std::map<uint64_t, uint64_t>` -> two-pass FP mean/variance over sorted keys.
  - Continuous accumulators (`analytic_shots == 1` / non-QWC): fixed chunks `B = 4096`, `#pragma omp parallel for` writes `chunk_buf[0..B-1]`, sequential Welford update in `0..B-1` order.

---

## 4. Quantitative Kill Gates

1. **Statistical parity across all noise modes:** At `shots = 20,000` on 3Q–5Q circuits covering `{DEPOL_FIRST, THERMAL_FIRST (T > 0), DIRECT_PTM}`, `{CORRELATED_DEPOL, LOCAL_DEPOL}`, `{CP_CLIP_AER, CP_RESCALE_TIME}`, `overrot_axis`, `idle_before` (`T2`/`T2star`), `fold in {1, 3}`, and `twirl_samples in {0, 4}`, `|mean_traj - mean_exact| <= max(4.0 * sqrt(var_traj), 0.015)` vs `PTM_PAULI`/`DENSITY_MAT`/`SUPEROP_2N`, and `HYQ_COUNTS` Pearson $\chi^2$ $p > 10^{-3}$.
2. **Bitwise cross-thread determinism & ABI rejections:** `nthreads in {1, 2, 4}` produces **bitwise-identical** `mean`, `var`, `keys`, `counts`; `shots == 0` and `HYQ_EXACT_STATE` return `HYQ_E_UNSUPPORTED`; `CP_STRICT` sub-floor returns `HYQ_E_CALIBRATION (-7)`; `hyq_sim_noiseless_new(HYQ_SIM_TRAJECTORIES, ...)` returns `NULL`.
3. **18Q noisy execution gate (`n > 14Q` target):** 18-qubit noisy circuit (~60 gates, `shots = 128` trajectories, `4 MB`/thread) completes in **`< 2.0 s`** across Air (UBSan), `laptop-01` (ASan+UBSan+OpenMP), `laptop-02` (ASan+UBSan), and optionally `delftblue` (`--mem-per-cpu=3900M`).
4. **Regressions & hygiene:** Existing `test_sim`, `test_polemos_sim`, `test-py` pass; `links.py` `0 broken`; `check_boundaries.py` `pass`; zero edits outside `sim/`, `runs/`, and `02_strike/output/`.
