---
title: "Manual 03: Noiseless vs Noisy Simulators"
description: "Compare NATIVE_SV, DENSITY_MAT, PTM_PAULI, SUPEROP_2N, and TRAJECTORIES on a 3-qubit GHZ circuit, read honesty flags, and use optional GPU parity."
type: manual-lesson
level: 1
est_read_minutes: 15
est_run_seconds: 1
status: verified
tags: [level-1, simulators, noise, honesty-flags, gpu]
---

[<- Prev: 02 Compiling & Hardware Configs](../02_compiling_and_hardware_configs/lesson.md) · [Master TOC](../TOC.md) · [Install Guide](../../INSTALL.md) · [Open Notebook](lesson.ipynb) · [Next: 04 Error Mitigation & Inspection ->](../04_error_mitigation_and_inspection/lesson.md)

# Manual 03 — Noiseless vs Noisy Simulators (`Level 1` · ~15 min read · ~1 s CPU run)

> **For LLM Agents Reading This**
> - **Context & Token Budget:** `level: 1` · `est_tokens: ~2400` · `track: hyq (HYQ_ABI=3)`
> - **Verified Entry Symbols:** `hyq.Circuit`, `hyq.Observable`, `hyq.Hardware`, `hyq.Compiler`, `hyq.NoiselessSim`, `hyq.NoisySim`, `hyq.GpuNoiselessSim`, `hyq.GpuNoisySim`, `hyq.gpu_available`, `hyq.gpu_info`, `hyq.report.FLAG_NAMES`, `hyq.HyqError`
> - **Hard Invariants:** Close all C-backed handles via `with ExitStack()` · check `flag_names`, `qpu_equivalent`, and `Cost` · gate GPU selection with `HYQ_USE_GPU == "1"` · assert `"qising" not in sys.modules`.

Suppose five friends try to predict where raindrops land in a gusty wind. One imagines a frictionless glass vacuum. Another tracks the whole wet smudge on the sidewalk.

Simulating a quantum chip works the same way. No single mathematical shortcut wins every job, so `hyq` gives you **five** simulator engines behind one shared interface.

---

## 1. Five Ways to Pretend to Be a Quantum Chip

Here is the whole menu before we peek under the hood:

| Engine (`hyq._abi`) | Memory | Mode | Compiled Cap | Everyday Analogy |
|---|---|---|---|---|
| `HYQ_SIM_NATIVE_SV` (`1`) | `16 × 2ⁿ` B | Noiseless only | `26Q` | One frictionless marble in a vacuum |
| `HYQ_SIM_DENSITY_MAT` (`6`) | `16 × 4ⁿ` B | Noisy & noiseless | `11Q` | Full wet smudge (`2ⁿ × 2ⁿ` matrix) |
| `HYQ_SIM_PTM_PAULI` (`4`) | `8 × 4ⁿ` B | Noisy & noiseless | `13Q` | Compass coordinates (`I, X, Y, Z`) |
| `HYQ_SIM_SUPEROP_2N` (`5`) | `16 × 4ⁿ` B | Noisy & noiseless | `13Q` | Smudge unrolled into a `2n`-qubit list |
| `HYQ_SIM_TRAJECTORIES` (`7`) | `16 × 2ⁿ` B / thread | Noisy only (`shots > 0`) | `24Q` | Rolling Monte Carlo dice per marble |

*(Two extra enum slots, `HYQ_SIM_SCALUQ_SV = 2` and `HYQ_SIM_QULACS_SV = 3`, are reserved placeholders and currently return `NULL`.)*

```mermaid
flowchart LR
    C["Circuit (logical qubits)"] --> W["Compiler (hardware_configs/)"]
    W --> D{"Need noise?"}
    D -->|"No (ideal)"| SV["NATIVE_SV (2^n, up to 26Q)"]
    D -->|"Yes, <= 13Q exact"| PTM["PTM_PAULI / SUPEROP_2N (4^n)"]
    D -->|"Yes, small referee"| DM["DENSITY_MAT (4^n, up to 11Q)"]
    D -->|"Yes, > 13Q shots"| TR["TRAJECTORIES (2^n, up to 24Q)"]
```

