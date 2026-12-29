---
title: "Manual 06: Your First Hybrid Quantum Algorithms"
description: "Tour VQE, VQD, QSE, QAOA, VQLS, HHL, RTQKLS, SKQD, ShadowAdapt, VarQITE, and QKernel on 2Q-4Q systems."
type: manual-lesson
level: 2
est_time: "20 min read, 2 s run"
est_read_minutes: 20
est_run_seconds: 2
status: verified
tags: [level-2, algorithms, vqe, vqd, qse, skqd, shadow-adapt, varqite, qaoa, vqls, hhl, rtqkls, qkernel]
---

[<- Prev: 05 Optimizers & Config Files](../05_optimizers_and_config_files/lesson.md) · [Master TOC](../TOC.md) · [Install Guide](../../INSTALL.md) · [Open Notebook](lesson.ipynb) · [Next: 07 DQE, Cutting & Cloud ->](../07_advanced_dqe_cutting_and_cloud/lesson.md)

# Manual 06 — Your First Hybrid Quantum Algorithms (`Level 2` · ~20 min read · ~2 s CPU run)

> **For LLM Agents Reading This**
> - **Context & Token Budget:** `level: 2` · `est_tokens: ~2400` · `track: hyq (HYQ_ABI=3)`
> - **Verified Entry Symbols:** `hyq.VQE`, `hyq.VQD`, `hyq.QSE`, `hyq.SKQD`, `hyq.ShadowAdapt`, `hyq.VarQITE`, `hyq.QAOA`, `hyq.VQLS`, `hyq.HHL`, `hyq.RTQKLS`, `hyq.QKernel`, `hyq.run`, `hyq._abi.HyqBudget`
> - **Hard Invariants:** Close every C-backed handle via `with ExitStack()` · pair every run with an equal-budget control (`_shared/honesty-rules.md` Rule 2) · print `flag_names`, `qpu_equivalent`, and `cost` · assert `"qising" not in sys.modules`.

Open almost any quantum computing paper and you will meet a wall of acronyms: `VQE`, `QAOA`, `HHL`, `VQLS`, `SKQD`, `QSE`, `VQD`, `QKernel`. It can feel like trying to read a recipe book written in license plates.

Take a deep breath — you already know every building block they share. In `hyq`, we sort all eleven algorithms into **four cozy problem families**:

| Family | Everyday Question | `hyq` Algorithms in This Lesson |
|---|---|---|
| **1. Calmest state & harmonics** | What is the lowest energy floor, and what sit right above it? | `VQE`, `VQD`, `QSE`, `SKQD`, `ShadowAdapt`, `VarQITE` |
| **2. Fair graph cuts** | How do we split a network so rivals land on opposite teams? | `QAOA` (`p=2`, `4Q` Max-Cut) |
| **3. Linear systems $Ax=b$** | How do we solve simultaneous equations without inverting huge tables by hand? | `VQLS`, `HHL`, `RTQKLS` |
| **4. Pattern recognition** | How do we bend tricky data so a straight cut separates two rings? | `QKernel` (`SVM` & Gram matrix) |

> **Wait — why does `hyq.run(alg, backend, budget=...)` work identically for EVERY algorithm?**
> Think of a chef handing printed ingredient slips to a delivery runner. Each algorithm builds a `hyq_request` batch and hands it to `hyq.run` through a frozen **ask/tell** plug (`HYQ_ABI = 3`). Because algorithms never peek inside the simulator, you can swap a noiseless CPU engine for a noisy chip without rewriting your algorithm.

> **Wait — why must every run include a fair baseline?**
> Suppose someone claims their lucky coin predicts weather better than radar. You would demand a side-by-side test using the same budget. Rule 2 in [_shared/honesty-rules.md](../../_shared/honesty-rules.md) requires matching classical controls (`random parameters`, `untrained vectors`, `no-inversion |b>`, `RBF`, or `linear KRR`) so we never fool ourselves.

---

## Family 1 — Find the Calmest State (and Higher Musical Harmonics)

### Beat A: Analogy
Pluck a guitar string gently and you hear its lowest, calmest note: the **ground state** ($E_0$). Pluck it differently and crisp higher pitches ring out: **excited states** ($E_1, E_2$).

Nature obeys a reassuring rule. No matter what shape a trial quantum state takes, its average energy can never cheat below the true floor $E_0$.

### Beat B: One Gentle Equation (Rayleigh-Ritz Principle)
$$E(\theta) = \langle \psi(\theta) | H | \psi(\theta) \rangle \ge E_0$$

