# r017 · `03_polemos` — Cold Carbon Audit & `RE-AUDIT #1`

- **Auditor:** Carbon (High) (`78e3f2d9`)
- **Initial Verdict:** `FAIL` (`3 BLOCKER`, `9 MEDIUM`, `5 NON-BLOCKING`)
- **Final Verdict (`RE-AUDIT #1`):** **`PASS`** (`0 BLOCKER`, `0 MEDIUM`, `0 broken links`)

## Summary
- Verified all 17 files in `glossary/` and `wiki/` against frozen `HYQ_ABI = 3` headers (`core.h`, `device.h`, `compile.h`, `sim.h`, `opt.h`, `alg.h`), `py/hyq/`, `examples/`, `acceptance/run_acceptance.py`, `_shared/`, and `{core,compile,sim,opt,alg}/src/`.
- **Blockers resolved (`3/3`):** `B1` (`HYQ_FLAG_NOISELESS` / `qpu_equivalent`), `B2` (`compile.h <-> sim.h` firewall), `B3` (`core.h` header link).
- **Medium defects resolved (`9/9`):** `M1` (algorithm `options_init` defaults, `values`/`error` layouts incl. `GRAM_ONLY`), `M2` (`MAX_*_Q` limits & deferred `SCALUQ_SV`/`QULACS_SV`), `M3` (optimizer defaults), `M4` (`stateDiagram-v2` labels), `M5` (compiler defaults & wrapper contracts), `M6` (`hyq_opt` vtable classification), `M7` (`RZZ` lowering in Pass 1), `M8` ($\tau$, $r_d$, $T_{\mathrm{dep}}$ definitions), `M9` (`hyq_record_new` truncation + `.part`/`promote_log` resume).
- **Non-blocking polish resolved (`5/5`):** `N1`–`N5`.
- **Automated gates:** `links.py` `754 files, 1356 links and inputs checked, 0 broken`; `check_boundaries.py` `pass`; KaTeX `$` balance, Mermaid syntax, and table column parity `0 errors`.
