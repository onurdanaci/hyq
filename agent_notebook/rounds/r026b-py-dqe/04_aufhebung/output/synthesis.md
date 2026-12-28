# r026b Aufhebung — Synthesis (`PASS 0/0/0`)

- **Closed:** `2026-12-28` (`r026b-py-dqe`, `py/hyq/dqe.py`, `py/hyq/__init__.py`, `py/tests/test_dqe.py`, `examples/dqe_cooling_demo.py`)
- **Strike Commit:** `6e534f9` (`claude-opus-hitman`)
- **Polemos Verdict:** `pass` (**`0 BLOCKER, 0 MEDIUM, 2 NIT`**) by cold **Gemini Carbon (High)** auditor
- **ABI:** Frozen `HYQ_ABI = 3` (`include/hyq/{core,device,opt,compile,sim,alg}.h` & `py/hyq/_abi.py`) untouched.

## Verified Results
- **`Air` CPU (`Python 3.12.0`):** `py/tests/test_dqe.py` `190/0`; `HYQ_USE_GPU=0 examples/dqe_cooling_demo.py` pass (`9.8 s`); `HYQ_USE_GPU=1` exits `1` cleanly (`"no CUDA device"`).
- **`laptop-01` GPU (`RTX 3050 Ti`, `sm_86`):** `py/tests/test_dqe.py` **`194/0`** (`GPU==CPU`: `NATIVE_SV 2.2e-13`, `PTM_PAULI 1.5e-15`, `SUPEROP_2N 4.4e-15`, noisy Ourense `SUPEROP_2N 3.3e-16`); `HYQ_USE_GPU=1 examples/dqe_cooling_demo.py` pass (`47.1 s`, parity `<= 1.4e-12`).
- **Stdlib-only core & adversarial probes:** `sys.meta_path` firewall blocking `numpy`/`scipy`/`matplotlib`/`qiskit` passed (`0` blocked modules loaded); `685/685` fresh adversarial probes passed (`45` struct offsets, `bool`/overflow/`NaN`/`-0.0`, UAF/GC survival, `300x` RSS `+64 KiB`, `ReadoutFix(n_sys)` jump refusal, `ZNE`, `QSE`, `MockCloudProvider`).
- **Non-blocking `NIT`s & handoffs carried into `r026c` Wave 2:**
  - `NIT-01`: optional static `sizeof(HyqDqeRoundValue) == 64` / `cost.offset == 32` check in `_layout_check()`.
  - `NIT-02`: contextualized enum `ValueError` hint string.
  - Wire `examples/dqe_cooling_demo.py` into `examples/Makefile` & `examples/CONTEXT.md`.
