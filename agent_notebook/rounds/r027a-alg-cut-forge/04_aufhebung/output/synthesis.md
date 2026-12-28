# r027a Aufhebung — Synthesis (`PASS 0B / 0M / 1N`)

- **Closed:** `2026-12-28` (`r027a-alg-cut-forge`, `include/hyq/cut.h`, `alg/src/{cut_internal.h,cut.c,forge.c}`, `alg/tests/test_cut.c`)
- **Final Strike Commit:** `619c345` (v2 by `claude-opus-hitman` answering `32befa7`)
- **Final Polemos Verdict:** `pass` (**`0 BLOCKER, 0 MEDIUM, 1 NIT`**) by cold **Gemini Carbon (High)** re-auditor
- **ABI:** Frozen `HYQ_ABI = 3` untouched; `include/hyq/cut.h` (`22` exports, `7` zero-pad LP64 structs `72/80/48/80/88/104/72 B`, `-Wpadded -Werror` C99/C++17 clean, `0` mutable globals) unchanged in `6e498d4..619c345`.

## Closed Findings (`9/9` Resolved)
- **`BLOCKER-01` (`CLOSED`):** `mux_t` deep-copy arena (`dbuf`/`ubuf`/`off`) eliminates aliased/shared-inner result clobbering & ASan `heap-use-after-free` across mixed `AVERAGES`/`COUNTS`/`EXACT_STATE` batches.
- **`BLOCKER-02` (`CLOSED`):** `hyq__cu_angles_ok` + sticky `bvqe_t.nonfinite` catch Trap `#48` `scale * theta` overflow across `forge.c` & `hyq_cut_block_vqe_new` (`0` silent `+-Inf` collapses).
- **`BLOCKER-03` (`CLOSED`):** `sig >= 1e-12 * mx` floor removes `32/32` false `is_psd = 0` reports on multi-cut `CPM` (`k_cuts = 1, 2, 3`) while preserving genuine violations (`G4.1`, `G4.2`) and borderline `is_psd = -1`.
- **`MEDIUM-01`–`03` & `NIT-01`–`03` (`CLOSED`):** over-width `HYQ_E_UNSUPPORTED`, `mux_quote`/`mux_run` `UINT64_MAX` + `cost.seconds` checks, per-step `SM.6` `copysamples` draws, `SCHRODINGER && copysamples > 0` refusal, compass TR disclosure, `28` new regression checks.

## Verified Counts
- **`Air` (Apple clang 15 UBSan + Guard Malloc):** `test_cut` **`887/887`**, `probe_reaudit` **`309/309`**.
- **`laptop-01` (GCC 11.4 ASan+UBSan+LSan):** `test_cut` **`887/887`**, `probe_reaudit` **`309/309`**, **`0` bytes leaked**.
- **`laptop-02` (Apple clang 21 ASan+UBSan):** `test_cut` **`887/887`**.
- **Non-blocking `NIT-R01`:** cosmetic defensive `n < 1` guard note in `mux_keep` (`cut.c:1563-1567`) for malformed raw structs paired with non-validating mocks.