- $E(\theta)$ is the average energy measured when our circuit knobs sit at angles $\theta$.
- $|\psi(\theta)\rangle$ is the trial quantum state built by our circuit (`ansatz`).
- $H$ is the energy operator (`hyq.Observable`), and $E_0$ is the lowest true eigenvalue.

> **Wait — why does this word exist?**
> A **Krylov subspace** is a compact photo album of snapshots taken as a quantum state ripples forward in time. `SKQD` samples real bitstrings from those snapshots, filters them by symmetry, and solves a tiny matrix in C.

### Beat C: Tiny Live Code (`2Q` Heisenberg Dimer & `2Q` TFIM)
On a 2-qubit Heisenberg dimer ($H = XX + YY + ZZ$), the exact levels are `[-3.0, +1.0, +1.0, +1.0]`. Watch `VQE`, `VQD`, `QSE`, and shot-sampled `SKQD` recover them:

*Excerpt from [lesson.ipynb](lesson.ipynb) (relies on `H_heis` and imports from earlier cells).*

```python
with ExitStack() as stack:
    sim = stack.enter_context(hyq.NoiselessSim(seed=7))
    ans = stack.enter_context(hyq.hea(2, layers=1, rot="ry", entangler="cx", topology="linear"))
    opt = stack.enter_context(hyq.COBYLA([0.3] * ans.nparams, max_evals=160, rhobeg=0.8, rhoend=1e-4))
    vqe = stack.enter_context(hyq.VQE(ans, H_heis, opt, shots_per_group=0, group_commuting=1, seed=7))
    r_vqe = hyq.run(vqe, sim)
    vqd = stack.enter_context(hyq.VQD(ans, H_heis, n_states=2, overlap="adjoint",
                                      max_evals_per_state=160, default_opt_kind="cobyla", betas=[6.0], seed=11))
    r_vqd = hyq.run(vqd, sim)
```

In [lesson.ipynb](lesson.ipynb), `VQE` reached **`-3.0000`** (`128` circuits) while `128` random guesses averaged **`-0.053`**. `VQD` recovered **`[-3.000, 1.000]`** (diagnostic `max_ov = 6.8e-11`). `QSE` recovered both levels in **`1` circuit** (diagnostic `rank=4, cond=1.00`).

`SKQD` used real bitstring shots (`shots_per_step=512`, `flags=['NOISELESS']`), so it is the only run here with **`qpu_equivalent = True`**. It reached **`-3.0000`** (`dim=2`) vs reference `|01>` **`-1.000`**. Its equal-count random symmetry-preserving control also hit **`-3.000`**. On `2Q`, only two bitstrings (`|01>`, `|10>`) have Hamming weight `1`, so `dim=2` spans the full sector. Tutorial 4.6 tests `SKQD` on `8Q`, where sampling filters a much larger space.

On the 2-qubit transverse-field Ising model (`E0 = -1.4422`), we also ran two cousins:

- **`ShadowAdapt`** grew the circuit one smart gate at a time (`3` ops), dropping from **`-0.800`** straight to **`-1.4422`**.
- **`VarQITE`** cooled smoothly along imaginary time in `6` steps: `[-1.1, -1.19, -1.242, -1.277, -1.303, -1.325, -1.343]`.

If keeping track of six ground-and-excited-state names felt dense on first read, good — physicists spent a decade inventing them for different hardware tradeoffs!

---

## Family 2 — Cut a Network Fairly (`4Q` `QAOA`)

### Beat A: Analogy
Imagine four friends standing around a park table: three form a tight triangle `(0,1), (1,2), (0,2)`, and one friend hangs off a tail `(2,3)`. You want to split them into two teams so as many rivalries as possible cross the team boundary.

A triangle can never place all three pairs on opposite sides, so the best possible score is **`3` out of `4` edges**.

### Beat B: One Gentle Equation (Classical Cost Score)
$$C(z) = \sum_{t} c_t (-1)^{\mathrm{popcount}(z \mathbin{\&} z_t)}$$

- $z$ is a bitstring choosing Team `0` or Team `1` for every friend.
- $c_t$ is the weight of each graph edge term (`hyq.Observable`, diagonal `Z`/`ZZ` only).
- `hyq.qaoa_eval_cost(nqubits, cost_H, z)` computes the exact classical score for checking quantum answers.

> **Wait — why does this word exist?**
> **QAOA** stands for *Quantum Approximate Optimization Algorithm*. Think of gently shaking a bowl of marbles: a cost layer ($\gamma$) rewards good cuts, and a mixer layer ($\beta$) lets qubits swap between team choices.

### Beat C: Tiny Live Code (`4Q` `QAOA(p=2)`)
*Excerpt from [lesson.ipynb](lesson.ipynb) (relies on `H_mc` and imports from earlier cells).*

