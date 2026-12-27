# 12 — Ising, QUBO, HUBO & D-Wave Annealing (`qising`)

> **Draft status (`r024e` Wave 1):** Live executable Python snippets and benchmark numbers will be added in Wave 2 after `r024a`–`r024d` close.

In Chapters [01](01-architecture-and-abi.md)–[11](11-excited-states-varqite-and-shadow-adapt.md) we worked inside the **gate-model** `hyq` engine (`HYQ_ABI = 3`): quantum circuits built from 1Q/2Q unitaries, density matrices, Pauli PTMs, classical shadows, and cloud gate-based QPUs.

Not every problem is naturally expressed as a gate circuit. Combinatorial optimization, sparse quadratic/higher-order binary models, Boltzmann sampling, and certain linear-algebra formulations map directly to **classical and quantum-annealing Ising spin glasses**. Rather than forcing annealing types into `hyq`'s gate-model ABI, Phase 14 introduces a completely independent **sibling library**, `qising` (`QISING_ABI = 1`), with zero compile-time or runtime coupling to `hyq`.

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
| Shared library | `build/libhyq.{dylib,so}` | `build/libqising.{dylib,so}` (independent build) |
| GPU acceleration | `sim/` CUDA FP64 (SV, PTM, `SUPEROP_2N`, trajectories) | `ising/src/gpu_ising.cu` CUDA `bSB`/`dSB` & colored `PT` |
| Honesty control | Exact statevector / equal-budget classical baselines | `REF_KRYLOV_FP64` (PCG / CGLS with same preconditioner) |
| Python bindings | `py/hyq/` (stdlib `ctypes`, lazy QPU providers) | `py/qising/` (stdlib `ctypes`, lazy `dwave-system` / `dwave-optimization`) |

> **Why separate libraries?** Gate-model simulation and annealing solvers share almost no data structures. Keeping `qising` separate keeps `include/hyq/` frozen at `HYQ_ABI = 3`, allows both `libhyq.so` and `libqising.so` to coexist in the same process on separate CUDA streams, and prevents accidental header or Python-dependency bleed.

---

## 2. Canonical Hamiltonian, QUBO Bijection & HUBO Quadratization

### 2.1 Ising–QUBO Bijection and Exact Offset Tracking

Every quadratic model in `qising` maps losslessly to the **canonical Ising Hamiltonian**:

$$E(s) = E_0 + \sum_{i=0}^{n-1} h_i s_i + \sum_{0 \le i < j < n} J_{ij} s_i s_j, \qquad s_i \in \{-1, +1\}.$$

Binary QUBO variables $x_i \in \{0, 1\}$ connect via the exact bijection:

$$s_i = 2 x_i - 1, \qquad x_i = \frac{1 + s_i}{2}.$$

Two subtle rules protect exactness when assembling models in `bqm_hubo.cpp` (`r024a`):

1. **Duplicate merging & self-terms:** In binary variables $x_i^2 = x_i$ (a diagonal QUBO term folds into the linear bias). In Ising spins $s_i^2 = 1$ (a self-coupler folds directly into the constant offset $E_0$).
2. **Exact FP64 `offset_E0`:** Constant energy shifts are never dropped or accumulated in FP32. Every QUBO-to-Ising conversion, presolve fold-back, and reported energy keeps `offset_E0` in full FP64 precision.
3. **Canonical `topology_hash`:** Alongside the upper-triangular COO and symmetric CSR storage, `qising` computes a canonical 64-bit `topology_hash` strictly over `(n, row_ptr, col_ind)`—never over `(h, J)` magnitudes or heap pointers (avoiding the pointer-key trap documented in [traps.md](../_shared/traps.md)). That hash later powers $O(1)$ minor-embedding cache hits.

### 2.2 Native Hypergraph HUBO vs. Rosenberg Quadratization

A **Higher-Order Unconstrained Binary Optimization (HUBO)** model includes $k$-local interaction terms $c_t \prod_{i \in t} x_i$ with $|t| \ge 3$ (e.g., cubic or quartic terms). Quantum annealers and pairwise Ising samplers only natively accept degree-2 couplers $J_{ij}$, so `qising` supports two paths:

