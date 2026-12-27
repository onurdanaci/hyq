# Run Summary — `20261227T142900Z-laptop-01-qising-embed-py-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r024d-ising-embed-py-dwave` · **Commit:** `383114d`
- **Exit Code:** `1` · **Walltime:** `373.697s`
- **Command:** `sh ~/hyq_work/r024d_l1.sh`

## Output Tail (<= 45 lines)

```text
[ubsan]   Ax=b (4x4 Laplacian, B=3, 12 spins) over mock QPU: 15 steps, rel 1.13e-04, embed_calls 1, hits 15
[ubsan]   LNS N=40 k=10 x20 over mock QPU (K10 padded): E -52.0, embed_calls 1, hits 19
[ubsan] test_ising_embed: 47 passed, 0 failed
[asan] test_ising_core: 542 passed, 0 failed
[asan] test_ising_solvers: 266 passed, 0 failed
[asan] test_ising_cuda: 7 passed, 0 failed
[asan]   CMR K12 -> Zephyr(3): 31 qubits, max chain 6, 399.3 ms
[asan]   CMR 3-regular N=24 -> Zephyr(3): 28 qubits, max chain 2, 323.4 ms
[asan]   K80 on star(100): E_EMBED after 53.30 s (weights saturated at 1e150)
[asan]   Ax=b (4x4 Laplacian, B=3, 12 spins) over mock QPU: 15 steps, rel 1.13e-04, embed_calls 1, hits 15
[asan]   LNS N=40 k=10 x20 over mock QPU (K10 padded): E -52.0, embed_calls 1, hits 19
[asan] test_ising_embed: 47 passed, 0 failed
[py]   GIL: 0.79 s CPU_SA call, watchdog 1450 ticks, max gap 0.6 ms
[py]   mock Zephyr(3) [-2,1]: K12 min E -39.500 (exact -39.500), chain breaks 0.0000, embed_calls 2, QPU calls 2
[py]   Ax=b over mock QPU: rel 1.13e-04 in 15 steps; LNS N=40: E -52.0; one embedding each
[py] test_qising (3.10.12, libqising.so): 55 passed, 0 failed, 0 skipped, 3.3 s
[pyasan] asan-instrumented libqising: /home/odanaci/hyq_work/qiskit_scaluq_c/build/qising_pyasan/libqising.so (Python 3.10.12)
[pyasan]   GIL: 0.46 s CPU_SA call, watchdog 857 ticks, max gap 0.6 ms
[pyasan]   mock Zephyr(3) [-2,1]: K12 min E -39.500 (exact -39.500), chain breaks 0.0000, embed_calls 2, QPU calls 2
[pyasan]   Ax=b over mock QPU: rel 1.13e-04 in 15 steps; LNS N=40: E -52.0; one embedding each
[pyasan] test_qising (3.10.12, libqising.so): 55 passed, 0 failed, 0 skipped, 5.8 s
[cmake] FAILED rc=1
    =================================================================
    ==220602==ERROR: LeakSanitizer: detected memory leaks
    
    Direct leak of 313 byte(s) in 7 object(s) allocated from:
        #0 0x7d1101cb4887 in __interceptor_malloc ../../../../src/libsanitizer/asan/asan_malloc_linux.cpp:145
        #1 0x42d9b4  (/usr/bin/x86_64-linux-gnu-gcc-11+0x42d9b4)
    
    Direct leak of 264 byte(s) in 3 object(s) allocated from:
        #0 0x7d1101cb4887 in __interceptor_malloc ../../../../src/libsanitizer/asan/asan_malloc_linux.cpp:145
        #1 0x42db9d  (/usr/bin/x86_64-linux-gnu-gcc-11+0x42db9d)
    
    SUMMARY: AddressSanitizer: 577 byte(s) leaked in 10 allocation(s).
    gmake[1]: *** [CMakeFiles/cmTC_a5502.dir/build.make:81: CMakeFiles/cmTC_a5502.dir/testCCompiler.c.o] Error 1
    gmake[1]: Leaving directory '/tmp/qcm_1798382109/CMakeFiles/CMakeScratch/TryCompile-LzTWJi'
    gmake: *** [Makefile:134: cmTC_a5502/fast] Error 2
    
    



  CMake will not be able to correctly generate this project.
Call Stack (most recent call first):
  CMakeLists.txt:6 (project)
```
