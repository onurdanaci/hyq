---
title: "Circuit Cutting & Entanglement Forging (cut.h)"
description: "Track (a) IBM entanglement forging and Track (b) Leiden multi-block gate cutting plus MuxBackend on frozen HYQ_ABI = 3"
type: object
cluster: abi
universe: live
status: verified
entity: include/hyq/cut.h
---

# Circuit Cutting & Entanglement Forging (`include/hyq/cut.h`)

Additive `core.h`/`opt.h`/`primitives.h`-based C99 library (`r027a` `done`, `r027b` `done`, `r027c` `done`) providing Track (a) IBM Entanglement Forging (`2N -> N + N`, `0` ancillas), Track (b) Leiden multi-block gate cutting (`2 <= K <= 32`, `n_k + 1` max width), and `hyq_cut_mux_backend_new` (`MuxBackend`) on frozen `HYQ_ABI = 3`.

## Why this shape
Frozen `HYQ_ABI = 3` (`core.h`) defines single-backend `hyq_backend` execution without multi-QPU variants or mixed-width cut contracts. Routing multi-QPU execution solely through `hyq_cut_mux_backend_new` (`H1`) with contiguous whole-body-group routing (`H2`) and exact-width basis tails lets unmodified `hyq_run`, `ref_sim`, CPU/CUDA `hyq_sim`, `ZNE`, `ReadoutFix(max_exec_qubits)`, and cloud QPU adapters execute cut/forged workloads with zero ABI drift.

## Shape
- Constants (`include/hyq/cut.h:56`..`include/hyq/cut.h:67`): `HYQ_CUT_MAX_QUBITS = 62`, `HYQ_CUT_MAX_BLOCKS = 32`, `HYQ_CUT_MAX_SCHMIDT_K = 64`, `HYQ_CUT_DEFAULT_MAX_TERMS = 1024`, `HYQ_FORGE_FLAG_NOISY_JACOBI_BIAS = 1u << 16`.
- Enums:
  - Forging (`include/hyq/cut.h:70`..`include/hyq/cut.h:88`): `HYQ_FORGE_PICTURE_{SCHRODINGER,HEISENBERG}`, `HYQ_FORGE_PREP_{ENTANGLING,PRODUCT}`, `HYQ_FORGE_LAMBDA_{JACOBI,FIXED}`, `HYQ_FORGE_HOP_{EDDINS_CZ,GIVENS}`.
  - Cutting & mux (`include/hyq/cut.h:91`..`include/hyq/cut.h:118`): `HYQ_CUT_MODEL_{CPM,SPM_DIAG,SPM_CROSS,SPM_CUSTOM}`, `HYQ_CUT_NORM_{NONE,TRACE}`, `HYQ_CUT_SURROGATE_{SUB,SIGN,HOMOTOPY}`, `HYQ_CUT_INNER_OPT_{ROTOSOLVE,PSR_GD,COBYLA}`, `HYQ_CUT_MUX_BODY_{ROUND_ROBIN,TIGHTEST_FIT}`.
- Structs (`7` zero-pad LP64 structs):
  - `hyq_forge_options` (`72 B`, `include/hyq/cut.h:125`..`include/hyq/cut.h:139`)
  - `hyq_forge_eval_result` (`80 B`, `include/hyq/cut.h:142`..`include/hyq/cut.h:151`)
  - `hyq_cut_plan_info` (`48 B`, `include/hyq/cut.h:157`..`include/hyq/cut.h:166`)
  - `hyq_cut_options` (`80 B`, `include/hyq/cut.h:169`..`include/hyq/cut.h:183`)
  - `hyq_cut_eval_result` (`88 B`, `include/hyq/cut.h:187`..`include/hyq/cut.h:197`)
  - `hyq_cut_psd_report` (`104 B`, `include/hyq/cut.h:200`..`include/hyq/cut.h:213`)
  - `hyq_cut_block_opt_options` (`72 B`, `include/hyq/cut.h:216`..`include/hyq/cut.h:229`)
