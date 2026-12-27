# 12 — Ising, QUBO, HUBO & D-Wave Annealing (`qising`)

In Chapters [01](01-architecture-and-abi.md)–[11](11-excited-states-varqite-and-shadow-adapt.md) we worked inside the **gate-model** `hyq` engine (`HYQ_ABI = 3`): quantum circuits built from 1Q/2Q unitaries, density matrices, Pauli PTMs, classical shadows, and cloud gate-based QPUs.

Not every problem is naturally expressed as a gate circuit. Combinatorial optimization, sparse quadratic/higher-order binary models, Boltzmann sampling, and certain linear-algebra formulations map directly to **classical and quantum-annealing Ising spin glasses**. Rather than forcing annealing types into `hyq`'s gate-model ABI, Phase 14 ships a completely independent **sibling library**, `qising` (`QISING_ABI = 1`, `43/43` exported symbols strictly `qising_*`), with zero compile-time or runtime coupling to `hyq`.

---

## 1. Sibling Macro-Architecture: `hyq` vs. `qising`

Both libraries share the same workspace engineering discipline—minimal C99 public headers, LP64-aligned `struct_size` descriptors, keyed stateless RNG, strict honesty controls, and optional GPU/cloud adapters—while enforcing a **bidirectional include and import firewall** via [check_boundaries.py](../_tools/check_boundaries.py).

```mermaid
flowchart LR
    H["Gate-Model Track: hyq (HYQ_ABI = 3)"] --> HC["include/hyq/core.h & C/C++ libs"]
    HC --> HG["sim/ CUDA FP64 (SV, PTM, SO, Traj)"]
    HC --> HP["py/hyq/ + Cloud Gate QPUs"]
    F["Bidirectional Firewall (check_boundaries.py)"] -.-> HC
    F -.-> QC
    Q["Annealing Track: qising (QISING_ABI = 1)"] --> QC["include/qising/ (core.h, solvers.h)"]
    QC --> QS["ising/ CPU (SA, Tabu, SQA, QPBO, Ax=b, LNS)"]
    QC --> QG["ising/ CUDA (bSB, dSB, Colored PT)"]
    QC --> QP["py/qising/ + CMR Embed & D-Wave Adapters"]
```

| Dimension | `hyq` (Gate-Model Track) | `qising` (Ising / Annealing Track) |
|---|---|---|
| Public C99 ABI | `HYQ_ABI = 3` (frozen) | `QISING_ABI = 1` (sibling, zero `hyq/*` includes) |
| Native problem form | Circuits, Pauli observables, density matrices | Ising spins $s \in \{-1,+1\}^n$, QUBO $x \in \{0,1\}^n$, $k$-local HUBO |
| Shared library | `build/libhyq.{dylib,so}` | `build/libqising.{dylib,so}` (independent build, `43` `qising_*` exports) |
| GPU acceleration | `sim/` CUDA FP64 (SV, PTM, `SUPEROP_2N`, trajectories) | `ising/src/gpu_ising.cu` CUDA `bSB`/`dSB` & colored `PT` |
| Honesty control | Exact statevector / equal-budget classical baselines | `REF_KRYLOV_FP64` (PCG / CGLS with same preconditioner) |
| Python bindings | `py/hyq/` (stdlib `ctypes`, lazy QPU providers) | `py/qising/` (stdlib `ctypes`, lazy `dwave-system` / `dwave-optimization`) |

> **Why separate libraries?** Gate-model simulation and annealing solvers share almost no data structures. Keeping `qising` separate keeps `include/hyq/` frozen at `HYQ_ABI = 3`, allows both `libhyq.so` and `libqising.so` to coexist in the same process on separate CUDA streams (verified via `test_coexist_hyq_qising.c` using `dlopen`), and prevents accidental header or Python-dependency bleed.

---

## 2. Canonical Hamiltonian, QUBO Bijection & HUBO Quadratization

### 2.1 Ising–QUBO Bijection and Exact Offset Tracking

Every quadratic model in `qising` maps losslessly to the **canonical Ising Hamiltonian**:

$$E(s) = E_0 + \sum_{i=0}^{n-1} h_i s_i + \sum_{0 \le i < j < n} J_{ij} s_i s_j, \qquad s_i \in \{-1, +1\}.$$

Binary QUBO variables $x_i \in \{0, 1\}$ connect via the exact bijection:

$$s_i = 2 x_i - 1, \qquad x_i = \frac{1 + s_i}{2}.$$

Three design rules protect exactness in [bqm_hubo.cpp](../ising/src/bqm_hubo.cpp) (`r024a`):