- **Native hypergraph evaluation:** In `QISING_MODE_SAMPLE_DIST` (exact distribution sampling), `qising` evaluates the true $k$-local hypergraph energy directly with zero auxiliary variables or distortion.
- **Rosenberg quadratization (`to_bqm_rosenberg`):** To solve a HUBO on a pairwise BQM/Ising backend, a repeated product pair $x_u x_v$ is replaced by an auxiliary binary variable $z_{uv} \in \{0, 1\}$ enforced by a quadratic penalty:

$$P(x_u, x_v, z_{uv}) = \Lambda_{uv}\,(x_u x_v - 2 x_u z_{uv} - 2 x_v z_{uv} + 3 z_{uv}).$$

Notice that $P = 0$ whenever $z_{uv} = x_u x_v$ and $P \ge \Lambda_{uv}$ whenever $z_{uv} \ne x_u x_v$. To guarantee that violating the constraint can never lower the total energy below the true ground state, `qising` computes:

$$\Lambda_{uv} = \text{penalty\_safety} \sum_{t \ni \{u,v\}} |c_t| + \epsilon,$$

with default `penalty_safety = 1.25` (so $\Lambda_{uv} > 1.25 \sum |c_t|$), rejects `penalty_safety <= 0` with `QISING_E_ARG` (never silently accepting `strength = 0`), and stamps `QISING_FLAG_QUADRATIZED` on the resulting BQM/SampleSet.

---

## 3. Boros–Hammer–Sun QPBO Roof-Duality Presolve

Before spending sampler sweeps on an optimization problem, **Quadratic Pseudo-Boolean Optimization (QPBO)** roof duality asks: *can we prove mathematically via max-flow that certain spins take the same value in every optimal solution?*

### 3.1 The $(2n+2)$-Node Skew-Symmetric Flow Network

For an $n$-spin Ising model, `presolve_qpbo.cpp` (`r024a`) builds a directed flow network on $V = \{S, T\} \cup \{v_i, \bar{v}_i\}_{i=0}^{n-1}$ with exact skew-symmetric arc capacities:

| Term | Condition | Directed Arcs Added |
|---|---|---|
| Linear bias $h_i s_i$ | $h_i > 0$ | $S \to v_i$, $\bar{v}_i \to T$ |
| Linear bias $h_i s_i$ | $h_i < 0$ | $v_i \to T$, $S \to \bar{v}_i$ |
| Ferromagnetic $J_{ij} s_i s_j$ | $J_{ij} < 0$ | $v_i \leftrightarrow v_j$, $\bar{v}_i \leftrightarrow \bar{v}_j$ |
| Antiferromagnetic $J_{ij} s_i s_j$ | $J_{ij} > 0$ | $\bar{v}_i \leftrightarrow v_j$, $v_i \leftrightarrow \bar{v}_j$ |

To guard against floating-point roundoff destroying flow symmetry, the network is pre-scaled by $M = \max(|h|, |J|)$ (short-circuiting to `0` fixed spins if $M = 0$), and open residual arcs are thresholded at `64 * DBL_EPSILON * M`.

### 3.2 Mandatory Residual Symmetrization & Fold-Back

Running Dinic's max-flow alone can leave slightly asymmetric residual capacities due to path-ordering and floating-point arithmetic. Before extracting strong persistences (Tarjan strongly connected components / reachability from $S$), `qising` **symmetrizes the residual graph**:

$$c_f^{\text{sym}}(u \to w) = \frac{1}{2}\big(c_f(u \to w) + c_f(\bar{w} \to \bar{u})\big).$$

Fixed spins are then folded back exactly into a reduced problem on the remaining $n_{\text{rem}}$ variables: fixed–fixed pairs are added **once** into $E_0'$, fixed–free interactions shift the remaining linear biases, and the degenerate case $n_{\text{rem}} = 0$ terminates cleanly without launching any sweeps.

