# 11 — Excited States, VarQITE & Shadow-Pool ADAPT-VQE (plus Live Cloud Providers)

In Chapters [01](01-architecture-and-abi.md)–[09](09-shadows-hadamard-ansatz-library.md) we learned how to compile circuits, model hardware noise, mitigate errors, find ground states with `VQE`/`QAOA`, and measure observables with classical shadows. In [Chapter 10](10-cloud-qpu-orchestration-blueprint.md) we sketched the blueprint for running those algorithms on paid cloud QPUs.

This chapter introduces the three Phase 13 capabilities that are now **live** in `hyq` (all strictly additive to the frozen `HYQ_ABI = 3` headers):

1. **Live Cloud QPU Providers** (`py/hyq/providers/`, `r023a`) and upgraded calibration fetcher (`_tools/fetch_ibm_cal.py`).
2. **Excited-State Algorithms** ([excited.h](../include/hyq/excited.h) / [excited.py](../py/hyq/excited.py), `r023b`): regularized Hermitian GEVP, `QSE`, `NO-QKD`, 3-mode `VQD`, and weighted `SSVQE`.
3. **Natural-Gradient & Adaptive Solvers** ([adaptive.h](../include/hyq/adaptive.h) / [adaptive.py](../py/hyq/adaptive.py), `r023c`): `QNG`, McLachlan `VarQITE`, and `ShadowAdapt`.

```mermaid
flowchart LR
    P["py/hyq/providers/ (r023a)"] --> C["CloudQpuAdapter & JobManifest"]
    E["excited.h / excited.py (r023b)"] --> G["QSE, NO-QKD, VQD, SSVQE"]
    A["adaptive.h / adaptive.py (r023c)"] --> N["QNG, VarQITE, ShadowAdapt"]
    C --> B["Any hyq Backend or Cloud QPU"]
    G --> B
    N --> B
```

---

## 1. Bridge from Chapter 10: Cloud QPU Providers Are Now Live (`r023a`)

Chapter [10](10-cloud-qpu-orchestration-blueprint.md) identified the engineering gaps between a local simulator and a paid cloud queue: SDK-neutral translation, crash-safe job persistence, cost quoting, single-owner mitigation, and physical-qubit readout slicing. All of them are implemented as a stdlib-only Python package in `py/hyq/providers/` (SDKs load lazily only when a real transport is constructed):

| Component | Source | What It Provides |
|---|---|---|
| `CloudQpuAdapter` | [base.py](../py/hyq/providers/base.py) | `PythonQpuBackend` subclass enforcing single `mitigation_owner` (`"hyq"` forces `optimization_level = 0`, refuses provider switches; `"provider"` forbids `fold > 1`, folded/twirled/DD snapshots, and `twirl_samples > 1`). |
| `JobManifest` | [manifest.py](../py/hyq/providers/manifest.py) | Durable SQLite (`WAL`, `synchronous=FULL`) or atomic JSON fingerprint store (`absent` -> `"submitted"` -> `"completed"` / `"failed"`). Canonical SHA-256 fingerprints (`compute_item_fingerprint`, `options_sha256`) never trust heap pointers or `repr(float)`. |
| `translate_item` & `emit_qasm3` | [translate.py](../py/hyq/providers/translate.py) | Exact lowering (`PAULI_ROT`, `PRX`, `U3`) into an SDK-neutral `TranslatedCircuit` IR (`IROp` tuple), layout checks (`check_readout_layout`), `lower_native`, `lower_to_cx`, `fold_two_qubit`, and OpenQASM 3 emission without regex patching. |
| `RateCard` & `CostEstimator` | [base.py](../py/hyq/providers/base.py) | Pre-flight quoting (`CostQuote`) over planned jobs using per-task, per-shot, and per-minute rates plus gate/readout/reset durations. Presets (`ibm_payg`, `braket_sv1`, `braket_ankaa`, `braket_aria`, `braket_garnet`, `ionq_aria`, `iqm_garnet`, `free`) are illustrative snapshots to verify before spend. |
| `WarmStartPipeline` | [base.py](../py/hyq/providers/base.py) | Optimizes locally on CPU/GPU, then evaluates $\theta^*$ once on the cloud adapter using the pinned layout and `slice_physical_readout` when a `cal_bundle` is supplied under `mitigation_owner="hyq"`. |
| `MockCloudTransport` | [base.py](../py/hyq/providers/base.py) | Deterministic queue emulator over a local `hyq` simulator with `SimulatedCrash` injection (`fail_on_calls`), configurable poll ticks, optional physical readout error, and fingerprint-seeded counts. |
| Lazy provider adapters | [__init__.py](../py/hyq/providers/__init__.py) | `IbmRuntimeAdapter` ([ibm_runtime.py](../py/hyq/providers/ibm_runtime.py)), `BraketAdapter` ([braket.py](../py/hyq/providers/braket.py)), `IonQAdapter` ([ionq.py](../py/hyq/providers/ionq.py)), and `IqmAdapter` ([iqm.py](../py/hyq/providers/iqm.py)), plus `get_provider(name, **kw)`. |

