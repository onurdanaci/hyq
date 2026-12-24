# r012 · `02_strike` — Implement `acceptance/` and `examples/`

Owner: Claude Opus Hitman (strictly consumer-only; **zero edits** to `include/hyq/*.h`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`, `py/`).

## Inputs (<= 6 files, < 6,500 tokens)
- Working: `output/brief.md` (`../01_brief/output/brief.md`)
- Reference: `../../../../include/hyq/core.h`
- Reference: `../../../../include/hyq/alg.h`
- Reference: `../../../../_shared/honesty-rules.md`
- Reference: `../../../../py/hyq/__init__.py`
- Reference: `../../../../py/hyq/report.py`

Do NOT load: `_shared/blueprint.md`, `seed/`, `*/src/*` internals, or other rounds' `02_strike/`/`03_polemos/` archives.

## Process
1. Implement `acceptance/run_acceptance.py` (stdlib Python `>= 3.9`, driving `build/libhyq.{dylib,so}`) covering Gates A1, A2, and A4.
2. Implement `examples/{Makefile,c_hydraulic_vqls.c,c_molecule_vqe_skqd.c,py_ourense_qkernel.py,py_fault_tolerant_vqe.py}` covering Gate A3.
3. Verify on Air (`make test-acceptance && make test-examples`), `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`, OpenMP + `test-asan`), and `laptop-02` (`danac001@surf-macbookpro`, AppleClang + `test-asan`). Never use `snellius`.
4. Stamp run records in `runs/` with valid `check.md` (`pass`), run `python3 -I _tools/links.py` and `python3 _tools/check_boundaries.py`.

## Outputs
- `output/strike-report.md` (with exact measured tables, equal-budget controls, `cost` + `flags` + `qpu_equivalent`, and cross-host fold-scaling timings)
- `output/check.md` (`pass` or `fail: <why>`)

## Check
All Gates A1–A4 pass across Air, `laptop-01`, and `laptop-02`; zero edits to frozen headers or libraries; `links.py` 0 broken; `check_boundaries.py` `pass`.
