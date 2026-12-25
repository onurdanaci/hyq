# `r022a-shadows-primitives` — `04_aufhebung` Synthesis

- **Outcome:** **`done`** — Local Clifford Classical Shadows (`include/hyq/shadows.h`, `alg/src/shadows.c`, `py/hyq/shadows.py`) and Hadamard / SWAP-test primitives (`include/hyq/primitives.h`, `alg/src/primitives.c`, `py/hyq/primitives.py`) accepted after Carbon initial `FAIL` (`dc78c6a`), Opus Re-Strike #1 (`7ecbc87`), Carbon `RE-AUDIT #1` **`PASS`** (`0/0/0`), and 3-host + RTX 3050 Ti CUDA verification (`748c075e`).
- **Frozen ABI & Firewalls:** Zero edits to frozen `HYQ_ABI = 3` headers or `py/hyq/_abi.py`; `_tools/check_boundaries.py` **`pass`** (zero banned domain words).
- **Trap Promoted:** **Trap #51** (degree-2 U-statistic within-block variance collapse at `nb <= 2` & `(nb - 2)^{-2}` jackknife DOF correction) appended to `_shared/traps.md`.
- **Next Gate:** Unblocks **`r022b-ansatz-kernel-library`** (already in progress by Claude Opus locally).
