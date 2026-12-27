# Run Summary — `20261227T104209Z-laptop-01-qising-fix-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r024a-ising-core-cpu` · **Commit:** `5ff778e`
- **Exit Code:** `2` · **Walltime:** `5.2s`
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
[test] test_ising_core: 514 passed, 1 failed
[test] FAILED rc=2
make: Entering directory '/home/odanaci/hyq_work/qiskit_scaluq_c/ising'
g++ -std=c++17 -pedantic -Wall -Wextra -Werror -O2 -fPIC -fvisibility=hidden -fopenmp -I../include -Isrc -c src/bqm_hubo.cpp -o ../build/qising_obj/bqm_hubo.o
g++ -std=c++17 -pedantic -Wall -Wextra -Werror -O2 -fPIC -fvisibility=hidden -fopenmp -I../include -Isrc -c src/presolve_qpbo.cpp -o ../build/qising_obj/presolve_qpbo.o
g++ -std=c++17 -pedantic -Wall -Wextra -Werror -O2 -fPIC -fvisibility=hidden -fopenmp -I../include -Isrc -c src/samplers_cpu.cpp -o ../build/qising_obj/samplers_cpu.o
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -fvisibility=hidden -I../include -Isrc -c src/gpu_stub.c -o ../build/qising_obj/gpu_stub.o
g++ -shared -Wl,-soname,libqising.so -Wl,--version-script=src/qising.map -fopenmp ../build/qising_obj/bqm_hubo.o ../build/qising_obj/presolve_qpbo.o ../build/qising_obj/samplers_cpu.o ../build/qising_obj/gpu_stub.o -lm -o ../build/libqising.so
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include tests/test_ising_core.c -L../build -lqising -lm -Wl,-rpath,/home/odanaci/hyq_work/qiskit_scaluq_c/build -o ../build/test_ising_core
header-check: include/qising/*.h clean under -std=c99 and -std=c++17
exports-check: 28 exported symbols, all qising_*
../build/test_ising_core
FAIL tests/test_ising_core.c:1022: multi-scale QPBO battery: 1 violations, 23069 fixed (4000 models)
  SQA SAMPLE_DIST 6Q TFIM gamma=0.0 P=32: TVD = 0.0050
  SQA SAMPLE_DIST 6Q TFIM gamma=0.5 P=32: TVD = 0.0048
  SQA SAMPLE_DIST 6Q TFIM gamma=2.0 P=32: TVD = 0.0083
  SQA SAMPLE_DIST P=1 gamma=0: TVD vs classical = 0.0056
  SQA SAMPLE_DIST P=16 gamma=1e-300: TVD vs classical = 0.0054
  SA SAMPLE_DIST N=12 beta=0.70: KL(emp||exact) = 0.00462
  HUBO native SA SAMPLE_DIST d=3 N=8 vartype=0: TVD = 0.0103
  HUBO native SA SAMPLE_DIST d=3 N=8 vartype=1: TVD = 0.0122
test_ising_core: 514 passed, 1 failed
make: *** [Makefile:86: test] Error 1
make: Leaving directory '/home/odanaci/hyq_work/qiskit_scaluq_c/ising'
```
