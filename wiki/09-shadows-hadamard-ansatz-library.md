# 09 — Classical Shadows, Hadamard/SWAP Primitives & Ansatz Library

Once you have a fast backend (`hyq_backend` — CPU, CUDA GPU, or future cloud QPU), three everyday workflows sit directly on top of it: **characterizing states** with randomized measurements, **measuring overlaps and matrix elements** with controlled circuits, and **building parameterized circuits and quantum kernels**. In `hyq`, those workflows live in three additive C99 headers that include only the frozen `HYQ_ABI = 3` surface — `shadows.h`, `primitives.h` (`r022a`), and `ansatz.h` (`r022b`) — plus matching stdlib `ctypes` wrappers in `py/hyq/`.

> **Status note:** `r022a-shadows-primitives` and `r022b-ansatz-kernel-library` are **`done`**. Every builder returns an immutable, content-hashed `hyq_owned_circuit` (Python `OwnedCircuit`) with no heap-address leaks (Traps `#35`, `#49`) and scrubbed unused angle slots (Trap `#39`). Every estimator runs through standard `hyq_backend` calls, so the exact same Python or C code runs unchanged on CPU, GPU, and QPU backends.

## Inputs

- [ABI and C99 Interface Rules](../_shared/abi-rules.md)
- [Scientific Honesty & Benchmark Control Rules](../_shared/honesty-rules.md)
- [Known Traps Ledger](../_shared/traps.md) (Traps `#1`, `#35`, `#38`, `#39`, `#42`, `#47`, `#48`, `#49`, `#51`)
- Additive C99 headers: [shadows.h](../include/hyq/shadows.h), [primitives.h](../include/hyq/primitives.h), [ansatz.h](../include/hyq/ansatz.h)
- Python wrappers: [py/hyq/shadows.py](../py/hyq/shadows.py), [py/hyq/primitives.py](../py/hyq/primitives.py), [py/hyq/ansatz.py](../py/hyq/ansatz.py)
- Round records: [r022a-shadows-primitives](../agent_notebook/rounds/r022a-shadows-primitives/CONTEXT.md) · [r022b-ansatz-kernel-library](../agent_notebook/rounds/r022b-ansatz-kernel-library/CONTEXT.md)
- Neighboring chapters: [08 — GPU Acceleration & Benchmarks](08-gpu-acceleration-and-benchmarks.md) · [10 — Cloud QPU Orchestration Blueprint](10-cloud-qpu-orchestration-blueprint.md)

---

## Architecture at a Glance

```mermaid
flowchart LR
    subgraph LIB["Additive r022a / r022b Libraries (pure C99, HYQ_ABI = 3)"]
        SH["shadows.h (collector + path a/b estimators)"]
        PR["primitives.h (OwnedCircuit + Hadamard/SWAP)"]
        AN["ansatz.h (HEA / QNP / UCCSD / FeatureMap / QKernelExt)"]
    end
    PR -->|"hyq_owned_circuit"| AN
    SH -->|"1-RDM / 2-RDM PQK"| AN
    SH -->|"hyq_alg (HYQ_COUNTS + tail)"| BE["hyq_backend (CPU / CUDA GPU / QPU)"]
    PR -->|"1-request evaluators"| BE
    AN -->|"QKernelExt / VQLSAnsatz / VQE"| BE
```

---

## 1. Local Clifford Classical Shadows (`shadows.h`, `py/hyq/shadows.py`)

Full quantum state tomography takes $\mathcal{O}(4^n)$ measurements because it tries to reconstruct every element of $\rho$ at once. **Local Clifford (random Pauli basis) classical shadows** flip the script: measure each qubit independently in a uniformly random $X$, $Y$, or $Z$ basis, store the compact classical outcomes, and compute *many* properties later from the same dataset.

### 1.1 Encoding, Sampling & Collection

