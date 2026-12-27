# Run Summary — `20261227T154300Z-laptop-02-qising-embed-py-laptop02`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r024d-ising-embed-py-dwave` · **Commit:** `bf8af88`
- **Exit Code:** `0` · **Walltime:** `179.727s`
- **Command:** `sh ~/hyq_work/r024d_l2.sh`

## Output Tail (<= 45 lines)

```text
[test] header-check: include/qising/*.h clean under -std=c99 and -std=c++17
[test] exports-check: 43 exported symbols, all qising_*
[test] test_ising_core: 542 passed, 0 failed
[test] test_ising_solvers: 266 passed, 0 failed
[test] test_ising_cuda: 11 passed, 0 failed
[test]   CMR K12 -> Zephyr(3): 31 qubits, max chain 6, 92.0 ms
[test]   CMR 3-regular N=24 -> Zephyr(3): 28 qubits, max chain 2, 48.9 ms
[test]   K80 on star(100): E_EMBED after 3.04 s (weights saturated at 1e150)
[test]   Ax=b (4x4 Laplacian, B=3, 12 spins) over mock QPU: 15 steps, rel 1.13e-04, embed_calls 1, hits 15
[test]   LNS N=40 k=10 x20 over mock QPU (K10 padded): E -52.0, embed_calls 1, hits 19
[test] test_ising_embed: 61 passed, 0 failed
[test] DIGEST 21208e56de9a7947
[test] pass
[ubsan] test_ising_core: 542 passed, 0 failed
[ubsan] test_ising_solvers: 266 passed, 0 failed
[ubsan] test_ising_cuda: 11 passed, 0 failed
[ubsan]   CMR K12 -> Zephyr(3): 31 qubits, max chain 6, 120.9 ms
[ubsan]   CMR 3-regular N=24 -> Zephyr(3): 28 qubits, max chain 2, 72.8 ms
[ubsan]   K80 on star(100): E_EMBED after 7.47 s (weights saturated at 1e150)
[ubsan]   Ax=b (4x4 Laplacian, B=3, 12 spins) over mock QPU: 15 steps, rel 1.13e-04, embed_calls 1, hits 15
[ubsan]   LNS N=40 k=10 x20 over mock QPU (K10 padded): E -52.0, embed_calls 1, hits 19
[ubsan] test_ising_embed: 61 passed, 0 failed
[asan] test_ising_core: 542 passed, 0 failed
[asan] test_ising_solvers: 266 passed, 0 failed
[asan] test_ising_cuda: 11 passed, 0 failed
[asan]   CMR K12 -> Zephyr(3): 31 qubits, max chain 6, 154.7 ms
[asan]   CMR 3-regular N=24 -> Zephyr(3): 28 qubits, max chain 2, 104.9 ms
[asan]   K80 on star(100): E_EMBED after 16.58 s (weights saturated at 1e150)
[asan]   Ax=b (4x4 Laplacian, B=3, 12 spins) over mock QPU: 15 steps, rel 1.13e-04, embed_calls 1, hits 15
[asan]   LNS N=40 k=10 x20 over mock QPU (K10 padded): E -52.0, embed_calls 1, hits 19
[asan] test_ising_embed: 61 passed, 0 failed
[py39]   GIL: 0.73 s CPU_SA call, watchdog 1194 ticks, max gap 0.7 ms
[py39]   mock Zephyr(3) [-2,1]: K12 min E -39.500 (exact -39.500), chain breaks 0.0000, embed_calls 2, QPU calls 2
[py39]   Ax=b over mock QPU: rel 1.13e-04 in 15 steps; LNS N=40: E -52.0; one embedding each
[py39] SKIP: numpy/scipy fast path (not installed for 3.9.6)
[py39] SKIP: RA1-1 numpy / scipy index gates (numpy not installed)
[py39] test_qising (3.9.6, libqising.dylib): 78 passed, 0 failed, 2 skipped, 2.4 s
[pyasan] asan-instrumented libqising: /Users/danac001/hyq_work/qiskit_scaluq_c/build/qising_pyasan/libqising.dylib (Python 3.12.16)
[pyasan]   GIL: 0.46 s CPU_SA call, watchdog 764 ticks, max gap 0.6 ms
[pyasan]   mock Zephyr(3) [-2,1]: K12 min E -39.500 (exact -39.500), chain breaks 0.0000, embed_calls 2, QPU calls 2
[pyasan]   Ax=b over mock QPU: rel 1.13e-04 in 15 steps; LNS N=40: E -52.0; one embedding each
[pyasan] SKIP: numpy/scipy fast path (not installed for 3.12.16)
[pyasan] SKIP: RA1-1 numpy / scipy index gates (numpy not installed)
[pyasan] test_qising (3.12.16, libqising.dylib): 79 passed, 0 failed, 2 skipped, 2.8 s
```
