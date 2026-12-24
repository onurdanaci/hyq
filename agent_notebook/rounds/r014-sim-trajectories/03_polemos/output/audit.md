# Cold `03_polemos` **RE-AUDIT #1** Report — Phase 6B `r014-sim-trajectories` (`666e12a`)

## Verdict: **`PASS`**

Both `BLOCKER-01` and `BLOCKER-02` (as well as `NON-BLOCKING-02`) from the cold audit on `6c0ecce` are cleanly, completely, and provably resolved in **`666e12a`** (`29ba01e..666e12a`) with zero regressions, zero new edge cases, and zero out-of-scope edits. All four `brief.md` §4 kill gates and all four Polemos adversarial probes (`P1`–`P4`) pass across Air (UBSan), `laptop-01` (GCC 11.4 + OpenMP + ASan+UBSan+LSan), and `laptop-02` (AppleClang 21 + ASan+UBSan).

---

## 0. Three-Host Verification Matrix (`666e12a`)

Clean `git archive 666e12a` at `/tmp/hyq_r014_restrike1`:

| Host | Toolchain / Sanitizers | `test_sim` | `test_polemos_sim` | `polemos_r014_probes.c` (`P1`–`P4`) | `bench-traj` (18Q, 128 traj) | `test-py` |
|---|---|---|---|---|---|---|
| **Air** (local) | Apple Clang 15, UBSan | `48,552/0` | `13/13` | **`PASS (0/4 failed)`** (0 UBSan) | `0.109 s` (`0.85 ms/traj`) | `149/0` |
| **`laptop-01`** | Ubuntu 22.04, GCC 11.4 + OpenMP, ASan+UBSan+LSan | `48,552/0` | — | **`PASS (0/4 failed)`** (0 ASan/UBSan/LSan) | `0.209 s` (`1.63 ms/traj`) | `149/0` |
| **`laptop-02`** | macOS, AppleClang 21, ASan+UBSan | `48,552/0` | — | **`PASS (0/4 failed)`** (0 ASan/UBSan) | `0.061 s` (`0.47 ms/traj`) | `149/0` |

Identical output from [polemos_r014_probes.c](../../../../../sim/tests/polemos_r014_probes.c) (compiled strictly with `-std=c99 -pedantic -Wall -Wextra -Werror`) across all three hosts:

```text
[P1 tj_chan Bell T1] DM <ZZ>=0.50000 | TRAJ QWC=0.50670 (sd=0.0061) | Bern=0.50560 (sd=0.0061) | P(00)=0.62550 (exact 0.62500)
[P2 analytic_shots trace loss] DM <Z0>=0.99999 | TRAJ analytic <Z0>=1.00000 (sd=0.00001)
[P3 tj_kraus 1Q DIRECT_PTM] DM <ZZ>=0.25000 | TRAJ <ZZ>=0.25340 (sd=0.0068)
[P4 Trap #33 subnormal Jacobi 1Q DIRECT_PTM] DM <X0>=0.18993 | TRAJ <X0>=0.19950 (sd=0.0069)
POLEMOS R014 PROBE: PASS (0/4 failed)
```

---

## 1. Line-by-Line Verification of Re-Strike #1 Fixes (`29ba01e..666e12a`)

1. **`BLOCKER-01` — Unitary-Pending & Unit-Norm Invariant (`sim/src/trajectories.hpp:250-266, 311-315, 344-345`):**
   - Verified by induction over all `TState` transitions:
     - `init_zero()` initializes `||v||_2^2 = 1` and `pend[q] = I_2` (`pid[q] = true`).
     - `tj_gate` (1Q `U` / `Vu * U`, or 2Q `U (P_0 \otimes P_1)` with `reset1(l0), reset1(l1)`) and `tj_pauli` ($X, Y, Z$) apply or fold strictly unitary operators, preserving $P_q^\dagger P_q = I_2$ for all $q$ and $\|v\|_2^2 = 1$.
     - `tj_chan` (`S.fold(q, M); S.flush(q);`): identity skips (`u < c.w`) still exit in $O(1)$ without touching `v`; on a jump (`u >= c.w`), `fold` sets `pid[q] = false` and `pend[q] = M P_q`, and `flush` immediately applies `M P_q` to `v` (preserving $\|v\|_2^2 = \mathrm{Tr}(M^\dagger M \, \mathrm{rp}) = p_k / p_k = 1$) and resets `pend[q] = I_2`.
     - `tj_kraus`: for `d == 2`, `S.fold(t.l0, M); S.flush(t.l0);` immediately flushes the 1Q jump and resets `pend[l0] = I_2`; for `d == 4`, `tj_kraus` is always immediately preceded by 2Q `tj_gate(S, t)`, which guarantees `pend[l0] = pend[l1] = I_2` while all spectator wires $q \notin \{l_0, l_1\}$ satisfy $P_q^\dagger P_q = I_2$.
   - No un-flushed non-unitary `pend[q]` path remains anywhere in [trajectories.hpp](../../../../../sim/src/trajectories.hpp), and 18Q Heron benchmark speed is unchanged (`0.109 s` Air, `0.061 s` `laptop-02`, `0.209 s` `laptop-01`).