- **TensorCircuit-compatible encoding:** `HYQ_SHADOW_X = 1`, `HYQ_SHADOW_Y = 2`, `HYQ_SHADOW_Z = 3` (supporting `1 <= nqubits <= HYQ_SHADOW_MAX_QUBITS = 62`). Any other value returns `HYQ_E_ARG`.
- **Unbiased mod-3 basis sampling:** `hyq_shadow_sample_bases(nqubits, n_snapshots, seed, bases_out)` uses a stateless `SplitMix64` keyed on `(seed, s, q)` and rejects `u == UINT64_MAX`, setting `bases_out[s * nqubits + q] = 1 + (u % 3)` for an exact $1/3$ probability per Pauli basis.
- **Universal `hyq_alg` collector:** `hyq_shadow_collector_new` (Python: `ShadowCollector` / `shadow_collect`) emits adjacent `HYQ_COUNTS` items sharing `(circuit, theta, fold)` with `shots = reps` and one measurement basis tail per setting via `hyq_item.tail`:
  - `X` $\to$ `H`
  - `Y` $\to$ `SDG` then `H`
  - `Z` $\to$ `NULL` tail (for all-`Z` settings)
  - Each non-`NULL` tail carries a **content-hashed `tail.id`** (no heap address — Traps `#35` and `#49`), and `next()` rejects non-finite bound angles with `HYQ_E_NUMERIC` (Trap `#48`).
- **Compact storage:** Each snapshot setting `s` stores `reps` shots as a CSR histogram row (strictly ascending keys, counts summing to `reps`). Bit `q` of every key is logical qubit `q`.
- **Bypassing Trap `#42` for local readout mitigation:** `hyq_readout_fix_new` ([Trap `#42`](../_shared/traps.md)) can mitigate `HYQ_AVERAGES` only, because confusion-matrix inversion produces signed quasi-probabilities that cannot form valid integer `HYQ_COUNTS` histograms. Classical shadows sidestep this cleanly at *estimation* time: pass optional per-qubit confusion rates `ro_u[q] = P(read 1 | 0)` and `ro_d[q] = P(read 0 | 1)` (with `ro_u[q] + ro_d[q] < 1`) in `hyq_shadow_est_options`. Each matched qubit replaces $(-1)^{b_q}$ with its unbiased local inverse:
  $$m_q = \frac{(-1)^{b_q} - (r_d - r_u)}{1 - r_u - r_d}$$
  and ORs `HYQ_FLAG_MITIGATED` into `hyq_shadow_estimate.flags`.

For each single shot $b$, the inverted single-qubit snapshot matrix is:
$$\mu_q = 3 U_q^\dagger |b_q\rangle\langle b_q| U_q - I = \frac{I + 3 s_q P_q}{2}, \qquad s_q = (-1)^{b_q}$$
and a multi-shot setting's snapshot is the average over its `reps` shots.

### 1.2 Path (a): Bare-Bitstring Estimators (`1 <= n <= 62`)

Path (a) never forms a $2^n \times 2^n$ matrix, so it scales directly to `nqubits <= 62`:

- **Single Pauli (`hyq_shadow_estimate_pauli`):** For a Pauli $P = (x, z)$ of weight $w = \mathrm{wt}(P)$, each snapshot evaluates $\prod_q 3 [b_q^{\text{basis}} = P_q] m_q$, contributing a factor of $3^w$ when all $w$ active qubits match the measurement basis (and `0` otherwise).
- **Observable Median-of-Means (`hyq_shadow_estimate_observable`):** Splits the `S` snapshots into `mom_k` contiguous blocks, takes the mean of each block, and returns the median of the block means. Crucially, `hyq` applies Median-of-Means to the **per-snapshot linear sum**:
  $$O_s = c_0 + \sum_t c_t \, o_s(P_t)$$
  **never term-wise!** Why would term-wise medians fail? A weight-$w$ Pauli matches a random local basis with probability only $3^{-w}$, so a fraction $1 - 3^{-w}$ of snapshots yield exactly `0` for that term. Whenever a block contains fewer than roughly $3^w$ settings, more than half the block means are identically `0`, causing the term-wise median to **collapse to `0`**. Summing all terms inside each snapshot first keeps the per-snapshot values dense around $\langle O \rangle$.
- **`1-RDM` (`hyq_shadow_1rdm` / `data.one_rdm()`):** Returns per-qubit Bloch vectors `[(x, y, z)]` and optional `2x2` matrices $(I + \mathbf{r}\cdot\boldsymbol{\sigma})/2$.
- **`k-RDM` (`hyq_shadow_krdm` / `data.krdm()`):** Reconstructs any `1 <= k <= 4` distinct-qubit reduced density matrix via $2^{-k} \sum_P \langle P \rangle P$ over all $4^k$ Paulis. Setting `project_cptp=True` runs the Smolin–Gambetta–Smith (SGS) eigenvalue projection to return the nearest unit-trace positive semidefinite (PSD) matrix.

