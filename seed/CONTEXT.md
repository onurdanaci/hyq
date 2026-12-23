# seed — read-only prototype reference files

Read-only prototypes from design experiments (`water_vqls.zip` plus the cache-blocked `superop_engine` and `pauli_engine` test suites). Never link `seed/` directly into production libraries and never edit files here.

| File | Provenance & Purpose |
|---|---|
| `composed_noise.py` | `[seed]` Exact `Channel(u, d, c)` composition (`depol_first` Aer & `relax_first`), $p_e$, correlated vs local 2Q matching, `raise`/`clip`/`rescale` CP policies, identity-first Kraus sets |
| `pauli_engine.cpp` / `pauli_engine.py` | `[seed]` $4^n$ real Pauli-Liouville C++17 engine: $k$-qubit L2 cache blocking (`k=6`), 8-wide outer-tile SIMD (`vector_size(64)`), monomial Clifford twirl/fold (`kind=2`, zero extra fold cost) |
| `test_pauli_engine.py` | `[seed]` Verifies `pauli_engine` to `1e-12` against `qulacs.DensityMatrix` including literal gate folding averaged over all 16 Pauli twirls |
| `superop_engine.cpp` / `superop_engine.py` | `[seed]` $2n$-qubit column-major `vec(rho)` C++17 engine: $k$-rail L2 cache blocking, 8-wide SIMD, and upper-triangle Hermitian tile mirroring (`0.03s` at 10Q, `0.64s` at 12Q on 2 cores) |
| `test_superop_engine.py` | `[seed]` Verifies `superop_engine` to `1e-12` against `qulacs.DensityMatrix` up to 8 qubits across $k \in \{2,3,5,6,7\}$ |
| `noisy_core.cpp` / `noisy_core.py` / `test_noisy_core.py` | `[seed]` Earlier noisy engine & WHT bitstring sampling prototypes |
| `qiskit_frontend.c` | `[seed]` Qiskit C `2.6.3` transpiler and affine symbolic angle extraction |
| `qls.cpp` / `qls.py` / `test_qls.py` | Ideas only (assumed SPD matrices and mixed in classical elimination) |
