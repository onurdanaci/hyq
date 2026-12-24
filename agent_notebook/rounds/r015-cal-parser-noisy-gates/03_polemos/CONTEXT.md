# r015 · `03_polemos` — Cross-Vendor Red-Team Audit

Owner: Carbon (High) — cold, independent audit of Claude Opus Hitman's `r015` strike. Never edit `cal/src/*`.

## Inputs
- Reference: `../01_brief/output/brief.md`
- Reference: `../../../../include/hyq/device.h`
- Reference: `../../../../include/hyq/sim.h`
- Reference: `../../../../_shared/noise-math.md`
- Reference: `../../../../_shared/traps.md`

## Process
1. Adversarially audit JSON/CSV parser bounds, integer overflows, unit conversions, CP policy parity (Traps #6/#24/#25/#33), `vec(rho)`/`PTM` basis conventions, fold/twirl composition, binary cache validation (hostile magic/endian/ABI/FNV-1a/truncation), and Trap #38 Python borrow-counting.
2. Run C99 tests, new adversarial probes, `test_cal.py`, `make test`, `make -C sim test`, and `make test-py` across Air (UBSan), `laptop-01` (GCC+ASan+UBSan+LSan), and `laptop-02` (AppleClang+ASan+UBSan).
3. Verify zero edits to frozen `HYQ_ABI = 3` headers, `links.py` `0 broken`, `check_boundaries.py` `pass`.

## Outputs
- `output/audit.md`
- `output/check.md` (`pass` or `fail: <why>`)