```python
with ExitStack() as stack:
    sim = stack.enter_context(hyq.NoiselessSim(seed=5))
    opt_q = stack.enter_context(hyq.COBYLA([0.5, 0.8, 0.4, 0.25], max_evals=140, rhobeg=0.5, rhoend=1e-3))
    qaoa = stack.enter_context(hyq.QAOA(4, H_mc, opt_q, depth_p=2, shots_per_eval=0, final_sample_shots=1024, seed=5))
    r_qaoa = hyq.run(qaoa, sim)
    q_info = qaoa.unpack(r_qaoa)
```

Live result: `QAOA(p=2)` achieved an expected cut of **`2.904 / 3`** (`96.8%` ratio) and sampled optimal bitstring **`0101`** (`cut = 3`) in **`93%`** of shots! Uniform random guessing over all `16` bitstrings averaged only **`2.000`**.

---

## Family 3 — Solve $A x = b$ Without Inverting Huge Tables (`VQLS`, `HHL`, `RTQKLS`)

### Beat A: Analogy
Suppose three friends split a restaurant bill with shared dishes, giving you a grid of linear clues $A x = b$. For tiny tables you invert $A$ on paper; for huge sparse grids, quantum solvers look for the answer direction $|x\rangle$ directly.

`hyq` ships three different styles for three different situations:

- **`VQLS` (`2Q` → `4×4`):** Turns knobs on a short circuit until $A x$ points right at $b$.
- **`HHL` (`4Q` total: `1` system + `2` clock + `1` ancilla):** Uses quantum phase estimation plus a tilted flag qubit to flip eigenvalues $\lambda \mapsto 1/\lambda$.
- **`RTQKLS` (`2Q`, `K=3`):** Uses real-time wave ripples $e^{-i A k \Delta t}|b\rangle$ to build a compact Krylov basis with zero optimizer loop.

### Beat B: One Gentle Equation (Normalized Residual)
$$\text{err}(x) = \frac{\|A x - b\|_2}{\|b\|_2}$$

- $A$ is the known clue matrix (`hyq.Csr` for `VQLS`, Pauli `hyq.Observable` for `HHL` and `RTQKLS`).
- $b$ is the target right-hand-side vector, and $x$ is the candidate solution.
- For `HHL`, always keep the phase-estimation clock time inside the Nyquist safe zone: $t_0 \le \pi / \|A\|_1$. Otherwise large eigenvalues wrap around the clock face and pick up the wrong sign!

### Beat C: Tiny Live Code & Verified Numbers
*Excerpt from [lesson.ipynb](lesson.ipynb) (relies on `A_hhl`, `np`, and imports from earlier cells).*

```python
with ExitStack() as stack:
    sim = stack.enter_context(hyq.NoiselessSim(seed=17))
    hhl = stack.enter_context(hyq.HHL(A_hhl, hyq.Circuit(1, 0), clock_qubits=2,
                                      trotter_steps=4, evolution_time=np.pi / 2.0, inv_scale_c=0.8, shots=0, seed=17))
    r_hhl = hyq.run(hhl, sim)
```

- **`VQLS` (`4×4`):** relative error **`2.14e-07`**, fidelity **`1.00000`** vs untrained **`0.528`** (random mean fidelity **`0.242`**).
- **`HHL` (`4Q` total):** fidelity **`1.00000`**, ancilla survival **`0.400`** vs no-inversion `|b>` control **`0.900`**.
- **`RTQKLS` (`2Q`, `K=3`):** residual **`1.97e-14`** vs random complex 3D subspace **`0.390`**.

---

## Family 4 — Recognize Patterns in Data (`2Q` `QKernel` SVM)

### Beat A: Analogy
Draw a dartboard bullseye on paper: red dots on the inner ring (`-1`), blue dots on the outer ring (`+1`). Try laying a ruler down to split red from blue in one straight line — it cannot be done!

Quantum kernels lift each 2D dot onto the curved surface of a quantum state space. Once lifted, a gentle flat slice separates the inner ring from the outer ring cleanly.

### Beat B: One Gentle Equation (Fidelity Kernel)
$$K_{ij} = |\langle \psi(x_i) | \psi(x_j) \rangle|^2$$

- $x_i$ and $x_j$ are two data points from our `24`-point concentric-ring dataset.
- $|\psi(x_i)\rangle$ is the 2-qubit quantum state prepared by our feature map `fmap`.
- $K_{ij} \in [0, 1]$ measures similarity; every point matches itself perfectly, so $K_{ii} = 1$.

