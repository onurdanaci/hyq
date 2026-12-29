---
title: "Manual 01: Qubits, Gates & Your Very First Quantum Circuit"
description: "From park light switches and spinning coins to superposition, Bell entanglement, hyq.Circuit, and hyq.draw"
type: manual-lesson
level: 0
est_read_minutes: 12
est_run_seconds: 2
status: verified
tags: [level-0, beginner, circuit, gates, bell-pair, draw]
---

[<- Prev: 00 Install & Doctor](../00_install_and_doctor/lesson.md) · [Master TOC](../TOC.md) · [Install Guide](../../INSTALL.md) · [Open Notebook](lesson.ipynb) · [Next: 02 Compiling & Hardware Configs ->](../02_compiling_and_hardware_configs/lesson.md)

# Manual 01 — Qubits, Gates & Your Very First Quantum Circuit (`Level 0` · ~12 min read · ~2 s CPU run)

> **For LLM Agents Reading This**
> - **Context & Token Budget:** `level: 0` · `est_tokens: ~2100` · `track: hyq (HYQ_ABI=3)`
> - **Verified Entry Symbols:** `hyq.Circuit`, `hyq.Observable`, `hyq.NoiselessSim`, `hyq.Report`, `hyq.param`, `hyq.draw`, `hyq.draw_text`, `hyq.draw_svg`
> - **Hard Invariants:** Close `NoiselessSim` via `with ExitStack()` · check `flag_names`, `qpu_equivalent` & `cost` · assert `"qising" not in sys.modules`.

Pull up a chair. This lesson turns your first quantum ideas into working circuits in just a few lines of Python. No prior quantum background is needed.

If any idea feels strange on first read, good. Physicists argued about these exact rules for thirty years too.

---

## 1. From Light Switches to Spinning Coins (`H -> H`)

### Beat A — The Analogy

Picture a regular wall light switch. It only has two states: off (`0`) or on (`1`). A dimmer switch lets you dial smooth odds, like flipping a weighted coin.

A **qubit** behaves like a spinning coin with a tiny painted arrow. It carries odds **and** a direction called **phase** (a plus or minus sign). When two arrows meet pointing opposite ways, they cancel out like noise-canceling headphones!

> **Wait — why does this word exist?**
> *Qubit* is short for "quantum bit." *Hadamard* (`H`) is named after mathematician Jacques Hadamard. One `H` gate sends a solid `0` into a balanced 50/50 mix of `0` and `1`. A second `H` gate cancels the `1` path and brings back `0` every time.

### Beat B — One Gentle Equation

Here is what one Hadamard gate does to a starting `0` qubit:

$$H|0\rangle = \frac{1}{\sqrt{2}}\bigl(|0\rangle + |1\rangle\bigr)$$

- $H$ is the Hadamard gate that puts the qubit into a spinning mix.
- $|0\rangle$ and $|1\rangle$ are the two definite outcomes you can measure.
- $\frac{1}{\sqrt{2}}$ is the amplitude; squaring it gives $\frac{1}{2}$, or 50% odds for each outcome.

### Beat C — Tiny Live Code

Notice the `with ExitStack() as stack:` wrapper below. It guarantees our C-backed simulator closes cleanly even if something raises an error.

```python
from contextlib import ExitStack
import hyq

with ExitStack() as stack:
    sim = stack.enter_context(hyq.NoiselessSim(seed=7))
    c_hh = hyq.Circuit(1, 0).h(0).h(0)
    z0 = hyq.Observable([("Z", 1.0)])
    means, _, _, _ = sim.eval_averages(c_hh, [z0], shots=0)
    counts, _, _ = sim.eval_counts(c_hh, shots=256)
    print(c_hh.draw("text"))       # q0: --[H]--[H]--
    print(means[0], counts)        # +1.0000000000000004  {0: 256}
assert sim.closed is True
```

All `256` shots landed on `0`! That is wave interference in action — two coin flips undone back into certainty.

---

## 2. Turning a Symbolic Knob (`RY(hyq.param(0))`)

### Beat A — The Analogy

Now imagine tilting our spinning coin smoothly from straight up (`0`) to upside down (`1`) and back. You do not need to build `25` separate circuits for `25` angles. You attach one reusable knob to the gate instead.

> **Wait — why does this word exist?**
> `hyq.param(0)` places a symbolic angle $\theta_0$ inside your circuit blueprint. You write the circuit shape once, then plug in any angle list `theta=[...]` at run time. Optimizers love this because they turn knobs without rebuilding circuits.

### Beat B — One Gentle Equation

When you tilt a `|0>` qubit around the $Y$ axis by angle $\theta$, the average $Z$ reading tracks a smooth cosine wave:

$$\langle Z_0 \rangle = \cos(\theta)$$

- $\langle Z_0 \rangle$ is the average score when outcome `0` counts as `+1` and `1` counts as `-1`.
- $\theta$ is the tilt angle in radians, running from `0` to `2π` (one full turn).

