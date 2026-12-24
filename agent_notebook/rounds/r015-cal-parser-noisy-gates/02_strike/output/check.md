pass: r015 strike: every §6 kill gate holds on Air (UBSan + gmalloc), laptop-01 (GCC 11.4 ASan+UBSan+LSan) and laptop-02 (Apple clang ASan+UBSan); see runs/20261224T131521Z-laptop-0{1,2}-strike2-* and runs/20261224T131818Z-local-strike2-air-ubsan-gmalloc.

- **test_cal:** 474/0 in every build.
- **Parity:** worst table-vs-sim 5.33e-15 across 36 configs × 3 engines; DIRECT_PTM plug-in 8.55e-15.
- **133Q heavy-hex cache load:** 14.1–21.9 ms against a 50 ms budget.
- **Other suites:** test_cal.py 54/0, sim 48552/0, test-py 149/0; boundaries pass.
- **Frozen surfaces:** zero diff to frozen headers and existing sources.
- **links.py:** 0 broken.
- **Open items:**
  - F-1: a pre-existing sim pair_index precedence defect, reported, not fixed.
  - D-1: an additive checksummed metadata block in gates.hyqcal.
