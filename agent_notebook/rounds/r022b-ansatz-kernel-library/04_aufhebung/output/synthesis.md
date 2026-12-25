# `r022b-ansatz-kernel-library` — `04_aufhebung` Synthesis

- **Outcome:** **`done`** — Additive ansatz, feature-map, extended-kernel, state-prep, Trotter, QAOA-ansatz, and custom-VQLS library (`include/hyq/ansatz.h`, `alg/src/{ansatz,qkernel_ext}.c`, `alg/src/vqls.c`, `py/hyq/ansatz.py`) accepted after Carbon initial `FAIL` (`501490a`), Opus Re-Strike #1 (`509bccd`), Carbon `RE-AUDIT #1` **`PASS`** (`0/0/0`), and 3-host + RTX 3050 Ti CUDA verification (`Air`, `laptop-02`, `laptop-01`).
- **Frozen ABI & Firewalls:** Zero edits to frozen `HYQ_ABI = 3` headers or `py/hyq/_abi.py`; `_tools/check_boundaries.py` **`pass`** (zero banned domain words); `_tools/links.py` **`0 broken`**.
- **Next Gate:** Unblocks **`r022c` Wave 2** (`wiki/09-shadows-hadamard-ansatz-library.md`, `glossary/` + `README.md`, and Tutorial `4.9` `09_shadows_hadamard_ansatz_library.ipynb` on Air CPU + `laptop-01` RTX 3050 Ti GPU).