1. **Duplicate merging & self-terms:** In binary variables $x_i^2 = x_i$ (a diagonal QUBO term folds into the linear bias). In Ising spins $s_i^2 = 1$ (a self-coupler folds directly into the constant offset $E_0$).
2. **Exact FP64 `offset_E0` & `ESum` `hi`/`lo` split:** Constant energy shifts are never dropped or accumulated in FP32. When $\max(|c|, |E_0|) = f \cdot 2^e$ has $e > 960$, `ESum` sums terms $\ge 2^{900}$ in units of $2^{e-960}$ and scales back once via exact powers of two (`frexp`/`ldexp`), preventing partial-sum overflow across extreme multi-scale models.
3. **Canonical `topology_hash`:** Alongside the upper-triangular COO and symmetric CSR storage, `qising` computes a canonical 64-bit `topology_hash` strictly over `(n, row_ptr, col_ind)`—never over `(h, J)` magnitudes or heap pointers (avoiding the pointer-key trap in [traps.md](../_shared/traps.md)). That hash powers $O(1)$ minor-embedding cache hits.

### 2.2 Native Hypergraph HUBO vs. Rosenberg Quadratization

A **Higher-Order Unconstrained Binary Optimization (HUBO)** model includes $k$-local interaction terms $c_t \prod_{i \in t} x_i$ with $|t| \ge 3$ (e.g., cubic or quartic terms). Quantum annealers and pairwise Ising samplers only natively accept degree-2 couplers $J_{ij}$, so `qising` supports two paths:

- **Native hypergraph evaluation:** In `QISING_MODE_SAMPLE_DIST` (exact distribution sampling), CPU samplers evaluate the true $k$-local hypergraph energy directly with zero auxiliary variables or distortion.
- **Rosenberg quadratization (`qising_hubo_to_bqm_rosenberg`):** To solve a HUBO on a pairwise BQM/Ising backend (including CUDA `OPTIMIZE` runs), a repeated product pair $x_u x_v$ is replaced by an auxiliary binary variable $z_{uv} \in \{0, 1\}$ enforced by a quadratic penalty:

$$P(x_u, x_v, z_{uv}) = \Lambda_{uv}\,(x_u x_v - 2 x_u z_{uv} - 2 x_v z_{uv} + 3 z_{uv}).$$

Notice that $P = 0$ whenever $z_{uv} = x_u x_v$ and $P \ge \Lambda_{uv}$ whenever $z_{uv} \ne x_u x_v$. To guarantee that violating the constraint can never lower the total energy below the true ground state, `qising` computes:

$$\Lambda_{uv} = \text{penalty\_safety} \sum_{t \ni \{u,v\}} |c_t| + \epsilon,$$

with default `penalty_safety = 1.25` (exact ground-state equivalence whenever `penalty_safety >= 1`), rejects `penalty_safety <= 0` with `QISING_E_ARG`, and stamps `QISING_FLAG_QUADRATIZED` on the resulting `qising_sampleset_t`.

---

## 3. Boros–Hammer–Sun QPBO Roof-Duality Presolve

Before spending sampler sweeps on an optimization problem, **Quadratic Pseudo-Boolean Optimization (QPBO)** roof duality asks: *can we prove mathematically via max-flow that certain spins take the same value in every optimal solution?*

### 3.1 The $(2n+2)$-Node Skew-Symmetric Flow Network

For an $n$-spin Ising model, [presolve_qpbo.cpp](../ising/src/presolve_qpbo.cpp) (`r024a`) builds a directed flow network on $V = \{S, T\} \cup \{v_i, \bar{v}_i\}_{i=0}^{n-1}$ with exact skew-symmetric arc capacities:

| Term | Condition | Directed Arcs Added |
|---|---|---|
| Linear bias $h_i s_i$ | $h_i > 0$ | $S \to v_i$, $\bar{v}_i \to T$ |
| Linear bias $h_i s_i$ | $h_i < 0$ | $v_i \to T$, $S \to \bar{v}_i$ |
| Ferromagnetic $J_{ij} s_i s_j$ | $J_{ij} < 0$ | $v_i \leftrightarrow v_j$, $\bar{v}_i \leftrightarrow \bar{v}_j$ |
| Antiferromagnetic $J_{ij} s_i s_j$ | $J_{ij} > 0$ | $\bar{v}_i \leftrightarrow v_j$, $v_i \leftrightarrow \bar{v}_j$ |

To guard against floating-point roundoff or extreme multi-scale ranges destroying flow symmetry, `presolve_qpbo.cpp` applies **per-component `frexp`/`ldexp` scaling** moving each connected component's maximum magnitude into $[2^{959}, 2^{960})$—exact powers of two, keeping both subnormals and $10^{308}$ models finite while isolating unrelated components from each other.

### 3.2 Mandatory Residual Symmetrization & Fold-Back

Running Dinic's max-flow alone can leave slightly asymmetric residual capacities due to path ordering and floating-point arithmetic. Before extracting strong persistences, `qising` **symmetrizes the residual graph**:

$$c_f^{\text{sym}}(u \to w) = \frac{1}{2}\big(c_f(u \to w) + c_f(\bar{w} \to \bar{u})\big).$$

Fixed spins are folded back exactly into a reduced problem on the remaining $n_{\text{rem}}$ variables: fixed–fixed pairs are added **once** into $E_0'$, fixed–free interactions shift the remaining linear biases, and the degenerate case $n_{\text{rem}} = 0$ terminates cleanly without launching unnecessary sweeps (while still validating CUDA device/stub/VRAM and QPU callback preconditions). Shipped verification in `r024a` recorded **`0` QPBO violations across `520k` multi-scale models**.

