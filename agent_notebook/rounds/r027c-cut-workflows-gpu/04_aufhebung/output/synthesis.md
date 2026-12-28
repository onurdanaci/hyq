# r027c Aufhebung — Synthesis (`PASS 0B / 0M / 1N`)

- **Closed:** `2026-12-28` (`r027c-cut-workflows-gpu`, `examples/cut_forge_workflows.py`, `examples/Makefile`, `examples/CONTEXT.md`)
- **Final Strike Commit:** `0267915` (re-strike 1 by `claude-opus-hitman` answering `d33c9d6`)
- **Final Polemos Verdict:** `pass` (**`0 BLOCKER, 0 MEDIUM, 1 NIT`**) by cold **Gemini Carbon (High)** re-auditor
- **ABI & Scope:** Frozen `HYQ_ABI = 3` and `include/hyq/cut.h` untouched; strict stdlib/sibling `sys.meta_path` firewall (`0` third-party or `qising` imports); `120/120` (`240/240` across 2 consecutive runs) C handles closed pre-GC; `0` banned domain words.

## Closed Findings (`3/3` Resolved)
- **`MEDIUM-01` (`CLOSED`):** `probe()` reads `f.energy_var` (`examples/cut_forge_workflows.py:820`), and `gpu_parity()` (`lines 869-876`) strictly requires all `6/6` shot quantities — including Track (a) `"W1 forged E"` — to have positive variance on CPU and GPU and agree within `3.5 sigma` (`max = 1.69 sigma`, forged `1.51 sigma` on `RTX 3050 Ti`; hostile mutation probes confirm fail-closed rejection).
- **`MEDIUM-02` (`CLOSED`):** Section `N` (`G6`, `lines 772-790`) includes Track (a) `"W1 forged E (4Q, Track a)"` wrapped in `ReadoutFix(4)` (`20,000` shots: `0.17 sigma` on Air, `0.13 sigma` on `laptop-01`, `+- 7.2 mHa` vs Track (b) `W1 4+4` `+- 451.3 mHa`).
- **`NIT-01` (`CLOSED`):** Static `ReadoutFix(m)` slice vs compiler physical-layout routing comment (`hyq.providers.slice_physical_readout`) added at `lines 775-778`.
- **All `7/7` Strike Disclosures ACCEPTED:** W3 exact two-sided Krylov Gram vs non-variational Toeplitz shortcut (`-7.719420 < E_0`), honest W1 block-VQE (`18.84 mHa`) & `4x2Q` reporting, W2/W3 non-forged scope, W4 `EDGES4` `4x2Q` `k_cuts=3` graph, CPU-default + GPU-parity split vs `HYQ_USE_GPU=1`, append-only aborted memcheck record, and live re-verification against `r027b` v3 (`6ec6dab`).

## Verified Physics & Fleet Numbers (`0267915`)
- **W1 (8Q Active-Space VQE, 185-term blocked-JW):** `E_FCI = -74.99542977 Ha` (`3.41e-13 Ha` vs Tutorial `4.1`); forged `k = 3` reaches `-74.99412077 Ha` (`1.3090 mHa < 1.6 mHa` above FCI); `4Q+4Q` cut matches forged to `3.7e-13 Ha` and reaches `1.3090 mHa`; `4x2Q` matches uncut to `<= 1.4e-13 Ha`.
- **W2 (8Q VQLS):** `\kappa(A) = 17.584968`; fidelity **`0.977535`** (`5.10x` best of `768` random draws); `|cut - 8Q| <= 2.5e-15`.
- **W3 (8Q RT-QK):** Exact two-sided `CTRL_BOTH` cut Gram stays variational (`-7.217007 >= -7.448788`), removing **`48.19%`** error (`|cut - 8Q| <= 4.9e-14`).
- **W4 (8Q Multi-Cluster QAOA Max-Cut):** `p = 1` ratio **`0.8988`**, `p = 2` ratio **`0.9429`** (`|cut - 8Q| <= 1.2e-14`); `4x2Q` over `MuxBackend(4 x 3Q)` ratio `0.8225` (`|cut - 8Q| <= 6.2e-15`).
- **Fleet (`Air` + `laptop-02` + `laptop-01` `RTX 3050 Ti`):** Air default `13.1 s` (`HYQ_USE_GPU=1` fail-closed `rc = 1`, `make test-examples` `rc = 0`); `laptop-01` default `318.9 s`, deterministic CPU-vs-GPU `<= 4.3e-14` noiseless / `<= 1.4e-14` Ourense, `TRAJECTORIES` `6/6 <= 1.69 sigma`, `compute-sanitizer --tool memcheck --leak-check full` **`0 errors, 0 bytes leaked`**.
- **Non-blocking `NEW-NIT-01`:** optional `math.isfinite` guard in `gpu_parity()` for pure-Python mock injection (unreachable on real `hyq` C backends, which enforce `HYQ_E_NUMERIC`).
