#!/usr/bin/env python3
"""Dispatch a build, sanitizer run, or benchmark to local, a Tailscale laptop, Leiden ALICE, or TU Delft DelftBlue.

Hard safety rule: any target or host containing 'snellius' is immediately rejected.
Stamps a uniform ICM record in runs/<run-id>/ with CONTEXT.md, summary.md, metrics.json, and check.md,
and regenerates runs/_index.md.
"""
import argparse
import datetime as dt
import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PERMITTED = {"local", "laptop-01", "laptop-02", "laptop-03", "alice", "delftblue"}
ENV_HOST_MAP = {
    "laptop-01": "HYQ_HOST_LAPTOP_01",
    "laptop-02": "HYQ_HOST_LAPTOP_02",
    "laptop-03": "HYQ_HOST_LAPTOP_03",
    "alice": "HYQ_HOST_ALICE",
    "delftblue": "HYQ_HOST_DELFTBLUE",
}


def git_rev():
    try:
        out = subprocess.check_output(["git", "rev-parse", "--short", "HEAD"], cwd=ROOT, stderr=subprocess.DEVNULL)
        return out.decode().strip()
    except Exception:
        return "untracked"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--target", required=True, help="local | laptop-01 | laptop-02 | laptop-03 | alice | delftblue")
    ap.add_argument("--round", required=True, help="Polemos round slug, e.g. r001-core-phase0")
    ap.add_argument("--slug", default="check", help="Short run label")
    ap.add_argument("--cmd", required=True, help="Shell command to execute")
    ap.add_argument("--dry-run", action="store_true", help="Record generated SSH/Slurm command without remote execution")
    args = ap.parse_args()

    target_low = args.target.lower()
    if "snellius" in target_low or "snellius" in args.cmd.lower():
        sys.exit("FATAL: SURF Snellius is strictly forbidden in this workspace (SBUs reserved).")
    if target_low not in PERMITTED:
        sys.exit(f"Unknown target '{args.target}'. Permitted: {sorted(PERMITTED)}")

    host = "localhost" if target_low == "local" else os.environ.get(ENV_HOST_MAP[target_low], target_low)
    if "snellius" in host.lower():
        sys.exit(f"FATAL: Host override '{host}' points to Snellius, which is strictly forbidden.")

    ts = dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    safe_slug = re.sub(r"[^a-zA-Z0-9_-]+", "-", args.slug).strip("-")
    run_id = f"{ts}-{target_low}-{safe_slug}"
    rec_dir = ROOT / "runs" / run_id
    rec_dir.mkdir(parents=True, exist_ok=True)

    t0 = time.monotonic()
    if args.dry_run:
        rc, out_tail = 0, f"[dry-run] target={target_low} host={host} cmd={args.cmd}"
    elif target_low == "local":
        proc = subprocess.run(args.cmd, shell=True, cwd=ROOT, capture_output=True, text=True)
        rc = proc.returncode
        combined = (proc.stdout or "") + ("\n--- STDERR ---\n" + proc.stderr if proc.stderr else "")
        lines = combined.strip().splitlines()
        out_tail = "\n".join(lines[-45:]) if lines else "(no output)"
    else:
        remote_cmd = f"cd ~/hyq_work/qiskit_scaluq_c && {args.cmd}"
        proc = subprocess.run(["ssh", "-o", "BatchMode=yes", host, remote_cmd], capture_output=True, text=True)
        rc = proc.returncode
        combined = (proc.stdout or "") + ("\n--- STDERR ---\n" + proc.stderr if proc.stderr else "")
        lines = combined.strip().splitlines()
        out_tail = "\n".join(lines[-45:]) if lines else "(no output)"
    elapsed = round(time.monotonic() - t0, 3)

    status = "pass" if rc == 0 else "fail"
    verdict = "pass" if rc == 0 else f"fail: command exited with code {rc} on {target_low}"
    commit = git_rev()

    metrics = {
        "run_id": run_id,
        "target": target_low,
        "host": host,
        "round": args.round,
        "commit": commit,
        "exit_code": rc,
        "elapsed_seconds": elapsed,
        "command": args.cmd,
    }
    (rec_dir / "metrics.json").write_text(json.dumps(metrics, indent=2) + "\n", encoding="utf-8")
    (rec_dir / "check.md").write_text(f"{verdict}\n\nElapsed: {elapsed}s on `{target_low}`.\n", encoding="utf-8")
    (rec_dir / "summary.md").write_text(
        f"# Run Summary — `{run_id}`\n\n"
        f"- **Target:** `{target_low}` (`{host}`)\n"
        f"- **Round:** `{args.round}` · **Commit:** `{commit}`\n"
        f"- **Exit Code:** `{rc}` · **Walltime:** `{elapsed}s`\n"
        f"- **Command:** `{args.cmd}`\n\n"
        f"## Output Tail (<= 45 lines)\n\n```text\n{out_tail}\n```\n",
        encoding="utf-8",
    )
    (rec_dir / "CONTEXT.md").write_text(
        f"---\n"
        f'title: "{run_id}"\n'
        f'description: "{target_low} ({args.round}): {args.slug} [{elapsed}s]"\n'
        f"status: {status}\n"
        f'target: "{target_low}"\n'
        f'round: "{args.round}"\n'
        f'commit: "{commit}"\n'
        f"---\n\n"
        f"# {run_id} — hardware execution record\n\n"
        f"- **Summary:** [summary.md](summary.md)\n"
        f"- **Check Verdict:** [check.md](check.md)\n"
        f"- **Metrics JSON:** `metrics.json`\n",
        encoding="utf-8",
    )

    subprocess.run([sys.executable, "-I", str(ROOT / "_tools" / "index.py"), "runs"], check=True)
    print(f"{run_id}: {verdict} ({elapsed}s)")
    sys.exit(rc)


if __name__ == "__main__":
    main()
