pass

- r027c re-strike 1 (answers Carbon's 03_polemos fail, 0 blockers / 2 medium / 1 nit), strike-report.md section 7:
  - MEDIUM-01: `probe()` reads `f.energy_var`. G7 TRAJECTORIES now requires all 6 shot quantities, including the Track (a) forged energy, to have positive variance on CPU and GPU and to lie within 3.5 sigma. On the RTX 3050 Ti: 6 / 6, forged 1.51 sigma, max 1.69 sigma.
  - MEDIUM-02: G6 has a Track (a) row, W1 forged E (4Q) under ReadoutFix(4) at 20000 shots: -74.20981 +- 0.0072 against readout-free -74.20859 (0.17 sigma).
  - NIT-01: comment on the static readout slice vs per-item physical layouts (`slice_physical_readout`).
- `examples/cut_forge_workflows.py` 906 lines. It passes on Air (13.8 s), laptop-02 (11.7 s) and laptop-01 (default mode, 313.6 s); `make test-examples` passes.
- `check_boundaries.py` clean.

Earlier strike:
- r027c strike: `examples/cut_forge_workflows.py` (887 lines, stdlib only), wired into `examples/Makefile` (`make test-examples`) and `examples/CONTEXT.md`; nothing frozen touched.
- W1: 185-term census. Forged E(theta*) equals the exact 8Q mirror (|dE| 0.0, <= 1e-8) at 1.3090 mHa above FCI. The 4Q+4Q cut circuit of the same state equals the forged energy to 3.7e-13, and CutVQE reaches 1.3090 mHa. The 4 x 2Q arm reconstructs exactly (1.1e-13).
- W2: VQLS fidelity 0.977535, 5.1x the best equal-budget random draw (median 0.0004); cut == uncut 2.0e-15.
- W3: exact two-sided Krylov Gram, M = 4 E -7.217007, 48.2% of the error removed, variational; cut == uncut 2.4e-14.
- W4: QAOA ratios 0.8988 (p = 1) and 0.9429 (p = 2); cut == uncut <= 8.9e-15; 4 x 2Q chain over MuxBackend(4 x 3Q).
- G6: noisy Ourense SUPEROP_2N, ReadoutFix(4) 0.59 sigma and ReadoutFix(5) 0.78 sigma from the readout-free reference; ZNE; noisy MuxBackend == single device.
- G7: RTX 3050 Ti vs CPU on 12 quantities: 1.4e-14 / 1.4e-14 / 4.3e-14 noiseless, 1.4e-14 / 1.4e-14 Ourense, TRAJECTORIES 1.69 sigma; compute-sanitizer memcheck 0 errors, 0 bytes leaked.
- Passes on Air, laptop-02 and laptop-01 (default, full GPU, memcheck); `check_boundaries.py` clean; `links.py` 0 broken.
- Disclosed in strike-report.md section 2:
  - the Toeplitz W3 shortcut is non-variational;
  - the W1 block-VQE and 4 x 2Q energies;
  - the W2 forged LCU VQLS row and the W3 forging arm are not done;
  - the W4 4 x 2Q graph differs from p027;
  - the GPU default differs from the DQE demo;
  - one aborted memcheck run;
  - the runs used the r027b `3acce0f` Python, with the re-struck Python covered by the r027b v3 fleet runs.