### 1.3 Path (b): Factored `2x2` Snapshots, U-Statistics & Dense Reconstruction

Path (b) works directly with the factored per-qubit $2 \times 2$ snapshot matrices (`hyq_shadow_snapshot_factors`):

- **$O(1)$ bitwise trace inner product:** For two single-qubit snapshots $\mu_s, \mu_t$, the Hilbert–Schmidt inner product $\mathrm{Tr}(\mu_s \mu_t)$ has only **three** possible values, evaluated in $O(1)$ with bit operations:
  $$\mathrm{Tr}(\mu_s \mu_t) = \begin{cases} 5 & \text{same basis, same bit} \\ -4 & \text{same basis, opposite bit} \\ \tfrac{1}{2} & \text{different basis} \end{cases}$$
- **Purity (`hyq_shadow_purity`):** Estimates $\mathrm{Tr}(\rho_A^2)$ on any non-empty subsystem mask `subsys_mask` as a degree-2 U-statistic over **strictly distinct settings** $s < t$ within each of `mom_k` contiguous blocks (`n_snapshots >= 2 * mom_k`). Two shots from the same basis setting are never paired.
- **2nd Rényi entropy (`hyq_shadow_renyi2`):** Computes $S_2(\rho_A) = -\log_2(\text{purity\_used})$ in bits (`s2_bits`). When `clamp_physical=True`, `purity_raw` is clamped to $[2^{-|A|}, 1]$; when `clamp_physical=False` and `purity_raw <= 0`, it returns `HYQ_E_NUMERIC` with `s2_bits = +inf`.
- **Two-state overlap (`hyq_shadow_overlap`):** Estimates $\mathrm{Tr}(\rho_A \sigma_A)$ from two shadows with `shared_bases_policy` in `{HYQ_SHADOW_BASES_AUTO (0), HYQ_SHADOW_BASES_SHARED (1), HYQ_SHADOW_BASES_INDEPENDENT (2)}` (Python: `"auto"`, `"shared"`, `"independent"`; `bool` rejected per Trap `#47`). When bases are shared (explicitly or via `AUTO` byte-identical detection), pairs `s == t` are **omitted even when `reps > 1`**, requiring `S_rho == S_sigma >= 2 * mom_k`.
- **Trap `#51` — Degree-2 U-statistic variance collapse:** Inside a block of $n_b = 2$ settings, there is only one pair $(X_1, X_2)$, so $\bar{h}_1 = \bar{h}_2 = U_b$ and the naive within-block residual $\sum_s (\bar{h}_s - U_b)^2 \equiv 0$ algebraically — producing fake zero-width confidence intervals `[mean, mean]` at `S == 2` or `S == 2 * mom_k`. For small $n_b \ge 3$, omitting the leave-one-out jackknife factor severely underestimates the variance. `hyq` handles this rigorously ([Trap `#51`](../_shared/traps.md)):
  - `0` variance DOF (`S < 3, K == 1`) $\to$ returns `INFINITY`.
  - Any block with $n_b < 3$ (or $< 2$ per side for independent two-sample overlap) $\to$ falls back to between-block variance across $K \ge 2$ blocks.
  - Otherwise ($n_b \ge 3$) $\to$ applies the exact Sen/Lehmann jackknife scaling $(n_b - 1) / (n_b (n_b - 2)^2)$.
- **Dense reconstruction (`hyq_shadow_reconstruct_dense`):** Reconstructs `1 <= n_subsys <= 10` distinct qubits by Pauli-moment accumulation and a fast per-qubit Pauli-to-matrix transform, with optional SGS `project_cptp=True`.

