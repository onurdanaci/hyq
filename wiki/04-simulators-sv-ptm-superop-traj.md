# 04 — Simulators: SV, PTM, Superoperator & Trajectories

No single classical simulation method wins at everything. `hyq` exposes five active algorithmic families in [sim.h](../include/hyq/sim.h) behind the exact same `hyq_backend` vtable. The enum slots `HYQ_SIM_SCALUQ_SV` (`2`) and `HYQ_SIM_QULACS_SV` (`3`) are reserved/deferred external-backend slots and currently return `NULL`.

## 1. Memory Scaling & Qubit Caps at a Glance

![Simulator memory scaling](assets/sim_memory_scaling.png)

For $n$ qubits, every additional qubit doubles the Hilbert-space dimension $d = 2^n$:

| `hyq_sim_options.method` | State representation | Scalars stored | Element type | Qubit cap / mode | Best use case |
|---|---|---|---|---|---|
| `HYQ_SIM_NATIVE_SV` | Statevector $|\psi\rangle$ | $2^n$ | complex `double` | `MAX_SV_Q = 26` (noiseless only; supports `HYQ_EXACT_STATE`) | Fast noiseless circuits & exact state oracles |
| `HYQ_SIM_DENSITY_MAT` | Density matrix $\rho$ | $4^n$ | complex `double` | `MAX_DM_Q = 11` | Reference exact noisy referee (small $n$) |
| `HYQ_SIM_PTM_PAULI` | Pauli-Liouville vector $r_P$ | $4^n$ | **real** `double` | `MAX_PTM_Q = 13` | Fast noisy Pauli expectation values $\langle P \rangle$ |
| `HYQ_SIM_SUPEROP_2N` | Column-major $\mathrm{vec}(\rho)$ | $4^n$ | complex `double` | `MAX_SUPEROP_Q = 13` ($4^{13}$ complex $= 1\text{ GiB}$) | Exact noisy bitstring sampling (`HYQ_COUNTS`) |
| `HYQ_SIM_TRAJECTORIES` | Ensembles of $|\psi\rangle$ | $2^n$ per shot | complex `double` | `MAX_TRAJ_Q = 24` (noisy only; requires `shots > 0`) | `> 13Q` noisy simulation engine |

Notice the key trade-off: exact density-matrix methods (`DENSITY_MAT`, `PTM_PAULI`, `SUPEROP_2N`) scale as $4^n$ and are capped at `11Q`–`13Q` so they stay within workstation RAM (`HYQ_E_UNSUPPORTED` above cap), whereas `TRAJECTORIES` keeps only $2^n$ per trajectory and serves as the `> 13Q` noisy engine by trading RAM for Monte Carlo shots.

## 2. How Each Method Works

### Statevector (`HYQ_SIM_NATIVE_SV`)
Stores $2^n$ complex amplitudes $\psi_b$. A pure state satisfies $\sum_b |\psi_b|^2 = 1$, and a measurement probability is simply $P(b) = |\psi_b|^2$. It cannot represent a single mixed state $\rho$ directly, so it is used for noiseless runs (and as the building block of `TRAJECTORIES`).

### Density Matrix (`HYQ_SIM_DENSITY_MAT`)
Stores the full $2^n \times 2^n$ Hermitian matrix $\rho$ (satisfying $\rho = \rho^\dagger$, $\operatorname{Tr}(\rho) = 1$). Unitary gates act by $\rho \mapsto U\rho U^\dagger$, and noise channels act via Kraus sums $\rho \mapsto \sum_k K_k \rho K_k^\dagger$. Straightforward and rock-solid—ideal as a small-$n$ referee.

### Pauli-Liouville PTM (`HYQ_SIM_PTM_PAULI`)
Instead of complex matrix entries, expand $\rho$ in the real Pauli basis $r_P = \operatorname{Tr}(P \rho) \in \mathbb{R}^{4^n}$ (base-4 digit $q \in \{0,1,2,3\} \equiv \{I, X, Y, Z\}$).

- **Half the memory of complex $4^n$:** every entry is a single real `double`!
- **Instant Pauli expectations:** $\langle P \rangle = \operatorname{Tr}(P \rho) = r_P$ is literally one array lookup.
- **Three lowered op kinds** ([noise-math.md](../_shared/noise-math.md)):
  - `kind = 1` ($4 \times 4$ real 1Q PTM): fuses arbitrary chains of 1Q unitaries, their noise, and scheduled idle delays.
  - `kind = 2` (**Monomial** 2Q op, 16 indices + 16 weights): any Clifford 2Q gate (`CX`, `CZ`, `ECR`, `SWAP`) plus twirled noise $M = NG$, and **any odd ZNE fold** $M(NG^T M)^{(f-1)/2}$, stays monomial! So folds 1, 3, and 5 run in identical walltime (`~0.38s` at 12Q on 2 cores).
  - `kind = 3` (Dense $16 \times 16$ real PTM): untwirled correlated 2Q noise or non-Clifford `RZZ`.