### Calibration Fetcher Upgrades (`_tools/fetch_ibm_cal.py`)

Real devices rarely give you qubits `0..k-1` with uniform quality. `_tools/fetch_ibm_cal.py` now includes:

- **`select_connected_subgraph`:** greedy lowest-2Q-error connected growth returning the sorted device qubit list (`physical_qubit_map` in `fetch_meta.json`), asserted connected.
- **Honest `T2star`:** recorded only when the device actually reports $T_2^*$ (never copied from $T_2$); `fetch_meta.json` logs `"t2star_measured": true|false`.
- **Qiskit v2 `Target` support:** `target_to_dict` and `normalize_target` ingest modern `Target` schemas alongside legacy `backend_properties`.
- **Heron `freq_ghz=0` guard:** if a device redacts qubit frequencies as `0` (such as Heron / `FakeTorino`), the `freq_ghz` key is omitted rather than emitting invalid zeros.

---

## 2. Excited-State Algorithms (`excited.h` / `excited.py`, `r023b`)

Ground-state VQE finds the lowest eigenvalue $E_0$ of a Hamiltonian $H$. Many scientific questions—spectral gaps, excitation energies, response poles—require the lowest $K$ eigenvalues $E_0 \le E_1 \le \dots \le E_{K-1}$. `hyq` splits excited-state methods into two families: **subspace diagonalization** (`QSE`, `NO-QKD`) and **variational excited-state optimization** (`VQD`, `SSVQE`).

All four constructors live in [excited.h](../include/hyq/excited.h) (pure C99, additive to `HYQ_ABI = 3`, includes only `core.h`, `opt.h`, and `primitives.h`) with stdlib Python wrappers in [excited.py](../py/hyq/excited.py).

### 2.1 Regularized Hermitian GEVP (`hyq_gevp_solve_hermitian`)

Both `QSE` and `NO-QKD` build a $d \times d$ Hermitian Hamiltonian matrix $H_{ij} = \langle \psi_i | H | \psi_j \rangle$ and overlap (Gram) matrix $S_{ij} = \langle \psi_i | \psi_j \rangle$, then solve the generalized eigenvalue problem:

$$H c_m = E_m S c_m, \qquad c_m^\dagger S c_{m'} = \delta_{mm'}.$$

On noisy or near-linearly-dependent bases, $S$ can have tiny or slightly negative eigenvalues. `hyq_gevp_solve_hermitian` ([alg/src/qse.c](../alg/src/qse.c)) handles this cleanly:

