---
title: "Manual 07: DQE, Circuit Cutting, Shadows & Cloud QPUs"
description: "Explore parameter-free bath cooling, CutPlan/ForgedVQE/MuxBackend, shadow_collect, and JobManifest resume."
type: manual-lesson
level: 3
est_read_minutes: 18
est_run_seconds: 5
status: verified
tags: [level-3, dqe, cutting, forging, shadows, cloud-qpu]
---

[<- Prev: 06 Your First Algorithms](../06_your_first_algorithms/lesson.md) · [Master TOC](../TOC.md) · [Install Guide](../../INSTALL.md) · [Open Notebook](lesson.ipynb) · [Next: 08 Sibling Ising, QUBO & D-Wave ->](../08_sibling_ising_qubo_dwave/lesson.md)

# Manual 07 — DQE, Circuit Cutting, Shadows & Cloud QPUs (`Level 3` · ~18 min read · ~0.3 s CPU run)

> **For LLM Agents Reading This**
> - **Context & Token Budget:** `level: 3` · `est_tokens: ~2400` · `track: hyq (HYQ_ABI=3)`
> - **Verified Entry Symbols:** `hyq.dqe.DQELocal`, `hyq.dqe.DQELindblad`, `hyq.dqe.dqe_local_circuit`, `hyq.dqe.dqe_eval_round`, `hyq.cut.CutPlan`, `hyq.cut.MuxBackend`, `hyq.cut.cut_eval_observable`, `hyq.cut.cut_check_trace_psd`, `hyq.cut.forge_eval_energy`, `hyq.shadows.shadow_collect`, `hyq.shadows.ShadowData`, `hyq.providers.CloudQpuAdapter`, `hyq.providers.MockCloudTransport`, `hyq.providers.JobManifest`
> - **Hard Invariants:** Close all C-backed handles via `with ExitStack()` · print `flag_names`, `qpu_equivalent`, `problem_size` vs `quantum_size`, and `Cost` · assert `"qising" not in sys.modules`.

You made it to the top of the gate-model ladder.
Today's real quantum chips are small, noisy, and billed by the shot.
Think of four everyday kitchen tricks that turn tough limits into clever wins.

1. **Dissipative Cooling (`DQE`):** Drop cold ice cubes beside a warm pan instead of turning knobs.
2. **Circuit Cutting & Forging (`cut` & `forge`):** Slice a large pizza so it bakes inside small toaster ovens.
3. **Classical Shadows (`shadow_collect`):** Snap quick photos from random angles first, then answer questions later.
4. **Cloud Manifests (`JobManifest`):** Keep a stamped receipt book so dropped Wi-Fi never charges you twice.

> **Wait — why are we learning `Level 3` tricks right now?**
> *Every trick in this lesson works on frozen `HYQ_ABI = 3` without changing a single core byte.* If a name sounds fancy on first read, pause and breathe. Physicists give everyday ideas dramatic labels all the time.

---

## 1. Dissipative Cooling (`DQELocal` & `DQELindblad`) — Ice Cubes Instead of Knobs

### Beat A — The Analogy

In `VQE`, you hunt for the lowest energy by twisting circuit angles over and over.
Sometimes that landscape feels flat, leaving optimizers stuck in fog.
Dissipative cooling flips the script completely.

You park your warm system qubits next to fresh `|0>` qubits called a cold bath.
A short gate interaction nudges excess energy out of the system and into those fresh qubits.
Then you ignore the bath qubits at readout time, leaving your system colder than before.

> **Wait — why does the word *Lindbladian* (and *ancilla*) exist?**
> *Ancilla* is just Latin for "helper." Here it names a fresh `|0>` helper qubit that carries away heat. *Lindbladian* honors Göran Lindblad, who wrote down the math rule for a quantum system exchanging energy with a quiet bath.

### Beat B — One Gentle Equation

Each cooling round couples the system density matrix $\rho$ to a fresh helper qubit $|0\rangle_a$, then traces that helper away:

$$\mathcal{E}(\rho) = \mathrm{Tr}_{a}\!\left(U\bigl(\rho \otimes |0\rangle\langle 0|_a\bigr)U^\dagger\right)$$

