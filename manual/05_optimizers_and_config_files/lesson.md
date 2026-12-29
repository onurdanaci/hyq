---
title: "Manual 05: Optimizers & Reproducible Config Files"
description: "Compare SPSA, COBYLA, CMAES, Adam/L-BFGS + PSR, RotosolveOpt, and QNSPSA with reusable JSON configs under equal circuit budgets."
type: manual-lesson
level: 2
est_read_minutes: 15
est_run_seconds: 1
status: verified
tags: [level-2, optimizers, psr, spsa, cobyla, cmaes, rotosolve, qnspsa, config, trap-52]
---

[<- Prev: 04 Error Mitigation & Inspection](../04_error_mitigation_and_inspection/lesson.md) · [Master TOC](../TOC.md) · [Install Guide](../../INSTALL.md) · [Open Notebook](lesson.ipynb) · [Next: 06 Your First Algorithms ->](../06_your_first_algorithms/lesson.md)

# Manual 05 — Optimizers & Reproducible Config Files (`Level 2` · ~15 min read · ~0.6 s CPU run)

> **For LLM Agents Reading This**
> - **Context & Token Budget:** `level: 2` · `est_tokens: ~2400` · `track: hyq (HYQ_ABI=3)`
> - **Verified Entry Symbols:** `hyq.SPSA`, `hyq.COBYLA`, `hyq.CMAES`, `hyq.VQE`, `hyq.optimizers.Adam`, `hyq.optimizers.LBFGS`, `hyq.optimizers.PSROpt`, `hyq.optimizers.RotosolveOpt`, `hyq.optimizers.FDGradOpt`, `hyq.optimizers.QNSPSA`, `hyq.optimizers.inspect_param_spectrum`, `hyq.optimizers.eval_psr_gradient`
> - **Hard Invariants:** Close every C-backed handle via `with ExitStack()` · audit `flag_names`, `qpu_equivalent`, and `cost.circuits` · assert `"qising" not in sys.modules`.

Suppose you are hiking in a foggy mountain park, blindfolded, trying to find the lowest valley floor. You cannot see the whole map. You can only tap the ground near your boots and decide where to step next.

Training a variational quantum circuit feels just like that hike. Every circuit angle is a direction you can walk, and the measured energy is your elevation. This lesson teaches you how to pick the right walking stick and save every setting inside a clean JSON config file.

---

## 1. Three Ways to Walk Down a Foggy Hill

`hyq` gives you three families of hill-climbers. Each family makes a different tradeoff between circuit cost, accuracy, and noise tolerance.

```mermaid
flowchart LR
    CFG["JSON config dict (seed, shots, kind)"] --> FAC["build_algorithm_from_config()"]
    FAC --> DF["Derivative-Free (COBYLA, CMAES, Powell, NelderMead)"]
    FAC --> ST["Stochastic O(1) (SPSA, SPSA2, QNSPSA)"]
    FAC --> QW["Quantum-Aware (PSROpt + Adam/LBFGS, RotosolveOpt)"]
```

### Family A — Walking-Stick Search (`COBYLA`, `CMAES`, `Powell`, `NelderMead`)

These optimizers tap several points around your current spot and walk downhill. They never ask for a slope formula. On smooth, quiet hills they work very well, though heavy shot noise can rattle their local guesses.

