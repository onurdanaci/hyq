# r028b Aufhebung — Synthesis (`PASS`)

- **Closed:** `2026-12-29` (`r028b-install-and-toc`: `INSTALL.md`, `manual/CONTEXT.md`, `manual/TOC.md`, `manual/_index.md`, `9/9` `status: stub` folders `manual/00_install_and_doctor/` .. `manual/08_sibling_ising_qubo_dwave/`, root pointers in `README.md`, `AGENTS.md`, `CONTEXT.md`)
- **Final Strike Commit:** `78cafe4` (re-strike 1 by `helium_writer` Writers B1 & B2 answering `1d05b58`)
- **Final Polemos Verdict:** `pass` by **`claude-opus-hitman`** (reciprocal cross-vendor re-audit `0488baf`)
- **ABI & Scope:** Docs/manual scaffolds only; frozen `HYQ_ABI = 3` and `QISING_ABI = 1` untouched; `0` `.github/` files; `check_boundaries.py` `pass`; `links.py` `0` broken; banned-word scan `0` hits.

## Closed Findings (`4/4` Blockers + `8/8` Polish Items Resolved)
- **`B1` (`CLOSED`):** `INSTALL.md` Table 2.2 GPU row updated to `~60 s` (RTX 3050 Ti warm `57.8 s`, first run `71.6 s`, `runs/20261229T001032Z-laptop-01-polemos-table22-timing-gcc-gpu`) + fleet timing footnote.
- **`B2` (`CLOSED`):** Documented GNU `make` predefined `CC=cc` / `CXX=g++` (`CC ?= clang` is a no-op); FAQ #4 replaced with genuine fleet error `sim/tests/run_polemos_sim.sh: 11: clang: not found`.
- **`B3` (`CLOSED`):** Path 3B documents MSYS2 producing `build/libhyq.so` / `libqising.so` (PE DLLs auto-found by `_abi.py`); `.dll` rename framed as optional `[BUILD-SPEC ONLY]`.
- **`B4` (`CLOSED`):** DelftBlue Template A unified to `/scratch/$USER/venvs/hyq-hpc/bin/python` + `mkdir -p` for Slurm log dirs in Templates A & B.
- **Polish `§3.1`–`§3.8` (`CLOSED`):** `HYQ_CUDA ?= auto` mechanism, `ising/CMakeLists.txt` line `48`, FAQ #10 auto-fallback `8766`–`8795` + Linux `Errno 98` / macOS `Errno 48`, `libomp` probe note, `--python-version` match cluster, dropped stale `r028a` pending sentence, `manual/TOC.md` §1 `#` anchors & §3 future tense.
- **Zero-error Portal Check:** Passes `hyq_portal.py check --strict` with `r028a` v2 (`7d4ac50`) slug fix.

## Explicit `Q6` Stub-to-Writer Ownership Transfer
At closure of `r028b-install-and-toc`, ownership of the `9` stub folders transfers exclusively to Wave 2 writers:
- **`r028c-manuals-foundations-00-04` (`W0`–`W4`):**
  - `W0` -> `manual/00_install_and_doctor/`
  - `W1` -> `manual/01_qubits_gates_and_first_circuit/`
  - `W2` -> `manual/02_compiling_and_hardware_configs/`
  - `W3` -> `manual/03_noiseless_vs_noisy_simulators/`
  - `W4` -> `manual/04_error_mitigation_and_inspection/`
- **`r028d-manuals-algorithms-05-08` (`W5`–`W8`):**
  - `W5` -> `manual/05_optimizers_and_config_files/`
  - `W6` -> `manual/06_your_first_algorithms/`
  - `W7` -> `manual/07_advanced_dqe_cutting_and_cloud/`
  - `W8` -> `manual/08_sibling_ising_qubo_dwave/` (strictly `qising` only, `"hyq" not in sys.modules`)
