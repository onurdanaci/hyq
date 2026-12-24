# 03 — Noise Physics & Complete Positivity (CP)

Real superconducting qubits do not hold quantum states forever. During every gate or idle window of duration $T_g$ (in microseconds, $\mu\text{s}$), a qubit leaks energy to its environment, loses relative phase coherence, and suffers small stochastic control errors.

This chapter summarizes the exact channel math in [noise-math.md](../_shared/noise-math.md) and the calibration policy knobs in [sim.h](../include/hyq/sim.h).

## 1. Three Core Decoherence Processes

1. **Amplitude damping ($T_1$):** Energy relaxation. An excited state $|1\rangle$ decays toward $|0\rangle$ with survival factor:
   $$a = e^{-T_g / T_1}$$
2. **Dephasing ($T_2$ vs. $T_2^*$):** Loss of relative phase between $|0\rangle$ and $|1\rangle$ (shrinking the off-diagonal Bloch vector components $X$ and $Y$):
   $$b = e^{-T_g / T_2}$$
   Because energy decay automatically destroys phase too, physical relaxation times must satisfy:
   $$0 < T_2 \le 2 T_1$$
   On real devices, slow frequency drift causes free-induction decay (**$T_2^*$**, `hyq_hardware.T2star`) to be shorter than Hahn-echo / DD-protected decay (**$T_2$**, `hyq_hardware.T2`).
