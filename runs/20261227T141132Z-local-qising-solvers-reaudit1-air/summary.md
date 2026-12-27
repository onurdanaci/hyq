# Run Summary — `20261227T141132Z-local-qising-solvers-reaudit1-air`

- **Target:** `local` (`localhost`)
- **Round:** `r024b-ising-linear-lns` · **Commit:** `b88ab0f`
- **Exit Code:** `0` · **Walltime:** `116.115s`
- **Command:** `step(){ n=$1; shift; "$@" > /tmp/q024b_$n.log 2>&1; rc=$?; grep -E "passed|DIGEST|exports-check|header-check|extra-symbols|^pass" /tmp/q024b_$n.log | sed "s/^/[$n] /"; [ $rc -eq 0 ] || { echo "[$n] FAILED rc=$rc"; tail -25 /tmp/q024b_$n.log; exit $rc; }; }; step clean make -s -C ising clean; step test make -C ising test; step ubsan make -C ising test-ubsan; step hdr make qising-header-check; step bounds python3 _tools/check_boundaries.py`

## Output Tail (<= 45 lines)

```text
[test] header-check: include/qising/*.h clean under -std=c99 and -std=c++17
[test] exports-check: 43 exported symbols, all qising_*
[test] test_ising_core: 542 passed, 0 failed
[test] test_ising_solvers: 266 passed, 0 failed
[test] test_ising_cuda: 7 passed, 0 failed
[test] test_ising_embed: 47 passed, 0 failed
[test] DIGEST 21208e56de9a7947
[test] pass
[ubsan] test_ising_core: 542 passed, 0 failed
[ubsan] test_ising_solvers: 266 passed, 0 failed
[ubsan] test_ising_cuda: 7 passed, 0 failed
[ubsan] test_ising_embed: 47 passed, 0 failed
[hdr] /Library/Developer/CommandLineTools/usr/bin/make -C ising header-check
[hdr] header-check: include/qising/*.h clean under -std=c99 and -std=c++17
[bounds] pass
```
