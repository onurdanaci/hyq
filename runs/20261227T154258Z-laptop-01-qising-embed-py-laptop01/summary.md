# Run Summary — `20261227T154258Z-laptop-01-qising-embed-py-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r024d-ising-embed-py-dwave` · **Commit:** `bf8af88`
- **Exit Code:** `0` · **Walltime:** `387.246s`
- **Command:** `sh ~/hyq_work/r024d_l1.sh`

## Output Tail (<= 45 lines)

```text
[stub]   CMR K12 -> Zephyr(3): 31 qubits, max chain 6, 111.7 ms
[stub]   CMR 3-regular N=24 -> Zephyr(3): 28 qubits, max chain 2, 92.9 ms
[stub]   K80 on star(100): E_EMBED after 8.15 s (weights saturated at 1e150)
[stub]   Ax=b (4x4 Laplacian, B=3, 12 spins) over mock QPU: 15 steps, rel 1.13e-04, embed_calls 1, hits 15
[stub]   LNS N=40 k=10 x20 over mock QPU (K10 padded): E -52.0, embed_calls 1, hits 19
[stub] test_ising_embed: 61 passed, 0 failed
[stub] DIGEST cbb42c61b8d5cefd
[stub] pass
[ubsan] test_ising_core: 542 passed, 0 failed
[ubsan] test_ising_solvers: 266 passed, 0 failed
[ubsan] test_ising_cuda: 11 passed, 0 failed
[ubsan]   CMR K12 -> Zephyr(3): 31 qubits, max chain 6, 158.7 ms
[ubsan]   CMR 3-regular N=24 -> Zephyr(3): 28 qubits, max chain 2, 132.0 ms
[ubsan]   K80 on star(100): E_EMBED after 16.35 s (weights saturated at 1e150)
[ubsan]   Ax=b (4x4 Laplacian, B=3, 12 spins) over mock QPU: 15 steps, rel 1.13e-04, embed_calls 1, hits 15
[ubsan]   LNS N=40 k=10 x20 over mock QPU (K10 padded): E -52.0, embed_calls 1, hits 19
[ubsan] test_ising_embed: 61 passed, 0 failed
[asan] test_ising_core: 542 passed, 0 failed
[asan] test_ising_solvers: 266 passed, 0 failed
[asan] test_ising_cuda: 11 passed, 0 failed
[asan]   CMR K12 -> Zephyr(3): 31 qubits, max chain 6, 385.9 ms
[asan]   CMR 3-regular N=24 -> Zephyr(3): 28 qubits, max chain 2, 313.9 ms
[asan]   K80 on star(100): E_EMBED after 51.89 s (weights saturated at 1e150)
[asan]   Ax=b (4x4 Laplacian, B=3, 12 spins) over mock QPU: 15 steps, rel 1.13e-04, embed_calls 1, hits 15
[asan]   LNS N=40 k=10 x20 over mock QPU (K10 padded): E -52.0, embed_calls 1, hits 19
[asan] test_ising_embed: 61 passed, 0 failed
[py]   GIL: 0.42 s CPU_SA call, watchdog 791 ticks, max gap 0.6 ms
[py]   mock Zephyr(3) [-2,1]: K12 min E -39.500 (exact -39.500), chain breaks 0.0000, embed_calls 2, QPU calls 2
[py]   Ax=b over mock QPU: rel 1.13e-04 in 15 steps; LNS N=40: E -52.0; one embedding each
[py] test_qising (3.10.12, libqising.so): 99 passed, 0 failed, 0 skipped, 2.9 s
[pyasan] asan-instrumented libqising: /home/odanaci/hyq_work/qiskit_scaluq_c/build/qising_pyasan/libqising.so (Python 3.10.12)
[pyasan]   GIL: 0.45 s CPU_SA call, watchdog 838 ticks, max gap 0.6 ms
[pyasan]   mock Zephyr(3) [-2,1]: K12 min E -39.500 (exact -39.500), chain breaks 0.0000, embed_calls 2, QPU calls 2
[pyasan]   Ax=b over mock QPU: rel 1.13e-04 in 15 steps; LNS N=40: E -52.0; one embedding each
[pyasan] test_qising (3.10.12, libqising.so): 99 passed, 0 failed, 0 skipped, 6.0 s
[cmake] test_ising_core: 542 passed, 0 failed
[cmake] test_ising_solvers: 266 passed, 0 failed
[cmake]   CMR K12 -> Zephyr(3): 31 qubits, max chain 6, 111.0 ms
[cmake]   CMR 3-regular N=24 -> Zephyr(3): 28 qubits, max chain 2, 92.2 ms
[cmake]   K80 on star(100): E_EMBED after 7.97 s (weights saturated at 1e150)
[cmake]   Ax=b (4x4 Laplacian, B=3, 12 spins) over mock QPU: 15 steps, rel 1.13e-04, embed_calls 1, hits 15
[cmake]   LNS N=40 k=10 x20 over mock QPU (K10 padded): E -52.0, embed_calls 1, hits 19
[cmake] test_ising_embed: 61 passed, 0 failed
[cmake] extra-symbols=0
[bounds] pass
```
