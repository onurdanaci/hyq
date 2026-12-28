# Run Summary — `20261228T165404Z-laptop-01-cut-gcc-asan-lsan-restrike`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r027a-alg-cut-forge` · **Commit:** `32befa7`
- **Exit Code:** `0` · **Walltime:** `57.163s`
- **Command:** `set -o pipefail; cd ~/hyq_work/qiskit_scaluq_c && gcc --version | head -1 && make -C alg test-cut CC=gcc 2>&1 | grep -E '^(G|test_cut|FAIL|audit)|error' && ASAN_OPTIONS=detect_leaks=1:abort_on_error=1 make -C alg test-cut-asan CC=gcc 2>&1 | grep -E '^(test_cut|FAIL|audit)|Sanitizer|leak|runtime error|error'`

## Output Tail (<= 45 lines)

```text
gcc (Ubuntu 11.4.0-1ubuntu1~22.04.5) 11.4.0
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include tests/test_cut.c src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c src/qaoa.c src/shadows.c src/primitives.c src/ansatz.c src/qkernel_ext.c src/qse.c src/vqd.c src/qng_varqite.c src/shadow_adapt.c src/psr_grad.c src/qnspsa_rotosolve.c src/dqe.c src/cut.c src/forge.c ../opt/src/hyq_opt.c ../opt/src/cmaes_cobyla.c ../opt/src/grad_opt.c ../opt/src/dfree_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_cut
G1 parity: 6 gate types x k=1..4 x K=2,3,4: worst |cut - uncut| = 3.886e-16, mux 3.886e-16, dedup on/off 1.110e-16
  note: mux error: mux: inner backend 1 failed (-4) after 1 inner backend(s) ran; partial spend circuits=3 shots=0 two_qubit_gates=7 seconds=3e-06; inner error: injected failure
G1 variance: reported/empirical = 1.136 (R = 192, shots/group = 4000), mean - exact = 9.87e-04 (se 7.65e-04)
G2: 4096 sub-circuits (T = 32, K = 4) match the exact 0-Toffoli 2Q formula
G2': cross-circuit matrix elements match dense <a|O|b> to 3.157e-16, width <= max n_k + 1, CTRL_BOTH 2Q counts exact
G4.1: SPM_CROSS <(Z+I)x(Z+I)> = -2.000000000000001, Tr(M) = 0.0e+00, lambda_min = -0.500000000000000, max = 0.500000000000000
G4.2: SPM_CUSTOM lambda = [-0.309016994374947, 0.809016994374947], <ZZ> = -1.118033988749895, <ZZ>/Tr(M) = -2.236067977499791
G4.2 shots: is_psd = -1 on 8/8 seeds, gram_min_eigval (unclipped) min = -1.403e-03, gram_clipped total = 8
G3.1: real skip on 11 even-Y terms: 9 circuits (15 without skip)
G3.1: SCHRODINGER+ENTANGLING / +PRODUCT / HEISENBERG / complex U != V vs dense 8Q: worst |dE| = 6.661e-16
G3.2: E_forged(theta*) = -74.9941185710 Ha, dense -74.9941185710 (|d| = 8.53e-14), E_FCI = -74.99542977, gap |E_forged - E_FCI| = 1.3112 mHa, circuits = 9, lambda = [0.990814 -0.073291 -0.113649]
G3.3: 0 zero-shot items over 5 shot modes; stratified Heisenberg (lambda = 0.9999/0.01/0.01): mean - exact = 2.74e-03, se = 2.29e-03, reported/empirical var = 0.782
G3 forge VQE (COBYLA, 400 evals, perturbed theta*): E -74.99005335 -> -74.99411850 Ha (E_FCI -74.99542977, gap 1.3113 mHa), backend circuits 3609
G5: 8Q K=4 k_cuts=3 T=8 plateau (E(theta0) = 1.25e-09): vanilla 1.25e-09, SUB 1.25e-09, SIGN@10 -0.916094 (gap 0.0839, perturbed spread 2.6e-06, |grad E| 0.567), HOMOTOPY -1.00000000 (|E-E*| 1.46e-12); circuits/run SUB 10486 SIGN 10486 HOMOTOPY 10486
G5 disclosure: SIGN@40 sweeps = -1.000000 -> the 10-sweep gap is a convergence lag, not a fixed-point bias (phi* != Theta* NOT reproduced)
G5 inner ROTOSOLVE (HOMOTOPY, 10 sweeps + polish): E = -1.00000000
G5 inner COBYLA (compass) (HOMOTOPY, 10 sweeps + polish): E = -0.99999176
G5 class (b): RZZ(phi) bridge, phi 0.4 -> 0.000002 classically; backend items 10486 == 10486 with phi frozen; E -1.00000000 (frozen -0.99999974)
G5 class (c): tied RY(q1)=RY(q3) parameter, final E -1.00000000 matches statevector at theta to 1e-12 (6 stops)
G8 scale: Jacobi / PSD spectrum worst rel 2.11e-15; cut <O> & forged JACOBI E under 1e+-250 worst rel 4.65e-16
G8: auto_partition optimal on 40/40 random circuits vs brute force (SWAP = 2); S(30,4) refused
G8: cut_vqe + SPSA (300 evals): E = -0.024292 (from 0.141228), backend circuits 1806
audit mux: aliased / shared-simulator slots deep-copied, over-width E_UNSUPPORTED, checked quotes
audit Trap #48: bound-angle overflow -> HYQ_E_NUMERIC in forging (exact / shots / Heisenberg / VQE) and block VQE
audit PSD: CPM k_cuts 1/2/3 x 32 shot seeds: 0 false is_psd = 0 (Jacobi roundoff floored at 1e-12 mx)
audit copysamples: 21 forge-VQE requests drew 3 distinct strata (step-keyed SM.6 draws)
test_cut: 887 passed, 0 failed
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -I../include tests/test_cut.c src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c src/qaoa.c src/shadows.c src/primitives.c src/ansatz.c src/qkernel_ext.c src/qse.c src/vqd.c src/qng_varqite.c src/shadow_adapt.c src/psr_grad.c src/qnspsa_rotosolve.c src/dqe.c src/cut.c src/forge.c ../opt/src/hyq_opt.c ../opt/src/cmaes_cobyla.c ../opt/src/grad_opt.c ../opt/src/dfree_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_cut_asan
  note: mux error: mux: inner backend 1 failed (-4) after 1 inner backend(s) ran; partial spend circuits=3 shots=0 two_qubit_gates=7 seconds=1.1e-05; inner error: injected failure
audit mux: aliased / shared-simulator slots deep-copied, over-width E_UNSUPPORTED, checked quotes
audit Trap #48: bound-angle overflow -> HYQ_E_NUMERIC in forging (exact / shots / Heisenberg / VQE) and block VQE
audit PSD: CPM k_cuts 1/2/3 x 32 shot seeds: 0 false is_psd = 0 (Jacobi roundoff floored at 1e-12 mx)
audit copysamples: 21 forge-VQE requests drew 3 distinct strata (step-keyed SM.6 draws)
test_cut: 887 passed, 0 failed
```
