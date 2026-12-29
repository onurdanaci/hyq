---
title: "Manual 04: Error Mitigation, Circuit Inspection & Replay"
description: "Compose ReadoutFix, DD, Pauli twirling, ZNE, CircuitTap, and Record/Replay deterministically."
type: manual-lesson
level: 2
est_read_minutes: 16
est_run_seconds: 1
status: verified
tags: [level-2, mitigation, zne, readout-fix, dd, twirl, circuit-tap, replay]
---

[<- Prev: 03 Noiseless vs Noisy Simulators](../03_noiseless_vs_noisy_simulators/lesson.md) · [Master TOC](../TOC.md) · [Install Guide](../../INSTALL.md) · [Open Notebook](lesson.ipynb) · [Next: 05 Optimizers & Config Files ->](../05_optimizers_and_config_files/lesson.md)

# Manual 04 — Error Mitigation, Circuit Inspection & Replay (`Level 2` · ~16 min read · ~1 s CPU run)

> **For LLM Agents Reading This**
> - **Context & Token Budget:** `level: 2` · `est_tokens: ~2400` · `track: hyq (HYQ_ABI=3)`
> - **Verified Entry Symbols:** `hyq.ReadoutFix`, `hyq.ZNE`, `hyq.CircuitTap`, `hyq.Record`, `hyq.Replay`, `hyq.promote_log`, `hyq.Compiler`, `hyq.NoisySim`
> - **Hard Invariants:** Close all C-backed handles via `with ExitStack()` · slice `ro_u`/`ro_d` by `comp.layout(c)` · check `flag_names`, `qpu_equivalent`, and `cost` · assert `"qising" not in sys.modules`.

Suppose you take a photo through a foggy, slightly crooked camera lens.
You cannot swap the lens today, so you clean the image smartly afterward.
Real quantum chips work the exact same way right now.

In this lesson, we stack four gentle noise-fighting wrappers on `ibmq-ourense-2019-09-29`.
Then we clip on a harmless stethoscope (`CircuitTap`) and save a crash-safe log (`Record`/`Replay`).
Every number below comes verbatim from our live CPU run of [lesson.ipynb](lesson.ipynb) (`0.85 s`).

---

## 1. The Big Picture: Six Ordered Compiler Passes

Before wrapping anything, remember one golden safety rule.
A smart optimizer loves to cancel opposite gates like $G G^\dagger = I$.
If you stretch noise before optimization, the compiler erases your work (`Trap #12`).

So `hyq` locks compilation into a strict six-step order:

```mermaid
flowchart LR
    P1["1. Optimize & Route"] --> P2["2. Fold (1, 3, ...)"]
    P2 --> P3["3. Twirl (2Q Clifford)"]
    P3 --> P4["4. Merge 1Q Only"]
    P4 --> P5["5. Schedule Idles"]
    P5 --> P6["6. Insert DD"]
```

You control Steps 2–6 directly from `hyq.Compiler` and `hyq.ZNE`.
That keeps every folded gate alive and every cost receipt honest.

---

## 2. Readout Mitigation (`ReadoutFix`) & Layout Slicing

**Beat A — Analogy.** Imagine a bathroom scale that always reads slightly heavy.
If you weigh a known `0` brick and a known `1` brick first, you measure its bias.
Then you subtract that bias mathematically from future averages.

> **Wait — why can't we just use `ReadoutFix` on raw bitstring `COUNTS`?**
> Inverting a noisy confusion matrix creates small **negative** quasi-probabilities (`Trap #42`).
> Real integer histograms cannot hold `-2` counts of `|0>`!
> So `hyq.ReadoutFix` corrects `HYQ_AVERAGES` accurately, and leaves `HYQ_COUNTS` unmitigated.

**Beat B — One Gentle Equation.** Suppose a qubit flips `0 -> 1` with chance `ro_u = 0.05` and `1 -> 0` with `ro_d = 0.02`.
Observing `100%` of shots in $|1\rangle$ gives inverted weights:

$$\begin{pmatrix} q_0 \\ q_1 \end{pmatrix} = \frac{1}{1 - 0.05 - 0.02} \begin{pmatrix} 0.98 & -0.02 \\ -0.05 & 0.95 \end{pmatrix} \begin{pmatrix} 0 \\ 1 \end{pmatrix} = \begin{pmatrix} -0.0215 \\ +1.0215 \end{pmatrix}$$

