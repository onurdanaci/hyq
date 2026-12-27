# Run Summary — `20261227T132743Z-laptop-01-qising-cuda-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r024c-ising-cuda-kernels` · **Commit:** `d017324`
- **Exit Code:** `0` · **Walltime:** `533.828s`
- **Command:** `export PATH=/usr/local/cuda/bin:$PATH; step(){ n=$1; shift; "$@" > /tmp/q024c_$n.log 2>&1; rc=$?; grep -aE "passed|DIGEST|exports-check|header-check|extra-symbols|^pass|SUMMARY|LEAK|linsolve|Max-Cut|maxcut|TVD|parity|VRAM|coexist" /tmp/q024c_$n.log | sed "s/^/[$n] /"; [ $rc -eq 0 ] || { echo "[$n] FAILED rc=$rc"; tail -25 /tmp/q024c_$n.log; exit $rc; }; }; step clean make -s -C ising clean; step cuda make -C ising test USE_CUDA=1; step memcheck make -C ising test-cuda-memcheck USE_CUDA=1; step racecheck sh -c "QISING_CUDA_QUICK=1 compute-sanitizer --tool racecheck --error-exitcode 9 build/test_ising_cuda"; step libhyq make HYQ_CUDA=1 build/libhyq.so; step coexist make test-qising-coexist HYQ_CUDA=1; step stub sh -c "make -s -C ising clean && make -C ising test && make -C ising test-ubsan && make -C ising test-asan"; step bounds python3 _tools/check_boundaries.py`

## Output Tail (<= 45 lines)

