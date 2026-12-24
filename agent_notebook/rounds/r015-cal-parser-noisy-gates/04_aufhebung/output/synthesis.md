# r015 · `04_aufhebung` Synthesis — Calibration Parser & Pre-Fused Noisy-Gate Cache

- **Status:** `done` (2026-12-24)
- **Targets:** [`include/hyq/cal.h`](../../../../../include/hyq/cal.h), `cal/src/{cal_internal.h,cal_math.c,cal_parse.c,cal_cache.c}`, `py/hyq/cal.py` (frozen `HYQ_ABI = 3` headers untouched)
- **Final commit verified:** `4a75aef` (strike `060e6e5` + Re-Strike #1 `4a75aef` by Claude Opus Hitman; cold `03_polemos` `FAIL` -> **`RE-AUDIT #1` `PASS`** by Carbon `c413c589` + `Helium Fleet Runner` `748c075e`)

## Results
- **4-format pure-C99 parser:** `hyq` canonical `hardware.json`, IBM `backend_properties` JSON, Qiskit v2 `Target` JSON (incl. Heron fractional `rzz`/`rx` `"error": null`), and IBM Quantum Dashboard `.csv` (flexible headers, `: ` whitespace, `Hz`/`kHz`/`MHz`/`GHz`, `s`/`ms`/`us`/`ns`).
- **Pre-fused superoperators & `DIRECT_PTM` plug-in:** Worst table-vs-sim **`<= 5.33e-15`**, superop-vs-PTM **`4.44e-16`**, `DIRECT_PTM` plug-in **`<= 8.55e-15`**, `O(log f)` odd-fold binary exponentiation up to `INT32_MAX` (**`1.4–3.9 ms`**).
- **2-file FNV-1a-64 cache (`manifest.json` + `gates.hyqcal`):** Bit-exact round-trip, 133Q Heron load **`14.13–17.72 ms`** (`< 50 ms` gate; `14.42 MiB`).
- **3-host verification:** `test_cal` **`517/0`**, `test_cal.py` **`67/0`** (`ourense max |diff| = 0.000e+00`), `test-py` **`149/0`**, `test_sim` **`48,552/0`**, `make test` **`pass`** across Air (UBSan), `laptop-01` (GCC+OMP+ASan+UBSan+LSan), `laptop-02` (AppleClang+ASan+UBSan).
- **Traps promoted:** `#46`, `#47` in [`_shared/traps.md`](../../../../../_shared/traps.md).
- **Follow-up:** Append `cal` docs to `glossary/` and `wiki/` via Helium writers; launch Phase 7B `r016-alg-qaoa` (and `r018` Tutorial `4.1` using `CalBundle`).