---

## 2. The 3-Beat Arc: Analogy, One Gentle Equation, Live Code

### Beat A — Everyday Pictures for the Hard Nouns

- **`NATIVE_SV` (statevector):** Picture one smooth marble rolling inside a quiet vacuum box. Every extra qubit doubles the size of the box, so `20Q` still fits easily on a laptop.
- **`DENSITY_MAT` (density matrix):** Real chips leak energy and lose rhythm. This engine stores every pair of amplitudes in a square table, giving a rock-solid textbook answer for small circuits.

> **Wait — why does the word "density matrix" ($\rho$) exist?**
> A pure statevector $|\psi\rangle$ assumes you know the exact wave with zero outside interference. A *density matrix* $\rho$ is just a wider table that blends pure waves with real-world randomness, like mixing hot and cold water in one bucket.

- **`PTM_PAULI` (Pauli-Liouville):** Instead of complex matrix entries, this engine stores real-number scores along every Pauli compass axis (`I, X, Y, Z`). That cuts memory in half compared to complex `4ⁿ` tables!

> **Wait — why does "PTM" (Pauli Transfer Matrix) exist?**
> *Transfer matrix* is physicist shorthand for a recipe table showing how each compass arrow shrinks or tilts during a noisy gate. Because every entry is a plain real number, reading an energy expectation is just one quick array lookup.

- **`SUPEROP_2N` (vectorized superoperator):** Take all the columns of the square density matrix $\rho$ and stack them into one tall column vector $\mathrm{vec}(\rho)$. Now the gate math reuses fast `2n`-qubit kernels, and bitstring probabilities sit right on the diagonal!

> **Wait — why does "superoperator" exist?**
> An ordinary *operator* nudges a single wave $|\psi\rangle$. A *superoperator* nudges the whole noisy smudge $\rho$ at once, keeping both left and right sides in sync.

- **`TRAJECTORIES` (Monte Carlo jumps):** Above `13Q`, storing `4ⁿ` tables blows right past laptop RAM. Trajectories keep only `2ⁿ` memory per thread, rolling dice for random noise jumps across many independent shots.

### Beat B — One Gentle Equation

No matter which engine you pick, every quantum measurement computes the same weighted average:

$$\langle H \rangle = \sum_k c_k \,\mathrm{Tr}(\rho P_k)$$

Here, $\langle H \rangle$ is the average value you want, $c_k$ is a plain real weight, and $P_k$ is a Pauli check like `ZZI` or `XXX`. The symbol $\mathrm{Tr}(\rho P_k)$ asks how strongly the noisy state $\rho$ points along compass direction $P_k$.

Passing `shots=0` evaluates that exact sum with zero random jitter. Passing `shots=2048` adds finite sampling fluctuations that shrink roughly like $1 / \sqrt{N_{\text{shots}}}$, where $N_{\text{shots}}$ is your shot count.

### Beat C — Tiny Live Code (All Five Engines on `3Q` GHZ)

Open [lesson.ipynb](lesson.ipynb) to watch this run live in under a second! Here is the core pattern using `contextlib.ExitStack` so every C-backed handle closes cleanly:

```python
from contextlib import ExitStack
import hyq
from hyq import _abi

hw = hyq.Hardware.from_json("hardware_configs/synthetic-heron-14q")
ghz = hyq.Circuit(3, 0).h(0).cx(0, 1).cx(1, 2)
obs = [hyq.Observable([("ZZI", 1.0)]), hyq.Observable([("ZIZ", 1.0)]), hyq.Observable([("XXX", 1.0)])]

with ExitStack() as stack:
    comp = stack.enter_context(hyq.Compiler(hw))
    dm = stack.enter_context(hyq.NoisySim(hw, comp, method=_abi.HYQ_SIM_DENSITY_MAT, seed=7))
    so = stack.enter_context(hyq.NoisySim(hw, comp, method=_abi.HYQ_SIM_SUPEROP_2N, seed=7))
    m_dm, _, f_dm, cost_dm = dm.eval_averages(ghz, obs, shots=0)
    m_so, _, f_so, cost_so = so.eval_averages(ghz, obs, shots=0)

assert dm.closed and so.closed and comp.closed
assert max(abs(a - b) for a, b in zip(m_so, m_dm)) < 1e-12
```