Here $q_0$ and $q_1$ are the un-biased weights for states $|0\rangle$ and $|1\rangle$.
They still sum to `1.00`, yet $q_0 = -0.0215$ is negative!
That explains why `COUNTS` passes through untouched with no `MITIGATED` flag.

**Beat C — Tiny Live Code.** Always match `ro_u` and `ro_d` to your compiled **layout**.
On `ibmq_ourense`, our 3-qubit circuit maps logical wires `[0, 1, 2]` to physical `[1, 0, 2]`:

```python
layout = comp.layout(circ)                       # [1, 0, 2]
ro_u_logical = [raw_hw["ro_u"][p] for p in layout]  # [0.018, 0.018, 0.011]
ro_d_logical = [raw_hw["ro_d"][p] for p in layout]
ro = stack.enter_context(hyq.ReadoutFix(ns, ro_u_logical, ro_d_logical, 3))
```

Skip that slice, and logical wire `0` borrows the wrong physical wire's error rate.
With `ReadoutFix`, GHZ coherence `<X0 X1 X2>` jumped from `+0.8613` to `+0.9476`!

---

## 3. Echo Pulses (`DD`) and Pauli Twirling

**Beat A — Analogy.** While two qubits run a slow `CX` gate, a third neighbor sits idle.
That waiting qubit drifts slowly out of rhythm, like a wobbling spinning top.
**Dynamical decoupling (`HYQ_DD_XY4`)** sends rapid `X-Y-X-Y` taps during waits to cancel slow drift.

> **Wait — why does "Pauli Twirling" exist?**
> Tiny gate errors often steer qubits off-course in one lopsided direction.
> **Pauli twirling** sandwiches each Clifford 2Q gate between random Pauli flips that cancel logically.
> That turns lopsided drift into flat, symmetric random static (`Trap #14`).

Important honesty note from [wiki/05](../../wiki/05-error-mitigation-zne-dd-twirl-ro.md): twirling leaves **15 distinct Pauli error rates**, not uniform depolarizing noise.
Also watch `Trap #15`: in a Markovian simulator with no slow drift, extra noisy pulses would hurt.
So `hyq` exports physical DD pulses to QASM3 for real hardware, while `sim` uses `T2` instead of `T2star`.

On [ibmq-ourense-2019-09-29/hardware.json](../../hardware_configs/ibmq-ourense-2019-09-29/hardware.json), `T2` equals `T2star`.
That is why adding `DD(XY4)+Twirl` kept `<X0 X1 X2>` at `+0.9476` and shifted `<Z0 Z2>` from `+0.9710` to `+0.9686`.
Crucially, Pass 3 still twirled all five `CX` gates so `ZNE` stays well-behaved next!

---

## 4. Zero-Noise Extrapolation (`ZNE`) & the Variance Tax

**Beat A — Analogy.** Imagine guessing a speaker's true voice from two muffled recordings.
One sits behind a single pillow (`fold = 1`), and another sits behind three pillows (`fold = 3`).
Draw a straight line backward to **zero pillows** (`fold = 0`)!

> **Wait — why does this word exist?**
> **Zero-Noise Extrapolation (`ZNE`)** replaces every gate $G$ with an odd chain like $G G^\dagger G$ (`fold = 3`).
> Ideally it computes the exact same gate, yet feels three times more chip noise.
> Extrapolating back to `fold = 0` strips out much of the remaining gate bias.

**Beat B — One Gentle Equation.** For two-fold linear ZNE (`folds = (1, 3)`):

$$\hat{E}_{\text{ZNE}} = \frac{3}{2}\hat{E}(1) - \frac{1}{2}\hat{E}(3)$$

Here $\hat{E}(1)$ is the normal noisy estimate, and $\hat{E}(3)$ is the triple-noise estimate.
Notice the catch hidden in those coefficients `3/2` and `-1/2`!
When you split one fixed shot budget equally across both folds, variance multiplies by:

$$2 \times \left[\left(\frac{3}{2}\right)^2 + \left(-\frac{1}{2}\right)^2\right] = 5.0\times \quad (\sqrt{5} \approx 2.236\times \text{ wider error bar!})$$

That is the bias-vs-variance tradeoff (`Trap #41`, plus `15.66×` for 3-fold Richardson in `Trap #39`).
Exponential ZNE can inflate variance even further (`14.73×` on the decayed 5Q benchmark in [wiki/05](../../wiki/05-error-mitigation-zne-dd-twirl-ro.md)).

