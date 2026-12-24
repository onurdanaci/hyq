# alg — pure ask/feed C state machines for VQE, VQLS, SKQD, RT-QKLS, HHL, Quantum Kernels, and QAOA

One job: implement all seven hybrid quantum algorithm families and their equal-budget honesty controls strictly against `core.h` and `opt.h`.

## Inputs
- Reference (every run): `../include/hyq/core.h`
- Reference (every run): `../include/hyq/opt.h`
- Reference (every run): `../include/hyq/alg.h`
- Reference (every run): `../include/hyq/qaoa.h`
- Reference (every run): `../_shared/abi-rules.md`
- Reference (every run): `../_shared/honesty-rules.md`
- Reference (every run): `../_shared/traps.md`

Do NOT load: `device.h`, `compile/`, `sim/`, `py/`, or `_shared/blueprint.md`.

## Process
1. **Phase 2 (`VQE`, `VQLS`, `SKQD`):**
   - `VQE`: direct `<H>` (`shots=0`, $O(M)$ array lookups in PTM simulator) and QWC clique `tail` sampling + exponential ZNE (`HYQ_ZNE_EXPONENTIAL` / `HYQ_ZNE_EXP_ASYMPTOTIC`).
   - `VQLS`: single-bond `RY-CZ` ansatz (Trap #1 — full `CZ` layers fail on both 3Q and 4Q!), $2^n$ `tail` tomography, leading-eigenvector purification (cuts 3Q state error `0.037 -> 0.005` exact-shots and `0.066 -> 0.019` at 2,000 shots), exact Jacobian -> `hyq_gauss_newton_step`, spectral padding, residual refinement, and strongest-coupling-first order if optional classical pre-reduction is enabled (Trap #18).
   - `SKQD`: Trotterized `HYQ_PAULI_ROT` evolutions, symmetry `(mask, popcount)` filtering, sparse Lanczos solver.
2. **Phase 3 (`RT-QKLS`, `HHL`, `Quantum Kernels`):**
   - `RT-QKLS`: Hadamard overlap matrices $(S_{jk}, H_{jk})$ + SVD threshold regularization (ZNE off by default, Trap #9).
   - `HHL`: QPE + reciprocal ancilla rotation + `HYQ_COUNTS` post-selection (noiseless + noisy IBM decay curve).
   - `Quantum Kernels`: (a) `HYQ_KERNEL_FIDELITY` Gram matrix + PSD clip + C KRR/SVM, (b) `HYQ_KERNEL_PROJECTED` $O(N)$ 1-local Pauli RBF kernel, and (c) `HYQ_KERNEL_SWAP_CLASSIFIER` (**Blank et al. arXiv:1909.02611** weighted $n$-copy swap-test / Helstrom $\langle Z_{\mathrm{anc}} Z_{\mathrm{label}} \rangle$ classifier without post-selection, benchmarked against `ibmq-ourense-2019-09-29` curve $a_{\mathrm{sim}} \approx 0.8213$).
3. **Phase 9 (`QAOA`):**
   - `QAOA` (`../include/hyq/qaoa.h`): diagonal cost-Hamiltonian ansatz with `HYQ_QAOA_MIXER_X` or Hamming-weight-preserving `HYQ_QAOA_MIXER_XY_RING`, paired with `hyq_qaoa_eval_cost` and optimizer-driven ask/feed execution.

## Docs & Glossary
- [Wiki 06 — Optimizers & Hybrid Algorithms](../wiki/06-optimizers-and-algorithms.md)
- [Glossary — Algorithms](../glossary/algorithms.md)

## Outputs
- `libhyq_alg` -> `../build/`

## Check
Passes every quantitative threshold in `_shared/blueprint.md` Table 10.1 with `core.h` unchanged since Phase 0 and zero `#include` boundary leaks.
