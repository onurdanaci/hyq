---
title: "Manual 00: Install, Environment Doctor & First Handshake"
description: "Confirm a healthy machine with hyq_doctor.py and run a 2-line Python handshake against libhyq."
type: manual-lesson
status: verified
level: 0
est_time: "8 min read, 2 s run"
est_read_minutes: 8
est_run_seconds: 2
tags: [level-0, beginner, install, doctor, handshake]
---

[<- Prev: INSTALL.md](../../INSTALL.md) · [Master TOC](../TOC.md) · [Install Guide](../../INSTALL.md) · [Open Notebook](lesson.ipynb) · [Next: 01 Qubits, Gates & First Circuit ->](../01_qubits_gates_and_first_circuit/lesson.md)

# Manual 00 — Install, Environment Doctor & First Handshake (`Level 0` · ~8 min read · ~2 s CPU run)

> **For LLM Agents Reading This**
> - **Context & Token Budget:** `level: 0` · `est_tokens: ~1600` · `track: hyq (HYQ_ABI=3)`
> - **Verified Entry Symbols:** `hyq.HYQ_ABI`, `hyq._abi.LIB_ABI`, `hyq.Circuit`, `hyq.Observable`, `hyq.NoiselessSim`, `hyq.gpu_available`, `hyq.gpu_info`, `hyq.report.FLAG_NAMES`
> - **Hard Invariants:** Close `NoiselessSim` via `with ExitStack()` · decode `flag_names` & check `qpu_equivalent` · assert `"qising" not in sys.modules`.

Welcome! Grab a warm cup of tea and settle in.

Right after the Big Bang, the universe was a hot soup of particles obeying quantum rules. Today, real quantum chips sit colder than outer space inside golden chandeliers. Before touching real hardware, we want a trustworthy cockpit on our own laptop.

If you have never built a C library before, take a deep breath. Nothing in this first lesson asks you to write C code or memorize jargon. We will check your machine and say hello to `hyq` in under two minutes.

---

## 1. What Is `hyq`? (The Espresso Machine Picture)

Picture a cozy neighborhood espresso machine. Inside sits a solid brass boiler that heats water fast and keeps exact pressure. On the front sit a few friendly buttons that anyone can press with confidence.

`hyq` works the exact same way. The fast C99 and C++17 engine (`build/libhyq.dylib` on macOS or `.so` on Linux) is the brass boiler. The Python package (`py/hyq`) is the friendly front panel built on Python's built-in `ctypes` bridge.

> **Wait — why does this word exist?**
> *ABI* stands for *Application Binary Interface*. Think of it as the exact plug shape between C and Python. When both sides agree on `HYQ_ABI = 3`, every byte crosses the wire safely.

> **Wait — why does this word exist?**
> *stdlib-only* means "using only the tools Python ships with out of the box." Core `hyq` needs zero `pip install` packages to run circuits and pass tests. Plots and notebooks are optional extras you can add whenever you like.

Need to compile `libhyq` for the first time? Jump to [INSTALL.md](../../INSTALL.md) for step-by-step instructions on macOS, Linux CUDA, WSL2 Windows, and no-`sudo` HPC clusters.

| Environment | Honest Verification Badge |
|---|---|
| macOS (`arm64` Apple Silicon) | `[VERIFIED LIVE — macOS arm64, Clang + dylib, HYQ_CUDA=0 stub]` |
| Linux (`x86_64` + NVIDIA CUDA) | `[VERIFIED LIVE — Ubuntu 22.04 + CUDA 12.4 sm_86]` |
| HPC Slurm (DelftBlue) | `[VERIFIED LIVE — DelftBlue Linux x86_64, no-sudo, 3900M/CPU]` |
| Windows (WSL2 & native notes) | `[BUILD-SPEC ONLY — UNTESTED ON REAL WINDOWS]` |

---

## 2. Your Pre-Flight Checklist (`_tools/hyq_doctor.py`)

