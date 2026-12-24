# Run Summary — `20261224T010001Z-laptop-01-accept2-gcc-omp-asan`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r012-acceptance-examples` · **Commit:** `c9cd49b`
- **Exit Code:** `0` · **Walltime:** `52.629s`
- **Command:** `set -o pipefail; python3 --version && make all 2>&1 | tail -1 | cut -c1-50 && make test-acceptance 2>&1 | grep -E 'acceptance:|FAIL|Traceback|^  \| (10|12) \| ' && make -C examples clean >/dev/null && make test-examples 2>&1 | grep -E '^(PASS|FAIL)|rror|runtime error|^\| VQLS raw|^\| SKQD|^resumed' && make -C examples test-asan 2>&1 | grep -E '^(PASS|FAIL|==)|ERROR|rror|runtime error|leak'`

## Output Tail (<= 45 lines)

```text
Python 3.10.12
make: Nothing to be done for 'all'.
  | 10 | 1 | 0.0144 | 0.0154 | 0.0162 | 1.127 |
  | 12 | 1 | 0.2898 | 0.2905 | 0.2899 | 1.000 |
  | 10 | 0 | 0.0232 | 0.0451 | 0.0669 | 2.882 |
acceptance: 99 passed, 0 failed in 47.8 s (52 arms) -> build/acceptance-odanaci-Creator-M16-A11UD.json
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -g -fsanitize=undefined -fno-sanitize-recover=all -I../include c_hydraulic_vqls.c -o build/ubsan/c_hydraulic_vqls -L/home/odanaci/hyq_work/qiskit_scaluq_c/build -lhyq -Wl,-rpath,/home/odanaci/hyq_work/qiskit_scaluq_c/build -lm
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -g -fsanitize=undefined -fno-sanitize-recover=all -I../include c_molecule_vqe_skqd.c -o build/ubsan/c_molecule_vqe_skqd -L/home/odanaci/hyq_work/qiskit_scaluq_c/build -lhyq -Wl,-rpath,/home/odanaci/hyq_work/qiskit_scaluq_c/build -lm
| VQLS raw (refine 0) | 7.780e-03 | 0.999933 | 4664 | 9328000 | 0x2 | yes |
PASS c_hydraulic_vqls
| method | energy (Ha) | error (mHa) | circuits | shots | flags | qpu_equivalent |
| SKQD K=4, 1000 shots/step (dim 2) | -1.13727017 | -0.0000 | 4 | 4000 | 0x2 | yes |
PASS c_molecule_vqe_skqd
8192-shot std-error of <Z_a Z_l>: 0.0108
PASS py_ourense_qkernel
resumed == uninterrupted bitwise: True; promote_log: True; total shots paid 162000 vs 162000 uninterrupted
permanent failure -> HYQ_E_BACKEND: offline-qpu: RuntimeError: device offline for maintenance
PASS py_fault_tolerant_vqe
cc -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -I../include c_hydraulic_vqls.c -o build/asan/c_hydraulic_vqls -L/home/odanaci/hyq_work/qiskit_scaluq_c/build -lhyq -Wl,-rpath,/home/odanaci/hyq_work/qiskit_scaluq_c/build -lm
cc -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -I../include c_molecule_vqe_skqd.c -o build/asan/c_molecule_vqe_skqd -L/home/odanaci/hyq_work/qiskit_scaluq_c/build -lhyq -Wl,-rpath,/home/odanaci/hyq_work/qiskit_scaluq_c/build -lm
== c_hydraulic_vqls (ASan + UBSan)
PASS c_hydraulic_vqls
== c_molecule_vqe_skqd (ASan + UBSan)
| method | energy (Ha) | error (mHa) | circuits | shots | flags | qpu_equivalent |
PASS c_molecule_vqe_skqd
```