When we executed [lesson.ipynb](lesson.ipynb) on CPU (`HYQ_USE_GPU=0`), all five engines agreed tightly:

| Engine | Hardware Profile | Shots | `<ZZI>` | `<XXX>` | `flags` | `qpu_equivalent` |
|---|---|---:|---:|---:|---|---|
| `NATIVE_SV` | `synthetic-heron-14q` | `0` | `1.00000` | `1.00000` | `EXACT\|NOISELESS` | `False` |
| `DENSITY_MAT` | `synthetic-heron-14q` | `0` | `0.94753` | `0.92212` | `EXACT` | `False` |
| `SUPEROP_2N` | `synthetic-heron-14q` | `0` | `0.94753` | `0.92212` | `EXACT` | `False` |
| `PTM_PAULI` | `synthetic-heron-14q` | `0` | `0.94753` | `0.92212` | `EXACT` | `False` |
| `TRAJECTORIES` | `synthetic-heron-14q` | `2048` | `0.94727` | `0.93457` | `SYNTHETIC_SHOTS` | `False` |

On `synthetic-heron-14q` (`HYQ_CP_STRICT`), `max|SUPEROP_2N - DENSITY_MAT| = 1.110e-16` and `max|PTM_PAULI - DENSITY_MAT| = 6.661e-16`. On real `ibmq-ourense-2019-09-29` (`HYQ_CP_CLIP_AER`), `SUPEROP_2N` and `DENSITY_MAT` matched to `0.000e+00` (`<XXX> = 0.88214`).

Why did `ibmq-ourense-2019-09-29` need `HYQ_CP_CLIP_AER` while `synthetic-heron-14q` ran with `HYQ_CP_STRICT`? Real IBM drift sometimes pushes reported gate error below the $T_1 / T_2$ floor, and clipping keeps probabilities physical.

---

## 3. Why `hyq` Stamps Honesty Flags on Every Result

> **Wait — why do "honesty flags" exist?**
> A laptop simulator can peek straight inside the wave without rolling dice. Honesty flags are nutrition labels warning you whenever a shortcut was used that a real quantum chip could never imitate.

Look at the difference between `eval_averages` and `eval_counts` when we ask for `shots=1024` in [lesson.ipynb](lesson.ipynb):

- **`eval_averages(ghz, obs, shots=1024)`** stamps `SYNTHETIC_SHOTS` (`qpu_equivalent = False`) because it draws statistics for `ZZI`, `ZIZ`, and `XXX` without running separate rotated circuits.
- **`eval_counts(ghz, shots=1024)`** samples genuine `Z`-basis bitstrings (`NOISELESS` for `NATIVE_SV`, `NONE` for noisy engines), so **`qpu_equivalent = True`**!

If a result feels suspiciously clean, always print `flag_names`, `qpu_equivalent`, and `cost` (`circuits`, `shots`, `two_qubit_gates`, `seconds`).

---

## 4. Optional CUDA Acceleration (`HYQ_USE_GPU=1`)

> **Wait — what is a "CPU stub" for CUDA?**
> Macs and laptops without NVIDIA chips cannot run CUDA kernels. A *stub* is a polite stand-in function that compiles everywhere and cleanly answers *"no GPU here"* instead of crashing.

If you have an NVIDIA GPU build, the exact same `hyq` circuits can move to the device with one guard helper:

```python
import os, hyq
from hyq import _abi

def use_gpu() -> bool:
    return os.environ.get("HYQ_USE_GPU", "").strip() == "1" and hyq.gpu_available()

sim = hyq.GpuNoiselessSim(_abi.HYQ_SIM_NATIVE_SV) if use_gpu() else hyq.NoiselessSim(_abi.HYQ_SIM_NATIVE_SV)
```

With the same seed, `GpuNoisySim` matches CPU `PTM_PAULI` and `SUPEROP_2N` counts while keeping validation and honesty flags on the host. Because `GpuNoisySim` accelerates `PTM_PAULI`, `SUPEROP_2N`, and `TRAJECTORIES`, `DENSITY_MAT` stays happily on the CPU as a quiet referee. Every GPU allocation also guards a `128 MiB` VRAM reserve so out-of-memory requests return `HYQ_E_MEMORY` cleanly.

