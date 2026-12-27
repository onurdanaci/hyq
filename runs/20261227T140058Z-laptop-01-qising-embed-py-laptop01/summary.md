# Run Summary — `20261227T140058Z-laptop-01-qising-embed-py-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r024d-ising-embed-py-dwave` · **Commit:** `f397a2e`
- **Exit Code:** `2` · **Walltime:** `12.442s`
- **Command:** `sh ~/hyq_work/r024d_l1.sh`

## Output Tail (<= 45 lines)

```text
[cuda] FAILED rc=2
g++ -std=c++17 -pedantic -Wall -Wextra -Werror -O2 -fPIC -fvisibility=hidden -fopenmp -I../include -Isrc -c src/presolve_qpbo.cpp -o ../build/qising_obj/presolve_qpbo.o
g++ -std=c++17 -pedantic -Wall -Wextra -Werror -O2 -fPIC -fvisibility=hidden -fopenmp -I../include -Isrc -c src/samplers_cpu.cpp -o ../build/qising_obj/samplers_cpu.o
g++ -std=c++17 -pedantic -Wall -Wextra -Werror -O2 -fPIC -fvisibility=hidden -fopenmp -I../include -Isrc -c src/krylov_ref.cpp -o ../build/qising_obj/krylov_ref.o
g++ -std=c++17 -pedantic -Wall -Wextra -Werror -O2 -fPIC -fvisibility=hidden -fopenmp -I../include -Isrc -c src/linsolver.cpp -o ../build/qising_obj/linsolver.o
g++ -std=c++17 -pedantic -Wall -Wextra -Werror -O2 -fPIC -fvisibility=hidden -fopenmp -I../include -Isrc -c src/discrete_ls.cpp -o ../build/qising_obj/discrete_ls.o
g++ -std=c++17 -pedantic -Wall -Wextra -Werror -O2 -fPIC -fvisibility=hidden -fopenmp -I../include -Isrc -c src/lns.cpp -o ../build/qising_obj/lns.o
g++ -std=c++17 -pedantic -Wall -Wextra -Werror -O2 -fPIC -fvisibility=hidden -fopenmp -I../include -Isrc -c src/minorminer_embed.cpp -o ../build/qising_obj/minorminer_embed.o
/usr/local/cuda/bin/nvcc -std=c++17 -O3 -arch=sm_86 -Xcompiler -fPIC,-fvisibility=hidden,-Wall,-Wextra -Werror all-warnings -I../include -Isrc -c src/gpu_ising.cu -o ../build/qising_obj/gpu_ising.o
g++ -shared -Wl,-soname,libqising.so -Wl,--version-script=src/qising.map -fopenmp ../build/qising_obj/bqm_hubo.o ../build/qising_obj/presolve_qpbo.o ../build/qising_obj/samplers_cpu.o ../build/qising_obj/krylov_ref.o ../build/qising_obj/linsolver.o ../build/qising_obj/discrete_ls.o ../build/qising_obj/lns.o ../build/qising_obj/minorminer_embed.o ../build/qising_obj/gpu_ising.o -lm -L/usr/local/cuda/lib64 -Wl,-rpath,/usr/local/cuda/lib64 -lcusparse -lcublas -lcudart -o ../build/libqising.so
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -DQISING_TEST_CUDA=1 -I../include tests/test_ising_core.c -L../build -lqising -lm -Wl,-rpath,/home/odanaci/hyq_work/qiskit_scaluq_c/build -o ../build/test_ising_core
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -DQISING_TEST_CUDA=1 -I../include tests/test_ising_solvers.c -L../build -lqising -lm -Wl,-rpath,/home/odanaci/hyq_work/qiskit_scaluq_c/build -o ../build/test_ising_solvers
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -DQISING_TEST_CUDA=1 -I../include -Isrc -I/usr/local/cuda/include -c tests/test_ising_cuda.c -o ../build/qising_obj/test_ising_cuda.o
g++ -fopenmp ../build/qising_obj/test_ising_cuda.o ../build/qising_obj/bqm_hubo.o ../build/qising_obj/presolve_qpbo.o ../build/qising_obj/samplers_cpu.o ../build/qising_obj/krylov_ref.o ../build/qising_obj/linsolver.o ../build/qising_obj/discrete_ls.o ../build/qising_obj/lns.o ../build/qising_obj/minorminer_embed.o ../build/qising_obj/gpu_ising.o -lm -L/usr/local/cuda/lib64 -Wl,-rpath,/usr/local/cuda/lib64 -lcusparse -lcublas -lcudart -o ../build/test_ising_cuda
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include tests/test_ising_embed.c -L../build -lqising -lpthread -lm -Wl,-rpath,/home/odanaci/hyq_work/qiskit_scaluq_c/build -o ../build/test_ising_embed
tests/test_ising_embed.c: In function ‘check_embedding’:
tests/test_ising_embed.c:193:37: error: argument 1 range [18446744071562067968, 18446744073709551615] exceeds maximum object size 9223372036854775807 [-Werror=alloc-size-larger-than=]
  193 |         int32_t *roots = (int32_t *)calloc((size_t)n, sizeof(int32_t));
      |                                     ^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
In file included from tests/test_ising_embed.c:13:
/usr/include/stdlib.h:543:14: note: in a call to allocation function ‘calloc’ declared here
  543 | extern void *calloc (size_t __nmemb, size_t __size)
      |              ^~~~~~
cc1: all warnings being treated as errors
make: *** [Makefile:112: ../build/test_ising_embed] Error 1
make: Leaving directory '/home/odanaci/hyq_work/qiskit_scaluq_c/ising'
```
