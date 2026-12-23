# 03_polemos - cold ICM Walk Test and adversarial ABI/core assassination (Claude Opus Hitman)

One job: open this workspace cold (zero prior chat history), validate the ICM Walk Test, and try to break `include/hyq/*.h` or `core/` before the Phase 0 header freeze.

## Inputs
- Working (this run): `../01_brief/output/brief.md`
- Working (this run): `../02_strike/output/strike-report.md`
- Reference (every run): `../../../../include/hyq/core.h`
- Reference (every run): `../../../../include/hyq/device.h`
- Reference (every run): `../../../../_shared/abi-rules.md`
- Reference (every run): `../../../../_shared/traps.md`

Do NOT load: `_shared/blueprint.md` or `_archive/`. Open sibling headers in `include/hyq/` one at a time only when checking Phase 1–3 constructor signatures so active context stays strictly under 8,000 tokens (~6,400 tokens baseline).

## Process
1. Confirm `../02_strike/output/check.md` line 1 is `pass`; if not, stop immediately.
2. **Part A — Cold ICM Walk Test:**
   - Run `python3 -I _tools/links.py` and `python3 _tools/check_boundaries.py` from workspace root.
   - Verify you could orient from `CLAUDE.md` -> `AGENTS.md` -> here in <= 2 hops, and flag any ambiguous contract or missing struct field that would block Phase 1 (`compile`, `sim`, `opt`) or Phase 2–3 (`VQE`, `VQLS`, `SKQD`, `RT-QKLS`, `HHL`, `PQC Kernels`).
3. **Part B — Adversarial C99 & Memory Red-Team Hit on `core/`:**
   - Read `core/src/hyq_run.c`, `core/src/wrappers.c`, and `core/src/ref_sim.c` with hostile intent.
   - Write and run adversarial edge-case tests in `core/tests/` under `make test-asan` probing: integer overflows, 0-item requests, dangling pointers across multiple `run()` calls, `record`/`replay` corruption or subnormal `%a` floats, `HYQ_ECR` / `HYQ_U3` / `HYQ_PAULI_ROT` sign/endianness conventions, `readout_fix` asymmetric edge weights, and `zne` variance propagation.

## Outputs
- Adversarial test additions in `core/tests/` (if gaps found)
- `audit.md` -> `output/` (exact commands run, bugs/ambiguities exposed, header-freeze recommendation)
- `check.md` -> `output/`

## Check
Write `output/check.md`: first line strictly `pass` (ready to freeze `include/hyq/*.h`) or `fail: <exact bug or blocking header flaw>`.
