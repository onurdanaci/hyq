# Run Summary — `20261223T152819Z-alice-strike-test-asan-gcc`

- **Target:** `alice` (`alice3`)
- **Round:** `r001-phase0-polemos-freeze` · **Commit:** `untracked`
- **Exit Code:** `0` · **Walltime:** `3.812s`
- **Command:** `make CC=gcc test-asan 2>&1 | grep -v -E 'WARNING|post-quantum|openssh' | tail -30`

## Output Tail (<= 45 lines)

```text
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -Iinclude -fPIC -c core/src/hyq_run.c -o build/hyq_run.o
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -Iinclude -fPIC -c core/src/ref_sim.c -o build/ref_sim.o
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -Iinclude -fPIC -c core/src/wrappers.c -o build/wrappers.o
ar rcs build/libhyq_core.a build/hyq_run.o build/ref_sim.o build/wrappers.o
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -Iinclude -fPIC -shared -fPIC core/src/hyq_run.c core/src/ref_sim.c core/src/wrappers.c -lm -o build/libhyq_core.so
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -Iinclude core/src/hyq_run.c core/src/ref_sim.c core/src/wrappers.c core/tests/test_core.c -lm -o build/test_core_asan
/usr/bin/ld: cannot find /usr/lib64/libasan.so.6.0.0
collect2: error: ld returned 1 exit status
make: *** [Makefile:47: build/test_core_asan] Error 1

--- STDERR ---
** WARNING: connection is not using a post-quantum key exchange algorithm.
** This session may be vulnerable to "store now, decrypt later" attacks.
** The server may need to be upgraded. See https://openssh.com/pq.html
#############################################################

 Welkom bij de Alice SSH Gateway van de Universiteit Leiden

 Deze gateway dient slechts als SSH toegang tot ALICE 
 systemen. Oneigenlijk gebruik van deze server kan leiden 
 tot het ontzeggen van toegang.

 Welcome to the Leiden University ALICE SSH Gateway

 The only purpose of this gateway is SSH access to ALICE
 system. Improper use can lead to denial of access.

 More information is found at
 https://wiki.alice.universiteitleiden.nl

 helpdesk@alice.leidenuniv.nl

#############################################################
** WARNING: connection is not using a post-quantum key exchange algorithm.
** This session may be vulnerable to "store now, decrypt later" attacks.
** The server may need to be upgraded. See https://openssh.com/pq.html
```
