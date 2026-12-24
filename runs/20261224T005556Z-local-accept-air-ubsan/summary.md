# Run Summary — `20261224T005556Z-local-accept-air-ubsan`

- **Target:** `local` (`localhost`)
- **Round:** `r012-acceptance-examples` · **Commit:** `c9cd49b`
- **Exit Code:** `0` · **Walltime:** `44.934s`
- **Command:** `make all 2>&1 | tail -1 | cut -c1-50 && make test-acceptance 2>&1 | grep -E 'acceptance:|FAIL|Traceback|^  \| (10|12) \| ' && make -C examples clean >/dev/null; make test-examples 2>&1 | grep -E '^(PASS|FAIL)|error|runtime error|^\| VQLS|^\| VQE|^\| SKQD|^\| ZNE|^\| Ourense|^resumed'`

## Output Tail (<= 45 lines)

```text
make: Nothing to be done for `all'.
  | 10 | 1 | 0.0150 | 0.0154 | 0.0159 | 1.065 |
  | 12 | 1 | 0.3739 | 0.3725 | 0.3761 | 1.006 |
  | 10 | 0 | 0.0263 | 0.0630 | 0.1001 | 3.805 |
acceptance: 99 passed, 0 failed in 42.8 s (52 arms) -> /Users/odanaci/Dropbox/SURF/qiskit_scaluq_c/build/acceptance-Onurs-MacBook-Air.json
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -g -fsanitize=undefined -fno-sanitize-recover=all -I../include c_hydraulic_vqls.c -o build/ubsan/c_hydraulic_vqls -L/Users/odanaci/Dropbox/SURF/qiskit_scaluq_c/build -lhyq -Wl,-rpath,/Users/odanaci/Dropbox/SURF/qiskit_scaluq_c/build -lm
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -g -fsanitize=undefined -fno-sanitize-recover=all -I../include c_molecule_vqe_skqd.c -o build/ubsan/c_molecule_vqe_skqd -L/Users/odanaci/Dropbox/SURF/qiskit_scaluq_c/build -lhyq -Wl,-rpath,/Users/odanaci/Dropbox/SURF/qiskit_scaluq_c/build -lm
| VQLS raw (refine 0) | 7.780e-03 | 0.999933 | 4664 | 9328000 | 0x2 | yes |
| VQLS refined (refine 8) | 6.427e-07 | 1.000000000 | 13760 | 27520000 | 0x2 | yes |
PASS c_hydraulic_vqls
| method | energy (Ha) | error (mHa) | circuits | shots | flags | qpu_equivalent |
| VQE CMA-ES exact <H> | -1.13727017 | 0.0000 | 121 | 0 | 0x3 | no |
| VQE CMA-ES 2000 shots/group | -1.13934792 | -2.0778 | 605 | 1210000 | 0x2 | yes |
| VQE untrained control | 0.28157399 | 1418.8442 | 120 | 0 | 0x3 | no |
| SKQD K=4, 1000 shots/step (dim 2) | -1.13727017 | -0.0000 | 4 | 4000 | 0x2 | yes |
PASS c_molecule_vqe_skqd
| Ourense noisy, analytic | +0.288 -0.242 +0.341 -0.319 | 0.7308 | 1.00 | 8 | 0 | 176 | EXACT | False |
| ZNE EXP (1,3,5), analytic | +0.332 -0.339 +0.400 -0.427 | 0.9227 | 1.00 | 24 | 0 | 1584 | EXACT|MITIGATED | False |
| Ourense noisy, 8192 shots/entry | +0.289 -0.238 +0.360 -0.324 | 0.7432 | 1.00 | 8 | 65536 | 176 | - | True |
8192-shot std-error of <Z_a Z_l>: 0.0108
PASS py_ourense_qkernel
resumed == uninterrupted bitwise: True; promote_log: True; total shots paid 162000 vs 162000 uninterrupted
PASS py_fault_tolerant_vqe
```