> **Strict `QISING_MODE_SAMPLE_DIST` bypass:** Roof-duality presolve preserves the *ground state*, NOT excited-state Boltzmann weights! In `QISING_MODE_SAMPLE_DIST`, `qising` unconditionally skips QPBO (`vars_fixed_presolve = 0`, `QISING_FLAG_PRESOLVED` unset) even if the caller passed `use_presolve = 1`.

---

## 4. Deterministic CPU Samplers

All CPU samplers live in `ising/src/samplers_cpu.cpp` (`r024a`) and share two determinism guarantees:

- **Thread-count-invariant RNG:** SplitMix64 keyed per `(base_seed, read_id)`, so outputs are bitwise identical across `OMP_NUM_THREADS=1, 4, 16`.
- **Mode-gated 1-flip greedy polish:** Local greedy descent runs **only** when `mode == QISING_MODE_OPTIMIZE && greedy_polish == 1`. It is strictly forbidden in `QISING_MODE_SAMPLE_DIST`, which must preserve exact thermal/quantum probabilities.

### 4.1 `CPU_SA` and `CPU_TABU`

- **`CPU_SA` (Simulated Annealing):** When `beta_min` or `beta_max` is `<= 0`, the solver samples 64 random spin states and calibrates a geometric inverse-temperature ($\beta$) ladder automatically from the 5th and 95th percentiles of nonzero single-flip $|\Delta E|$. Each proposed flip uses an $O(\text{deg})$ incremental local-field cache $F_k = h_k + \sum_\ell J_{k\ell} s_\ell$.
- **`CPU_TABU` (MST2-Style Tabu Search):** Multi-start tabu search maintaining per-spin tenure restrictions (preventing short-term cycles) combined with an aspiration criterion that overrides tabu status when a move beats the best energy seen so far.

### 4.2 `CPU_SQA_PIMC` (Path-Integral Monte Carlo with Worldline Clusters)

Simulated Quantum Annealing models the transverse-field Ising model (TFIM), $\hat{H} = \hat{H}_{\text{cl}} - \Gamma \sum_i \hat{\sigma}_i^x$, by mapping one $n$-spin quantum system to $P$ periodic classical **Trotter slices** (`trotter_slices`, default `16`). Each physical spin becomes a closed 1D ring of $P$ slice replicas coupled by the transverse field $\Gamma$.

Instead of single-spin flips along the imaginary-time ring (which freeze as $\Gamma \to 0^+$), `qising` uses **1D Swendsen–Wang worldline cluster updates** connecting aligned neighboring slices $\tau$ and $\tau + 1$ with bond probability:

$$p_{\text{bond}} = 1 - \tanh\!\left(\frac{\beta \Gamma}{P}\right) = \frac{2}{e^{2x} + 1}, \qquad x = \frac{\beta \Gamma}{P}.$$

Writing $p_{\text{bond}}$ as $2/(e^{2x}+1)$ eliminates the classic $\ln \tanh(\beta\Gamma/P)$ singularity as $\Gamma \to 0^+$ (and cleanly sets the coupling to zero when $P = 1$). Notice the critical mode distinction:

- **`QISING_MODE_OPTIMIZE`:** Anneals $\Gamma \to 0$ and returns the best classical slice $\arg\min_\tau E_{\text{cl}}(s_{:,\tau})$.
- **`QISING_MODE_SAMPLE_DIST`:** Holds $(\beta, \Gamma)$ fixed across burn-in and thinning, and reads out **fixed slice $\tau = 0$** (never $\arg\min_\tau$, which would bias the sample toward low-energy fluctuations).

---

## 5. Continuous $Ax = b$, Discrete/$L_0$ Least Squares & LNS

### 5.1 SPD Ritz vs. General Least Squares

To solve a sparse linear system $Ax = b$ (`r024b`), `linsolver.cpp` picks the variational functional matching matrix symmetry:

- **SPD (`QISING_MATRIX_SPD`):** Minimize the **Ritz quadratic** $\frac{1}{2} x^T A x - b^T x$. Never form the normal equations $A^T A$, which squares the condition number from $\kappa(A)$ to $\kappa(A)^2$ and destroys 1-hop CSR sparsity.
- **General / rectangular (`QISING_MATRIX_GENERAL`):** Minimize $\frac{1}{2}\|Ax - b\|_2^2$.

