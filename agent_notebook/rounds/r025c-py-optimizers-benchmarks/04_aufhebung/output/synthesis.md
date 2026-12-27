# `r025c-py-optimizers-benchmarks` — `04_aufhebung` Synthesis (`PASS 0/0/0` — `38/39` `done`)

**Final Verdict:** `PASS (0/0/0)` — **Python bindings & cross-algorithm shootout closed**, preserving stdlib-only `py/hyq`, `HYQ_ABI = 3`, `opt/`, `alg/`, and `qising` untouched.

## Delivered Surface
- **`py/hyq/optimizers.py`** (`15`-struct import-time `_layout_check()`, Trap `#38` borrow counts, Trap `#47` strict parsing incl. `(str, bytes, bytearray, memoryview)` rejection, `owns_*` locked in `_HIDDEN`), re-exports in `py/hyq/__init__.py`, enum constants in `py/hyq/{adaptive,excited}.py`.
- **`py/tests/test_optimizers.py`** (`153/0` Air & `laptop-02`; `169/0` CUDA `laptop-01` RTX 3050 Ti — `15/15` `C == Python loop` bitwise parity, `7` algos × `5` backends, `22` positive referee checks, `r025b` `B1`/`B2` regressions).
- **`examples/vqa_optimizer_shootout.py`** (registered in `examples/{README,CONTEXT}.md`): equal-budget untrained random control + `E(x0)` row, measured `c_per_e` & 2-point linear probe budgeting, `flags`/`qpu_equivalent`/`2Q gates` in stdout & `--json`, honest 10Q exact (`<= 0.48` vs `5.56`) & 6Q 256-shot sampled tables.

## Audit Evolution (`d4c2b6f+d9e48c4+78a5007` → `fd54587+27445c6`)
- **`AUDIT #1` (`FAIL 1/2/3`):** core `py/hyq/optimizers.py` clean (`0` ABI/memory/UAF defects); flagged shootout random control + `flags`/`qpu_equivalent` (`B1`), unequal circuit/shot budgets (`M1`), `0%` positive tests for 4/16 APIs + finite-bound `LBFGS` (`M2`), and `N1`–`N3`.
- **`RE-AUDIT #1` (`PASS 0/0/0`):** all `6/6` items + `r025b` coupling regressions verified clean across all 3 hosts (`py-opt3` runs).