- **Cache blocking & SIMD:** Operations touching $\le k$ qubits (`k = 6` $\implies 4^6$ block in L2 cache) are grouped together, and `W = 8` outer blocks are vectorized simultaneously (`vector_size(64)`), turning 100+ gates into ~5 RAM sweeps.

### Column-Major $2n$-Qubit `vec(rho)` (`HYQ_SIM_SUPEROP_2N`)
Stack the columns of $\rho$ into a length-$4^n$ complex vector $\mathrm{vec}(\rho)$:

$$U \rho V^\dagger \;\longleftrightarrow\; (V^* \otimes U)\,\mathrm{vec}(\rho)$$

This lets a simulator reuse $2n$-qubit statevector gate kernels while exploiting Hermitian mirroring. Even better, the computational-basis probability of bitstring $b$ is right on the diagonal:

$$P(b) = \rho_{bb} = \mathrm{vec}(\rho)[b + (b \ll n)].\text{real}$$

**Why `PTM_PAULI` shines for expectations while `SUPEROP_2N` shines for bitstring sampling:**
- To get $\langle H \rangle = \sum_k c_k r_{P_k}$, `PTM_PAULI` reads just $O(\text{nterms})$ real numbers directly.
- To sample a bitstring $b \in \{0,1\}^n$ in the $Z$ basis, `PTM_PAULI` would have to transform all $2^n$ $Z$-Pauli coefficients back into probabilities, whereas `SUPEROP_2N` reads $P(b)$ directly from the diagonal `v[b + (b << n)].real`!

