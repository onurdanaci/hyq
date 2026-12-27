# Run Summary — `20261227T111702Z-laptop-01-qising-solvers-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r024b-ising-linear-lns` · **Commit:** `def0616`
- **Exit Code:** `0` · **Walltime:** `123.883s`
- **Command:** `step(){ n=$1; shift; "$@" > /tmp/q024b_$n.log 2>&1; rc=$?; grep -E "passed|DIGEST|exports-check|header-check|Ising SA|random control|REF_KRYLOV|binary LS|LNS N|chain N|extra-symbols|^pass" /tmp/q024b_$n.log | sed "s/^/[$n] /"; [ $rc -eq 0 ] || { echo "[$n] FAILED rc=$rc"; tail -25 /tmp/q024b_$n.log; exit $rc; }; }; step clean make -s -C ising clean; step test make -C ising test; step ubsan make -C ising test-ubsan; step asan make -C ising test-asan; B=/tmp/qcm_$(date +%s); step cmake sh -c "~/hyq_work/cmkvenv/bin/cmake -S ising -B $B -DCMAKE_BUILD_TYPE=Release >/dev/null && ~/hyq_work/cmkvenv/bin/cmake --build $B -j8 >/dev/null && $B/test_ising_core && $B/test_ising_solvers && X=\$(nm -D --defined-only $B/libqising.so | awk \"NF>=3\" | grep -v \" qising_\" | grep -v QISING_1 | wc -l) && echo extra-symbols=\$X && [ \$X -eq 0 ]"; step bounds python3 _tools/check_boundaries.py`

## Output Tail (<= 45 lines)

```text
[ubsan]                                | REF_KRYLOV PCG IC(0)           8   4.33e-10    0.000
[ubsan]   binary LS M=16 N=20 k=4 trial 0: support exact, QPBO fixed  1 / 20 vars, E = 0.400000
[ubsan]   binary LS M=16 N=20 k=4 trial 1: support exact, QPBO fixed  1 / 20 vars, E = 0.400000
[ubsan]   binary LS M=16 N=20 k=4 trial 2: support exact, QPBO fixed  0 / 20 vars, E = 0.400000
[ubsan]   binary LS M=16 N=20 k=4 trial 3: support exact, QPBO fixed  0 / 20 vars, E = 0.400000
[ubsan]   binary LS QPBO-friendly P=12 (A = I + 1/4 band): support exact, QPBO fixed 12 / 12 vars
[ubsan]   LNS N=200 m=400 sub=40 iters=40: E_lns = -279.6831 | single-shot = -234.4970 | random(8000) = -77.7832 | full SA (equal sweep-spins) = -285.9857 | accept = 1.00
[ubsan]   chain N=80 sub=16 iters=40: E_lns = -73.340310337, E_dp = -73.340310337
[ubsan] test_ising_solvers: 220 passed, 0 failed
[asan] test_ising_core: 542 passed, 0 failed
[asan]                                | Ising SA (B bits, Jacobi)     19   6.89e-10    2.754
[asan]                                | random control (=budget)      80   8.21e-03   32.662
[asan]                                | REF_KRYLOV PCG Jacobi         13   3.26e-16    0.000
[asan]                                | REF_KRYLOV PCG IC(0)          10   7.85e-11    0.000
[asan]                                | Ising SA (B bits, Jacobi)     20   3.88e-10    3.106
[asan]                                | random control (=budget)     120   1.31e-03   48.582
[asan]                                | REF_KRYLOV PCG Jacobi         25   5.41e-16    0.000
[asan]                                | REF_KRYLOV PCG IC(0)           8   4.33e-10    0.000
[asan]   binary LS M=16 N=20 k=4 trial 0: support exact, QPBO fixed  1 / 20 vars, E = 0.400000
[asan]   binary LS M=16 N=20 k=4 trial 1: support exact, QPBO fixed  1 / 20 vars, E = 0.400000
[asan]   binary LS M=16 N=20 k=4 trial 2: support exact, QPBO fixed  0 / 20 vars, E = 0.400000
[asan]   binary LS M=16 N=20 k=4 trial 3: support exact, QPBO fixed  0 / 20 vars, E = 0.400000
[asan]   binary LS QPBO-friendly P=12 (A = I + 1/4 band): support exact, QPBO fixed 12 / 12 vars
[asan]   LNS N=200 m=400 sub=40 iters=40: E_lns = -279.6831 | single-shot = -234.4970 | random(8000) = -77.7832 | full SA (equal sweep-spins) = -285.9857 | accept = 1.00
[asan]   chain N=80 sub=16 iters=40: E_lns = -73.340310337, E_dp = -73.340310337
[asan] test_ising_solvers: 220 passed, 0 failed
[cmake] test_ising_core: 542 passed, 0 failed
[cmake]                                | Ising SA (B bits, Jacobi)     19   6.89e-10    1.096
[cmake]                                | random control (=budget)      80   8.21e-03   12.026
[cmake]                                | REF_KRYLOV PCG Jacobi         13   3.26e-16    0.000
[cmake]                                | REF_KRYLOV PCG IC(0)          10   7.85e-11    0.000
[cmake]                                | Ising SA (B bits, Jacobi)     20   3.88e-10    1.152
[cmake]                                | random control (=budget)     120   1.31e-03   18.234
[cmake]                                | REF_KRYLOV PCG Jacobi         25   5.41e-16    0.000
[cmake]                                | REF_KRYLOV PCG IC(0)           8   4.33e-10    0.000
[cmake]   binary LS M=16 N=20 k=4 trial 0: support exact, QPBO fixed  1 / 20 vars, E = 0.400000
[cmake]   binary LS M=16 N=20 k=4 trial 1: support exact, QPBO fixed  1 / 20 vars, E = 0.400000
[cmake]   binary LS M=16 N=20 k=4 trial 2: support exact, QPBO fixed  0 / 20 vars, E = 0.400000
[cmake]   binary LS M=16 N=20 k=4 trial 3: support exact, QPBO fixed  0 / 20 vars, E = 0.400000
[cmake]   binary LS QPBO-friendly P=12 (A = I + 1/4 band): support exact, QPBO fixed 12 / 12 vars
[cmake]   LNS N=200 m=400 sub=40 iters=40: E_lns = -279.6831 | single-shot = -234.4970 | random(8000) = -77.7832 | full SA (equal sweep-spins) = -285.9857 | accept = 1.00
[cmake]   chain N=80 sub=16 iters=40: E_lns = -73.340310337, E_dp = -73.340310337
[cmake] test_ising_solvers: 220 passed, 0 failed
[cmake] extra-symbols=0
[bounds] pass
```