```python
import hyq

with hyq.NoiselessSim() as sim, \
     hyq.shadow_collect(prep_circuit, sim, n_snapshots=2000, reps=4, seed=7) as data:
    est_p = data.estimate_pauli("XXZ", mom_k=10)
    est_h = data.estimate_observable(H, mom_k=10, ro_u=ro_u, ro_d=ro_d)
    bloch, rho1_list = data.one_rdm(mom_k=10)
    rho_2q = data.krdm([0, 1], project_cptp=True)
    pur = data.purity([0, 1], mom_k=10)
    s2 = data.renyi2([0], mom_k=10, clamp_physical=True)
    ov = data.overlap(other_data, [0, 1], mom_k=10, shared_bases="auto")
    rho_dense = data.reconstruct_dense([0, 1, 2], project_cptp=True)
```

---

## 2. Hadamard Test & Copy-Based (`2n` / `2n+1`) Primitives (`primitives.h`, `py/hyq/primitives.py`)

When you need coherent inner products $\langle\psi_a|\psi_b\rangle$, operator matrix elements $\langle\psi_a|O|\psi_b\rangle$, or nonlinear state overlaps $\mathrm{Tr}(\rho\sigma)^k$, `primitives.h` builds exact, content-hashed `hyq_owned_circuit` objects and provides **one-request evaluators** that run on any `hyq_backend`.

### 2.1 Exact Zero-Relative-Phase Controlled Lowering (All 18 `core.h` Gates)

A Hadamard test measures interference between the $|0\rangle$ and $|1\rangle$ branches of an ancilla, so controlled lowering must preserve the **exact relative phase** between the control branches (only a global phase of the whole circuit may differ). `hyq_prim_controlled_new` lowers all 18 `core.h` gates:

| Gate(s) | Controlled lowering (control `c`, target `t` or `q0, q1`) |
|---|---|
| `X`, `Z` | `CX`, `CZ` |
| `Y` | `SDG; CX; S` |
| `H` | `RY(-pi/4); CZ; RY(+pi/4)` |
| `S` / `SDG` | `CP(±pi/2) = RZ(c, ±pi/4) RZ(t, ±pi/4) RZZ(c, t, ∓pi/4)` |
| `SX` | `C(RX(pi/2)); RZ(c, +pi/4)` |
| `RX`, `RY`, `RZ` | Halving sandwich: `R(t/2); CZ\|CX\|CX; R(-t/2); CZ\|CX\|CX` |
| `PRX(a0, a1)` | `RZ(-a1); C(RX(a0)); RZ(+a1)` |
| `U3(a0, a1, a2)` | `C(RZ(a2)); C(RY(a0)); C(RZ(a1))` |
| `RZZ` / `PAULI_ROT` | `P(+a0/2)` then `(Z_c P)(-a0/2)` |
| `CX` | `CCX` (`6` `CX` gates) |
| `CZ` | `H; CCX; H` |
| `SWAP` | `CSWAP = CX; CCX; CX` |
| `ECR` | `C(PAULI_ROT(+pi/2; x = 1 << q1, z = 1 << q0)); CX(c, q0)` |

For combined circuits, operand parameters are concatenated in argument order (`theta = [theta_a..., theta_b..., ...]`). `imag_part` selects `"real"` (`HYQ_PRIM_REAL = 0`, $\langle Z_{\text{anc}}\rangle = \mathrm{Re}$), `"imag"` (`HYQ_PRIM_IMAG = 1`, `SDG; H`, $\langle Z_{\text{anc}}\rangle = \mathrm{Im}$), or `"body"` (`HYQ_PRIM_BODY_ONLY = -1`, stops after the controlled body so evaluators can share one body across two tails).

### 2.2 Primitive Circuit Builders & One-Request Evaluators

- **Standard Hadamard test (`n + 1` qubits, `anc = n`):** `hadamard_pauli`, `hadamard_pauli_rot`, and `hadamard_unitary` measure $\mathrm{Re}/\mathrm{Im}\,\langle\psi|P|\psi\rangle$, $\langle\psi|e^{-i(\theta/2)P}|\psi\rangle$, or $\langle\psi|U|\psi\rangle$.
- **Overlap Hadamard test (`n + 1` qubits):** Measures $\langle X_{\text{anc}}\rangle + i\langle Y_{\text{anc}}\rangle = +\langle\psi_a|\psi_b\rangle$ (not the conjugate!) using two wirings:
  - `HYQ_OVERLAP_CTRL_BOTH (0)` / `"ctrl_both"`: `H; X; C(U_a); X; C(U_b)`
  - `HYQ_OVERLAP_CTRL_UDAG_U (1)` / `"udag_u"`: `H; C(U_b); C(U_a^dagger)` — note the **time order**: `U_b` is applied *first*, then `U_a^dagger`.
