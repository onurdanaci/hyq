# map — hyq System Map

Walkable noun, verb, and change-impact graph for `hyq`. Source code in `include/hyq/` and library `src/` stays the source of truth; cards cite `path:line` and never duplicate specs.

## Colliding Names & Vocabulary

| Domain / Paper Term | Code / File Entity |
|---|---|
| Pauli twirling (15-rate Pauli channel, NOT depol) | `HYQ_OP_FLAG_TWIRL_2Q` -> monomial `kind=2` op (`include/hyq/device.h`, `seed/pauli_engine.cpp`) |
| Direct `<H>` classical cheat (`O(M)` PTM lookup) | `HYQ_AVERAGES` with `shots == 0` -> `HYQ_FLAG_EXACT` (`include/hyq/core.h`) |
| $k$-qubit L2 cache blocking + 8-wide outer SIMD | `hyq_sim_options.cache_block_qubits` (`include/hyq/sim.h`, `seed/pauli_engine.cpp`) |
| Helstrom / tailored $n$-copy swap-test kernel | `HYQ_KERNEL_SWAP_CLASSIFIER` (`include/hyq/alg.h`), `hyq_prim_helstrom_classifier_new` (`include/hyq/primitives.h`), `HYQ_QKERNEL_EXT_HELSTROM` (`include/hyq/ansatz.h`) |
| Checkpoint / QPU resume | `hyq_record_new` + `hyq_replay_new` (`core/src/wrappers.c`) |
| Content-hashed owned circuit (ASLR-safe, Trap #49) | `hyq_owned_circuit` (`include/hyq/primitives.h`, `alg/src/primitives.c`) |
| Pre-fused calibration cache / `hardware.json` bundle | `hyq_cal_bundle` (`include/hyq/cal.h`, `cal/src/cal_internal.h`) |
| CPU-stubbed CUDA backend vtables | `hyq_sim_gpu_noiseless_new` / `hyq_sim_gpu_noisy_new` (`include/hyq/gpu.h`, `sim/src/gpu_stub.c`) |
| Classical-shadow CSR store & collector | `hyq_shadow_data` / `hyq_shadow_collect` (`include/hyq/shadows.h`, `py/hyq/shadows.py`) |
| In-loop circuit snapshot tap vs standalone pre-run peek | `CircuitTap` (`py/hyq/tap.py:48`) vs `peek_circuits` (`py/hyq/tap.py:216`) |
| QAOA runner vs circuit builder | `hyq_qaoa_new` (`include/hyq/qaoa.h`) vs `hyq_ansatz_qaoa_new` (`include/hyq/ansatz.h`) |
| Non-orthogonal Krylov (`NO-QKD`) vs sampled Krylov (`SKQD`) | `hyq_noqkd_new` (`include/hyq/excited.h`, `CTRL_BOTH` Hadamard test) vs `hyq_skqd_new` (`include/hyq/alg.h`, bitstring discovery) |
| Quantum natural gradient / VarQITE metric vs classical Gauss-Newton | `hyq_qng_new` / `hyq_varqite_new` (`include/hyq/adaptive.h`) vs `hyq_gauss_newton_step` (`include/hyq/opt.h`) |
| Durable cloud job manifest vs binary stream replay | `JobManifest` (`py/hyq/providers/manifest.py`) vs `Record` / `Replay` (`py/hyq/backends.py`) |

## Where to go

| Question | Open |
|---|---|
| What rules & universes govern this map? | [CONTEXT.md](CONTEXT.md) and [schema](_meta/schema.md) |
| What C types / structs exist? | [objects/CONTEXT.md](objects/CONTEXT.md) |
| How do execution & lowering loops move? | [hyq-run-loop](processes/hyq-run-loop.md) |
| **What breaks if I edit X?** | [effects/CONTEXT.md](effects/CONTEXT.md) |