> **Strict `QISING_MODE_SAMPLE_DIST` bypass:** Roof-duality presolve preserves the *ground state*, NOT excited-state Boltzmann weights! In `QISING_MODE_SAMPLE_DIST`, `qising` unconditionally skips QPBO (`vars_fixed_presolve = 0`, `QISING_FLAG_PRESOLVED` unset) even if the caller passed `use_presolve = 1`.

---

## 4. Deterministic CPU Samplers

All CPU samplers live in [samplers_cpu.cpp](../ising/src/samplers_cpu.cpp) (`r024a`) and share two determinism guarantees:

- **Thread-count-invariant RNG:** SplitMix64 keyed on `(seed, read/chain id, purpose tag)`, so outputs are bitwise identical across `OMP_NUM_THREADS = 1, 4, 16`.
- **Mode-gated 1-flip greedy polish:** Local greedy descent runs **only** when `mode == QISING_MODE_OPTIMIZE && greedy_polish == 1`. It is strictly forbidden in `QISING_MODE_SAMPLE_DIST`.
- **Windowed `[-960, 960]` scaling & factored `Temp`:** When $\max|c| = f \cdot 2^e$ leaves $e \in [-960, 960]$, models scale by exact powers of two and inverse temperatures are stored as factored `Temp = m * 2^e` (`frexp`/`ldexp`), preventing `beta * dE` overflow or underflow.

### 4.1 `CPU_SA` and `CPU_TABU`

- **`CPU_SA` (Simulated Annealing):** When `beta_min` or `beta_max` is `<= 0`, the solver calibrates a geometric inverse-temperature ($\beta$) ladder automatically from the model energy scale. Each proposed flip uses an $O(\text{deg})$ incremental local-field cache $F_k = h_k + \sum_\ell J_{k\ell} s_\ell$.
- **`CPU_TABU` (Multi-Start Tabu Search):** `OPTIMIZE`-only multi-start tabu search (`tabu_tenure`, `0 -> max(1, min(20, n/4))`; `tabu_restarts`, default `4`) maintaining per-spin tenure restrictions with aspiration override when a move beats the best energy seen so far.

### 4.2 `CPU_SQA_PIMC` (Path-Integral Monte Carlo with Worldline Clusters)

Simulated Quantum Annealing models the transverse-field Ising model (TFIM), $\hat{H} = \hat{H}_{\text{cl}} - \Gamma \sum_i \hat{\sigma}_i^x$, by mapping one $n$-spin quantum system to $P$ periodic classical **Trotter slices** (`trotter_slices`, default `16`). Each physical spin becomes a closed 1D ring of $P$ slice replicas coupled by the transverse field $\Gamma$.

Instead of single-spin flips along the imaginary-time ring (which freeze as $\Gamma \to 0^+$), `qising` uses **1D Swendsen–Wang worldline cluster updates** connecting aligned neighboring slices $\tau$ and $\tau + 1$ with bond probability:

$$p_{\text{bond}} = 1 - \tanh\!\left(\frac{\beta \Gamma}{P}\right) = \frac{2}{e^{2x} + 1}, \qquad x = \frac{\beta \Gamma}{P}.$$

Writing $p_{\text{bond}}$ as $2/(e^{2x}+1)$ eliminates the classic $\ln \tanh(\beta\Gamma/P)$ singularity as $\Gamma \to 0^+$ (and cleanly sets the coupling to zero when $P = 1$). Notice the critical mode distinction:

- **`QISING_MODE_OPTIMIZE`:** Anneals $\Gamma$ from `gamma_start` (default auto `2 * max(|h|, |J|)`) to `gamma_end` and returns the best classical slice $\arg\min_\tau E_{\text{cl}}(s_{:,\tau})$.
- **`QISING_MODE_SAMPLE_DIST`:** Holds $(\beta, \Gamma)$ fixed across `burn_in_sweeps` (default `256`) and `thin_sweeps` (default `4`), and reads out **fixed slice $\tau = 0$** (never $\arg\min_\tau$, which would bias the sample toward low-energy fluctuations).

---

## 5. Continuous $Ax = b$, Discrete/$L_0$ Least Squares & LNS

### 5.1 SPD Ritz vs. General Least Squares

To solve a sparse linear system $Ax = b$ (`r024b`, [linsolver.cpp](../ising/src/linsolver.cpp)), `qising` picks the variational functional matching matrix symmetry:

- **SPD (`QISING_MATRIX_SPD`):** Minimize the **Ritz quadratic** $\frac{1}{2} x^T A x - b^T x$. Never form the normal equations $A^T A$, which squares the condition number from $\kappa(A)$ to $\kappa(A)^2$ and destroys 1-hop CSR sparsity.
- **General / rectangular (`QISING_MATRIX_GENERAL`):** Minimize $\frac{1}{2}\|Ax - b\|_2^2$ (supports square, overdetermined, and underdetermined $m < n$ systems).

### 5.2 Binary Spin Encodings