- $\rho$: your system qubits' quantum state before the round.
- $|0\rangle\langle 0|_a$: one brand-new cold helper qubit sitting in state `0`.
- $U$: the fixed, parameter-free cooling unitary (`nparams == 0`).
- $\mathrm{Tr}_{a}$: ignoring the helper qubit when measuring the system energy.

Because `hyq` never needs mid-circuit resets, it lines up one fresh helper per round.
No post-selection means 100% survival probability on every single round.

### Beat C — Tiny Live Code (`2Q` TFIM, `nparams == 0`)

We start a 2-qubit Transverse-Field Ising system ($H = Z_0 Z_1 + 0.7 X_0 + 0.7 X_1$) in its hot state $|11\rangle$.
Its exact ground energy is $E_0 = -1.720465$, and its hot starting energy is $+1.000000$.
An unfiltered random kick drifts toward the infinite-temperature average $\mathrm{Tr}(H)/4 = 0.000000$.

```python
with ExitStack() as stack:
    sim = stack.enter_context(hyq.NoiselessSim(seed=7))
    init2 = hyq.Circuit(2, 0).x(0).x(1)
    H2 = hyq.Observable([("ZZ", 1.0), ("XI", 0.7), ("IX", 0.7)])

    alg_loc = stack.enter_context(
        DQELocal(2, H2, init_circuit=init2, max_steps=4, strength=0.6, seed=7)
    )
    rep_loc = hyq.run(alg_loc, sim)

    alg_lind = stack.enter_context(
        DQELindblad(2, H2, init_circuit=init2, rounds=2, tau=1.0, seed=7)
    )
    rep_lind = hyq.run(alg_lind, sim)
```

Live results from [lesson.ipynb](lesson.ipynb) (CPU, `HYQ_USE_GPU=0`, `nparams == 0` throughout):

| Method | Fresh Ancillas | Energy `<H>` | `problem_size` | `quantum_size` | Flags | `qpu_equivalent` | Cost |
|---|---:|---:|---:|---:|---|---|---|
| Unfiltered start | `0` | `+1.000000` | `4` | `4` | `['EXACT', 'NOISELESS']` | `False` | `2Q=0` |
| Infinite-T mix control | — | `0.000000` | `4` | — | reference trace | — | — |
| `DQELocal` (`r=1..4`) | `4` | `-1.018284` | `4` | `64` | `['EXACT', 'NOISELESS']` | `False` | `3` circ, `27` 2Q |
| `DQELindblad` (`R=2`) | `2` | `-0.546720` | `4` | `16` | `['EXACT', 'NOISELESS']` | `False` | `3` circ, `2238` 2Q |

Watch the energy drop smoothly every single round (`+1.0000 -> -0.2000 -> -0.4463 -> -0.7040 -> -1.0183` for `DQELocal`).
Notice how honest receipts expose `quantum_size = 64` ($2^{2+4}$) even though `problem_size = 4` ($2^2$).
That width cost is the real price you trade to avoid optimizer knobs.

---

## 2. Circuit Cutting (`4Q -> 2Q+2Q`) & Entanglement Forging (`4Q -> 2Q`)

### Beat A — The Analogy

Imagine baking a 4-slice pizza when you only own two 2-slice toaster ovens.
You slice the pizza cleanly between ovens, bake each smaller recipe separately, and combine the scores on paper.
Quantum circuits work the same way through two complementary tools.

- **Gate Cutting (`CutPlan` + `MuxBackend`):** Slices cross-block two-qubit gates inside *any* existing circuit.
  Each block needs at most one helper qubit (`2Q + 1 = 3Q`) for off-diagonal interference checks.
- **Entanglement Forging (`forge_eval_energy`):** Splits a bipartite ansatz into two `2Q` sectors with **zero helper qubits**.

> **Wait — why does `problem_size` differ from `quantum_size` when we cut?**
> *`problem_size`* is the math size of the full question (`2^4 = 16` for 4 qubits). *`quantum_size`* is the largest register your quantum chip actually ran (`2^3 = 8` for `2Q+2Q` cutting, or `2^2 = 4` for `4Q->2Q` forging). Printing both keeps claims honest.

### Beat B — One Gentle Equation

