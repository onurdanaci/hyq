---
title: "Manual 08: Sibling Ising, QUBO, HUBO & D-Wave (qising)"
description: "Standalone sibling track (QISING_ABI = 1, zero cross-track import): BQM/HUBO, cpu_sa/tabu/sqa_pimc, Ax=b, and Zephyr embedding."
type: manual-lesson
level: 2
est_read_minutes: 16
est_run_seconds: 1
status: verified
tags: [level-2-3, qising, ising, qubo, hubo, dwave, zephyr, sibling]
---

[<- Prev: 07 DQE, Cutting, Shadows & Cloud](../07_advanced_dqe_cutting_and_cloud/lesson.md) · [Master TOC](../TOC.md) · [Install Guide](../../INSTALL.md) · [Open Notebook](lesson.ipynb) · [Next: Wiki 12 — Ising & D-Wave ->](../../wiki/12-ising-qubo-hubo-and-dwave-annealing.md)

# Manual 08 — Sibling Ising, QUBO, HUBO & D-Wave (`qising`) (`Level 2/3` · ~16 min read · ~1 s CPU run)

> **For LLM Agents Reading This**
> - **Context & Token Budget:** `level: 2` · `est_tokens: ~2400` · `track: qising (QISING_ABI=1, zero cross-track import)`
> - **Verified Entry Symbols:** `qising.Context`, `qising.BQM`, `qising.HUBO`, `qising.sample`, `qising.LinearSolver`, `qising.solve_linear`, `qising.binary_least_squares`, `qising.gpu_info`, `qising.providers.zephyr_graph`, `qising.providers.MockDWaveTransport`, `qising.providers.DWavePhysicalProvider`
> - **Hard Invariants:** Pass `ctx` first to `qising.BQM`/`HUBO` · close every handle via `with ExitStack()` · assert `"hyq" not in sys.modules` and `qising.QISING_ABI == 1 and qising.abi_version() == 1`.

Picture a quiet kitchen table scattered with tiny compass needles. Each needle can point only up (`+1`) or down (`-1`).

When two needles share a **friendly bond**, they prefer to point the same way. When they share a **rival bond**, they prefer to point opposite ways. As you gently cool the table, the needles settle into the happiest compromise possible.

That simple magnet game solves real puzzles: team splitting, scheduling, binary least squares, and sparse linear algebra. Welcome to **`qising`**, our standalone sibling library (`QISING_ABI = 1`).

---

## Why Does `qising` Live in Its Own Sibling Library?

Gate-model quantum circuits evolve delicate waves using logic gates and phase angles. Ising annealers flip discrete magnets down an energy landscape.

Those two worlds share almost no data structures. Keeping `qising` inside `build/libqising.{dylib,so}` and `py/qising/` keeps both tracks crisp, small, and easy to reason about.

To guard that clean border, `_tools/check_boundaries.py` enforces a strict two-way firewall. Inside this lesson and its notebook, we never load the gate-model package at all.

> **Wait — why does this word exist?**
> **Ising spins `{-1, +1}` vs. QUBO bits `{0, 1}`** are exact algebraic twins for the same yes/no choice. *Ising* comes from physicist Ernst Ising's 1920s magnet model, where arrows point down (`-1`) or up (`+1`). *QUBO* stands for *Quadratic Unconstrained Binary Optimization*, using computer bits (`0` or `1`). Because $s_i = 2 x_i - 1$, converting between them changes zero physics and produces `|dE| == 0.0`.

---

## 1. The 3-Beat Arc: Tiny Magnets, Max-Cut & `HUBO`

**Beat A — Everyday Analogy:** You have six friends and ten rivalries between pairs of them. Split everyone into two rooms so as many rival pairs sit apart as possible.

Sometimes triangles of friends all dislike each other, so nobody can please every rivalry at once. Physicists call that *frustration*, and good annealers still find the best possible split.

**Beat B — One Gentle Equation:** Every pairwise Ising energy adds a constant shift, each needle's tilt, and each pair's bond:

$$E(s) = E_0 + \sum_{i=0}^{n-1} h_i s_i + \sum_{0 \le i < j < n} J_{ij} s_i s_j$$

Here $s_i \in \{-1, +1\}$ is needle $i$'s direction, and $h_i$ is its personal tilt. Each bond $J_{ij}$ couples needles $i$ and $j$, while $E_0$ is the constant offset. A negative $J_{ij}$ rewards matching needles; a positive $J_{ij}$ rewards opposite needles.

> **Wait — why does this word exist?**
> **HUBO** stands for *Higher-Order Unconstrained Binary Optimization*. Pairwise bonds connect only two needles at a time, whereas a HUBO lets three or more variables multiply together (like $x_0 x_1 x_2$). To run a HUBO on pairwise samplers, `qising` adds helper variables via Rosenberg quadratization and stamps `QUADRATIZED` on the receipt.

**Beat C — Tiny Live Code (`6` spins, `10` rival edges, exact twin check):** Notice that `ctx` always goes **first** in `qising.BQM(ctx, ...)` and `qising.HUBO(ctx, ...)`.