1. **Scale and Hermitize:** `S` is Hermitized and divided by $s_{\max} = \max_{i,j} |S_{ij}|$ ($s_{\max} = 0$ returns `HYQ_E_NUMERIC`).
2. **Jacobi PSD check and truncation:** Let `sigmax` $= \max_a |\sigma_a|$ over the eigenvalues of the scaled $S$, and set $\tau = \max(\text{sv\_tol}, 10^{-12}) \cdot \text{sigmax}$. Any $\sigma_a < -\tau$ fails with `HYQ_E_NUMERIC` (refusing indefinite matrices). Directions with $\sigma_a > \tau$ are kept (rank $r$, condition number `cond_s` $= \text{sigmax} / \sigma_{\min}$).
3. **Scale-invariant residual:** $H$ is scaled by $h_{\max} = \max_{i,j} |H_{ij}|$. The residual $\|H c_m - E_m S c_m\|_2 / \max(1, |E_m|)$ is accumulated in units of $q_s = \max(h_{\max}, s_{\max} |E_m|)$ so extreme scales never overflow (Traps `#30` / `#32`).
4. **First-order shot error `sigma`:** When sampled, each eigenvalue's propagated standard error $\sigma_m$ is computed as a **scaled 2-norm** over the measured scalar sensitivities:

$$\sigma_m = \left\| \left( c_m^\dagger \left( \frac{\partial H}{\partial q_u} - E_m \frac{\partial S}{\partial q_u} \right) c_m \sqrt{\mathrm{Var}(q_u)} \right)_u \right\|_2.$$

A non-finite residual or $\sigma_m$ returns `HYQ_E_NUMERIC`, never a silent `0` or `+Inf`.

### 2.2 Operator QSE vs. Multi-State NO-QKD

| Method | Basis $\lvert\psi_i\rangle$ | Circuits Built | Report `values` |
|---|---|---|---|
| `QSE` | $E_i \lvert\psi_{\text{ref}}(\theta)\rangle$ (include identity `I` to keep $\lvert\psi_{\text{ref}}\rangle$) | Single request measuring every distinct non-identity product Pauli in $E_i E_j$ and $E_i H E_j$ (QWC-grouped when `group_commuting=1`). | `[E_0..E_{k-1}, sigma_0..sigma_{k-1}]` (`subspace_split(rep)`) |
| `NOQKD` | $U_i(\theta_i)\lvert 0\rangle$ (arbitrary circuits of equal width $n \le 61$) | Diagonal $H_{ii}$ on $n$ qubits; off-diagonal $S_{ij}, H_{ij}$ ($i < j$) via one $(n+1)$-qubit `HYQ_OVERLAP_CTRL_BOTH` Hadamard body per pair with ancilla $X/Y$ basis tails (`2 C` shared-body tails when sampled). | `[E_0..E_{k-1}, sigma_0..sigma_{k-1}]` (`diagnostics()` returns `(kept_rank, cond_s)`) |

Notice why `CTRL_BOTH` shared-body tails matter on real hardware: the expensive controlled state-preparation body is compiled once per pair $(i, j)$ and reused across the real ($X$) and imaginary ($Y$) ancilla measurements as well as all qubit-wise-commuting (QWC) cliques of $H$.

### 2.3 Variational Deflation (`VQD`) & Subspace-Search VQE (`SSVQE`)

When your basis states cannot be prepared directly as excitations, you can optimize parameterized states:

- **`VQD`:** Finds states $k = 0, \dots, K-1$ sequentially by minimizing the penalized objective:
  $$L_k(\theta) = \langle \psi(\theta) | H | \psi(\theta) \rangle + \sum_{j < k} \beta_j \lvert \langle \psi(\theta) | \psi(\theta_j^*) \rangle \rvert^2.$$
  Three overlap modes are supported (`overlap="adjoint"` on $n$ qubits, `"destructive_swap"` on $2n$ qubits, `"swap_test"` on $2n+1$ qubits). Crucially, `report.values` stores `[E_0..E_{K-1}, theta_0*..]` where each $E_k$ is the **unpenalized** $\langle H \rangle$ re-measured at $\theta_k^*$, and `alg.max_overlap()` reports $\max_{j<k} |\langle \psi_k^* | \psi_j^* \rangle|^2$.
