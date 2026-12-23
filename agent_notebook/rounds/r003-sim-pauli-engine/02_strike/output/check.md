pass

Re-strike 1 fixes all seven Carbon blockers. `run_polemos_sim.sh` gives 10 hold / 0 broken on the Air (UBSan + Guard Malloc), laptop-01 (gcc 11.4 OpenMP, ASan+UBSan) and laptop-02 (clang 23 ASan).

- Kraus relaxation is cancellation-free via δ = a − c².
- Over-rotation: λ ∈ (0,1] always, CP policy for D ≤ target, largest-κ RESCALE.
- `twirl_samples` billed per instance and keyed on req.id and item.
- Per-item cap of 2^32 shots shared by quote and run; histogram memory.
- CSR, layout, angle and temperature validation.
- Two-pass variance and domain-separated RNG streams.
- My r003 gates still hold: 8959 checks, 0 failures; PTM-vs-DM worst 1.04e-14 (laptop-01 1.53e-14), at most 1e-12.
- `check_boundaries.py` passes.
- Not done: NATIVE_SV body sharing (performance only; deferred).
- Open: alice3 unreachable.
