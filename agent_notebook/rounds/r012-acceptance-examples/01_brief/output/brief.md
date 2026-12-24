# `r012-acceptance-examples` — `01_brief` (Carbon-Vetted)

- **Owner:** Orchestrator (Neon) + Carbon (High) · **Assigned `02_strike`:** Claude Opus Hitman · **Auditor `03_polemos`:** Carbon
- **Hard Constraint:** **ZERO edits** to `include/hyq/*.h` (`HYQ_ABI = 3` frozen) or any library (`core/`, `compile/`, `sim/`, `opt/`, `alg/`, `py/`). All deliverables live strictly inside `acceptance/` and `examples/` (plus stamped run records in `runs/` and `02_strike/output/`).
- **Domain Firewall:** Domain nouns (`molecule`, `orbital`, `epanet`, `pump`) are **permitted** inside `acceptance/` and `examples/`, and **forbidden** everywhere else (`_tools/check_boundaries.py` must return `pass`).
- **Python Environment:** Stdlib-only Python `>= 3.9` (no `numpy`, `scipy`, `matplotlib`, or `qiskit`). All classical controls (exact diag, Krylov, `A^-1 b`, RBF/linear/1-NN) must be pure stdlib Python `>= 3.9` (or small C99).
- **Fleet:** Verify on Air (Apple Clang 15, UBSan — **NO ASan**, Trap #23), `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`, Linux GCC 11.4 + OpenMP, ASan+UBSan+LSan), and `laptop-02` (`danac001@surf-macbookpro`, AppleClang 21, ASan+UBSan). **NEVER use `snellius`.**

---

## 1. Critical Library Facts (Carbon-Vetted)

- **Available noisy simulator backends (`sim/src/hyq_sim.cpp:1413`):** ONLY **`HYQ_SIM_PTM_PAULI (4)`** (`MAX_PTM_Q = 13` active physical qubits) and **`HYQ_SIM_DENSITY_MAT (6)`** (`MAX_DM_Q = 11` active physical qubits) are implemented. **`HYQ_SIM_SUPEROP_2N (5)` returns `NULL` — do NOT call it.**
- **Active physical qubit compaction:** `sim/` compacts circuits to the active physical qubits touched by ops or `layout[]` (not `hw.nqubits`). Circuits on 14-qubit `synthetic-eagle-14q` and `synthetic-heron-14q` must touch `<= 12` active physical qubits for `PTM_PAULI` (`<= 13` hard cap) and `<= 11` when cross-checking against `DENSITY_MAT`.
- **CP status of `hardware_configs/`:**
  - `ibmq-ourense-2019-09-29`: **fails** `HYQ_CP_STRICT (0)` with `HYQ_E_CALIBRATION (-7)` on Q1/Q4 (Trap #6); run with `HYQ_CP_CLIP_AER`.
  - `synthetic-eagle-14q` (`ECR`) & `synthetic-heron-14q` (`CZ`, `RZZ`): **0 CP violations** — pass `HYQ_CP_STRICT` directly.
- **`ReadoutFix` routed qubit mapping:** All 3 snapshots have non-uniform per-qubit `ro_u`/`ro_d`. Map physical rates to logical qubits via `nat.layout[0..nq-1]` (from `lib.hyq_compiler_run(comp.handle, body.ptr, None, 1, 0, byref(nat_p))`), passing `[hw.ro_u[layout[l]] for l in range(nq)]` to `ReadoutFix`.
- **Key `py/hyq` constructor notes:**
  - `QKernel(feature_map, X, y, n_train=...)`: `len(y)` must equal `len(X)` (pad test tail with `0.0`; C reads `y[:n_train]`).
  - `VQLS(Csr.from_dense(A), b, shots_per_setting=..., max_iters=40, refine_passes=..., purify_state=..., seed=...)`: supports `refine_passes=0` (raw), `refine_passes=8` (refined), `purify_state=0/1`, and `max_iters=0` (equal-budget untrained control).
  - `Record`/`Replay` multi-crash resume: use `promote_log(part, log)` from `hyq` (Trap #38).
- **macOS `dyld` relative `install_name` trap (`examples/Makefile`):** `build/libhyq.dylib` carries relative `LC_ID_DYLIB = "build/libhyq.dylib"`. Link with `-I../include -L$(abspath ../build) -lhyq -Wl,-rpath,$(abspath ../build) -lm` and invoke binaries from repo root with:
  `cd .. && DYLD_LIBRARY_PATH="$(abspath ../build)" LD_LIBRARY_PATH="$(abspath ../build)" ./examples/build/<bin>`

---

## 2. Quantitative Acceptance Gates

### Gate A1 — Noiseless Generality & Equal-Budget Controls (`acceptance/run_acceptance.py`)
All 6 algorithm families via `py/hyq` against `build/libhyq.{dylib,so}` (pure stdlib Python controls):
1. **`VQE`:** `SPSA`, `CMAES`, and `COBYLA` on a 4Q Hamiltonian vs exact diagonalization ground energy AND untrained random parameter control at exact same shot/circuit budget (`shots_per_group > 0` for QPU-equivalent arm; label `shots = 0` arm `qpu_equivalent == False`).
2. **`VQLS`:** `8x8` non-symmetric (`3Q`) matrix: raw (`refine_passes=0`) residual `<= 0.05`, refined (`refine_passes=8`) `<= 1e-6`, `purify_state=1` vs `purify_state=0` at `shots_per_setting=2000`, AND equal-budget untrained random control (`max_iters=0`).
3. **`SKQD`:** 4Q–8Q symmetry-preserving Hamiltonian: ground energy error `<= 1.0 mHa` and **`>= 10x` better** than equal-size random symmetry-matched bitstring control (plus reference determinant).
4. **`RT-QKLS`:** `ZNE` off (Trap #9), residual **`<= 0.03`** vs equal-dimension `K` random subspace projection AND exact classical Krylov reference.
5. **`HHL`:** 4Q–5Q well-conditioned system:
   - Exact (`shots = 0`, `qpu_equivalent == False`): fidelity **`>= 0.96`** vs exact `A^-1 b / ||A^-1 b||`.
   - Shot-based (`shots = 4096`, `HYQ_COUNTS`, `qpu_equivalent == True`): fidelity **`>= 0.93`**, reporting post-selection survival probability `report.values[0]`.
6. **`QKernel`:** `FIDELITY`, `PROJECTED`, and Blank et al. 5Q `SWAP_CLASSIFIER` / `HELSTROM` vs pure-stdlib classical RBF, linear, and 1-NN controls on the exact same train/test split.

### Gate A2 — Noisy Calibrated Hardware Matrix (All 3 `hardware_configs/` Snapshots)
1. **Compiled Stack Cross-Check:** `py -> Compiler -> NoisySim(PTM_PAULI)` vs `NoisySim(DENSITY_MAT)` (on `<= 11` active qubits), plus `ReadoutFix` (with `nat.layout` mapping!), `ZNE`, and `Record`/`Replay` bitwise resume.
2. **Blank et al. 5Q `ibmq-ourense-2019-09-29` `SWAP_CLASSIFIER`:**
   - Confirm `HYQ_CP_STRICT` returns `HYQ_E_CALIBRATION (-7)`.
   - Analytic (`shots = 0`, `qpu_equivalent == False`): `CP_CLIP_AER` unmitigated vs twirled `ZNE(folds=(1,3,5), kind=HYQ_ZNE_EXPONENTIAL)`.
   - **Coherent over-rotation (Trap #14):** `overrot_axis = HYQ_OVERROT_XY`, `overrot_angle_rad = 0.10` comparing untwirled (`pauli_twirl_2q = 0`) vs twirled (`pauli_twirl_2q = 1`) ZNE.
   - **Equal-total-shot-budget QPU-equivalent arm (Trap #39):** `qpu_equivalent == True`, **2-fold `folds=(1, 3)`** (`HYQ_ZNE_EXPONENTIAL` or `HYQ_ZNE_LINEAR`) at **`>= 30,000` total shots per point** (`30,000` unmitigated vs `15,000` per fold `(1, 3)` — variance inflation `5.0x` instead of 3-fold Richardson's `15.66x`). Report full `cost` (`circuits`, `shots`, `two_qubit_gates`), `flags`, and `std-error`.
3. **`synthetic-eagle-14q` (`ECR`) & `synthetic-heron-14q` (`CZ`, `RZZ`):** Verify `HYQ_CP_STRICT` succeeds directly and execute noisy algorithm runs on `<= 12` active physical qubits (plus `<= 11` `DENSITY_MAT` spot cross-check).
4. **10Q & 12Q `PTM_PAULI` (`cache_block_qubits = 6`) Fold-1 / Fold-3 / Fold-5 Monomial Scaling Benchmark:**
   - Settings: `shots = 0`, `pauli_twirl_2q = 1`, `fuse_superops = 1`, `twirl_samples = 0`.
   - **Warmup + median:** Run **1 warmup eval per fold** (pays compile + AOT + 128 MB page fault), then measure **median walltime over `>= 5` hot-loop `theta`-rebind evals** at folds `1`, `3`, and `5`.
   - **Gate:** **`t_med(fold=5) / t_med(fold=1) <= 1.55`** on 10Q and 12Q (plus unfused `fuse_superops = 0` reference scaling `>= 2.5x` at `fold = 5` on 10Q). Run and tabulate on Air, `laptop-01` (OpenMP), and `laptop-02`.

### Gate A3 — Consumer Domain Examples (`examples/`)
1. **`examples/c_hydraulic_vqls.c`:** Pure C99 (`-std=c99 -pedantic -Wall -Wextra -Werror`) hydraulic/EPANET-inspired sparse linear system solved with `hyq_vqls_new` + exact residual check + random control.
2. **`examples/c_molecule_vqe_skqd.c`:** Pure C99 4Q H2 molecule VQE (`hyq_cmaes_new`) + SKQD vs exact diagonalization and symmetry-matched random control.
3. **`examples/py_ourense_qkernel.py`:** Stdlib-only Python `>= 3.9` consumer script reproducing 5Q `ibmq_ourense` `SWAP_CLASSIFIER` with classical 1-NN control and honest `cost`/`flags`.
4. **`examples/py_fault_tolerant_vqe.py`:** Stdlib-only Python `>= 3.9` consumer script demonstrating `PythonQpuBackend` + `Record`/`Replay` + `promote_log` crash/resume + `HYQ_BUDGET` enforcement.
5. **`examples/Makefile`:** Targets `all`, `test` (`-O2` + `UBSan` `-fno-sanitize-recover=all` + Python scripts, runnable on Air/`laptop-01`/`laptop-02`), `test-asan` (`-fsanitize=address,undefined -fno-sanitize-recover=all`, run on `laptop-01`/`laptop-02`, never on Air), and `clean`. Use the portable `DYLD_LIBRARY_PATH`/`LD_LIBRARY_PATH` invocation from §1.

### Gate A4 — Honesty, JSON Serialization & Stamped Run Records
- Every acceptance arm emits valid `Report.to_json()` (`allow_nan=False`), obeys all 5 rules of `_shared/honesty-rules.md` (explicit `flags`, `qpu_equivalent`, `problem_size`/`quantum_size`, full `hyq_cost`, zero answer-tuning).
- Stamp run records under `runs/` (Air, `laptop-01`, `laptop-02`) with `check.md` starting with `pass`.
- Final hygiene: `python3 -I _tools/links.py` reports `0 broken` links, and `python3 _tools/check_boundaries.py` returns `pass`.

---

## 3. Exit Checklist for `02_strike`

- `make test-acceptance` and `make test-examples` PASS on Air (UBSan), `laptop-01` (OpenMP + ASan+UBSan+LSan), and `laptop-02` (AppleClang + ASan+UBSan).
- `git diff --name-only <base>..HEAD` touches ZERO files in `include/hyq/`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`, or `py/`.
- `02_strike/output/strike-report.md` and `02_strike/output/check.md` (`pass`) committed and pushed to `origin/main`.