- Exports (`22` `hyq_forge_*` / `hyq_cut_*` symbols):
  - Option initializers (`3`): `hyq_forge_options_init` (`include/hyq/cut.h:232`, `alg/src/forge.c:24`), `hyq_cut_options_init` (`include/hyq/cut.h:233`, `alg/src/cut.c:816`), `hyq_cut_block_opt_options_init` (`include/hyq/cut.h:234`, `alg/src/cut.c:1979`).
  - Track (a) forging (`7`): `hyq_forge_hop_ansatz_nparams` (`include/hyq/cut.h:238`, `alg/src/forge.c:33`), `hyq_forge_hop_ansatz_new` (`include/hyq/cut.h:239`, `alg/src/forge.c:39`), `hyq_forge_prep_phi_circuit_new` (`include/hyq/cut.h:244`, `alg/src/forge.c:73`), `hyq_forge_solve_lambdas_jacobi` (`include/hyq/cut.h:248`, `alg/src/forge.c:108`), `hyq_forge_eval_energy` (`include/hyq/cut.h:256`, `alg/src/forge.c:910`), `hyq_forge_vqe_new` (`include/hyq/cut.h:266`, `alg/src/forge.c:1132`), `hyq_forge_vqe_lambdas` (`include/hyq/cut.h:271`, `alg/src/forge.c:1162`).
  - Track (b) cutting (`11`): `hyq_cut_auto_partition` (`include/hyq/cut.h:278`, `alg/src/cut.c:1457`), `hyq_cut_plan_new` (`include/hyq/cut.h:282`, `alg/src/cut.c:489`), `hyq_cut_plan_destroy` (`include/hyq/cut.h:283`, `alg/src/cut.c:481`), `hyq_cut_plan_inspect` (`include/hyq/cut.h:284`, `alg/src/cut.c:563`), `hyq_cut_plan_subcircuit_new` (`include/hyq/cut.h:291`, `alg/src/cut.c:785`), `hyq_cut_eval_observable` (`include/hyq/cut.h:296`, `alg/src/cut.c:1272`), `hyq_cut_eval_matrix_element` (`include/hyq/cut.h:303`, `alg/src/cut.c:1300`), `hyq_cut_check_trace_psd` (`include/hyq/cut.h:313`, `alg/src/cut.c:1338`), `hyq_cut_vqe_new` (`include/hyq/cut.h:319`, `alg/src/cut.c:1959`), `hyq_cut_block_vqe_new` (`include/hyq/cut.h:326`, `alg/src/cut.c:2608`), `hyq_cut_block_vqe_trajectory` (`include/hyq/cut.h:329`, `alg/src/cut.c:2598`).
  - Multi-backend mux (`1`): `hyq_cut_mux_backend_new` (`include/hyq/cut.h:338`, `alg/src/cut.c:1758`).
- Key implementation helpers (`alg/src/cut_internal.h`, `alg/src/cut.c`, `alg/src/forge.c`):
  - Shared private header (`alg/src/cut_internal.h:1`..`alg/src/cut_internal.h:88`): `HYQ__CU_MAX_OPS` (`alg/src/cut_internal.h:11`), `HYQ__CU_COV_MAX_GROUP` (`alg/src/cut_internal.h:12`), `hyq__cu_mset` (`alg/src/cut_internal.h:43`..`alg/src/cut_internal.h:57`), `hyq__cu_angles_ok` (`alg/src/cut_internal.h:68`, `alg/src/cut.c:664`), `hyq__cu_psd_spectrum` (`alg/src/cut_internal.h:85`, `alg/src/cut.c:378`).
  - PSD shot-mode floor (`BLOCKER-03` fix): `alg/src/cut.c:1403` floors `sig` by `1e-12 * mx` so Jacobi roundoff on `ker(Atil)` reads as `-1` (boundary), never false `0`.
  - `mux_t` deep-copy arena (`BLOCKER-01` / `MEDIUM-01` / `MEDIUM-02` fixes): `mux_t` (`alg/src/cut.c:1501`..`alg/src/cut.c:1521`), `mux_push_d` (`alg/src/cut.c:1526`), `mux_push_u` (`alg/src/cut.c:1541`), `mux_keep` (`alg/src/cut.c:1558`), `mux_point` (`alg/src/cut.c:1578`), `mux_cost_add` (`alg/src/cut.c:1591`), `mux_same_body` (`alg/src/cut.c:1598`), `mux_route` (`alg/src/cut.c:1607`, returns `HYQ_E_UNSUPPORTED` at `alg/src/cut.c:1651`), `mux_subreq` (`alg/src/cut.c:1658`), `mux_quote` (`alg/src/cut.c:1665`), `mux_run` (`alg/src/cut.c:1701`), `mux_destroy` (`alg/src/cut.c:1750`).
  - Block VQE & Cut VQE state machines: `cvqe_t` (`alg/src/cut.c:1799`..`alg/src/cut.c:1820`), `bvqe_t` (`alg/src/cut.c:2008`..`alg/src/cut.c:2057`), `bv_lower_theta` (`alg/src/cut.c:2065`), `bv_inner_jobs` (`alg/src/cut.c:2312`), `bv_tied_jobs` (`alg/src/cut.c:2362`), `bv_coef_update` (`alg/src/cut.c:2380`), `bv_next` (`alg/src/cut.c:2395`), `bv_feed` (`alg/src/cut.c:2484`).
  - Forging helpers (`alg/src/forge.c`): `fg_build_heisenberg` (`alg/src/forge.c:481`), `fg_alloc` (`alg/src/forge.c:546`), `fg_draw` (`alg/src/forge.c:575`, `MEDIUM-03` per-step `SM.6` re-draw), `fg_init` (`alg/src/forge.c:611`, rejects `SCHRODINGER && copysamples > 0`), `fg_thetas` (`alg/src/forge.c:898`, Trap `#48` check), `fv_build` (`alg/src/forge.c:1007`), `fv_next` (`alg/src/forge.c:1025`), `fv_feed` (`alg/src/forge.c:1069`).
