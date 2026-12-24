# `r018-jupyter-tutorials` — Cold Carbon (High) `03_polemos` Audit Summary

- **Auditors (cross-vendor Carbon High):**
  - `1239f9d1`: `_tutorial_utils.py` (STO-3G H2O RHF/CAS(4e,4o) & 4Q QNP GateFabric) — **`PASS`**
  - `1209d77f`: `4.3` (`HHL`), `4.4` (`VQLS`), `4.5` (`RT-QKLS`, `RE-AUDIT #2`) — **`PASS`**
  - `2afcebac`: `4.6` (`QKD`/`SKQD`/`VQE`, `RE-AUDIT #1`), `4.1` (`VQE H2O CalBundle`, `RE-AUDIT #1`), `4.2` (`QAOA M_8/Exact-Cover`, `RE-AUDIT #1`), plus `glossary/` & `wiki/` QAOA refresh — **`PASS`**

## Key Audit Catches Resolved Before `PASS`
- **`_tutorial_utils.py`:** Replaced free-fermion 2Q `append_givens` (`0.000 mHa` Thouless trap) with 4Q QNP GateFabric (`QNP_PX` + `QNP_OR`, `4.441e-16` err) + per-item `make_routed_readout_fix()`.
- **`4.1`:** Switched `Cell 7` from `scipy.optimize` to `hyq.COBYLA`/`SPSA` matching C-loop (`delta=0.000e+00`).
- **`4.3`–`4.6`:** Fixed `4.3` `shots=0` ZNE & unrouted layout; `4.4` Honesty Rule #5 answer-blind `loss_fn` & 29 routed layouts; `4.5` indefinite 4Q shift & Trap #9 5-seed crossover; `4.6` fair `HF+rand` control & `C=70` QWC `qpu_equivalent=True`.
- **`4.2` (`BLOCKER-01` & `MEDIUM-01` caught & resolved in `RE-AUDIT #1`):** Added `merge_cost_terms()` matching `alg/src/qaoa.c:356-370, 429-446` (`160` raw → `27` merged `8 Z + 19 ZZ`, cutting Heron 2Q depth `1,206 → 552` / `603` twirled, lifting `EC hw=4` to `0.3271–0.3359` above `0.2734` white noise and `P(z*=75)` to `0.0073–0.0107`); added Heron `+24`-`CZ` (`84 → 108`, `+28.6%`) `RZZ`-lowering tax explanation vs Eagle `108 ECR`; added `shots`/`2q`/flags prints & `cost_v.shots == 2048` + `is_qpu_equivalent` assertions; added `SPSA` & greedy query notes and fixed `-0.0000`.
- **`glossary/` & `wiki/` QAOA refresh:** Verified against `include/hyq/qaoa.h`, `alg/src/qaoa.c`, `py/hyq/algorithms.py`, and `_shared/traps.md` (`#48`/`#49`), including `NULL` vs `HYQ_E_NUMERIC` clarification and `QAOA` equal-budget classical control row.

## Final Verdict
- All 6 notebooks (`4.1`–`4.6`), `_tutorial_utils.py`, `glossary/`, and `wiki/` are **`PASS`** with `0` open `BLOCKER` or `MEDIUM` findings.
