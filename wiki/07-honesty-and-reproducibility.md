# 07 — Honesty & Reproducibility

In quantum algorithm research, it is remarkably easy to fool yourself: a silent classical shortcut, a fixed random seed, or an unbilled circuit count can make a noisy quantum method look far better than it really is. `hyq` turns scientific honesty into **enforced ABI invariants** ([honesty-rules.md](../_shared/honesty-rules.md)).

## 1. Honesty Rule #1: Label Every Shortcut via `hyq_result.flags`

Every `hyq_result` returned by a backend carries a 32-bit `flags` bitmask ([core.h](../include/hyq/core.h)). And `hyq_report.flags` is the **bitwise OR** of every reply consumed during the run—so a single shortcut anywhere in a run permanently marks the final report.

| Flag | Bit | Meaning | QPU-equivalent? |
|---|---|---|---|
| `HYQ_FLAG_EXACT` | `1u << 0` | Exact statevector or `shots == 0` direct $\langle H \rangle$ inner product | **No** |
| `HYQ_FLAG_NOISELESS` | `1u << 1` | Simulated without device noise | Yes (if sampled with real shots; ideal noiseless device, not hardware-noisy) |
| `HYQ_FLAG_MITIGATED` | `1u << 2` | ZNE or readout mitigation applied | Yes (if no `EXACT`/`SYNTHETIC_SHOTS`) |
| `HYQ_FLAG_SYNTHETIC_SHOTS` | `1u << 3` | Moments computed analytically + Gaussian/multinomial noise draw | **No** |
| `HYQ_FLAG_ZNE_FALLBACK` | `1u << 4` | `EXPONENTIAL` / `EXP_ASYMPTOTIC` fell back to linear weights | Yes, with degraded model |

A report carrying `HYQ_FLAG_EXACT` or `HYQ_FLAG_SYNTHETIC_SHOTS` must **never** be presented as QPU-equivalent bitstring sampling. The exact ABI/Python predicate is:

```c
qpu_equivalent = !(flags & (HYQ_FLAG_EXACT | HYQ_FLAG_SYNTHETIC_SHOTS));
```

This distinguishes a *QPU-equivalent sampling protocol* (`qpu_equivalent == 1`, including real-shot noiseless simulations) from a *hardware-noisy simulation* (`!(flags & HYQ_FLAG_NOISELESS)`).

```mermaid
flowchart TD
    F["hyq_report.flags (bitwise OR)"] --> Q{"EXACT or SYNTHETIC_SHOTS set?"}
    Q -- "Yes" --> NO["qpu_equivalent = 0 (must label shortcut)"]
    Q -- "No" --> N{"NOISELESS set?"}
    N -- "Yes" --> IDEAL["qpu_equivalent = 1 (ideal noiseless shots)"]
    N -- "No" --> HW["qpu_equivalent = 1 (hardware-noisy shots)"]
```

## 2. Equal-Budget Classical Controls

Before claiming a quantum algorithm "converged" or "beat noise," you must compare it against an equal-budget classical control ([honesty-rules.md](../_shared/honesty-rules.md)):

| Algorithm | Mandatory Equal-Budget Control |
|---|---|
| `VQE` & `VQLS` | Untrained random parameter vector at the exact same shot/circuit budget |
| `SKQD` | Equal number of random bitstrings obeying identical `(mask, popcount)` symmetries, plus reference determinant |
| `RT-QKLS` | Random subspace projection of equal dimension $K$, plus exact classical Krylov reference |
| `HHL` | Exact classical $A^{-1}b / \|A^{-1}b\|$ fidelity comparison + post-selection survival probability |
| `QKernel` | Classical RBF / linear kernel SVM & KRR on the exact same train/test split |
| `QAOA` | Uniform random bitstrings, `p = 0` / random-angle circuit baseline, and 1-flip greedy local search |

Two real bugs proved why this rule is non-negotiable:
- **Trap #2 (`VQLS`):** Classical history mixing of old trial vectors let *random* circuits solve $Ax = b$ ([Trap #2](../_shared/traps.md)).
- **Trap #17 (`SKQD`):** Adding 2% readout bit-flips dropped `LiH` error from `0.50` to `0.08 mHa` only because random flips accidentally populated neighboring determinants in a tiny 225-state sector ([Trap #17](../_shared/traps.md)).

