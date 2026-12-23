# Setup questionnaire — configure the fleet and QPU factory once

Answers populate `_shared/fleet/*.md` and local environment variables (never commit API tokens or SSH keys). Once filled, no agent should ever re-ask these questions.

1. **Tailscale Laptops (`laptop-01`, `laptop-02`, `laptop-03`):**
   - What are their Tailscale hostnames/IPs, SSH usernames, repo checkout paths, and Python `.venv` paths? (Update [`_shared/fleet/laptop-01.md`](../_shared/fleet/laptop-01.md), [`laptop-02.md`](../_shared/fleet/laptop-02.md), [`laptop-03.md`](../_shared/fleet/laptop-03.md).)
2. **Leiden ALICE (`alice3` / `alice4`):**
   - What SSH Jump/Host alias, Slurm partition (e.g. `cpu-short`, `cpu-medium`), module loads (`gcc`, `cmake`, `openblas`), and `$SCRATCH` directory apply? (Update [`_shared/fleet/alice.md`](../_shared/fleet/alice.md).)
3. **TU Delft DelftBlue (`delftblue`):**
   - What SSH Host alias, Slurm `--account`, `--partition` (e.g. `compute`), module stack (`2024r1`, `gcc`, `cmake`, `openblas`), and `/scratch/$USER` path apply? (Update [`_shared/fleet/delftblue.md`](../_shared/fleet/delftblue.md).)
4. **IBM Quantum Calibration Source:**
   - Confirm `IBM_QUANTUM_TOKEN` (or `QISKIT_IBM_TOKEN`) is exported in the shell environment on `laptop-02` (never stored in files), and confirm default target device (`ibm_torino` Heron `CZ` by default; `ibm_brisbane` Eagle `ECR` secondary).
5. **Final License Before Release:**
   - Choose repository license (e.g. MIT or Apache-2.0) and verify third-party vendor notices (OptimPack MIT, Qiskit Apache-2.0, TKET Apache-2.0, Qulacs MIT, Scaluq Apache-2.0).
