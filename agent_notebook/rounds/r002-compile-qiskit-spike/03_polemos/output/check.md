fail: RE-AUDIT #1 (77b4434) — built-in 15 hold / 1 broken (Air, laptop-01 GCC ASan, laptop-02 Clang ASan); Qiskit C 2.6.3 14 hold / 2 broken (laptop-02 ASan). All 12 Wave-1 probes (after fixing P07 UAF & P11 init_dev+3-chain in probe) plus P13 & P16 hold; remaining blockers: P1_CACHE=4 thrash drifts layout under qk_transpile (P14, Qiskit C), qk_routable 3+1 packing false positive returns -4 instead of -2 (P15, Qiskit C), parametric 1Q rejected on pure CZ+PRX without HYQ_RZ + qk_pass1:822 reverse SWAP (P15).

Evidence: audit.md (same folder). Reproduce: `sh compile/tests/run_polemos_compile.sh`.
Striker suites pass on Air (23,966,066 checks), laptop-01 GCC ASan (23,966,066 checks), and laptop-02 Qiskit C 2.6.3 ASan (17,016,488 checks).
Re-run gate: 16 hold / 0 broken on Air, laptop-01 ASan, and laptop-02 ASan (built-in + QISKIT_C_ROOT=~/hyq_work/deps/qiskit-2.6.3/dist/c).