Look at a single `CZ` gate bridging Oven A and Oven B.
Grade-school algebra splits that entangling gate into four tiny local pieces:

$$\mathrm{CZ} = \frac{1}{2}\bigl(I \otimes I + I \otimes Z + Z \otimes I - Z \otimes Z\bigr)$$

- $I \otimes I$: do nothing on either oven.
- $I \otimes Z$ and $Z \otimes I$: nudge just one oven with a phase flip.
- $Z \otimes Z$: nudge both ovens together, then subtract that term on your laptop.

For cutting inside `hyq`, `CutPlan` uses unitary operator-Schmidt terms (`S`, `SDG`) so every sub-circuit stays valid.
Running the full Circuit Partition Model (`model="cpm"`) reproduces the exact 4-qubit answer to machine precision.

### Beat C — Tiny Live Code (`4Q` Exact vs `CutPlan` vs `Forged`)

We cut one `CZ(1, 2)` bridge across two `2Q` blocks and send the pieces through `MuxBackend`.
We also run `cut_check_trace_psd` to prove the cut model stays positive semidefinite (variational-safe).

```python
with ExitStack() as stack:
    sim_ref = stack.enter_context(hyq.NoiselessSim(seed=10))
    sim_a = stack.enter_context(hyq.NoiselessSim(seed=1))
    sim_b = stack.enter_context(hyq.NoiselessSim(seed=2))
    mux = stack.enter_context(MuxBackend([sim_a, sim_b], max_qubits=[3, 3]))
    plan = stack.enter_context(CutPlan(c4, 2, [0, 0, 1, 1]))

    e4_exact = sim_ref.eval_averages(c4, [H4], theta=[0.4])[0][0]
    res_cut = cut_eval_observable(plan, H4, [0.4], mux, model="cpm")
    psd_rep = cut_check_trace_psd(plan, [0.4], mux, model="cpm")

    c2_forge = hyq.Circuit(2, 1).ry(0, hyq.param(0)).cx(0, 1)
    res_forge = forge_eval_energy(c2_forge, [0.4], [0b01, 0b10], H4, sim_ref, picture="schrodinger")
```

Live results from [lesson.ipynb](lesson.ipynb):

- **4Q Exact:** `E = +0.300000000000` (`problem_size = 16`, `quantum_size = 16`).
- **2Q+2Q `CutPlan` (`cpm`):** `E = +0.300000000000` (`|diff| = 5.55e-17`), `problem_size = 16`, `quantum_size = 8`, `6` deduplicated sub-circuits, `flags = ['EXACT', 'NOISELESS']`, `Cost(circuits=6, shots=0, two_qubit_gates=8)`.
- **`cut_check_trace_psd`:** `is_psd = 1`, `min_eig = 0.000e+00`, `trace_m = 1.000000` (variational-safe!).
- **4Q->2Q `forge_eval_energy`:** runs a separate `2Q` bipartite ansatz with `E = +0.692648825356`, `problem_size = 16`, `quantum_size = 4`, `4` unique sub-circuits, `lambdas = [0.0, 1.0]`, `flags = ['EXACT', 'NOISELESS']`.

Notice that our forging demo uses its own smaller `2Q` ansatz (`c2_forge`), not `c4`.
Always compare apples to apples when judging accuracy versus width savings.

---

## 3. Classical Shadows (`3Q`, `512` Snapshots) — Measure First, Ask Later

### Beat A — The Analogy

Suppose a friend walks into a dark room holding a mystery sculpture.
Instead of sculpting a new copy for every single question, you flash a camera from `512` random angles.
Later, back at your desk, you reuse those same snapshots to answer three completely different questions.

> **Wait — why are they called *classical shadows*?**
> Each random measurement casts a tiny classical bitstring "shadow" of the quantum state. Averaging hundreds of shadows recovers real properties like `<ZZI>` without touching the quantum computer again.

### Beat B — One Gentle Equation

Each snapshot $i$ picks a random Pauli basis $P_i \in \{X, Y, Z\}$ per qubit and records bitstring outcome $b_i$:

$$\hat{\rho}_i = \bigotimes_{q=0}^{n-1} \left(3\,|P_{i,q}, b_{i,q}\rangle\langle P_{i,q}, b_{i,q}| - I\right)$$

