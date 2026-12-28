pass

- **Re-Audit #1 Verdict (`3585081` answering `5461261`):** `PASS` (`0 BLOCKER, 0 MEDIUM, 0 NIT`) by fresh cold Gemini Carbon (High) (`a321642b`).
- **Closed Findings (`5/5`):**
  - `MEDIUM-01`: `hyq_dqe_eval_round` checks `backend->abi == HYQ_ABI` (`Trap #22`), validates `cooled_circuit` ops/qubits/masks/angles via `dq_cooled_ok` (`HYQ_E_NUMERIC` on non-finite constant `shift` per `Trap #48`; `HYQ_E_ARG` on structural defects per `Trap #19`) before issuing any request, and `dq_reply_ok` enforces finite `rep->cost.seconds >= 0.0` (`HYQ_E_BACKEND`) on both `hyq_dqe_eval_round` and `alg->feed` (accepting `-0.0` and `+0.0`).
  - `MEDIUM-02`: `dq_wval` builds quadrature weights `ds * f(s)` strictly from dimensionless products (`|u| < 1e-8` Taylor guard, `z = sig * s`, `0.5 * a +- 0.5 * b`), preserving `coherent_drift = 0` scale invariance across `alpha = 1e-300..1e300` (`1Q ERF` `max_diff <= 6.44e-15`, `1Q GAUSSIAN` `<= 1.10e-14`; `2Q TFIM` `1e-300..1e200` `<= 3.40e-14`; exact `s = 0` referee match `<= 1e-15`), and gates `!(drift_steps <= INT32_MAX)` -> `HYQ_E_MEMORY` strictly on `coherent_drift == 1` (zero float-cast UB).
  - `NIT-01`: `HYQ_DQE_EVAL_BATCH_ALL` clears mid-batch `converged` when broken by a later uphill/downhill jump (`converged == 0`) and sets `converged == 1` when a `>= stall_rounds` plateau ends at the final checkpoint.
  - `NIT-02`: `dq_bind_init` canonicalizes `-0.0` to `+0.0` (`signbit == 0` across all `shift`/`scale` slots in Mode A and Mode B).
  - `NIT-03`: `Makefile:199` includes `include/hyq/dqe.h` in `build/header_check.stamp` prerequisites.
- **Header & ABI Status:** `HYQ_ABI = 3` and `include/hyq/dqe.h` untouched (`0` diff lines in `00aabc3..3585081`; `39/39` `sizeof`/`offsetof` checks verified).
- **Independent Sanitizers & Probes (`/tmp/r026a_reaudit/`):** `test_dqe` `172/0` and fresh `probe_reaudit` `477/0` pass under Apple clang `UBSan` + Guard Malloc (`Air`) and GCC 11.4.0 `ASan+UBSan+LSan` (`laptop-01`, `0` leaks).
- **Firewalls:** `_tools/check_boundaries.py` `pass`; `_tools/links.py` `1829 files, 3508 links, 0 broken`; banned domain words `0` hits; `9` blueprint errata (`E1`–`E9`) preserved in `audit.md` §5 for `r026c` Wave 2.
