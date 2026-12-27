# r024d-ising-embed-py-dwave — `04_aufhebung` Synthesis

- **Closed commit:** `bf8af88` (incl. `RA-6` `b5b2fd9`); 3-host verification `a1579f2`; `03_polemos` `RE-AUDIT #2` **`PASS` (`0 BLOCKER / 0 MEDIUM / 0 NON-BLOCKING`)**
- **Public ABI:** Additive `qising_embedding_{stats,get_info,get_chain}` in `include/qising/core.h`; **`QISING_ABI = 1`**, `HYQ_ABI = 3` untouched, `0` bytes modified in `hyq`, `43/43` exported symbols strictly `qising_*`.

## Delivered Capabilities
1. **Deterministic CMR Minor Embedder (`ising/src/minorminer_embed.cpp`):** Per-context `(topology, hardware)` cache (`embed_calls == 1` over 15-step `Ax=b` & 20-step LNS), pre-indexed registered hardware graph, overlap weight cap `1e150`, pointer stability across cache growth, 4-thread determinism.
2. **`EXT_PHYSICAL_QPU` Pipeline & LNS `K_k` Padding:** Scaled UTC 2-norm chain strength, exact `(mantissa, exp2)` autoscale with 0-ULP range clamp (valid across `[-1e308, 1e308]` & subnormals), per-spin windowed tie-break unembedding, exact logical energies, callback & option checks before `nr == 0` / `max_lns_iters == 0`.
3. **Stdlib-Only `py/qising/` & Lazy D-Wave Providers:** Complete byte-exact LP64 `ctypes` mirrors (`CDLL` GIL release), strict `Trap #47` int/float/spin/dtype guards, CSR length/monotonicity/pattern verification, square-shape-preserving COO/dense `BQM`, `CFUNCTYPE` exception firewall with `BaseException` passthrough and mid-callback lock, zero-copy `numpy`/`scipy` parity, zero `import hyq`, lazy `dwave_physical` / `leap_hybrid`, offline `MockDWaveTransport`.

## Audit Cycle Summary
- `AUDIT #1` (`84a72de` -> `FAIL`, `7d98ed9`): `3` `BLOCKER` (`RA-1`–`RA-3`), `2` `MEDIUM` (`RA-4`–`RA-5`), `1` `NB` (`RA-6`); C `10/9`, py `2/18`.
- `RE-AUDIT #1` (`f819a6b` -> `FAIL`, `7adcb61`): `0` `BLOCKER` (orig `19/0` + `20/0`), `3` `MEDIUM` (`RA1-1`–`RA1-3`), `2` `NB`.
- `RE-AUDIT #2` (`bf8af88` -> **`PASS`**, `0/0/0`): `46/46` on `laptop-01` (`ASan+UBSan+LSan`), `45/46` on Air (`scipy 1.14.0` setter note); `0` sanitizer/leak errors.
