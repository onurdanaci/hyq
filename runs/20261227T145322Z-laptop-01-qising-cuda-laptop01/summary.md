# Run Summary — `20261227T145322Z-laptop-01-qising-cuda-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r024c-ising-cuda-kernels` · **Commit:** `7d98ed9`
- **Exit Code:** `0` · **Walltime:** `925.365s`
- **Command:** `export PATH=/usr/local/cuda/bin:$PATH; step(){ n=$1; shift; "$@" > /tmp/q024c_$n.log 2>&1; rc=$?; grep -aE "passed|DIGEST|exports-check|header-check|extra-symbols|^pass|SUMMARY|LEAK|linsolve|Max-Cut|maxcut|TVD|parity|VRAM|coexist" /tmp/q024c_$n.log | sed "s/^/[$n] /"; [ $rc -eq 0 ] || { echo "[$n] FAILED rc=$rc"; tail -25 /tmp/q024c_$n.log; exit $rc; }; }; step clean make -s -C ising clean; step cuda make -C ising test USE_CUDA=1; step memcheck make -C ising test-cuda-memcheck USE_CUDA=1; step racecheck sh -c "QISING_CUDA_QUICK=1 compute-sanitizer --tool racecheck --error-exitcode 9 build/test_ising_cuda"; step libhyq make HYQ_CUDA=1 build/libhyq.so; step coexist make test-qising-coexist HYQ_CUDA=1; step stub sh -c "make -s -C ising clean && make -C ising test && make -C ising test-ubsan && make -C ising test-asan"; step bounds python3 _tools/check_boundaries.py`

## Output Tail (<= 45 lines)

