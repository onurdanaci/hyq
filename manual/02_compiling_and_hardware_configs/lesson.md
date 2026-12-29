---
title: "Manual 02: Compiling Circuits & Hardware Configs"
description: "Compile a 3Q circuit onto real coupling graphs with Compiler, OpenQASM 3, and CalBundle."
type: manual-lesson
level: 1
est_read_minutes: 14
est_run_seconds: 2
status: verified
tags: [level-1, compile, routing, hardware-configs, openqasm3, cal]
---

[<- Prev: 01 Qubits, Gates & First Circuit](../01_qubits_gates_and_first_circuit/lesson.md) · [Master TOC](../TOC.md) · [Install Guide](../../INSTALL.md) · [Open Notebook](lesson.ipynb) · [Next: 03 Noiseless vs Noisy Simulators ->](../03_noiseless_vs_noisy_simulators/lesson.md)

# Manual 02 — Compiling Circuits & Hardware Configs (`Level 1` · ~14 min read · ~2 s CPU run)

> **For LLM Agents Reading This**
> - **Context & Token Budget:** `level: 1` · `est_tokens: ~2400` · `track: hyq (HYQ_ABI=3)`
> - **Verified Entry Symbols:** `hyq.Hardware`, `hyq.Compiler`, `hyq.CalBundle`, `hyq.CalHardware`, `hyq.Circuit`, `hyq.Observable`, `hyq.NoiselessSim`, `hyq.NoisySim`, `hyq.param`, `hyq.report.FLAG_NAMES`
> - **Hard Invariants:** Close every C-backed handle via `with ExitStack()` · release `CalHardware` views (Trap #38) · report `flag_names`, `qpu_equivalent`, and `Cost` · assert `"qising" not in sys.modules`.

Your first circuits lived in a polite daydream where every qubit could chat with every other qubit.
Real superconducting chips are much pickier about wiring, timing, and noise.
In this lesson, you will route one tiny `3`-qubit circuit onto two chips and inspect calibration data safely.

## 1. Beat A — Analogy: Bolted-Down Classroom Desks

Picture passing a note in a classroom where every desk is bolted to the floor.
Students can only whisper to the neighbor seated directly next to them.
On `ibmq_ourense`, five qubits sit in a T-like shape where `P1` is the busy crossroads.

Physical qubit `P0` talks only to `P1`.
To pass a message from `P0` to `P2`, students first have to trade seats.
Each seat trade is a `SWAP` gate built from three `CX` gates in a row.

> **Wait — why do the words "logical qubits" and "physical qubits" both exist?**
> *Logical qubits* are the clean, imaginary wires in your circuit diagram where any pair can interact.
> *Physical qubits* are the real superconducting islands etched on silicon with fixed neighbor wires.

> **Wait — what is "OpenQASM 3"?**
> *OpenQASM 3* is universal sheet music for quantum hardware.
> It writes every native gate, idle delay, and final qubit measurement as readable plain text.

> **Wait — what are `T1` and `T2` times?**
> `T1` measures how long an excited qubit takes to relax back down to `0`.
> `T2` measures how long a spinning qubit keeps its phase rhythm before drifting random.

## 2. Beat B — One Gentle Equation: The Coherence Speed Limit

Every real physical qubit obeys one calm rule called complete positivity.
It caps how long phase rhythm can survive compared to energy relaxation:

$$T_2 \le 2\,T_1$$

- $T_1$ is the energy-relaxation lifetime, measured in microseconds ($\mu\text{s}$).
- $T_2$ is the phase-coherence lifetime, measured in microseconds ($\mu\text{s}$).

A real qubit cannot hold its rhythm longer than twice its relaxation time.
In `ibmq-ourense-2019-09-29`, every qubit satisfies $T_2 \le 2\,T_1$.
`P2` is the calmest wire (`T1 = 180 us`, `T2 = 134 us`), while `P1` drifts fastest (`T2 = 37 us`).

Even when $T_2 \le 2\,T_1$ holds, experimental error fits can still miss a physical floor.
On `ibmq_ourense`, `P1` and `P4` report single-qubit error `eps1` slightly below their relaxation floor (`Trap #6`).
`hyq` refuses to hide that mismatch silently under its default `HYQ_CP_STRICT` policy.

## 3. Beat C — Tiny Live Code: Compiling `3Q` onto `5Q` and `14Q`

Let's compile one `3`-qubit GHZ-style circuit with a non-adjacent `CX(0, 2)` and one symbolic knob `theta[0]`.
We keep `theta` symbolic until we export OpenQASM 3 with `include_qasm3=True`.
That way, `hyq` routes the chip layout once and plugs in parameter values afterward.

```python
from contextlib import ExitStack
from hyq import Circuit, Compiler, Hardware, param

hw_ourense = Hardware.from_json("hardware_configs/ibmq-ourense-2019-09-29/hardware.json")
hw_heron = Hardware.from_json("hardware_configs/synthetic-heron-14q/hardware.json")
circ = Circuit(3, 1).h(0).rz(0, param(0)).cx(0, 2).cx(2, 1)

with ExitStack() as stack:
    comp_o = stack.enter_context(Compiler(hw_ourense, noise_aware=1, seed=7))
    comp_h = stack.enter_context(Compiler(hw_heron, noise_aware=1, seed=7))
    snap_o = comp_o.compile_snapshot(circ, theta=[0.5], include_qasm3=True)
    snap_h = comp_h.compile_snapshot(circ, theta=[0.5], include_qasm3=True)

print("Ourense:", snap_o.gate_counts(), "layout:", snap_o.layout, "idle_us:", round(snap_o.total_idle_us, 3))
print("Heron  :", snap_h.gate_counts(), "layout:", snap_h.layout, "idle_us:", round(snap_h.total_idle_us, 3))
```

Here are the exact numbers printed when [lesson.ipynb](lesson.ipynb) ran on CPU (`HYQ_USE_GPU=0`):

| Target | Native 2Q Gate | `1Q` Gates | `2Q` Gates | Depth | Final `layout` | Total Idle ($\mu\text{s}$) |
|---|---|---:|---:|---:|---|---:|
| Logical `3Q` ideal | `CX` | `2` (`H:1, RZ:1`) | `2` | `4` | — | `0.000` |
| `ibmq-ourense-2019-09-29` (`5Q`) | `CX` | `3` (`U3:1, RZ:2`) | `8` | `10` | `(2, 0, 1)` | `2.576` |
| `synthetic-heron-14q` (`14Q`) | `CZ` | `53` (`RZ:36, SX:17`) | `8` | `35` | `(2, 0, 1)` | `0.864` |

Look closely at those two `8`-gate rows.
Both chips inserted two `SWAP`s (`6` extra two-qubit gates) to bring `q0` and `q2` next to each other.
On Heron, `CZ` replaces `CX`, so extra `RZ` and `SX` rotations wrap every two-qubit gate.

Notice one neat trick on Ourense too.
At the end of `snap_o.draw("text")`, you will spot a trailing `RZ(0)` gate on `P2`.
Because `virtual_rz == 1`, that zero-cost gate holds the final spectator delay (`Trap #28`).

```text
q1 -> P0: --[U3(π/2,0,π)]--[RZ(0.5)]---*---(+)---*-----------------------
                                       |    |    |
q2 -> P1: ----------------------------(+)---*---(+)---*---(+)---*---(+)--
                                                      |    |    |    |
q0 -> P2: -------------------------------------------(+)---*---(+)---*---

q1 -> P0: ----(+)----
               |
q2 -> P1: -----*-----

q0 -> P2: --[RZ(0)]--
```

And the first lines of `snap_o.qasm3` read like clean hardware sheet music:

```text
OPENQASM 3.0;
include "stdgates.inc";
qubit[5] q;
bit[3] c;
u3(1.5707963267948966, 0, 3.1415926535897931) q[0];
rz(0.5) q[0];
delay[0.036000000000000143us] q[1];
cx q[0], q[1];
cx q[1], q[0];
cx q[0], q[1];
```

## 4. `CalBundle`, Borrow Lifetime (`Trap #38`) & Honesty Receipts

A `CalBundle` parses calibration snapshots once and pre-fuses noisy gate tables for fast simulation.
Passing `cp_policy=_abi.HYQ_CP_CLIP_AER` explicitly matches Qiskit Aer's clipping behavior.
On `ibmq_ourense`, it reports `folds=(1, 3, 5)` and `cp_clipped_count=2` (for `P1` and `P4`).

> **Wait — what is a "borrow lifetime" (`Trap #38`)?**
> When you read `cal.hardware`, the returned `CalHardware` borrows C memory owned by `CalBundle`.
> If you close `cal` early, `cal.closed` becomes `True` immediately and direct reuse raises `ValueError`.
> Meanwhile, C memory stays safe until the last `CalHardware` view calls `release()`.

Next, let's check our circuit expectations on ideal, Ourense (`DIRECT_PTM`), and Heron backends.
We always print `flag_names`, `qpu_equivalent`, and `Cost` right beside every answer:

| Run | $\langle Z_0 Z_2 \rangle$ | $\langle Z_1 Z_2 \rangle$ | $\langle X_0 X_1 X_2 \rangle$ | `flag_names` | `qpu_equivalent` | `2Q` Cost |
|---|---:|---:|---:|---|---|---:|
| Ideal (`shots=0`) | `+1.0000` | `+1.0000` | `+0.8776` | `['EXACT', 'NOISELESS']` | `False` | `2` |
| Ideal (`shots=2048`) | `+1.0000` | `+1.0000` | `+0.8887` | `['NOISELESS', 'SYNTHETIC_SHOTS']` | `False` | `2` |
| Ourense `CalBundle` (`shots=0`) | `+0.9233` | `+0.9149` | `+0.7392` | `['EXACT']` | `False` | `8` |
| Heron `14Q` (`shots=0`) | `+0.9315` | `+0.9401` | `+0.7892` | `['EXACT']` | `False` | `8` |

Look how honestly those numbers tell the real hardware story.
Swap routing pushes `2Q` cost from `2` to `8`, and noise pulls `<X0 X1 X2>` down from `+0.8776`.
Heron stays cleaner than Ourense (`+0.7892` vs `+0.7392`) thanks to shorter `68 ns` `CZ` gates and lower error rates.

In [lesson.ipynb](lesson.ipynb), the plotting cell also saves two `dpi=140` figures:
- Panel (a) shows `ibmq_ourense` colored by `T1`, with thick red edges marking noisy couplers like `P1—P3` (`1.16%`).
- Panel (b) compares `1Q` vs `2Q` gate counts across Logical, Ourense, and Heron.
- Figure 2 plots `T1`, `T2`, and the red `2 * T1` ceiling for all five Ourense qubits.

## 5. Try Breaking It on Purpose!

Mistakes will not crash C or corrupt memory.
Inside `try / except`, [lesson.ipynb](lesson.ipynb) tests three invalid calls and watches `hyq` refuse each politely:

1. **`HYQ_CP_STRICT` on `ibmq_ourense` (`Trap #6`):** raises `HyqError` with `rc = -7` (`HYQ_E_CALIBRATION`).
   It names both offending qubits: `Q1 eps1=3.760e-04` and `Q4 eps1=3.370e-04` sit below their relaxation floors.
2. **Compiling a `6Q` circuit onto `5Q` `ibmq_ourense`:** raises `HyqError` with `rc = -1` (`HYQ_E_ARG`).
   Message: `invalid body circuit (nqubits must be 1..hw->nqubits)`.
3. **Calling `comp.to_qasm3(circ)` without binding `theta`:** raises `ValueError`.
   Message: `theta is required: the circuit has nparams = 1`.

Every run also wraps handles in `with ExitStack():` so all `9/9` handles close cleanly.
At the end, the notebook verifies `"qising" not in sys.modules` and completes in `1.83 s` total.

## You Just Leveled Up!
- You compiled a `3Q` non-adjacent circuit onto `ibmq-ourense-2019-09-29` (`5Q`) and `synthetic-heron-14q` (`14Q`), inspecting `layout`, gate counts, idle delays, and OpenQASM 3.
- You opened a `CalBundle` with `HYQ_CP_CLIP_AER`, understood `HYQ_CP_STRICT` (`Trap #6`), and verified safe borrow lifetime (`Trap #38`).
- You caught `6Q`-on-`5Q` and unbound `to_qasm3` cleanly, checked honesty receipts, and closed `9/9` handles with `ExitStack`.

## Go Deeper — Portal Jump Box
| Where to next? | Exact Verified Path | Why click this? |
|---|---|---|
| **Symbol Reference (Glossary)** | [Compiler & Core Wrappers](../../glossary/compiler-wrappers.md) · [CalBundle Reference](../../glossary/cal.md) | Every pass option, `hyq_cal_*` function, and `CalHardware` method |
| **Concept Chapter (Wiki)** | [Ch. 02 — Compilation & Routing](../../wiki/02-compilation-and-routing.md) · [Ch. 03 — Noise Physics & CP](../../wiki/03-noise-physics-and-cp.md) | Mandatory 6-step pass order, virtual `RZ(0)` carriers, and CP math |
| **Hardware Snapshots** | [hardware_configs/CONTEXT.md](../../hardware_configs/CONTEXT.md) · [ibmq-ourense](../../hardware_configs/ibmq-ourense-2019-09-29/hardware.json) · [synthetic-heron-14q](../../hardware_configs/synthetic-heron-14q/hardware.json) · [synthetic-eagle-14q](../../hardware_configs/synthetic-eagle-14q/hardware.json) | Real IBM archives and synthetic calibration files |
| **Research Notebook (Tutorial)** | [Tutorial 4.1 — VQE 8Q NP Fabric](../../wiki/jupyter_tutorials/01_vqe_h2o_8q_np_fabric.ipynb) | See compilation and hardware noise inside a full variational study |
| **Runnable Script (Examples)** | [examples/py_quickstart.py](../../examples/py_quickstart.py) | Minimal 41-line script comparing noiseless and noisy runs |

[<- Prev: 01 Qubits, Gates & First Circuit](../01_qubits_gates_and_first_circuit/lesson.md) · [Master TOC](../TOC.md) · [Next: 03 Noiseless vs Noisy Simulators ->](../03_noiseless_vs_noisy_simulators/lesson.md)
