fail: header-freeze blockers H1 (hyq_backend has no cost-quote slot, so hyq_run's "stop BEFORE exceeding budget" breaks through zne: max_circuits=4 -> total.circuits=6) and H2 (no seed/twirl-instance in hyq_compile_options/hyq_compile_fn, violating keyed-RNG rule 5); plus 16/24 adversarial core probes broken, incl. 4 crashes (record & readout_fix NULL-deref on failed items, replay heap write on hostile nobs, ref COUNTS shots*8 malloc overflow) and silent wrong answers (out-of-range Pauli masked to identity in ref_sim and readout_fix, replay shape mismatch -> HYQ_OK)

Evidence: audit.md (same folder). Reproduce: `sh core/tests/run_polemos.sh` -> "8 hold, 16 broken".
Linux ASan (alice3, GCC 14.3): strike suite pass; polemos probes 8 hold / 16 broken (same as macOS).
Re-run gate: 24 hold / 0 broken on macOS AND alice3 ASan + H1/H2 decided in 04_aufhebung.
