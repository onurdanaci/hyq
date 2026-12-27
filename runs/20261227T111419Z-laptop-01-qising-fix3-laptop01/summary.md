# Run Summary — `20261227T111419Z-laptop-01-qising-fix3-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r024a-ising-core-cpu` · **Commit:** `ddbb73a`
- **Exit Code:** `0` · **Walltime:** `36.303s`
- **Command:** `step(){ n=$1; shift; "$@" > /tmp/q024a_$n.log 2>&1; rc=$?; grep -E "passed|DIGEST|exports-check|header-check|TVD|KL\(|^pass|extra-symbols" /tmp/q024a_$n.log | sed "s/^/[$n] /"; [ $rc -eq 0 ] || { echo "[$n] FAILED rc=$rc"; tail -25 /tmp/q024a_$n.log; exit $rc; }; }; step clean make -s -C ising clean; step test make -C ising test; step ubsan make -C ising test-ubsan; step asan make -C ising test-asan; B=/tmp/qcm_$(date +%s); step cmake sh -c "~/hyq_work/cmkvenv/bin/cmake -S ising -B $B -DCMAKE_BUILD_TYPE=Release >/dev/null && ~/hyq_work/cmkvenv/bin/cmake --build $B -j8 >/dev/null && $B/test_ising_core && X=\$(nm -D --defined-only $B/libqising.so | awk \"NF>=3\" | grep -v \" qising_\" | grep -v QISING_1 | wc -l) && echo extra-symbols=\$X && [ \$X -eq 0 ]"`

## Output Tail (<= 45 lines)

```text
[test] header-check: include/qising/*.h clean under -std=c99 and -std=c++17
[test] exports-check: 28 exported symbols, all qising_*
[test]   SQA SAMPLE_DIST 6Q TFIM gamma=0.0 P=32: TVD = 0.0050
[test]   SQA SAMPLE_DIST 6Q TFIM gamma=0.5 P=32: TVD = 0.0048
[test]   SQA SAMPLE_DIST 6Q TFIM gamma=2.0 P=32: TVD = 0.0083
[test]   SQA SAMPLE_DIST P=1 gamma=0: TVD vs classical = 0.0056
[test]   SQA SAMPLE_DIST P=16 gamma=1e-300: TVD vs classical = 0.0054
[test]   SA SAMPLE_DIST N=12 beta=0.70: KL(emp||exact) = 0.00462
[test]   HUBO native SA SAMPLE_DIST d=3 N=8 vartype=0: TVD = 0.0103
[test]   HUBO native SA SAMPLE_DIST d=3 N=8 vartype=1: TVD = 0.0122
[test] test_ising_core: 542 passed, 0 failed
[test] DIGEST cbb42c61b8d5cefd
[test] pass
[ubsan]   SQA SAMPLE_DIST 6Q TFIM gamma=0.0 P=32: TVD = 0.0050
[ubsan]   SQA SAMPLE_DIST 6Q TFIM gamma=0.5 P=32: TVD = 0.0048
[ubsan]   SQA SAMPLE_DIST 6Q TFIM gamma=2.0 P=32: TVD = 0.0083
[ubsan]   SQA SAMPLE_DIST P=1 gamma=0: TVD vs classical = 0.0056
[ubsan]   SQA SAMPLE_DIST P=16 gamma=1e-300: TVD vs classical = 0.0054
[ubsan]   SA SAMPLE_DIST N=12 beta=0.70: KL(emp||exact) = 0.00462
[ubsan]   HUBO native SA SAMPLE_DIST d=3 N=8 vartype=0: TVD = 0.0103
[ubsan]   HUBO native SA SAMPLE_DIST d=3 N=8 vartype=1: TVD = 0.0122
[ubsan] test_ising_core: 542 passed, 0 failed
[asan]   SQA SAMPLE_DIST 6Q TFIM gamma=0.0 P=32: TVD = 0.0050
[asan]   SQA SAMPLE_DIST 6Q TFIM gamma=0.5 P=32: TVD = 0.0048
[asan]   SQA SAMPLE_DIST 6Q TFIM gamma=2.0 P=32: TVD = 0.0083
[asan]   SQA SAMPLE_DIST P=1 gamma=0: TVD vs classical = 0.0056
[asan]   SQA SAMPLE_DIST P=16 gamma=1e-300: TVD vs classical = 0.0054
[asan]   SA SAMPLE_DIST N=12 beta=0.70: KL(emp||exact) = 0.00462
[asan]   HUBO native SA SAMPLE_DIST d=3 N=8 vartype=0: TVD = 0.0103
[asan]   HUBO native SA SAMPLE_DIST d=3 N=8 vartype=1: TVD = 0.0122
[asan] test_ising_core: 542 passed, 0 failed
[cmake]   SQA SAMPLE_DIST 6Q TFIM gamma=0.0 P=32: TVD = 0.0050
[cmake]   SQA SAMPLE_DIST 6Q TFIM gamma=0.5 P=32: TVD = 0.0048
[cmake]   SQA SAMPLE_DIST 6Q TFIM gamma=2.0 P=32: TVD = 0.0083
[cmake]   SQA SAMPLE_DIST P=1 gamma=0: TVD vs classical = 0.0056
[cmake]   SQA SAMPLE_DIST P=16 gamma=1e-300: TVD vs classical = 0.0054
[cmake]   SA SAMPLE_DIST N=12 beta=0.70: KL(emp||exact) = 0.00462
[cmake]   HUBO native SA SAMPLE_DIST d=3 N=8 vartype=0: TVD = 0.0103
[cmake]   HUBO native SA SAMPLE_DIST d=3 N=8 vartype=1: TVD = 0.0122
[cmake] test_ising_core: 542 passed, 0 failed
[cmake] extra-symbols=0
```