Each continuous correction coordinate $u_p$ inside a trust-region box of half-width $\Delta_k$ is encoded using $B$ spins $s_{p,a} \in \{-1, +1\}$ ($\alpha(p,a) = pB + a$):

$$u_p = c + \sum_{a=0}^{B-1} w_a s_{p,a}.$$

| Encoding | Allowed Width $B$ | Offset $c$ & Weights $w_a$ | Trade-off |
|---|---|---|---|
| `BALANCED_BINARY` | $2 \le B \le 53$ | $c = -2^{-B}$, $w_0 = -\tfrac{1}{2}$, $w_a = 2^{-(a+1)}$ ($a \ge 1$) | Exact two's-complement dyadic grid with exact `0.0` at all-`-1`; compact spin count; coupler ratio scales as $2^{2B}$. Rejects $B < 2$ or $B > 53$ with `QISING_E_ARG`. |
| `EQUAL_WEIGHT` | $B \ge 1$ | $c = 0$, $w_a = 1/B$ | Unit coupler ratio (friendly to finite-precision analog annealers); exact ternary $\{-1, 0, +1\}$ at $B = 2$. |

### 5.3 Invariant-$J$ Trust-Region Defect Correction

At outer iteration $k$, the solver seeks a correction $u^{(k)}$ reducing the defect residual $r^{(k)} = b - A x^{(k)}$:

$$x^{(k+1)} = x^{(k)} + \Delta_k u^{(k)}.$$

Because the coupling matrix $J$ depends **only** on $M$ and the encoding weights $w_a$, `linsolver.cpp` assembles $J$ **once per solve** at $k = 0$ and re-encodes only $(h^{(k)}, E_0^{(k)})$ on subsequent steps via `qising_linsolve_reencode_rhs` / `qising_bqm_update_linear_and_offset` (leaving `J` and `topology_hash` untouched):

$$h_{\alpha(p,a)}^{(k)} = w_a \left(c \sum_q M_{pq} - \frac{\rho_p^{(k)}}{\Delta_k}\right), \qquad E_0^{(k)} = \frac{1}{2} c^2 \sum_{p,q} M_{pq} + \frac{1}{2}\!\left(\sum_a w_a^2\right)\!\sum_p M_{pp} - c \sum_p \frac{\rho_p^{(k)}}{\Delta_k}.$$

Key numerical safeguards:
- **Zero-RHS guard:** When $\|r^{(0)}\|_2 \le \text{atol} + \text{rel\_tol}\|b\|_2$, exits immediately with `status = 0` and `outer_iters = 0`.
- **Column equilibration & `x0`-frame warm start:** Validates initial guesses in the original coordinate frame; rejects non-positive curvature $p^T A p \le 0$ ($p \ne 0$) or non-positive diagonals with `QISING_E_NUMERIC`.
- **Pure discrete acceptance by default (`use_line_search = 0`, `flags = 0`):** Every read is judged by the exact FP64 objective change (recomputing $r = b - Ax$ directly) and accepted iff the change is `< 0` (and for SPD, the Jacobi-weighted residual $\|S r\|$ does not grow). Rejected steps halve $\Delta_k$; steps with $\|u\|_\infty \ge 3/4$ double $\Delta_k$; otherwise $\Delta_k$ shrinks toward the Cauchy step length by at most $2^{B-2}$.
- **Opt-in 1-D line search (`use_line_search = 1`):** Performs exact line search along the sampled step and stamps **`QISING_FLAG_LINE_SEARCH`** so benchmarks remain completely transparent.

### 5.4 `REF_KRYLOV_FP64` Honesty Control

Every Ising linear-system benchmark compares against an equal-footing classical baseline in [krylov_ref.cpp](../ising/src/krylov_ref.cpp): `QISING_BACKEND_REF_KRYLOV_FP64` runs `frexp`/`ldexp`-scaled FP64 PCG (for `SPD`) and CGLS (for `GENERAL`) sharing the **exact same** `NONE`/`JACOBI`/`IC0` preconditioner and CSR pattern (stamping `QISING_FLAG_EXACT_REF`).

- `IC(0)` pivot breakdown retries with Manteuffel diagonal shifts (stamping `QISING_FLAG_IC0_SHIFTED`).
- Uses a `64 * DBL_EPSILON` Paige–Saunders floor and rollback divergence guard, returning honest `status = 1` on FP64-infeasible problems such as `bidiag35` ($\ge 2^{-27}$).
- Dense $L^{-1} A L^{-T}$ is **never** formed for the Ising path (it uses sparsity-preserving Jacobi equilibration instead).

### 5.5 Discrete / $L_0$ Least Squares & LNS

- **Binary / $L_0$ least squares ([discrete_ls.cpp](../ising/src/discrete_ls.cpp)):** Assembles the exact QUBO of $\frac{1}{2}\|Ax - b\|_2^2 + \lambda\|x\|_0$ using power-of-two `frexp`/`ldexp` scaling covering $(A, b, \sqrt{\lambda})$, always forces `use_presolve = 1` in `OPTIMIZE` mode (stamping `QISING_FLAG_PRESOLVED`), and rescales energies back by $2^{2k_2}$.
- **Large Neighborhood Search ([lns.cpp](../ising/src/lns.cpp)):** Initializes a greedy incumbent, runs `max_lns_iters` rounds growing a connected subproblem of at most `subproblem_size` spins from a frustrated/high-gain seed, folds the complement into $(h, E_0)$ with zero-offset subproblem splice invariance, solves with `sub_opts`, and runs a final `KSum`-verified 1-flip `descend()` polish when `OPTIMIZE` and `greedy_polish == 1`.