2. **`BLOCKER-02` — Scale-Safe Complex Hermitian Jacobi (`sim/src/trajectories.hpp:74-112`):**
   - `mx0` normalization and finiteness guard (`!(mx0 > 0.0) || !std::isfinite(mx0)`) map every component into `[-1.0, +1.0]` without overflow or underflow; eigenvalues rescale by `mx0` on exit.
   - Subnormal guard and symmetric zeroing (`if (!(r > 1e-30)) { A[p,q] = 0.0; A[q,p] = 0.0; continue; }`) keep every surviving pivot well above `DBL_MIN`, preserve exact Hermiticity, perturb eigenvalues by `< 1e-29 * mx0`, and prevent stalled convergence.
   - Phase renormalization (`ph /= std::abs(ph)`) tightens `|ph| = 1` to `<= 0.5 ULP`.

3. **`NON-BLOCKING-02` & Regression Test Coverage (`sim/src/trajectories.hpp:145, 254-255, 420, 547`, `sim/tests/test_sim.c:1163-1201`):**
   - All four literal `24` array bounds/loops now use `MAX_TRAJ_Q`, and `kraus_of_ptm` guards `std::max(1e-15, se[m])` in `S^{-1/2}`.
   - `test_traj_bell_jumps()` permanently guards $O(1)$ per-wire jump rates (`1 - w >= 0.3`) on an entangled Bell pair across QWC, `analytic_shots == 1`, and `HYQ_COUNTS` $\chi^2$ (`min chi2 p = 0.670`).
   - `links.py`: `700 files, 1052 links and inputs checked, 0 broken`. `check_boundaries.py`: `pass`. Scope strictly inside `sim/`, `runs/`, and `02_strike/output/`.

---

## 2. Final `brief.md` Kill Gates Table (`666e12a`)

| Kill Gate (`brief.md` §4) | Status | Verification Evidence (`666e12a`) |
|---|---|---|
| **1. Statistical parity across all noise modes** (`|mean_traj - mean_exact| <= max(4*sqrt(var), 0.015)`, `HYQ_COUNTS` $\chi^2$ $p > 10^{-3}$) | **`PASS`** | `test_sim` (`48,552/0` across Air, `laptop-01`, `laptop-02`, including `test_traj_bell_jumps`) + [polemos_r014_probes.c](../../../../../sim/tests/polemos_r014_probes.c) **`PASS (0/4 failed)`** on all 3 hosts. |
| **2. Bitwise cross-thread determinism & ABI rejections** | **`PASS`** | Bitwise identical across `nthreads 1/2/4` and `1 vs default (16)` on `laptop-01`; all ABI error codes and Honesty Rule #1 flags verified. |
| **3. 18Q noisy execution gate (`< 2.0 s`)** | **`PASS`** | Air `0.109 s`, `laptop-01` `0.209 s`, `laptop-02` `0.061 s`. |
| **4. Regressions & workspace hygiene** | **`PASS`** | `test_polemos_sim` `13/13`, `test-py` `149/0`, `links.py` `0 broken`, `check_boundaries.py` `pass`, zero edits outside `sim/`, `runs/`, and `02_strike/output/`. |

---

## 3. Prior Cold Audit History (`6c0ecce` — **`FAIL`**, resolved in `666e12a`)

- **`[BLOCKER-01]`** (`sim/src/trajectories.hpp:301, 331` on `6c0ecce`): unflushed non-unitary 1Q Kraus jumps in `tj_chan` and `tj_kraus` (`d == 2`) broke partial-trace unitarity — `P1` QWC `<ZZ>=0.26190` vs `0.50000`, `P2` analytic `<Z0>=0.95990` vs `0.99999`, `P3` 1Q `DIRECT_PTM` `<ZZ>=0.08790` vs `0.25000`. **Closed in `666e12a`.**
- **`[BLOCKER-02]`** (`sim/src/trajectories.hpp:73-103` on `6c0ecce`): Trap #33 subnormal complex Jacobi non-unitarity regression in `herm_eig` — `P4` `<X0>=0.56910` vs `0.18993`. **Closed in `666e12a`.**
- **`[NON-BLOCKING-02]`** (hardcoded `24` and unguarded `1/sqrt(se[m])`): **Closed in `666e12a`.**
- **`[NON-BLOCKING-01]`** (5 open design choices from `strike-report.md` §1) and **`[NON-BLOCKING-03]`** (pre-existing `rang()` eval order in `test_sim.c`): verified harmless / noted.
