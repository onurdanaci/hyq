pass: r020a-py-circuit-draw-tap RE-AUDIT #1 on 3227c08 (code 423cfcd) — all 8 findings (BLOCKER-01/02, MEDIUM-01..03, NON-BLOCKING-01..03) resolved; 31/31 Carbon adversarial probes pass; 3-host Helium matrix green (test_draw 186/0 Air w/ mpl, 184/0 stdlib-only on Air/laptop-01/laptop-02; test-py 149/0; cal 517+67; qaoa 591+59; check_boundaries pass; links.py 0 broken on Air); zero C/C++ or frozen HYQ_ABI=3 edits.

Report: [audit.md](audit.md)

---

Initial audit verdict (e74f761 / 924498a), kept for the record:

fail: r020a-py-circuit-draw-tap 03_polemos FAIL on e74f761 (924498a) — 2 BLOCKER (BLOCKER-01 CircuitTap closed-compiler & lazy tap.native Trap #38 crash after `with` block; BLOCKER-02 Backend.eval_averages/eval_counts accept NaN/Inf theta & overflowing scale*theta+shift triggering Trap #48 |11...1> shot collapse with HYQ_OK) + 3 MEDIUM (MEDIUM-01 PythonQpuBackend clobbers inner HyqError.rc to HYQ_E_BACKEND; MEDIUM-02 NativeSnapshot.from_native_ptr tests q1 < 0 instead of TWO_QUBIT_GATES + omits CSR NULL guard; MEDIUM-03 hyq.draw function shadows hyq.draw submodule) + 3 NON-BLOCKING.