- **`SSVQE`:** Minimizes a single weighted sum over $K$ orthogonal computational basis inputs $|x_k\rangle$ with strictly decreasing weights $w_0 > w_1 > \dots > w_{K-1} > 0$:
  $$L(\theta) = \sum_{k=0}^{K-1} w_k \langle x_k | U^\dagger(\theta) H U(\theta) | x_k \rangle.$$
  One borrowed optimizer drives all $K$ states simultaneously; `report.values = [E_0..E_{K-1}, theta*]`.

Default `fold` is `1` (ZNE off by default, Trap `#9`), and every bound angle is checked finite before issuing a backend request (Trap `#48`).

```python
import hyq

H = hyq.Observable([("IZ", -0.6), ("ZI", -0.4), ("XX", 0.3), ("ZZ", 0.2)])
ref = hyq.Circuit(2, 0).x(0)
ops = [hyq.Observable([("II", 1.0)]), hyq.Observable([("XI", 1.0)]),
       hyq.Observable([("IX", 1.0)]), hyq.Observable([("XX", 1.0)])]
with hyq.NoiselessSim(seed=1) as sim, \
        hyq.hea(2, layers=1, rot="ry", entangler="cx", topology="linear") as ansatz:
    with hyq.QSE(ref, H, ops, n_states=3) as qse:
        r_qse = hyq.run(qse, sim)
        E_qse, sig_qse = hyq.subspace_split(r_qse)
        rank, cond_s = qse.diagnostics()
    with hyq.VQD(ansatz, H, n_states=2, overlap="swap_test",
                 max_evals_per_state=250, seed=1) as vqd:
        r_vqd = hyq.run(vqd, sim)
        ov = vqd.max_overlap()
    with hyq.COBYLA([0.2] * ansatz.nparams, max_evals=250) as opt, \
            hyq.SSVQE(ansatz, H, opt, n_states=2, weights=[2.0, 1.0]) as ssvqe:
        r_ss = hyq.run(ssvqe, sim)

print(f"QSE E={E_qse}, rank={rank}, cond={cond_s:.2f}")
print(f"VQD E={r_vqd.values[:2]}, max_overlap={ov:.2e}")
print(f"SSVQE E={r_ss.values[:2]}")
```

---

## 3. Quantum Natural Gradient, McLachlan VarQITE & ShadowAdapt (`adaptive.h` / `adaptive.py`, `r023c`)

Standard VQE optimizers treat parameter space as flat Euclidean space $\mathbb{R}^P$. On a quantum manifold, two equal steps $\Delta\theta$ can rotate the physical state $|\psi(\theta)\rangle$ by wildly different angles. [adaptive.h](../include/hyq/adaptive.h) (pure C99, additive to `HYQ_ABI = 3`) provides geometry-aware optimization (`QNG`, `VarQITE`) and adaptive ansatz growth (`ShadowAdapt`).

### 3.1 Untied Pauli-Rotation Lowering & Parameter-Shift Gradient

Before measuring gradients or metrics, `qn_lower` ([alg/src/qng_varqite.c](../alg/src/qng_varqite.c)) lowers every active parameterized gate occurrence $u$ (`param >= 0`, `scale != 0`) into a single Pauli rotation $\exp(-i \tilde{\theta}_u / 2 \, P_u)$ with $\tilde{\theta}_u = s_u \theta_{p(u)} + b_u$:

- `RX`, `RY`, `RZ`, `RZZ`, `PAULI_ROT` map directly.
- `PRX(a0, a1)` lowers in time order to `RZ(-a1); RX(a0); RZ(+a1)`.
- `U3(a0, a1, a2)` lowers in time order to `RZ(a2); RY(a0); RZ(a1)`.

