pass

- Kill gate `R002 KILL GATE: PASS`, 0 failures: 11,520 compiles per host (3 directed topologies × opt 0..3 × twirl on/off × fold {1,3,5} × twirl_instance {0,1,2} × all 2^4 computational + Clifford preps × rebound θ). Worst global-phase-aligned ‖Δψ‖ is 1.7e-14 with the built-in Pass 1 and 1.6e-12 with Qiskit C `qk_transpile`; gate ≤ 1e-10. Worst ancilla leak 6.2e-14; gate ≤ 1e-12.
- Exact 3×/5× folded counts, invariant `layout[]`, zero `PAULI_ROT`, all 2Q ops on directed edges, QASM3 sizing and DD emission verified.
- `make -C compile test` exits 0. `test-asan` exits 0 on laptop-01 (gcc 11.4 ASan+UBSan+LSan) and laptop-02 (clang 21 ASan+UBSan, both Pass 1 paths). `test-ubsan` + Guard Malloc exits 0 on the Air. `check_boundaries.py` passes. Root `ctest` passes 5/5.
- Qiskit C spike passes on laptop-02 with zero libpython. Qiskit C 2.6.3 was built from source because the fleet card was inaccurate; see strike-report.md.
- Open: alice3 ASan not run (the ALICE gateway timed out at strike time), to be added as a run record when it is reachable. Proposed trap: `qk_transpile` is non-deterministic across calls; mitigated by the Pass 1 cache.
