# r023b Aufhebung Synthesis — Excited States (`QSE`, `NO-QKD`, `VQD`, `SSVQE`)

- **Status:** `done` (`c53d8c1` / `7b3ec3e` / `7fffe35`).
- **Delivered:** `include/hyq/excited.h`, `alg/src/qse.c`, `alg/src/vqd.c`, `py/hyq/excited.py`, `alg/tests/test_excited.c`, `py/tests/test_excited.py` (4-way registered in `Makefile`, `alg/Makefile`, `CMakeLists.txt`, `alg/CMakeLists.txt`).
- **Polemos Cycle:** Initial audit (`f668370`) caught `4 BLOCKER`, `3 MEDIUM` (identity-only `H` `NULL+0` & `vq_concat` `int32` overflow, NSD/indefinite GEVP ghost eigenvalues, `1e180` residual/`sigma` scaling, `vq_overlap` Trap `#19/#31` validation, unused `theta` NaN, pre-finish `max_overlap`, opt vtable/duplicates/`+Inf` beta). Re-Strike #1 (`c53d8c1`) resolved all `7/7`; Carbon-High `RE-AUDIT #1` returned **`PASS`** (`0/0`).
- **3-Host Verification:** Air (`144/0` C UBSan, `155/0` Py), `laptop-01` (CUDA `sm_86` parity `8e-12`, ASan+UBSan+LSan), `laptop-02` (`7fffe35`: C `144/0 x3`, Py `155/0`, ASan Py `155/0`), `16/16` mutants killed.
- **Frozen ABI:** `HYQ_ABI == 3` unchanged (`0` edits to frozen headers or `py/hyq/_abi.py`).
