# r012 · `04_aufhebung` Synthesis — Full-Stack Acceptance & Domain Examples (Blueprint Complete)

- **Status:** `done` (2026-12-24)
- **Targets:** [`acceptance/run_acceptance.py`](../../../../../acceptance/run_acceptance.py), [`examples/Makefile`](../../../../../examples/Makefile) (consumer-only; zero edits to `include/hyq/*.h` at `HYQ_ABI = 3` or any library)
- **Final commit verified:** `ce173cb` (re-strike 1 by Claude Opus Hitman; `RE-AUDIT #1` `PASS` by Carbon + Neon)

## Summary of Cycle

1. **`01_brief` (`c9cd49b`):** Carbon-vetted spec fixing unimplemented `SUPEROP_2N` -> `HYQ_SIM_DENSITY_MAT`, `MAX_PTM_Q=13`/`MAX_DM_Q=11`, macOS `dyld` relative `install_name` rule, Trap #23 UBSan/ASan split, and Trap #39 2-fold `(1, 3)` `>= 30k`-shot ZNE arm.
2. **`02_strike` (`76b9fd4`):** Built `acceptance/` (6 algs + 3 `hardware_configs/` + 10Q/12Q `PTM_PAULI` fold scaling) and `examples/` (`c_hydraulic_vqls.c`, `c_molecule_vqe_skqd.c`, `py_ourense_qkernel.py`, `py_fault_tolerant_vqe.py`), passing `99/0` (52 arms) + `4/4` examples on 3 hosts.
3. **`03_polemos` cold audit (`f2cea0c`):** Failed on `B1` (`a1_hhl` signed-QPE Nyquist aliasing `+3 -> -1`), `M1`–`M3` (`c_molecule_vqe_skqd` equal-shot control, `unsigned long >> 33` UB, stale `laptop-01` run status), and `NB1`–`NB6`.
4. **Re-strike 1 (`ce173cb`) & `RE-AUDIT #1`:** Resolved `B1`, `M1`–`M3`, and all `NB1`–`NB6`. Verified **`124/0` (87 arms)** + **`4/4` examples** (+ `test-asan` on `laptop-01` & `laptop-02`) with zero sanitizer/leak hits:
   - HHL 5Q (`t0 = pi / ||A||_1`): `1q-c b=H` (`ctrl=0.6622`) -> **`0.99892`** exact / **`0.99537`** at `4096` shots; `4x3` sweep `median = 0.9759` (`12/12` beat control).
   - 12Q `PTM_PAULI` (`k=6`, twirled monomial) `t5/t1`: **`0.988`** (Air), **`1.017`** (`laptop-01`), **`0.992`** (`laptop-02`), vs 10Q unfused **`2.91–3.95`**.

## Traps Promoted to `_shared/traps.md`

- **Trap #40:** `hyq_hhl` signed two's-complement QPE Nyquist bound (`|lambda|_max * t0 <= pi`, NOT `< 2*pi`).
- **Trap #41:** 2-fold `(1, 3)` `HYQ_ZNE_EXPONENTIAL` `14.7x` equal-shot variance penalty vs `HYQ_ZNE_LINEAR` `5.0x`.
- **Trap #42:** `ReadoutFix` corrects `HYQ_AVERAGES` only (`HYQ_COUNTS` pass through) & piped `dispatch.py` commands require `set -o pipefail`.

## Milestone

**All Phases 0–5 (`r001`–`r012`) are now `done` at `HYQ_ABI = 3` frozen, with 42 empirically tested traps documented in `_shared/traps.md`.**
