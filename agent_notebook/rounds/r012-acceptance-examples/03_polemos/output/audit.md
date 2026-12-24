# `RE-AUDIT #1` — PASS (`acceptance/` + `examples/` @ `ce173cb`)

**Auditor:** Carbon (High) + Orchestrator (Neon) · **Date:** 2026-12-24 · **Target:** Claude Opus Hitman re-strike 1 (`ce173cb`)
**Verdict:** **PASS.** **0 `BLOCKER`, 0 `MEDIUM`, 1 cosmetic doc note** (`strike-report.md:57` prefaces that older §3–§7 body text outside rewritten §3.5 & §7.3 cites the first-strike `52`-arm/3Q figures). All of `B1`, `M1`–`M3`, and `NB1`–`NB6` resolved cleanly with **zero edits** to `include/hyq/`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`, or `py/`.

| Host / Toolchain | Acceptance (87 arms) | HHL 5Q `1q-c b=H` (`ctrl=0.6622`) | 10Q fused `t5/t1` | 12Q fused `t5/t1` | 10Q unfused | Examples |
|---|---|---|---|---|---|---|
| Air (clang 15, UBSan) | **`124/0`** (`55.3 s`) | `0.99892` / `0.99537` | `1.051` | **`0.988`** (`0.378 s`) | `3.796` | `4/4` (`O2 + UBSan` + Python) |
| `laptop-01` (GCC 11.4 + OpenMP + ASan) | **`124/0`** (`56 s`) | `0.99892` / `0.99537` | `1.086` | **`1.017`** (`0.287 s`) | `2.910` | `4/4` + `test-asan` |
| `laptop-02` (AppleClang 21 + ASan) | **`124/0`** (`46 s`) | `0.99892` / `0.99537` | `1.039` | **`0.992`** (`0.252 s`) | `3.953` | `4/4` + `test-asan` |

- `B1`: `t0 = pi / ||A||_1` (signed-QPE Nyquist safe), `4x3` 5Q sweep `median = 0.9759` (`12/12` beat no-inversion control; monotonic `m = 2 -> 3 -> 4`).
- `M1`: `c_molecule_vqe_skqd.c` adds equal-shot-budget (`2000` shots/group) HF and `7`-angle random controls.
- `M2`: `uint64_t` + `ULL` LCG (`*state >> 33` ISO C99 portable) + unconditional `sk`/`be` cleanup.
- `M3`: `runs/20261224T005701Z-laptop-01-accept-gcc-omp-asan/CONTEXT.md` synced to `status: fail` (`runs/_index.md` renders `(fail)`).
- `NB1`–`NB6`: All 6 resolved (4Q star non-identity `layout = [0, 3, 2, 1]` `ReadoutFix`, 600-draw random VQE control, `RT-QKLS` 200k-shot guard, `TABLE A1.3` ref-det row, `synthetic-heron-14q` fractional `RZZ` `PTM == DM`, `allow_nan=False` + `opt.h` dep).

---

# Cold Cross-Vendor `03_polemos` Audit — `r012-acceptance-examples` (`76b9fd4`)

**Verdict: `fail` (`1 BLOCKER`, `3 MEDIUM`, `6 NON-BLOCKING`).**
**Auditor:** Carbon (High, cold read-only) + Neon (3-host independent verification + `B1` probe reproduction).
**Target:** commit `76b9fd4` archived cleanly to `/tmp/hyq_r012_audit` across Air, `laptop-01`, and `laptop-02`.

## Empirical 3-Host Verification (`76b9fd4`)

| Host / Toolchain | Acceptance (52 arms) | 10Q fused `t5/t1` | 12Q fused `t5/t1` | 10Q unfused `t5/t1` | Examples |
|---|---|---|---|---|---|
| Air (clang 15, UBSan) | `99/0` (`55.2 s`) | `1.052` | **`1.001`** (`0.375 s`) | `3.749` | `4/4` (`O2 + UBSan` + Python) |
| `laptop-01` (GCC 11.4 + OpenMP + ASan) | `99/0` (`47.6 s`) | `1.091` | **`1.006`** (`0.289 s`) | `2.870` | `4/4` + `test-asan` |
| `laptop-02` (AppleClang 21 + ASan) | `99/0` (`37.9 s`) | `1.043` | **`1.003`** (`0.252 s`) | `3.939` | `4/4` + `test-asan` |

- **Zero library/header edits:** `git diff --name-only c9cd49b..76b9fd4` touches only `acceptance/`, `examples/`, `runs/`, and `r012/02_strike/output/`.
- **ICM hygiene:** `links.py` `592 files, 891 links, 0 broken`; `check_boundaries.py` `pass`.

---

## 1. Structured Findings

### `[B1] BLOCKER` — Gate A1.5 `a1_hhl` Violates `hyq_hhl`'s Signed Two's-Complement QPE Nyquist Bound (`|lambda|_max * t0 <= pi`), Inverting `lambda = +3` as `-1`
- **Citations:** `acceptance/run_acceptance.py:278-290, 295-301`; `agent_notebook/rounds/r012-acceptance-examples/02_strike/output/strike-report.md:116-127, 248`.
- **Mechanism:** `hyq_hhl` decodes the `m`-qubit QPE clock register in **signed two's complement** `k_s in [-2^{m-1}+1, +2^{m-1}]` (supporting indefinite Hermitian systems). On `m = 2`, bins `k = 1, 2` map to `+1, +2`, while **`k = 3` maps to `k_s = -1`**. Positive eigenvalues therefore require **`|lambda|_max * evolution_time <= pi`** (NOT `< 2*pi`).
- `run_acceptance.py:278-287` uses `evolution_time = 2 * math.pi / 4 = pi / 2`:
  - On the gated system (`2I - 0.5 Z_0 - 0.5 X_1`, eigenvalues `{1, 2, 2, 3}`), `lambda_3 = +3` has phase `1.5 * pi > pi`, wrapping to `k_s = -1`.
  - **Empirical reproduction (Air):**
    - `strike |b>` (`0.316%` weight on `lambda = 3`): `ctrl = 0.9655`, `HHL_fid = 0.993741` (already `>= 0.96` with zero inversion!)
    - `|11>` (`50%` `lambda = 2`, `50%` `lambda = 3`): `ctrl = 0.9615`, **`HHL_fid = 0.015385`**
    - `(|v_1>+|v_3>)/sqrt(2)` (`50%` `lambda = 1`, `50%` `lambda = 3`): `ctrl = 0.8000`, **`HHL_fid = 0.200000`**
  - On the non-commuting system (`lambda_max = 2.873`), `2.873 * pi / 2 = 1.436 * pi > pi` also aliased past signed Nyquist, causing `strike-report.md:248` to wrongly conclude more clock bits hurt fidelity (`0.878` at `m=4`, `0.868` at `m=5`).
  - **Empirical fix proof (a priori Pauli 1-norm `||A||_1 = 3.05 < 3.2 -> t0 = pi / 3.2`):**
    - Non-commuting `m=2, shots=0`: **`fid = 0.995821 >= 0.96`** (`surv = 0.2559`)
    - Non-commuting `m=2, shots=4096`: **`fid = 0.990454 >= 0.93`** (`surv = 0.2544`)
    - Non-commuting `m=3, shots=0`: **`fid = 0.999379`** (`surv = 0.6118`)
    - Non-commuting `m=4, shots=0`: **`fid = 0.999970`** (`surv = 0.5177`)
- **Required fix:** Use a signed-Nyquist-valid `evolution_time <= pi / ||A||_1` in `a1_hhl` on an input `|b>` placing genuine weight across all active eigenvalues (ideally with no-inversion `fidelity(b, A^-1 b) < 0.90` so HHL demonstrates real spectral inversion), gate cleanly at `>= 0.96` / `>= 0.93`, and correct `strike-report.md` §3.5 & §7 item 3.

### `[M1] MEDIUM` — Missing Equal-Shot-Budget Control & Asymmetric `x0` in `examples/c_molecule_vqe_skqd.c:163-165, 215` (Honesty Rule #2)
- `ex` (`shots = 0`) and `sh` (`shots = 2000`, `1,210,000` shots) start at `x0 = 0.0` (HF `-1.1167 Ha`), while `ctl` is pinned at `x0 = 2.2` (`+0.2816 Ha`) and runs only at `shots = 0` (`0` shots). Add an equal-shot-budget untrained random control at `shots = 2000` and symmetric initialization (or both HF `x0 = 0.0` and multi-draw random-angle controls at matching `0` and `2000` shots).

### `[M2] MEDIUM` — Non-Portable `unsigned long` `seed >> 33` C99 UB & Missing SKQD Error-Path Cleanup (`examples/c_molecule_vqe_skqd.c:160, 180-182, 192`)
- Replace `unsigned long` + `ul` with `uint64_t` + `ULL` (`seed >> 33` is UB on ILP32/LLP64 where `unsigned long` is 32-bit).
- Free `sk` and `be` on lines 180–182 error `return 1;`.

### `[M3] MEDIUM` — Stale `status: pass` in `runs/20261224T005701Z-laptop-01-accept-gcc-omp-asan/CONTEXT.md:4` and `runs/_index.md:126`
- `check.md:1` correctly says `fail: acceptance 98/1 ...`, but `CONTEXT.md:4` still says `status: pass` and `runs/_index.md:126` indexes it as `(pass)`. Change `CONTEXT.md:4` to `status: fail` and re-run `python3 -I _tools/index.py runs`.

### Non-Blocking Notes (`NB1`–`NB6`)
- **`NB1`:** `A2.1` `ReadoutFix` circuit routes to identity `layout = [0, 1, 2]` on Ourense; using a 4Q star `Circuit(4, 0).x(0).x(2).x(3).cx(3, 0).cx(3, 1).cx(3, 2)` exercises a genuinely non-identity `layout = [0, 3, 2, 1]`.
- **`NB2`:** `A1.1`/`A2.3` untrained VQE control freezes one `x0` (`sigma0 = 1e-12`); cold check confirmed all trained arms beat 600-draw uniform random search (`best = 1.2220`).
- **`NB3`:** Add a loose regression assertion on `A1.4` `RT-QKLS` `shots = 200000` (e.g., `< med / 3`).
- **`NB4`:** Print `<ref|H|ref> - E0` (`14.572 mHa`) as its own row in `TABLE A1.3`.
- **`NB5`:** Exercise native fractional `RZZ` on `synthetic-heron-14q` in `A2` (cold probe confirmed `|PTM - DM| <= 1.33e-15`).
- **`NB6`:** Add `allow_nan=False` to outer `json.dump(...)` (`run_acceptance.py:708`) and transitive `../include/hyq/opt.h` dep in `examples/Makefile`.

---

## 2. Re-Strike Gate

1. Fix **`B1`** (`acceptance/run_acceptance.py` + `strike-report.md` §3.5 & §7 item 3), **`M1`–`M2`** (`examples/c_molecule_vqe_skqd.c`), and **`M3`** (`runs/20261224T005701Z-laptop-01-accept-gcc-omp-asan/CONTEXT.md` + `runs/_index.md`). Zero edits to `include/`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`, or `py/`. *(Optionally fold in `NB1`–`NB6`.)*
2. Re-verify `make test-acceptance`, `make test-examples` (Air UBSan), and `test-asan` (`laptop-01`, `laptop-02`), plus `links.py` (`0 broken`) and `check_boundaries.py` (`pass`).
3. Note for `04_aufhebung`: promote **Traps #40–#42** (`hyq_hhl` signed QPE Nyquist bound `|lambda|_max * t0 <= pi`, 2-fold `(1, 3)` `HYQ_ZNE_EXPONENTIAL` `14.7x` variance vs `LINEAR` `5.0x`, and `ReadoutFix` `HYQ_AVERAGES`-only + `dispatch.py` `set -o pipefail`).
