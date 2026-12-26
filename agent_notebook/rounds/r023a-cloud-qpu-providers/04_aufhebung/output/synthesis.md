# r023a Aufhebung Synthesis — Cloud QPU Provider Layer & Calibration Fetcher

- **Status:** `done` (`f3c3e8e` -> `c0bc799` -> `c725e30` / `c0bc6f5`).
- **Delivered:** Stdlib-only `py/hyq/providers/{__init__,manifest,translate,base,ibm_runtime,braket,ionq,iqm}.py`, upgraded `_tools/fetch_ibm_cal.py` (connected heavy-hex subgraph, honest `T2star`, Qiskit v2 `Target` schema, `FakeTorino` `freq_ghz=0` guard), and `py/tests/test_providers.py`.
- **Polemos Cycle:** Audit #1 (`4d64c26`) caught `5 BLOCKER`, `3 MEDIUM`; Re-Strike #1 (`c0bc799`) fixed `8/8`; `RE-AUDIT #1` (`4eabafd`) unmasked `FakeTorino` `freq_ghz=0` (`BLOCKER-NEW-1`); Re-Strike #2 (`c725e30`) resolved it + `NB-NEW-1`; `RE-AUDIT #2` returned **`PASS`** (`0/0/0`).
- **3-Host Verification:** Air (`py3.9` `629/0`, `py3.12` `627/0`), `laptop-01` (`629/0` + ASan), `laptop-02` (`629/0` + ASan), **`34/34` mutants killed**.
- **Frozen ABI:** `HYQ_ABI == 3` unchanged (`0` edits to frozen headers or `py/hyq/_abi.py`).
