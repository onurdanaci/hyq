# Run Summary — `20261227T111702Z-laptop-02-qising-solvers-laptop02`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r024b-ising-linear-lns` · **Commit:** `def0616`
- **Exit Code:** `0` · **Walltime:** `56.621s`
- **Command:** `caffeinate -dimsu -t 1800 & CP=$!; trap 'kill $CP' EXIT; step(){ n=$1; shift; "$@" > /tmp/q024b_$n.log 2>&1; rc=$?; grep -E "passed|DIGEST|exports-check|header-check|Ising SA|random control|REF_KRYLOV|binary LS|LNS N|chain N|extra-symbols|^pass" /tmp/q024b_$n.log | sed "s/^/[$n] /"; [ $rc -eq 0 ] || { echo "[$n] FAILED rc=$rc"; tail -25 /tmp/q024b_$n.log; exit $rc; }; }; step clean make -s -C ising clean; step test make -C ising test; step asan make -C ising test-asan`

## Output Tail (<= 45 lines)

```text
[test] header-check: include/qising/*.h clean under -std=c99 and -std=c++17
[test] exports-check: 40 exported symbols, all qising_*
[test] test_ising_core: 542 passed, 0 failed
[test]                                | Ising SA (B bits, Jacobi)     19   6.89e-10    0.075
[test]                                | random control (=budget)      80   8.21e-03    0.656
[test]                                | REF_KRYLOV PCG Jacobi         13   5.22e-16    0.000
[test]                                | REF_KRYLOV PCG IC(0)          10   7.85e-11    0.000
[test]                                | Ising SA (B bits, Jacobi)     20   3.88e-10    0.062
[test]                                | random control (=budget)     120   1.31e-03    0.987
[test]                                | REF_KRYLOV PCG Jacobi         25   5.24e-16    0.000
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
[asan] test_ising_core: 542 passed, 0 failed
[asan]                                | Ising SA (B bits, Jacobi)     19   6.89e-10    0.196
[asan]                                | random control (=budget)      80   8.21e-03    3.439
[asan]                                | REF_KRYLOV PCG Jacobi         13   3.49e-16    0.000
[asan]                                | REF_KRYLOV PCG IC(0)          10   7.85e-11    0.000
[asan]                                | Ising SA (B bits, Jacobi)     20   3.88e-10    0.192
[asan]                                | random control (=budget)     120   1.31e-03    5.164
[asan]                                | REF_KRYLOV PCG Jacobi         25   5.45e-16    0.000
[asan]                                | REF_KRYLOV PCG IC(0)           8   4.33e-10    0.000
[asan]   binary LS M=16 N=20 k=4 trial 0: support exact, QPBO fixed  1 / 20 vars, E = 0.400000
[asan]   binary LS M=16 N=20 k=4 trial 1: support exact, QPBO fixed  1 / 20 vars, E = 0.400000
[asan]   binary LS M=16 N=20 k=4 trial 2: support exact, QPBO fixed  0 / 20 vars, E = 0.400000
[asan]   binary LS M=16 N=20 k=4 trial 3: support exact, QPBO fixed  0 / 20 vars, E = 0.400000
[asan]   binary LS QPBO-friendly P=12 (A = I + 1/4 band): support exact, QPBO fixed 12 / 12 vars
[asan]   LNS N=200 m=400 sub=40 iters=40: E_lns = -279.6831 | single-shot = -234.4970 | random(8000) = -77.7832 | full SA (equal sweep-spins) = -285.9857 | accept = 1.00
[asan]   chain N=80 sub=16 iters=40: E_lns = -73.340310337, E_dp = -73.340310337
[asan] test_ising_solvers: 220 passed, 0 failed
```
