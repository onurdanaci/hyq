# Run Summary — `20261223T152823Z-alice-polemos-probes-asan`

- **Target:** `alice` (`alice3`)
- **Round:** `r001-phase0-polemos-freeze` · **Commit:** `untracked`
- **Exit Code:** `2` · **Walltime:** `2.507s`
- **Command:** `CC=gcc POLEMOS_SAN=address,undefined sh core/tests/run_polemos.sh`

## Output Tail (<= 45 lines)

```text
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
```