- **Matrix-element Hadamard test (`n + 1` qubits):** Uses the `CTRL_BOTH` body followed by measuring `X_anc` / `Y_anc` $\otimes$ `P` directly (no controlled `P`!). `eval_matrix_element` partitions a Pauli-sum observable $O$ into qubit-wise-commuting (QWC) groups and submits two tails per group: $\langle X_{\text{anc}} O_g \rangle$ and $\langle Y_{\text{anc}} O_g \rangle$.
- **Ancilla SWAP test (`2n + 1` qubits):** `U_a` on `0..n-1`, `U_b` on `n..2n-1`, `anc = 2n`. Measures $\langle Z_{\text{anc}}\rangle = \mathrm{Tr}(\rho\sigma)$.
- **Destructive SWAP test (`2n` qubits, no ancilla, `n <= 31`):** Runs `U_a` and `U_b` in parallel, then a depth-2 Bell-basis layer (`CX(q, n + q); H(q)`), and computes the singlet parity estimator $\mathbb{E}[(-1)^{\mathrm{popcount}(a \,\&\, b)}] = \mathrm{Tr}(\rho\sigma)$ (`destructive_swap_parity`). In `eval_destructive_swap`, `shots > 0 && (n > 6 || !use_averages)` uses `HYQ_COUNTS` parity; otherwise (`n <= 6`) it evaluates the $4^n$-term diagonal observable $\prod_q (I + Z_q + Z_{n+q} - Z_q Z_{n+q}) / 2$ via `HYQ_AVERAGES`.
- **Multi-copy controlled SWAP (`2 n_copies n + 1 <= 62` qubits):** Measures $\langle Z_{\text{anc}}\rangle = \mathrm{Tr}(\rho\sigma)^{n_{\text{copies}}}$.
- **Generalized Helstrom classifier (`2 n_copies n + 2 <= 62` qubits):** Prepares label qubit `L = 2 n_copies n` as $\sqrt{w_+}|0\rangle + \sqrt{1 - w_+}|1\rangle$, routes `U_plus` (`L = 0`) / `U_minus` (`L = 1`) into data copies, `U_test` into test copies, and runs a SWAP test with ancilla `A = L + 1`. Measuring $Z_A Z_L$ gives:
  $$\langle Z_A Z_L \rangle = w_+ |\langle\psi_+|\tilde\psi\rangle|^{2 n_c} - (1 - w_+) |\langle\psi_-|\tilde\psi\rangle|^{2 n_c}$$

### 2.3 Working with `OwnedCircuit(Handle)` in Python

`OwnedCircuit` subclasses `Handle`, so it participates in Trap `#38` borrow counting (closing it early never causes a use-after-free while an `Algorithm` holds a pointer), exposes read-only `.nqubits`, `.nparams`, `.nops`, `.id`, and converts to a mutable `Circuit` with `.to_circuit()` or renders directly with `.draw()`.

```python
import hyq

with hyq.hadamard_unitary(prep, U, imag_part="imag") as hc:
    print(hc.nqubits, hc.nparams, hc.nops, hex(hc.id))
    mutable_copy = hc.to_circuit()
    hc.draw("text")

with hyq.NoiselessSim() as sim:
    val = hyq.eval_overlap(U_a, U_b, sim, mode="udag_u", theta=theta_ab)
print(val.value, val.std_error)  # PrimValue: value == <psi_a|psi_b>
```

---

## 3. Ansatz, Feature-Map & Extended-Kernel Library (`ansatz.h`, `py/hyq/ansatz.py`)

### 3.1 Variational Ansätze

