# Pre-Simulation Gate & Noise-Channel Fusion Algebra

Mathematical specification for `sim/` Ahead-of-Time (AOT) lowering (`seed/composed_noise.py`, `seed/pauli_engine.cpp`, `seed/superop_engine.cpp`) and `_tools/verify_cal_cp.py`.

## 1. Exact Composed Single-Qubit Channel `(u, d, c)` & Finite Temperature $p_e$
With gate/idle duration $T_g$, relaxation times $0 < T_2 \le 2 T_1$, $a = e^{-T_g / T_1}$, $b = e^{-T_g / T_2}$, depolarizing strength $p$ ($\lambda = 1 - p$), and thermal excited-state population:
$$p_e = \frac{1}{1 + \exp\!\left(\frac{h f}{k_B T}\right)} \quad (p_e = 0 \text{ at } T = 0;\text{ note } hf,\text{ NOT old Aer's stray } 2hf),$$
both composition orders share coherence damping $c = \gamma_\perp = (1 - p) b$ and longitudinal damping $\gamma_\parallel = 1 - u - d = (1 - p) a$, differing only in the flip rates $u = P(0 \to 1)$ and $d = P(1 \to 0)$:

| Order | Composition | $u = P(0 \to 1)$ | $d = P(1 \to 0)$ | Non-unital shift $d - u$ |
|---|---|---|---|---|
| `HYQ_NOISE_DEPOL_FIRST` *(Aer default)* | $\mathcal{E}_{\mathrm{tr}} \circ \mathcal{E}_{\mathrm{dep}}$ | $p_e(1 - a) + \frac{a p}{2}$ | $(1 - p_e)(1 - a) + \frac{a p}{2}$ | $(1 - 2 p_e)(1 - a)$ |
| `HYQ_NOISE_THERMAL_FIRST` | $\mathcal{E}_{\mathrm{dep}} \circ \mathcal{E}_{\mathrm{tr}}$ | $(1 - p)p_e(1 - a) + \frac{p}{2}$ | $(1 - p)(1 - p_e)(1 - a) + \frac{p}{2}$ | $(1 - p)(1 - 2 p_e)(1 - a)$ |

Column-major superoperator on $\mathrm{vec}(\rho) = (\rho_{00}, \rho_{10}, \rho_{01}, \rho_{11})^T$ and minimal identity-first Kraus set ($A = 1-u, D = 1-d, s_{\mathrm{kr}} = A + D - 2c$):
$$S = \begin{pmatrix} 1-u & 0 & 0 & d \\ 0 & c & 0 & 0 \\ 0 & 0 & c & 0 \\ u & 0 & 0 & 1-d \end{pmatrix}, \quad K_0 = \sqrt{\frac{AD - c^2}{s_{\mathrm{kr}}}}\, I, \quad K_1 = \frac{\mathrm{diag}(A - c, c - D)}{\sqrt{s_{\mathrm{kr}}}}, \quad K_2 = \sqrt{u}|1\rangle\langle 0|, \quad K_3 = \sqrt{d}|0\rangle\langle 1|.$$
*(Putting $K_0 \propto I$ first lets $>14\text{Q}$ trajectory simulators skip untouched shots in $O(1)$.)*

## 2. Anchoring to Measured Gate Infidelity $\epsilon$ (1Q, 2Q, & Coherent Over-Rotation)
With $s_q = a_q + 2 b_q$, the relaxation-only average infidelity floor is $\epsilon_{\mathrm{floor},1Q} = \frac{3 - s_q}{6}$ and $\epsilon_{\mathrm{floor},2Q} = \frac{4}{5}\left(1 - \frac{(1+s_j)(1+s_k)}{16}\right)$:
- **1Q Incoherent:** $1 - p = \frac{3(1 - 2\epsilon_1)}{s_q}$.
- **1Q with Coherent Over-Rotation $V(\delta)$ absorbed offline as $S(V^* \otimes V)$:**
  - Z-rotation: $1 - p = \frac{3(1 - 2\epsilon_1)}{a + 2 b \cos\delta}$; $\quad$ X/Y-rotation: $1 - p = \frac{3(1 - 2\epsilon_1)}{b + (a + b)\cos\delta}$.
- **2Q Correlated Depolarizing (`HYQ_2Q_CORRELATED_DEPOL`, Aer $\ge 0.2.0$):** $1 - p_2 = \frac{5(3 - 4\epsilon_2)}{(1 + s_j)(1 + s_k) - 1}$. *(Never compare to Aer `0.1.x`, which mistakenly used `5/3` instead of `5`.)*
- **2Q Local Per-Wire Channels (`HYQ_2Q_LOCAL_DEPOL`):** Solve $(1 + \lambda s_j)(1 + \lambda s_k) = 16 - 20\epsilon_2$ for $\lambda = 1 - p_{\mathrm{local}}$.
- **When $\epsilon < \epsilon_{\mathrm{floor}}$ (e.g. `ibmq_ourense` Q1 & Q4):** `HYQ_CP_STRICT` returns `HYQ_E_CALIBRATION`; `HYQ_CP_CLIP_AER` sets $p = 0$ (matches Aer, misses $\epsilon$); `HYQ_CP_RESCALE_TIME` shortens effective relaxation time to hit $\epsilon$.

## 3. Pauli-Liouville ($4^n$ Real PTM), Group Theory of Twirling, & Zero-Cost Folding
In Pauli basis $r_P = \mathrm{Tr}(P \rho) \in \mathbb{R}^{4^n}$ (base-4 digit $q \in \{0,1,2,3\} \equiv \{I,X,Y,Z\}$):
1. **Pauli Twirling != Depolarizing:** By Schur's lemma on the Pauli group (16 inequivalent 1D irreps), Pauli twirling zeros off-diagonal PTM entries ($N \mapsto \mathrm{diag}(\mathrm{diag}(N))$), killing coherent drift and $|0\rangle$-decay while preserving **15 distinct Pauli error rates** and exact $\epsilon_2$. It requires a **Clifford** 2Q gate (`CX`, `CZ`, `ECR`, `SWAP`) whose PTM $G$ is a signed permutation (`is_monomial`).
2. **Three Lowered Op Kinds (`pauli_engine.cpp`):**
   - `kind = 1` ($4 \times 4$ real 1Q PTM): fuses arbitrary runs of 1Q unitaries, their noise, and scheduled spectator idle delays (`T2*` without DD; `T2` under DD—do NOT simulate extra noisy DD pulses on top of Markovian $T_1/T_2$!).
   - `kind = 2` (**Monomial** 2Q op, 16 `src` indices + 16 weights): any Clifford 2Q gate + twirled noise $M = N G$, **and any odd ZNE fold** $M (N G^T M)^{(f-1)/2}$, stays monomial! Fold 1, 3, and 5 execute in identical walltime (`~0.38s` at 12Q on 2 cores) and feed `HYQ_ZNE_EXPONENTIAL`.
   - `kind = 3` (Dense $16 \times 16$ real PTM): untwirled correlated 2Q noise or non-Clifford `HYQ_RZZ`.
3. **Cache Blocking & 8-Wide Outer SIMD:** Group operations touching $\le k$ qubits (`k = 6` $\implies 4^6$ block in L2 cache) and vectorize `W = 8` outer blocks simultaneously (`vector_size(64)`), reducing 100+ gates to ~5 RAM sweeps.