- $\hat{\rho}_i$: one lightweight classical snapshot built from a single shot.
- $3\,|P_{i,q}, b_{i,q}\rangle\langle P_{i,q}, b_{i,q}| - I$: an unbiased single-qubit inverse rule.
- $\hat{\rho}$: the average of all `512` snapshots, whose mean equals the true state $\rho$.

### Beat C — Tiny Live Code (`3Q` GHZ State)

Note that `py/hyq/shadows.py` provides `shadow_collect`, `ShadowData`, and `ShadowCollector`.
There is no class named `ClassicalShadows` in this codebase.

```python
with ExitStack() as stack:
    sim_s = stack.enter_context(hyq.NoiselessSim(seed=42))
    sdata = stack.enter_context(shadow_collect(c3_ghz, sim_s, n_snapshots=512, seed=42))
    for label in ("ZZI", "IZZ", "XXX"):
        est = sdata.estimate_observable(hyq.Observable([(label, 1.0)]))
```

From **one** batch of `512` snapshots on a 3-qubit GHZ state (ideal `+1.0` for all three):

| Observable | Shadow Estimate | Std. Error | 95% Confidence Interval | Flags |
|---|---:|---:|---|---|
| `<ZZI>` | `+0.9141` | `+/- 0.1203` | `[+0.678, +1.150]` | `['NOISELESS']` |
| `<IZZ>` | `+1.1074` | `+/- 0.1308` | `[+0.851, +1.364]` | `['NOISELESS']` |
| `<XXX>` | `+0.7383` | `+/- 0.1948` | `[+0.357, +1.120]` | `['NOISELESS']` |

Every ideal `+1.0` sits comfortably inside its 95% interval—and zero extra circuits were needed for questions two and three!

---

## 4. Crash-Safe Cloud QPU Resume (`CloudQpuAdapter` & `JobManifest`)

### Beat A — The Analogy

Mailing jobs to a real cloud quantum processor takes patience and money.
If your laptop loses Wi-Fi on circuit 3 of 4, you never want to re-pay for circuits 1 and 2.
`JobManifest` acts like a stamped postal receipt book stored safely on disk in SQLite.

> **Wait — what is `mitigation_owner` in `CloudQpuAdapter`?**
> Both `hyq` and cloud vendors offer error mitigation (`ZNE`, twirling, readout fixes). Setting `mitigation_owner="hyq"` or `"provider"` prevents both sides from mitigating the same data twice and corrupting the answer.

### Beat B — One Gentle Equation

Before submitting any circuit, `hyq` seals its identity into a unique fingerprint:

$$\text{fp} = \mathrm{SHA256}\bigl(\text{provider} \,\|\, \text{backend} \,\|\, \text{owner} \,\|\, \text{circuit} \,\|\, \theta \,\|\, \text{shots} \,\|\, \text{obs}\bigr)$$

- $\text{fp}$: a deterministic 256-bit hash written to SQLite before polling starts.
- If the process crashes, reopening the manifest skips every fingerprint already marked `"completed"`.

### Beat C — Tiny Live Code (Simulated Mid-Batch Crash & Resume)

In [lesson.ipynb](lesson.ipynb), `MockCloudTransport` crashes intentionally on transport call `#5` (right after two circuits finish).
A fresh `CloudQpuAdapter` reopens `jobs.sqlite` and finishes the remaining two circuits:

- **Run 1 (crash):** `rc = -4`, `error = cloud:mock-qpu: SimulatedCrash: simulated crash at transport call 5`.
- **After crash:** `2` submits, `2` manifest rows (`['completed', 'completed']`).
- **Run 2 (resume):** `rc = 0`, `4` total submits, `4` unique fingerprints, **`0` duplicate submissions**.
- **Receipts:** `flags = ['NOISELESS']`, `reply_cost = Cost(circuits=2, shots=512, two_qubit_gates=2, seconds=0.1024)`, resumed spend `\$0.2512`.

---

## 5. Try Breaking It on Purpose! (Safety Checkpoints)