Airline pilots never take off without running a calm checklist first. Our workspace ships a friendly diagnostic script called `_tools/hyq_doctor.py`. It uses only the Python standard library and writes zero files to your repository.

It runs twelve checks (`C01`–`C12`) covering your OS, Python, compiler, environment variables, `libhyq`, `libqising`, hardware configs, optional packages, GPU status, and disk space. Even better, it probes `libhyq` and sibling `libqising` in separate isolated Python child processes. That way, a broken library shows up as a polite report instead of crashing your check.

Run it from the repository root like this:

```sh
python3 _tools/hyq_doctor.py --skip-gpu
```

Want machine-readable output for a script or notebook? Add `--json`:

```sh
python3 _tools/hyq_doctor.py --json --skip-gpu
```

On Apple Silicon macOS, you will usually see `10` checks pass, `1` friendly warning, and `1` skip (`C10_cuda_gpu` under `--skip-gpu`). That warning (`C03_c_toolchain`) only means Apple's built-in `clang` turns off OpenMP threading. Single-threaded builds work great for learning and small circuits!

Notice that `C08_libqising_abi` checks the sibling Ising/QUBO track (`QISING_ABI = 1`). The two tracks stay completely separate by design. In lessons `00` through `07`, we keep `qising` out of memory entirely.

---

## 3. Three-Beat Handshake: Analogy -> Gentle Equation -> Live Code

### Beat A — Analogy: A Paired Coin Flip

Imagine two magic coins that always agree whenever someone catches them. Half the time both land heads (`00`). Half the time both land tails (`11`).

They never land head-tail (`01`) or tail-head (`10`). Physicists call this twin state a **Bell pair**. It makes the perfect "hello world" handshake for checking a quantum simulator.

### Beat B — One Gentle Equation: Probabilities Always Add to 100%

Whenever we measure two qubits, there are four possible bitstrings: `00`, `01`, `10`, and `11`. Their probabilities must always add up to one:

$$P(00) + P(01) + P(10) + P(11) = 1$$

Here, each $P(b_1 b_0)$ is the fraction of runs that land on bitstring $b_1 b_0$. For our ideal Bell pair, $P(00) = 0.5$, $P(11) = 0.5$, and both $P(01)$ and $P(10)$ equal $0$.

### Beat C — Tiny Live Code

Let us check `HYQ_ABI` and the live library-reported `LIB_ABI`, then run our 2-qubit Bell handshake. We wrap `NoiselessSim` in `contextlib.ExitStack` so Python closes the C handle automatically when we finish.

```python
import sys
from contextlib import ExitStack
import hyq
from hyq import _abi

assert hyq.HYQ_ABI == 3 and _abi.LIB_ABI == 3
print("GPU ready:", hyq.gpu_available(), "|", hyq.gpu_info())

c = hyq.Circuit(2, 0).h(0).cx(0, 1)
zz = hyq.Observable([("ZZ", 1.0)])
xx = hyq.Observable([("XX", 1.0)])
p00 = hyq.Observable([("II", 0.25), ("ZI", 0.25), ("IZ", 0.25), ("ZZ", 0.25)])

with ExitStack() as stack:
    sim = stack.enter_context(hyq.NoiselessSim(seed=7))
    means, _, flags, cost_avg = sim.eval_averages(c, [zz, xx, p00], shots=0)
    counts, cflags, cost_cnt = sim.eval_counts(c, shots=512)

names = lambda f: [name for bit, name in hyq.report.FLAG_NAMES.items() if f & bit]
qpu_eq = lambda f: not bool(f & (_abi.HYQ_FLAG_EXACT | _abi.HYQ_FLAG_SYNTHETIC_SHOTS))

print(f"Exact <ZZ>={means[0]:.3f}, <XX>={means[1]:.3f}, P(00)={means[2]:.3f}")
print(f"Exact flags={names(flags)}, qpu_equivalent={qpu_eq(flags)}, cost={cost_avg}")
print(f"512-shot counts={counts}, flags={names(cflags)}, qpu_equivalent={qpu_eq(cflags)}, cost={cost_cnt}")

assert sim.closed is True
assert "qising" not in sys.modules
```

