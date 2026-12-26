# r023c Aufhebung Synthesis — `QNG`, McLachlan `VarQITE` & Shadow-Pool `ADAPT-VQE`

- **Status:** `done` (`69ed62c` / `7b3ec3e` / `7fffe35`).
- **Delivered:** `include/hyq/adaptive.h`, `alg/src/qng_varqite.c`, `alg/src/shadow_adapt.c`, `py/hyq/adaptive.py`, `alg/tests/test_adaptive.c`, `py/tests/test_adaptive.py` (4-way registered in `Makefile`, `alg/Makefile`, `CMakeLists.txt`, `alg/CMakeLists.txt`).
- **Polemos Cycle:** Initial audit (`b990bf1`) caught `3 BLOCKER`, `1 MEDIUM`, `2 NB` (`U==0 & H=c0*I` `NULL+0` UBSan abort, Trap `#48` overflow inside inner `hyq_vqe`, `qn_overlap_value` Trap `#19/#31` checks, surviving `clip_psd` mutant). Re-Strike #1 (`69ed62c`) resolved all `6/6`; Carbon-High `RE-AUDIT #1` returned **`PASS`** (`0/0/0`).
- **3-Host Verification:** Air (`264/0` C UBSan, `88/0` Py, `527/527` Polemos probes), `laptop-01` (CUDA `sm_86` parity `4e-15`, ASan+UBSan+LSan), `laptop-02` (`7fffe35`: C `264/0 x3`, Py `88/0`, ASan Py `88/0`), **`24/24` mutants killed**.
- **Frozen ABI:** `HYQ_ABI == 3` unchanged (`0` edits to frozen headers or `py/hyq/_abi.py`).
