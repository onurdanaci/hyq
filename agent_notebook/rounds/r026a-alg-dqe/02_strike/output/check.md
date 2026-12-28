pass: r026a re-strike 1 answers Polemos `5461261` (0 BLOCKER, 2 MEDIUM, 3 NIT). All five findings are fixed with regressions; header and ABI are untouched.
- MEDIUM-01: `hyq_dqe_eval_round` checks `backend->abi` and validates the cooled circuit (NaN / inf angle → `HYQ_E_NUMERIC`, malformed op → `HYQ_E_ARG`) before any request. `dq_reply_ok` refuses non-finite or negative `cost.seconds` on both the `eval_round` and `feed` paths.
- MEDIUM-02: quadrature weights are built from dimensionless products, so the drift-0 cooled state is unchanged to ≤ 2.6e-15 for α from 1e-100 to 1e156 (ERF and GAUSSIAN). The drift-step guard applies only when `coherent_drift = 1`.
- NIT-01 (`BATCH_ALL` converged), NIT-02 (`-0.0` canonical) and NIT-03 (`dqe.h` header-check prerequisite) are fixed.
- Tests: `test_dqe` 146 → 172 checks. Against the pre-fix `dqe.c`, 20 of the new checks fail.
- Fleet: 172/0 on laptop-01 (gcc ASan+UBSan+LSan, CTest, memcheck 0 errors / 0 leaks), laptop-02 (clang ASan+UBSan) and Air (UBSan + Guard Malloc). Root `make test` and the alg suite pass on all three.
- Original strike: G2 and G3 still need the disclosed non-default pool / tau / gap_est (Deviation 1, approved by the audit). G5 is committed in r026b `py/tests/test_dqe.py`.
- `HYQ_ABI = 3` and `include/hyq/dqe.h` untouched; boundaries clean.
- Runs: `20261228T115034Z-laptop-01-dqe3-restrike-laptop01`, `20261228T115037Z-laptop-02-dqe3-restrike-laptop02`, `20261228T115043Z-local-dqe3-restrike-air`.
