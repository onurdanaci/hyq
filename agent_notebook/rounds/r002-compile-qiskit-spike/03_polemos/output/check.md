fail: 8/12 adversarial compile probes broken (4 hold, 8 broken) on both MacBook Air and laptop-01 GCC 11.4 ASan: incomplete hw validation + npairs signed overflow (P01), QASM3 emits inf/nan with HYQ_OK (P02), trailing spectator idle dropped (P03), virtual_rz=0 SX fold scaling 2->8 ops (P06), CZ+PRX+RZ rejected (P07), opt_level=0 fails to absorb twirl Paulis 5->9 ops (P08), path[256] truncation on 300q (P11), fold=INT32_MAX OOM-kill rc=137 (P12); plus Qiskit C P1_CACHE/qk_param_str/qk_aff & zyz near-pi findings in audit.md.

Evidence: audit.md (same folder). Reproduce: `sh compile/tests/run_polemos_compile.sh`.
laptop-01 ASan record: runs/20261223T184426Z-laptop-01-polemos-probes-asan-gcc/summary.md.
Re-run gate: 12 hold / 0 broken on Air, laptop-01 ASan, and laptop-02 ASan (built-in + QISKIT_C_ROOT=~/hyq_work/deps/qiskit-2.6.3/dist/c).