---

## 6. Stream-Isolated CUDA Acceleration (`bSB`, `dSB`, `CUDA_PT`)

On NVIDIA GPUs (targeted at `sm_86` RTX 3050 Ti in `r024c`), [gpu_ising.cu](../ising/src/gpu_ising.cu) provides three accelerated backends while CPU-only builds compile [gpu_stub.c](../ising/src/gpu_stub.c) (returning `QISING_E_UNSUPPORTED` and `qising_gpu_info_t.available = 0`).

### 6.1 Stream Isolation & Pre-Flight VRAM Guard

To coexist safely in the same process as `libhyq.so`, `qising` creates a dedicated non-blocking stream (`cudaStreamCreateWithFlags(&stream, cudaStreamNonBlocking)`, or adopts caller-supplied `opts->cuda_stream`), binds both `cusparse` and `cublas` to it, never touches legacy default stream `0`, and saves/restores the active device.

Before allocating device buffers, `qising` checks `cudaMemGetInfo` + `cusparseSpMM_bufferSize` (overflow-checked) against `min(free_vram - 128 MiB, vram_limit_bytes)`, returning `QISING_E_MEMORY` cleanly when a job exceeds budget. Even presolve-emptied (`nr == 0`) models validate device/stub/VRAM preconditions cleanly on both `USE_CUDA=0` and `USE_CUDA=1`.

### 6.2 `CUDA_BSB` & `CUDA_DSB` (Simulated Bifurcation)

Simulated Bifurcation evolves coupled oscillators $(x_{i,r}, y_{i,r})$ across $R$ parallel replicas toward $\pm 1$ attractors:

1. **Homogenized auxiliary spin:** Linear biases $h_i$ are encoded via one extra spin per replica—avoiding CSR rebuilds when $h$ changes.
2. **12-step FP64 operator-norm $c_0$:** Estimates the spectral scale via 12 steps of power iteration $\sigma_{\max} = \|J_{\text{hom}} v^{(12)}\|_2 / \|v^{(12)}\|_2$, setting $c_0 = 0.5 / \max(\sigma_{\max}, 10^{-12})$.
3. **Factored SpMM (`factored_cuda_sb == 1`):** For continuous $Ax = b$ problems, contracts $U = W \phi(X)$, runs deterministic `CUSPARSE_SPMM_CSR_ALG1` $Y = M U$, and subtracts the diagonal self-term so hollow-coupler Ising dynamics match explicit $J_{\text{mat}}$ identically (verified in `r024c`: `B == 1` diagonal parity `0.000e+00`, `BSB 4.44e-9 / 12`, `DSB 7.81e-9 / 21`, `B = 53` at `1e120`, rectangular `3x5`).
4. **Precision & polish:** Inner dynamics run in FP32 (stamped `QISING_FLAG_FP32_DYNAMICS`), final energies are evaluated in **FP64**, and host 1-flip `polish()` (`OPTIMIZE` only) uses the FP64 `[-960, 960]` exponent window. `HUBO` `OPTIMIZE` runs on CUDA automatically via Rosenberg quadratization.

### 6.3 Welsh–Powell Graph-Colored `CUDA_PT`

`CUDA_PT` partitions spins into independent sets via host **Welsh–Powell greedy coloring** and launches one kernel per color class on the isolated stream:

- **Glauber heat-bath conditional Gibbs flips:** On each independent set, flips spin $s_i$ with probability $1 / (1 + \exp(\beta \Delta E))$ ($\Delta E = -2 s_i F_i$), yielding exact $\beta \Delta E \to 0$ uniform (`0.5`) and $\beta \Delta E \to +\infty$ zero-$T$ limits.
- **`[-960, 960]` exponent window & `(mantissa, exp2)` $\log_2$-space $\beta$-ladder:** Prevents overflow/underflow across extreme energy scales and replica temperatures.
- **Stateless Philox-4x32-10 RNG** keyed by `(seed, sweep, replica, vertex)`, deterministic per-color pull update of local fields, division-guarded launch bounds (`n * C * Rt <= INT32_MAX`, `C <= reads`), and `SAMPLE_DIST` verified in `r024c` at **`TVD = 0.0125..0.0140`** with bitwise seed determinism.

---

## 7. Native Minor-Embedding, Python `ctypes` & Cloud D-Wave Adapters

### 7.1 C++17 CMR Minor-Embedder & `(topology_hash, hardware_id_hash)` Cache

Mapping a logical variable $i$ onto a connected **chain** $C_i$ of physical qubits on sparse hardware (Chimera, Pegasus, Zephyr) is handled in [minorminer_embed.cpp](../ising/src/minorminer_embed.cpp) (`r024d`):

