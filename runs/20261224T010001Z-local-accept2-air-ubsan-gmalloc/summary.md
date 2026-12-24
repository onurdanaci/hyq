# Run Summary — `20261224T010001Z-local-accept2-air-ubsan-gmalloc`

- **Target:** `local` (`localhost`)
- **Round:** `r012-acceptance-examples` · **Commit:** `c9cd49b`
- **Exit Code:** `0` · **Walltime:** `58.161s`
- **Command:** `set -o pipefail; python3 --version && make all 2>&1 | tail -1 | cut -c1-50 && make test-acceptance 2>&1 | grep -E 'acceptance:|FAIL|Traceback|^  \| (10|12) \| ' && make -C examples clean >/dev/null && make test-examples 2>&1 | grep -E '^(PASS|FAIL)|rror|runtime error|^\| VQLS raw|^\| SKQD|^resumed' && for b in c_hydraulic_vqls c_molecule_vqe_skqd; do DYLD_INSERT_LIBRARIES=/usr/lib/libgmalloc.dylib MallocScribble=1 DYLD_LIBRARY_PATH=$PWD/build ./examples/build/ubsan/$b 2>&1 | grep -E '^(PASS|FAIL)|rror' | sed 's/^/gmalloc+ubsan: /'; done`

## Output Tail (<= 45 lines)

```text
Python 3.12.0
make: Nothing to be done for `all'.
  | 10 | 1 | 0.0152 | 0.0156 | 0.0161 | 1.056 |
  | 12 | 1 | 0.3855 | 0.3854 | 0.3852 | 0.999 |
  | 10 | 0 | 0.0270 | 0.0644 | 0.1016 | 3.756 |
acceptance: 99 passed, 0 failed in 54.7 s (52 arms) -> build/acceptance-Onurs-MacBook-Air.json
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -g -fsanitize=undefined -fno-sanitize-recover=all -I../include c_hydraulic_vqls.c -o build/ubsan/c_hydraulic_vqls -L/Users/odanaci/Dropbox/SURF/qiskit_scaluq_c/build -lhyq -Wl,-rpath,/Users/odanaci/Dropbox/SURF/qiskit_scaluq_c/build -lm
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -g -fsanitize=undefined -fno-sanitize-recover=all -I../include c_molecule_vqe_skqd.c -o build/ubsan/c_molecule_vqe_skqd -L/Users/odanaci/Dropbox/SURF/qiskit_scaluq_c/build -lhyq -Wl,-rpath,/Users/odanaci/Dropbox/SURF/qiskit_scaluq_c/build -lm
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
gmalloc+ubsan: PASS c_hydraulic_vqls
gmalloc+ubsan: | method | energy (Ha) | error (mHa) | circuits | shots | flags | qpu_equivalent |
gmalloc+ubsan: PASS c_molecule_vqe_skqd
```