*(Note: when tuning `superop_2n`, watch [Trap #43](../_shared/traps.md)—`so_clean`'s `1e-15 * max|S|` zero-snapping restores CSR sparsity for folded Cliffords, but can drop >1,100 unfused sub-`1e-15` rotations separated by entangling flushes.)*

### Identity-First Kraus Trajectories (`HYQ_SIM_TRAJECTORIES`, $n > 14\text{Q}$)
For $n > 14\text{Q}$, storing $4^n$ elements blows past typical workstation RAM. Quantum trajectories instead evolve $N_{\text{shots}}$ independent statevectors $|\psi\rangle$: after each gate, sample one Kraus operator $K_k$ with Born probability $p_k = \langle \psi | K_k^\dagger K_k | \psi \rangle$, update $|\psi\rangle \leftarrow K_k |\psi\rangle / \sqrt{p_k}$, and average the resulting measurement statistics.

Using `hyq`'s **identity-first Kraus set** ($K_0 \propto I$ first; see [03 — Noise Physics](03-noise-physics-and-cp.md)), any trajectory that draws the no-jump operator $K_0$ skips work in $O(1)$.

### 1Q Layout Comparison: `ρ` vs. Real PTM `r` vs. `vec(ρ)`

For the pure state $|+\rangle = \frac{1}{\sqrt{2}}(|0\rangle + |1\rangle)$:

```text
  Density matrix ρ (2×2 ℂ)        Real PTM r (4 ℝ)         Column-major vec(ρ) (4 ℂ)
  ┌─────────┬─────────┐           ┌───┐                    ┌─────┐
  │ 0.50    │ 0.50    │           │ I │ = 1.0  Tr(Iρ)      │ ρ00 │ = 0.50  ← diagonal slot 0
  ├─────────┼─────────┤           │ X │ = 1.0  Tr(Xρ)      │ ρ10 │ = 0.50
  │ 0.50    │ 0.50    │           │ Y │ = 0.0  Tr(Yρ)      │ ρ01 │ = 0.50
  └─────────┴─────────┘           │ Z │ = 0.0  Tr(Zρ)      │ ρ11 │ = 0.50  ← diagonal slot 3
                                  └───┘                    └─────┘
```

In `SUPEROP_2N`, `P(0) = vec(ρ)[0].real = 0.50` and `P(1) = vec(ρ)[3].real = 0.50`. Under Trap `#11`, if a depolarized $n=1$ state has $\rho = I/2$ (`vec(ρ) = (0.5, 0, 0, 0.5)`), `||v||^2 = Tr(ρ^2) = 0.5`—so `get_expectation_value(v)` computes `Tr(O ρ^2)` instead of `Tr(O ρ)`!

```python
from hyq import _abi
# Swap simulator engine with zero changes to alg/:
for name, m in (("ptm_pauli", _abi.HYQ_SIM_PTM_PAULI),
                ("superop_2n", _abi.HYQ_SIM_SUPEROP_2N),
                ("trajectories", _abi.HYQ_SIM_TRAJECTORIES)):
    shots = 2048 if m == _abi.HYQ_SIM_TRAJECTORIES else 0
    with hyq.Compiler(hw) as comp, hyq.NoisySim(hw, comp, method=m, seed=1) as sim, \
         hyq.SPSA(x0, max_evals=60, seed=1) as opt, \
         hyq.VQE(circ, H, opt, shots_per_group=shots, seed=1) as alg:
        rep = hyq.run(alg, sim)
        print(name, rep.values[0], rep.flag_names)
```

## 3. Two Classic Simulator Bugs to Never Repeat

### Trap #11: The `QuantumState(2*n)` Readout Bug
If you place column-major $\mathrm{vec}(\rho)$ into a `QuantumState(2*n)` in Qulacs or Scaluq, its squared Euclidean norm is the **purity**, not 1:

$$\|v\|^2 = \operatorname{Tr}(\rho^2) \le 1$$

Calling `get_expectation_value(v)` computes $\operatorname{Tr}(O \rho^2)$ instead of $\operatorname{Tr}(O \rho)$! Worse, for **$n = 1$ qubit**, the bug can coincidentally agree on simple states, hiding until you test on $n \ge 2$.
- **Fix:** Never call `normalize()` or `sampling()` on `QuantumState(2*n)`. Compute `O.get_transition_amplitude(vec_I, v)` for expectations, and sample from the diagonal `v[b + (b << n)].real` ([Trap #11](../_shared/traps.md)).

### Trap #45: Lazy Pending Non-Unitary Kraus Jump Flush
A fast trajectory engine can buffer single-qubit gates in lazy $2 \times 2$ matrices `pend[q]`, representing $|\Psi\rangle = (\bigotimes_q P_q)|v\rangle$. Computing a local marginal from $|v\rangle$ is valid **if and only if** every other wire's pending matrix is unitary ($P_{q'}^\dagger P_{q'} = I_2$).

If you fold a **non-unitary** Kraus jump $M = K_k / \sqrt{p_k}$ into `pend[q]` without flushing `v`, entangled partner wires read stale pre-jump populations! On weak-noise benchmarks, simultaneous two-wire jumps occur rarely enough to hide inside loose shot tolerances, while on strong noise they cause `25%–50%` error and annihilate trajectories to $\|v\|^2 = 0$ (collapsing states to $|0\ldots 0\rangle$).
- **Fix:** Always `flush(q)` immediately on every non-identity/non-Pauli Kraus jump so `pend[q]` stays strictly unitary and $\|v\|^2 = 1$, and test trajectory engines on Bell states with $O(1)$ jump probability ($1 - w \ge 0.3$) ([Trap #45](../_shared/traps.md)).

```text
  Trap #45 — Lazy pend[q] timeline on an entangled pair (q0, q1):
  WRONG:  q0: [U]─[non-unitary K_k]→ pend[0]   (not flushed!)   q1: [reads stale |v⟩] → ||v||²=0 collapse
  RIGHT:  q0: [U]─[non-unitary K_k]─flush(0)→ |v⟩ updated       q1: [reads fresh |v⟩] → exact Born probs
```

*(Also note [Trap #5](../_shared/traps.md): never call Qulacs `0.6.14`'s circuit optimizer on circuits containing noise gates, and [Trap #44](../_shared/traps.md): when benchmarking `k`-blocked fold ratios, always include `nthreads = 1` because multi-thread DRAM saturation compresses `t5/t1`.)*

## Further Reading

- Previous: [03 — Noise Physics & Complete Positivity](03-noise-physics-and-cp.md)
- Next: [05 — Error Mitigation: ZNE, DD, Twirling & Readout](05-error-mitigation-zne-dd-twirl-ro.md)
- Hands-on notebook: [02 — QAOA 8Q MaxCut/SAT](jupyter_tutorials/02_qaoa_8q_maxcut_sat.ipynb)
- Primary specs: [sim.h](../include/hyq/sim.h), [noise-math.md](../_shared/noise-math.md), [traps.md](../_shared/traps.md)