The exact parameter-shift rule then evaluates $\partial E / \partial \tilde{\theta}_u = \frac{1}{2}[E(\tilde{\theta} + \frac{\pi}{2} e_u) - E(\tilde{\theta} - \frac{\pi}{2} e_u)]$ per occurrence, accumulating tied parameters via the chain rule $\partial E / \partial \theta_p = \sum_{u: p(u)=p} s_u \, \partial E / \partial \tilde{\theta}_u$.

### 3.2 Fubini-Study Metric Modes: `DIAG`, `BLOCK_DIAG`, `FULL`

The quantum geometric tensor (real part = Fubini-Study metric $g$) pulls back state-space distance onto parameter space: $g_{pq} = \sum_{u \in p, v \in q} s_u s_v \tilde{g}_{uv}$.

| Mode | Enum | Formula & Cost |
|---|---|---|
| `DIAG` | `HYQ_METRIC_DIAG` (`1`) | $\tilde{g}_{uu} = (1 - F(\tilde{\theta}, \tilde{\theta} + \pi e_u)) / 4$ via `overlap_mode` circuits ($O(P)$). |
| `BLOCK_DIAG` | `HYQ_METRIC_BLOCK_DIAG` (`2`) | Groups qubit-disjoint occurrences into ASAP layers; within each layer $\tilde{g}_{uv} = (\langle P_u P_v \rangle - \langle P_u \rangle \langle P_v \rangle)/4$ in one QWC item per layer ($O(\text{layers})$). |
| `FULL` | `HYQ_METRIC_FULL` (`3`) | `DIAG` on the diagonal; off-diagonal 4-shift overlap Hessian $\tilde{g}_{uv} = -\frac{1}{8}[F_{++} - F_{+-} - F_{-+} + F_{--}]$ at shifts $\pm\pi/2$ ($O(P^2)$). |

### 3.3 `QNG` vs. McLachlan `VarQITE`

At each iteration $k$, `hyq` measures $E_k$, $\nabla E_k$, and $g_k$ in **one request**. It symmetrizes $g$, scales by $\max |g_{ij}|$ ($g = 0$ falls back to pure damping, Trap `#30`), diagonalizes by Jacobi, optionally clips negative noisy eigenvalues to `0` (`clip_psd=1`), and solves:

$$(g_{\mathrm{PSD}} + \lambda I) \, \Delta\theta = -\alpha \nabla E.$$

The **only** difference in the update equation is the factor $\alpha$:

- **`QNG`** (`default metric="block_diag"`, `step_size = eta = 0.1`): $\alpha = \eta$.
- **McLachlan `VarQITE`** (`default metric="full"`, `step_size = dtau = 0.05`): $\alpha = \Delta\tau / 2$, matching McLachlan's variational principle $g \, \dot{\theta} = -\frac{1}{2} \nabla E$ for imaginary-time evolution $e^{-\tau H} |\psi_0\rangle$.

Enabling `enforce_monotonic=1` halves the step up to `max_backtracks` times if $E_{k+1} > E_k$.

### 3.4 Shadow-Pool ADAPT-VQE (`ShadowAdapt`)

Fixed-depth ansaetze either lack expressivity or waste two-qubit gates. `ShadowAdapt` grows a circuit from a parameter-free reference state and a pool $\{A_k\}_{k=1}^M$ of Hermitian Pauli sums whose internal terms commute pairwise (so $\exp(-i\theta A_k / 2) = \prod_t \mathrm{PAULI\_ROT}(c_t \theta)$).

The gradient of appending $A_k$ at $\theta = 0$ is:

$$g_k = \left.\frac{\partial}{\partial \theta} \langle \psi | e^{+i\theta A_k/2} H e^{-i\theta A_k/2} | \psi \rangle \right|_{\theta=0} = \langle \psi | C_k | \psi \rangle, \qquad C_k = \frac{i}{2}[A_k, H].$$