```text
[stub] exports-check: 43 exported symbols, all qising_*
[stub]   SQA SAMPLE_DIST 6Q TFIM gamma=0.0 P=32: TVD = 0.0050
[stub]   SQA SAMPLE_DIST 6Q TFIM gamma=0.5 P=32: TVD = 0.0048
[stub]   SQA SAMPLE_DIST 6Q TFIM gamma=2.0 P=32: TVD = 0.0083
[stub]   SQA SAMPLE_DIST P=1 gamma=0: TVD vs classical = 0.0056
[stub]   SQA SAMPLE_DIST P=16 gamma=1e-300: TVD vs classical = 0.0054
[stub]   HUBO native SA SAMPLE_DIST d=3 N=8 vartype=0: TVD = 0.0103
[stub]   HUBO native SA SAMPLE_DIST d=3 N=8 vartype=1: TVD = 0.0122
[stub] test_ising_core: 542 passed, 0 failed
[stub] test_ising_solvers: 266 passed, 0 failed
[stub] test_ising_cuda: 11 passed, 0 failed
[stub] test_ising_embed: 47 passed, 0 failed
[stub] DIGEST cbb42c61b8d5cefd
[stub] pass
[stub] g++ -std=c++17 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=undefined -fno-sanitize-recover=all -fopenmp -I../include -Isrc src/bqm_hubo.cpp src/presolve_qpbo.cpp src/samplers_cpu.cpp src/krylov_ref.cpp src/linsolver.cpp src/discrete_ls.cpp src/lns.cpp src/minorminer_embed.cpp ../build/qising_ubsan/gpu_stub.o ../build/qising_ubsan/test_ising_core.o -lpthread -lm -o ../build/test_ising_core_ubsan
[stub] g++ -std=c++17 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=undefined -fno-sanitize-recover=all -fopenmp -I../include -Isrc src/bqm_hubo.cpp src/presolve_qpbo.cpp src/samplers_cpu.cpp src/krylov_ref.cpp src/linsolver.cpp src/discrete_ls.cpp src/lns.cpp src/minorminer_embed.cpp ../build/qising_ubsan/gpu_stub.o ../build/qising_ubsan/test_ising_solvers.o -lpthread -lm -o ../build/test_ising_solvers_ubsan
[stub] g++ -std=c++17 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=undefined -fno-sanitize-recover=all -fopenmp -I../include -Isrc src/bqm_hubo.cpp src/presolve_qpbo.cpp src/samplers_cpu.cpp src/krylov_ref.cpp src/linsolver.cpp src/discrete_ls.cpp src/lns.cpp src/minorminer_embed.cpp ../build/qising_ubsan/gpu_stub.o ../build/qising_ubsan/test_ising_cuda.o -lpthread -lm -o ../build/test_ising_cuda_ubsan
[stub] g++ -std=c++17 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=undefined -fno-sanitize-recover=all -fopenmp -I../include -Isrc src/bqm_hubo.cpp src/presolve_qpbo.cpp src/samplers_cpu.cpp src/krylov_ref.cpp src/linsolver.cpp src/discrete_ls.cpp src/lns.cpp src/minorminer_embed.cpp ../build/qising_ubsan/gpu_stub.o ../build/qising_ubsan/test_ising_embed.o -lpthread -lm -o ../build/test_ising_embed_ubsan
[stub]   SQA SAMPLE_DIST 6Q TFIM gamma=0.0 P=32: TVD = 0.0050
[stub]   SQA SAMPLE_DIST 6Q TFIM gamma=0.5 P=32: TVD = 0.0048
[stub]   SQA SAMPLE_DIST 6Q TFIM gamma=2.0 P=32: TVD = 0.0083
[stub]   SQA SAMPLE_DIST P=1 gamma=0: TVD vs classical = 0.0056
[stub]   SQA SAMPLE_DIST P=16 gamma=1e-300: TVD vs classical = 0.0054
[stub]   HUBO native SA SAMPLE_DIST d=3 N=8 vartype=0: TVD = 0.0103
[stub]   HUBO native SA SAMPLE_DIST d=3 N=8 vartype=1: TVD = 0.0122
[stub] test_ising_core: 542 passed, 0 failed
[stub] test_ising_solvers: 266 passed, 0 failed
[stub] test_ising_cuda: 11 passed, 0 failed
[stub] test_ising_embed: 47 passed, 0 failed
[stub] g++ -std=c++17 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -fopenmp -I../include -Isrc src/bqm_hubo.cpp src/presolve_qpbo.cpp src/samplers_cpu.cpp src/krylov_ref.cpp src/linsolver.cpp src/discrete_ls.cpp src/lns.cpp src/minorminer_embed.cpp ../build/qising_asan/gpu_stub.o ../build/qising_asan/test_ising_core.o -lpthread -lm -o ../build/test_ising_core_asan
[stub] g++ -std=c++17 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -fopenmp -I../include -Isrc src/bqm_hubo.cpp src/presolve_qpbo.cpp src/samplers_cpu.cpp src/krylov_ref.cpp src/linsolver.cpp src/discrete_ls.cpp src/lns.cpp src/minorminer_embed.cpp ../build/qising_asan/gpu_stub.o ../build/qising_asan/test_ising_solvers.o -lpthread -lm -o ../build/test_ising_solvers_asan
[stub] g++ -std=c++17 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -fopenmp -I../include -Isrc src/bqm_hubo.cpp src/presolve_qpbo.cpp src/samplers_cpu.cpp src/krylov_ref.cpp src/linsolver.cpp src/discrete_ls.cpp src/lns.cpp src/minorminer_embed.cpp ../build/qising_asan/gpu_stub.o ../build/qising_asan/test_ising_cuda.o -lpthread -lm -o ../build/test_ising_cuda_asan
[stub] g++ -std=c++17 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -fopenmp -I../include -Isrc src/bqm_hubo.cpp src/presolve_qpbo.cpp src/samplers_cpu.cpp src/krylov_ref.cpp src/linsolver.cpp src/discrete_ls.cpp src/lns.cpp src/minorminer_embed.cpp ../build/qising_asan/gpu_stub.o ../build/qising_asan/test_ising_embed.o -lpthread -lm -o ../build/test_ising_embed_asan
[stub]   SQA SAMPLE_DIST 6Q TFIM gamma=0.0 P=32: TVD = 0.0050
[stub]   SQA SAMPLE_DIST 6Q TFIM gamma=0.5 P=32: TVD = 0.0048
[stub]   SQA SAMPLE_DIST 6Q TFIM gamma=2.0 P=32: TVD = 0.0083
[stub]   SQA SAMPLE_DIST P=1 gamma=0: TVD vs classical = 0.0056
[stub]   SQA SAMPLE_DIST P=16 gamma=1e-300: TVD vs classical = 0.0054
[stub]   HUBO native SA SAMPLE_DIST d=3 N=8 vartype=0: TVD = 0.0103
[stub]   HUBO native SA SAMPLE_DIST d=3 N=8 vartype=1: TVD = 0.0122
[stub] test_ising_core: 542 passed, 0 failed
[stub] test_ising_solvers: 266 passed, 0 failed
[stub] test_ising_cuda: 11 passed, 0 failed
[stub] test_ising_embed: 47 passed, 0 failed
[bounds] pass
```