- **Hardware-Efficient Ansatz (`hea`, `hea_nparams`):** Parameterized by `rot` (`ry`, `ry_rz`, `rx_rz`, `u3`), `entangler` (`cx`, `cz`, `ecr`), `topology` (`linear`, `ring`, `brick`, `full`, `custom` with `pairs`), and `final_rot_layer`.
- **Trap `#1` single-bond `RY-CZ` (`ry_cz`):** Simultaneous full `CZ` layers between `RY` layers fail reachability on 3- and 4-qubit lines ([Trap `#1`](../_shared/traps.md)). `ry_cz` applies one `CZ` bond at a time dressed immediately by `RY` on both active qubits. Passing `nbonds=0` picks the default bond count (`0` for `n=1`, `1` for `n=2`, $2^{n-1} + n - 3$ for $n \ge 3$), giving `nparams = n + 2 * nbonds`.
- **Number-Preserving Fabrics (`np_fabric`, `np_fabric_nparams`):**
  - `HYQ_NP_QUBIT_GIVENS` (`"givens"`, `n >= 2`): brick-wall 2-qubit Givens gates conserving total particle number $N$; `nparams = layers * (n - 1)`.
  - `HYQ_NP_SPIN_ADAPTED_QNP` (`"qnp"`, even `n = 2M >= 4`, `INTERLEAVED`): brick-wall 4-wire gates on `(2m, 2m+1, 2m+2, 2m+3)` combining pair exchange and spin-equal hoppings with **interior Jordan–Wigner (JW) parity $Z$-strings**, conserving $N_\alpha$, $N_\beta$, and $S^2$; `nparams = layers * (n - 2)`.
- **Algebraic-JW `UCCSD` (`uccsd`, `uccsd_nparams`):** Builds $T - T^\dagger = i\sum_P c_P P$ directly in C by multiplying JW factors (no sign tables), supporting `HYQ_SPIN_INTERLEAVED` (`"interleaved"`) and `HYQ_SPIN_BLOCKED` (`"blocked"`), `trotter_steps >= 1`, `trotter_order` (`1` or `2`), and `hf_override`:
  - `HYQ_UCCSD_SPIN_CONSERVING` (`"spin_conserving"`):
    $$n_{\text{params}} = O_\alpha V_\alpha + O_\beta V_\beta + \binom{O_\alpha}{2}\binom{V_\alpha}{2} + \binom{O_\beta}{2}\binom{V_\beta}{2} + O_\alpha V_\alpha O_\beta V_\beta$$
  - `HYQ_UCCSD_SINGLET` (`"singlet"`, with $O_\alpha = O_\beta = O$, $V = n_{\text{spatial}} - O$):
    $$n_{\text{params}} = 2 O V + \binom{O V}{2}$$
    Note that a `SINGLET` `t2_2` parameter owns up to 4 spin combinations that do **not** commute with each other, so its exponential is Trotter-split (`exact` only as `trotter_steps -> infinity`).

### 3.2 Five Feature Maps & Bilinear Expander

`FeatureMap` constructs both `.circuit` and its paired input expander `.expand(X)` (`hyq_fmap_expand_features`):

| Kind | Encoding | Notes |
|---|---|---|
| `ANGLE` (`"angle"`) | Single `rot_gate(q, x_q)` per qubit | `rx`, `ry`, or `rz` (default `ry`) |
| `REUPLOAD` (`"reupload"`) | Layered `RY(q, w_{l,q} x_f)` + optional trainable `RY`/`RZ` + `CZ` | Fixed affine `weights` multiply data only; trainable parameters appended at `d + 2(l n + q) + {0, 1}` |
| `ZZ` (`"zz"`) | `reps` $\times$ `[H all; RZ(2 x_q); RZZ(2 (pi - x_j)(pi - x_k))]` | Requires `.expand(X)` bilinear pair features |
| `IQP` (`"iqp"`) | `reps` $\times$ `[H all; RZ(2 x_q); RZZ(2 x_j x_k)]` | Requires `.expand(X)` bilinear pair features |
| `PAULI` (`"pauli"`) | `reps` $\times$ `[H all; 1-/2-letter Pauli templates]` | Default `paulis="Z,ZZ"` matches `ZZ`; requires `.expand(X)` for 2-letter terms |

### 3.3 Six-Mode `QKernelExt`

`QKernelExt` runs six quantum-kernel estimators across `gram`, `krr`, `svm`, or `helstrom` tasks on any `hyq_backend`:

