# Run Summary — `20261224T012729Z-local-restrike1-air-ubsan-gmalloc`

- **Target:** `local` (`localhost`)
- **Round:** `r012-acceptance-examples` · **Commit:** `f2cea0c`
- **Exit Code:** `0` · **Walltime:** `58.508s`
- **Command:** `set -o pipefail; python3 --version && make all 2>&1 | tail -1 | cut -c1-50 && make test-acceptance 2>&1 | grep -E 'acceptance:|FAIL|Traceback|^  \| (10|12) \| |GATED|sweep \(|random search' && make -C examples clean >/dev/null && make test-examples 2>&1 | grep -E '^(PASS|FAIL)|rror|runtime error|^\| VQLS raw|^resumed' && for b in c_hydraulic_vqls c_molecule_vqe_skqd; do DYLD_INSERT_LIBRARIES=/usr/lib/libgmalloc.dylib MallocScribble=1 DYLD_LIBRARY_PATH=$PWD/build ./examples/build/ubsan/$b 2>&1 | grep -E '^(PASS|FAIL)|rror' | sed 's/^/gmalloc+ubsan: /'; done`

## Output Tail (<= 45 lines)

```text
Python 3.12.0
make: Nothing to be done for `all'.
  random search, 600 uniform draws scored exactly: best error 1.2076
  | 1q-c | 0.834, 3.166 | H | 5 | 0 | 0.99892 | 0.3378 | 0.6622 | 1 | 0 | EXACT|NOISELESS | False | GATED |
  | 1q-c | 0.834, 3.166 | H | 5 | 4096 | 0.99537 | 0.3367 | 0.6622 | 3 | 12288 | NOISELESS | True | GATED |
  [ok] HHL 5Q sweep (4 systems x 3 inputs, m=3, exact): median fidelity 0.9759 >= 0.95 (min 0.9003, max 0.9997)
  [ok] ReadoutFix sets MITIGATED
  | 0 | 0.00 | 0.7427 | 0.9790 | 1.00 | 1.00 | circ 8 shots 0 2q 176 flags EXACT qpu_eq False | circ 24 shots 0 2q 1584 flags EXACT|MITIGATED qpu_eq False |
  | 0 | 0.10 | 0.7359 | 1.0318 | 1.00 | 1.00 | circ 8 shots 0 2q 176 flags EXACT qpu_eq False | circ 24 shots 0 2q 1584 flags EXACT|MITIGATED qpu_eq False |
  | 1 | 0.00 | 0.7308 | 0.9227 | 1.00 | 1.00 | circ 8 shots 0 2q 176 flags EXACT qpu_eq False | circ 24 shots 0 2q 1584 flags EXACT|MITIGATED qpu_eq False |
  | 1 | 0.10 | 0.7242 | 0.9728 | 1.00 | 1.00 | circ 8 shots 0 2q 176 flags EXACT qpu_eq False | circ 24 shots 0 2q 1584 flags EXACT|MITIGATED qpu_eq False |
  | ZNE LINEAR (1,3) 15000/fold | 0.8516 (analytic 0.8576) | 0.01265 | 5.016 | circ 16 shots 240000 2q 704 flags MITIGATED qpu_eq True |
  | ZNE EXPONENTIAL (1,3) 15000/fold | 0.9118 (analytic 0.9106) | 0.02168 | 14.728 | circ 16 shots 240000 2q 704 flags MITIGATED qpu_eq True |
  | 10 | 1 | 0.0152 | 0.0156 | 0.0161 | 1.065 |
  | 12 | 1 | 0.3848 | 0.3816 | 0.3831 | 0.996 |
  | 10 | 0 | 0.0268 | 0.0641 | 0.1019 | 3.805 |
acceptance: 124 passed, 0 failed in 54.7 s (87 arms) -> build/acceptance-Onurs-MacBook-Air.json
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -g -fsanitize=undefined -fno-sanitize-recover=all -I../include c_hydraulic_vqls.c -o build/ubsan/c_hydraulic_vqls -L/Users/odanaci/Dropbox/SURF/qiskit_scaluq_c/build -lhyq -Wl,-rpath,/Users/odanaci/Dropbox/SURF/qiskit_scaluq_c/build -lm
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -g -fsanitize=undefined -fno-sanitize-recover=all -I../include c_molecule_vqe_skqd.c -o build/ubsan/c_molecule_vqe_skqd -L/Users/odanaci/Dropbox/SURF/qiskit_scaluq_c/build -lhyq -Wl,-rpath,/Users/odanaci/Dropbox/SURF/qiskit_scaluq_c/build -lm
| VQLS raw (refine 0) | 7.780e-03 | 0.999933 | 4664 | 9328000 | 0x2 | yes |
PASS c_hydraulic_vqls
| method | energy reported (Ha) | exact <H> at final angle | error (mHa) | circuits | shots | flags | qpu_eq |
PASS c_molecule_vqe_skqd
8192-shot std-error of <Z_a Z_l>: 0.0108
PASS py_ourense_qkernel
resumed == uninterrupted bitwise: True; promote_log: True; total shots paid 162000 vs 162000 uninterrupted
permanent failure -> HYQ_E_BACKEND: offline-qpu: RuntimeError: device offline for maintenance
PASS py_fault_tolerant_vqe
gmalloc+ubsan: PASS c_hydraulic_vqls
gmalloc+ubsan: | method | energy reported (Ha) | exact <H> at final angle | error (mHa) | circuits | shots | flags | qpu_eq |
gmalloc+ubsan: PASS c_molecule_vqe_skqd
```