**Beat C — Real 5-Arm Results on `ibmq-ourense-2019-09-29`.**
Our notebook tests a 3Q GHZ circuit plus a routed `CX(0, 2)` pair (ideal `<Z0 Z2> = +1.0000`, `<X0 X1 X2> = +1.0000`).

| Arm | `<Z0 Z2>` | `<X0 X1 X2>` | `shots` | `2q` | `qpu_equiv` | `flags` |
|---|---|---|---:|---:|---|---|
| `1. Raw (exact)` | `+0.9155` | `+0.8613` | `0` | `5` | `False` | `EXACT` |
| `2. +ReadoutFix (exact)` | `+0.9710` | `+0.9476` | `0` | `5` | `False` | `EXACT\|MITIGATED` |
| `3. +DD(XY4)+Twirl (exact)` | `+0.9686` | `+0.9476` | `0` | `5` | `False` | `EXACT\|MITIGATED` |
| `4. +ZNE(1,3) Lin (exact)` | `+0.9992` | `+0.9918` | `0` | `20` | `False` | `EXACT\|MITIGATED` |
| `5. +ZNE(1,3) Exp (exact)` | `+1.0007` | `+0.9952` | `0` | `20` | `False` | `EXACT\|MITIGATED` |
| `RO+DD+Twirl (2048 sh)` | `+0.9830±0.0088` | `+0.9337±0.0129` | `2048` | `5` | `False` | `MITIGATED\|SYNTHETIC_SHOTS` |
| `ZNE(1,3) Lin (2×1024 sh)` | `+0.9498±0.0239` | `+0.9628±0.0291` | `2048` | `20` | `False` | `MITIGATED\|SYNTHETIC_SHOTS` |
| `ZNE(1,3) Exp (2×1024 sh)` | `+0.9763±0.0236` | `+1.0079±0.0290` | `2048` | `20` | `False` | `MITIGATED\|SYNTHETIC_SHOTS` |

Look closely at three honest facts in that table:
1. `ZNE` bills `5 + 15 = 20` (`4×`) two-qubit gates honestly in `cost.two_qubit_gates`.
2. At `2048` total shots, `<X0 X1 X2>` error bars jumped `2.263×` (matching theory `2.236×`!).
3. Because `PTM_PAULI` draws analytic-moment shots, `hyq` sets `SYNTHETIC_SHOTS`, keeping `qpu_equiv=False`!

If that felt surprising on first read, good — real honesty receipts are meant to keep us grounded.

---

## 5. Inspecting Circuits with `CircuitTap`

> **Wait — why does `CircuitTap` exist?**
> `CircuitTap` acts like a harmless stethoscope clipped onto a backend wire.
> It deep-copies circuits flowing past it without changing a single result bit.

Place `CircuitTap` **below** `ReadoutFix` and `ZNE` to watch both `fold = 1` and `fold = 3`:

```python
with ExitStack() as stack:
    tap = stack.enter_context(hyq.CircuitTap(ns, compiler=comp, sample="unique", max_circuits=4))
    ro  = stack.enter_context(hyq.ReadoutFix(tap, ro_u_l, ro_d_l, 3))
    zne = stack.enter_context(hyq.ZNE(ro, folds=(1, 3), kind=_abi.HYQ_ZNE_LINEAR))
    zne.eval_averages(circ, [obs_x], shots=0, req_id=5)
```

In our live notebook run, `tap.native` captured exactly two compiled snapshots:
- **Slot 0 (`fold=1`):** `layout=(1, 0, 2)`, `8` ops, `5` two-qubit gates, `0` folded, `5` twirled, `2` DD idle carriers.
- **Slot 1 (`fold=3`):** `layout=(1, 0, 2)`, `20` ops, `15` two-qubit gates, `12` folded, `15` twirled, `2` DD idle carriers.

Because `CircuitTap` deep-copies each snapshot, `tap.native[0].draw("text")` stays readable after closing every handle.
Running `ro.eval_counts(circ, shots=1024)` right after also proved `Trap #42`: `COUNTS flags=[]` (`MITIGATED` absent!).

---

## 6. Crash-Safe Logs with `Record`, `Replay` & `promote_log`

Think of `Record` and `Replay` as a time-stamped lab notebook.
Save a run to disk once, then replay it later with `0.0` drift and `0` new simulator shots!