`sa_commutator` ([alg/src/shadow_adapt.c](../alg/src/shadow_adapt.c)) precomputes every $C_k$ exactly using mod-4 Pauli algebra. At each macro-step $m$:

1. **Screen all $M$ gradients in ONE request:** either a single `HYQ_COUNTS` classical-shadow batch (`n_snapshots` settings keyed on `seed ^ m`, Trap `#8`; median-of-means over `mom_k` blocks; optional per-qubit readout inverse `ro_u`/`ro_d`), or one exact `HYQ_AVERAGES` item (`use_exact_gradients=True`).
2. **Select or stop:** pick $k^* = \arg\max_k |g_k|$ (forbidding $k^* = k_{\text{prev}}$ when `allow_repeat_adjacent=False` and `pool_size > 1`). Stop if $|g_{k^*}| < \text{grad\_tol}$ or `max_ops` operators are appended.
3. **Append and re-optimize:** append $A_{k^*}$ and re-optimize all parameters warm-started at $[\theta_{\text{prev}}, 0]$ using `inner` (`"cobyla"`, `"spsa"`, `"cmaes"`, or `"qng"` with `BLOCK_DIAG`).

```python
import hyq

H = hyq.Observable([("ZZ", 0.5), ("XI", -0.6), ("IX", -0.6)])
ref = hyq.Circuit(2, 0)
pool = [hyq.Observable([("YI", 1.0)]), hyq.Observable([("IY", 1.0)]),
        hyq.Observable([("YZ", 1.0)]), hyq.Observable([("ZY", 1.0)])]
with hyq.NoiselessSim(seed=1) as sim, \
        hyq.hea(2, layers=1, rot="ry", entangler="cx", topology="linear") as ansatz:
    theta0 = [0.2] * ansatz.nparams
    with hyq.QNG(ansatz, H, theta0, metric="block_diag", step_size=0.2, max_steps=30) as qng:
        r_qng = hyq.run(qng, sim)
        traj_qng = qng.trajectory()
    with hyq.VarQITE(ansatz, H, theta0, step_size=0.05, max_steps=40, grad_tol=0.0) as vq:
        r_vq = hyq.run(vq, sim)
    with hyq.ShadowAdapt(ref, H, pool, inner="cobyla", max_ops=4,
                         use_exact_gradients=True, grad_tol=1e-3, seed=7) as adapt:
        r_ad = hyq.run(adapt, sim)
        hist = adapt.history()
        with adapt.circuit() as built:
            nops_final = built.nops

print(f"QNG E={r_qng.values[0]:.6f} ({len(traj_qng)} pts)")
print(f"VarQITE E={r_vq.values[0]:.6f}")
print(f"ShadowAdapt E={r_ad.values[0]:.6f}, ops={nops_final}, steps={len(hist)}")
```

---

## 4. Hands-On Notebooks & Further Reading

- Tutorial `4.11`: Cloud QPU orchestration, cost quoting, crash-mid-batch `JobManifest` resume, and `WarmStartPipeline` (in [jupyter_tutorials/](jupyter_tutorials/CONTEXT.md)).
- Tutorial `4.12`: [12_excited_states_varqite_shadow_adapt.ipynb](jupyter_tutorials/12_excited_states_varqite_shadow_adapt.ipynb) — interactive benchmarks of `QSE`, `NO-QKD`, `VQD`, `SSVQE`, `QNG`, `VarQITE`, and `ShadowAdapt`.
- Reference cards: [glossary/algorithms.md](../glossary/algorithms.md), [glossary/python-api.md](../glossary/python-api.md), [map/objects/abi/hyq-excited.md](../map/objects/abi/hyq-excited.md), [map/objects/abi/hyq-adaptive.md](../map/objects/abi/hyq-adaptive.md), and [map/objects/device/hyq-cloud-providers.md](../map/objects/device/hyq-cloud-providers.md).
