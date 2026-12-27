# Run Summary — `20261227T153036Z-local-qising-embed-py-air`

- **Target:** `local` (`localhost`)
- **Round:** `r024d-ising-embed-py-dwave` · **Commit:** `b5b2fd9`
- **Exit Code:** `0` · **Walltime:** `120.495s`
- **Command:** `sh /private/tmp/claude-501/s/305095304063/scratchpad/r024d_lo.sh`

## Output Tail (<= 45 lines)

```text
[test] header-check: include/qising/*.h clean under -std=c99 and -std=c++17
[test] exports-check: 43 exported symbols, all qising_*
[test] test_ising_core: 542 passed, 0 failed
[test] test_ising_solvers: 266 passed, 0 failed
[test] test_ising_cuda: 11 passed, 0 failed
[test]   CMR K12 -> Zephyr(3): 31 qubits, max chain 6, 77.4 ms
[test]   CMR 3-regular N=24 -> Zephyr(3): 28 qubits, max chain 2, 63.4 ms
[test]   K80 on star(100): E_EMBED after 4.80 s (weights saturated at 1e150)
[test]   Ax=b (4x4 Laplacian, B=3, 12 spins) over mock QPU: 15 steps, rel 1.13e-04, embed_calls 1, hits 15
[test]   LNS N=40 k=10 x20 over mock QPU (K10 padded): E -52.0, embed_calls 1, hits 19
[test] test_ising_embed: 56 passed, 0 failed
[test] DIGEST 21208e56de9a7947
[test] pass
[ubsan] test_ising_core: 542 passed, 0 failed
[ubsan] test_ising_solvers: 266 passed, 0 failed
[ubsan] test_ising_cuda: 11 passed, 0 failed
[ubsan]   CMR K12 -> Zephyr(3): 31 qubits, max chain 6, 151.4 ms
[ubsan]   CMR 3-regular N=24 -> Zephyr(3): 28 qubits, max chain 2, 107.0 ms
[ubsan]   K80 on star(100): E_EMBED after 16.77 s (weights saturated at 1e150)
[ubsan]   Ax=b (4x4 Laplacian, B=3, 12 spins) over mock QPU: 15 steps, rel 1.13e-04, embed_calls 1, hits 15
[ubsan]   LNS N=40 k=10 x20 over mock QPU (K10 padded): E -52.0, embed_calls 1, hits 19
[ubsan] test_ising_embed: 56 passed, 0 failed
[hdr] /Library/Developer/CommandLineTools/usr/bin/make -C ising header-check
[hdr] header-check: include/qising/*.h clean under -std=c99 and -std=c++17
[py39]   GIL: 0.46 s CPU_SA call, watchdog 652 ticks, max gap 0.8 ms
[py39]   mock Zephyr(3) [-2,1]: K12 min E -39.500 (exact -39.500), chain breaks 0.0000, embed_calls 2, QPU calls 2
[py39]   Ax=b over mock QPU: rel 1.13e-04 in 15 steps; LNS N=40: E -52.0; one embedding each
[py39] SKIP: numpy/scipy fast path (not installed for 3.9.6)
[py39] test_qising (3.9.6, libqising.dylib): 74 passed, 0 failed, 1 skipped, 2.1 s
[py312]   GIL: 0.45 s CPU_SA call, watchdog 627 ticks, max gap 0.8 ms
[py312]   mock Zephyr(3) [-2,1]: K12 min E -39.500 (exact -39.500), chain breaks 0.0000, embed_calls 2, QPU calls 2
[py312]   Ax=b over mock QPU: rel 1.13e-04 in 15 steps; LNS N=40: E -52.0; one embedding each
[py312] SKIP: numpy/scipy fast path (not installed for 3.12.5)
[py312] test_qising (3.12.5, libqising.dylib): 75 passed, 0 failed, 1 skipped, 2.0 s
[py313]   GIL: 0.46 s CPU_SA call, watchdog 654 ticks, max gap 0.8 ms
[py313]   mock Zephyr(3) [-2,1]: K12 min E -39.500 (exact -39.500), chain breaks 0.0000, embed_calls 2, QPU calls 2
[py313]   Ax=b over mock QPU: rel 1.13e-04 in 15 steps; LNS N=40: E -52.0; one embedding each
[py313] SKIP: numpy/scipy fast path (not installed for 3.13.4)
[py313] test_qising (3.13.4, libqising.dylib): 75 passed, 0 failed, 1 skipped, 2.0 s
[py313np]   GIL: 0.47 s CPU_SA call, watchdog 651 ticks, max gap 0.8 ms
[py313np]   mock Zephyr(3) [-2,1]: K12 min E -39.500 (exact -39.500), chain breaks 0.0000, embed_calls 2, QPU calls 2
[py313np]   Ax=b over mock QPU: rel 1.13e-04 in 15 steps; LNS N=40: E -52.0; one embedding each
[py313np] test_qising (3.13.4, libqising.dylib): 90 passed, 0 failed, 0 skipped, 2.2 s
[bounds] pass
```
