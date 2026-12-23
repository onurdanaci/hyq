fail: re-audit #1 narrow: (R1) hyq_run returns HYQ_OK with total.circuits=6 > max_circuits=1 when a backend's billed cost exceeds its quote (probe run_lying_quote; violates abi-rules §6), and (R2) HYQ_ABI still 2 after hyq_backend gained `quote` and hyq_compile_fn gained `twirl_instance` (stale layouts pass the abi check)

Evidence: audit.md "RE-AUDIT #1". Re-strike closed H1-H3 and C1-C13: wave-1 24/24 hold; wave-2 8/9 hold (quote==billed across 7 wrapper chains, exact replay budget edge, Prony variance == numeric Jacobian).
macOS: 32 hold / 1 broken. alice3 GCC 14.3 ASan: strike suite pass; probes 32 hold / 1 broken.
Re-run gate: `sh core/tests/run_polemos.sh` -> 33 hold / 0 broken on macOS AND alice3 ASan, plus HYQ_ABI == 3.