### 5.2 Binary Spin Encodings

Each continuous correction coordinate $u_p$ inside a trust-region box of half-width $\Delta_k$ is encoded using $B$ spins $s_{p,a} \in \{-1, +1\}$ ($\alpha(p,a) = pB + a$):

$$u_p = c + \sum_{a=0}^{B-1} w_a s_{p,a}.$$

| Encoding | Allowed Width $B$ | Offset $c$ & Weights $w_a$ | Trade-off |
|---|---|---|---|
| `BALANCED_BINARY` | $2 \le B \le 53$ | $c = -2^{-B}$, $w_0 = -\tfrac{1}{2}$, $w_a = 2^{-(a+1)}$ ($a \ge 1$) | Exponential dynamic range in few spins; exact `0.0` at all-`-1`; coupler ratio scales as $2^{2B}$ (harder for analog QPUs). Rejects $B < 2$ or $B > 53$ with `QISING_E_ARG`. |
| `EQUAL_WEIGHT` | $B \ge 1$ (practically $B \in \{1..3\}$ for compact spin counts) | $c = 0$, $w_a = 1/B$ | Unit coupler ratio (friendly to finite-precision annealers); exact ternary $\{-1, 0, +1\}$ at $B = 2$. |

### 5.3 Invariant-$J$ Trust-Region Defect Correction

At outer iteration $k$, the solver looks for a correction $u^{(k)}$ reducing the defect residual $r^{(k)} = b - A x^{(k)}$:

$$x^{(k+1)} = x^{(k)} + \Delta_k u^{(k)}.$$

Because the coupling matrix $J$ depends **only** on $A$ and the encoding weights $w_a$, `linsolver.cpp` assembles $J$ **once per solve** at $k = 0$ ($J_{\alpha(p,a),\alpha(p,b)} = A_{pp} w_a w_b$ for $a < b$, and $J_{\alpha(p,a),\alpha(q,b)} = A_{pq} w_a w_b$ for $p < q$). Every subsequent outer iteration updates **only** the linear biases and constant offset via `qising_bqm_update_linear_and_offset`:

$$h_{\alpha(p,a)}^{(k)} = w_a \left(c \sum_q A_{pq} - \frac{r_p^{(k)}}{\Delta_k}\right), \qquad E_0^{(k)} = \frac{1}{2} c^2 \sum_{p,q} A_{pq} + \frac{1}{2}\!\left(\sum_a w_a^2\right)\!\sum_p A_{pp} - c \sum_p \frac{r_p^{(k)}}{\Delta_k}.$$

Key numerical safeguards:
- **Zero-RHS guard before division:** If $\|r^{(0)}\|_2 \le \text{atol} + \text{rtol}\|b\|_2$, return immediately with `outer_iters = 0` and `rel_residual = 0.0`.
- **Cauchy initial box:** $\Delta_0 = \max(\alpha_{\text{cauchy}}\|g_0\|_\infty, \text{rel\_tol}\|\hat{b}\|_\infty)$.
- **Discrete acceptance by default (`use_line_search = 0`):** Accept $x^{(k+1)}$ iff $\tilde{f}_k(u^{(k)}) < 0$ (recomputing $r = b - Ax$ directly); otherwise reject and halve $\Delta_k$. Opt-in continuous line search (`use_line_search = 1`) stamps `QISING_FLAG_LINE_SEARCH` so benchmarks stay transparent.

### 5.4 `REF_KRYLOV_FP64` Honesty Control

Every Ising linear-system benchmark must compare against an equal-footing classical baseline. `krylov_ref.cpp` provides `QISING_BACKEND_REF_KRYLOV_FP64`—FP64 PCG (for SPD) and CGLS (for General)—sharing the **exact same** Jacobi / `IC(0)` preconditioner and CSR workspace (stamping `QISING_FLAG_EXACT_REF`).

