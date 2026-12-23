# Archived Design Provenance (`chat_context.md`, 2026-12-23)

Preserved from the pre-repo strategic sparring session with Claude (`blueprint.md` v0.1 post-verification checkup). All live corrections have been promoted into `_shared/blueprint.md` (v0.4), `_shared/noise-math.md`, `_shared/traps.md` (Traps 1–18), and `include/hyq/*.h`:

1. **14-qubit 2-thread SV tie `[R]`:** Over 15 repeats on the shared 2-core Xeon VM (~2x run-to-run variance), medians were `4.2 ms` (plain C), `5.2 ms` (Scaluq 0.2.0), `6.2 ms` (Qulacs 0.6.14); plain C won 8/15. No-fork decision confirmed.
2. **Re-verified engine precision `[R]`:** Compiled/rebound vs Qulacs `3.5e-15`; noisy DM vs Qiskit Aer `0.18.4` `2.3e-10`; fold/twirl/idle/DD vs gate-by-gate `5.1e-12`; readout confusion `6.7e-16`; infidelity anchor 1Q `2.4e-16` / correlated 2Q `3.6e-12`.
3. **Full noisy energy timings (`noisy_core`) `[R]`:** `H4` (8Q) `0.86 ms`, 10Q spin chain `22 ms`, `LiH` (12Q) `0.51 s`, 14Q water (`H2O`) `8.8 s` (`2.4 GB` RAM).
4. **Broadened Trap #1 `[R]`:** Full `CZ` layers on a line fail reachability on BOTH 3 qubits ($\langle Y_0 Y_2 \rangle$ conserved to `4e-16`) and 4 qubits (4 full `CZ` layers leave `0.46` median distance to random real states).
5. **1Q + 2Q folding & VQLS purification `[R]`:** Folding 1Q alongside 2Q cut `H4` ZNE error from `0.015` to `0.0004`. Leading-eigenvector purification cut 3Q VQLS state error from `0.037` to `0.005` (exact-shots) and `0.066` to `0.019` (2,000 shots).
6. **Pasqal / Analog ABI foresight:** `HYQ_ANALOG = 5` is reserved in `core.h` next to `HYQ_QUBO = 4` so neutral-atom analog hardware (e.g., Pasqal) can attach via `py/` later without breaking the frozen `core.h` ABI.