```text
[coexist] test_coexist_hyq_qising: pass
[stub] g++ -std=c++17 -pedantic -Wall -Wextra -Werror -O2 -fPIC -fvisibility=hidden -fopenmp -I../include -Isrc -c src/linsolver.cpp -o ../build/qising_obj/linsolver.o
[stub] g++ -shared -Wl,-soname,libqising.so -Wl,--version-script=src/qising.map -fopenmp ../build/qising_obj/bqm_hubo.o ../build/qising_obj/presolve_qpbo.o ../build/qising_obj/samplers_cpu.o ../build/qising_obj/krylov_ref.o ../build/qising_obj/linsolver.o ../build/qising_obj/discrete_ls.o ../build/qising_obj/lns.o ../build/qising_obj/gpu_stub.o -lm  -o ../build/libqising.so
[stub] g++ -fopenmp ../build/qising_obj/test_ising_cuda.o ../build/qising_obj/bqm_hubo.o ../build/qising_obj/presolve_qpbo.o ../build/qising_obj/samplers_cpu.o ../build/qising_obj/krylov_ref.o ../build/qising_obj/linsolver.o ../build/qising_obj/discrete_ls.o ../build/qising_obj/lns.o ../build/qising_obj/gpu_stub.o -lm  -o ../build/test_ising_cuda
[stub] header-check: include/qising/*.h clean under -std=c99 and -std=c++17
[stub] exports-check: 40 exported symbols, all qising_*
[stub]   SQA SAMPLE_DIST 6Q TFIM gamma=0.0 P=32: TVD = 0.0050
[stub]   SQA SAMPLE_DIST 6Q TFIM gamma=0.5 P=32: TVD = 0.0048
[stub]   SQA SAMPLE_DIST 6Q TFIM gamma=2.0 P=32: TVD = 0.0083
[stub]   SQA SAMPLE_DIST P=1 gamma=0: TVD vs classical = 0.0056
[stub]   SQA SAMPLE_DIST P=16 gamma=1e-300: TVD vs classical = 0.0054
[stub]   HUBO native SA SAMPLE_DIST d=3 N=8 vartype=0: TVD = 0.0103
[stub]   HUBO native SA SAMPLE_DIST d=3 N=8 vartype=1: TVD = 0.0122
[stub] test_ising_core: 542 passed, 0 failed
[stub] test_ising_solvers: 264 passed, 0 failed
[stub] test_ising_cuda: 7 passed, 0 failed
[stub] DIGEST cbb42c61b8d5cefd
[stub] pass
[stub] g++ -std=c++17 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=undefined -fno-sanitize-recover=all -fopenmp -I../include -Isrc src/bqm_hubo.cpp src/presolve_qpbo.cpp src/samplers_cpu.cpp src/krylov_ref.cpp src/linsolver.cpp src/discrete_ls.cpp src/lns.cpp ../build/qising_ubsan/gpu_stub.o ../build/qising_ubsan/test_ising_core.o -lm -o ../build/test_ising_core_ubsan
[stub] g++ -std=c++17 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=undefined -fno-sanitize-recover=all -fopenmp -I../include -Isrc src/bqm_hubo.cpp src/presolve_qpbo.cpp src/samplers_cpu.cpp src/krylov_ref.cpp src/linsolver.cpp src/discrete_ls.cpp src/lns.cpp ../build/qising_ubsan/gpu_stub.o ../build/qising_ubsan/test_ising_solvers.o -lm -o ../build/test_ising_solvers_ubsan
[stub] g++ -std=c++17 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=undefined -fno-sanitize-recover=all -fopenmp -I../include -Isrc src/bqm_hubo.cpp src/presolve_qpbo.cpp src/samplers_cpu.cpp src/krylov_ref.cpp src/linsolver.cpp src/discrete_ls.cpp src/lns.cpp ../build/qising_ubsan/gpu_stub.o ../build/qising_ubsan/test_ising_cuda.o -lm -o ../build/test_ising_cuda_ubsan
[stub]   SQA SAMPLE_DIST 6Q TFIM gamma=0.0 P=32: TVD = 0.0050
[stub]   SQA SAMPLE_DIST 6Q TFIM gamma=0.5 P=32: TVD = 0.0048
[stub]   SQA SAMPLE_DIST 6Q TFIM gamma=2.0 P=32: TVD = 0.0083
[stub]   SQA SAMPLE_DIST P=1 gamma=0: TVD vs classical = 0.0056
[stub]   SQA SAMPLE_DIST P=16 gamma=1e-300: TVD vs classical = 0.0054
[stub]   HUBO native SA SAMPLE_DIST d=3 N=8 vartype=0: TVD = 0.0103
[stub]   HUBO native SA SAMPLE_DIST d=3 N=8 vartype=1: TVD = 0.0122
[stub] test_ising_core: 542 passed, 0 failed
[stub] test_ising_solvers: 264 passed, 0 failed
[stub] test_ising_cuda: 7 passed, 0 failed
[stub] g++ -std=c++17 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -fopenmp -I../include -Isrc src/bqm_hubo.cpp src/presolve_qpbo.cpp src/samplers_cpu.cpp src/krylov_ref.cpp src/linsolver.cpp src/discrete_ls.cpp src/lns.cpp ../build/qising_asan/gpu_stub.o ../build/qising_asan/test_ising_core.o -lm -o ../build/test_ising_core_asan
[stub] g++ -std=c++17 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -fopenmp -I../include -Isrc src/bqm_hubo.cpp src/presolve_qpbo.cpp src/samplers_cpu.cpp src/krylov_ref.cpp src/linsolver.cpp src/discrete_ls.cpp src/lns.cpp ../build/qising_asan/gpu_stub.o ../build/qising_asan/test_ising_solvers.o -lm -o ../build/test_ising_solvers_asan
[stub] g++ -std=c++17 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -fopenmp -I../include -Isrc src/bqm_hubo.cpp src/presolve_qpbo.cpp src/samplers_cpu.cpp src/krylov_ref.cpp src/linsolver.cpp src/discrete_ls.cpp src/lns.cpp ../build/qising_asan/gpu_stub.o ../build/qising_asan/test_ising_cuda.o -lm -o ../build/test_ising_cuda_asan
[stub]   SQA SAMPLE_DIST 6Q TFIM gamma=0.0 P=32: TVD = 0.0050
[stub]   SQA SAMPLE_DIST 6Q TFIM gamma=0.5 P=32: TVD = 0.0048
[stub]   SQA SAMPLE_DIST 6Q TFIM gamma=2.0 P=32: TVD = 0.0083
[stub]   SQA SAMPLE_DIST P=1 gamma=0: TVD vs classical = 0.0056
[stub]   SQA SAMPLE_DIST P=16 gamma=1e-300: TVD vs classical = 0.0054
[stub]   HUBO native SA SAMPLE_DIST d=3 N=8 vartype=0: TVD = 0.0103
[stub]   HUBO native SA SAMPLE_DIST d=3 N=8 vartype=1: TVD = 0.0122
[stub] test_ising_core: 542 passed, 0 failed
[stub] test_ising_solvers: 264 passed, 0 failed
[stub] test_ising_cuda: 7 passed, 0 failed
[bounds] pass
```
