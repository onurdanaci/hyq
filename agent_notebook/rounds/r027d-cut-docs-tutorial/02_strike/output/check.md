pass

r027d-cut-docs-tutorial re-strike 1 complete (answers `claude-opus-hitman` reciprocal audit `0ab7519`, `0B / 2M / 3N`; ready for RE-AUDIT #1):
- MEDIUM-01: all 42 `include/hyq/cut.h` citations corrected in `map/objects/abi/hyq-cut.md` (133/133 verified strictly across all 6 cited files, 0 failures).
- MEDIUM-02: Tutorial 4.17 `O_pm` changed to amplitude-dependent `<Z_0> = cos(0.3)`; Cell 19 `if USE_GPU:` runs live `<Z_0>` (`0.00e+00`) + `W1 forged` (`1.42e-14`) CPU-vs-GPU parity (verified on `laptop-01` RTX 3050 Ti); `RECORDED_LAPTOP01_G7` linked to `runs/20261228T194828Z-laptop-01-cut-workflows-gpu-default-v2/summary.md`; frozen-literal kill-gate assertions removed from Cell 20.
- NIT-01: `decode_flags(r.flags)` + `r.cost` printed on exact and `ReadoutFix` results.
- NIT-02: `"fidelity of the best-cost random draw (0.1919)"` and `5.09x` aligned across `wiki/15` and Tutorial 4.17.
- NIT-03: `wiki/15` §2.6 `variance` -> `shots`.
- Air CPU re-execution 16.25 s (0 errors, 0 stderr, 204/204 handles closed); `check_boundaries.py` pass; `links.py` 2030 files / 3955 links / 0 broken; banned-word scan 0 hits.
