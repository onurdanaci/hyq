# `r013-sim-superop-2n` — `01_brief` (Carbon-Vetted)

- **Owner:** Orchestrator (Neon) + Carbon (High) · **Assigned `02_strike`:** Claude Opus Hitman · **Auditor `03_polemos`:** Carbon
- **Hard Constraint:** **ZERO edits** to `include/hyq/*.h` (`HYQ_ABI = 3` frozen) or any folder outside `sim/` (plus stamped run records in `runs/` and `02_strike/output/`).
- **Goal:** Implement the fast computational-basis column-major `vec(rho)` superoperator engine **`HYQ_SIM_SUPEROP_2N = 5`** in `sim/`, giving sampling-based algorithms (`SKQD`, `HHL`, Krylov) direct $O(2^n)$ diagonal extraction -> readout confusion -> multinomial sampling (zero WHT overhead) with $k$-rail L2 cache blocking, 8-wide outer SIMD, OpenMP, and upper-triangle Hermitian tile mirroring.
- **Fleet:** Verify on Air (Apple Clang 15, UBSan — **NO ASan**, Trap #23), `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`, Linux GCC 11.4 + OpenMP, ASan+UBSan+LSan), `laptop-02` (`danac001@surf-macbookpro`, AppleClang 21, ASan+UBSan), and optionally `delftblue` (verified `login01.delftblue.tudelft.net`, 32-core Xeon Gold 6226R, eduVPN). **NEVER use `snellius`.**

---

## 1. File Layout & Minimal `hyq_sim.cpp` Hook Lines (Law 1: `< 8k` Tokens)

- Put the new engine in **`sim/src/superop_2n.hpp`** (~220 LOC), `#include`d by `sim/src/hyq_sim.cpp` (~35 lines of dispatch wiring). Both root `Makefile` and `CMakeLists.txt` automatically compile it into `build/libhyq.{dylib,so}` with zero build-system changes outside `sim/`.
- Targeted `sim/src/hyq_sim.cpp` hook lines (do NOT need to read all 1,455 lines):
  - `36` (`MAX_PTM_Q = 13, MAX_DM_Q = 11, MAX_SV_Q = 26` -> add `MAX_SUPEROP_Q = 13`)
  - `791` (`expect`: treat `HYQ_SIM_SUPEROP_2N` identically to `HYQ_SIM_DENSITY_MAT`)
  - `858` (`probs_ro`: direct `st.v[c + (c << st.n)].real()` diagonal extraction + readout confusion)
  - `1000`, `1097` (`lim` / `maxq` -> `MAX_SUPEROP_Q`)
  - `1043`, `1063`, `1081` (noiseless/noisy/twirl-sample dispatch; **change `st = one;` at `:1072` to `st = std::move(one);`** to avoid a 1 GB copy!)
  - `1399`, `1413` (enable `HYQ_SIM_SUPEROP_2N` in **both** `hyq_sim_noiseless_new` and `hyq_sim_noisy_new`; keep `HYQ_EXACT_STATE` returning `HYQ_E_UNSUPPORTED` on non-`NATIVE_SV` per `:903`).
- **Authorized existing test edit:** Update `sim/tests/test_sim.c:430` where `hyq_sim_noiseless_new(HYQ_SIM_SUPEROP_2N, 0, 1) == NULL` is asserted; keep `SCALUQ_SV`, `QULACS_SV`, and `TRAJECTORIES` asserting `NULL`.

---

## 2. Exact Technical Requirements (Carbon-Vetted)

1. **Column-Major `vec(rho)` & Exact 2-Rail Bit Ordering:**
   - State `st.v` has $4^n$ complex `double`s, index `r + (c << n)` for $\rho_{r,c}$, rail $q = (q, q+n)$.
   - In `gate_unitary`, `superop_of_kraus(K, 2)`, and `superop_of_ptm(R, 2)` (`hyq_sim.cpp:132,234,687`), wire `0` (`q0`) is bit `0`, superop index $s \in \{0..15\}$ is `r + (c << 2)` = `(r_q0, r_q1, c_q0, c_q1)`.
   - Inside a local $2k$-bit SoA block (`idx = r + (c << k)`, `a = loc[q0]`, `b = loc[q1]`):
     `t0 = 1ULL << a`, `t1 = 1ULL << b`, `t2 = 1ULL << (a + k)`, `t3 = 1ULL << (b + k)`,
     `off[s] = ((s&1)?t0:0) + ((s&2)?t1:0) + ((s&4)?t2:0) + ((s&8)?t3:0)`,
     row-major `out[dst] = sum_{src} S2[16 * dst + src] * in[src]`.
2. **AOT Fusion & Sparse-Real 2-Rail Fast Path (`fuse_superops == 1`):**
   - **1-rail $4\times 4$ complex $S_1$:** Absorb `b.idle[w]` (with `T2`/`T2star` per `HYQ_OP_FLAG_DD_PULSE`), gate unitary, `overrot_axis`/`overrot_angle_rad`, and 1Q noise (`DEPOL_FIRST`, `THERMAL_FIRST`, `DIRECT_PTM`) **before** flushing into any 2Q op.
   - **2-rail $4\times 4$ unitary (`U` row $\times U^*$ col):** Permutation fast path for `CX`, `SWAP`, etc. on noiseless or unfused pure-unitary ops.
   - **2-rail $16\times 16$ complex $S_2$:** Do **NOT** assume 1-nonzero monomial rows in the computational basis (Pauli-twirled 2Q Cliffords have **4 nonzeros/row = 64/256** due to bit flips!). Compress each $S_2$ offline into a **sparse list of nonzero `(dst, src, re, im)` entries** plus an **`is_real` flag** (`max |Im(S2)| == 0`, halving complex mul from 4 FMAs to 2 FMAs).
   - **Same-pair 2Q fusion:** Fuse consecutive same-pair 2Q ops into one $S_{\text{fused}} = S_{\text{next}} \cdot S_{\text{prev}}$ (`cm_mul(S_next, S_prev, 16)`, later op on left!) whenever `(l0, l1)` orientation matches, `(!noisy || twirl_samples == 0)`, and the second op has `idle[0] == 0 && idle[1] == 0` (collapsing `fold = 1, 3, 5` into **1** operator!).
3. **Hermitian Mirroring & Numerical Hygiene:**
   - All valid noise orders (including `DIRECT_PTM` with real finite CPTP `gst_ptm1`/`gst_ptm2`) are strictly Hermiticity-preserving; upper-triangle tile mirroring (`R0 <= C`, cache-line tiles `Q = 16`, skipped when `o == 0`) is unconditionally valid.
   - Enforce **`v[c + (c << n)].imag(0.0)`** for $c = 0..2^n-1$ after each group's mirror pass (and when `o == 0`) to eliminate FP imaginary drift on diagonals.
4. **OpenMP Portability, UBSan Cleanliness & OOM Safety:**
   - Wrap `#include <omp.h>` and all `#pragma omp` in `#ifdef _OPENMP`; honor `nthreads > 0` via `num_threads(nt)`.
   - Replace `(double*)&re[c * K + r]` pointer-punning from `seed/superop_engine.cpp` with direct vector subscripting **`re[c * K + r][l]`** (UBSan-clean!).
   - **`MAX_SUPEROP_Q = 13`** (`1.0 GB` complex); catch `std::bad_alloc` as **`HYQ_E_MEMORY (-6)`**.
   - **CRITICAL `cache_block_qubits` clamp:** Clamp internal block size to **`k_eff = std::max(std::min({kmax, n, 7}), std::min(2, n))`** (`<= 2 MB/thread`; default `6` = `512 KB/thread`), and **pre-allocate per-thread scratch `thr_re[nt], thr_im[nt]` OUTSIDE `#pragma omp parallel`** so `cache_block_qubits = 10` can never OOM/`std::terminate()` inside OpenMP!

---

## 3. Quantitative Kill Gates

1. **Cross-Engine Accuracy (`<= 1e-12`):** `HYQ_SIM_SUPEROP_2N` matches both `HYQ_SIM_DENSITY_MAT` and `HYQ_SIM_PTM_PAULI` to **`<= 1e-12`** on exact `<P>` (`shots = 0`) and readout-dressed probabilities across:
   - All `noise_order` (`DEPOL_FIRST`, `THERMAL_FIRST`, `DIRECT_PTM`), `two_q_noise_model` (`CORRELATED_DEPOL`, `LOCAL_DEPOL`), `cp_policy` (`STRICT`, `CLIP_AER`, `RESCALE_TIME`).
   - `fuse_superops in {0, 1}`, `twirl_samples in {0, 4}`, `overrot_axis` (`NONE`, `XY`, `Z`), `T > 0`, `idle_before` (`T2`/`T2star` DD), non-Clifford `RZZ`, `PAULI_ROT`, and `fold in {1, 3, 5}`.
   - Noiseless `HYQ_SIM_SUPEROP_2N` matches `HYQ_SIM_NATIVE_SV` to **`<= 1e-12`**.
2. **`HYQ_COUNTS` Determinism & Parity:**
   - **Self-determinism (ABI Rule §5):** Bitwise-identical `HYQ_AVERAGES` and `HYQ_COUNTS` across `nthreads in {1, 2, 4}`, batch splitting, and repeated runs at the same `seed`.
   - **Cross-engine parity:** Passes Pearson $\chi^2$ ($p > 10^{-3}$) vs `DENSITY_MAT`, with total variation at identical seed `<= 1` boundary shot (zero fake ULP-straddle failures).
3. **Performance Gates (1 warmup + median of `>= 5` hot repeats):**
   - **10Q speedup:** On a 10Q, ~120-gate noisy circuit (`shots = 10000` `HYQ_COUNTS` + `shots = 0` `HYQ_AVERAGES`), `SUPEROP_2N` (`fuse_superops = 1, cache_block_qubits = 6`) achieves **`>= 4x` speedup over unfused `HYQ_SIM_DENSITY_MAT`**.
   - **12Q zero-extra-cost folding (`fold = 1, 3, 5`):** On a 12Q noisy circuit (`fuse_superops = 1, twirl_samples = 0`), **`t_med(fold=5) / t_med(fold=1) <= 1.60`** (vs unfused `fuse_superops = 0` scaling `>= 2.5x`).
4. **Sanitizers & Edge Cases:**
   - `test_sim` and `test_polemos_sim` pass cleanly on Air (UBSan), `laptop-01` (GCC ASan+UBSan+LSan), and `laptop-02` (AppleClang ASan+UBSan).
   - Verify `cache_block_qubits = 10` runs safely without OOM/crash; `nqubits = 14` returns `HYQ_E_ARG`/`HYQ_E_UNSUPPORTED` (not crash); `HYQ_EXACT_STATE` returns `HYQ_E_UNSUPPORTED`.
   - Also verify root `make test-py` still passes (since `libhyq.{dylib,so}` picks up `SUPEROP_2N` automatically).
   - `python3 -I _tools/links.py` reports `0 broken`; `python3 _tools/check_boundaries.py` returns `pass`.
