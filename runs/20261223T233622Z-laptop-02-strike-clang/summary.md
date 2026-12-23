# Run Summary — `20261223T233622Z-laptop-02-strike-clang`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r011-opt-cmaes-cobyla` · **Commit:** `1a5f33b`
- **Exit Code:** `0` · **Walltime:** `3.467s`
- **Command:** `export PATH=/opt/homebrew/opt/llvm/bin:/opt/homebrew/opt/coreutils/libexec/gnubin:$PATH && cd ~/hyq_work/qiskit_scaluq_c && export CC=clang && make -C opt clean >/dev/null; timeout 500 make -C opt test CC=$CC 2>&1 | grep -E 'error|warning|FAIL|checks|GATE|passed|cmaes |cobyla ' ; timeout 500 make -C opt test-asan CC=$CC 2>&1 | grep -E 'error|ERROR|runtime|leak|FAIL|checks|GATE|passed' ; timeout 500 make -C opt test-cmaes-cobyla-asan CC=$CC 2>&1 | grep -E 'error|ERROR|runtime|leak|FAIL|checks|GATE'`

## Output Tail (<= 45 lines)

```text
clang -O2 -std=c99 -pedantic -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes -I../include -c src/hyq_opt.c -o build/hyq_opt.o
clang -O2 -std=c99 -pedantic -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes -I../include -c src/cmaes_cobyla.c -o build/cmaes_cobyla.o
clang -O2 -std=c99 -pedantic -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes -I../include tests/test_opt.c build/libhyq_opt.a -lm -o build/test_opt
FAIL tests/test_opt.c:398: cmaes stub NULL
FAIL tests/test_opt.c:399: cobyla stub NULL
test_opt: 2 FAILURES
clang -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -std=c99 -pedantic -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes -I../include src/hyq_opt.c src/cmaes_cobyla.c tests/test_opt.c -lm -o build/san_asan/test_opt
FAIL tests/test_opt.c:398: cmaes stub NULL
FAIL tests/test_opt.c:399: cobyla stub NULL
test_opt: 2 FAILURES
clang -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -std=c99 -pedantic -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes -I../include src/hyq_opt.c src/cmaes_cobyla.c tests/test_cmaes_cobyla.c -lm -o build/san_asan/test_cmaes_cobyla
cmaes_cobyla checks: 90, failures: 0
R011 KILL GATE: PASS
```
