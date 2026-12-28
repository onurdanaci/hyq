# r026a Aufhebung — Synthesis (`PASS 0/0/0`)

- **Closed:** `2026-12-28` (`r026a-alg-dqe`, `include/hyq/dqe.h`, `alg/src/dqe.c`, `alg/tests/test_dqe.c`)
- **Final Strike Commit:** `3585081` (re-strike 1 by `claude-opus-hitman` answering `5461261`)
- **Final Polemos Verdict:** `pass` (**`0 BLOCKER, 0 MEDIUM, 0 NIT`**) by cold **Gemini Carbon (High)** re-auditor
- **ABI:** Frozen `HYQ_ABI = 3` (`core.h`, `device.h`, `opt.h`, `compile.h`, `sim.h`, `alg.h`, `py/hyq/_abi.py`) untouched; `include/hyq/dqe.h` byte-identical to blueprint §4.1 (`128 B` & `88 B` LP64, `39/39` `sizeof`/`offsetof` verified).

## Closed Findings (`5/5` Resolved)
- **`MEDIUM-01` (`RESOLVED`):** `hyq_dqe_eval_round` checks `backend->abi == HYQ_ABI` and validates `cooled_circuit` before `backend->run`; `dq_reply_ok` enforces finite `cost.seconds >= 0.0` on both `eval_round` and `feed`.
- **`MEDIUM-02` (`RESOLVED`):** `dq_wval` computes quadrature weights strictly from dimensionless products (`alpha = 1e-300 .. 1e300` clean: `ERF <= 6.44e-15`, `GAUSSIAN <= 1.10e-14`); `drift_steps > INT32_MAX` guard applies only when `coherent_drift == 1`.
- **`NIT-01`–`NIT-03` (`RESOLVED`):** `BATCH_ALL` `converged` resets on uphill/downhill jump; `dq_bind_init` canonicalizes `-0.0` to `+0.0`; `Makefile:199` includes `include/hyq/dqe.h` in `build/header_check.stamp`.

## Verified Counts
- **`Air` (`arm64` clang UBSan + Guard Malloc):** `test_dqe` **`172/0`**, `probe_reaudit` **`477/0`**.
- **`laptop-01` (`x86_64` GCC 11.4 ASan+UBSan+LSan):** `test_dqe` **`172/0`**, `probe_reaudit` **`477/0`**, **`0` bytes leaked**, CUDA `compute-sanitizer` memcheck clean.
- **`laptop-02` (`arm64` clang ASan+UBSan):** `test_dqe` **`172/0`**.
- **Deviations & Errata:** Deviation `#1` approved (`dqe.h` defaults preserved verbatim; `G2`/`G3` tuned pool/`tau`/`gap_est` disclosed); `9` blueprint errata (`E1`–`E9`) cataloged in `03_polemos/output/audit.md` §5 for `r026c` Wave 2.