- **Deterministic Cai–Macready–Roy (CMR) heuristic:** Saturates overlap weights at `kWeightCap = 1e150` so Dijkstra path sums never produce `Inf - Inf = NaN`.
- **$O(1)$ per-context cache:** Keyed strictly on `(topology_hash, hardware_id_hash)` (with pointer stability across cache growth). Repeated 15-step $Ax = b$ solves and 20-step fixed-size LNS runs embed **once** (`embed_calls == 1`).
- **UTC chain strength & `frexp`/`ldexp` autoscale with `0`-ULP clamp:** Computes scaled UTC 2-norm chain strength (`chain_kappa`, default `1.0`), then computes the largest scale factor $s = m \cdot 2^e$ via `frexp`/`ldexp` that fits every bias and coupler into the (possibly asymmetric, e.g., Zephyr `[-2, 1]`) `h_range` / `j_range`. Because floating-point multiplication `s * c` can round 1 ULP past a range boundary, every nonzero scaled entry is clamped directly into `[range[0], range[1]]` (`0`-ULP overflow, valid across `[-1e308, 1e308]` and subnormals). When scaling is applied, `QISING_FLAG_AUTOSCALED` is stamped.
- **Per-spin windowed tie-break unembedding:** Resolves broken chains honestly, reports `chain_break_fraction`, and always evaluates returned `energies` on the original **logical** `(E_0, h, J)`.
- **Main-thread callback dispatch:** `qising_physical_qpu_fn` runs strictly on the caller thread, outside OpenMP regions, with callback and option checks performed even before `nr == 0` / `max_lns_iters == 0` early exits.

### 7.2 Stdlib-Only Python `ctypes` & Lazy D-Wave Adapters

`py/qising/` (`r024d`) requires only the Python standard library (`numpy` / `scipy` are optional zero-copy fast paths; D-Wave SDKs are lazy-loaded):

- **Core binding ([_abi.py](../py/qising/_abi.py), [core.py](../py/qising/core.py), [solvers.py](../py/qising/solvers.py)):** Loads `build/libqising.{dylib,so}` with `ctypes.CDLL` (releasing the GIL during C calls), verifies every `struct_size` at import time (`_layout_check()`), enforces `Handle` borrow counting (Trap `#38`) and strict `Trap #47` `int`/`float`/spin/`dtype` guards, checks CSR length/monotonicity/pattern before calling C, preserves square shape on COO/dense `BQM`, protects `CFUNCTYPE` callbacks with an exception firewall (`BaseException` passthrough + mid-callback `set_physical_qpu` lock), and contains zero `import hyq`.
- **Providers ([py/qising/providers/](../py/qising/providers/__init__.py)):**
  - [DWavePhysicalProvider](../py/qising/providers/dwave_physical.py): reads `nodelist`/`edgelist`/`h_range`/`j_range` once, registers the C callback, and calls raw `sampler.sample_ising` directly (no `EmbeddingComposite` in the inner loop).
  - [LeapHybridProvider](../py/qising/providers/leap_hybrid.py): one-shot passthrough for `bqm` (`LeapHybridSampler`), `cqm` (`LeapHybridCQMSampler`), and `nl` (`LeapHybridNLSampler`), returning `HybridResult`.
  - [MockDWaveTransport](../py/qising/providers/mock_dwave.py): deterministic offline `Zephyr(m, t)` graph generator (with yield defects) backed by `libqising` CPU samplers, enforcing asymmetric `j_range = [-2, 1]` and tracking `sample_calls` alongside `embed_calls` / `cache_hits`.

---

## 8. Live Python Walkthrough (`libqising.dylib`, Verified Output)

All snippets below were executed directly with `PYTHONPATH=py QISING_LIB=$PWD/build/libqising.dylib python`:

