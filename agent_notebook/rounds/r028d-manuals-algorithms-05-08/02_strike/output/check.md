pass

r028d-manuals-algorithms-05-08 re-strike 1 complete (answers `claude-opus-hitman` audit `fa91313` B1/B2 + N1/N3; ready for re-audit of lessons 06 & 08):
- B1 (`manual/08`): status prints and Try-Breaking-It checks now branch on `gpu["available"]` (`cuda_bsb` `E_UNSUPPORTED` on CPU stub; `num_reads=0` `E_ARG` on CUDA build). Verified live on Air CPU (`0.86 s`, `11/11` handles) and `laptop-01` CUDA (`unset 2.10 s` / `HYQ_USE_GPU=1 1.02 s`, live `bSB` `min_E = -15.0`, `"hyq" not in sys.modules`).
- B2 (`manual/06`, Honesty Rule 2): added classical RBF KRR (`gamma=0.1, 0.5`: both `100.0%`) on the exact same `16/8` split alongside `QKernel` (`100.0%`) and `Linear KRR` (`37.5%`), updated Panel (d) PNG (visually re-inspected), and stated plainly that classical RBF matches `QKernel`. Also applied N1 (5/5 excerpt labels) and N3 (SKQD symmetry-preserving control + diagnostic column labeling). Air CPU `0.473 s`, `29/29` handles closed.
- `hyq_portal.py check --strict --require-manuals` pass (31 files, 0 errors); `make docs-build` clean; `check_boundaries.py` pass; `links.py` 0 broken; 0 banned words; 0 `import hyq` in `08`.
