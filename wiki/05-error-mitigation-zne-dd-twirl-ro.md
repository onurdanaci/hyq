# 05 — Error Mitigation: ZNE, DD, Twirling & Readout

On near-term noisy qubits, full fault-tolerant error correction is out of reach. Instead, **quantum error mitigation** trades extra shots and circuit runs for less bias in expectation values. Every mitigation technique has a clear mathematical foundation—and a real cost or variance penalty that `hyq` refuses to hide.

## 1. Pauli Twirling: 15 Distinct Rates != Depolarizing (Trap #14)

Suppose a two-qubit Clifford gate $G \in \{\text{CX}, \text{CZ}, \text{ECR}, \text{SWAP}\}$ is followed by an arbitrary noise channel $\mathcal{N}$. If you sandwich $G$ between random two-qubit Pauli operators $P_1, P_2$ such that $P_2 G P_1 = G$ (up to global phase) and average over all 16 choices of $P_1$, Schur's lemma on the Pauli group **zeros all off-diagonal entries** of $\mathcal{N}$'s Pauli Transfer Matrix (PTM):

$$\mathcal{N} \;\longmapsto\; \mathrm{diag}(\mathrm{diag}(\mathcal{N}))$$

That kills coherent drift and $|0\rangle$-decay bias. **Crucial subtlety:** Pauli twirling is **not** depolarizing noise! It leaves **15 distinct Pauli error rates** (which can span ~50× on real `CX` gates) while preserving the exact average gate infidelity $\epsilon_2$ ([noise-math.md](../_shared/noise-math.md), [Trap #14](../_shared/traps.md)).

- **Clifford 2Q only:** Twirling requires a Clifford 2Q gate (`CX`, `CZ`, `ECR`, `SWAP`). Non-Clifford gates like fractional `RZZ(theta)` must first be decomposed to Clifford + 1Q when `pauli_twirl_2q = 1` ([compile.h](../include/hyq/compile.h)).
- **Directional bias warning:** On directional circuits (such as GHZ ladders), `CX` conjugation mixes rate pairs ($IZ \leftrightarrow ZZ$), leaving ~21% ZNE bias unless Pauli rates are learned/amplified.
- **Exact vs. finite twirling:** `hyq_sim_options.twirl_samples = 0` uses the exact diagonalized 15-rate PTM directly; `twirl_samples > 0` averages concrete random `twirl_instance >= 1` circuits ([sim.h](../include/hyq/sim.h), [device.h](../include/hyq/device.h)).

```text
  Pauli twirling (P2 G P1 = ±G):        XY4 DD on a spectator idle window (QPU):
  q0 ──[ P1a ]──●──[ P2a ]──            q0 ──●───────────────────────────────●──
  q1 ──[ P1b ]──⊕──[ P2b ]──            q1 ──[τ/4]─[X]─[τ/4]─[Y]─[τ/4]─[X]─[τ/4]─[Y]
         (merge P into 1Q gates)               (in sim: use T2, skip extra noisy pulses)
```

## 2. Zero-Noise Extrapolation (ZNE) & Equal-Shot Variance Penalties

Zero-Noise Extrapolation (`hyq_zne_new` in [core.h](../include/hyq/core.h)) runs your circuit at increased odd noise scales `folds = {1, 3, 5, ...}` (created in Pass 2 *after* optimization so transpilers cannot cancel $G G^\dagger G$; see [Trap #12](../_shared/traps.md)), then fits a curve back to the unphysical `fold = 0` limit.

`hyq` provides four extrapolation models in [core.h](../include/hyq/core.h):

| Model | Formula / Behavior | Constraints |
|---|---|---|
| `HYQ_ZNE_LINEAR` | Ordinary linear fit over `folds` | Any ascending odd `folds` |
| `HYQ_ZNE_RICHARDSON` | Lagrange/Richardson polynomial through all `nfolds` | High variance at large `nfolds` |
| `HYQ_ZNE_EXPONENTIAL` | Log-linear $\mu(x) = \pm \exp(a - c x)$ | Best for Pauli-twirled expectations |
| `HYQ_ZNE_EXP_ASYMPTOTIC` | 3-point Prony/Aitken $a + b e^{-c x}$ | Requires `nfolds == 3` with equal spacing |

**Why twirling + exponential fit matter:** Untwirled coherent errors can oscillate with fold factor and make ZNE *worsen* error (`0.069 -> 0.073` in [Trap #14](../_shared/traps.md)). Also, `hyq_zne_new` sorts `folds` ascending and rejects invalid `EXP_ASYMPTOTIC` configurations; if `EXPONENTIAL` or `EXP_ASYMPTOTIC` falls back to linear weights at runtime, it **must** set `HYQ_FLAG_ZNE_FALLBACK` ([Trap #21](../_shared/traps.md)).

### The Equal-Shot Variance Penalty (Traps #39 & #41)

![ZNE extrapolation and Trap 41 variance](assets/zne_trap41_bias_variance.png)

Extrapolating *past* the measured data amplifies shot noise. Under an **equal total shot budget** split evenly across folds, compare the variance inflation factor against running all shots unmitigated at `fold = 1`:

- **3-fold `(1, 3, 5)` Richardson ([Trap #39](../_shared/traps.md)):** The Lagrange weights at $x=0$ are $(w_1, w_3, w_5) = (15/8, -10/8, 3/8)$. Splitting total shots by 3 gives a variance penalty of:
  $$3 \sum_k w_k^2 = 3 \cdot \frac{225 + 100 + 9}{64} = 15.66\times \quad (3.96\times \text{ std-error})$$
  On 5Q `ibmq_ourense` `SWAP_CLASSIFIER` at `14,400` total shots, std-error jumped from `0.0163` to `0.0647`, swamping the `+0.016` contrast shift!
- **2-fold `(1, 3)` Linear vs. Exponential ([Trap #41](../_shared/traps.md)):**
  - `HYQ_ZNE_LINEAR` (`(3 mu_1 - mu_3)/2`): equal-shot variance penalty drops to **$5.0\times$**.
  - `HYQ_ZNE_EXPONENTIAL` ($\mu_1^{3/2} \mu_3^{-1/2}$): log-linear Jacobian weights $((3/2)(\mu_0/\mu_1), -(1/2)(\mu_0/\mu_3))$ grow as noisy contrast decays, inflating variance by **$14.73\times$** (`3.84x` std-error on the same 5Q benchmark).

**Takeaway:** Never evaluate ZNE solely at `shots = 0` (`HYQ_FLAG_EXACT`). Always check whether the bias removed beats the variance added at your actual shot budget.

## 3. Dynamical Decoupling (DD) & Spectator Idles (Traps #15 & #16)

While one pair of qubits executes a long `CX` gate (e.g., 576 ns), neighboring **spectator qubits** sit idle and accumulate dephasing noise (`6.2e-3` infidelity—~18× a single-qubit gate error; [Trap #16](../_shared/traps.md)). That is why Pass 5 records `idle_before` on *every* idling wire.

**Dynamical decoupling** (`HYQ_DD_CPMG`, `HYQ_DD_XY4` in [compile.h](../include/hyq/compile.h)) fills long idle windows with balanced echo pulses (`X-X` or `X-Y-X-Y`) to refocus slow quasi-static frequency drift, extending effective coherence from $T_2^*$ up to $T_2$.

- **Simulator vs. QPU rule ([Trap #15](../_shared/traps.md)):** In a pure Markovian $T_1/T_2$ simulator (with no slow quasi-static detuning), adding extra noisy physical `X-X` pulses *increases* simulated error (`0.0062 -> 0.0070`). Therefore:
  - **QPU export:** emit physical `HYQ_OP_FLAG_DD_PULSE` gates.
  - **`sim`:** omit the extra noisy DD pulses and convert scheduled idle delays directly into relaxation channels using `hyq_hardware.T2` (DD-protected) instead of `hyq_hardware.T2star` (unprotected).

## 4. Readout Mitigation: `HYQ_AVERAGES` vs. `HYQ_COUNTS` (Trap #42)

Single-qubit measurement errors flip `0 -> 1` with probability `ro_u` and `1 -> 0` with probability `ro_d` ([device.h](../include/hyq/device.h)). Even a 2% readout error is massive on multi-qubit observables (shifting `LiH` by `151 mHa` and 14Q `H2O` by `996 mHa`; [Trap #18](../_shared/traps.md)).

`hyq_readout_fix_new(inner, ro_u, ro_d, nqubits)` ([core.h](../include/hyq/core.h)) inverts the local tensor-product confusion matrix on expectation values:

- **`HYQ_AVERAGES`:** Mitigated accurately and tagged with `HYQ_FLAG_MITIGATED`.
- **`HYQ_COUNTS`:** **Passes through unmitigated!** Why? Because inverting a confusion matrix produces signed quasi-probabilities (some entries can be negative), which cannot form a valid non-negative integer histogram summing to `shots` ([Trap #42](../_shared/traps.md)). Consequently, bitstring-driven algorithms (`SKQD`, shot-mode `HHL`) do not get readout-fixed counts from `hyq_readout_fix_new`.

> **Layout reminder:** After routing produces a non-identity `hyq_native.layout`, `hyq_readout_fix_new` expects error rates indexed in **logical** qubit order (`ro_u[layout[l]]`, `ro_d[layout[l]]`).

### Verified 1Q Readout-Inversion Hand Calc (Why `HYQ_COUNTS` Passes Through)

Suppose `ro_u = 0.05`, `ro_d = 0.02`, so $\det(M) = 1 - 0.05 - 0.02 = 0.93$, and we observe 100 shots all in $|1\rangle$: raw probabilities $(0.00, 1.00)$. Inverting $M = \begin{pmatrix} 0.95 & 0.02 \\ 0.05 & 0.98 \end{pmatrix}$ yields:

$$\begin{pmatrix} q_0 \\ q_1 \end{pmatrix} = \frac{1}{0.93}\begin{pmatrix} 0.98 & -0.02 \\ -0.05 & 0.95 \end{pmatrix}\begin{pmatrix} 0 \\ 1 \end{pmatrix} = \begin{pmatrix} -0.021505 \\ +1.021505 \end{pmatrix}$$

That corresponds to **$-2.15$ pseudo-counts** on $|0\rangle$ and $+102.15$ on $|1\rangle$ (still summing to $1.00$, giving $\langle Z \rangle_{\text{mit}} = -1.043011$ vs. raw $-1.000000$). Because negative entries cannot form a valid non-negative integer histogram, `ReadoutFix` corrects `HYQ_AVERAGES` only and passes `HYQ_COUNTS` through unmitigated ([Trap #42](../_shared/traps.md)).

```python
from hyq import _abi
with hyq.Compiler(hw, pauli_twirl_2q=1) as comp, \
     hyq.NoisySim(hw, comp, method=_abi.HYQ_SIM_PTM_PAULI, seed=1) as base, \
     hyq.ReadoutFix(base, ro_u_logical, ro_d_logical, circ.nqubits) as ro, \
     hyq.ZNE(ro, folds=(1, 3), kind=_abi.HYQ_ZNE_LINEAR) as mitigated:
    rep = hyq.run(alg, mitigated)
    print(rep.values[0], "MITIGATED" in rep.flag_names)
```

## 5. When NOT to Use ZNE: Krylov Solvers (Trap #9)

ZNE adds variance and can break the delicate linear-algebra conditioning of subspace overlap matrices. In `hyq` experiments, ZNE gate folding degraded noisy Krylov solvers in **9 out of 12** settings ([Trap #9](../_shared/traps.md)). Keep ZNE **off** by default for `RT-QKLS` and `SKQD`.

## Further Reading

- Previous: [04 — Simulators: SV, PTM, Superop & Trajectories](04-simulators-sv-ptm-superop-traj.md)
- Next: [06 — Optimizers & Hybrid Algorithms](06-optimizers-and-algorithms.md)
- Primary specs: [core.h](../include/hyq/core.h), [compile.h](../include/hyq/compile.h), [noise-math.md](../_shared/noise-math.md), [traps.md](../_shared/traps.md)