```python
import qising
from qising.providers import DWavePhysicalProvider, MockDWaveTransport

print("abi =", qising.abi_version(), "| gpu =", qising.gpu_info()["available"])

# 1. Canonical BQM (3-spin frustrated triangle) + SA
with qising.Context() as ctx:
    with qising.BQM(ctx, h=[-0.2, 0.0, 0.0], J={(0, 1): 1.0, (1, 2): 1.0, (0, 2): 1.0}, vartype="spin") as bqm:
        res_sa = qising.sample(ctx, bqm, backend="cpu_sa", mode="optimize", num_reads=8, num_sweeps=500, seed=7)
        s_best, e_best = res_sa.lowest()
        print("triangle SA:", s_best, "E =", e_best, "flags =", res_sa.flag_names)

# 2. HUBO -> Rosenberg quadratization -> SQA sampling
with qising.Context() as ctx:
    with qising.HUBO(ctx, terms={(0, 1, 2): 1.0, (0, 1): -0.5}, vartype="binary", num_variables=3) as hubo:
        res_h = qising.sample(ctx, hubo, backend="cpu_sqa_pimc", mode="optimize",
                              num_reads=4, num_sweeps=200, penalty_safety=1.25, seed=3)
        print("HUBO SQA:", res_h.lowest(), "flags =", res_h.flag_names)

# 3. SPD linear system: REF_KRYLOV_FP64 honesty control vs. pure discrete trust-region SA
A_spd = [[4.0, 1.0, 0.0], [1.0, 3.0, 1.0], [0.0, 1.0, 2.0]]
b_vec = [1.0, 2.0, 3.0]
with qising.Context() as ctx:
    x_ref, st_ref = qising.solve_linear(ctx, A_spd, b_vec, matrix_type="spd", precond="jacobi",
                                        sample={"backend": "ref_krylov_fp64"})
    x_sa, st_sa = qising.solve_linear(ctx, A_spd, b_vec, matrix_type="spd", precond="jacobi",
                                      encoding="balanced_binary", bits_per_var=6, max_outer_iters=25,
                                      use_line_search=0,
                                      sample={"backend": "cpu_sa", "num_reads": 8, "num_sweeps": 400, "seed": 11})
    print("Krylov:", st_ref, "x =", [round(v, 4) for v in x_ref], "flags =", st_ref.flags)
    print("Ising SA (discrete TR):", st_sa, "x =", [round(v, 4) for v in x_sa], "flags =", st_sa.flags)

# 4. Binary / L0 least squares + Large Neighborhood Search
with qising.Context() as ctx:
    A_ls = [[2.0, 0.0, 1.0], [0.0, 2.0, 1.0], [1.0, 1.0, 0.0]]
    b_ls = [2.0, 0.0, 1.0]
    xb, rnorm, ss_ls = qising.binary_least_squares(ctx, A_ls, b_ls, l0_penalty=0.1,
                                                   backend="cpu_sa", num_reads=8, num_sweeps=300, seed=5)
    print("Binary LS:", xb, "rnorm =", round(rnorm, 6), "flags =", ss_ls.flag_names)
    with qising.BQM(ctx, h=[0.1, -0.2, 0.1, -0.3, 0.2, -0.1],
                    J={(i, i + 1): 0.8 for i in range(5)}, vartype="spin") as chain:
        best_lns = qising.lns(ctx, chain, subproblem_size=3, max_iters=6,
                              backend="cpu_sa", num_reads=4, num_sweeps=150, seed=9)
        print("LNS:", best_lns.lowest(), "accept_rate =", best_lns.mean_accept_rate)

# 5. Offline MockDWaveTransport (Zephyr, asymmetric j_range=[-2, 1]) + embedding cache reuse
with qising.Context() as ctx:
    mock = MockDWaveTransport(m=2, t=4, defect_fraction=0.02, seed=42, num_sweeps=200)
    try:
        prov = DWavePhysicalProvider(sampler=mock, ctx=ctx)
        with qising.BQM(ctx, h=[0.1, -0.1, 0.0, 0.2], J={(0, 1): 1.0, (1, 2): -1.0, (2, 3): 0.5, (0, 3): 0.5}) as bqm1:
            r1 = prov.sample(bqm1, num_reads=4, seed=1)
        with qising.BQM(ctx, h=[-0.3, 0.2, 0.1, -0.1], J={(0, 1): -0.5, (1, 2): 0.7, (2, 3): -0.3, (0, 3): 0.9}) as bqm2:
            r2 = prov.sample(bqm2, num_reads=4, seed=2)
        print("DWave mock r1:", r1.lowest(), "cbf =", r1.chain_break_fraction, "flags =", r1.flag_names)
        print("DWave mock r2:", r2.lowest(), "embed_calls =", prov.embed_calls,
              "cache_hits =", prov.cache_hits, "sample_calls =", mock.sample_calls)
    finally:
        mock._ctx.close()
```

Captured output (Apple Silicon Air, `USE_CUDA=0`):

```text
abi = 1 | gpu = 0
triangle SA: (1, 1, -1) E = -1.2 flags = []
HUBO SQA: ((1, 1, 0), -0.5) flags = ['QUADRATIZED']
Krylov: LinsolveResult(status=0, outer_iters=3, rel_residual=1.360e-16) x = [0.2222, 0.1111, 1.4444] flags = 64
Ising SA (discrete TR): LinsolveResult(status=0, outer_iters=9, rel_residual=6.920e-11) x = [0.2222, 0.1111, 1.4444] flags = 0
Binary LS: [1, 0, 0] rnorm = 0.0 flags = ['PRESOLVED']
LNS: ((-1, 1, -1, 1, -1, 1), -5.0) accept_rate = 1.0
DWave mock r1: ((-1, 1, 1, -1), -2.4) cbf = 0.0 flags = ['EMBEDDED']
DWave mock r2: ((1, 1, -1, -1), -2.5) embed_calls = 1 cache_hits = 1 sample_calls = 2
```

Notice `r1` fits inside `h_range = [-4, 4]` and `j_range = [-2, 1]` without scaling (`flags = ['EMBEDDED']`). When biases or couplers exceed the hardware limits (e.g., `h[0] = 6.0`, `J[(0, 1)] = 5.0`, `J[(1, 2)] = -3.0`), `libqising` autoscales and clamps within 0 ULPs, reporting `flags = ['EMBEDDED', 'AUTOSCALED']` (verified live: `((-1, 1, 1, -1), -14.3)`, `cbf = 0.0`).

