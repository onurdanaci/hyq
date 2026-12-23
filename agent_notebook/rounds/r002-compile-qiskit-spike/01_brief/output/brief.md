# r002 `01_brief` — `libhyq_compile` (6-Step Pipeline & Qiskit C Spike)

- **Striker:** `claude-opus-hitman` · **Auditor:** `carbon` · **ABI:** `HYQ_ABI = 3` (frozen)
- **Write ONLY:** `compile/`, `02_strike/output/{strike-report.md, check.md}`, `runs/` (via `_tools/dispatch.py`).
- **DO NOT edit:** `include/hyq/*.h`, root `CMakeLists.txt`/`Makefile`, sibling libs, other rounds.
- **Sync:** `_shared/git-sync.md`; commit as `r002(strike): <summary> [claude-opus]`.

## Deliverables (`compile/`)
Implement `include/hyq/compile.h` (`hyq_compile_options_init`, `hyq_compiler_new`, `hyq_compiler_run`, `hyq_compiler_export_qasm3`, `hyq_compiler_error`, `hyq_compiler_destroy`). Ship `compile/CMakeLists.txt` (auto-loaded by root) + `compile/Makefile` (`make -C compile test` and `test-asan` linking `../build/libhyq_core.a`).
- **Dual Pass 1 (probe `QISKIT_C_ROOT`/headers -> `-DHYQ_HAVE_QISKIT_C=1`):**
  - `=1` (mandatory on `laptop-02`): Pass 1 via `qk_transpile` (one `QkParam*` per `0..nparams-1`; never dedup by name) + standalone `test_qiskit_c_spike` with zero `libpython` (`otool -L`/`ldd`).
  - `=0` (Air/`laptop-01`/`alice3`): deterministic C99/C++17 Pass 1 (1Q simplify/cancel, Dijkstra/SABRE-lite routing weighted by `-ln(1-eps2)` if `noise_aware=1` else hops, lower to `hw->native_mask`).
- `HYQ_COMPILER_TKET_CPP` returns `NULL` (deferred).

## 6-Step Pass Order (Strictly Enforced)
1. **Optimize & Route:** Lower `HYQ_PAULI_ROT` completely. If `pauli_twirl_2q==1`, decompose `HYQ_RZZ` to Clifford 2Q + `RZ` (`HYQ_E_UNSUPPORTED` if no Clifford 2Q in `native_mask`). Every 2Q op must match directed `hw->pairs` (reverse `CX`/`ECR` with 1Q Cliffords if only reverse edge exists). Key Pass 1 RNG strictly on `(opts.seed, body->id, tail!=NULL, tail?tail->id:0)` — never `fold`/`twirl_instance`.
2. **Fold:** Expand 2Q and (if `fold_one_qubit==1`, default) non-virtual 1Q gates `fold`x (odd `>=1`), tagging copies `1..fold-1` `HYQ_OP_FLAG_FOLDED`. Skip `HYQ_RZ` when `virtual_rz==1`.
3. **Twirl (`pauli_twirl_2q==1`):** Tag Clifford 2Q `HYQ_OP_FLAG_TWIRL_2Q`. `twirl_instance==0` -> identity dressing (non-unital 1Q thermal safety); `>=1` -> SplitMix64 uniform 2Q Pauli on `(seed, body->id, has_tail, tail_id, fold, twirl_instance, gate_idx)`, conjugated via `G P_m = +-P'_m G`.
4. **Merge 1Q Only:** Absorb twirl Cliffords and fuse 1Q ops ONLY within non-folded spans — **never merge across `HYQ_OP_FLAG_FOLDED` boundaries**. Constant subchains multiply in `SU(2)`; parametric ops fuse ONLY via exact affine identities (co-axial add, Pauli pull-through, `RZ(a2)RY(a0)RZ(a1)->HYQ_U3`). No nonlinear `acos`/`atan2` on symbolic ops.
5. **ALAP Schedule:** Populate `idle_before[2*i + 0/1]` for all wires incl. spectators (`t1`, `t2`, `virtual_rz`).
6. **DD:** Tag windows `>= dd_min_idle_us` `HYQ_OP_FLAG_DD_PULSE` (if 2Q op has 1 qualifying wire and `virtual_rz==1`, insert preceding zero-cost `RZ(0)` with `DD_PULSE`). Emit physical `CPMG`/`XY4` pulses & `delay[...]us` ONLY in `export_qasm3`.

## Contracts & Kill-Gate
- `new` -> `NULL`: `!hw`, `!opts`, bad `struct_size`, `nqubits<1`, `(native_mask>>17)!=0`, `opt_level` not `0..3`, negative/NaN cal, bad `pairs`.
- `run` -> `HYQ_E_ARG`: `!body`, `!out`, bad `fold`, `body->nqubits>hw->nqubits`, bad `tail`, out-of-range qubit/`(x|z)`/`param`. `*out` valid until next compile/destroy.
- `export_qasm3`: `(NULL, 0)` sizing query writes `*written=len` (`HYQ_OK`); `HYQ_E_ARG` on NULL/NaN `theta`; `HYQ_E_MEMORY` if `buf_cap<=len`.
- **Kill-Gate:** Heron (`CZ,RZZ,SX,RZ,X`), Eagle (`ECR,SX,RZ,X`), `ourense` (`CX,U3,SX,RZ,X`) routed tests: across all `2^n_logical` prep states in `body`, ancilla `|1>` amp `<=1e-12` and global-phase-aligned L2 err vs `hyq_ref_statevector_new` **`<=1e-10`** for `opt_level 0..3`, `fold in {1,3,5}`, `twirl_instance in {0,1,2}`, rebound `theta`; exact `3x/5x` folded counts; invariant `layout[]`; zero `PAULI_ROT`; `export_qasm3` sizing+DD verified. `make -C compile test`, `test-asan` (`laptop-01`/`laptop-02`/`alice3`), `check_boundaries.py` exit `0`.
