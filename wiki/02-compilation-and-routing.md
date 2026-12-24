# 02 — Compilation & Routing

An algorithm builds a **logical** circuit (`hyq_circuit` in [core.h](../include/hyq/core.h)): it pretends every qubit can talk directly to every other qubit and uses convenient gates like `HYQ_H`, `HYQ_RZZ`, or `HYQ_PAULI_ROT`. A real superconducting chip—represented by `hyq_hardware` in [device.h](../include/hyq/device.h)—only allows a small **native gate set** (`native_mask`) along fixed directed wires (`pairs`).

The `compile` library ([compile.h](../include/hyq/compile.h)) bridges that gap and outputs a `hyq_native` struct ready for either a simulator or QASM3 export.

## 1. Logical vs. Physical Qubits & Topology Routing

Suppose your algorithm wants a `CX(0, 2)` gate, but the hardware only has wires `(0, 1)` and `(1, 2)`—a line or **T-shaped** topology (or a sparse IBM **heavy-hex** lattice where each qubit connects to only 2 or 3 neighbors). The compiler must:

1. **Map** logical qubits onto physical qubits (with `noise_aware = 1`, preferring lower `eps2`, longer `T1`/`T2`, and better readout `ro_u`/`ro_d`).
2. **Route** two-qubit gates by inserting `SWAP` gates to bring distant logical qubits next to each other.
3. **Record the final permutation** in `hyq_native.layout[nlogical]`, telling downstream backends which physical qubit holds each logical qubit at the end of the circuit.

When returning `HYQ_COUNTS` bitstrings, backends invert `layout[]` so logical qubit `q` is always bit `q` ([abi-rules.md](../_shared/abi-rules.md)).

### Determinism Trap in `qk_transpile` (Trap #27)

