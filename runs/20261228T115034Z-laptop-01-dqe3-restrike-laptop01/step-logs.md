# Unfiltered step logs

The step() helper echoes only the lines that match its keyword list. These are the full step logs, copied from the host's /tmp after the run.

## clean

```text
```

## dqe

```text
make: Entering directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include tests/test_dqe.c src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c src/qaoa.c src/shadows.c src/primitives.c src/ansatz.c src/qkernel_ext.c src/qse.c src/vqd.c src/qng_varqite.c src/shadow_adapt.c src/psr_grad.c src/qnspsa_rotosolve.c src/dqe.c ../opt/src/hyq_opt.c ../opt/src/cmaes_cobyla.c ../opt/src/grad_opt.c ../opt/src/dfree_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_dqe
../build/test_dqe
  note: Mode B circuit vs host Kraus iteration (n = 1..3, 18 cases): max entry error 4.11e-15
  note: item 3 STRANG, A = X0 + Z0/2 (anticommuting): errs 2.00e-05 4.83e-06 1.11e-06 2.29e-07 ratios 4.15 4.34 4.85
  note: G1 STRANG (k_t=64) errs 8.48e-05 2.10e-05 5.08e-06 1.18e-06 ratios 4.04 4.13 4.30
  note: G1 FIRST  (k_t=64) errs 1.43e-02 7.24e-03 3.64e-03 1.83e-03 ratios 1.98 1.99 1.99
  note: G2 blueprint defaults (pool {Z,X,Y}, tau 1): E6 -1.4708 F_gs 0.712 closed 0.917 (below the gate: disclosed)
  note: G2 pool {Y0, Z1}, tau 1, R 6 (N 8): E6 -1.6090 F_gs 0.8948 closed 0.9558 control -0.1272 margin 1.4818
  note: G3 triangle blueprint defaults: E6 -1.0686 F_gs 0.015 (auto gap 1.2 >> true gap 0.4: below the gate, disclosed)
  note: G3 triangle (pool X0 Y0 X1 Y1 X2 Y2, gap_est 0.4, tau 2, R 6, N 9): E6 -1.5642 F_gs 0.9692
  note: G3 J1-J2 blueprint defaults (tau 1): E6 -2.1881 F_gs 0.552 (below the gate, disclosed)
  note: G3 J1-J2 (default pool, tau 2, R 6, N 10): E6 -2.5077 F_gs 0.7419
  note: G3 6Q TFIM (defaults, R 4, N 10): 5.0000 -> 4.6469 -> 3.7029 -> 2.9514 -> 2.8328 (E0 -5.5220)
  note: G3 Mode B ferro 3Q (strength 1, S 10, N 13) from |101>: E -3.500000000000 (E0 -3.5)
  note: G4 20000 shots/clique: E -0.72012 +- 0.00999 vs exact -0.72576 (0.56 sigma)
  note: item 6: 6Q J1-J2 Mode B: checkpoint widths 6, 33, 60; 16-qubit oracle stops with rc -2 after 1 checkpoint(s)
  note: item 7: triangle Mode B per-step E (B 12): 1.800 1.449 1.200 0.786 0.562 0.245 0.102 -0.138 -0.268 -0.350 -0.371 -0.390 -0.342 -0.475; 1 uphill steps
  note: MEDIUM-02 ERF drift 0: <Z> -0.200896281984 at alpha 1, max |diff| 1.9e-15 over alpha in {1e-100 .. 1e156}
  note: MEDIUM-02 ERF drift 1: <Z> -0.200896281984 at alpha 1, max |diff| 1.8e-12 over alpha in {1e-100, 1e-6, 1e6} (alpha >= 1e12: HYQ_E_MEMORY, > 2^31 drift steps)
  note: MEDIUM-02 GAUSSIAN drift 0: <Z> -0.160787835707 at alpha 1, max |diff| 1.6e-15 over alpha in {1e-100 .. 1e156}
  note: MEDIUM-02 GAUSSIAN drift 1: <Z> -0.160787835707 at alpha 1, max |diff| 4.9e-12 over alpha in {1e-100, 1e-6, 1e6} (alpha >= 1e12: HYQ_E_MEMORY, > 2^31 drift steps)
test_dqe: 172 passed, 0 failed
make: Leaving directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
```

## dqe-asan

```text
make: Entering directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
cc -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -I../include tests/test_dqe.c src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c src/qaoa.c src/shadows.c src/primitives.c src/ansatz.c src/qkernel_ext.c src/qse.c src/vqd.c src/qng_varqite.c src/shadow_adapt.c src/psr_grad.c src/qnspsa_rotosolve.c src/dqe.c ../opt/src/hyq_opt.c ../opt/src/cmaes_cobyla.c ../opt/src/grad_opt.c ../opt/src/dfree_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_dqe_asan
../build/test_dqe_asan
  note: Mode B circuit vs host Kraus iteration (n = 1..3, 18 cases): max entry error 4.11e-15
  note: item 3 STRANG, A = X0 + Z0/2 (anticommuting): errs 2.00e-05 4.83e-06 1.11e-06 2.29e-07 ratios 4.15 4.34 4.85
  note: G1 STRANG (k_t=64) errs 8.48e-05 2.10e-05 5.08e-06 1.18e-06 ratios 4.04 4.13 4.30
  note: G1 FIRST  (k_t=64) errs 1.43e-02 7.24e-03 3.64e-03 1.83e-03 ratios 1.98 1.99 1.99
  note: G2 blueprint defaults (pool {Z,X,Y}, tau 1): E6 -1.4708 F_gs 0.712 closed 0.917 (below the gate: disclosed)
  note: G2 pool {Y0, Z1}, tau 1, R 6 (N 8): E6 -1.6090 F_gs 0.8948 closed 0.9558 control -0.1272 margin 1.4818
  note: G3 triangle blueprint defaults: E6 -1.0686 F_gs 0.015 (auto gap 1.2 >> true gap 0.4: below the gate, disclosed)
  note: G3 triangle (pool X0 Y0 X1 Y1 X2 Y2, gap_est 0.4, tau 2, R 6, N 9): E6 -1.5642 F_gs 0.9692
  note: G3 J1-J2 blueprint defaults (tau 1): E6 -2.1881 F_gs 0.552 (below the gate, disclosed)
  note: G3 J1-J2 (default pool, tau 2, R 6, N 10): E6 -2.5077 F_gs 0.7419
  note: G3 6Q TFIM (defaults, R 4, N 10): 5.0000 -> 4.6469 -> 3.7029 -> 2.9514 -> 2.8328 (E0 -5.5220)
  note: G3 Mode B ferro 3Q (strength 1, S 10, N 13) from |101>: E -3.500000000000 (E0 -3.5)
  note: G4 20000 shots/clique: E -0.72012 +- 0.00999 vs exact -0.72576 (0.56 sigma)
  note: item 6: 6Q J1-J2 Mode B: checkpoint widths 6, 33, 60; 16-qubit oracle stops with rc -2 after 1 checkpoint(s)
  note: item 7: triangle Mode B per-step E (B 12): 1.800 1.449 1.200 0.786 0.562 0.245 0.102 -0.138 -0.268 -0.350 -0.371 -0.390 -0.342 -0.475; 1 uphill steps
  note: MEDIUM-02 ERF drift 0: <Z> -0.200896281984 at alpha 1, max |diff| 1.9e-15 over alpha in {1e-100 .. 1e156}
  note: MEDIUM-02 ERF drift 1: <Z> -0.200896281984 at alpha 1, max |diff| 1.8e-12 over alpha in {1e-100, 1e-6, 1e6} (alpha >= 1e12: HYQ_E_MEMORY, > 2^31 drift steps)
  note: MEDIUM-02 GAUSSIAN drift 0: <Z> -0.160787835707 at alpha 1, max |diff| 1.6e-15 over alpha in {1e-100 .. 1e156}
  note: MEDIUM-02 GAUSSIAN drift 1: <Z> -0.160787835707 at alpha 1, max |diff| 4.9e-12 over alpha in {1e-100, 1e-6, 1e6} (alpha >= 1e12: HYQ_E_MEMORY, > 2^31 drift steps)
test_dqe: 172 passed, 0 failed
make: Leaving directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
```

## dqe-ubsan

