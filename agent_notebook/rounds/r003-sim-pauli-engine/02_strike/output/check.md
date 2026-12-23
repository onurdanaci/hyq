pass

- `PTM_PAULI` vs `DENSITY_MAT` (independent Kraus/superop referee, brute-force twirl): worst 1.75e-14 over 108 noise configs (DEPOL/THERMAL/DIRECT × CORRELATED/LOCAL × CLIP_AER/RESCALE_TIME × OVERROT NONE/XY/Z × twirl × T>0 × T2/T2star idles) × fold {1,3,5} × 30 observables. Gate ≤ 1e-12.
- Identical fused `kind=2` count at fold 1/3/5, and identical walltime.
- `hyq_readout_fix_new(sim)` inversion err 4.4e-16. CP_STRICT returns sticky -7 naming Q1 and Q4. `NATIVE_SV` vs `ref_sim` 5.6e-16. WHT COUNTS chi² p = 0.65. `quote()==run()` on circuits, shots and 2Q gates.
- `make -C sim test` passes on the Air, laptop-01 and laptop-02. `test-asan` passes on laptop-01 (gcc 11.4 + OpenMP, ASan+UBSan+LSan) and laptop-02 (clang 21). `test-ubsan` + Guard Malloc passes on the Air. `check_boundaries.py` passes. Root ctest passes 6/6.
- OpenMP 12-qubit: 1.30 s (1 thread), 0.74 s (2), 0.51 s (4), 0.43 s (8).
- Open: alice3 not run (ALICE gateway unreachable). `twirl_samples>0` is tested for plumbing only (the mock has no dressing).