> **Wait — why does this word exist?**
> A **Gram matrix** is a friendship scoreboard comparing every pair of points $(i, j)$ in one square grid. Darker squares near the diagonal mean points in the same class look alike to the quantum circuit.

### Beat C: Tiny Live Code (`2Q` `QKernel`)
*Excerpt from [lesson.ipynb](lesson.ipynb) (relies on `fmap`, `X_all`, `y_all`, and imports from earlier cells).*

```python
with ExitStack() as stack:
    sim = stack.enter_context(hyq.NoiselessSim(seed=23))
    qk_svm = stack.enter_context(hyq.QKernel(fmap, X_all.tolist(), y_all.tolist(),
                                             kernel_kind=1, task_kind=2, n_train=16, reg_lambda=0.05,
                                             shots_per_entry=0, seed=23))
    r_svm = hyq.run(qk_svm, sim)
```

Live result on the `16 / 8` train-test split (`lam = 0.05`):

- **`QKernel SVM`:** **`100.0%`** (`8/8`), with `Gram` diagonal pinned at **`1.0000`**.
- **Classical `RBF` KRR (`γ = 0.1`):** **`100.0%`** (`8/8`).
- **Classical `RBF` KRR (`γ = 0.5`):** **`100.0%`** (`8/8`).
- **Classical `Linear` KRR:** **`37.5%`** (`3/8`) — a straight line cannot draw a circle.

Classical **RBF also separates the concentric rings at `100.0%`**. This demo shows our quantum feature map *works* on nonlinear data, not that it outperforms RBF!

---

## Try Breaking It on Purpose! (`HyqBudget` Guardrail)

Nobody likes an accidental runaway cloud bill. Pass `hyq._abi.HyqBudget(max_circuits=2)` to `hyq.run` and watch the C99 runtime stop politely before circuit #3:

*Excerpt from [lesson.ipynb](lesson.ipynb) (relies on `H_heis`, `_abi`, and imports from earlier cells).*

```python
with ExitStack() as stack:
    sim = stack.enter_context(hyq.NoiselessSim(seed=7))
    ans = stack.enter_context(hyq.hea(2, layers=1, rot="ry", entangler="cx", topology="linear"))
    opt = stack.enter_context(hyq.COBYLA([0.2] * ans.nparams, max_evals=50))
    vqe = stack.enter_context(hyq.VQE(ans, H_heis, opt, shots_per_group=0, seed=7))
    tiny_budget = _abi.HyqBudget(max_circuits=2, max_shots=0, max_seconds=0.0)
    try:
        hyq.run(vqe, sim, budget=tiny_budget)
    except hyq.HyqError as err:
        print(f"Safely stopped! rc={err.rc} | cost={err.cost}")
```

Live output: `Safely stopped! rc=-5 | error=HYQ_E_BUDGET (-5): no error text` with `Cost(circuits=2, shots=0, two_qubit_gates=2, seconds=7.75e-06)`. Frozen C99 validation protects your budget — you can also pass `budget={"max_circuits": 2}`!

---

## Unified Live Honesty Receipt Table

Every row below came directly from [lesson.ipynb](lesson.ipynb) on CPU (`HYQ_USE_GPU=0`, **`0.473 s`**, **`29/29`** handles closed, `"qising" not in sys.modules`). Entries marked `diag:` are sanity diagnostics, not classical controls.

| Algorithm | Metric | Control / Diagnostic | Flags | `qpu_equivalent` | Circuits |
|---|---|---|---|---|---:|
| `VQE (2Q)` | `E0=-3.0000` | `rand_mean=-0.053 (best -2.312)` | `EXACT, NOISELESS` | `False` | `128` |
| `VQD (2Q)` | `E0,E1=(-3.000, 1.000)` | `diag: max_ov=6.8e-11` | `EXACT, NOISELESS` | `False` | `401` |
| `QSE (2Q)` | `E0,E1=(-3.000, 1.000)` | `diag: rank=4, cond=1.00` | `EXACT, NOISELESS` | `False` | `1` |
| `SKQD (2Q)` | `E0=-3.0000 (dim=2)` | `rand_sym=-3.000 (ref=-1.0)` | `NOISELESS` | **`True`** | `4` |
| `ShadowAdapt (2Q)` | `E=-1.4422 (3 ops)` | `untrained=-0.800` | `EXACT, NOISELESS` | `False` | `190` |
| `VarQITE (2Q)` | `E=-1.3432` | `start=-1.100` | `EXACT, NOISELESS` | `False` | `259` |
| `QAOA p=2 (4Q)` | `E[cut]=2.904/3` | `uniform_rand=2.000` | `EXACT, NOISELESS` | `False` | `92` |
| `VQLS (2Q, 4×4)` | `err=2.14e-07, fid=1.00000` | `untrained=0.528` | `EXACT, NOISELESS` | `False` | `84` |
| `HHL (4Q total)` | `fid=1.00000, p_surv=0.400` | `no_inv_fid=0.900` | `EXACT, NOISELESS` | `False` | `1` |
| `RTQKLS (2Q, K=3)` | `res=1.97e-14` | `rand_sub=0.390` | `EXACT, NOISELESS` | `False` | `3` |
| `QKernel SVM (2Q)` | `test_acc=100.0%` | `RBF=100%/100%, lin=37.5%` | `EXACT, NOISELESS` | `False` | `248` |

