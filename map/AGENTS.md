# map — hyq System Map

Walkable noun, verb, and change-impact graph for `hyq`. Source code in `include/hyq/` and library `src/` stays the source of truth; cards cite `path:line` and never duplicate specs.

## Colliding Names & Vocabulary

| Domain / Paper Term | Code / File Entity |
|---|---|
| Pauli twirling (15-rate Pauli channel, NOT depol) | `HYQ_OP_FLAG_TWIRL_2Q` -> monomial `kind=2` op (`include/hyq/device.h`, `seed/pauli_engine.cpp`) |
| Direct `<H>` classical cheat (`O(M)` PTM lookup) | `HYQ_AVERAGES` with `shots == 0` -> `HYQ_FLAG_EXACT` (`include/hyq/core.h`) |
| $k$-qubit L2 cache blocking + 8-wide outer SIMD | `hyq_sim_options.cache_block_qubits` (`include/hyq/sim.h`, `seed/pauli_engine.cpp`) |
| Helstrom / tailored $n$-copy swap-test kernel | `HYQ_KERNEL_SWAP_CLASSIFIER` measuring $\langle Z_a Z_l \rangle$ (`include/hyq/alg.h`) |
| Checkpoint / QPU resume | `hyq_record_new` + `hyq_replay_new` (`core/src/wrappers.c`) |

## Where to go

| Question | Open |
|---|---|
| What rules & universes govern this map? | [CONTEXT.md](CONTEXT.md) and [schema](_meta/schema.md) |
| What C types / structs exist? | [objects/CONTEXT.md](objects/CONTEXT.md) |
| How do execution & lowering loops move? | [hyq-run-loop](processes/hyq-run-loop.md) |
| **What breaks if I edit X?** | [effects/CONTEXT.md](effects/CONTEXT.md) |
