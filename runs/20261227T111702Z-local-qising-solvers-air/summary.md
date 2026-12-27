# Run Summary — `20261227T111702Z-local-qising-solvers-air`

- **Target:** `local` (`localhost`)
- **Round:** `r024b-ising-linear-lns` · **Commit:** `def0616`
- **Exit Code:** `0` · **Walltime:** `68.49s`
- **Command:** `step(){ n=$1; shift; "$@" > /tmp/q024b_$n.log 2>&1; rc=$?; grep -E "passed|DIGEST|exports-check|header-check|Ising SA|random control|REF_KRYLOV|binary LS|LNS N|chain N|extra-symbols|^pass" /tmp/q024b_$n.log | sed "s/^/[$n] /"; [ $rc -eq 0 ] || { echo "[$n] FAILED rc=$rc"; tail -25 /tmp/q024b_$n.log; exit $rc; }; }; step clean make -s -C ising clean; step test make -C ising test; step ubsan make -C ising test-ubsan; step hdr make qising-header-check; step bounds python3 _tools/check_boundaries.py`

## Output Tail (<= 45 lines)

```text
[test] header-check: include/qising/*.h clean under -std=c99 and -std=c++17
[test] exports-check: 40 exported symbols, all qising_*
[test] test_ising_core: 542 passed, 0 failed
[test]                                | Ising SA (B bits, Jacobi)     19   6.89e-10    0.077
[test]                                | random control (=budget)      80   8.21e-03    1.035
[test]                                | REF_KRYLOV PCG Jacobi         13   3.49e-16    0.000
[test]                                | REF_KRYLOV PCG IC(0)          10   7.85e-11    0.000
[test]                                | Ising SA (B bits, Jacobi)     20   3.88e-10    0.084
[test]                                | random control (=budget)     120   1.31e-03    1.560
[test]                                | REF_KRYLOV PCG Jacobi         25   5.45e-16    0.000
[test]                                | REF_KRYLOV PCG IC(0)           8   4.33e-10    0.000
[test]   binary LS M=16 N=20 k=4 trial 0: support exact, QPBO fixed  1 / 20 vars, E = 0.400000
[test]   binary LS M=16 N=20 k=4 trial 1: support exact, QPBO fixed  1 / 20 vars, E = 0.400000
[test]   binary LS M=16 N=20 k=4 trial 2: support exact, QPBO fixed  0 / 20 vars, E = 0.400000
[test]   binary LS M=16 N=20 k=4 trial 3: support exact, QPBO fixed  0 / 20 vars, E = 0.400000
[test]   binary LS QPBO-friendly P=12 (A = I + 1/4 band): support exact, QPBO fixed 12 / 12 vars
[test]   LNS N=200 m=400 sub=40 iters=40: E_lns = -279.6831 | single-shot = -234.4970 | random(8000) = -77.7832 | full SA (equal sweep-spins) = -285.9857 | accept = 1.00
[test]   chain N=80 sub=16 iters=40: E_lns = -73.340310337, E_dp = -73.340310337
[test] test_ising_solvers: 220 passed, 0 failed
[test] DIGEST 21208e56de9a7947
[test] pass
[ubsan] test_ising_core: 542 passed, 0 failed
[ubsan]                                | Ising SA (B bits, Jacobi)     19   6.89e-10    0.250
[ubsan]                                | random control (=budget)      80   8.21e-03    4.956
[ubsan]                                | REF_KRYLOV PCG Jacobi         13   3.49e-16    0.000
[ubsan]                                | REF_KRYLOV PCG IC(0)          10   7.85e-11    0.000
[ubsan]                                | Ising SA (B bits, Jacobi)     20   3.88e-10    0.265
[ubsan]                                | random control (=budget)     120   1.31e-03    7.391
[ubsan]                                | REF_KRYLOV PCG Jacobi         25   5.45e-16    0.000
[ubsan]                                | REF_KRYLOV PCG IC(0)           8   4.33e-10    0.000
[ubsan]   binary LS M=16 N=20 k=4 trial 0: support exact, QPBO fixed  1 / 20 vars, E = 0.400000
[ubsan]   binary LS M=16 N=20 k=4 trial 1: support exact, QPBO fixed  1 / 20 vars, E = 0.400000
[ubsan]   binary LS M=16 N=20 k=4 trial 2: support exact, QPBO fixed  0 / 20 vars, E = 0.400000
[ubsan]   binary LS M=16 N=20 k=4 trial 3: support exact, QPBO fixed  0 / 20 vars, E = 0.400000
[ubsan]   binary LS QPBO-friendly P=12 (A = I + 1/4 band): support exact, QPBO fixed 12 / 12 vars
[ubsan]   LNS N=200 m=400 sub=40 iters=40: E_lns = -279.6831 | single-shot = -234.4970 | random(8000) = -77.7832 | full SA (equal sweep-spins) = -285.9857 | accept = 1.00
[ubsan]   chain N=80 sub=16 iters=40: E_lns = -73.340310337, E_dp = -73.340310337
[ubsan] test_ising_solvers: 220 passed, 0 failed
[hdr] /Library/Developer/CommandLineTools/usr/bin/make -C ising header-check
[hdr] header-check: include/qising/*.h clean under -std=c99 and -std=c++17
[bounds] pass
```
