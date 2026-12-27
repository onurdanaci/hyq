# Run Summary — `20261227T151905Z-laptop-02-qising-embed-py-laptop02`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r024d-ising-embed-py-dwave` · **Commit:** `f819a6b`
- **Exit Code:** `0` · **Walltime:** `184.897s`
- **Command:** `sh ~/hyq_work/r024d_l2.sh`

## Output Tail (<= 45 lines)

```text
[test] header-check: include/qising/*.h clean under -std=c99 and -std=c++17
[test] exports-check: 43 exported symbols, all qising_*
[test] test_ising_core: 542 passed, 0 failed
[test] test_ising_solvers: 266 passed, 0 failed
[test] test_ising_cuda: 11 passed, 0 failed
[test]   CMR K12 -> Zephyr(3): 31 qubits, max chain 6, 92.6 ms
[test]   CMR 3-regular N=24 -> Zephyr(3): 28 qubits, max chain 2, 48.8 ms
[test]   K80 on star(100): E_EMBED after 3.03 s (weights saturated at 1e150)
[test]   Ax=b (4x4 Laplacian, B=3, 12 spins) over mock QPU: 15 steps, rel 1.13e-04, embed_calls 1, hits 15
[test]   LNS N=40 k=10 x20 over mock QPU (K10 padded): E -52.0, embed_calls 1, hits 19
[test] test_ising_embed: 56 passed, 0 failed
[test] DIGEST 21208e56de9a7947
[test] pass
[ubsan] test_ising_core: 542 passed, 0 failed
[ubsan] test_ising_solvers: 266 passed, 0 failed
[ubsan] test_ising_cuda: 11 passed, 0 failed
[ubsan]   CMR K12 -> Zephyr(3): 31 qubits, max chain 6, 121.0 ms
[ubsan]   CMR 3-regular N=24 -> Zephyr(3): 28 qubits, max chain 2, 72.4 ms
[ubsan]   K80 on star(100): E_EMBED after 7.37 s (weights saturated at 1e150)
[ubsan]   Ax=b (4x4 Laplacian, B=3, 12 spins) over mock QPU: 15 steps, rel 1.13e-04, embed_calls 1, hits 15
[ubsan]   LNS N=40 k=10 x20 over mock QPU (K10 padded): E -52.0, embed_calls 1, hits 19
[ubsan] test_ising_embed: 56 passed, 0 failed
[asan] test_ising_core: 542 passed, 0 failed
[asan] test_ising_solvers: 266 passed, 0 failed
[asan] test_ising_cuda: 11 passed, 0 failed
[asan]   CMR K12 -> Zephyr(3): 31 qubits, max chain 6, 152.7 ms
[asan]   CMR 3-regular N=24 -> Zephyr(3): 28 qubits, max chain 2, 104.8 ms
[asan]   K80 on star(100): E_EMBED after 16.53 s (weights saturated at 1e150)
[asan]   Ax=b (4x4 Laplacian, B=3, 12 spins) over mock QPU: 15 steps, rel 1.13e-04, embed_calls 1, hits 15
[asan]   LNS N=40 k=10 x20 over mock QPU (K10 padded): E -52.0, embed_calls 1, hits 19
[asan] test_ising_embed: 56 passed, 0 failed
[py39]   GIL: 0.73 s CPU_SA call, watchdog 1196 ticks, max gap 0.7 ms
[py39]   mock Zephyr(3) [-2,1]: K12 min E -39.500 (exact -39.500), chain breaks 0.0000, embed_calls 2, QPU calls 2
[py39]   Ax=b over mock QPU: rel 1.13e-04 in 15 steps; LNS N=40: E -52.0; one embedding each
[py39] SKIP: numpy/scipy fast path (not installed for 3.9.6)
[py39] test_qising (3.9.6, libqising.dylib): 74 passed, 0 failed, 1 skipped, 2.5 s
[pyasan] asan-instrumented libqising: /Users/danac001/hyq_work/qiskit_scaluq_c/build/qising_pyasan/libqising.dylib (Python 3.12.16)
[pyasan]   GIL: 0.45 s CPU_SA call, watchdog 750 ticks, max gap 0.6 ms
[pyasan]   mock Zephyr(3) [-2,1]: K12 min E -39.500 (exact -39.500), chain breaks 0.0000, embed_calls 2, QPU calls 2
[pyasan]   Ax=b over mock QPU: rel 1.13e-04 in 15 steps; LNS N=40: E -52.0; one embedding each
[pyasan] SKIP: numpy/scipy fast path (not installed for 3.12.16)
[pyasan] test_qising (3.12.16, libqising.dylib): 75 passed, 0 failed, 1 skipped, 2.8 s
```