- **`COBYLA`** builds a small moving triangle-like simplex and trusts a local straight-line tilt. It shines on smooth low-noise landscapes with modest parameter counts (watch [Trap #36](../../_shared/traps.md) above `16` knobs).
- **`CMAES`** throws a small cloud of test points, keeps the winners, and reshapes the cloud toward promising valleys. It handles bumpy, multi-valley landscapes well when you can afford larger batches.

### Family B — Two-Tap Blindfolded Probing (`SPSA`, `SPSA2`, `QNSPSA`)

Imagine having `100` knobs instead of `7`. Tapping each knob one by one takes forever. `SPSA` (Simultaneous Perturbation Stochastic Approximation) takes a clever shortcut: it nudges **every** knob at once along two opposite random directions.

That costs only **`2` energy evaluations per step**, whether you have `4` knobs or `400`! That constant $O(1)$ cost makes `SPSA` a favorite under finite shot noise.

- **`SPSA2`** (`hyq.optimizers.SPSA2`) spends `4` points per step to estimate rough bowl curvature.
- **`QNSPSA`** (`hyq.optimizers.QNSPSA`) spends `2` energy points plus `4` overlap circuits per step to estimate Hilbert-space geometry in $O(1)$ circuits.

> **Honest Phase 15 Check (`r025b` Gate 4):**
> `QN-SPSA` beats *default-gain* `1-SPSA` on multi-qubit benchmarks, because its curvature estimate steers better per step. However, a **grid-tuned `1-SPSA`** takes `3×` more updates per circuit and can beat or tie `QN-SPSA` at tight budgets. Always compare against a tuned `SPSA` and an untrained start `E(x0)` ([Trap #2](../../_shared/traps.md)).

### Family C — Quantum Sine-Wave Shortcuts (`PSROpt` + `Adam`/`LBFGS`, `RotosolveOpt`)

Here is where quantum circuits beat generic black boxes. A single Pauli rotation gate does not wiggle randomly. It traces a clean, smooth sine wave.

> **Wait — why does finite difference `(E(x+h) - E(x-h)) / 2h` collapse under shot noise?**
> On a real quantum device, every energy estimate carries random coin-flip static (say $\pm 0.02$). Dividing $\pm 0.02$ by a tiny nudge $h = 10^{-4}$ blows that static up by `10,000×`, burying the true slope in garbage!

Instead of nudging by $h = 10^{-4}$, the **parameter-shift rule (PSR)** shifts the angle by a huge quarter-turn ($\pm \pi/2$):

$$\frac{\partial E}{\partial \theta_k} = \frac{1}{2}\left[E\!\left(\theta + \frac{\pi}{2}e_k\right) - E\!\left(\theta - \frac{\pi}{2}e_k\right)\right]$$

In plain English: $E$ is expected energy, $\theta_k$ is knob $k$, and $e_k$ nudges only knob $k$ while leaving all other knobs alone. Because we divide by `2` instead of `0.0001`, shot noise never explodes!

- **`PSROpt`** (`hyq.optimizers.PSROpt`) wraps any gradient optimizer (`Adam`, `AMSGrad`, `SGD`, `LBFGS`) so it drops straight into `VQE`, `QAOA`, `VQD`, or `SSVQE`.
- **`RotosolveOpt`** (`hyq.optimizers.RotosolveOpt`) skips slopes entirely. It samples `3` points along one sine wave and jumps straight to the wave's exact bottom — with zero learning rate to tune!

---

## 2. Clean JSON Config Files & One-Key Swapping

> **Wait — why keep experiment settings in a JSON config dictionary?**
> Hardcoding numbers inside optimizer calls turns comparisons into guesswork fast. Plain JSON text lets you save an experiment recipe, share it cleanly, and swap optimizers by changing one key: `"kind"`.

Here is the minimal config schema used in [lesson.ipynb](lesson.ipynb):

```json
{
  "seed": 7,
  "max_circuits": 180,
  "shots": 0,
  "optimizer": {
    "kind": "lbfgs_psr",
    "params": {
      "max_evals": 12
    }
  }
}
```

A compact factory function reads that dictionary and registers every C-backed handle inside an `ExitStack`:

```python
from contextlib import ExitStack
import hyq
from hyq import optimizers as ho

def build_optimizer_from_config(cfg: dict, circuit, x0: list, stack: ExitStack):
    opt_cfg = cfg["optimizer"]
    kind = opt_cfg["kind"]
    params = dict(opt_cfg.get("params", {}))
    seed = int(cfg["seed"])

    if kind == "spsa":
        opt = hyq.SPSA(x0, seed=seed, **params)
    elif kind == "cobyla":
        opt = hyq.COBYLA(x0, **params)
    elif kind == "cmaes":
        opt = hyq.CMAES(x0, seed=seed, **params)
    elif kind == "rotosolve":
        opt = ho.RotosolveOpt(circuit, x0, **params)
    elif kind == "adam_psr":
        grad = stack.enter_context(ho.Adam(x0, **params))
        opt = ho.PSROpt(circuit, grad, policy="strict")
    elif kind == "lbfgs_psr":
        grad = stack.enter_context(ho.LBFGS(x0, **params))
        opt = ho.PSROpt(circuit, grad, policy="strict")
    elif kind == "fd_lbfgs":
        step = float(params.pop("fd_step", 1e-4))
        grad = stack.enter_context(ho.LBFGS(x0, **params))
        opt = ho.FDGradOpt(grad, step=step)
    else:
        raise ValueError(f"Unknown optimizer kind: {kind!r}")

    return stack.enter_context(opt)
```

Notice the safe borrow order. `PSROpt` and `FDGradOpt` **borrow** their inner `GradOpt` (`Adam` or `LBFGS`). Entering both into `ExitStack` ensures clean shutdown with zero use-after-free bugs ([Trap #38](../../_shared/traps.md)).

A tiny companion `build_algorithm_from_config()` adds `"qnspsa"` with the same JSON schema (because `QNSPSA` is an `Algorithm`, while the others plug into `hyq.VQE`).

---

## 3. Live Equal-Budget Shootout (`3Q` TFIM, `<= 180` Circuits)

Counting "iterations" is unfair because one `LBFGS+PSR` step spends `15` circuits while one `SPSA` step spends `2`. Our notebook gives every contender the same strict ceiling: **`<= 180` `Cost.circuits`**.

We test a `3`-qubit transverse-field Ising chain with `hyq.ry_cz(3, nbonds=2)` (`7` parameters, exact ground energy $E_0 = -2.786587$, untrained start $E(x_0) = -0.222331$, starting error `2.564255`).

### Exact Expectations (`shots=0`, `flags = EXACT|NOISELESS`, `qpu_equivalent = False`)

| Arm | Units (`u`) | Circuits | `2Q` Gates | `E_rep` | `E_true` | `E_true - E0` |
|---|---:|---:|---:|---:|---:|---:|
| Untrained `E(x0)` | — | — | — | `-0.2223` | `-0.2223` | `2.5643` |
| `COBYLA` | `179` | `180` | `360` | `-2.7694` | `-2.7694` | **`1.7230e-02`** |
| `Rotosolve` | `179` | `180` | `360` | `-2.7691` | `-2.7691` | `1.7483e-02` |
| `LBFGS+PSR` | `12` | `180` | `360` | `-2.7672` | `-2.7672` | `1.9427e-02` |
| `FD+LBFGS` | `12` | `180` | `360` | `-2.7672` | `-2.7672` | `1.9427e-02` |
| `SPSA` | `179` | `179` | `358` | `-2.6595` | `-2.6595` | `1.2704e-01` |
| `QNSPSA` | `29` | `175` | `582` | `-2.6298` | `-2.6298` | `1.5683e-01` |

When there is zero shot noise, `COBYLA`, `Rotosolve`, and `LBFGS+PSR` all slash the error from `2.56` down below `0.02`. Even `FD+LBFGS` matches `LBFGS+PSR` when expectations are exact!

### Real Shot Noise (`shots=256`, `flags = NOISELESS`, `qpu_equivalent = True`)

Now we turn on `256`-shot coin flips per commuting group. Every arm's final angles $\theta^*$ are **audited** against the true noiseless energy `E_true`:

| Arm | Units (`u`) | Circuits | Shots | `2Q` Gates | `E_rep` (noisy) | `E_true` (audited) | `E_true - E0` |
|---|---:|---:|---:|---:|---:|---:|---:|
| Untrained `E(x0)` | — | — | — | — | `-0.2223` | `-0.2223` | `2.5643` |
| `Rotosolve` | `89` | `176` | `45056` | `352` | **`-3.0141`** | `-2.7226` | **`6.3998e-02`** |
| `COBYLA` | `89` | `180` | `46080` | `360` | `-2.4609` | `-2.6004` | `1.8618e-01` |
| `LBFGS+PSR` | `5` | `152` | `38912` | `304` | `-2.3461` | `-2.5972` | `1.8941e-01` |
| `SPSA` | `89` | `178` | `45568` | `356` | `-2.4320` | `-2.5599` | `2.2669e-01` |
| `QNSPSA` | `22` | `178` | `45568` | `532` | `-2.3320` | `-2.3327` | `4.5385e-01` |
| `FD+LBFGS` | `5` | `152` | `38912` | `304` | `-0.1594` | `-0.2223` | `2.5643e+00` |

Look at two unforgettable lessons right in that table:

1. **Finite difference collapses completely.** `FD+LBFGS` finishes at `-0.2223`, literally stuck where it started!
2. **Always audit noisy winners.** `Rotosolve` reported `E_rep = -3.0141`, which looks lower than the exact physical floor $E_0 = -2.7866$! Lucky shot flips fooled the reported minimum, and auditing `E_true = -2.7226` kept our science honest.

All `27` main-run handles closed cleanly via `ExitStack`, `"qising" not in sys.modules` passed, and the whole notebook finished in **`0.633 s`** on CPU.

---

## 4. Try Breaking It on Purpose! (`Trap #52` & `HYQ_PSR_STRICT`)

Don't worry about breaking `hyq`. Let's feed it a deliberately tricky parameter on purpose and watch its C99 safety checks protect us!

In real circuits, one parameter knob $\theta_0$ sometimes controls **multiple** gates with different scales (like `RX(2 * beta)` in `QAOA`, or `Givens` gates at scale `±0.5`). If those scales are incompatible (say `1.0` and $\sqrt{2}$), a naive $\pm \pi/2$ shift rule gives silently wrong slopes ([Trap #52](../../_shared/traps.md)).

```python
import math
import hyq
from hyq import optimizers as ho

c_incomm = hyq.Circuit(1, 1)
c_incomm.ry(0, hyq.param(0, scale=1.0))
c_incomm.rz(0, hyq.param(0, scale=math.sqrt(2.0)))

print(ho.inspect_param_spectrum(c_incomm))

try:
    with ho.LBFGS([0.3]) as g, ho.PSROpt(c_incomm, g, policy="strict") as p:
        print("UNEXPECTED SUCCESS")
except hyq.HyqError as err:
    print(f"Caught Trap #52 -> rc={err.rc}: {err.message}")
```

**Actual verified output from [lesson.ipynb](lesson.ipynb):**

```text
Incommensurate spectrum: [ParamSpectrum(n_occurrences=2, fourier_degree=0, is_commensurate=False, base_scale=0.0, max_abs_scale=1.4142135623730951)]
PSROpt(policy='strict') caught Trap #52 -> rc=-1: hyq_psr_opt_new (STRICT rejects incommensurate parameters, Trap #52) rejected its arguments
RotosolveOpt caught Trap #52 -> rc=-1: hyq_rotosolve_opt_new (rejects incommensurate parameters, Trap #52) rejected its arguments
Untied eval_psr_gradient succeeded! E=1.089996, grad=0.053779, items=5
```

And what happens on `QAOA`'s `RX(2 * beta)` gates? A blind $\beta \pm \pi/2$ shift changes every gate angle by $2(\pm \pi/2) = \pm \pi$, landing on **identical** curve heights and reporting a fake gradient of `0.0`!

`hyq`'s `inspect_param_spectrum()` spots `base_scale=2.0, fourier_degree=2` immediately so `PSROpt` and `RotosolveOpt` shift by the right frequency. When scales are truly incommensurate, use `ho.eval_psr_gradient()` (untied lowering) or `ho.GradVQE`, which handle every circuit accurately.

---

## You Just Leveled Up!

- You now store optimizer choices inside clean JSON config dictionaries and swap algorithms by changing one key.
- You now compare optimizers honestly by **cumulative `Cost.circuits`** and audit noisy winners against true noiseless energies.
- You now know how `HYQ_PSR_STRICT` catches scaled or tied parameter bugs (`Trap #52`) before they silently ruin training.

Next, you can plug these exact optimizers straight into `VQE`, `QAOA`, `VQLS`, and `HHL` in Lesson `06` — or run the bigger `8Q` shootout script!

## Go Deeper — Portal Jump Box

| Where to next? | Exact Verified Path | Why click this? |
|---|---|---|
| **Symbol Reference (Glossary)** | [Optimizers (`opt.h` / `opt_ext.h`)](../../glossary/optimizers.md) · [Python API](../../glossary/python-api.md) | Every option struct, default value, and ask/tell vtable method |
| **Concept Chapter (Wiki)** | [Ch. 06 — Optimizers & Algorithms](../../wiki/06-optimizers-and-algorithms.md) · [Ch. 13 — Gradients & Quantum-Aware Optimizers](../../wiki/13-gradients-and-quantum-aware-optimizers.md) | Full derivations for Wierichs PSR, DFT Rotosolve, and `QN-SPSA` |
| **Research Notebook (Tutorial)** | [Tutorial 4.15 — VQA Optimizers Shootout](../../wiki/jupyter_tutorials/15_vqa_optimizers_psr_adam_lbfgs_qnspsa_rotosolve.ipynb) | Larger `8Q` comparisons plus optional CUDA GPU parity checks |
| **Runnable Script (Examples)** | [examples/vqa_optimizer_shootout.py](../../examples/vqa_optimizer_shootout.py) | CLI script comparing `11` optimizers with JSON output export |

[<- Prev: 04 Error Mitigation & Inspection](../04_error_mitigation_and_inspection/lesson.md) · [Master TOC](../TOC.md) · [Install Guide](../../INSTALL.md) · [Open Notebook](lesson.ipynb) · [Next: 06 Your First Algorithms ->](../06_your_first_algorithms/lesson.md)