Notice the honesty signal: `shots=0` shortcuts set `EXACT` and flip `qpu_equivalent` to `False`, while shot-sampled `SKQD` prints `True`. Open [lesson.ipynb](lesson.ipynb) to inspect the `2×2` **Algorithm Postcard**, including `QKernel`, `RBF (γ=0.1)`, `RBF (γ=0.5)`, and `Linear` side by side!

---

## You Just Leveled Up!

- You can now sort eleven `hyq` algorithms into four clear problem families without drowning in acronyms.
- You know how to pair every experiment with an equal-budget control, read `flag_names` and `qpu_equivalent`, and inspect exact `Cost` receipts.
- You caught `HYQ_E_BUDGET (-5)` cleanly with `hyq._abi.HyqBudget(max_circuits=2)` and closed every C handle safely via `ExitStack`.

Next doors open: continue straight to [Manual 07 — DQE, Circuit Cutting, Shadows & Cloud](../07_advanced_dqe_cutting_and_cloud/lesson.md), or dive into the `8Q` research tutorials below!

## Go Deeper — Portal Jump Box

| Where to next? | Exact Verified Path | Why click this? |
|---|---|---|
| **Symbol Reference (Glossary)** | [Algorithms](../../glossary/algorithms.md) · [Python API](../../glossary/python-api.md) · [Examples & Acceptance](../../glossary/examples-acceptance.md) | Complete C struct fields, defaults, and report layouts |
| **Concept Chapters (Wiki)** | [Ch. 06 — Optimizers & Algorithms](../../wiki/06-optimizers-and-algorithms.md) · [Ch. 09 — Shadows & Ansatz Library](../../wiki/09-shadows-hadamard-ansatz-library.md) · [Ch. 11 — Excited States, VarQITE & ShadowAdapt](../../wiki/11-excited-states-varqite-and-shadow-adapt.md) | Deeper math, Trap `#1`/`#2`/`#40`, and ansatz selection |
| **Research Notebooks (Tutorials)** | [4.1 VQE](../../wiki/jupyter_tutorials/01_vqe_h2o_8q_np_fabric.ipynb) · [4.2 QAOA](../../wiki/jupyter_tutorials/02_qaoa_8q_maxcut_sat.ipynb) · [4.3 HHL](../../wiki/jupyter_tutorials/03_hhl_8q_linear_system.ipynb) · [4.4 VQLS](../../wiki/jupyter_tutorials/04_vqls_8q_linear_system.ipynb) · [4.5 RT-QKLS](../../wiki/jupyter_tutorials/05_rtqkls_8q_linear_system.ipynb) · [4.6 SKQD](../../wiki/jupyter_tutorials/06_qkd_skqd_vqe_h2o_8q.ipynb) · [4.7 PQK Kriging](../../wiki/jupyter_tutorials/07_qml_pqk_kriging_voronoi_bo.ipynb) · [4.8 PQK SVM](../../wiki/jupyter_tutorials/08_qml_pqk_mnist_pca_svm.ipynb) · [4.12 Excited/Adapt](../../wiki/jupyter_tutorials/12_excited_states_varqite_shadow_adapt.ipynb) | Full `8Q` research-grade benchmarks with shot noise |
| **Runnable Scripts (Examples)** | [py_fault_tolerant_vqe.py](../../examples/py_fault_tolerant_vqe.py) · [py_gpu_all_algorithms.py](../../examples/py_gpu_all_algorithms.py) | Standalone terminal scripts for CPU and CUDA hosts |

[<- Prev: 05 Optimizers & Config Files](../05_optimizers_and_config_files/lesson.md) · [Master TOC](../TOC.md) · [Install Guide](../../INSTALL.md) · [Open Notebook](lesson.ipynb) · [Next: 07 DQE, Cutting & Cloud ->](../07_advanced_dqe_cutting_and_cloud/lesson.md)
