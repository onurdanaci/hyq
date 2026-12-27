# Run Summary — `20261227T145326Z-local-qising-cuda-stub-air`

- **Target:** `local` (`localhost`)
- **Round:** `r024c-ising-cuda-kernels` · **Commit:** `0f478de`
- **Exit Code:** `0` · **Walltime:** `113.176s`
- **Command:** `step(){ n=$1; shift; "$@" > /tmp/q024c_$n.log 2>&1; rc=$?; grep -aE "passed|DIGEST|exports-check|header-check|extra-symbols|^pass|SUMMARY|LEAK|linsolve|Max-Cut|maxcut|TVD|parity|VRAM|coexist" /tmp/q024c_$n.log | sed "s/^/[$n] /"; [ $rc -eq 0 ] || { echo "[$n] FAILED rc=$rc"; tail -25 /tmp/q024c_$n.log; exit $rc; }; }; step clean make -s -C ising clean; step test make -C ising test; step ubsan make -C ising test-ubsan; step hdr make qising-header-check; step bounds python3 _tools/check_boundaries.py`

## Output Tail (<= 45 lines)

```text
[test] c++ -std=c++17 -pedantic -Wall -Wextra -Werror -O2 -fPIC -fvisibility=hidden  -I../include -Isrc -c src/linsolver.cpp -o ../build/qising_obj/linsolver.o
[test] c++ -dynamiclib -install_name @rpath/libqising.dylib -Wl,-exported_symbol,_qising_*  ../build/qising_obj/bqm_hubo.o ../build/qising_obj/presolve_qpbo.o ../build/qising_obj/samplers_cpu.o ../build/qising_obj/krylov_ref.o ../build/qising_obj/linsolver.o ../build/qising_obj/discrete_ls.o ../build/qising_obj/lns.o ../build/qising_obj/minorminer_embed.o ../build/qising_obj/gpu_stub.o -lm  -o ../build/libqising.dylib
[test] c++  ../build/qising_obj/test_ising_cuda.o ../build/qising_obj/bqm_hubo.o ../build/qising_obj/presolve_qpbo.o ../build/qising_obj/samplers_cpu.o ../build/qising_obj/krylov_ref.o ../build/qising_obj/linsolver.o ../build/qising_obj/discrete_ls.o ../build/qising_obj/lns.o ../build/qising_obj/minorminer_embed.o ../build/qising_obj/gpu_stub.o -lm  -o ../build/test_ising_cuda
[test] header-check: include/qising/*.h clean under -std=c99 and -std=c++17
[test] exports-check: 43 exported symbols, all qising_*
[test]   SQA SAMPLE_DIST 6Q TFIM gamma=0.0 P=32: TVD = 0.0050
[test]   SQA SAMPLE_DIST 6Q TFIM gamma=0.5 P=32: TVD = 0.0048
[test]   SQA SAMPLE_DIST 6Q TFIM gamma=2.0 P=32: TVD = 0.0083
[test]   SQA SAMPLE_DIST P=1 gamma=0: TVD vs classical = 0.0056
[test]   SQA SAMPLE_DIST P=16 gamma=1e-300: TVD vs classical = 0.0054
[test]   HUBO native SA SAMPLE_DIST d=3 N=8 vartype=0: TVD = 0.0103
[test]   HUBO native SA SAMPLE_DIST d=3 N=8 vartype=1: TVD = 0.0122
[test] test_ising_core: 542 passed, 0 failed
[test] test_ising_solvers: 266 passed, 0 failed
[test] test_ising_cuda: 11 passed, 0 failed
[test] test_ising_embed: 47 passed, 0 failed
[test] DIGEST 21208e56de9a7947
[test] pass
[ubsan] c++ -std=c++17 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=undefined -fno-sanitize-recover=all  -I../include -Isrc src/bqm_hubo.cpp src/presolve_qpbo.cpp src/samplers_cpu.cpp src/krylov_ref.cpp src/linsolver.cpp src/discrete_ls.cpp src/lns.cpp src/minorminer_embed.cpp ../build/qising_ubsan/gpu_stub.o ../build/qising_ubsan/test_ising_core.o -lpthread -lm -o ../build/test_ising_core_ubsan
[ubsan] c++ -std=c++17 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=undefined -fno-sanitize-recover=all  -I../include -Isrc src/bqm_hubo.cpp src/presolve_qpbo.cpp src/samplers_cpu.cpp src/krylov_ref.cpp src/linsolver.cpp src/discrete_ls.cpp src/lns.cpp src/minorminer_embed.cpp ../build/qising_ubsan/gpu_stub.o ../build/qising_ubsan/test_ising_solvers.o -lpthread -lm -o ../build/test_ising_solvers_ubsan
[ubsan] c++ -std=c++17 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=undefined -fno-sanitize-recover=all  -I../include -Isrc src/bqm_hubo.cpp src/presolve_qpbo.cpp src/samplers_cpu.cpp src/krylov_ref.cpp src/linsolver.cpp src/discrete_ls.cpp src/lns.cpp src/minorminer_embed.cpp ../build/qising_ubsan/gpu_stub.o ../build/qising_ubsan/test_ising_cuda.o -lpthread -lm -o ../build/test_ising_cuda_ubsan
[ubsan] c++ -std=c++17 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=undefined -fno-sanitize-recover=all  -I../include -Isrc src/bqm_hubo.cpp src/presolve_qpbo.cpp src/samplers_cpu.cpp src/krylov_ref.cpp src/linsolver.cpp src/discrete_ls.cpp src/lns.cpp src/minorminer_embed.cpp ../build/qising_ubsan/gpu_stub.o ../build/qising_ubsan/test_ising_embed.o -lpthread -lm -o ../build/test_ising_embed_ubsan
[ubsan]   SQA SAMPLE_DIST 6Q TFIM gamma=0.0 P=32: TVD = 0.0050
[ubsan]   SQA SAMPLE_DIST 6Q TFIM gamma=0.5 P=32: TVD = 0.0048
[ubsan]   SQA SAMPLE_DIST 6Q TFIM gamma=2.0 P=32: TVD = 0.0083
[ubsan]   SQA SAMPLE_DIST P=1 gamma=0: TVD vs classical = 0.0056
[ubsan]   SQA SAMPLE_DIST P=16 gamma=1e-300: TVD vs classical = 0.0054
[ubsan]   HUBO native SA SAMPLE_DIST d=3 N=8 vartype=0: TVD = 0.0103
[ubsan]   HUBO native SA SAMPLE_DIST d=3 N=8 vartype=1: TVD = 0.0122
[ubsan] test_ising_core: 542 passed, 0 failed
[ubsan] test_ising_solvers: 266 passed, 0 failed
[ubsan] test_ising_cuda: 11 passed, 0 failed
[ubsan] test_ising_embed: 47 passed, 0 failed
[hdr] /Library/Developer/CommandLineTools/usr/bin/make -C ising header-check
[hdr] header-check: include/qising/*.h clean under -std=c99 and -std=c++17
[bounds] pass
```
