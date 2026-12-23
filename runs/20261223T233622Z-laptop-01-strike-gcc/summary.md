# Run Summary — `20261223T233622Z-laptop-01-strike-gcc`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r011-opt-cmaes-cobyla` · **Commit:** `1a5f33b`
- **Exit Code:** `0` · **Walltime:** `3.754s`
- **Command:** `cd ~/hyq_work/qiskit_scaluq_c && export CC=gcc && make -C opt clean >/dev/null; timeout 500 make -C opt test CC=$CC 2>&1 | grep -E 'error|warning|FAIL|checks|GATE|passed|cmaes |cobyla ' ; timeout 500 make -C opt test-asan CC=$CC 2>&1 | grep -E 'error|ERROR|runtime|leak|FAIL|checks|GATE|passed' ; timeout 500 make -C opt test-cmaes-cobyla-asan CC=$CC 2>&1 | grep -E 'error|ERROR|runtime|leak|FAIL|checks|GATE'`

## Output Tail (<= 45 lines)

```text
Indirect leak of 96 byte(s) in 1 object(s) allocated from:
Indirect leak of 96 byte(s) in 1 object(s) allocated from:
Indirect leak of 48 byte(s) in 1 object(s) allocated from:
Indirect leak of 32 byte(s) in 1 object(s) allocated from:
Indirect leak of 32 byte(s) in 1 object(s) allocated from:
Indirect leak of 32 byte(s) in 1 object(s) allocated from:
Indirect leak of 32 byte(s) in 1 object(s) allocated from:
Indirect leak of 32 byte(s) in 1 object(s) allocated from:
Indirect leak of 32 byte(s) in 1 object(s) allocated from:
Indirect leak of 32 byte(s) in 1 object(s) allocated from:
Indirect leak of 24 byte(s) in 1 object(s) allocated from:
Indirect leak of 24 byte(s) in 1 object(s) allocated from:
Indirect leak of 16 byte(s) in 1 object(s) allocated from:
Indirect leak of 16 byte(s) in 1 object(s) allocated from:
Indirect leak of 16 byte(s) in 1 object(s) allocated from:
Indirect leak of 16 byte(s) in 1 object(s) allocated from:
Indirect leak of 16 byte(s) in 1 object(s) allocated from:
Indirect leak of 16 byte(s) in 1 object(s) allocated from:
Indirect leak of 16 byte(s) in 1 object(s) allocated from:
Indirect leak of 16 byte(s) in 1 object(s) allocated from:
Indirect leak of 16 byte(s) in 1 object(s) allocated from:
Indirect leak of 16 byte(s) in 1 object(s) allocated from:
Indirect leak of 16 byte(s) in 1 object(s) allocated from:
Indirect leak of 16 byte(s) in 1 object(s) allocated from:
Indirect leak of 16 byte(s) in 1 object(s) allocated from:
Indirect leak of 16 byte(s) in 1 object(s) allocated from:
Indirect leak of 16 byte(s) in 1 object(s) allocated from:
Indirect leak of 16 byte(s) in 1 object(s) allocated from:
Indirect leak of 16 byte(s) in 1 object(s) allocated from:
Indirect leak of 16 byte(s) in 1 object(s) allocated from:
SUMMARY: AddressSanitizer: 1928 byte(s) leaked in 33 allocation(s).
gcc -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -std=c99 -pedantic -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes -I../include src/hyq_opt.c src/cmaes_cobyla.c tests/test_cmaes_cobyla.c -lm -o build/san_asan/test_cmaes_cobyla
==25335==ERROR: LeakSanitizer: detected memory leaks
Direct leak of 440 byte(s) in 1 object(s) allocated from:
Indirect leak of 96 byte(s) in 1 object(s) allocated from:
Indirect leak of 72 byte(s) in 1 object(s) allocated from:
Indirect leak of 72 byte(s) in 1 object(s) allocated from:
Indirect leak of 32 byte(s) in 1 object(s) allocated from:
Indirect leak of 24 byte(s) in 1 object(s) allocated from:
Indirect leak of 24 byte(s) in 1 object(s) allocated from:
Indirect leak of 24 byte(s) in 1 object(s) allocated from:
Indirect leak of 24 byte(s) in 1 object(s) allocated from:
Indirect leak of 24 byte(s) in 1 object(s) allocated from:
Indirect leak of 24 byte(s) in 1 object(s) allocated from:
SUMMARY: AddressSanitizer: 856 byte(s) leaked in 11 allocation(s).
```
