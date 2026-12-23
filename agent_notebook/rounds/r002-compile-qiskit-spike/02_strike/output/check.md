pass

Re-strike 2 fixes Carbon's Wave-2 blockers P14 (growable Pass-1 cache), P15 part 1 (exact component bin-packing in `qk_routable`) and P15 part 2 (parametric PRX-only lowering; reverse-edge native SWAP in `qk_pass1`).

- Carbon's unmodified `run_polemos_compile.sh` gives **16 hold / 0 broken** on the Air (UBSan + Guard Malloc), laptop-01 (gcc ASan+UBSan), laptop-02 built-in (clang ASan+UBSan) and laptop-02 Qiskit C 2.6.3 (clang ASan+UBSan).
- My suite: built-in 23,966,263 checks / 0 failures and Qiskit 17,016,685 / 0. That includes 197 new regressions; the PRX and packing ones fail on the previous source.
- Open: alice3 unreachable; the advisories (zyz near π, 2Q DD flag) are not addressed.