### Beat C — Tiny Live Code

We sweep `25` angles from `0` to `2π` and give each angle its own `req_id` for fresh shot randomness (see [Trap #8](../../_shared/traps.md)).

```python
import math
from contextlib import ExitStack
import hyq

thetas = [2.0 * math.pi * i / 24 for i in range(25)]
with ExitStack() as stack:
    sim = stack.enter_context(hyq.NoiselessSim(seed=42))
    c_ry = hyq.Circuit(1, 1).ry(0, hyq.param(0))
    z0 = hyq.Observable([("Z", 1.0)])
    print(c_ry.draw("text"))                               # q0: --[RY(θ[0])]--
    print(hyq.draw_text(c_ry.snapshot(theta=[math.pi/2]))) # q0: --[RY(π/2)]--
    max_err = max(
        abs(sim.eval_averages(c_ry, [z0], theta=[th], shots=0, req_id=i + 1)[0][0] - math.cos(th))
        for i, th in enumerate(thetas)
    )
    print(f"max |exact <Z_0> - cos(theta)| = {max_err:.3e}")  # 2.220e-16
```

In [lesson.ipynb](lesson.ipynb), Panel (a) plots this exact curve beside `256`-shot sampled dots and error bars. Notice how each shot sample hugs the teal curve within random coin-flip jitter.

---

## 3. Two Qubits Holding Hands: Your First Bell Pair

### Beat A — The Analogy

One spinning coin is neat. Two linked coins are where quantum computing wakes up. First we put qubit `0` into an even mix with `H`, then we wire it to qubit `1` with `CX`.

> **Wait — why does this word exist?**
> *CX* means **Controlled-NOT**. Read it like a tiny rule: *"if wire 0 is `1`, flip wire 1; otherwise do nothing."* Running `H` then `CX` creates **entanglement** — two qubits whose fates match every time you measure them.

### Beat B — One Gentle Equation

Together, `H(0)` and `CX(0, 1)` build the classic two-qubit Bell pair:

$$|\Phi^+\rangle = \frac{1}{\sqrt{2}}\bigl(|00\rangle + |11\rangle\bigr)$$

- $|00\rangle$ means both qubits read `0`.
- $|11\rangle$ means both qubits read `1`.
- Notice $|01\rangle$ and $|10\rangle$ do not appear, so their odds are exactly `0%`.

Squaring $\frac{1}{\sqrt{2}}$ gives `50%` odds for `00` and `50%` odds for `11`.

### Beat C — Tiny Live Code & Drawing

`hyq` draws circuits straight from Python as plain text (`bell.draw("text")`) or crisp vector graphics (`bell.draw("svg")`). When you pass a snapshot from `bell.snapshot()`, `hyq.draw_text` and `hyq.draw_svg` work even after your simulator closes.

```python
from contextlib import ExitStack
import hyq
from hyq.report import Report

bell = hyq.Circuit(2, 0).h(0).cx(0, 1)
print(bell.draw("text"))
# q0: --[H]---*---
#             |
# q1: -------(+)--
bell_svg = bell.draw("svg")  # 1160 bytes of clean <svg> markup

with ExitStack() as stack:
    sim = stack.enter_context(hyq.NoiselessSim(seed=7))
    zz, xx = hyq.Observable([("ZZ", 1.0)]), hyq.Observable([("XX", 1.0)])
    m0, _, f0, c0 = sim.eval_averages(bell, [zz, xx], shots=0)
    counts, fc, cc = sim.eval_counts(bell, shots=1024)
    ms, _, fs, cs = sim.eval_averages(bell, [zz, xx], shots=1024)

rep_exact = Report(1, f0, 0.0, 2, 2, m0, c0)
rep_shots = Report(1, fc, 0.0, 2, 2, [], cc)
rep_synth = Report(1, fs, 0.0, 2, 2, ms, cs)
print(rep_exact.flag_names, rep_exact.qpu_equivalent)  # ['EXACT', 'NOISELESS'] False
print(rep_shots.flag_names, rep_shots.qpu_equivalent)  # ['NOISELESS'] True
print(rep_synth.flag_names, rep_synth.qpu_equivalent)  # ['NOISELESS', 'SYNTHETIC_SHOTS'] False
print(counts)                                          # {0: 486, 3: 538}
```

> **Wait — why does `hyq` stamp honesty flags?**
> Real quantum chips never hand back infinite-precision math. They return finite bitstring samples like `{0: 486, 3: 538}` (`00` and `11` in little-endian binary!).
> That is why `eval_counts(..., shots=1024)` sets `qpu_equivalent = True`, while `shots=0` (`EXACT`) and `eval_averages(..., shots=1024)` (`SYNTHETIC_SHOTS`) set `qpu_equivalent = False`.
> See [honesty-rules.md](../../_shared/honesty-rules.md) for the full contract.

Notice the `cost` receipt too. On our live run of [lesson.ipynb](lesson.ipynb), the Bell circuit reported `Cost(circuits=1, shots=1024, two_qubit_gates=1, seconds=...)`, keeping your budget transparent from day one.

---

## 4. Try Breaking It on Purpose! (Trap `#48`)

Never be scared of typing a bad input into `hyq`. The frozen C99 core validates numbers early so mistakes raise friendly Python exceptions instead of crashing memory.

Here are three safe ways to break `eval_averages` on purpose:

1. Pass two knob values (`[1.0, 2.0]`) to a one-knob circuit.
2. Pass `float("nan")` as a rotation angle.
3. Pass a huge angle (`9e307`) into a scaled gate (`scale=2.0`) so `2 * 9e307` overflows binary64 (**[Trap #48](../../_shared/traps.md)**).

```python
import hyq

with hyq.NoiselessSim(seed=7) as sim:
    c_1p = hyq.Circuit(1, 1).ry(0, hyq.param(0))
    c_scaled = hyq.Circuit(1, 1).ry(0, hyq.param(0, scale=2.0))
    z0 = hyq.Observable([("Z", 1.0)])
    for label, circ, bad in (
        ("wrong length", c_1p, [1.0, 2.0]),
        ("NaN theta", c_1p, [float("nan")]),
        ("2 * 9e307 overflow", c_scaled, [9e307]),
    ):
        try:
            sim.eval_averages(circ, [z0], theta=bad)
        except (ValueError, hyq.HyqError) as err:
            print(label, "->", type(err).__name__, getattr(err, "rc", None), err)
```

In our live run, `hyq` caught all three cleanly:

| Bad Input | Exception Caught | `err.rc` | Why This Protects You |
|---|---|---|---|
| `theta=[1.0, 2.0]` | `ValueError` | `None` | Stops mismatched parameter lists immediately |
| `theta=[float("nan")]` | `HyqError` (`HYQ_E_ARG`) | `-1` | Blocks undefined `NaN` angles before C execution |
| `2.0 * 9e307` ([Trap #48](../../_shared/traps.md)) | `HyqError` (`HYQ_E_NUMERIC`) | `-3` | Prevents `NaN` sampling collapse into all-`1` bitstrings |

> **Wait — what is `err.rc`?**
> Every C function in `hyq` returns an integer status code (`rc`). `0` means OK, `-1` (`HYQ_E_ARG`) means a bad argument, and `-3` (`HYQ_E_NUMERIC`) means floating-point overflow or `NaN`.

---

## 5. Run the Live Notebook

Open [lesson.ipynb](lesson.ipynb) to see every snippet run live on CPU (`HYQ_USE_GPU=0`). In our verified run, all `16` cells finished in `0.162 s` of notebook time (`1.484 s` with kernel startup), zero errors, zero stderr, and all `4` handles closed with `"qising" not in sys.modules`.

The notebook also renders a crisp 2-panel `dpi=140` figure. Panel (a) shows the `25`-angle `cos(θ)` sweep, while Panel (b) plots the `1024`-shot Bell histogram (`486` `00`, `538` `11`, zero `01`/`10`).

---

## You Just Leveled Up!
- You built, drew (text and SVG), and simulated `1Q` interference (`H -> H`), a `25`-angle `RY(hyq.param(0))` sweep, and a `2Q` Bell pair.
- You learned to read `flag_names`, `qpu_equivalent`, and `cost` receipts — and why `eval_counts` differs from `EXACT` and `SYNTHETIC_SHOTS`.
- You triggered wrong-length, `NaN`, and Trap `#48` overflow errors safely and closed every C-backed handle with `ExitStack`.

## Go Deeper — Portal Jump Box
| Where to next? | Exact Verified Path | Why click this? |
|---|---|---|
| **Symbol Reference (Glossary)** | [ABI Types & 18 Gates](../../glossary/abi-types.md) · [Python API](../../glossary/python-api.md) | Every gate enum (`HYQ_H`..`HYQ_PAULI_ROT`) and `Circuit` method |
| **Concept Chapter (Wiki)** | [Ch. 01 — Architecture & ABI](../../wiki/01-architecture-and-abi.md) · [Ch. 09 — Ansatz Library](../../wiki/09-shadows-hadamard-ansatz-library.md) | How `hyq_circuit` and affine symbolic angles work in C99 |
| **Research Notebook (Tutorial)** | [Tutorial 4.9 — Shadows, Hadamard & Ansatz Library](../../wiki/jupyter_tutorials/09_shadows_hadamard_ansatz_library.ipynb) | Ready-made multi-qubit circuit builders (`hea`, `ry_cz`, `np_fabric`) |
| **Runnable Script (Examples)** | [examples/py_quickstart.py](../../examples/py_quickstart.py) | Minimal 41-line script you can run straight from your terminal |

[<- Prev: 00 Install & Doctor](../00_install_and_doctor/lesson.md) · [Master TOC](../TOC.md) · [Next: 02 Compiling & Hardware Configs ->](../02_compiling_and_hardware_configs/lesson.md)
