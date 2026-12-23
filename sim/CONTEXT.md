# sim — cache-blocked Pauli-PTM, 2n-superoperator, and statevector engines

One job: lower `hyq_native` + `hyq_hardware` ahead-of-time into fused $4\times 4$, monomial, or $16\times 16$ blocks, rebind parametric $4\times 4$ blocks in the hot inner loop, and execute across `pauli_engine`, `superop_engine`, native SV, Scaluq, and Qulacs.

## Inputs
- Reference (every run): `../include/hyq/core.h`
- Reference (every run): `../include/hyq/device.h`
- Reference (every run): `../include/hyq/sim.h`
- Reference (every run): `../_shared/noise-math.md`
- Reference (every run): `../_shared/abi-rules.md`
- Reference (every run): `../_shared/traps.md`

Do NOT load: `alg/`, `compile/`, `opt/`, `py/`, or `_shared/blueprint.md`.

## Process
1. **Primary Noisy CPU Engine (`HYQ_SIM_PTM_PAULI`, ported from `seed/pauli_engine.cpp`):**
   - $4^n$ real `double`s (half the memory of complex $\rho$, Hermiticity automatic; direct `<P>` is a single `O(1)` lookup `r[idx]`).
   - Three AOT-fused op kinds: `kind=1` ($4\times 4$ fused 1Q gates + noise + spectator idle `T2`/`T2star` relaxation), `kind=2` (**monomial** 16-index + 16-weight Clifford 2Q + 15-rate Pauli-twirled noise, where `fold = 1, 3, 5` have identical cost!), and `kind=3` (dense $16\times 16$ real PTM).
   - Greedy $k$-qubit DAG grouping (`cache_block_qubits = 6` -> L2 cache) + 8-wide outer-block SIMD (`vector_size(64)`).
2. **Untwirled / Coherent-Residual Complex Engine (`HYQ_SIM_SUPEROP_2N`, ported from `seed/superop_engine.cpp`):**
   - Column-major `vec(rho)` with $k$-rail L2 cache blocking, 8-wide outer SIMD, and upper-triangle Hermitian tile mirroring (`R0 <= C`), supporting offline coherent over-rotation absorption $S(V^*\otimes V)$.
3. **Unmodified Scaluq `0.2.0` & Qulacs `0.6.14` Adapters:**
   - Apply Trap #4 angle/depolarizing conversions and Trap #5 optimizer disable. For $2n$-qubit `DenseMatrix([q, q+n], S)` mode (`is_unitary=False`), **obey Trap #11**: read expectations strictly via overlap with `vec(I)` and sample from diagonal `rho_{bb}`, tested on $n \ge 2$ qubits.

## Outputs
- `libhyq_sim` -> `../build/`

## Check
Matches `qulacs.DensityMatrix` and Qiskit Aer (`0.18.4`) to `<= 1e-9` (re-verified prototype hit `3.5e-15` noiseless, `2.3e-10` vs Aer, `5.1e-12` folded/twirled/DD vs gate-by-gate, `6.7e-16` readout), passes chi-squared WHT sampling, and re-baselines dedicated timings on Tailscale laptops / `alice` / `delftblue` (shared cloud VM timings vary ~2x across repeats; 2-thread 14Q SV medians over 15 repeats were a tie: `4.2ms` plain C, `5.2ms` Scaluq, `6.2ms` Qulacs).
