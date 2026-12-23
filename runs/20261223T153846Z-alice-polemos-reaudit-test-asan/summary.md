# Run Summary — `20261223T153846Z-alice-polemos-reaudit-test-asan`

- **Target:** `alice` (`alice3`)
- **Round:** `r001-phase0-polemos-freeze` · **Commit:** `e273b79`
- **Exit Code:** `0` · **Walltime:** `6.199s`
- **Command:** `source /etc/profile >/dev/null 2>&1; module load ALICE/default >/dev/null 2>&1; module load GCC/14.3.0 >/dev/null 2>&1; gcc --version | head -1; rm -f build/*; make CC=gcc CXX=g++ test-asan`

## Output Tail (<= 45 lines)

```text
gcc (GCC) 14.3.0
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -Iinclude -fPIC -c core/src/hyq_run.c -o build/hyq_run.o
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -Iinclude -fPIC -c core/src/ref_sim.c -o build/ref_sim.o
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -Iinclude -fPIC -c core/src/wrappers.c -o build/wrappers.o
ar rcs build/libhyq_core.a build/hyq_run.o build/ref_sim.o build/wrappers.o
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -Iinclude -fPIC -shared -fPIC core/src/hyq_run.c core/src/ref_sim.c core/src/wrappers.c -lm -o build/libhyq_core.so
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -Iinclude core/src/hyq_run.c core/src/ref_sim.c core/src/wrappers.c core/tests/test_core.c -lm -o build/test_core_asan
MallocNanoZone=0 ./build/test_core_asan
libhyq_core: ALL PHASE-0 C99 ACCEPTANCE TESTS PASSED.
python3 core/tests/test_ctypes_parity.py build/libhyq_core.so
ctypes parity: BITWISE EQUAL across all 8 steps (2048 shots/step).
python3 _tools/check_boundaries.py
pass

All library #include boundaries and domain-word firewalls verified clean.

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