```text
make: Entering directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
cc -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=undefined -fno-sanitize-recover=all -I../include tests/test_dqe.c src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c src/qaoa.c src/shadows.c src/primitives.c src/ansatz.c src/qkernel_ext.c src/qse.c src/vqd.c src/qng_varqite.c src/shadow_adapt.c src/psr_grad.c src/qnspsa_rotosolve.c src/dqe.c ../opt/src/hyq_opt.c ../opt/src/cmaes_cobyla.c ../opt/src/grad_opt.c ../opt/src/dfree_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_dqe_ubsan
../build/test_dqe_ubsan
  note: Mode B circuit vs host Kraus iteration (n = 1..3, 18 cases): max entry error 4.11e-15
  note: item 3 STRANG, A = X0 + Z0/2 (anticommuting): errs 2.00e-05 4.83e-06 1.11e-06 2.29e-07 ratios 4.15 4.34 4.85
  note: G1 STRANG (k_t=64) errs 8.48e-05 2.10e-05 5.08e-06 1.18e-06 ratios 4.04 4.13 4.30
  note: G1 FIRST  (k_t=64) errs 1.43e-02 7.24e-03 3.64e-03 1.83e-03 ratios 1.98 1.99 1.99
  note: G2 blueprint defaults (pool {Z,X,Y}, tau 1): E6 -1.4708 F_gs 0.712 closed 0.917 (below the gate: disclosed)
  note: G2 pool {Y0, Z1}, tau 1, R 6 (N 8): E6 -1.6090 F_gs 0.8948 closed 0.9558 control -0.1272 margin 1.4818
  note: G3 triangle blueprint defaults: E6 -1.0686 F_gs 0.015 (auto gap 1.2 >> true gap 0.4: below the gate, disclosed)
  note: G3 triangle (pool X0 Y0 X1 Y1 X2 Y2, gap_est 0.4, tau 2, R 6, N 9): E6 -1.5642 F_gs 0.9692
  note: G3 J1-J2 blueprint defaults (tau 1): E6 -2.1881 F_gs 0.552 (below the gate, disclosed)
  note: G3 J1-J2 (default pool, tau 2, R 6, N 10): E6 -2.5077 F_gs 0.7419
  note: G3 6Q TFIM (defaults, R 4, N 10): 5.0000 -> 4.6469 -> 3.7029 -> 2.9514 -> 2.8328 (E0 -5.5220)
  note: G3 Mode B ferro 3Q (strength 1, S 10, N 13) from |101>: E -3.500000000000 (E0 -3.5)
  note: G4 20000 shots/clique: E -0.72012 +- 0.00999 vs exact -0.72576 (0.56 sigma)
  note: item 6: 6Q J1-J2 Mode B: checkpoint widths 6, 33, 60; 16-qubit oracle stops with rc -2 after 1 checkpoint(s)
  note: item 7: triangle Mode B per-step E (B 12): 1.800 1.449 1.200 0.786 0.562 0.245 0.102 -0.138 -0.268 -0.350 -0.371 -0.390 -0.342 -0.475; 1 uphill steps
  note: MEDIUM-02 ERF drift 0: <Z> -0.200896281984 at alpha 1, max |diff| 1.9e-15 over alpha in {1e-100 .. 1e156}
  note: MEDIUM-02 ERF drift 1: <Z> -0.200896281984 at alpha 1, max |diff| 1.8e-12 over alpha in {1e-100, 1e-6, 1e6} (alpha >= 1e12: HYQ_E_MEMORY, > 2^31 drift steps)
  note: MEDIUM-02 GAUSSIAN drift 0: <Z> -0.160787835707 at alpha 1, max |diff| 1.6e-15 over alpha in {1e-100 .. 1e156}
  note: MEDIUM-02 GAUSSIAN drift 1: <Z> -0.160787835707 at alpha 1, max |diff| 4.9e-12 over alpha in {1e-100, 1e-6, 1e6} (alpha >= 1e12: HYQ_E_MEMORY, > 2^31 drift steps)
test_dqe: 172 passed, 0 failed
make: Leaving directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
```

## root

```text
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -Iinclude -fPIC -c core/src/hyq_run.c -o build/hyq_run.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -Iinclude -fPIC -c core/src/ref_sim.c -o build/ref_sim.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -Iinclude -fPIC -c core/src/wrappers.c -o build/wrappers.o
ar rcs build/libhyq_core.a build/hyq_run.o build/ref_sim.o build/wrappers.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -Iinclude -fPIC -shared -fPIC core/src/hyq_run.c core/src/ref_sim.c core/src/wrappers.c -lm -o build/libhyq_core.so
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -Iinclude -c core/src/hyq_run.c -o build/shlib_core_src_hyq_run.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -Iinclude -c core/src/ref_sim.c -o build/shlib_core_src_ref_sim.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -Iinclude -c core/src/wrappers.c -o build/shlib_core_src_wrappers.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -Iinclude -c opt/src/hyq_opt.c -o build/shlib_opt_src_hyq_opt.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -Iinclude -c opt/src/cmaes_cobyla.c -o build/shlib_opt_src_cmaes_cobyla.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -Iinclude -c opt/src/grad_opt.c -o build/shlib_opt_src_grad_opt.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -Iinclude -c opt/src/dfree_opt.c -o build/shlib_opt_src_dfree_opt.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -Iinclude -c alg/src/vqls.c -o build/shlib_alg_src_vqls.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -Iinclude -c alg/src/vqe.c -o build/shlib_alg_src_vqe.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -Iinclude -c alg/src/skqd.c -o build/shlib_alg_src_skqd.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -Iinclude -c alg/src/rtqkls.c -o build/shlib_alg_src_rtqkls.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -Iinclude -c alg/src/hhl.c -o build/shlib_alg_src_hhl.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -Iinclude -c alg/src/qkernel.c -o build/shlib_alg_src_qkernel.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -Iinclude -c alg/src/qaoa.c -o build/shlib_alg_src_qaoa.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -Iinclude -c alg/src/shadows.c -o build/shlib_alg_src_shadows.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -Iinclude -c alg/src/primitives.c -o build/shlib_alg_src_primitives.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -Iinclude -c alg/src/ansatz.c -o build/shlib_alg_src_ansatz.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -Iinclude -c alg/src/qkernel_ext.c -o build/shlib_alg_src_qkernel_ext.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -Iinclude -c alg/src/qse.c -o build/shlib_alg_src_qse.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -Iinclude -c alg/src/vqd.c -o build/shlib_alg_src_vqd.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -Iinclude -c alg/src/qng_varqite.c -o build/shlib_alg_src_qng_varqite.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -Iinclude -c alg/src/shadow_adapt.c -o build/shlib_alg_src_shadow_adapt.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -Iinclude -c alg/src/psr_grad.c -o build/shlib_alg_src_psr_grad.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -Iinclude -c alg/src/qnspsa_rotosolve.c -o build/shlib_alg_src_qnspsa_rotosolve.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -Iinclude -c alg/src/dqe.c -o build/shlib_alg_src_dqe.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -Iinclude -c cal/src/cal_math.c -o build/shlib_cal_src_cal_math.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -Iinclude -c cal/src/cal_parse.c -o build/shlib_cal_src_cal_parse.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -Iinclude -c cal/src/cal_cache.c -o build/shlib_cal_src_cal_cache.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -Iinclude  -c compile/src/hyq_compile.c -o build/shlib_compile_src_hyq_compile.o
g++ -std=c++17 -pedantic -Wall -Wextra -Werror -O3 -fPIC -fopenmp -Iinclude -DHYQ_SIM_GPU_GLUE=1 -c sim/src/hyq_sim.cpp -o build/shlib_sim_src_hyq_sim.o
/usr/local/cuda/bin/nvcc -std=c++17 -O3 -arch=sm_86 -Xcompiler -fPIC,-Wall,-Wextra -Iinclude -c sim/src/gpu_kernels.cu -o build/shlib_sim_src_gpu_kernels.o
g++ -shared -fPIC -fopenmp build/shlib_core_src_hyq_run.o build/shlib_core_src_ref_sim.o build/shlib_core_src_wrappers.o build/shlib_opt_src_hyq_opt.o build/shlib_opt_src_cmaes_cobyla.o build/shlib_opt_src_grad_opt.o build/shlib_opt_src_dfree_opt.o build/shlib_alg_src_vqls.o build/shlib_alg_src_vqe.o build/shlib_alg_src_skqd.o build/shlib_alg_src_rtqkls.o build/shlib_alg_src_hhl.o build/shlib_alg_src_qkernel.o build/shlib_alg_src_qaoa.o build/shlib_alg_src_shadows.o build/shlib_alg_src_primitives.o build/shlib_alg_src_ansatz.o build/shlib_alg_src_qkernel_ext.o build/shlib_alg_src_qse.o build/shlib_alg_src_vqd.o build/shlib_alg_src_qng_varqite.o build/shlib_alg_src_shadow_adapt.o build/shlib_alg_src_psr_grad.o build/shlib_alg_src_qnspsa_rotosolve.o build/shlib_alg_src_dqe.o build/shlib_cal_src_cal_math.o build/shlib_cal_src_cal_parse.o build/shlib_cal_src_cal_cache.o build/shlib_compile_src_hyq_compile.o build/shlib_sim_src_hyq_sim.o build/shlib_sim_src_gpu_kernels.o  -L/usr/local/cuda/lib64 -Wl,-rpath,/usr/local/cuda/lib64 -lcudart -lm -o build/libhyq.so
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -Iinclude -fPIC core/src/hyq_run.c core/src/ref_sim.c core/src/wrappers.c core/tests/test_core.c -lm -o build/test_core
cc -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=undefined -Iinclude core/src/hyq_run.c core/src/ref_sim.c core/src/wrappers.c core/tests/test_core.c -lm -o build/test_core_ubsan
./build/test_core
libhyq_core: ALL PHASE-0 C99 ACCEPTANCE TESTS PASSED.
./build/test_core_ubsan
libhyq_core: ALL PHASE-0 C99 ACCEPTANCE TESTS PASSED.
python3 core/tests/test_ctypes_parity.py build/libhyq_core.so
ctypes parity: BITWISE EQUAL across all 8 steps (2048 shots/step).
python3 _tools/check_boundaries.py
pass

All library #include boundaries and domain-word firewalls verified clean.
```

## alg