When compiling with `HYQ_COMPILER_QISKIT_C`, repeated calls to `qk_transpile` (Qiskit C `2.6.3`) with the exact same `seed` and `RAYON_NUM_THREADS=1` can still return *different* `final_layout`s on symmetric or T-shaped topologies due to Rust `HashMap` tie-break randomization ([Trap #27](../_shared/traps.md)).

To keep `layout[]` and 2Q gate counts invariant across ZNE folds and Pauli twirls, `hyq` caches Pass 1 per `(body_id, has_tail, tail_id, hash)` in a growable table (`65,536` slots).

## 2. Affine Symbolic Angle Expressions

Variational algorithms (like VQE) run the exact same circuit structure hundreds of times with different parameter vectors `theta`. Re-running routing and scheduling on every optimizer step would waste massive time.

Instead, `hyq` keeps angles **symbolic and affine** both in the logical circuit (`hyq_angle` in [core.h](../include/hyq/core.h)) and in the compiled `hyq_native` circuit ([device.h](../include/hyq/device.h)):

- Logical gate angle:
  $$\alpha = (\text{param} \ge 0 ?\; \text{scale} \cdot \theta[\text{param}] : 0) + \text{shift}$$
- Compiled native angle (CSR-style sparse linear combination):
  $$\text{angle}[j] = \text{off}[j] + \sum_{k = \text{ptr}[j]}^{\text{ptr}[j+1]-1} \text{coef}[k] \cdot \theta[\text{idx}[k]]$$

**Small worked example:** Suppose a circuit applies `RZ(theta[0])` followed by `RZ(-0.5 * theta[1] + 0.2)`. After 1Q gate merging, both `RZ` rotations collapse into a single native `RZ` whose sparse expression has `off[j] = 0.2`, `idx = [0, 1]`, and `coef = [1.0, -0.5]`. You compile **once**, then plug in any new `theta` at execution time.

Note that `HYQ_PAULI_ROT` must be lowered during compilation—it never appears in `hyq_native.gate` ([device.h](../include/hyq/device.h)).

## 3. The Mandatory 6-Step Pass Order (Trap #12)

If you run Zero-Noise Extrapolation (ZNE), you deliberately replace a native gate $G$ with an odd-length **fold** such as $G G^\dagger G$ (fold 3) or $G G^\dagger G G^\dagger G$ (fold 5). Mathematically it computes the same unitary, while physically it runs 3× or 5× more noise.

**What goes wrong if you fold before optimizing?** Standard transpilers—Qiskit optimization levels 1–3 and TKET `RemoveRedundancies`—spot $CX \cdot CX = I$ and cancel your fold right back down to a single $CX$! Your "fold 3" silently executes at noise level 1 ([Trap #12](../_shared/traps.md)).

Therefore `hyq` mandates this exact pass order (enforced in both [device.h](../include/hyq/device.h) and [compile.h](../include/hyq/compile.h)):

```mermaid
flowchart LR
    P1["1. Optimize & Noise-Aware Route"] --> P2["2. Fold (1, 3, 5, ...)"]
    P2 --> P3["3. Pauli Twirl"]
    P3 --> P4["4. Merge 1Q Gates Only"]
    P4 --> P5["5. Schedule Idle Delays"]
    P5 --> P6["6. Insert DD Pulses"]
```

1. **Optimize & Noise-Aware Route:** Simplify the logical circuit once, lower `HYQ_PAULI_ROT` (and decompose non-Clifford 2Q gates like `RZZ` into Clifford 2Q + 1Q when `pauli_twirl_2q = 1`), and map/route onto `hyq_hardware.pairs`.
2. **Fold (`fold = 1, 3, 5, ...`):** Replace native gates with folded sequences and tag them `HYQ_OP_FLAG_FOLDED`. With `fold_one_qubit = 1` (the default in `hyq_compile_options`), both 1Q and 2Q gates are folded.
3. **Twirl (`pauli_twirl_2q = 1`):** Dress native Clifford 2Q gates (`CX`, `CZ`, `ECR`, `SWAP`) with keyed random Pauli layers and tag `HYQ_OP_FLAG_TWIRL_2Q`.
   - `twirl_instance == 0` emits the deterministic identity-dressed plan (used for exact diagonalized 15-rate PTM simulation).
   - `twirl_instance >= 1` emits concrete random Pauli dressing #`twirl_instance` (used for finite twirl sampling and QPUs).
4. **Merge 1Q Gates Only:** Absorb the random Pauli twirl gates into neighboring 1Q gates—**never** touching or cancelling 2Q gates.
5. **Schedule Delays:** Compute `idle_before[nops * 2]` ($\mu\text{s}$) so every spectator qubit waiting on a slower neighbor gets an explicit idle window.
6. **DD (`HYQ_DD_CPMG`, `HYQ_DD_XY4`):** Insert dynamical decoupling pulse sequences (`HYQ_OP_FLAG_DD_PULSE`) on idle windows `>= dd_min_idle_us` for QPU export.

## 4. Virtual `RZ(0)` Idle Carriers (Trap #28)

Notice that `hyq_native` stores idle times in `idle_before[nops * 2]`, attached *before* each gate `i`. What happens if a qubit sits idle at the **end** of the circuit (after its last real gate, waiting for another qubit to finish)?

Under `HYQ_ABI = 3`, there is no separate end-of-circuit idle array in `hyq_native`. Instead, `compile` emits a zero-cost **virtual `RZ(0)`** gate at the end of that qubit's timeline to carry the trailing `idle_before` duration ([Trap #28](../_shared/traps.md)). The same trick handles single-wire 2Q DD splits. This relies on `hyq_hardware.virtual_rz == 1` (where `RZ` takes `0` duration and `0` error); supporting non-virtual-`RZ` hardware would require a future ABI bump.

## 5. Five Compact Before/After Circuit Diffs

```text
(a) CX(0, 2) SWAP routing on a 3Q line (0—1—2):
    Before: q0 ──●──   q2 ──⊕──
    After:  q0 ──×──   q1 ──×──●──   q2 ──⊕──   (layout[] tracks final permutation)

(b) RZZ(θ) → CZ lowering before Pauli twirling (Trap #14):
    Before: ──[  RZZ(θ)  ]──
    After:  ──[H]──●──[RZ(θ)]──●──[H]──  (lowered to Clifford 2Q + 1Q)

(c) Odd ZNE fold (f = 3) after optimization (Trap #12):
    Before: ──[ G ]──
    After:  ──[ G ]──[ G† ]──[ G ]──     (tagged HYQ_OP_FLAG_FOLDED)

(d) XY4 dynamical decoupling on a spectator idle window (Trap #15/#16):
    Before: q0 ──●───────●──   q2 ──[      idle τ      ]──
    After:  q0 ──●───────●──   q2 ──[τ/4][X][τ/4][Y][τ/4][X][τ/4][Y]──  (QPU only)

(e) Trailing virtual RZ(0) idle carrier (Trap #28):
    Before: q0 ──[ G0 ]──[   idle τ_end   ]
    After:  q0 ──[ G0 ]──[idle τ_end | RZ(0)]  (virtual_rz == 1 carrier)
```

```python
from hyq import _abi
with hyq.Compiler(hw, noise_aware=1, dd_kind=_abi.HYQ_DD_XY4, seed=7) as comp, \
     hyq.NoisySim(hw, compiler=comp, method=_abi.HYQ_SIM_PTM_PAULI, seed=7) as sim:
    # Pass order enforced internally: Route -> Fold -> Twirl -> Merge1Q -> Schedule -> DD
    rep = hyq.run(alg, sim)
```

## Further Reading

- Previous: [01 — Architecture & ABI](01-architecture-and-abi.md)
- Next: [03 — Noise Physics & Complete Positivity](03-noise-physics-and-cp.md)
- Hands-on notebooks: [02 — QAOA 8Q MaxCut/SAT](jupyter_tutorials/02_qaoa_8q_maxcut_sat.ipynb), [04 — VQLS 8Q Linear System](jupyter_tutorials/04_vqls_8q_linear_system.ipynb)
- Primary specs: [device.h](../include/hyq/device.h), [compile.h](../include/hyq/compile.h), [traps.md](../_shared/traps.md)