1. **`ADJOINT` (`"adjoint"`):** $|\langle 0|U^\dagger(x_i) U(x_j)|0\rangle|^2$ (`AVERAGES` projector for $n \le 10$ exact, `COUNTS` key-0 for shots $> 0$, `EXACT_STATE` overlaps for $n > 10$ exact).
2. **`DESTRUCTIVE_SWAP` (`"destructive_swap"`):** $2n$-qubit Bell-basis parity $\mathrm{Tr}(\rho_i \rho_j)$; setting `normalize_diagonal=True` measures purities $P_i$ and computes $K_{ij} / \sqrt{P_i P_j}$.
3. **`SWAP_TEST` (`"swap_test"`):** $(2n + 1)$-qubit ancilla SWAP test $\langle Z_{2n} \rangle = \mathrm{Tr}(\rho_i \rho_j)$.
4. **`PQK_EXACT` (`"pqk_exact"`):** $3N$ `AVERAGES` items (`X`/`Y`/`Z` tails) computing $\exp(-\gamma \sum_q \|\rho_q - \rho'_q\|_F^2)$.
5. **`PQK_SHADOW` (`"pqk_shadow"`):** Classical-shadow projected quantum kernel using `1-RDM` (`rdm_order=1`) or all-pairs `2-RDM` (`rdm_order=2`), with `n_snapshots`, `shadow_reps`, `mom_k`, and `seed`.
6. **`HELSTROM` (`"helstrom"`):** $f(\tilde x) = \sum_m w_m y_m |\langle\phi(x_m)|\phi(\tilde x)\rangle|^{2 n_c}$ via multi-copy SWAP tests.

### 3.4 Reusable Circuit & Solver Helpers

- **`prep_bitstring(nqubits, mask)`:** Emits `X` on every set bit of `mask`.
- **`prep_amplitudes(vec)`:** Möttönen tree of Gray-code uniformly controlled `RY` (moduli) followed by `RZ` (phases when complex) preparing $|0\rangle \to \sum_k c_k |k\rangle / \|c\|$ up to a global phase (`nqubits` `1..16`).
- **`trotter_circuit(nqubits, H, dt, steps, order=2)`:** Product formula for $e^{-i H \, dt}$ (`order=1` forward step, `order=2` symmetric Strang forward/reverse half-steps; identity terms skipped).
- **`qaoa_ansatz(nqubits, cost_H, depth_p=1, mixer="x", ...)`:** Builds a QAOA circuit usable inside `hyq.VQE` with `theta = (gamma..., beta...)`. Supports `"x"`, `"xy_ring"`, `"xy_custom"` (`pairs`), and Egger et al. `"warm_start"` (`warm_c_star` in `[0, 1]`, preparing $P(q = 1) = c_q^*$ exactly at $\gamma = \beta = 0$).
- **`VQLSAnsatz(A, b, custom_ansatz, **options)`:** Runs `hyq_vqls` on a caller-supplied real-amplitude ansatz (`H, X, Z, CX, CZ, SWAP, RY`, each parameter used exactly once with `scale = +-1`).

```python
import hyq

with hyq.uccsd(8, n_alpha=2, n_beta=2, variant="singlet", trotter_order=2) as U:
    fm = hyq.FeatureMap("zz", nqubits=3, reps=2)
    with fm.circuit:
        X_exp = fm.expand(X_raw)
        with hyq.NoiselessSim() as sim, \
             hyq.QKernelExt(fm.circuit, X_exp, mode="destructive_swap", normalize_diagonal=True) as ker:
            K = hyq.run(ker, sim).values
```

---

## Cross-References

- **GPU execution:** All three additive libraries submit standard `hyq_backend` requests, so they transparently inherit the CUDA FP64 backend described in [08 — GPU Acceleration & Benchmarks](08-gpu-acceleration-and-benchmarks.md).
- **Cloud QPU execution:** The content-hashed `tail.id` and `hyq_owned_circuit.id` invariants (Traps `#35`, `#49`) and one-request primitive evaluators plug directly into the Phase 13 provider architecture in [10 — Cloud QPU Orchestration Blueprint](10-cloud-qpu-orchestration-blueprint.md).
- **Trap protections:** [Known Traps Ledger](../_shared/traps.md) — `#1` (full-layer `CZ` reachability), `#35`/`#49` (content-hashed IDs, no heap pointers), `#38` (handle borrow counting), `#39` (scrubbed unused angle slots), `#42` (local readout inverse bypass), `#47` (strict `bool` guards), `#48` (non-finite bound angles), and `#51` (degree-2 U-statistic variance collapse).
