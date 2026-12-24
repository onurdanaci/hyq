# `r016-alg-qaoa` — `04_aufhebung` Synthesis & Closure

- **Status:** **`PASS` (`done`)**
- **Final Code Commit:** `55b23b2` (report & run records: `fdbfd33`)
- **Strike Agent:** Claude Opus Hitman (`02_strike`)
- **Auditor:** Carbon (High) (`732c349b`, `03_polemos` `RE-AUDIT #1` **`PASS`**)
- **Fleet Verifier:** Helium Fleet Runner (`748c075e`, Air / `laptop-01` / `laptop-02`)

## Deliverables Shipped
- [include/hyq/qaoa.h](../../../../../include/hyq/qaoa.h) — additive pure-C99/C++17 header on frozen `HYQ_ABI = 3` (`HYQ_QAOA_MAX_DEPTH = 65536`, `HYQ_QAOA_MIXER_X = 1`, `HYQ_QAOA_MIXER_XY_RING = 2`, `hyq_qaoa_options`, `hyq_qaoa_options_init`, `hyq_qaoa_new`, `hyq_qaoa_eval_cost`).
- [alg/src/qaoa.c](../../../../../alg/src/qaoa.c) — diagonal cost lowering (`RZ` / `RZZ` / CNOT-ladder `Z...Z`), `X` & Hamming-weight-preserving `XY_RING` mixers, finite `2 * coeff` / `2 * c * gamma` / `2 * beta` guards (`HYQ_E_NUMERIC`), address-free deterministic `circ.id` hashing, and `HYQ_COUNTS` bitstring decoding.
- [alg/tests/test_qaoa.c](../../../../../alg/tests/test_qaoa.c) (`591/0` plain & sanitized across all 3 hosts) & [py/tests/test_qaoa.py](../../../../../py/tests/test_qaoa.py) (`59/0` across all 3 hosts).
- [py/hyq/algorithms.py](../../../../../py/hyq/algorithms.py) — Python `QAOA` wrapper (`unpack()`, `run_python_loop()` parity) and `qaoa_eval_cost()`.
- **Zero edits** to frozen `HYQ_ABI = 3` headers (`include/hyq/{core,device,opt,compile,sim,alg}.h`), `cal.h`, `_abi.py`, or existing `core/`/`compile/`/`sim/`/`opt/`/`cal/` sources.

## Verified Kill Gates
- **Weighted Möbius Ladder $M_8$ Max-Cut:** approximation ratio **`0.9473`** (`p=2`) and **`0.9859`** (`p=3`, vs uniform/`p=0` baseline `0.5862`), optimal cut `C = -9.6` decoded in `1024` shots.
- **Exact Cover (`p=3`, unique `z* = 75, C = 0.0`):** decoded under both `HYQ_QAOA_MIXER_X` and `HYQ_QAOA_MIXER_XY_RING` (Néel `0x55` start state).
- **`XY_RING` Hamming-weight leakage:** `<= 2.5e-32` (`n = 2, 3, 4, 8`); 1Q–4Q statevector parity `<= 1.2e-15`.
- **Three-host matrix (`fdbfd33`):** `test_qaoa 591/0` (release + UBSan on Air, GCC ASan+UBSan+LSan on `laptop-01`, AppleClang 21 ASan+UBSan on `laptop-02`), `test_qaoa.py 59/0`, `make -C alg test` (`4778/73/95/202/213`), `cal 517/0`, `sim 48552/0`, `test-py 149/0`, `test_cal.py 67/0`.
- **Carbon adversarial probes:** `32/32 PASS` (`BLOCKER-01`, `MEDIUM-01`, and `NON-BLOCKING-01..03` resolved; `0` new defects).

## Accepted Deviations (`D-1`..`D-7`)
- `D-1`: `HYQ_QAOA_MAX_DEPTH = 65536` overflow cap documented in `qaoa.h`.
- `D-2`: `XY_RING` bond lowered via `PAULI_ROT` `XX * YY` pair.
- `D-3`: Fixed pre-existing typo in `alg/Makefile` `test` target so `rtqkls`/`hhl`/`qkernel` run under `make -C alg test`.
- `D-4`: `COUNTS` keys enforced strictly ascending.
- `D-5` (`NON-BLOCKING-04`): `values[1]` bitstring exact as `double` for `nqubits <= 53` (documented in `qaoa.h:35`).
- `D-6`: `XY_RING` Exact-Cover uses answer-blind Néel start state `0x55` (avoids `0x0F` $\beta = 0$ stationary trap).
- `D-7`: Default seed is `1` in Python, `0` in C.

## Promoted Traps (`_shared/traps.md`)
- **Trap #48:** Unchecked `2 * c * theta` gate-angle overflow triggering silent `NaN`-CDF `|11...1>` shot collapse (`HYQ_OK`).
- **Trap #49:** Mixing `(uintptr_t)self` into content-hashed `hyq_circuit.id` leaking ASLR heap addresses into Pauli-twirl RNG.

## Handoff to Final Wave (`r018` + Docs)
- `glossary/` and `wiki/` refreshed for `qaoa.h`, `hyq.QAOA`, `qaoa_eval_cost`, and Traps `#48`–`#49`.
- Tutorial `4.2` (`wiki/jupyter_tutorials/02_qaoa_8q_maxcut_sat.ipynb`) executed against clean `/tmp/hyq_r016_restrike1/build/libhyq.dylib` (`fdbfd33`).