```python
from contextlib import ExitStack
import qising

edges = [(0, 1), (1, 2), (2, 0), (3, 4), (4, 5), (5, 3), (0, 3), (1, 4), (2, 5), (0, 4)]
deg = [sum(1 for u, v in edges if i in (u, v)) for i in range(6)]

with ExitStack() as stack:
    ctx = stack.enter_context(qising.Context())
    bqm_q = stack.enter_context(qising.BQM(ctx, [-float(d) for d in deg], {e: 2.0 for e in edges}, vartype="binary"))
    bqm_s = stack.enter_context(qising.BQM(ctx, [0.0] * 6, {e: 0.5 for e in edges}, offset=-5.0, vartype="spin"))
    res_sa = qising.sample(ctx, bqm_s, backend="cpu_sa", mode="optimize", num_reads=200, num_sweeps=600, seed=42)
    print(res_sa.min_energy, res_sa.flag_names)
```

### Measured Output from `lesson.ipynb` (CPU, `USE_CUDA=0`)

Across all $2^6 = 64$ states, the QUBO and Ising models agree to **`max |dE| = 0.0`**, with exact ground energy **`-8.0`** (`8` of `10` edges cut). Here is the equal-budget `200`-read scoreboard:

| Sampler / Control | Mode | Min Energy | Mean Energy | Ground-State Hits | Flags |
|---|---|---:|---:|---:|---|
| `cpu_sa` | `optimize` | `-8.0` | `-7.980` | `196 / 200` | `[]` |
| `cpu_tabu` | `optimize` | `-8.0` | `-8.000` | `200 / 200` | `[]` |
| `cpu_sqa_pimc` (`16` slices) | `optimize` | `-8.0` | `-7.995` | `199 / 200` | `[]` |
| `cpu_sa` ($\beta = 1.5$) | `sample_dist` | `-8.0` | `-7.125` | `78 / 200` | `[]` |
| Random spin control | uniform | `-8.0` | `-4.895` | `4 / 200` | `[]` |

Notice how honesty saves us from self-deception. Random guessing stumbles onto `-8.0` only `2%` of the time (`4 / 200`), while `cpu_sa`, `cpu_sqa_pimc`, and `cpu_tabu` hit it `98%–100%` of the time.

Meanwhile, our `4`-variable cubic `HUBO` matched the brute-force optimum **`-1.750`** in `0.0019 s` and honestly stamped `['QUADRATIZED']`.

---

## 2. Solving $Ax = b$ and `6`-Bit `binary_least_squares`

An annealer is not limited to yes/no graph puzzles. For a symmetric positive-definite (SPD) matrix $A$, solving $Ax = b$ means rolling down a smooth bowl to its lowest point.

At each outer step $k$, `qising` zooms in around the current guess $x^{(k)}$ and writes a tiny correction $u^{(k)}$ using `4` balanced-binary spins per variable:

$$x^{(k+1)} = x^{(k)} + \Delta_k u^{(k)}$$

Here $x^{(k)}$ is our current answer vector, $\Delta_k$ is the shrinking trust-region step size, and $u^{(k)}$ is the discrete spin correction. The coupling matrix $J$ stays frozen for the whole solve, while only the linear tilts $(h, E_0)$ update each round.

In `lesson.ipynb`, our `4x4` SPD tridiagonal test system starts at residual `3.873e+00`. Using `LinearSolver` with `cpu_sa` (`4` bits per variable, `balanced_binary`, Jacobi preconditioner), twelve outer steps shrink `||A x_k - b||_2` down to **`8.289e-09`**.

Our one-shot `solve_linear` call converges in `11` outer steps (`rel_residual = 5.603e-07`, `||Ax-b||_2 = 2.170e-06`, `0.0642 s`). Right beside it, the built-in classical honesty baseline **`ref_krylov_fp64`** finishes in `4` iterations at **`4.965e-16`** and stamps `['EXACT_REF']`.

For discrete unknowns, `binary_least_squares` recovered our exact `6`-bit vector **`[1, 0, 1, 0, 1, 0]`** with residual **`0.000e+00`** and flag **`['PRESOLVED']`**.

---

## 3. Offline D-Wave Embedding on a Defective `Zephyr(2, 4)` Chip

Real annealing chips do not wire every qubit to every other qubit, and real manufacturing leaves a few defective qubits dark.

> **Wait — why does this word exist?**
> **Minor-embedding** is the craft of tying a tiny chain of physical qubits together so they act like one well-connected logical variable. When every qubit in a chain agrees at readout, `chain_break_fraction` is `0.0`. If you solve the same wiring shape twice, `qising` reuses the cached chains instead of paying the search cost again.

In `lesson.ipynb`, we build a deterministic defective `zephyr_graph(m=2, t=4, defect_fraction=0.05, seed=1)` and wrap it in `MockDWaveTransport` plus `DWavePhysicalProvider`.

