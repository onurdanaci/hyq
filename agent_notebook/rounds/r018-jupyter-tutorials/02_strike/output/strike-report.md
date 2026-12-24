# `r018-jupyter-tutorials` — `02_strike` Report

- **Authors:** Parallel `Gemini Helium (Medium)` writers (`7e339728`, `3b365830`, `f503f993`, `d795484a`, `71b15fff`, `1e75f038`, `0c9a7a8f`)
- **Scope:** `wiki/jupyter_tutorials/` (`_tutorial_utils.py` + `4.1`–`4.6` executed Jupyter notebooks). Zero edits to frozen `HYQ_ABI = 3` headers or C/Python library code.

## Deliverables Executed & Verified

| ID | File | Highlights |
|---|---|---|
| Shared | [`_tutorial_utils.py`](../../../../../wiki/jupyter_tutorials/_tutorial_utils.py) | Pure `numpy`/`scipy`/`matplotlib` STO-3G H2O (`RHF -74.9629272093 Ha`, CAS(4e,4o) `dE_corr = 32.502558 mHa`, `185` JW terms), 4Q QNP GateFabric (`4.441e-16` err), `get_compiled_layout()`, per-item `make_routed_readout_fix()` |
| `4.1` | [`01_vqe_h2o_8q_np_fabric.ipynb`](../../../../../wiki/jupyter_tutorials/01_vqe_h2o_8q_np_fabric.ipynb) | `90.7%` CAS FCI (`3.024 mHa`), `CalBundle` cache `1.21 ms` + `DIRECT_PTM` `0.000e+00`, `SYNTHETIC_SHOTS ±19.385 mHa` vs `C=70` QWC `±187.621 mHa` (`qpu_equivalent=True`), Trap #41 `2.280x` vs `sqrt(5)`, 3 PNGs |
| `4.2` | [`02_qaoa_8q_maxcut_sat.ipynb`](../../../../../wiki/jupyter_tutorials/02_qaoa_8q_maxcut_sat.ipynb) | Executed against clean `fdbfd33` `/tmp/hyq_r016_restrike1/build/libhyq.dylib` (`6.09 s`, `16` cells, `3` PNGs, `0` errors): $M_8$ Max-Cut `0.9299`/`0.9926` (`-9.6` opt) vs random `0.5851` & greedy `0.9979`; 10-clause Exact-Cover (`160→27` merged, `z*=75`, `XY_RING` leakage `5.101e-33`, `0x0F` trap); Heron `RZZ→CZ` (`84→108`), `PTM_PAULI`/`SUPEROP_2N`/`TRAJECTORIES`, Trap #41 `2.255–2.259x`, `EC hw=4 = 0.3271–0.3359` (`> 0.2734`), Traps #48/#49 live |
| `4.3` | [`03_hhl_8q_linear_system.ipynb`](../../../../../wiki/jupyter_tutorials/03_hhl_8q_linear_system.ipynb) | Trap #40 Nyquist demo (`0.9986` vs `0.4200`), diagonal $Z$-basis `qpu_equivalent=True` 8-arm (`13,824` equal shots), `make_routed_readout_fix`, bonus 15Q HHL `NATIVE_SV` (`0.9779`) + 15Q `TRAJECTORIES` (`0.074 s`), 6 PNGs |
| `4.4` | [`04_vqls_8q_linear_system.ipynb`](../../../../../wiki/jupyter_tutorials/04_vqls_8q_linear_system.ipynb) | `256x256` PDE (`kappa=10.9943`), answer-blind VQLS fit (`res 0.28832, fid 0.98822`), 29 routed layouts inverted, 151-draw random control, `purify_state=1 vs 0`, 2 PNGs |
| `4.5` | [`05_rtqkls_8q_linear_system.ipynb`](../../../../../wiki/jupyter_tutorials/05_rtqkls_8q_linear_system.ipynb) | 8Q/9Q TFIM (`kappa=95.84`), palindromic Strang `U_trot` (`<=7.76e-14`), 4Q indefinite (`kappa=38.77`) 5-seed Trap #9 crossover (`5.8x` ZNE std-dev blow-up), Trap #32 live, 2 PNGs |
| `4.6` | [`06_qkd_skqd_vqe_h2o_8q.ipynb`](../../../../../wiki/jupyter_tutorials/06_qkd_skqd_vqe_h2o_8q.ipynb) | `HF` `32.503` -> `VQE` `3.562` -> `SKQD K=5` `0.0285` -> `QKD K=5` `0.0040 mHa`, `C=70` QWC `qpu_equivalent=True`, Trap #17 saturation, Trap #41 `2.253x` vs `sqrt(5)`, 2 PNGs |

## Refresh Accompanying Docs
- `glossary/` (`bb8f8845`): `qaoa.h`, `hyq.QAOA`, `hyq.qaoa_eval_cost` (`NULL` vs `HYQ_E_NUMERIC` clarified).
- `wiki/` (`7fe081ee`): `CONTEXT`, `01`, `06`, `07` updated with QAOA, Traps `#48`–`#49`, and `QAOA` equal-budget classical control row.