- Python wrappers (`py/hyq/cut.py`, `py/hyq/cut_ffsim.py`):
  - `py/hyq/cut.py`: `7` `Structure` mirrors (`py/hyq/cut.py:66`..`py/hyq/cut.py:105`), `HAVE_CUT_SYMBOLS` (`py/hyq/cut.py:150`), `_layout_check()` (`py/hyq/cut.py:166`, invoked `py/hyq/cut.py:185`), `_opt` (`py/hyq/cut.py:305`), `CutPlan` (`py/hyq/cut.py:409`), `CutVQE` (`py/hyq/cut.py:533`), `CutBlockVQE` (`py/hyq/cut.py:546`), `ForgedVQE` (`py/hyq/cut.py:701`), `MuxBackend` (`py/hyq/cut.py:751`), `_closure` (`py/hyq/cut.py:781`), `_thread_bound` (`py/hyq/cut.py:804`), `_lanes` (`py/hyq/cut.py:824`), `ParallelMultiQpuBackend` (`py/hyq/cut.py:842`), `_bound_lanes` (`py/hyq/cut.py:880`), `_route` (`py/hyq/cut.py:886`), `_quote_split` (`py/hyq/cut.py:926`), `_execute` (`py/hyq/cut.py:947`).
  - `py/hyq/cut_ffsim.py`: `blocked_jw_from_fermion_tensors` (`py/hyq/cut_ffsim.py:116`), `hop_circuit` (`py/hyq/cut_ffsim.py:194`), `from_ffsim_hop_operator` (`py/hyq/cut_ffsim.py:216`), `occupations_to_bitstrings` (`py/hyq/cut_ffsim.py:235`), `xor_offset` (`py/hyq/cut_ffsim.py:253`), `ForgedSubcircuit` (`py/hyq/cut_ffsim.py:264`), `compile_forged_subcircuits` (`py/hyq/cut_ffsim.py:272`).

## Connected to
- **joins:** [hyq-primitives](hyq-primitives.md) (`hyq_owned_circuit`, `hyq_prim_matrix_element_pauli_new`), [hyq-core-vtables](hyq-core-vtables.md) (`hyq_alg`, `hyq_backend`, `hyq_opt`)
- **looks-like-but-is-not:** `hyq_dqe_*` in `include/hyq/dqe.h` (adds bath ancillas vertically to cool states vs slicing circuits horizontally across wires to fit smaller QPUs)

## If you change this
- **Hits:** `alg/src/{cut_internal.h,cut.c,forge.c}`, `alg/tests/test_cut.c`, `py/hyq/{cut.py,cut_ffsim.py,__init__.py}`, `py/tests/test_cut.py`, `examples/cut_forge_workflows.py`, `alg/CMakeLists.txt`, root `CMakeLists.txt`, root `Makefile`, `alg/Makefile`.
- **Does not hit:** `core/`, `compile/`, `sim/`, `cal/`, `opt/`, `include/qising/`, `ising/`, `py/qising/`.

## Surfaces
| Surface | Role |
|---|---|
| `alg/src/cut.c` | Plan/auto-partition, `App. A` Hadamard & `CTRL_BOTH`, PSD detector, `MuxBackend`, `CutVQE`, `CutBlockVQE` |
| `alg/src/forge.c` | Hop ansatz, `SM.3` prep, `SM.10` Jacobi, Schrödinger/Heisenberg forging, `ForgedVQE` |
| `py/hyq/cut.py` | stdlib `ctypes` wrappers, `MuxBackend`, lane-aware `ParallelMultiQpuBackend` |
| `py/hyq/cut_ffsim.py` | Lazy optional `ffsim` & blocked-JW adapter (`0` third-party imports at `import hyq`) |
| `examples/cut_forge_workflows.py` | `W1`–`W4` 8Q workflows, `G6` Ourense `ReadoutFix(4/5)`, `G7` `RTX 3050 Ti` parity |

## See
- Source: `include/hyq/cut.h`
- Wiki: [15 — Horizontal Circuit Cutting & Entanglement Forging](../../../wiki/15-circuit-cutting-and-entanglement-forging.md)
- Glossary: [circuit-cutting-and-forging.md](../../../glossary/circuit-cutting-and-forging.md)