### Other Accounting Rules
- **`problem_size` vs. `quantum_size`:** Optional classical pre-reduction (active-space freezing, block deflation, zero-row stripping) is off by default and must be reported transparently in `hyq_report`.
- **Full cost accounting (`hyq_cost`):** Every circuit, shot, and 2Q gate spent on parameter-shift gradients, ZNE folds (`1 + 3 + 5 = 9x` gate depth), twirl realizations, and readout calibration counts toward `hyq_budget` and `hyq_cost`.
- **Zero answer-tuning:** Initial angles, damping schedules, SVD cutoffs, and padding scales must never read the known ground-state energy or linear-system solution.

## 3. Keyed Stateless RNG vs. Fixed-Seed Overfitting (Trap #8)

Never advance a single mutable global PRNG across OpenMP threads, batch items, or optimizer iterations.

- **If you reuse a fixed seed on every optimizer step,** shot noise becomes a frozen deterministic landscape—and `COBYLA` or `CMA-ES` will happily **overfit the random noise** instead of minimizing the true energy ([Trap #8](../_shared/traps.md)).
- **The `hyq` rule ([abi-rules.md](../_shared/abi-rules.md)):** Derive per-item randomness statelessly via SplitMix64 / Philox hashing of:
  $$\text{hash}(\text{run\_seed},\; \text{request\_id},\; \text{item\_index},\; \text{shot\_or\_twirl\_index})$$

Consequences:
1. Results are **invariant** to OpenMP thread count and batch splitting.
2. Driving the library from C (`hyq_run`) vs. Python (`ctypes`) yields **bitwise identical** results.
3. Different optimizer steps always receive independent, reproducible shot noise.

```text
  Keyed SplitMix64 RNG tree (vs. Trap #8 fixed seed):
  run_seed
   ├─ (req_id=0, item=0) ─┬─ draw 0 → independent shots
   │                      └─ draw 1 → independent shots
   └─ (req_id=1, item=0) ─── draw 0 → fresh noise (prevents COBYLA/CMA-ES overfit)
```

> **ASLR reproducibility trap ([Trap #49](../_shared/traps.md)):** Because `NoisySim` keys Pauli-twirl realizations on `circuit->id`, mixing a raw heap pointer `(uintptr_t)self` into `hyq_circuit.id` leaks OS ASLR addresses into twirl trajectories across subprocess runs. Content-hash `seed`, dimensions, and every scrubbed `hyq_op` field (with `-0.0` canonicalized to `+0.0`) without raw pointer values.

## 4. Crash-Safe Record / Replay Logs

Running expensive noisy simulations or real QPU jobs is vulnerable to walltime limits and network hiccups. [core.h](../include/hyq/core.h) provides two composable `hyq_backend` wrappers:

- **`hyq_record_new(inner, log_path)`:** Transparently executes every `hyq_request` on `inner` while recording requests and replies to `log_path`.
- **`hyq_replay_new(log_path, fallback_inner)`:** Replays recorded replies from `log_path` deterministically for zero-cost post-processing, auditing, and regression checks; if `fallback_inner` is provided, unrecorded requests can execute on it.

Because `hyq_record_new` opens `log_path` with `"w"` (truncating any existing log file), never point it directly at the log you are resuming from. Instead, record to `log + ".part"` via `Record(Replay(log, fallback=live), log + ".part")` and atomically promote via `promote_log(log + ".part", log)` after closing.

```mermaid
flowchart LR
    OLD["existing log"] --> REP["Replay(log, fallback=live)"]
    REP --> REC["Record(..., log + '.part')"]
    REC --> PRO["promote_log(log + '.part', log)"]
```

```python
part = f"{log_path}.part"
with hyq.Replay(log_path, fallback=live_sim) as rep, hyq.Record(rep, part) as rec:
    report = hyq.run(alg, rec)
hyq.promote_log(part, log_path)
```

Remember [Trap #20](../_shared/traps.md): when `hyq_result.status < 0`, payload pointers may be `NULL`, so `record` and `replay` always check `status >= 0` before touching result arrays.

## Further Reading

- Previous: [06 — Optimizers & Hybrid Algorithms](06-optimizers-and-algorithms.md)
- Next: [Jupyter Tutorials (`4.1`–`4.8`)](jupyter_tutorials/CONTEXT.md)
- Primary specs: [honesty-rules.md](../_shared/honesty-rules.md), [abi-rules.md](../_shared/abi-rules.md), [core.h](../include/hyq/core.h), [traps.md](../_shared/traps.md)
