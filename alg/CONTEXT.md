# alg — pure ask/feed C state machines for VQE, VQLS, SKQD, RT-QKLS, HHL, Quantum Kernels, QAOA, and DQE

One job: implement all eight hybrid quantum algorithm families and their equal-budget honesty controls strictly against `core.h` and `opt.h`.

## Inputs
- Reference (every run): `../include/hyq/core.h`
- Reference (every run): `../include/hyq/opt.h`
- Reference (every run): `../include/hyq/alg.h`
- Reference (every run): `../include/hyq/qaoa.h`
- Reference (every run): `../include/hyq/opt_ext.h`
- Reference (every run): `../include/hyq/grad.h`
- Reference (every run): `../include/hyq/dqe.h`
- Reference (every run): `../include/hyq/cut.h`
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
4. **Phase 15 (`r025b`, `grad.h`):**
   - `src/psr_grad.c`: untied Pauli-rotation lowering, `hyq_inspect_param_spectrum`, one-request `hyq_eval_psr_gradient` & `hyq_eval_fubini_study`, Wierichs `hyq_psr_opt_new` (`HYQ_PSR_STRICT` Trap `#52` guard / `HYQ_PSR_FALLBACK_FD`), and `hyq_grad_vqe_new`.
   - `src/qnspsa_rotosolve.c`: 3-point & generalized DFT `hyq_rotosolve_opt_new` (sticky noise & fatal-error flags) and `O(1)`-circuit `hyq_qnspsa_new`.
   - Extends `src/vqd.c` (`default_opt_kind = 5..8`) and `src/shadow_adapt.c` (`inner_opt_kind = 5..9`) without changing struct layouts.
5. **Phase 16 (`r026a`, `dqe.h`):**
   - `src/dqe.c`: non-variational (`nparams == 0`) unrolled Stinespring bath-ancilla cooling — Mode A (`DQELindblad`, Ding–Chen–Lin filtered Lindblad with dimensionless `dq_wval`, `eta = sqrt(tau)/m_G`, auto ERF `a = max(2*||H_nid||_1, 1.5*Delta)`) and Mode B (`DQELocal`, Cubitt 3-op weak measurement). Verified by `tests/test_dqe.c` (`172/0`, Polemos Re-Audit #1 `PASS 0/0/0`).
6. **Phase 17 (`r027a`, `cut.h`):**
   - `src/{cut_internal.h,cut.c,forge.c}`: `22` C99 exports and `7` zero-pad LP64 structs (`72/80/48/80/88/104/72 B`) for Track (a) IBM entanglement forging (`SCHRODINGER`/`HEISENBERG`, `SM.3`, `SM.10` Jacobi), Track (b) Leiden multi-block gate cutting (`App. A` `0`-Toffoli, `CTRL_BOTH`, `104 B` PSD detector, `Sub`/`Sign`/`Homotopy`), and `hyq_cut_mux_backend_new` (`mux_t` deep-copy arena). Verified by `tests/test_cut.c` (`887/887`, Polemos Re-Audit #1 `PASS 0B/0M/1N`).

## Docs & Glossary
- [Wiki 06 — Optimizers & Hybrid Algorithms](../wiki/06-optimizers-and-algorithms.md)
- [Wiki 13 — Gradients & Quantum-Aware Optimizers](../wiki/13-gradients-and-quantum-aware-optimizers.md)
- [Wiki 14 — Dissipative Quantum Eigensolver](../wiki/14-dissipative-quantum-eigensolver.md)
- [Wiki 15 — Horizontal Circuit Cutting & Entanglement Forging](../wiki/15-circuit-cutting-and-entanglement-forging.md)
- [Glossary — Algorithms](../glossary/algorithms.md) · [Glossary — DQE](../glossary/dissipative-quantum-eigensolver.md) · [Glossary — Cutting & Forging](../glossary/circuit-cutting-and-forging.md)

## Outputs
- `libhyq_alg` -> `../build/`

## Check
Passes every quantitative threshold in `_shared/blueprint.md` Table 10.1 with `core.h` unchanged since Phase 0 and zero `#include` boundary leaks.
