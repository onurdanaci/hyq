# Run Summary — `20261224T000458Z-laptop-01-restrike1-gcc`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r011-opt-cmaes-cobyla` · **Commit:** `e73a775`
- **Exit Code:** `0` · **Walltime:** `8.193s`
- **Command:** `CC=gcc; cd ~/hyq_work/qiskit_scaluq_c && make -C opt clean >/dev/null; make -C opt test CC=$CC 2>&1 | grep -E 'checks|passed|FAIL|rror'; make -C opt test-asan test-cmaes-cobyla-asan CC=$CC 2>&1 | grep -E 'checks|passed|FAIL|rror|Sanitizer|leak'; $CC -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -std=c99 -Iinclude opt/src/hyq_opt.c opt/src/cmaes_cobyla.c opt/tests/test_polemos_cmaes_cobyla.c -lm -o opt/build/probe_asan && ./opt/build/probe_asan 2>&1 | grep -E 'hold|BROKEN|Sanitizer|leak'`

## Output Tail (<= 45 lines)

```text
gcc -O2 -std=c99 -pedantic -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes -I../include -c src/hyq_opt.c -o build/hyq_opt.o
gcc -O2 -std=c99 -pedantic -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes -I../include -c src/cmaes_cobyla.c -o build/cmaes_cobyla.o
gcc -O2 -std=c99 -pedantic -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes -I../include tests/test_opt.c build/libhyq_opt.a -lm -o build/test_opt
test_opt: all checks passed
gcc -O2 -std=c99 -pedantic -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes -I../include tests/test_cmaes_cobyla.c build/libhyq_opt.a -lm -o build/test_cmaes_cobyla
cmaes_cobyla checks: 97, failures: 0
gcc -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -std=c99 -pedantic -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes -I../include src/hyq_opt.c src/cmaes_cobyla.c tests/test_opt.c -lm -o build/san_asan/test_opt
test_opt: all checks passed
gcc -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -std=c99 -pedantic -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes -I../include src/hyq_opt.c src/cmaes_cobyla.c tests/test_cmaes_cobyla.c -lm -o build/san_asan/test_cmaes_cobyla
cmaes_cobyla checks: 97, failures: 0
gcc -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -std=c99 -pedantic -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes -I../include src/hyq_opt.c src/cmaes_cobyla.c tests/test_cmaes_cobyla.c -lm -o build/san_asan/test_cmaes_cobyla
cmaes_cobyla checks: 97, failures: 0
polemos cmaes_cobyla: 99 hold, 0 broken
```