- If `IC(0)` encounters a pivot breakdown, it retries with a Manteuffel diagonal shift $A + \alpha\operatorname{diag}(A)$ (up to 6 doublings, stamping `QISING_FLAG_IC0_SHIFTED`) or falls back to Jacobi.
- Any non-positive curvature $p^T A p \le 0$ ($p \ne 0$) returns `QISING_E_NUMERIC` immediately.
- Dense $L^{-1} A L^{-T}$ is **never** formed for the QUBO encoding (that would destroy sparsity); `IC(0)` stays in `REF_KRYLOV_FP64` / outer smoothing while QUBO uses sparsity-preserving Jacobi equilibration.

### 5.5 Discrete / $L_0$ Least Squares & LNS

- **Binary / $L_0$ least squares (`discrete_ls.cpp`):** Assembles the exact QUBO/Ising form of $\frac{1}{2}\|Ax - b\|_2^2 + \lambda\|x\|_0$ with QPBO roof-duality presolve for sparse binary recovery.
- **Large Neighborhood Search (`lns.cpp`):** When an Ising instance exceeds what a single annealer/solver call can comfortably tackle, LNS initializes an incumbent $s_{\text{best}}$, picks a subproblem of size $k \le \text{subproblem\_size}$ via frustrated-spin / high-gain BFS, folds all complement spins into reduced $(\tilde{h}, \tilde{E}_0)$, solves the $k$-spin subproblem, splices in any improvement, and polishes once when `OPTIMIZE`.

---

## 6. Stream-Isolated CUDA Acceleration (`bSB`, `dSB`, `CUDA_PT`)

On NVIDIA GPUs (targeted at `sm_86` RTX 3050 Ti in Phase 14, `r024c`), `ising/src/gpu_ising.cu` provides three accelerated backends while keeping CPU-only builds clean via `gpu_stub.c` (returning `QISING_E_UNSUPPORTED`).

### 6.1 Stream Isolation & Pre-Flight VRAM Guard

To coexist safely in the same process as `libhyq.so` (which runs its own CUDA FP64 simulation kernels), `qising` creates a dedicated non-blocking stream (`cudaStreamCreateWithFlags(&stream, cudaStreamNonBlocking)`, or adopts caller-supplied `opts->cuda_stream`), binds **both** `cusparseSetStream` and `cublasSetStream` to it, never touches legacy default stream `0`, and saves/restores `cudaGetDevice()`.

Before allocating device buffers, `qising` queries `cudaMemGetInfo` and `cusparseSpMM_bufferSize` and requires overflow-checked total bytes $\le \min(\text{free\_vram} - 128\text{ MiB},\; \text{vram\_limit\_bytes})$, otherwise returning `QISING_E_MEMORY` cleanly without poisoning the context.

### 6.2 `CUDA_BSB` & `CUDA_DSB` (Simulated Bifurcation)

Simulated Bifurcation evolves coupled continuous oscillators $(x_{i,r}, y_{i,r})$ across $R$ parallel replicas toward $\pm 1$ attractors. Three details make `qising`'s implementation exact:

1. **Homogenized auxiliary spin $x_{\text{aux}, r}$:** Linear biases $h_i$ are encoded via one extra spin per replica—adding $+h_i \phi(x_{\text{aux}, r})$ in the Euler update and evolving $y_{\text{aux}, r}$ with $\sum_i h_i \phi(x_{i,r})$—requiring **zero CSR rebuild** when $h$ changes. Output spins are gauge-inverted via $s_{i,r} = \operatorname{sgn}(x_{\text{aux}, r})\operatorname{sgn}(x_{i,r})$.
2. **12-step operator-norm $c_0$:** The coupling step scale uses 12 steps of power iteration on the operator norm,
   $$\sigma_{\max} = \frac{\|J_{\text{hom}} v^{(12)}\|_2}{\|v^{(12)}\|_2}, \qquad c_0 = \frac{0.5}{\max(\sigma_{\max}, 10^{-12})},$$
   (never the Rayleigh quotient $v^T J v$, which can underestimate indefinite spectra; zero norm yields $c_0 = 0$).
