# Run Summary — `20261227T141132Z-laptop-01-qising-solvers-reaudit1-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r024b-ising-linear-lns` · **Commit:** `383114d`
- **Exit Code:** `0` · **Walltime:** `307.379s`
- **Command:** `step(){ n=$1; shift; "$@" > /tmp/q024b_$n.log 2>&1; rc=$?; grep -E "passed|DIGEST|exports-check|header-check|extra-symbols|^pass" /tmp/q024b_$n.log | sed "s/^/[$n] /"; [ $rc -eq 0 ] || { echo "[$n] FAILED rc=$rc"; tail -25 /tmp/q024b_$n.log; exit $rc; }; }; step clean make -s -C ising clean; step test make -C ising test; step ubsan make -C ising test-ubsan; step asan make -C ising test-asan; B=/tmp/qcm_$(date +%s); step cmake sh -c "~/hyq_work/cmkvenv/bin/cmake -S ising -B $B -DCMAKE_BUILD_TYPE=Release >/dev/null && ~/hyq_work/cmkvenv/bin/cmake --build $B -j8 >/dev/null && $B/test_ising_core && $B/test_ising_solvers && X=\$(nm -D --defined-only $B/libqising.so | awk \"NF>=3\" | grep -v \" qising_\" | grep -v QISING_1 | wc -l) && echo extra-symbols=\$X && [ \$X -eq 0 ]"; step bounds python3 _tools/check_boundaries.py`

## Output Tail (<= 45 lines)

```text
[test] header-check: include/qising/*.h clean under -std=c99 and -std=c++17
[test] exports-check: 43 exported symbols, all qising_*
[test] test_ising_core: 542 passed, 0 failed
[test] test_ising_solvers: 266 passed, 0 failed
[test] test_ising_cuda: 7 passed, 0 failed
[test] test_ising_embed: 47 passed, 0 failed
[test] DIGEST cbb42c61b8d5cefd
[test] pass
[ubsan] test_ising_core: 542 passed, 0 failed
[ubsan] test_ising_solvers: 266 passed, 0 failed
[ubsan] test_ising_cuda: 7 passed, 0 failed
[ubsan] test_ising_embed: 47 passed, 0 failed
[asan] test_ising_core: 542 passed, 0 failed
[asan] test_ising_solvers: 266 passed, 0 failed
[asan] test_ising_cuda: 7 passed, 0 failed
[asan] test_ising_embed: 47 passed, 0 failed
[cmake] test_ising_core: 542 passed, 0 failed
[cmake] test_ising_solvers: 266 passed, 0 failed
[cmake] extra-symbols=0
[bounds] pass
```
