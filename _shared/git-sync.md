# GitHub + `agent_notebook/` Dual-Sync Protocol

Every agent (**Neon**, **Carbon**, **Helium** in Antigravity; **Claude Opus Hitman** in Claude Code) and remote compute runner (`laptop-01..03`, `alice`, `delftblue`) synchronizes state through **both** `agent_notebook/` and GitHub (`origin`).

## 1. Before Starting Any Stage (`01_brief`..`04_aufhebung`)
1. If remote `origin` is configured (`git remote get-url origin >/dev/null 2>&1`):
   ```sh
   git fetch origin && git pull --rebase origin main
   ```
2. Inspect recent history alongside the ICM state:
   ```sh
   git log -n 5 --stat
   ```
   and read `agent_notebook/rounds/_index.md` plus the previous stage's `output/check.md`.

## 2. After Completing Any Stage (Once `output/check.md` Is Written)
1. Validate ICM links and library boundaries:
   ```sh
   python3 -I _tools/links.py && python3 _tools/check_boundaries.py
   ```
2. Stage only owned stage files, updated `agent_notebook/` files, and `runs/` summary records (never `build/`, `.venv/`, raw scratch logs, or credentials).
3. Commit with structured message:
   ```sh
   rNNN(<stage>): <concise summary> [<agent>]
   ```
   Example: `r001(polemos): re-audit 24/24 pass [claude-opus]`.
4. If `origin` is configured, push:
   ```sh
   git push origin main
   ```
   *(When working in parallel across rounds, push `round/rNNN-<stage>` instead; never force-push `main`.)*

## 3. One-Time Remote Bootstrap & Fleet Pulls
- Once the GitHub repository is created (SSH auth already verified as `onurdanaci`):
  ```sh
  git remote add origin git@github.com:onurdanaci/hyq.git && git push -u origin main
  ```
  *(Or with `gh`: `gh repo create onurdanaci/hyq --private --source=. --remote=origin --push`.)*
- Once `origin` is live, remote fleet nodes (`alice3`, `delftblue`, `laptop-01..03`) pull directly with `git pull --ff-only origin main`.
