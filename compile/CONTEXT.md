# compile — symbolic compilation, routing, folding, twirling, scheduling, and DD

One job: run the outer Ahead-of-Time (AOT) compilation pipeline once per `(circuit->id, tail_id, fold)` into cached `hyq_native` with affine symbolic angles so the inner optimizer loop rebinds $4 \times 4$ blocks in nanoseconds.

## Inputs
- Reference (every run): `../include/hyq/core.h`
- Reference (every run): `../include/hyq/device.h`
- Reference (every run): `../include/hyq/compile.h`
- Reference (every run): `../_shared/abi-rules.md`
- Reference (every run): `../_shared/traps.md`

Do NOT load: `alg/`, `sim/`, `opt/`, `py/`, or `_shared/blueprint.md`.

## Process
1. Phase 1A spike: prove standalone C executable linkage against Qiskit C `2.6.3` without a Python interpreter; build TKET C++ co-route (`qiskit_frontend.c` in `seed/` is reference).
2. Enforce the **mandatory 6-step pass order** (Trap #12 — prevents transpiler from cancelling folded gates):
   - **Step 1:** Optimize (cancel idles, fuse 1Q chains into `HYQ_U3`/native) & Noise-Aware Route on `hyq_hardware` (if `pauli_twirl_2q == 1`, decompose non-Clifford `HYQ_RZZ` into Clifford 2Q + 1Q rotations!).
   - **Step 2:** Fold native 2Q AND 1Q gates (`fold_one_qubit = 1` default — folding 1Q+2Q dropped `H4` ZNE error to `0.0004` vs `0.015` for 2Q-only `[tested]`; `0` is opt-in) for odd `fold >= 1`.
   - **Step 3:** Tag Clifford 2Q gates with `HYQ_OP_FLAG_TWIRL_2Q`.
   - **Step 4:** Merge contiguous 1-qubit gates ONLY (never invoke 2Q cancellation here!).
   - **Step 5:** ALAP Schedule physical timestamps and populate `idle_before` on all spectator wires (Trap #16).
   - **Step 6:** Mark/emit `CPMG`/`XY4` DD on idle windows `>= dd_min_idle_us` (physical pulses for QASM3 QPU export; `T2` vs `T2star` selection metadata for `sim`, Trap #15).

## Outputs
- `libhyq_compile` -> `../build/`

## Check
Compiled + rebound circuits match uncompiled logical unitaries to `<= 1e-10` across opt levels 0–3 including layout permutations, and `fold = 3, 5` retains exact $3\times, 5\times$ native gate depth without cancellation.
