# Run Summary — `20261227T140100Z-laptop-02-qising-embed-py-laptop02`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r024d-ising-embed-py-dwave` · **Commit:** `f397a2e`
- **Exit Code:** `1` · **Walltime:** `175.64s`
- **Command:** `sh ~/hyq_work/r024d_l2.sh`

## Output Tail (<= 45 lines)

```text
[ubsan] test_ising_cuda: 7 passed, 0 failed
[ubsan]   CMR K12 -> Zephyr(3): 31 qubits, max chain 6, 119.3 ms
[ubsan]   CMR 3-regular N=24 -> Zephyr(3): 28 qubits, max chain 2, 73.2 ms
[ubsan]   K80 on star(100): E_EMBED after 7.39 s (weights saturated at 1e150)
[ubsan]   Ax=b (4x4 Laplacian, B=3, 12 spins) over mock QPU: 15 steps, rel 3.47e-16, embed_calls 1, hits 15
[ubsan]   LNS N=40 k=10 x20 over mock QPU (K10 padded): E -52.0, embed_calls 1, hits 19
[ubsan] test_ising_embed: 47 passed, 0 failed
[asan] test_ising_core: 542 passed, 0 failed
[asan] test_ising_solvers: 264 passed, 0 failed
[asan] test_ising_cuda: 7 passed, 0 failed
[asan]   CMR K12 -> Zephyr(3): 31 qubits, max chain 6, 152.8 ms
[asan]   CMR 3-regular N=24 -> Zephyr(3): 28 qubits, max chain 2, 104.8 ms
[asan]   K80 on star(100): E_EMBED after 16.55 s (weights saturated at 1e150)
[asan]   Ax=b (4x4 Laplacian, B=3, 12 spins) over mock QPU: 15 steps, rel 3.47e-16, embed_calls 1, hits 15
[asan]   LNS N=40 k=10 x20 over mock QPU (K10 padded): E -52.0, embed_calls 1, hits 19
[asan] test_ising_embed: 47 passed, 0 failed
[py39]   GIL: 0.73 s CPU_SA call, watchdog 1198 ticks, max gap 0.6 ms
[py39]   mock Zephyr(3) [-2,1]: K12 min E -39.500 (exact -39.500), chain breaks 0.0000, embed_calls 2, QPU calls 2
[py39]   Ax=b over mock QPU: rel 4.63e-17 in 15 steps; LNS N=40: E -52.0; one embedding each
[py39] SKIP: numpy/scipy fast path (not installed for 3.9.6)
[py39] test_qising (3.9.6, libqising.dylib): 44 passed, 0 failed, 1 skipped, 2.3 s
[pyasan] asan-instrumented libqising: /Users/danac001/hyq_work/qiskit_scaluq_c/build/qising_pyasan/libqising.dylib (Python 3.12.16)
[pyasan]   GIL: 0.47 s CPU_SA call, watchdog 778 ticks, max gap 0.7 ms
[pyasan]   mock Zephyr(3) [-2,1]: K12 min E -39.500 (exact -39.500), chain breaks 0.0000, embed_calls 2, QPU calls 2
[pyasan]   Ax=b over mock QPU: rel 4.63e-17 in 15 steps; LNS N=40: E -52.0; one embedding each
[pyasan] SKIP: numpy/scipy fast path (not installed for 3.12.16)
[pyasan] test_qising (3.12.16, libqising.dylib): 37 passed, 8 failed, 1 skipped, 2.7 s
[pyasan] FAILED rc=1
asan-instrumented libqising: /Users/danac001/hyq_work/qiskit_scaluq_c/build/qising_pyasan/libqising.dylib (Python 3.12.16)
FAIL: stdlib-only probe ran (rc -6): ==21145==ERROR: Interceptors are not working. This may be because AddressSanitizer is loaded too late (e.g. via dlopen). Please launch the executable with:
DYLD_INSERT_LIBRARIES=/Library/Developer/CommandLineTools/usr/lib/clang/21/lib/darwin/libclang_rt.asan_osx_dynamic.dylib
"interceptors not installed" && 0

FAIL: no numpy / scipy / dimod / dwave / hyq module loaded
FAIL: every loaded top-level module is stdlib or qising: []
FAIL: lazy physical SDK import fails with the pip hint
FAIL: lazy bqm SDK import fails with the pip hint
FAIL: lazy cqm SDK import fails with the pip hint
FAIL: lazy nl SDK import fails with the pip hint
FAIL: offline mock pipeline works with every non-stdlib package blocked
  GIL: 0.47 s CPU_SA call, watchdog 778 ticks, max gap 0.7 ms
  mock Zephyr(3) [-2,1]: K12 min E -39.500 (exact -39.500), chain breaks 0.0000, embed_calls 2, QPU calls 2
  Ax=b over mock QPU: rel 4.63e-17 in 15 steps; LNS N=40: E -52.0; one embedding each
SKIP: numpy/scipy fast path (not installed for 3.12.16)
test_qising (3.12.16, libqising.dylib): 37 passed, 8 failed, 1 skipped, 2.7 s
```