3. **Thermal excitation ($p_e$):** At non-zero fridge temperature $T$, a qubit does not relax purely to $|0\rangle$; it relaxes to a thermal equilibrium with excited-state population:
   $$p_e = \frac{1}{1 + \exp\!\left(\frac{h f}{k_B T}\right)}$$
   where $f$ is the qubit frequency (`freq_ghz`). At $T = 0$, $p_e = 0$. *(Note: old literature/Aer versions had a stray factor of $2hf$—always use $hf$; see [Trap #13](../_shared/traps.md).)*

## 2. Exact Composed Single-Qubit Channel `(u, d, c)`

To match a reported average gate infidelity $\epsilon$, `hyq` composes thermal relaxation $\mathcal{E}_{\mathrm{tr}}$ with depolarizing noise $\mathcal{E}_{\mathrm{dep}}$ of strength $p$ ($\lambda = 1 - p$).

Both composition orders share the same coherence damping $c = \gamma_\perp = (1 - p)b$ and longitudinal damping $\gamma_\parallel = 1 - u - d = (1 - p)a$, but differ in the flip rates $u = P(0 \to 1)$ and $d = P(1 \to 0)$:

| `hyq_sim_options.noise_order` | Order | $u = P(0 \to 1)$ | $d = P(1 \to 0)$ |
|---|---|---|---|
| `HYQ_NOISE_DEPOL_FIRST` *(Aer default)* | $\mathcal{E}_{\mathrm{tr}} \circ \mathcal{E}_{\mathrm{dep}}$ | $p_e(1-a) + \frac{ap}{2}$ | $(1-p_e)(1-a) + \frac{ap}{2}$ |
| `HYQ_NOISE_THERMAL_FIRST` | $\mathcal{E}_{\mathrm{dep}} \circ \mathcal{E}_{\mathrm{tr}}$ | $(1-p)p_e(1-a) + \frac{p}{2}$ | $(1-p)(1-p_e)(1-a) + \frac{p}{2}$ |

A third option, `HYQ_NOISE_DIRECT_PTM` (`3` in [sim.h](../include/hyq/sim.h)), bypasses the `(u, d, c)` parameterization and uses empirical gate-set tomography tables (`gst_ptm1` / `gst_ptm2`) directly.

In column-major $\mathrm{vec}(\rho) = (\rho_{00}, \rho_{10}, \rho_{01}, \rho_{11})^T$ form, this channel is the sparse $4 \times 4$ superoperator:

$$S = \begin{pmatrix} 1-u & 0 & 0 & d \\ 0 & c & 0 & 0 \\ 0 & 0 & c & 0 \\ u & 0 & 0 & 1-d \end{pmatrix}$$

Letting $A = 1 - u$, $D = 1 - d$, and $s_{\mathrm{kr}} = A + D - 2c$, its **identity-first Kraus set** is:

$$K_0 = \sqrt{\frac{AD - c^2}{s_{\mathrm{kr}}}}\, I, \quad K_1 = \frac{\mathrm{diag}(A-c,\, c-D)}{\sqrt{s_{\mathrm{kr}}}}, \quad K_2 = \sqrt{u}\,|1\rangle\langle 0|, \quad K_3 = \sqrt{d}\,|0\rangle\langle 1|.$$

Putting $K_0 \propto I$ first is a huge algorithmic win: in trajectory simulators, shots that draw $K_0$ need no statevector update at all!

### Anchoring $p$ to Measured Gate Infidelity $\epsilon$

Define $s_q = a_q + 2 b_q$. Then:

- **1Q incoherent gate:** $1 - p = \dfrac{3(1 - 2\epsilon_1)}{s_q}$.
- **1Q with coherent over-rotation $\delta$ (`HYQ_OVERROT_Z` / `HYQ_OVERROT_XY`):**
  - Z-rotation: $1 - p = \dfrac{3(1 - 2\epsilon_1)}{a + 2b\cos\delta}$
  - X/Y-rotation: $1 - p = \dfrac{3(1 - 2\epsilon_1)}{b + (a + b)\cos\delta}$
- **2Q correlated depolarizing (`HYQ_2Q_CORRELATED_DEPOL`, Aer $\ge 0.2.0$):**
  $$1 - p_2 = \frac{5(3 - 4\epsilon_2)}{(1 + s_j)(1 + s_k) - 1}$$
  *(Warning: Aer `0.1.x` had a notorious bug using `5/3` instead of `5`; see [Trap #13](../_shared/traps.md).)*
- **2Q local per-wire depolarizing (`HYQ_2Q_LOCAL_DEPOL`):** Solve $(1 + \lambda s_j)(1 + \lambda s_k) = 16 - 20\epsilon_2$ for $\lambda = 1 - p_{\mathrm{local}}$.

## 3. Complete Positivity & the `ibmq_ourense` Floor (Trap #6)

![Bloch T1/T2 decay and CP floor](assets/bloch_t1_t2_cp_floor.png)

A quantum channel is **Completely Positive (CP)** only if it adds a *non-negative* amount of depolarizing noise: $p \ge 0$ (equivalently $\lambda = 1 - p \le 1$).

Even with zero depolarizing noise ($p = 0$), thermal relaxation over gate time $T_g$ already causes an irreducible **relaxation floor** infidelity:

$$\epsilon_{\mathrm{floor},1Q} = \frac{3 - s_q}{6}, \qquad \epsilon_{\mathrm{floor},2Q} = \frac{4}{5}\left(1 - \frac{(1 + s_j)(1 + s_k)}{16}\right)$$

On real IBM hardware—specifically **`ibmq_ourense` Q1 and Q4**—calibration drift or statistical noise in randomized benchmarking can report a measured $\epsilon_{\mathrm{gate}}$ *below* $\epsilon_{\mathrm{floor}}$ ([Trap #6](../_shared/traps.md)). That forces $p < 0$, which is **unphysical (non-CP)** and can give negative probabilities!

`hyq` refuses to hide this silently. You pick an explicit policy in `hyq_sim_options.cp_policy` ([sim.h](../include/hyq/sim.h)):

| Policy | Behavior when $\epsilon < \epsilon_{\mathrm{floor}}$ | Trade-off |
|---|---|---|
| `HYQ_CP_STRICT` *(default)* | Return `HYQ_E_CALIBRATION` naming the offending qubit/pair | Safest; catches bad calibration snapshots immediately |
| `HYQ_CP_CLIP_AER` | Cap $T_2 \le 2T_1$ and set $p = 0$ ($\lambda = 1$) | Matches Qiskit Aer behavior, but misses the reported $\epsilon$ |
| `HYQ_CP_RESCALE_TIME` | Shorten effective relaxation time so $T_1/T_2$ alone hits $\epsilon$ | Preserves both CP and exact $\epsilon$ at the cost of shorter effective $T_1/T_2$ |

### Verified 1Q Hand Calculation (`T1=50 µs, T2=70 µs, Tg=0.035 µs, eps1=3e-4, pe=0`)

1. $a = e^{-0.035/50} = 0.9993002449$, $\;b = e^{-0.035/70} = 0.9995001250$.
2. $s_q = a + 2b = 2.9983004949$.
3. Relaxation floor: $\epsilon_{\mathrm{floor},1Q} = (3 - s_q)/6 = 2.832508 \times 10^{-4} < \epsilon_1$ (**CP ok!**).
4. Depolarizing factor: $\lambda = 1 - p = 3(1 - 2\epsilon_1)/s_q = 0.9999664827 \implies p = 3.351729 \times 10^{-5}$.
5. Shared coherence damping: $c = \lambda b = 0.9994666244$, longitudinal damping: $\lambda a = 0.9992667511$.
6. Flip rates:
   - **`HYQ_NOISE_DEPOL_FIRST`:** $u = 1.674692 \times 10^{-5}$, $\;d = 7.165020 \times 10^{-4}$ ($1 - u - d = 0.9992667511$).
   - **`HYQ_NOISE_THERMAL_FIRST`:** $u = 1.675864 \times 10^{-5}$, $\;d = 7.164902 \times 10^{-4}$ ($1 - u - d = 0.9992667511$).

## 4. Two Subtle Numerical Traps in Noise Math

1. **Kraus `expm1` sign overflow on dephasing idles (Trap #24):** For an idle window of duration $\tau$ with pure-dephasing rate $r_d = \frac{2}{T_2} - \frac{1}{T_1}$ (or $\frac{2}{T_2^*} - \frac{1}{T_1}$ on unprotected idles), computing $\Delta_{ac} = a - c^2$ by factoring out $e^{-2\tau/T_2}$ produces $\operatorname{expm1}(+\tau r_d)$, which overflows to $+\infty$ when $T_2^* \ll T_1$ and turns `0 * +Inf` into `NaN` (silent trace loss). Always factor out $e^{-\tau/T_1}$ instead:
   $$\Delta_{ac} = \begin{cases} -e^{-\tau/T_1}\operatorname{expm1}(-\tau r_d) & r_d > 0 \\ 0 & \text{otherwise} \end{cases}$$
2. **Long-gate `s_q == 0` division by zero (Trap #25):** For very long gates ($t_2 / T_1 > 745$), $a$ and $b$ underflow so $s_q = 0$, causing `CORRELATED_DEPOL` division by zero and `LOCAL_DEPOL` `0/0 = NaN` that can bypass `CP_STRICT` checks. Always verify $(1+s_0)(1+s_1) - 1 \ge T_{\mathrm{dep}}$ (where $T_{\mathrm{dep}} = 15 - 20\epsilon_2$) *before* dividing, and use Citardauq's cancellation-free quadratic root for `LOCAL_DEPOL`:
   $$\lambda = \frac{2 T_{\mathrm{dep}}}{(s_0 + s_1) + \sqrt{(s_0 + s_1)^2 + 4 s_0 s_1 T_{\mathrm{dep}}}}$$

## 5. Calibration Parsing & Pre-Fused Noisy-Gate Cache (`cal`)

Building noise tables from scratch on every run is slow and error-prone when different QPU vendors use different JSON/CSV units. The additive `cal` library ([cal.h](../include/hyq/cal.h), Python wrapper `CalBundle` in [cal.py](../py/hyq/cal.py)) turns a calibration snapshot into an immutable `hyq_cal_bundle`:

- **4 auto-detected formats (`hyq_cal_parse_file`, 128 MiB limit):**
  1. `hyq` canonical `hardware.json`
  2. IBM `backend_properties` JSON
  3. Qiskit v2 `Target` / Runtime JSON (SI units: seconds and Hz)
  4. IBM Quantum dashboard CSV
- **Pre-fused noisy-gate superoperators & PTMs:** Computes `N_j` (1Q), untwirled/twirled `N_e` (2Q, `diag(diag(N_e))`), and odd-fold superoperators (`folds = {1, 3, 5}` default, up to `HYQ_CAL_MAX_FOLDS = 4`) for native 1Q (`HYQ_SX`, `HYQ_X`) and 2Q (`HYQ_CX`, `HYQ_CZ`, `HYQ_ECR`, `HYQ_SWAP`) gates.
- **Direct plug-in via `hyq_cal_hardware(b)`:** Returns a bundle-owned `hyq_hardware` whose effective `T2`/`T2star` (capped at $2 T_1$ under `HYQ_CP_CLIP_AER`), `gst_ptm1 = N_j`, and `gst_ptm2 = N_e` plug straight into `hyq_compiler_new` and `hyq_sim_noisy_new(..., HYQ_NOISE_DIRECT_PTM, ...)`. In Python, `b.hardware` is a borrow-counted `CalHardware` view ([Trap #38](../_shared/traps.md)).
- **Two-file FNV-1a-64 cache (`hyq_cal_save_cache` / `hyq_cal_load_cache`):** Persists `<dir_path>/manifest.json` and `<dir_path>/gates.hyqcal` so repeated runs load pre-fused tables immediately without re-parsing.

```mermaid
flowchart LR
    F1["hardware.json"] --> P["hyq_cal_parse_file"]
    F2["backend_properties JSON"] --> P
    F3["Qiskit v2 Target JSON"] --> P
    F4["IBM dashboard CSV"] --> P
    P --> C["Two-file cache (manifest.json + gates.hyqcal)"]
    C --> H["hyq_cal_hardware(b)"]
    H --> S["hyq_sim_noisy_new (HYQ_NOISE_DIRECT_PTM)"]
```

```python
from hyq import _abi
with hyq.CalBundle.from_file("hardware_configs/ibmq-ourense-2019-09-29/hardware.json",
                             cp_policy=_abi.HYQ_CP_CLIP_AER) as cal:
    cal.save_cache("/tmp/ourense_cache")
    with hyq.Compiler(cal.hardware) as comp, \
         hyq.NoisySim(cal.hardware, comp, noise_order=_abi.HYQ_NOISE_DIRECT_PTM,
                      method=_abi.HYQ_SIM_PTM_PAULI) as sim:
        rep = hyq.run(alg, sim)
```
- **Parser & wrapper traps to watch:**
  - **[Trap #46](../_shared/traps.md):** Never range-check a `double`-backed JSON integer with `x <= (double)INT64_MAX` (rounds up to `2^63`, causing C99 `float-cast-overflow` UB); guard `|x| <= 2^53` first, and never combine `ferror(f)` and `fclose(f)` with bitwise `|` (unsequenced read-after-free).
  - **[Trap #47](../_shared/traps.md):** Never pre-coerce `ctypes` arguments with `int(x)` before `check_int()` (silently accepts `bool`/`float`/`str`), and skip fallback `rzz` error requirements in IBM Heron `Target` / `backend_properties` snapshots (`"error": null`) when `cz`/`ecr`/`cx` already calibrated the directed pair.

## Further Reading

- Previous: [02 — Compilation & Routing](02-compilation-and-routing.md)
- Next: [04 — Simulators: SV, PTM, Superop & Trajectories](04-simulators-sv-ptm-superop-traj.md)
- Examples & notebooks: [py_ourense_qkernel.py](../examples/py_ourense_qkernel.py), [01 — VQE H₂O 8Q](jupyter_tutorials/01_vqe_h2o_8q_np_fabric.ipynb)
- Primary specs: [noise-math.md](../_shared/noise-math.md), [sim.h](../include/hyq/sim.h), [traps.md](../_shared/traps.md)
