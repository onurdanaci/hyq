# r003 `01_brief` — `libhyq_sim` (`PTM_PAULI`, `DENSITY_MAT`, `NATIVE_SV`)

- **Striker:** `claude-opus-hitman` · **Auditor:** `carbon` · **ABI:** `HYQ_ABI = 3` (frozen)
- **Write ONLY:** `sim/`, `02_strike/output/{strike-report.md, check.md}`, `runs/` (via `_tools/dispatch.py`).
- **DO NOT edit:** `include/hyq/*.h`, root `CMakeLists.txt`/`Makefile`, sibling libs, other rounds.
- **Sync:** `_shared/git-sync.md`; commit as `r003(strike): <summary> [claude-opus]`.

## Deliverables & Scope (`sim/`)
Implement `include/hyq/sim.h` (`hyq_sim_options_init`, `hyq_sim_noiseless_new`, `hyq_sim_noisy_new`), embedded `hyq_backend base` at offset 0 (`abi=3`, `base.self=self`, `run`/`quote`/`error`/`destroy`). Catch all C++ exceptions -> negative `HYQ_E_*`. Ship `sim/CMakeLists.txt` (auto-loaded) + `sim/Makefile` (`make -C sim test`, `test-asan` linking `../build/libhyq_core.a`).
- **Implemented:** `HYQ_SIM_PTM_PAULI` (4, noisy/noiseless), `HYQ_SIM_DENSITY_MAT` (6, unfused Kraus/superop referee), `HYQ_SIM_NATIVE_SV` (1, noiseless only).
- **Deferred (`NULL`):** `SCALUQ_SV=2`, `QULACS_SV=3`, `SUPEROP_2N=5`, `TRAJECTORIES=7`; `noisy_new` also returns `NULL` for `NATIVE_SV` or `!compile_cb`.

## Noise Math & Sticky `HYQ_E_CALIBRATION` (`-7`)
- Support `NOISE_{DEPOL_FIRST,THERMAL_FIRST,DIRECT_PTM}`, `2Q_{CORRELATED_DEPOL,LOCAL_DEPOL}`, `CP_{STRICT,CLIP_AER,RESCALE_TIME}`, `OVERROT_{NONE,XY,Z}`.
- Thermal `p_e`: SI 2019 `h*1e9/kB = 0.047992430733662212` K/GHz, `x>700?0:1/(1+exp(x))`. Never `2*hf`.
- Over-rotation: `XY=R_X(delta)`, `Z=R_Z(delta)`, absorbed offline as `S_incoh * S_V(delta)` on physical 1Q gates (skip `virtual_rz` `RZ` & idles; apply `cp_policy`).
- `idle_before`: use `T2` if `HYQ_OP_FLAG_DD_PULSE` set, else `T2star ? T2star : T2`.
- Structural/option errors -> `NULL`. Physical/CP errors (`T1/T2/T2star` bounds, bad `eps`/`ro`, non-CP `gst_ptm`, `CP_STRICT` sub-floor) -> valid backend returning sticky `HYQ_E_CALIBRATION` (`-7`) naming qubit/pair on `quote()` & `run()`.

## `PTM_PAULI`, Portability & ABI
- Guard OpenMP with `#ifdef _OPENMP` (probe `-fopenmp`; 1-thread fallback on Apple Clang). Use 64B-aligned `std::vector<vd>` for `vector_size(64)` doubles — no `malloc` or pointer-punning (`x[i][l]`).
- Ops: `kind=1` (4x4), `kind=2` (16-entry monomial Clifford 2Q + 15-rate Pauli noise), `kind=3` (16x16). Never double-fold `hyq_native`. With `fuse_superops==1 && twirl_samples==0`, fuse contiguous `kind=2` on same `(q0,q1)` (zero interior idle) into ONE `kind=2` op (identical count/cost for `fold=1,3,5`), while `cost.two_qubit_gates` counts all 2Q ops in `hyq_native`.
- Cache lowered plan + `k=6` DAG groups by `(id, has_tail, tail_id, fold)` (check `nqubits/nparams/nops`); rebind `theta` without recompiling. For `twirl_samples>0`, call `compile_cb` with `twirl_instance = 1 + (splitmix64(...) & 0x7fffffffffffffffULL)` and apply raw untwirled 2Q noise.
- Keyed SplitMix64 on `(seed, req_id, item_idx, draw_idx)`. Logical `q=0` LSB; out-of-range -> `HYQ_E_ARG`; `EXACT_STATE` on noisy -> `HYQ_E_UNSUPPORTED`; `status<0` payloads may be NULL. Marginalize onto `nat->layout`, apply `(ro_u,ro_d)` consistently to `AVERAGES` & WHT `COUNTS` (`O(n*2^n)` logical ascending). `quote()==run()` (shared Z-batch when `analytic_shots==0`; `SYNTHETIC_SHOTS` for `analytic_shots==1` or non-diag Bernoulli).

## Kill-Gate
With mock `hyq_compile_fn` in `sim/tests/` (never include `compile/`): `PTM_PAULI` vs `DENSITY_MAT` **`<=1e-12`** across `{DEPOL,THERMAL,DIRECT}`, `{CORRELATED,LOCAL}`, `{CLIP_AER,RESCALE_TIME}`, `{OVERROT_NONE,XY,Z}`, `T>0`, `idle_before` (`T2`/`T2star`), `fold={1,3,5}` (identical fused `kind=2` count). `hyq_readout_fix_new(sim)` inverts readout `<=1e-12`; `CP_STRICT` names Q1/Q4 on sub-floor cal (`-7`); `NATIVE_SV` vs `ref_sim <=1e-13`; WHT `COUNTS` chi2 `p>1e-3`; `quote()==run()`; `make -C sim test`, `test-asan` (`laptop-01`/`laptop-02`/`alice3`), `check_boundaries.py` exit `0`.
