# POLEMOS Protocol & Cognitive Model Routing

Every unit of work in `agent_notebook/rounds/rNNN-<slug>/` progresses through four numbered stages so opposing agents forge stronger code through **Thesis -> Antithesis -> Aufhebung**.

## 1. Cognitive & Cost Routing Table

- **Orchestrator (Neon) [Antigravity VS Code Lead]:** Long-horizon planning, round creation, slicing work under 8,000 tokens, mediating `04_aufhebung`, updating indexes. Never spend Neon tokens grinding compiler warnings or boilerplate.
- **Carbon (High) [Antigravity Senior Theorist & Reviewer]:** Analytical math/physics proofs (`noise-math.md`, Jacobians, Krylov regularization), C99 header review, sketchy bug triage, and `03_polemos` red-team audits against Claude Opus strikes.
- **Helium [Antigravity Tactical Crew]:** Cost-effective workhorse for `_tools/dispatch.py` runs across Tailscale laptops / ALICE / DelftBlue, daily IBM calibration pulls, sanitizer & boundary runs, `py/` config/plot glue, and index regeneration.
- **Claude Opus ("The Hitman") [Claude Code VS Code]:** Relentless short-horizon C/C++ builder (`02_strike`) and adversarial assassin (`03_polemos`). Because Opus excels right in front of its feet and degrades over wide multi-folder horizons, every brief assigned to Opus must target **one folder**, list **<= 6 exact input files (< 8,000 tokens)**, and specify **one hard numeric kill-gate**.

## 2. The Four Stages of Every Round

1. **`01_brief/` (Thesis Spec — Neon, vetted by Carbon if math/ABI is nontrivial):**
   - Stamped from `_templates/round-template/`. Names single writable directory, exact read list, `Do NOT load` list, target test machine, and numeric pass criterion. Writes `output/brief.md` + `output/check.md` (`pass`).
2. **`02_strike/` (Implementation — Claude Opus Hitman for heavy C/C++ kernels, or Helium for glue/ops):**
   - Reads `01_brief/output/brief.md` + allowed references only. Builds code + unit tests, runs sanitizers and `_tools/check_boundaries.py`, writes `output/strike-report.md` (measured numbers, never adjectives) + `output/check.md`.
3. **`03_polemos/` (Red-Team Antithesis — STRICT CROSS-VENDOR SWAP):**
   - If Claude Opus authored `02_strike/`, **Carbon + Helium** execute `03_polemos/`.
   - If Antigravity (Carbon/Helium) authored `02_strike/`, **Claude Opus Hitman** executes `03_polemos/` in a **fresh, zero-history session** without reading the builder's chat or rationale.
   - Auditor writes adversarial edge-case tests (sign flips, non-CP calibrations, ill-conditioned matrices, layout permutations, classical-cheating controls) and writes `output/audit.md` + `output/check.md` (`pass` or `fail: <exact reproduction>`). A `fail:` halts promotion and loops back to `02_strike/`.
4. **`04_aufhebung/` (Synthesis — Neon + Carbon):**
   - Verifies the clash is resolved with permanent regression tests, logs any newly discovered pitfall in `_shared/traps.md`, updates `map/` cards if types/flows changed, sets round frontmatter `status: done`, runs `python3 -I _tools/index.py agent_notebook/rounds`, and writes `output/synthesis.md` + `output/check.md` (`pass`).

## 3. Dual Sync (GitHub + `agent_notebook/`)

Follow [_shared/git-sync.md](git-sync.md) at every stage boundary:
- **On entry:** if `origin` is configured, run `git fetch origin && git pull --rebase origin main`; check `git log -n 5 --stat` alongside `agent_notebook/rounds/_index.md` and the prior stage's `output/check.md`.
- **On exit:** run `python3 -I _tools/links.py && python3 _tools/check_boundaries.py`, commit only owned files (`rNNN(<stage>): <summary> [<agent>]`), and push to `origin` once attached.