Look closely at the two **honesty receipts** printed at the end:

- When `shots=0`, `hyq` computes the exact math shortcut and stamps `['EXACT', 'NOISELESS']`. That sets `qpu_equivalent=False` because no real quantum chip can skip sampling.
- When `shots=512`, `hyq` samples real random bitstrings and stamps `['NOISELESS']`. That sets `qpu_equivalent=True` for an ideal noiseless sampling protocol!

Open [lesson.ipynb](lesson.ipynb) to run this live and see the doctor duration dashboard alongside the `00`/`11` histogram.

---

## 4. Try Breaking It on Purpose!

Beginners often worry that a tiny typo will crash C or corrupt memory. Let us intentionally misuse a simulator handle after closing it and watch `hyq` catch us gently:

```python
import hyq

c = hyq.Circuit(2, 0).h(0).cx(0, 1)
sim = hyq.NoiselessSim(seed=7)
sim.close()

try:
    sim.eval_counts(c, shots=16)
except ValueError as err:
    print("Caught safely:", type(err).__name__, "->", err)
```

Expected output:

```text
Caught safely: ValueError -> hyq_sim_noiseless_new is closed
```

No crash, no cryptic memory dump, no scary segfault. `hyq`'s `Handle` guard tracks closed state in Python and raises a clear `ValueError` before touching C memory. Using `with ExitStack()` guarantees your handles close in the right order every single time.

---

## You Just Leveled Up!

- You ran `_tools/hyq_doctor.py` and read your machine's twelve health checks without installing extra packages.
- You verified live `HYQ_ABI == 3` and `LIB_ABI == 3`, ran a 2-qubit Bell handshake, and read `flag_names`, `qpu_equivalent`, and `Cost`.
- You closed every C-backed handle safely with `ExitStack`, confirmed `"qising" not in sys.modules`, and watched a closed-handle guard stop a bug cleanly.

Next up: step into [Manual 01 — Qubits, Gates & First Circuit](../01_qubits_gates_and_first_circuit/lesson.md) to draw circuits and play with quantum interference!

---

## Go Deeper — Portal Jump Box

| Where to next? | Exact Verified Path | Why click this? |
|---|---|---|
| **Symbol Reference (Glossary)** | [ABI Types](../../glossary/abi-types.md) · [Python API](../../glossary/python-api.md) | Frozen status codes, flags, `Handle`, and `NoiselessSim` methods |
| **Concept Chapter (Wiki)** | [Ch. 01 — Architecture & ABI](../../wiki/01-architecture-and-abi.md) · [Ch. 07 — Honesty & Reproducibility](../../wiki/07-honesty-and-reproducibility.md) | How the C99 firewall and `qpu_equivalent` flags protect your science |
| **Research Notebook (Tutorial)** | [Tutorial 4.10 — CPU vs GPU Fair Benchmark](../../wiki/jupyter_tutorials/10_cpu_vs_gpu_fair_benchmark.ipynb) | See when CPU shines and when CUDA GPU acceleration takes over |
| **Runnable Script (Examples)** | [examples/py_quickstart.py](../../examples/py_quickstart.py) · [examples/py_gpu_quickstart.py](../../examples/py_gpu_quickstart.py) | Minimal terminal-ready scripts for CPU and optional NVIDIA GPU |

[<- Prev: INSTALL.md](../../INSTALL.md) · [Master TOC](../TOC.md) · [Install Guide](../../INSTALL.md) · [Open Notebook](lesson.ipynb) · [Next: 01 Qubits, Gates & First Circuit ->](../01_qubits_gates_and_first_circuit/lesson.md)