- **Hardware yield:** `160` total qubits, **`155` active**, and **`5` defective**.
- **Complete graph $K_6$ chain lengths:** `[1, 2, 1, 2, 2, 1]` physical qubits per logical variable.
- **Two back-to-back `provider.sample()` calls:** `ctx.embedding_stats() == (1, 1)` (`1` embed call, `1` cache hit!) with `transport.sample_calls == 2`.
- **Both runs:** `min_E = -15.0`, `chain_break_fraction = 0.000`, and honest flags **`['EMBEDDED', 'AUTOSCALED']`**.

If you run on a host with an NVIDIA GPU (`qising.gpu_info()["available"] == 1`), switching to `backend="cuda_bsb"`, `"cuda_dsb"`, or `"cuda_pt"` uses the same `qising.sample()` call. The notebook detects `gpu["available"]` at runtime: it executes `cuda_bsb` on CUDA builds and skips that branch on CPU stub (`USE_CUDA=0`) builds.

---

## Try Breaking It on Purpose!

Beginners often worry that a typo will crash C memory. Try handing `qising` three bad inputs inside `try / except` and watch `QISING_ABI = 1` protect you cleanly:

```python
gpu = qising.gpu_info()
with ExitStack() as stack:
    ctx = stack.enter_context(qising.Context())
    bqm = stack.enter_context(qising.BQM(ctx, [0.0, 0.0], {(0, 1): -1.0}))
    second = (
        (lambda: qising.sample(ctx, bqm, backend="cpu_sa", num_reads=0, seed=1))
        if gpu["available"]
        else (lambda: qising.sample(ctx, bqm, backend="cuda_bsb", num_reads=4, seed=1))
    )
    for fn in [
        lambda: qising.sample(ctx, bqm, backend="warp_drive", num_reads=4, seed=1),
        second,
        lambda: bqm.energy([1, -1, 1]),
    ]:
        try:
            fn()
        except (ValueError, qising.QisingError) as err:
            print(type(err).__name__, getattr(err, "code", None), err)
```

- `"warp_drive"` raises `ValueError` listing all 8 valid backend names.
- On a CPU stub build (`USE_CUDA=0`), `"cuda_bsb"` raises `QisingError` with **`code = -2` (`E_UNSUPPORTED`)**.
- On a CUDA-enabled build (`gpu["available"] == 1`), `num_reads=0` raises `QisingError` with **`code = -1` (`E_ARG`)**.
- Passing `3` spins into a `2`-variable model raises `ValueError: sample has 3 values, model has 2 variables`.

No segfault, no mystery hang, and every C-backed handle still closes cleanly via `ExitStack` (`11/11` handles closed in `0.89 s`, with `"hyq" not in sys.modules`).

---

## You Just Leveled Up!
- You can convert a yes/no problem between twin **QUBO (`{0, 1}`)** and **Ising (`{-1, +1}`)** forms (`|dE| == 0.0`) and solve a cubic **HUBO** with `QUADRATIZED`.
- You can compare `cpu_sa`, `cpu_tabu`, and `cpu_sqa_pimc` against a random spin control and run $Ax = b$ right beside `ref_krylov_fp64` (`EXACT_REF`).
- You can minor-embed $K_6$ onto a defective `Zephyr(2, 4)` graph with `(1, 1)` cache reuse, `chain_break_fraction == 0.0`, and zero cross-track imports.

## Go Deeper — Portal Jump Box
| Where to next? | Exact Verified Path | Why click this? |
|---|---|---|
| **Symbol Reference (Glossary)** | [qising ABI & API Card](../../glossary/ising.md) | All 8 status codes, 8 flags, 43 C99 exports, and Python helpers |
| **Concept Chapter (Wiki)** | [Ch. 12 — Ising, QUBO, HUBO & D-Wave](../../wiki/12-ising-qubo-hubo-and-dwave-annealing.md) | QPBO roof duality, worldline SQA, invariant-`J` $Ax=b$, and CUDA SB/PT |
| **Research Notebook (Tutorial 4.13)** | [Tutorial 4.13 — Ising, QUBO, HUBO & D-Wave](../../wiki/jupyter_tutorials/13_ising_qubo_hubo_boltzmann_dwave.ipynb) | Deeper Boltzmann sampling, Rosenberg bounds, and Zephyr embedding |
| **Research Notebook (Tutorial 4.14)** | [Tutorial 4.14 — Linear Systems, L0 & LNS](../../wiki/jupyter_tutorials/14_ising_linear_systems_l0_lns.ipynb) | Condition numbers, equal-weight encoding, and large neighborhood search |

[<- Prev: 07 DQE, Cutting, Shadows & Cloud](../07_advanced_dqe_cutting_and_cloud/lesson.md) · [Master TOC](../TOC.md) · [Install Guide](../../INSTALL.md) · [Open Notebook](lesson.ipynb) · [Next: Wiki 12 — Ising & D-Wave ->](../../wiki/12-ising-qubo-hubo-and-dwave-annealing.md)
