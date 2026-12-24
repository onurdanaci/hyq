# Run Summary — `20261224T005701Z-laptop-01-accept-gcc-omp-asan`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r012-acceptance-examples` · **Commit:** `c9cd49b`
- **Exit Code:** `0` · **Walltime:** `37.486s`
- **Command:** `python3 --version && make all 2>&1 | tail -1 | cut -c1-50 && make test-acceptance 2>&1 | grep -E 'acceptance:|FAIL|Traceback|^  \| (10|12) \| ' && make -C examples clean >/dev/null; make test-examples 2>&1 | grep -E '^(PASS|FAIL)|error|runtime error|^\| VQLS|^\| SKQD|^resumed' && make -C examples test-asan 2>&1 | grep -E '^(PASS|FAIL|==)|ERROR|error|runtime error|leak'`

## Output Tail (<= 45 lines)

```text
Python 3.10.12
make: Nothing to be done for 'all'.
  | 10 | 1 | 0.0094 | 0.0149 | 0.0154 | 1.634 |
  | 12 | 1 | 0.2814 | 0.2824 | 0.2823 | 1.003 |
  | 10 | 0 | 0.0229 | 0.0451 | 0.0666 | 2.907 |
  [FAIL] 10Q fused t5/t1 1.634 <= 1.55
acceptance: 98 passed, 1 failed in 36.5 s (52 arms) -> /home/odanaci/hyq_work/qiskit_scaluq_c/build/acceptance-odanaci-Creator-M16-A11UD.json
FAILED: 10Q fused t5/t1 1.634 <= 1.55
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -g -fsanitize=undefined -fno-sanitize-recover=all -I../include c_hydraulic_vqls.c -o build/ubsan/c_hydraulic_vqls -L/home/odanaci/hyq_work/qiskit_scaluq_c/build -lhyq -Wl,-rpath,/home/odanaci/hyq_work/qiskit_scaluq_c/build -lm
c_hydraulic_vqls.c:131:15: error: ‘solve’ accessing 512 bytes in a region of size 40 [-Werror=stringop-overflow=]
c_hydraulic_vqls.c:127:11: error: ‘solve’ accessing 512 bytes in a region of size 40 [-Werror=stringop-overflow=]
c_hydraulic_vqls.c:128:11: error: ‘solve’ accessing 512 bytes in a region of size 40 [-Werror=stringop-overflow=]
cc1: all warnings being treated as errors
cc -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -I../include c_hydraulic_vqls.c -o build/asan/c_hydraulic_vqls -L/home/odanaci/hyq_work/qiskit_scaluq_c/build -lhyq -Wl,-rpath,/home/odanaci/hyq_work/qiskit_scaluq_c/build -lm
c_hydraulic_vqls.c:131:15: error: ‘solve’ accessing 512 bytes in a region of size 40 [-Werror=stringop-overflow=]
c_hydraulic_vqls.c:127:11: error: ‘solve’ accessing 512 bytes in a region of size 40 [-Werror=stringop-overflow=]
c_hydraulic_vqls.c:128:11: error: ‘solve’ accessing 512 bytes in a region of size 40 [-Werror=stringop-overflow=]
cc1: all warnings being treated as errors
```
