---
title: "hyq_owned_circuit & Primitive Lowering"
description: "Content-hashed owned circuit handle, exact controlled-gate lowering, and one-request evaluators"
type: object
cluster: abi
universe: live
status: verified
entity: include/hyq/primitives.h
---

# hyq_owned_circuit & Primitives (`include/hyq/primitives.h`)

Additive `core.h`-only builders for Hadamard-test, overlap, matrix-element, ancilla/destructive/multi-copy SWAP-test, and generalized Helstrom classifier circuits, with exact phase-preserving controlled-gate lowering and one-request backend evaluators.

## Why this shape
Every builder returns an opaque `hyq_owned_circuit` whose `id` is a content hash of `(nqubits, nparams, ops)` with `-0.0` canonicalized to `+0.0` and unused angle slots scrubbed to `param = -1, scale = shift = 0` — eliminating ASLR heap-address leaks into Pauli-twirl RNG (Trap #49) and stale-cache collisions.

## Shape
- Limits/modes: `HYQ_PRIM_MAX_QUBITS = 62`, `HYQ_PRIM_{BODY_ONLY,REAL,IMAG}`, overlap wiring `HYQ_OVERLAP_CTRL_{BOTH,UDAG_U}`.
- `hyq_owned_circuit`: wraps `hyq_circuit c` and heap `hyq_op *ops` (`hyq_owned_circuit_new`, `hyq_owned_circuit_get`, `hyq_owned_circuit_destroy`).
- Generic transforms: `hyq_prim_controlled_new` (exact phase between control branches for X/Y/Z/H/S/SDG/SX/RX/RY/RZ/PRX/U3/RZZ/PAULI_ROT/CX/CZ/SWAP/ECR) and `hyq_prim_adjoint_new`.
- Circuit builders: `hyq_prim_hadamard_{pauli,pauli_rot,unitary}_new`, `hyq_prim_overlap_hadamard_new`, `hyq_prim_matrix_element_pauli_new`, `hyq_prim_swap_test_new`, `hyq_prim_destructive_swap_new`, `hyq_prim_multicopy_swap_new`, `hyq_prim_helstrom_classifier_new`.
- One-request evaluators: configured by `hyq_prim_eval_options`, returning `hyq_prim_value` (`re`, `im`, `var_re`, `var_im`, `flags`, `cost`) in a single `backend->run` call.
- Python wrapper: `HyqPrimEvalOptions`, `HyqPrimValue`, `OwnedCircuit`, `PrimValue`, builder/evaluator functions (`py/hyq/primitives.py`).

Citations: `include/hyq/primitives.h:29`, `include/hyq/primitives.h:32`, `include/hyq/primitives.h:39`, `include/hyq/primitives.h:44`, `include/hyq/primitives.h:49`, `include/hyq/primitives.h:53`, `include/hyq/primitives.h:56`, `include/hyq/primitives.h:60`, `include/hyq/primitives.h:71`, `include/hyq/primitives.h:77`, `include/hyq/primitives.h:82`, `include/hyq/primitives.h:85`, `include/hyq/primitives.h:91`, `include/hyq/primitives.h:98`, `include/hyq/primitives.h:109`, `include/hyq/primitives.h:117`, `alg/src/primitives.c:19`, `alg/src/primitives.c:268`, `alg/src/primitives.c:281`, `alg/src/primitives.c:290`, `alg/src/primitives.c:413`, `alg/src/primitives.c:463`, `alg/src/primitives.c:482`, `py/hyq/primitives.py:36`, `py/hyq/primitives.py:41`, `py/hyq/primitives.py:108`, `py/hyq/primitives.py:154`

## Connected to
- **owns:** heap `hyq_op` array inside `hyq_owned_circuit`
- **joins:** [hyq-core-vtables](hyq-core-vtables.md), [hyq-ansatz](hyq-ansatz.md)
- **looks-like-but-is-not:** `hyq_native` (post-routing physical circuit in `device.h`)

## If you change this
- **Hits:** `alg/src/primitives.c`, `alg/src/ansatz.c`, `alg/src/qkernel_ext.c`, `py/hyq/primitives.py`, `alg/CMakeLists.txt`, and root `CMakeLists.txt` (`hyq_shared`).
- **Does not hit:** `core/`, `compile/`, `sim/`, `cal/`.

## Surfaces
| Surface | Role |
|---|---|
| `alg/src/primitives.c` | content-hash builder, controlled/adjoint lowering, one-request evaluators |
| `py/hyq/primitives.py` | Python `OwnedCircuit` (`Handle` subclass) and evaluator wrappers |

## See
- Source: `include/hyq/primitives.h`
