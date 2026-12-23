# Run Summary — `20261223T235033Z-laptop-01-py-gcc`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r010-py-bindings-qpu` · **Commit:** `2111bf3`
- **Exit Code:** `0` · **Walltime:** `7.672s`
- **Command:** `cd ~/hyq_work/qiskit_scaluq_c && python3 --version && make all 2>&1 | tail -2 && make test-py 2>&1 | grep -v '^  '`

## Output Tail (<= 45 lines)

```text
Python 3.10.12
g++ -std=c++17 -pedantic -Wall -Wextra -Werror -O3 -fPIC -fopenmp -Iinclude -c sim/src/hyq_sim.cpp -o build/shlib_sim_src_hyq_sim.o
g++ -shared -fPIC -fopenmp build/shlib_core_src_hyq_run.o build/shlib_core_src_ref_sim.o build/shlib_core_src_wrappers.o build/shlib_opt_src_hyq_opt.o build/shlib_opt_src_cmaes_cobyla.o build/shlib_alg_src_vqls.o build/shlib_alg_src_vqe.o build/shlib_alg_src_skqd.o build/shlib_alg_src_rtqkls.o build/shlib_alg_src_hhl.o build/shlib_alg_src_qkernel.o build/shlib_compile_src_hyq_compile.o build/shlib_sim_src_hyq_sim.o  -lm -o build/libhyq.so
PYTHONPATH=py HYQ_LIB=/home/odanaci/hyq_work/qiskit_scaluq_c/build/libhyq.so python3 py/tests/test_py_bindings.py
gate 1: HYQ_ABI 3, 30/30 struct sizes match (LP64)
gate 2: C hyq_run vs Python run_python_loop (bitwise; cost.seconds excluded)
gate 3: 21 requests; crash at request 10; resume served 9 from the log and 12 live; bitwise equal
gate 4: 3 configs load; 15 malformed tables rejected; ourense CP_STRICT -> HYQ_E_CALIBRATION, CP_CLIP_AER -> HYQ_OK
gate 5: py -> Compiler -> NoisySim(PTM_PAULI, CP_CLIP_AER, ibmq-ourense) -> QKernel SWAP_CLASSIFIER (5Q)
py_bindings checks: 102, failures: 0
```