3. **Factored SpMM diagonal correction (`factored_cuda_sb == 1`):** For continuous $Ax = b$ problems, expanding $J = W^T A W$ densely wastes memory. Instead, `qising` contracts $U = W \phi(X) \in \mathbb{R}^{m \times R}$, runs `cusparseSpMM` $Y = A U$, and **subtracts the diagonal self-term** $-A_{pp} w_a^2 \phi(X_{\alpha(p,a), r})$ inside the fused broadcast+Euler kernel so hollow-diagonal Ising dynamics match explicit $J_{\text{mat}}$ identically.

Inner dynamics may run in FP32 (stamped `QISING_FLAG_FP32_DYNAMICS`), while all reported final energies $E(s)$ are evaluated in **FP64**.

### 6.3 Welsh–Powell Graph-Colored `CUDA_PT`

Naive parallel GPU updates of neighboring spins break detailed balance. `CUDA_PT` partitions spins into independent sets using host **Welsh–Powell greedy graph coloring** and launches one kernel per color class on `ctx->stream`:

- Stateless **Philox-4x32-10** RNG keyed by `(seed, sweep, chain, vertex)`.
- $O(1)$ incremental local-field cache and zero-copy `beta`-index replica swaps every 10 sweeps.
- Auto-calibrated $\beta$-ladder when `<= 0`, and strict `QISING_MODE_SAMPLE_DIST` bypass (no presolve, no greedy polish).

---

## 7. Native Minor-Embedding, Python `ctypes` & Cloud D-Wave Adapters

### 7.1 C++17 CMR Minor-Embedder & `(topology_hash, hardware_id_hash)` Cache

Physical quantum annealers (such as D-Wave Pegasus or Zephyr graphs) have sparse connectivity and occasional yield defects. Mapping a dense logical variable $i$ onto a connected **chain** $C_i$ of physical qubits is called **minor-embedding** (`ising/src/minorminer_embed.cpp`, `r024d`):

- **Deterministic Cai–Macready–Roy (CMR) heuristic:** Iteratively routes shortest paths across hardware qubits while saturating overlap weights $\alpha^{\text{occ}(q)}$ below `1e150` (preventing `Inf - Inf = NaN` inside Dijkstra).
- **$O(1)$ context cache:** Embeddings are cached inside `qising_context_t` keyed strictly on `(topology_hash, hardware_id_hash)`—no `(h, J)` magnitudes and no heap pointers—so a 15-iteration $Ax = b$ solve or 20-step fixed-size LNS run embeds **once** (`embed_calls == 1`).
- **UTC chain strength & asymmetric `j_range`:**
  $$J_{\text{chain},i} = \max\!\left(\kappa_{\text{utc}}\sqrt{\sum_{j \sim i} J_{ij}^2},\; 0.5 |h_i|\right)$$
  (with floor `1.0` when both terms vanish and $|C_i| \ge 2$). During `auto_scale` (`QISING_FLAG_AUTOSCALED`), asymmetric hardware limits such as `[-2.0, +1.0]` on Zephyr are respected directly.
- **Honest unembedding:** Disagreements inside a chain are resolved by majority vote, breaking 50/50 ties via ascending-index greedy logical $\Delta E_i$ minimization (keyed RNG on exact `0.0` tie). `chain_break_fraction` is reported per read, and final `energies` are **always** evaluated on the original logical `(E_0, h, J)`.
- **Callback thread safety:** Physical QPU callbacks (`qising_physical_qpu_fn`) are invoked strictly on the **main thread**, outside OpenMP parallel regions and C++ mutexes.

### 7.2 Stdlib-Only Python `ctypes` & Cloud Adapters

`py/qising/` (`r024d`) mirrors `hyq`'s clean zero-dependency philosophy:

