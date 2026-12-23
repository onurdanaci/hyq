# Run Summary — `20261223T152856Z-alice-strike-test-asan-gcc14`

- **Target:** `alice` (`alice3`)
- **Round:** `r001-phase0-polemos-freeze` · **Commit:** `untracked`
- **Exit Code:** `2` · **Walltime:** `3.87s`
- **Command:** `source /etc/profile >/dev/null 2>&1; module purge >/dev/null 2>&1; module load GCC/14.3.0 >/dev/null 2>&1; gcc --version | head -1; rm -f build/test_core_asan; make CC=gcc test-asan`

## Output Tail (<= 45 lines)

```text
gcc (GCC) 11.5.0 20240719 (Red Hat 11.5.0-17)
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -Iinclude core/src/hyq_run.c core/src/ref_sim.c core/src/wrappers.c core/tests/test_core.c -lm -o build/test_core_asan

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
/usr/bin/ld: cannot find /usr/lib64/libasan.so.6.0.0
collect2: error: ld returned 1 exit status
make: *** [Makefile:47: build/test_core_asan] Error 1
```
