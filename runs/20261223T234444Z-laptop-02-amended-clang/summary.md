# Run Summary — `20261223T234444Z-laptop-02-amended-clang`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r011-opt-cmaes-cobyla` · **Commit:** `eff96dc`
- **Exit Code:** `0` · **Walltime:** `4.516s`
- **Command:** `export PATH=/opt/homebrew/opt/llvm/bin:/opt/homebrew/opt/coreutils/libexec/gnubin:/opt/homebrew/bin:$PATH; cd ~/hyq_work/qiskit_scaluq_c && make -C opt clean >/dev/null; make -C opt test CC=clang 2>&1 | grep -E 'checks|passed|FAIL|rror'; make -C opt test-asan test-cmaes-cobyla-asan CC=clang 2>&1 | grep -E 'checks|passed|FAIL|rror|Sanitizer'`

## Output Tail (<= 45 lines)

```text
clang -O2 -std=c99 -pedantic -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes -I../include -c src/hyq_opt.c -o build/hyq_opt.o
clang -O2 -std=c99 -pedantic -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes -I../include -c src/cmaes_cobyla.c -o build/cmaes_cobyla.o
clang -O2 -std=c99 -pedantic -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes -I../include tests/test_opt.c build/libhyq_opt.a -lm -o build/test_opt
test_opt: all checks passed
clang -O2 -std=c99 -pedantic -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes -I../include tests/test_cmaes_cobyla.c build/libhyq_opt.a -lm -o build/test_cmaes_cobyla
cmaes_cobyla checks: 88, failures: 0
clang -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -std=c99 -pedantic -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes -I../include src/hyq_opt.c src/cmaes_cobyla.c tests/test_opt.c -lm -o build/san_asan/test_opt
test_opt: all checks passed
clang -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -std=c99 -pedantic -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes -I../include src/hyq_opt.c src/cmaes_cobyla.c tests/test_cmaes_cobyla.c -lm -o build/san_asan/test_cmaes_cobyla
cmaes_cobyla checks: 88, failures: 0
clang -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -std=c99 -pedantic -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes -I../include src/hyq_opt.c src/cmaes_cobyla.c tests/test_cmaes_cobyla.c -lm -o build/san_asan/test_cmaes_cobyla
cmaes_cobyla checks: 88, failures: 0
```