- **Core binding:** Loads `build/libqising.{dylib,so}` via `ctypes.CDLL` (releasing the GIL on every C call), runs import-time `_layout_check()` asserting `struct_size == ctypes.sizeof(T)`, uses `Handle` borrow counting (Trap `#38`) and strict `bool` guards (Trap `#47`), wraps `CFUNCTYPE` callbacks in an exception firewall (returning `QISING_E_BACKEND` and re-raising `_last_exc` on the Python side instead of silently returning `QISING_OK`), and pins contiguous `numpy`/`scipy.sparse.csr_matrix` buffers in a local tuple across the C call with a bitwise-matching pure-Python fallback.
- **Lazy D-Wave & hybrid adapters:** Optional cloud SDKs (`dwave-system`, `dwave-cloud-client`, `dwave-optimization`, `dimod`) are imported lazily only when constructed:
  - `DWavePhysicalProvider` (`py/qising/providers/dwave_physical.py`): reads `nodelist`/`edgelist` once, registers the C callback, and calls raw `sampler.sample_ising` (zero `EmbeddingComposite` inside the inner loop).
  - `LeapHybridProvider` (`py/qising/providers/leap_hybrid.py`): one-shot passthrough for `BQM` (`LeapHybridSampler`), `CQM` (`LeapHybridCQMSampler`), and `NL` (`LeapHybridNLSampler`).
  - `MockDWaveTransport` (`py/qising/providers/mock_dwave.py`): deterministic offline `Zephyr(m)` graph generator (with optional yield-defect mask) backed by `libqising` CPU samplers, enforcing asymmetric `j_range = [-2, 1]` and counting `embed_calls` / `sample_calls`.

---

## 8. Live Python Walkthrough (Pending `r024d`)

> **Pending `r024d` completion:** Executable Python snippets (`py/qising/`), verified console outputs, and CPU (`Air`) vs. GPU (`laptop-01` RTX 3050 Ti) benchmarks will be populated here in **`r024e` Wave 2**, alongside interactive Notebooks `4.13` (`13_ising_qubo_hubo_boltzmann_dwave.ipynb`) and `4.14` (`14_ising_linear_systems_l0_lns.ipynb`).

---

## Quick Check

1. Why must `qising` unconditionally bypass QPBO roof-duality presolve and 1-flip greedy polish (and read out fixed Trotter slice $\tau = 0$ in `CPU_SQA_PIMC`) when `mode == QISING_MODE_SAMPLE_DIST`?
2. When solving an SPD linear system $Ax = b$ via Ising defect correction, why does `qising` assemble the coupler matrix $J$ only once at $k = 0$ and use the Ritz form $\frac{1}{2} x^T A x - b^T x$ instead of $\frac{1}{2}\|Ax - b\|_2^2$?
3. Why does `CUDA_BSB`/`CUDA_DSB` estimate the spectral scale $c_0$ via 12 steps of operator-norm power iteration $\sigma_{\max} = \|J_{\text{hom}} v^{(12)}\|_2 / \|v^{(12)}\|_2$ instead of a Rayleigh quotient $v^T J v$, and why is the embedding cache keyed on `(topology_hash, hardware_id_hash)`?

<details>
<summary>Show answers</summary>

*1. Roof-duality presolve, greedy polish, and taking $\arg\min_\tau E_{\text{cl}}(s_{:,\tau})$ only preserve or lower ground-state energy—they destroy excited-state Boltzmann and TFIM probabilities. `SAMPLE_DIST` must return an unbiased distribution, so presolve and polish are disabled and PIMC reads the fixed slice $\tau = 0$ at constant $(\beta, \Gamma)$.*

*2. In the Ritz form, $J$ depends only on $A$ and the encoding weights $w_a$, while outer residual updates $r^{(k)}$ enter only $h^{(k)}$ and $E_0^{(k)}$—avoiding repeated $J$ assembly (and embedding cache misses). Using Ritz instead of normal equations $A^T A$ also avoids squaring the condition number from $\kappa(A)$ to $\kappa(A)^2$ and keeps 1-hop CSR sparsity.*

*3. A Rayleigh quotient $v^T J v$ can cancel across positive and negative eigenvalues of an indefinite symmetric matrix and underestimate the spectral radius, causing Euler divergence. Keying the embedding cache strictly on `(topology_hash, hardware_id_hash)` ignores changing `(h, J)` magnitudes and heap pointers so repeated $Ax = b$ and fixed-size LNS calls hit in $O(1)$ (`embed_calls == 1`).*

</details>