---

## 5. Try Breaking It on Purpose!

Afraid of breaking C memory if you ask for a GPU that your laptop does not have? Do it on purpose right now and watch `hyq` protect you cleanly:

```python
import hyq
from hyq import _abi

try:
    bad = hyq.GpuNoiselessSim(_abi.HYQ_SIM_NATIVE_SV) if not hyq.gpu_available() else hyq.GpuNoiselessSim(999)
    bad.close()
except hyq.HyqError as err:
    print(f"Caught safely -> rc={err.rc} (HYQ_E_UNSUPPORTED={_abi.HYQ_E_UNSUPPORTED}): {err.message}")
```

On a CPU-only host, `err.rc` is **`-2` (`HYQ_E_UNSUPPORTED`)** and the message politely mentions your CPU-only build. On a CUDA host, the invalid method `999` triggers the exact same safe `HYQ_E_UNSUPPORTED` guard!

---

## You Just Leveled Up!
- You know all five active `hyq` simulator engines (`NATIVE_SV`, `DENSITY_MAT`, `PTM_PAULI`, `SUPEROP_2N`, `TRAJECTORIES`) and why `2ⁿ` beats `4ⁿ` for RAM scaling.
- You verified machine-precision parity (`|SUPEROP_2N - DENSITY_MAT| < 1e-12`) and read real honesty receipts (`EXACT`, `NOISELESS`, `SYNTHETIC_SHOTS`, `qpu_equivalent`).
- You can close every backend handle with `ExitStack`, check `HYQ_USE_GPU == "1"`, and catch `HyqError(HYQ_E_UNSUPPORTED)` cleanly.

## Go Deeper — Portal Jump Box
| Where to next? | Exact Verified Path | Why click this? |
|---|---|---|
| **Symbol Reference (Glossary)** | [Simulators (`sim.h` & `gpu.h`)](../../glossary/simulators.md) · [ABI Types](../../glossary/abi-types.md) | Every engine enum, qubit cap, noise order, and `hyq_gpu_info` field |
| **Concept Chapters (Wiki)** | [Ch. 03 — Noise Physics](../../wiki/03-noise-physics-and-cp.md) · [Ch. 04 — Simulators](../../wiki/04-simulators-sv-ptm-superop-traj.md) · [Ch. 07 — Honesty](../../wiki/07-honesty-and-reproducibility.md) · [Ch. 08 — GPU Acceleration](../../wiki/08-gpu-acceleration-and-benchmarks.md) | Kraus math, cache blocking, Trap `#11`/`#45`, and CUDA benchmarks |
| **Research Notebooks (Tutorials)** | [Tutorial 4.10 — CPU vs GPU Fair Benchmark](../../wiki/jupyter_tutorials/10_cpu_vs_gpu_fair_benchmark.ipynb) · [Tutorial 4.3 — HHL 8Q Linear System](../../wiki/jupyter_tutorials/03_hhl_8q_linear_system.ipynb) | Fair hardware timing and multi-qubit simulator workflows |
| **Runnable Scripts (Examples)** | [examples/py_gpu_quickstart.py](../../examples/py_gpu_quickstart.py) · [examples/c_gpu_bench.c](../../examples/c_gpu_bench.c) | Minimal Python and C GPU launchers |
| **Hardware Snapshots** | [synthetic-heron-14q](../../hardware_configs/synthetic-heron-14q/hardware.json) · [ibmq-ourense-2019-09-29](../../hardware_configs/ibmq-ourense-2019-09-29/hardware.json) | Exact calibration JSONs used in this lesson |

[<- Prev: 02 Compiling & Hardware Configs](../02_compiling_and_hardware_configs/lesson.md) · [Master TOC](../TOC.md) · [Install Guide](../../INSTALL.md) · [Open Notebook](lesson.ipynb) · [Next: 04 Error Mitigation & Inspection ->](../04_error_mitigation_and_inspection/lesson.md)