```text
make: Entering directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include -c src/vqls.c -o ../build/alg_vqls.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include -c src/vqe.c -o ../build/alg_vqe.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include -c src/skqd.c -o ../build/alg_skqd.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include -c src/rtqkls.c -o ../build/alg_rtqkls.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include -c src/hhl.c -o ../build/alg_hhl.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include -c src/qkernel.c -o ../build/alg_qkernel.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include -c src/qaoa.c -o ../build/alg_qaoa.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include -c src/shadows.c -o ../build/alg_shadows.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include -c src/primitives.c -o ../build/alg_primitives.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include -c src/ansatz.c -o ../build/alg_ansatz.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include -c src/qkernel_ext.c -o ../build/alg_qkernel_ext.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include -c src/qse.c -o ../build/alg_qse.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include -c src/vqd.c -o ../build/alg_vqd.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include -c src/qng_varqite.c -o ../build/alg_qng_varqite.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include -c src/shadow_adapt.c -o ../build/alg_shadow_adapt.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include -c src/psr_grad.c -o ../build/alg_psr_grad.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include -c src/qnspsa_rotosolve.c -o ../build/alg_qnspsa_rotosolve.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include -c src/dqe.c -o ../build/alg_dqe.o
ar rcs ../build/libhyq_alg.a ../build/alg_vqls.o ../build/alg_vqe.o ../build/alg_skqd.o ../build/alg_rtqkls.o ../build/alg_hhl.o ../build/alg_qkernel.o ../build/alg_qaoa.o ../build/alg_shadows.o ../build/alg_primitives.o ../build/alg_ansatz.o ../build/alg_qkernel_ext.o ../build/alg_qse.o ../build/alg_vqd.o ../build/alg_qng_varqite.o ../build/alg_shadow_adapt.o ../build/alg_psr_grad.o ../build/alg_qnspsa_rotosolve.o ../build/alg_dqe.o
make[1]: Entering directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include tests/test_vqls.c src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c src/qaoa.c src/shadows.c src/primitives.c src/ansatz.c src/qkernel_ext.c src/qse.c src/vqd.c src/qng_varqite.c src/shadow_adapt.c src/psr_grad.c src/qnspsa_rotosolve.c src/dqe.c ../opt/src/hyq_opt.c ../opt/src/cmaes_cobyla.c ../opt/src/grad_opt.c ../opt/src/dfree_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_vqls
../build/test_vqls
vqls N=1 refined residual 0.000e+00
vqls N=2 refined residual 4.971e-09
vqls N=3 refined residual 1.101e-07
vqls N=5 refined residual 3.914e-08
vqls N=6 refined residual 1.366e-07
vqls 2000-shot tomography state error (40 random states): purified median 1.642e-02, diagonal+sign median 2.742e-02, gain median 1.68x
vqls 40x 8x8 kappa in [2,10]: raw median 4.599e-08 mean 1.398e-07 | refined(8) median 4.599e-08 mean 1.398e-07 | converged 40/40
vqls random control (max_iters=0): raw median 9.487e-01 (ratio 20627576.7x) | refined median 5.823e-01 (ratio 1.27e+07x)
vqls equal-circuit-budget random search (best of K untrained seeds, informational): raw median 5.961e-01 (ratio 12961622.2x)
  vqls matrix  0 raw 2.540e-08 refined 2.540e-08 control 9.488e-01 / 7.104e-01
  vqls matrix  1 raw 9.768e-07 refined 9.768e-07 control 9.998e-01 / 7.221e-01
  vqls matrix  2 raw 7.346e-08 refined 7.346e-08 control 9.995e-01 / 6.537e-01
  vqls matrix  3 raw 7.030e-09 refined 7.030e-09 control 9.822e-01 / 6.754e-01
  vqls matrix  4 raw 3.798e-09 refined 3.798e-09 control 9.840e-01 / 8.567e-01
  vqls matrix  5 raw 3.415e-10 refined 3.415e-10 control 9.912e-01 / 5.919e-01
  vqls matrix  6 raw 3.063e-08 refined 3.063e-08 control 9.896e-01 / 4.444e-01
  vqls matrix  7 raw 4.035e-08 refined 4.035e-08 control 9.809e-01 / 4.097e-01
  vqls matrix  8 raw 3.290e-09 refined 3.290e-09 control 8.021e-01 / 5.399e-01
  vqls matrix  9 raw 5.820e-08 refined 5.820e-08 control 9.344e-01 / 7.318e-01
  vqls matrix 10 raw 1.310e-07 refined 1.310e-07 control 9.477e-01 / 4.960e-01
  vqls matrix 11 raw 1.166e-09 refined 1.166e-09 control 9.461e-01 / 5.774e-01
  vqls matrix 12 raw 1.145e-07 refined 1.145e-07 control 9.882e-01 / 5.221e-01
  vqls matrix 13 raw 7.412e-08 refined 7.412e-08 control 7.363e-01 / 3.096e-01
  vqls matrix 14 raw 2.969e-07 refined 2.969e-07 control 8.771e-01 / 8.042e-01
  vqls matrix 15 raw 2.104e-07 refined 2.104e-07 control 8.953e-01 / 4.808e-01
  vqls matrix 16 raw 3.382e-07 refined 3.382e-07 control 9.562e-01 / 7.058e-01
  vqls matrix 17 raw 2.204e-07 refined 2.204e-07 control 1.000e+00 / 6.222e-01
  vqls matrix 18 raw 7.103e-09 refined 7.103e-09 control 9.758e-01 / 6.182e-01
  vqls matrix 19 raw 6.554e-08 refined 6.554e-08 control 8.806e-01 / 5.432e-01
  vqls matrix 20 raw 5.163e-08 refined 5.163e-08 control 7.599e-01 / 6.725e-01
  vqls matrix 21 raw 3.850e-09 refined 3.850e-09 control 1.000e+00 / 5.763e-01
  vqls matrix 22 raw 7.192e-09 refined 7.192e-09 control 9.680e-01 / 5.505e-01
  vqls matrix 23 raw 2.924e-07 refined 2.924e-07 control 8.776e-01 / 4.923e-01
  vqls matrix 24 raw 5.571e-07 refined 5.571e-07 control 9.985e-01 / 5.871e-01
  vqls matrix 25 raw 1.861e-07 refined 1.861e-07 control 9.796e-01 / 6.754e-01
  vqls matrix 26 raw 7.909e-09 refined 7.909e-09 control 8.213e-01 / 6.377e-01
  vqls matrix 27 raw 5.950e-07 refined 5.950e-07 control 6.831e-01 / 5.391e-01
  vqls matrix 28 raw 1.411e-08 refined 1.411e-08 control 9.995e-01 / 8.273e-01
  vqls matrix 29 raw 2.581e-07 refined 2.581e-07 control 9.089e-01 / 3.203e-01
  vqls matrix 30 raw 6.023e-09 refined 6.023e-09 control 8.875e-01 / 7.351e-01
  vqls matrix 31 raw 6.277e-08 refined 6.277e-08 control 9.994e-01 / 7.396e-01
  vqls matrix 32 raw 5.882e-09 refined 5.882e-09 control 9.154e-01 / 5.434e-01
  vqls matrix 33 raw 3.368e-09 refined 3.368e-09 control 9.486e-01 / 7.917e-01
  vqls matrix 34 raw 1.154e-07 refined 1.154e-07 control 7.403e-01 / 4.966e-01
  vqls matrix 35 raw 2.938e-08 refined 2.938e-08 control 8.158e-01 / 5.307e-01
  vqls matrix 36 raw 7.037e-07 refined 7.037e-07 control 9.870e-01 / 7.073e-01
  vqls matrix 37 raw 5.575e-09 refined 5.575e-09 control 9.796e-01 / 5.109e-01
  vqls matrix 38 raw 5.781e-09 refined 5.781e-09 control 7.399e-01 / 4.939e-01
  vqls matrix 39 raw 2.654e-10 refined 2.654e-10 control 9.385e-01 / 4.254e-01
vqls refinement exercised: max_iters=2 raw median 6.258e-01 -> refined(8) median 7.594e-03 | tol=1e-12 refined(8) median 1.056e-14
  vqls shots=2000 matrix 0: residual purify 2.422e-02 plain 2.683e-02 | dir err purify 1.456e-02 plain 2.029e-02
  vqls shots=2000 matrix 1: residual purify 1.463e-02 plain 2.477e-02 | dir err purify 8.149e-03 plain 1.430e-02
  vqls shots=2000 matrix 2: residual purify 6.128e-03 plain 1.056e-02 | dir err purify 7.158e-03 plain 2.175e-02
  vqls shots=2000 matrix 3: residual purify 1.509e-02 plain 3.101e-02 | dir err purify 1.015e-02 plain 2.017e-02
  vqls shots=2000 matrix 4: residual purify 1.698e-02 plain 2.345e-02 | dir err purify 8.864e-03 plain 1.239e-02
  vqls shots=2000 matrix 5: residual purify 6.601e-03 plain 1.708e-02 | dir err purify 6.747e-03 plain 1.863e-02
  vqls shots=2000 matrix 6: residual purify 9.182e-03 plain 1.796e-02 | dir err purify 1.104e-02 plain 2.173e-02
  vqls shots=2000 matrix 7: residual purify 7.421e-03 plain 1.235e-02 | dir err purify 7.262e-03 plain 2.426e-02
  vqls shots=2000 matrix 8: residual purify 9.685e-03 plain 2.867e-02 | dir err purify 8.538e-03 plain 2.206e-02
  vqls shots=2000 matrix 9: residual purify 5.509e-03 plain 1.468e-02 | dir err purify 5.773e-03 plain 1.580e-02
  vqls shots=2000 matrix 10: residual purify 5.932e-03 plain 1.540e-02 | dir err purify 6.260e-03 plain 1.634e-02
  vqls shots=2000 matrix 11: residual purify 1.246e-02 plain 1.764e-02 | dir err purify 1.111e-02 plain 2.178e-02
  vqls shots=2000 matrix 12: residual purify 1.082e-02 plain 2.306e-02 | dir err purify 5.743e-03 plain 2.461e-02
  vqls shots=2000 matrix 13: residual purify 7.661e-03 plain 1.384e-02 | dir err purify 1.270e-02 plain 1.885e-02
  vqls shots=2000 matrix 14: residual purify 8.976e-03 plain 1.673e-02 | dir err purify 8.360e-03 plain 1.468e-02
  vqls shots=2000 matrix 15: residual purify 1.517e-02 plain 3.834e-02 | dir err purify 1.010e-02 plain 2.817e-02
  vqls shots=2000 matrix 16: residual purify 8.819e-03 plain 1.650e-02 | dir err purify 1.000e-02 plain 1.332e-02
  vqls shots=2000 matrix 17: residual purify 1.258e-02 plain 3.708e-02 | dir err purify 5.661e-03 plain 1.677e-02
  vqls shots=2000 matrix 18: residual purify 2.940e-02 plain 4.060e-02 | dir err purify 2.012e-02 plain 1.696e-02
  vqls shots=2000 matrix 19: residual purify 7.527e-03 plain 2.715e-02 | dir err purify 5.745e-03 plain 2.283e-02
vqls purification gain at 2000 shots/setting (20 trained solves): residual median 1.91x, solution-direction error median 2.29x (purified residual median 9.434e-03)
vqls checks: 4778, failures: 0
R005 KILL GATE: PASS
make[1]: Leaving directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
make[1]: Entering directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include tests/test_vqe_skqd.c src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c src/qaoa.c src/shadows.c src/primitives.c src/ansatz.c src/qkernel_ext.c src/qse.c src/vqd.c src/qng_varqite.c src/shadow_adapt.c src/psr_grad.c src/qnspsa_rotosolve.c src/dqe.c ../opt/src/hyq_opt.c ../opt/src/cmaes_cobyla.c ../opt/src/grad_opt.c ../opt/src/dfree_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_vqe_skqd
../build/test_vqe_skqd
skqd 8Q chain (sector 36): E0 -1.7521373543 | SKQD -1.7521373543 |S| 36 err -1.288e-14 Ha resid 1.31e-14
skqd 12Q t-V chain (sector 924, V=10): E0 -2.63420079 | SKQD -2.63401549 |S| 438 err 1.853e-04 Ha resid 7.18e-02 | equal-|S| random control (with b_ref) mean err 1.156e+00 (6237x)
skqd chiral X0Y1 - Y0X1: E -2.000000000000000 |S| 2 resid 3.14e-16
skqd complex-hopping 6Q (sector 9, dense path): E0 -1.600058614174 | SKQD -1.600058614174 |S| 9 resid 4.89e-15
skqd complex-hopping 10Q (sector 100, Lanczos path): E0 -3.300544701099 | SKQD -3.300544701099 |S| 100 resid 4.73e-14
vqe 4Q dimerized chain: E0 -5.784556 | trained (exact, 1201 circuits) -5.736268 (err 4.829e-02) | random control best of 1201: -3.503544 (err 2.281e+00)
vqe shots=2000: QWC 603 circuits / 1206000 shots, E -5.7361 +- 0.0182 | per-term 2613 circuits / 5226000 shots, E -5.7216 +- 0.0254
vqe+skqd checks: 73, failures: 0
R006 KILL GATE: PASS
make[1]: Leaving directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
make[1]: Entering directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include tests/test_rtqkls.c src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c src/qaoa.c src/shadows.c src/primitives.c src/ansatz.c src/qkernel_ext.c src/qse.c src/vqd.c src/qng_varqite.c src/shadow_adapt.c src/psr_grad.c src/qnspsa_rotosolve.c src/dqe.c ../opt/src/hyq_opt.c ../opt/src/cmaes_cobyla.c ../opt/src/grad_opt.c ../opt/src/dfree_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_rtqkls
../build/test_rtqkls
rtqkls shot layout: 7 QWC cliques -> 84 items for 6 pairs
rtqkls scale 1e+00 : true resid 9.414122502937e-03 (reported 9.414122503228e-03)
rtqkls scale 1e-200: true resid 9.414122502938e-03 (reported 9.414122503163e-03)
rtqkls scale 1e+200: true resid 9.414122502938e-03 (reported 9.414122503299e-03)
rtqkls cutoff 0, A = diag(1, 3e-7), K = 2: true resid 2.432e-03 (reported 0.000e+00)
rtqkls SPD exact, cutoff floor: true 1.868447e-03 vs classical Krylov optimum 1.868447e-03
rtqkls indefinite exact, cutoff floor: true 3.048543e-03 vs classical Krylov optimum 3.048543e-03
rtqkls SPD kappa~10           toeplitz=0 K=6 dt=0.70 cut=1e-04 shots=0       : true resid 9.414e-03 | reported 9.414e-03 | classical Krylov optimum 1.868e-03 | equal-K random control 1.388e-01 (14.7x) | 21 circuits, 0 shots
rtqkls SPD kappa~10           toeplitz=1 K=6 dt=0.70 cut=1e-04 shots=0       : true resid 9.501e-03 | reported 5.909e-03 | classical Krylov optimum 1.868e-03 | equal-K random control 1.372e-01 (14.4x) | 6 circuits, 0 shots
rtqkls indefinite 2-band      toeplitz=0 K=6 dt=0.70 cut=1e-04 shots=0       : true resid 1.796e-02 | reported 1.796e-02 | classical Krylov optimum 3.049e-03 | equal-K random control 4.899e-01 (27.3x) | 21 circuits, 0 shots
rtqkls indefinite 2-band      toeplitz=1 K=6 dt=0.70 cut=1e-04 shots=0       : true resid 1.796e-02 | reported 1.982e-02 | classical Krylov optimum 3.049e-03 | equal-K random control 4.928e-01 (27.4x) | 6 circuits, 0 shots
rtqkls SPD kappa=3            toeplitz=0 K=4 dt=1.00 cut=1e-03 shots=2000000 : true resid 1.797e-02 | reported 0.000e+00 | classical Krylov optimum 2.538e-03 | equal-K random control 1.050e-01 (5.8x) | 140 circuits, 280000000 shots
rtqkls SPD kappa=3            toeplitz=1 K=4 dt=1.00 cut=1e-03 shots=5000000 : true resid 1.708e-02 | reported 0.000e+00 | classical Krylov optimum 2.538e-03 | equal-K random control 1.022e-01 (6.0x) | 56 circuits, 280000000 shots
rtqkls indefinite narrow-band toeplitz=0 K=5 dt=0.80 cut=1e-03 shots=3000000 : true resid 2.415e-02 | reported 3.819e-02 | classical Krylov optimum 5.293e-03 | equal-K random control 4.976e-01 (20.6x) | 210 circuits, 630000000 shots
rtqkls indefinite narrow-band toeplitz=1 K=5 dt=0.80 cut=1e-03 shots=6000000 : true resid 2.741e-02 | reported 1.966e-02 | classical Krylov optimum 5.293e-03 | equal-K random control 5.095e-01 (18.6x) | 70 circuits, 420000000 shots
rtqkls checks: 95, failures: 0
R007 KILL GATE: PASS
make[1]: Leaving directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
make[1]: Entering directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include tests/test_hhl.c src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c src/qaoa.c src/shadows.c src/primitives.c src/ansatz.c src/qkernel_ext.c src/qse.c src/vqd.c src/qng_varqite.c src/shadow_adapt.c src/psr_grad.c src/qnspsa_rotosolve.c src/dqe.c ../opt/src/hyq_opt.c ../opt/src/cmaes_cobyla.c ../opt/src/grad_opt.c ../opt/src/dfree_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_hhl
../build/test_hhl
hhl commuting exact            : fidelity 1.000000000000000  p_succ 0.104663868470205 (theory 0.104663868470205)  error 3.442e-15
hhl 1Q SPD {1,2}               n_tot=4 m=2 steps=8   shots=0    : fidelity 0.999996  p_succ 0.272163 (theory 0.272413)  error 1.222e-06  items 1
hhl 1Q SPD {1,2}               n_tot=4 m=2 steps=8   shots=4000 : fidelity 0.999724  p_succ 0.265500 (theory 0.272413)  error 3.113e-03  items 3
hhl 1Q indefinite {-1,2}       n_tot=4 m=2 steps=8   shots=0    : fidelity 0.997044  p_succ 0.271111 (theory 0.272413)  error 1.015e-03  items 1
hhl 1Q indefinite {-1,2}       n_tot=4 m=2 steps=8   shots=4000 : fidelity 0.997028  p_succ 0.264750 (theory 0.272413)  error 0.000e+00  items 3
hhl 2Q SPD {1,2,3,4}           n_tot=6 m=3 steps=8   shots=0    : fidelity 0.999968  p_succ 0.165619 (theory 0.163982)  error 8.125e-05  items 1
hhl 2Q SPD {1,2,3,4}           n_tot=6 m=3 steps=8   shots=4000 : fidelity 0.999625  p_succ 0.163917 (theory 0.163982)  error 0.000e+00  items 9
hhl 2Q indefinite {-2,-1,1,3}  n_tot=6 m=3 steps=8   shots=0    : fidelity 0.999604  p_succ 0.319842 (theory 0.319025)  error 4.805e-04  items 1
hhl 2Q indefinite {-2,-1,1,3}  n_tot=6 m=3 steps=8   shots=4000 : fidelity 0.999632  p_succ 0.318000 (theory 0.319025)  error 7.509e-03  items 9
hhl 2Q SPD {2,3,5,7}           n_tot=7 m=4 steps=16  shots=0    : fidelity 0.999999  p_succ 0.202378 (theory 0.202123)  error 3.598e-06  items 1
hhl 2Q SPD {2,3,5,7}           n_tot=7 m=4 steps=16  shots=4000 : fidelity 0.999305  p_succ 0.202056 (theory 0.202123)  error 0.000e+00  items 9
hhl 2Q indefinite {-5,-2,3,6}  n_tot=7 m=4 steps=16  shots=0    : fidelity 0.999966  p_succ 0.290087 (theory 0.290123)  error 2.281e-04  items 1
hhl 2Q indefinite {-5,-2,3,6}  n_tot=7 m=4 steps=16  shots=4000 : fidelity 0.999774  p_succ 0.288222 (theory 0.290123)  error 9.802e-03  items 9
hhl off-grid {1.3,2.7} m=2     : fidelity 0.655410  p_succ 0.830206 (theory 0.170469)  error 6.327e-02
hhl off-grid {1.3,2.7} m=3     : fidelity 0.999933  p_succ 0.207895 (theory 0.170469)  error 4.075e-02
hhl off-grid {1.3,2.7} m=4     : fidelity 0.999206  p_succ 0.197680 (theory 0.170469)  error 3.160e-02
hhl off-grid {1.3,2.7} m=5     : fidelity 0.998978  p_succ 0.195607 (theory 0.170469)  error 3.002e-02
hhl m=1, A = I                 : fidelity 1.000000000000000  p_succ 0.250000000000000 (theory 0.250000000000000)
hhl 3Q SPD {1..7}              n_tot=8 m=4 steps=16  shots=0    : fidelity 1.000000  p_succ 0.038445 (theory 0.038442)  error 1.853e-07  items 1
hhl 3Q SPD {1..7}              n_tot=8 m=4 steps=16  shots=4000 : fidelity 0.994702  p_succ 0.038667 (theory 0.038442)  error 0.000e+00  items 27
hhl 4Q SPD {1..7}              n_tot=9 m=4 steps=16  shots=0    : fidelity 1.000000  p_succ 0.038400 (theory 0.038403)  error 8.162e-08  items 1
hhl off-grid {1.3,2.7} t0=pi/4 m=3: fidelity 0.999933  p_succ 0.207895 (theory 0.170469)  error 4.075e-02
hhl off-grid {1.3,2.7} t0=pi/4 m=4: fidelity 0.986814  p_succ 0.201207 (theory 0.170469)  error 7.400e-02
hhl off-grid {1.3,2.7} t0=pi/4 m=5: fidelity 0.999979  p_succ 0.175232 (theory 0.170469)  error 1.102e-02
hhl off-grid {1.3,2.7} t0=pi/4 m=6: fidelity 0.999860  p_succ 0.177991 (theory 0.170469)  error 1.228e-02
hhl depolarizing p=0e+00 (0.00 err/trajectory): fidelity 0.999968  p_succ 0.165619  error 8.125e-05  flags 0x3
hhl depolarizing p=1e-05 (0.03 err/trajectory): fidelity 0.999961  p_succ 0.165851  error 1.584e-02  flags 0x1
hhl depolarizing p=3e-05 (0.09 err/trajectory): fidelity 0.999939  p_succ 0.166500  error 3.655e-02  flags 0x1
hhl depolarizing p=1e-04 (0.30 err/trajectory): fidelity 0.998758  p_succ 0.172607  error 1.739e-01  flags 0x1
hhl depolarizing p=3e-04 (0.90 err/trajectory): fidelity 0.991252  p_succ 0.191124  error 4.158e-01  flags 0x1
hhl depolarizing p=1e-03 (3.01 err/trajectory): fidelity 0.640975  p_succ 0.227208  error 6.477e-01  flags 0x1
hhl depolarizing: body has 3006 qubit-gate touches (2Q-SPD, n_tot = 6, m = 3, steps = 8)
hhl checks: 202, failures: 0
R008 KILL GATE: PASS
make[1]: Leaving directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
make[1]: Entering directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include tests/test_qkernel.c src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c src/qaoa.c src/shadows.c src/primitives.c src/ansatz.c src/qkernel_ext.c src/qse.c src/vqd.c src/qng_varqite.c src/shadow_adapt.c src/psr_grad.c src/qnspsa_rotosolve.c src/dqe.c ../opt/src/hyq_opt.c ../opt/src/cmaes_cobyla.c ../opt/src/grad_opt.c ../opt/src/dfree_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_qkernel
../build/test_qkernel
qkernel Helstrom M=2 n_q=1 n_c=1 uniform            qubits  5  outputs  4  shots 0     : max |<ZaZl> - exact| = 4.441e-16 (max |exact| 0.334)  error 0.000e+00
qkernel Helstrom M=2 n_q=1 n_c=2 w={.3,.7} y={-1,+1} qubits  7  outputs  4  shots 0     : max |<ZaZl> - exact| = 1.665e-15 (max |exact| 0.514)  error 0.000e+00
qkernel Helstrom M=2 n_q=1 n_c=1 y={-1,-1}          qubits  5  outputs  3  shots 0     : max |<ZaZl> - exact| = 3.331e-16 (max |exact| 0.731)  error 0.000e+00
qkernel Helstrom M=3 n_q=2 n_c=1 w={.2,.5,.3} (pad) qubits  8  outputs  4  shots 0     : max |<ZaZl> - exact| = 6.106e-16 (max |exact| 0.115)  error 0.000e+00
qkernel Helstrom M=4 n_q=1 n_c=2 uniform            qubits  8  outputs  4  shots 0     : max |<ZaZl> - exact| = 4.441e-16 (max |exact| 0.380)  error 0.000e+00
qkernel Helstrom M=3 n_q=2 n_c=2 predict-on-train   qubits 12  outputs  3  shots 0     : max |<ZaZl> - exact| = 7.772e-16 (max |exact| 0.330)  error 0.000e+00
qkernel Helstrom M=2 n_q=1 n_c=1 shots              qubits  5  outputs  4  shots 20000 : max |<ZaZl> - exact| = 1.360e-02 (max |exact| 0.146)  error 7.068e-03
qkernel FIDELITY GRAM fmB copies=1: max |K - exact| = 2.220e-15  error (=-lambda_min) 0.000e+00  items 28
qkernel FIDELITY GRAM fmB copies=2: max |K - exact| = 4.441e-15  error (=-lambda_min) 0.000e+00  items 28
qkernel FIDELITY GRAM shots=400: max z-score 2.48, raw -lambda_min 1.295e-02 (clip_psd 1 error 1.295e-02)
qkernel FIDELITY n_q=11 COUNTS: K01 0.9910 vs exact 0.9895 (sd 0.0016)
qkernel PROJECTED GRAM fmB gamma=0.7: max |K - exact| = 0.000e+00  items 18
qkernel FIDELITY^2 SVM  circle r^2=0.5            : test acc 0.9933 (train err 0.0000) | classical RBF 1.0000, linear 0.5933
qkernel PROJECTED  SVM  circle r^2=0.5            : test acc 0.9867 (train err 0.0000) | classical RBF 0.9800, linear 0.6267
qkernel FIDELITY^2 SVM  XOR sign(x0 x1)           : test acc 0.9933 (train err 0.0000) | classical RBF 0.9867, linear 0.4867
qkernel PROJECTED  SVM  XOR sign(x0 x1)           : test acc 0.9933 (train err 0.0000) | classical RBF 1.0000, linear 0.6733
qkernel FIDELITY^2 KRR  sin(1.5x0)cos(x1)+.3x0x1  : test RMSE 0.0050 (train RMSE 0.0036) | classical RBF 0.0017, linear 0.1246
qkernel PROJECTED  KRR  sin(1.5x0)cos(x1)+.3x0x1  : test RMSE 0.0050 (train RMSE 0.0024) | classical RBF 0.0016, linear 0.1458
qkernel re-strike KRR eigen solve vs Gaussian elimination on exact K: max |dpred| = 3.875e-14
qkernel re-strike rank-4 KRR (M=7): |pred(1e-9) - pred(1e-19)| = 6.324e-07, |pred(1e-19) - pred(1e-40)| = 0.000e+00
qkernel checks: 213, failures: 0
R009 KILL GATE: PASS
make[1]: Leaving directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
make[1]: Entering directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include tests/test_qaoa.c src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c src/qaoa.c src/shadows.c src/primitives.c src/ansatz.c src/qkernel_ext.c src/qse.c src/vqd.c src/qng_varqite.c src/shadow_adapt.c src/psr_grad.c src/qnspsa_rotosolve.c src/dqe.c ../opt/src/hyq_opt.c ../opt/src/cmaes_cobyla.c ../opt/src/grad_opt.c ../opt/src/dfree_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_qaoa
../build/test_qaoa
  parity: 1Q..4Q amplitudes 1.08e-15, energy 4.22e-15; XY_RING worst Hamming leakage 2.52e-32 (n = 2, 3, 4, 8)
  replay: SPSA + shots (2048/eval, 512 final) bitwise identical; <H_C> = 1.6672 +- 0.0882, decoded z=150
  M_8 p=2: <H_C> = -8.377098, ratio 0.9473 (p=0 / uniform 0.5862), decoded z=210 cut cost -9.6 = C_min -9.6, max cut 11.6
  M_8 p=3: <H_C> = -9.273847, ratio 0.9859 (p=0 / uniform 0.5862), decoded z=180 cut cost -9.6 = C_min -9.6, max cut 11.6
  exact cover p=3 MIXER_X      : <H_C> = 4.2965 (uniform over all z 10.0000), decoded z=75 C(z) = 0
  exact cover p=3 MIXER_XY_RING: <H_C> = 6.5276 (uniform over weight 4 7.8571), decoded z=75 C(z) = 0
test_qaoa: 591 checks, 0 failures
make[1]: Leaving directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
make[1]: Entering directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include tests/test_shadows.c src/shadows.c ../opt/src/hyq_opt.c ../opt/src/cmaes_cobyla.c ../opt/src/grad_opt.c ../opt/src/dfree_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_shadows
../build/test_shadows
  bases: X 9828 Y 10137 Z 10035, chi2 = 4.958 (p > 1e-3 <=> chi2 < 13.816)
  GHZ weight-3 observable (MoM K=9): 2.0617 vs exact 2.0500 (sd 0.0586, hits 1643)
  4Q 2-RDM: ||raw - exact||_F^2 = 1.97e-03 (expected 1.22e-03), projected 1.97e-03
  4Q 3-RDM: ||raw - exact||_F^2 = 6.90e-03 (expected 6.22e-03), projected 3.99e-03
  6Q 2-RDM: ||raw - exact||_F^2 = 2.19e-03 (expected 1.23e-03), projected 2.19e-03
  6Q 3-RDM: ||raw - exact||_F^2 = 6.36e-03 (expected 6.23e-03), projected 5.94e-03
  readout: exact 1.2000, unmitigated 1.0662, mitigated 1.2371 (sd 0.0280)
  Bell (reps = 10): S2(1Q) = 0.9983 bits (purity 0.5006, sd 0.0010)
  |0> purity: U-statistic 1.0677 (sd 0.0510); same-setting pairing would give 2.1304
  maximally mixed 2Q purity 0.25176 (exact 0.25, sd 0.00241)
  maximally mixed 4Q purity 0.06187 (exact 0.0625, sd 0.00643)
  overlap (shared bases): 0.9650 vs exact 0.9736 (sd 0.0367, pairs 2248500)
  overlap (independent bases): 0.9623 vs exact 0.9736 (sd 0.0322)
  dense reconstruction m = 1..6: worst |fast - explicit Kronecker sum| = 4.025e-15
  dense reconstruction m = 10, S = 2000: 0.052 s
test_shadows: 30277 checks, 0 failures
make[1]: Leaving directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
make[1]: Entering directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include tests/test_primitives.c src/primitives.c ../opt/src/hyq_opt.c ../opt/src/cmaes_cobyla.c ../opt/src/grad_opt.c ../opt/src/dfree_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_primitives
../build/test_primitives
  18 gates: worst |Hadamard - exact| = 5.551e-16, worst adjoint = 5.551e-16
  destructive SWAP COUNTS: 0.17615 vs exact 0.18121 (1.03 sigma)
  18Q Helstrom builder: 643 ops
test_primitives: 234 checks, 0 failures
make[1]: Leaving directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
make[1]: Entering directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include tests/test_ansatz.c src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c src/qaoa.c src/shadows.c src/primitives.c src/ansatz.c src/qkernel_ext.c src/qse.c src/vqd.c src/qng_varqite.c src/shadow_adapt.c src/psr_grad.c src/qnspsa_rotosolve.c src/dqe.c ../opt/src/hyq_opt.c ../opt/src/cmaes_cobyla.c ../opt/src/grad_opt.c ../opt/src/dfree_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_ansatz
../build/test_ansatz
  kernel run rc -3: hyq_qkernel_ext: non-finite bound gate angle (scale * theta + shift overflows)
  kernel run rc -3: hyq_qkernel_ext: non-finite bound gate angle (scale * theta + shift overflows)
  kernel run rc -3: hyq_qkernel_ext: non-finite bound gate angle (scale * theta + shift overflows)
  kernel run rc -3: hyq_qkernel_ext: non-finite bound gate angle (scale * theta + shift overflows)
  kernel run rc -3: hyq_qkernel_ext: non-finite bound gate angle (scale * theta + shift overflows)
  kernel run rc -3: hyq_qkernel_ext: non-finite bound gate angle (scale * theta + shift overflows)
  kernel run rc -3: hyq_qkernel_ext: non-finite bound gate angle (scale * theta + shift overflows)
  kernel run rc -3: hyq_qkernel_ext: non-positive purity estimate on the diagonal
test_ansatz: 1201 checks, 0 failures
make[1]: Leaving directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
make[1]: Entering directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include tests/test_excited.c src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c src/qaoa.c src/shadows.c src/primitives.c src/ansatz.c src/qkernel_ext.c src/qse.c src/vqd.c src/qng_varqite.c src/shadow_adapt.c src/psr_grad.c src/qnspsa_rotosolve.c src/dqe.c ../opt/src/hyq_opt.c ../opt/src/cmaes_cobyla.c ../opt/src/grad_opt.c ../opt/src/dfree_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_excited
../build/test_excited
PASS: 144 checks, 0 failures
make[1]: Leaving directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
make[1]: Entering directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include tests/test_adaptive.c src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c src/qaoa.c src/shadows.c src/primitives.c src/ansatz.c src/qkernel_ext.c src/qse.c src/vqd.c src/qng_varqite.c src/shadow_adapt.c src/psr_grad.c src/qnspsa_rotosolve.c src/dqe.c ../opt/src/hyq_opt.c ../opt/src/cmaes_cobyla.c ../opt/src/grad_opt.c ../opt/src/dfree_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_adaptive
../build/test_adaptive
  VarQITE max|E - E_exact| over tau <= 1.5: dtau 0.01 2.472e-03, 0.005 1.234e-03, 0.0025 6.165e-04 (ratio 2.00, 2.00)
  VarQITE worst infidelity vs exact (dtau 0.01): 4.097e-06
  QNG vs GD (scaled ansatz): GD 90 iters = 1170 circuits, QNG-BLOCK 8 iters = 128 circuits, ratio 9.14
  shadow ADAPT seed 1: error 1.799e-14 with 4 ops; random control median 1.144e+00 (best 8.289e-02)
  shadow ADAPT seed 2: error 6.284e-14 with 4 ops; random control median 8.548e-01 (best 8.289e-02)
  shadow ADAPT seed 3: error 1.799e-14 with 4 ops; random control median 1.124e+00 (best 2.094e-01)
  ADAPT exact 2-particle sector: error 2.898e-13 with 7 ops
PASS: 264 checks, 0 failures
make[1]: Leaving directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
make[1]: Entering directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include tests/test_grad.c src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c src/qaoa.c src/shadows.c src/primitives.c src/ansatz.c src/qkernel_ext.c src/qse.c src/vqd.c src/qng_varqite.c src/shadow_adapt.c src/psr_grad.c src/qnspsa_rotosolve.c src/dqe.c ../opt/src/hyq_opt.c ../opt/src/cmaes_cobyla.c ../opt/src/grad_opt.c ../opt/src/dfree_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_grad
../build/test_grad
  gate1 RY-CZ      P=12 U= 12 items= 25 max|psr-fd(1e-7)|=4.80e-09 (roundoff bound 8 eps l1/h = 2.1e-07) max|psr-ridders|=5.31e-14 (est 4e-14)
        max|grad| = 1.953e+00
  gate1 U3-HEA     P=27 U= 27 items= 55 max|psr-fd(1e-7)|=2.89e-09 (roundoff bound 8 eps l1/h = 1.5e-07) max|psr-ridders|=3.18e-14 (est 2e-14)
        max|grad| = 7.837e-01
  gate1 PRX+tied   P= 4 U= 15 items= 31 max|psr-fd(1e-7)|=1.68e-09 (roundoff bound 8 eps l1/h = 1.9e-07) max|psr-ridders|=5.24e-14 (est 1e-13)
        max|grad| = 1.537e+00
  gate1 NP-Givens  P= 6 U= 12 items= 25 max|psr-fd(1e-7)|=3.52e-09 (roundoff bound 8 eps l1/h = 1.9e-07) max|psr-ridders|=2.73e-14 (est 2e-14)
        max|grad| = 1.500e+00
  gate1 NP-QNP     P= 4 U= 24 items= 49 max|psr-fd(1e-7)|=2.63e-09 (roundoff bound 8 eps l1/h = 2.1e-07) max|psr-ridders|=1.48e-14 (est 1e-14)
        max|grad| = 5.608e-01
  gate1 UCCSD      P= 3 U= 12 items= 25 max|psr-fd(1e-7)|=4.17e-09 (roundoff bound 8 eps l1/h = 2.1e-07) max|psr-ridders|=1.00e-14 (est 6e-15)
        max|grad| = 1.240e+00
  gate1 QAOA(irr.) P= 4 U= 16 items= 33 max|psr-fd(1e-7)|=1.59e-08 (roundoff bound 8 eps l1/h = 2.3e-07) max|psr-ridders|=1.45e-13 (est 4e-13)
        max|grad| = 6.369e+00
  gate1 metric PRX+tied: FULL vs state-FD 3.69e-10 (DIAG drops tied cross-occurrence terms: diag differs by 0.06)
  gate1 metric RY-CZ (untied): BLOCK_DIAG 28 nonzero entries match FULL to 5.55e-17; DIAG diagonal 0.00e+00
  gate2 QAOA(irr.) spectrum: gamma0 comm=0 occ=4 | beta0 comm=1 R=4 base=2
  gate2 FALLBACK_FD batch 21 = 1 + 2*2 (FD gamma) + 2*2*4 (R=4 beta): |beta - untied| 7.1e-15, |gamma - untied| 1.9e-09
  gate2 Wierichs NP-Givens P=6 R_max=2 batch= 25 |grad - untied PSR| = 3.33e-16 (R_0=2 base_0=0.5)
  gate2 Wierichs NP-QNP    P=4 R_max=8 batch= 49 |grad - untied PSR| = 3.33e-16 (R_0=8 base_0=0.125)
  gate2 Wierichs UCCSD     P=3 R_max=8 batch= 25 |grad - untied PSR| = 3.33e-16 (R_0=2 base_0=1)
  gate2 Wierichs QAOA(int) P=4 R_max=7 batch= 45 |grad - untied PSR| = 6.88e-15 (R_0=7 base_0=2)
  gate2 Rotosolve RY-CZ (R=1) TFIM-3: E - E0 = 4.14e-12
  gate2 Rotosolve Givens (R=2) N=2 sector: E - E0 = 6.33e-13
  gate2 PSR(Wierichs R=2)+L-BFGS Givens: E - E0 = -4.44e-15
  gate2 dead R=3 parameter: x0 0.37 -> 0.37; exact batches reuse E0 (2R / 2 points): 1
  gate2 noisy Rotosolve: every batch re-measures E0 (2R+1 / 3 fresh points): 1
  gate3 untied PSR, 4096 shots/group, 200 seeds, P=7: predicted/empirical Var ratio in [0.841, 1.283]
  gate3 Wierichs R=2 via hyq_vqe, 4096 shots, 200 tells, P=3: ratio in [0.866, 1.064]
  gate4 QN-SPSA metric estimator, theta frozen, K=16000 draws, P=7: max |gbar - g_FS| = 1.928e-02 = 2.43 sigma (sigma = ||g||_F / sqrt K = 7.95e-03, max |g_FS| = 0.250)
  gate4 TFIM-6 RY-CZ seed 0: untrained 3.532e+00  QN-SPSA 4.464e-02  1-SPSA default a 1.332e-01  1-SPSA tuned a=3.2 2.474e-03
  gate4 TFIM-6 RY-CZ seed 1: untrained 2.291e+00  QN-SPSA 2.703e-03  1-SPSA default a 1.387e-01  1-SPSA tuned a=3.2 5.324e-03
  gate4 TFIM-6 RY-CZ seed 2: untrained 3.024e+00  QN-SPSA 3.803e-02  1-SPSA default a 1.557e-01  1-SPSA tuned a=3.2 1.267e-03
  gate4 TFIM-6 RY-CZ seed 3: untrained 2.525e+00  QN-SPSA 1.444e-01  1-SPSA default a 1.442e-01  1-SPSA tuned a=3.2 1.932e-03
  gate4 TFIM-6 RY-CZ seed 4: untrained 2.362e+00  QN-SPSA 3.867e-03  1-SPSA default a 1.162e-01  1-SPSA tuned a=3.2 3.865e-03
  gate4 TFIM-6 RY-CZ P=38, 5000 steps x 6 circuits (= 30000 1-SPSA evals): median QN-SPSA 3.803e-02 | default 1-SPSA 1.387e-01 (3.6x) | tuned 1-SPSA 2.474e-03 (0.07x, not gated) | untrained 2.525e+00 (66x) | best QN-SPSA 2.703e-03
  gate4 NP-8 Givens  seed 0: untrained 8.157e+00  QN-SPSA 2.014e-02  1-SPSA default a 1.849e-01  1-SPSA tuned a=3.2 2.201e-04
  gate4 NP-8 Givens  seed 1: untrained 7.761e+00  QN-SPSA 9.676e-03  1-SPSA default a 2.271e-01  1-SPSA tuned a=3.2 1.365e-03
  gate4 NP-8 Givens  seed 2: untrained 8.860e+00  QN-SPSA 1.052e-03  1-SPSA default a 1.354e-01  1-SPSA tuned a=3.2 5.190e-02
  gate4 NP-8 Givens  seed 3: untrained 8.089e+00  QN-SPSA 2.795e-03  1-SPSA default a 1.862e-01  1-SPSA tuned a=3.2 3.336e-03
  gate4 NP-8 Givens  seed 4: untrained 6.783e+00  QN-SPSA 2.689e-04  1-SPSA default a 1.964e-01  1-SPSA tuned a=3.2 5.800e-04
  gate4 NP-8 Givens  P=21, 3000 steps x 6 circuits (= 18000 1-SPSA evals): median QN-SPSA 2.795e-03 | default 1-SPSA 1.862e-01 (66.6x) | tuned 1-SPSA 1.365e-03 (0.49x, not gated) | untrained 8.089e+00 (2894x) | best QN-SPSA 2.689e-04
  gate4 VQD K=3 PSROpt(L-BFGS): E = -1.6802127784 -0.0999434334 0.5143000728; max |E_k - exact| = 2.22e-16
  gate4 VQD K=3 kind 6 (ADAM_PSR): max |E_k - exact| = 1.11e-15
  gate4 VQD K=3 kind 7 (ROTOSOLVE): max |E_k - exact| = 7.45e-13
  gate4 VQD K=3 kind 8 (SPSA2): max |E_k - exact| = 4.51e-06
  adapt inner kind 1: E - E0 = 7.239e-14 (2 values)
  adapt inner kind 5: E - E0 = 0.000e+00 (2 values)
  adapt inner kind 6: E - E0 = 1.332e-15 (2 values)
  adapt inner kind 7: E - E0 = 2.220e-16 (2 values)
  adapt inner kind 8: E - E0 = -4.441e-16 (3 values)
  adapt inner kind 9: E - E0 = 4.441e-16 (3 values)
  hygiene grad VQE Adam metric=0: E - E_opt(L-BFGS) = -1.332e-15 after 400 value steps (E_10 = -2.298441)
  hygiene grad VQE Adam metric=1: E - E_opt(L-BFGS) = -1.332e-15 after 400 value steps (E_10 = -2.298441)
  hygiene grad VQE Adam metric=2: E - E_opt(L-BFGS) = -8.882e-16 after 400 value steps (E_10 = -2.298495)
  hygiene grad VQE Adam metric=3: E - E_opt(L-BFGS) = 6.926e-08 after 400 value steps (E_10 = -2.294200)
  hygiene QN-SPSA blocking + 2048 shots: E = -2.288574 (rerun -2.288574)
[audit #1] regressions for Carbon B1-B3, M1-M2
  ok   B1 GradVQE track_value 0: rc 0, conv 1, E = -0.80986222466 = <Z>(xb = 2.51471), error 0
  ok   B1 best() == the measured point: 1 circuit(s), E = 0.764842187284 (reused)
  ok   B1 gradient-only spy: 2 shift circuits + 1 final <H>(xb) = 3, E = 0.764842187284
  ok   B1 best() < 0 fails the run: rc -1 (hyq_grad_vqe: gradient optimizer best failed)
  ok   B1 non-finite best() x fails with HYQ_E_NUMERIC (Trap #48): rc -3 (hyq_grad_vqe: gradient optimizer best returned non-finite parameters (Trap #48))
  ok   B2 Rotosolve R = 2 double well from -0.02: xb = 0.082975, fb = -0.24840337 (global well; the old trap was -0.076697 / -0.24840178)
  ok   B3.1 eval_psr_gradient scale 1e160, shots 0: rc 0, g 0, var 0
  ok   B3 PSROpt base scale 1e160, zero variances: tell 0, g 0, var 0
  ok   B3 FALLBACK_FD h = 1e-170, zero variances: tell 0, var 0
  ok   B3.3 QN-SPSA metric_c 1e-170: rc 0 (hyq_qnspsa: no error)
  ok   B3 QN-SPSA a = 1e200, max_step_norm 0.5: rc 0, ||theta - theta0|| = 1.11803 <= 3 x 0.5 (hyq_qnspsa: no error)
  ok   M1 grad_opt / inner with abi != HYQ_ABI: NULL, never destroyed (owns = 1; destroyed 0)
  ok   M1 invalid options with owns = 1: NULL, the caller's optimizer survives (destroyed 0)
  ok   M1 eval_psr_gradient on a backend with abi != HYQ_ABI: -1
  ok   M1 eval_psr_gradient with reply cost.seconds = NaN: -4 (HYQ_E_BACKEND, as hyq_run)
  ok   M2 Rotosolve: after one noisy batch, a zero-variance batch does not re-enable E0 reuse (batch 3 == 3)
  ok   M2 Rotosolve base scale 1e-310 (shift overflows): ask -3, then -3 again (sticky, not HYQ_DONE)
  ok   RA1-B1 VQD lbfgs_psr / adam_psr on an incommensurate ansatz: 2 / 2 NULL (inner optimizer freed; LSan)
  ok   N1 eval_fubini_study DIAG, overlap DESTRUCTIVE_SWAP == ADJOINT: max|d| = 5.55e-17 (6 items)
  ok   N1 eval_fubini_study DIAG, overlap SWAP_TEST == ADJOINT: max|d| = 0.00e+00 (6 items)
  ok   N1 eval_fubini_study FULL, overlap DESTRUCTIVE_SWAP == ADJOINT: max|d| = 1.11e-16 (66 items)
  ok   N1 eval_fubini_study FULL, overlap SWAP_TEST == ADJOINT: max|d| = 1.67e-16 (66 items)
  ok   N1 QN-SPSA 40 steps, overlap ADJOINT / DESTRUCTIVE_SWAP / SWAP_TEST: E = -1.520457166770 / -1.520457192006 / -1.520457153354 (1e-6: overlap rounding x 1/(8 eps^2) = 1250 per step)
  ok   N1 sampled BLOCK_DIAG (20000 shots, 8 seeds) vs exact: worst |mean - exact| = 2.47 standard errors
test_grad: 281 passed, 0 failed
make[1]: Leaving directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
make[1]: Entering directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include tests/test_dqe.c src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c src/qaoa.c src/shadows.c src/primitives.c src/ansatz.c src/qkernel_ext.c src/qse.c src/vqd.c src/qng_varqite.c src/shadow_adapt.c src/psr_grad.c src/qnspsa_rotosolve.c src/dqe.c ../opt/src/hyq_opt.c ../opt/src/cmaes_cobyla.c ../opt/src/grad_opt.c ../opt/src/dfree_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_dqe
../build/test_dqe
  note: Mode B circuit vs host Kraus iteration (n = 1..3, 18 cases): max entry error 4.11e-15
  note: item 3 STRANG, A = X0 + Z0/2 (anticommuting): errs 2.00e-05 4.83e-06 1.11e-06 2.29e-07 ratios 4.15 4.34 4.85
  note: G1 STRANG (k_t=64) errs 8.48e-05 2.10e-05 5.08e-06 1.18e-06 ratios 4.04 4.13 4.30
  note: G1 FIRST  (k_t=64) errs 1.43e-02 7.24e-03 3.64e-03 1.83e-03 ratios 1.98 1.99 1.99
  note: G2 blueprint defaults (pool {Z,X,Y}, tau 1): E6 -1.4708 F_gs 0.712 closed 0.917 (below the gate: disclosed)
  note: G2 pool {Y0, Z1}, tau 1, R 6 (N 8): E6 -1.6090 F_gs 0.8948 closed 0.9558 control -0.1272 margin 1.4818
  note: G3 triangle blueprint defaults: E6 -1.0686 F_gs 0.015 (auto gap 1.2 >> true gap 0.4: below the gate, disclosed)
  note: G3 triangle (pool X0 Y0 X1 Y1 X2 Y2, gap_est 0.4, tau 2, R 6, N 9): E6 -1.5642 F_gs 0.9692
  note: G3 J1-J2 blueprint defaults (tau 1): E6 -2.1881 F_gs 0.552 (below the gate, disclosed)
  note: G3 J1-J2 (default pool, tau 2, R 6, N 10): E6 -2.5077 F_gs 0.7419
  note: G3 6Q TFIM (defaults, R 4, N 10): 5.0000 -> 4.6469 -> 3.7029 -> 2.9514 -> 2.8328 (E0 -5.5220)
  note: G3 Mode B ferro 3Q (strength 1, S 10, N 13) from |101>: E -3.500000000000 (E0 -3.5)
  note: G4 20000 shots/clique: E -0.72012 +- 0.00999 vs exact -0.72576 (0.56 sigma)
  note: item 6: 6Q J1-J2 Mode B: checkpoint widths 6, 33, 60; 16-qubit oracle stops with rc -2 after 1 checkpoint(s)
  note: item 7: triangle Mode B per-step E (B 12): 1.800 1.449 1.200 0.786 0.562 0.245 0.102 -0.138 -0.268 -0.350 -0.371 -0.390 -0.342 -0.475; 1 uphill steps
  note: MEDIUM-02 ERF drift 0: <Z> -0.200896281984 at alpha 1, max |diff| 1.9e-15 over alpha in {1e-100 .. 1e156}
  note: MEDIUM-02 ERF drift 1: <Z> -0.200896281984 at alpha 1, max |diff| 1.8e-12 over alpha in {1e-100, 1e-6, 1e6} (alpha >= 1e12: HYQ_E_MEMORY, > 2^31 drift steps)
  note: MEDIUM-02 GAUSSIAN drift 0: <Z> -0.160787835707 at alpha 1, max |diff| 1.6e-15 over alpha in {1e-100 .. 1e156}
  note: MEDIUM-02 GAUSSIAN drift 1: <Z> -0.160787835707 at alpha 1, max |diff| 4.9e-12 over alpha in {1e-100, 1e-6, 1e6} (alpha >= 1e12: HYQ_E_MEMORY, > 2^31 drift steps)
test_dqe: 172 passed, 0 failed
make[1]: Leaving directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
make: Leaving directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
```