Newcomers often worry that one wrong flag will break memory or silently return fake physics.
Let's trigger **two** real guardrails cleanly inside `try / except hyq.HyqError`:

1. **Ancilla jump readout vs `ReadoutFix(n_sys=2)`:**
   Turning on `measure_ancilla_jumps=True` asks to measure bath wire `3` (`0x8`), outside `ReadoutFix`'s calibrated 2-wire mask (`0x3`).
   Caught cleanly: `rc = -1` (`HYQ_E_ARG (-1): readout_fix Pauli support 0x8 out of range (mask 0x3) | ok`).
2. **Exact `shots=0` on `CloudQpuAdapter`:**
   Physical cloud quantum chips cannot hand back infinite-shot statevectors.
   Caught cleanly: `rc = -1` (`HYQ_E_ARG (-1): cloud:mock-qpu: item 0: Cloud QPU requires shots > 0 (shots = 0 means exact moments)`).

At the end of [lesson.ipynb](lesson.ipynb), `with ExitStack()` closes **`19/19` handles cleanly** and checks `"qising" not in sys.modules`.
The entire notebook finishes in **`0.31 s` on CPU** with **`0` errors and `0` stderr**.

---

## You Just Leveled Up!
- You cooled a `2Q` quantum system monotonically with **zero optimizer knobs** (`DQELocal` & `DQELindblad`) and read honest `problem_size` vs `quantum_size` receipts.
- You sliced a `4Q` circuit onto `2Q + 2Q` blocks (`CutPlan` + `MuxBackend`, `|diff| = 5.55e-17`) and checked variational safety (`cut_check_trace_psd`), alongside `4Q -> 2Q` forging.
- You reused `512` Pauli shadows (`shadow_collect` + `ShadowData`) and resumed a crashed mock cloud batch with **`0` duplicate submissions** (`JobManifest`).

## Go Deeper — Portal Jump Box
| Where to next? | Exact Verified Path | Why click this? |
|---|---|---|
| **Glossary: DQE** | [dissipative-quantum-eigensolver.md](../../glossary/dissipative-quantum-eigensolver.md) | All 9 C exports, LP64 structs, and `ReadoutFix` safety notes |
| **Glossary: Cutting & Forging** | [circuit-cutting-and-forging.md](../../glossary/circuit-cutting-and-forging.md) | All 22 C exports, operator-Schmidt enums, and `H1`–`H8` contracts |
| **Glossary: Algorithms & Python API** | [algorithms.md](../../glossary/algorithms.md) · [python-api.md](../../glossary/python-api.md) | Full handle table and algorithm interface reference |
| **Wiki Chapters** | [09 Shadows & Ansatz](../../wiki/09-shadows-hadamard-ansatz-library.md) · [10 Cloud QPU Blueprint](../../wiki/10-cloud-qpu-orchestration-blueprint.md) · [14 DQE](../../wiki/14-dissipative-quantum-eigensolver.md) · [15 Cutting & Forging](../../wiki/15-circuit-cutting-and-entanglement-forging.md) | Full math derivations and architecture diagrams |
| **Research Notebooks** | [09 Shadows](../../wiki/jupyter_tutorials/09_shadows_hadamard_ansatz_library.ipynb) · [11 Cloud Resume](../../wiki/jupyter_tutorials/11_cloud_qpu_warmstart_and_resume.ipynb) · [16 DQE](../../wiki/jupyter_tutorials/16_dissipative_quantum_eigensolver_dqe.ipynb) · [17 Cutting](../../wiki/jupyter_tutorials/17_circuit_cutting_and_entanglement_forging.ipynb) | Larger `8Q` research benchmarks on CPU and GPU |
| **Runnable Scripts** | [dqe_cooling_demo.py](../../examples/dqe_cooling_demo.py) · [cut_forge_workflows.py](../../examples/cut_forge_workflows.py) | Standalone terminal workflows ready to copy |

[<- Prev: 06 Your First Algorithms](../06_your_first_algorithms/lesson.md) · [Master TOC](../TOC.md) · [Install Guide](../../INSTALL.md) · [Open Notebook](lesson.ipynb) · [Next: 08 Sibling Ising, QUBO & D-Wave ->](../08_sibling_ising_qubo_dwave/lesson.md)
