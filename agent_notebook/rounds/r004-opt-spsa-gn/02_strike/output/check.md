pass

Re-strike 1 fixes all six Carbon blockers. `run_polemos_opt.sh` gives 10 hold / 0 broken on the Air (UBSan + Guard Malloc) and on laptop-01 (gcc ASan).

- GN: exact power-of-two equilibration (bitwise scale-equivariant), normalised reflectors, and rank test only when λ=0.
- Refinement keeps a CSNE sweep only on residual decrease or at the backward-error floor: Kahan 2.9e-14, κ=1e5 square ≤ 0.5 ulp.
- SPSA: overflow-safe midpoint and gradient; `ask()` rejects c_k=0 and non-finite points.
- Byte checks run before any read.
- My r004 gate still holds: GN worst 9.93e-12 (≤ 1e-11), SPSA 2.26e-2 (≤ 5e-2) with a 20/20 seed sweep, bitwise determinism.
- `check_boundaries.py` passes.
- Open: laptop-02 Clang ASan pending (host asleep); alice3 unreachable.