---

## 9. Shipped Verification Summary (`r024a`–`r024d`)

| Round | Scope | Closed Synthesis Verification |
|---|---|---|
| [`r024a`](../agent_notebook/rounds/r024a-ising-core-cpu/04_aufhebung/output/synthesis.md) | `core.h`, BQM/HUBO, QPBO, CPU SA/Tabu/SQA | `RE-AUDIT #2 PASS (0/0/0)`; Air `542/0` + UBSan, `laptop-01` GCC 11.4 OpenMP ASan/UBSan/LSan, `laptop-02` Clang 21 ASan; `0` QPBO violations in `520k` multi-scale models; `OMP 1/4/16` bitwise identical |
| [`r024b`](../agent_notebook/rounds/r024b-ising-linear-lns/04_aufhebung/output/synthesis.md) | `solvers.h`, `linsolver`, `krylov_ref`, `discrete_ls`, `lns` | `RE-AUDIT #3 PASS (0/0/0)`; `52/0`, `0` sanitizer/leak errors on Air (`+UBSan`) & `laptop-01` (`ASan+UBSan+LSan`, `OMP 1==4`) |
| [`r024c`](../agent_notebook/rounds/r024c-ising-cuda-kernels/04_aufhebung/output/synthesis.md) | `gpu_ising.cu` (`bSB`/`dSB`/factored SpMM/`CUDA_PT`) | `RE-AUDIT #1 PASS (0/0/0)`; Air stub `2/2`, `laptop-01 sm_86` `17/17`, `test_ising_cuda 53/0`, `memcheck 0 errors / 0 leaked`, `PT SAMPLE_DIST TVD = 0.0125..0.0140` |
| [`r024d`](../agent_notebook/rounds/r024d-ising-embed-py-dwave/04_aufhebung/output/synthesis.md) | CMR minor-embedder, `EXT_PHYSICAL_QPU`, `py/qising/` + D-Wave adapters | `RE-AUDIT #2 PASS (0/0/0)`; `46/46` on `laptop-01` (`ASan+UBSan+LSan`), `45/46` on Air (`scipy 1.14.0` setter note), `0` sanitizer/leak errors, `43/43` exported symbols strictly `qising_*` |

See [glossary/ising.md](../glossary/ising.md) for the complete symbol card, [map/objects/ising/CONTEXT.md](../map/objects/ising/CONTEXT.md) for `path:line` internals, and hands-on notebooks [4.13](jupyter_tutorials/13_ising_qubo_hubo_boltzmann_dwave.ipynb) & [4.14](jupyter_tutorials/14_ising_linear_systems_l0_lns.ipynb) (indexed in [jupyter_tutorials/](jupyter_tutorials/CONTEXT.md)).

---

## Quick Check

1. Why must `qising` unconditionally bypass QPBO roof-duality presolve and 1-flip greedy polish (and read out fixed Trotter slice $\tau = 0$ in `CPU_SQA_PIMC`) when `mode == QISING_MODE_SAMPLE_DIST`?
2. When solving an SPD linear system $Ax = b$ via Ising defect correction, why does `qising` assemble the coupler matrix $J$ only once at $k = 0$, default to `use_line_search = 0`, and use the Ritz form $\frac{1}{2} x^T A x - b^T x$ instead of $\frac{1}{2}\|Ax - b\|_2^2$?
3. Why does `EXT_PHYSICAL_QPU` clamp nonzero entries after `frexp`/`ldexp` autoscaling, and why is the embedding cache keyed on `(topology_hash, hardware_id_hash)`?

<details>
<summary>Show answers</summary>

*1. Roof-duality presolve, greedy polish, and taking $\arg\min_\tau E_{\text{cl}}(s_{:,\tau})$ only preserve or lower ground-state energy—they destroy excited-state Boltzmann and TFIM probabilities. `SAMPLE_DIST` must return an unbiased distribution, so presolve and polish are disabled and PIMC reads the fixed slice $\tau = 0$ at constant $(\beta, \Gamma)$.*

*2. In the Ritz form, $J$ depends only on $A$ and the encoding weights $w_a$, while outer residual updates $r^{(k)}$ enter only $h^{(k)}$ and $E_0^{(k)}$—avoiding repeated $J$ assembly (and embedding cache misses). Using Ritz instead of normal equations $A^T A$ avoids squaring $\kappa(A)$ and preserves 1-hop CSR sparsity. Defaulting to `use_line_search = 0` (`flags = 0`) keeps acceptance purely discrete unless the caller opts into `QISING_FLAG_LINE_SEARCH`.*

*3. Multiplying by a scaled factor `s * c` in binary64 can round 1 ULP past a hardware range edge (such as Zephyr `j_range = [-2, 1]`), so clamping nonzero scaled entries into `[range[0], range[1]]` prevents rejection by strict hardware checks. Keying the cache on `(topology_hash, hardware_id_hash)` ignores changing `(h, J)` values and heap pointers so repeated $Ax = b$ and fixed-size LNS calls hit in $O(1)$ (`embed_calls == 1`).*

</details>