## cmake

```text
100% tests passed out of 1

Total Test time (real) =   2.76 sec
exports-check 9
```

## bounds

```text
pass

All library #include boundaries and domain-word firewalls verified clean.
```

## libhyq

```text
exports-check 9
```

## engine

```text
  note: Mode B circuit vs host Kraus iteration (n = 1..3, 18 cases): max entry error 4.11e-15
  note: G1 STRANG (k_t=64) errs 8.48e-05 2.10e-05 5.08e-06 1.18e-06 ratios 4.04 4.13 4.30
  note: G1 FIRST  (k_t=64) errs 1.43e-02 7.24e-03 3.64e-03 1.83e-03 ratios 1.98 1.99 1.99
  note: G2 blueprint defaults (pool {Z,X,Y}, tau 1): E6 -1.4708 F_gs 0.712 closed 0.917 (below the gate: disclosed)
  note: G2 pool {Y0, Z1}, tau 1, R 6 (N 8): E6 -1.6090 F_gs 0.8948 closed 0.9558 control -0.1272 margin 1.4818
  note: G3 triangle blueprint defaults: E6 -1.0686 F_gs 0.015 (auto gap 1.2 >> true gap 0.4: below the gate, disclosed)
  note: G3 triangle (pool X0 Y0 X1 Y1 X2 Y2, gap_est 0.4, tau 2, R 6, N 9): E6 -1.5642 F_gs 0.9692
  note: G3 J1-J2 blueprint defaults (tau 1): E6 -2.1881 F_gs 0.552 (below the gate, disclosed)
  note: G3 J1-J2 (default pool, tau 2, R 6, N 10): E6 -2.5077 F_gs 0.7419
  note: G3 6Q TFIM (defaults, R 4, N 10): 5.0000 -> 4.6469 -> 3.7029 -> 2.9514 -> 2.8328 (E0 -5.5220)
  note: G3 Mode B ferro 3Q (strength 1, S 10, N 13) from |101>: E -3.500000000000 (E0 -3.5)
  note: G4 20000 shots/clique: E -0.72012 +- 0.00999 vs exact -0.72576 (0.56 sigma)
  note: G5 NATIVE_SV              Mode A N 8: max |E_k - E_k(ref)| = 0.00e+00 over 7 checkpoints
  note: G5 NATIVE_SV              Mode B N 8: max |E_k - E_k(ref)| = 0.00e+00 over 3 checkpoints
  note: G5 PTM_PAULI              Mode A N 8: max |E_k - E_k(ref)| = 1.33e-13 over 7 checkpoints
  note: G5 PTM_PAULI              Mode B N 8: max |E_k - E_k(ref)| = 4.11e-15 over 3 checkpoints
  note: G5 SUPEROP_2N             Mode A N 8: max |E_k - E_k(ref)| = 3.05e-13 over 7 checkpoints
  note: G5 SUPEROP_2N             Mode B N 8: max |E_k - E_k(ref)| = 3.89e-15 over 3 checkpoints
  note: G5 DENSITY_MAT            Mode A N 8: max |E_k - E_k(ref)| = 5.80e-13 over 7 checkpoints
  note: G5 DENSITY_MAT            Mode B N 8: max |E_k - E_k(ref)| = 1.89e-15 over 3 checkpoints
  note: TRAJECTORIES is a noisy-only engine: covered on Ourense below
  note: G5 GPU NATIVE_SV          Mode A N 8: max |E_k - E_k(ref)| = 2.72e-13 over 7 checkpoints
  note: G5 GPU NATIVE_SV          Mode B N 8: max |E_k - E_k(ref)| = 1.11e-16 over 3 checkpoints
  note: G5 GPU PTM_PAULI          Mode A N 8: max |E_k - E_k(ref)| = 1.33e-13 over 7 checkpoints
  note: G5 GPU PTM_PAULI          Mode B N 8: max |E_k - E_k(ref)| = 4.11e-15 over 3 checkpoints
  note: G5 GPU SUPEROP_2N         Mode A N 8: max |E_k - E_k(ref)| = 3.07e-13 over 7 checkpoints
  note: G5 GPU SUPEROP_2N         Mode B N 8: max |E_k - E_k(ref)| = 4.00e-15 over 3 checkpoints
  note: GPU DENSITY_MAT: no GPU engine for this method
  note: G3 Mode B triangle (defaults, S 20, N 23) from |000>: E 1.8000 -> -0.6599, precool 72.3% (E0 -1.6)
  note: G3 Mode B ferro 4Q (strength 1, S 14, N 18) from |1010>: E 3.0000 -> -5.000000000000 (E0 -5)
  note: G5 Ourense SUPEROP_2N (G2 pool, R 3, N 5): E 1.1221 -> 0.1621 (noiseless -1.2357, E0 -1.7649)
  note: G5 Ourense TRAJECTORIES 4000 shots/clique: 0.1420 +- 0.0229 vs exact noisy 0.1621 (0.88 sigma)
  note: G5 Ourense ZNE(1,3,5) Richardson: 0.1135 (raw 0.1621, noiseless -1.2357)
  note: G5 Ourense ReadoutFix(n_sys = 2), 20000 shots/clique: 0.1625 +- 0.0106
  note: ReadoutFix(n_sys) with measure_ancilla_jumps = 1 -> rc -1 (why the default is 0, Trap #42)
test_dqe: 167 passed, 0 failed
```

## memcheck

```text
  note: G5 GPU NATIVE_SV          Mode A N 8: max |E_k - E_k(ref)| = 2.72e-13 over 7 checkpoints
  note: G5 GPU NATIVE_SV          Mode B N 8: max |E_k - E_k(ref)| = 1.11e-16 over 3 checkpoints
  note: G5 GPU PTM_PAULI          Mode A N 8: max |E_k - E_k(ref)| = 1.33e-13 over 7 checkpoints
  note: G5 GPU PTM_PAULI          Mode B N 8: max |E_k - E_k(ref)| = 4.11e-15 over 3 checkpoints
  note: G5 GPU SUPEROP_2N         Mode A N 8: max |E_k - E_k(ref)| = 3.07e-13 over 7 checkpoints
  note: G5 GPU SUPEROP_2N         Mode B N 8: max |E_k - E_k(ref)| = 4.00e-15 over 3 checkpoints
  note: GPU DENSITY_MAT: no GPU engine for this method
test_dqe: 167 passed, 0 failed
========= LEAK SUMMARY: 0 bytes leaked in 0 allocations
========= ERROR SUMMARY: 0 errors
```