Remember one vital detail from [compiler-wrappers.md](../../glossary/compiler-wrappers.md): `Record` opens its file with `"w"` and truncates old contents.
To resume safely after a timeout, write into a `.part` file and promote atomically:

```python
with hyq.Replay(log_path, fallback=zne) as rep, hyq.Record(rep, log_path + ".part") as rec:
    rec.eval_averages(circ, [obs_z, obs_x], shots=0, req_id=99)   # served from disk
    rec.eval_averages(circ, [obs_z, obs_x], shots=0, req_id=100)  # runs live & appends
hyq.promote_log(log_path + ".part", log_path)
```

In our live `TemporaryDirectory()` test, `Replay` matched live values to `0.0` with `cost.shots = 0`.
`promote_log` returned `True` (`251` bytes), only replacing `log_path` because `.part` grew strictly larger.

---

## 7. Try Breaking It on Purpose!

Good tooling protects you when you make a mistake instead of crashing C.
In [lesson.ipynb](lesson.ipynb), we deliberately trigger four errors inside `try / except hyq.HyqError`:

| Intentional Mistake | Caught Status | What `libhyq` Protected You From |
|---|---|---|
| `ZNE(ro3, folds=(1, 3), kind=HYQ_ZNE_EXP_ASYMPTOTIC)` | `HYQ_E_ARG (-1)` | Invalid 2-point asymptotic fit (needs `3` evenly spaced folds, `Trap #21`) |
| `ReadoutFix(2Q)` given 3Q observable `0x7` | `HYQ_E_ARG (-1)` | Out-of-range Pauli bit (`readout_fix Pauli support 0x7 out of range (mask 0x3)`) |
| `zne.eval_counts(circ, shots=64)` (`fold > 1`) | `HYQ_E_UNSUPPORTED (-2)` | Folding non-`AVERAGES` requests (`ZNE refuses non-AVERAGES item kind=2 when fold > 1`) |
| `Replay(log, fallback=None)` with `req_id=12345` | `HYQ_E_BACKEND (-4)` | Silent mismatch (`replay mismatch: logged id=99/1 vs live id=12345/1`) |

Every single check exited cleanly with all `23/23` `ExitStack` handles marked `closed is True`!
And `"qising" not in sys.modules` passed, respecting the sibling firewall.

---

## You Just Leveled Up!
- You can stack `Compiler` (`pauli_twirl_2q=1`, `HYQ_DD_XY4`), layout-sliced `ReadoutFix`, and `ZNE` inside `ExitStack` while reading `flag_names` and `cost` honestly.
- You can weigh bias recovery against the equal-shot ZNE variance tax (`Trap #39`, `#41`) and spot why `ReadoutFix` skips `COUNTS` (`Trap #42`).
- You can inspect compiled fold snapshots with `CircuitTap` and protect expensive runs using `Record`, `Replay`, and `promote_log`.

## Go Deeper — Portal Jump Box
| Where to next? | Exact Verified Path | Why click this? |
|---|---|---|
| **Symbol Reference (Glossary)** | [Compiler & Wrappers](../../glossary/compiler-wrappers.md) · [ABI Types](../../glossary/abi-types.md) | Full C99 pass order, flags, and wrapper options |
| **Concept Chapter (Wiki)** | [Ch. 05 — Error Mitigation](../../wiki/05-error-mitigation-zne-dd-twirl-ro.md) · [Ch. 07 — Honesty & Reproducibility](../../wiki/07-honesty-and-reproducibility.md) | Derivations for Pauli twirling, ZNE variance, and RNG rules |
| **Research Notebook (Tutorial)** | [Tutorial 4.1 — VQE 8Q](../../wiki/jupyter_tutorials/01_vqe_h2o_8q_np_fabric.ipynb) · [Tutorial 4.11 — Cloud QPU Resume](../../wiki/jupyter_tutorials/11_cloud_qpu_warmstart_and_resume.ipynb) | Mitigation and `Record`/`Replay` on larger workflows |
| **Runnable Script (Examples)** | [examples/py_ourense_qkernel.py](../../examples/py_ourense_qkernel.py) | Standalone 5Q Ourense ZNE benchmark script |

[<- Prev: 03 Noiseless vs Noisy Simulators](../03_noiseless_vs_noisy_simulators/lesson.md) · [Master TOC](../TOC.md) · [Open Notebook](lesson.ipynb) · [Next: 05 Optimizers & Config Files ->](../05_optimizers_and_config_files/lesson.md)
