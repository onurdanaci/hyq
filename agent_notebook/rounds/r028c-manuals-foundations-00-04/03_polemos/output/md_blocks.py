"""Run every ```python block of manual/0X/lesson.md in a fresh subprocess (cwd = lesson folder, PYTHONPATH=py).
Then compare the following ```text 'expected output' block (if any) line-by-line."""
import re, sys, subprocess, pathlib, os
root = pathlib.Path(sys.argv[1]).resolve()
CUMUL = len(sys.argv) > 2 and sys.argv[2] == "cumulative"
env = dict(os.environ, PYTHONPATH=str(root / "py"), MPLBACKEND="Agg")
for md in sorted(root.glob("manual/0*/lesson.md")):
    t = md.read_text()
    blocks = list(re.finditer(r"```python\n(.*?)```(?:\s*(?:[^\n`]*\n){0,3}?\s*```text\n(.*?)```)?", t, re.S))
    acc = ""
    for k, m in enumerate(blocks):
        code, expect = m.group(1), m.group(2)
        if CUMUL: acc += "\nprint('@@BLOCK@@')\n" + code
        r = subprocess.run([sys.executable, "-c", acc if CUMUL else code], cwd=root if CUMUL else md.parent, env=env, capture_output=True, text=True, timeout=120)
        status = "ok" if r.returncode == 0 else "FAIL rc=%d: %s" % (r.returncode, (r.stderr.strip().splitlines() or [""])[-1][:160])
        miss = []
        if expect and r.returncode == 0:
            got = r.stdout.split("@@BLOCK@@")[-1] if CUMUL else r.stdout
            for line in expect.strip().splitlines():
                l = line.strip()
                if l and not l.startswith(("...", "#")) and l not in got:
                    miss.append(l[:110])
        print("[md] %s block %d/%d: %s%s" % (md.parent.name[:2], k + 1, len(blocks), status,
              (" | expected-output lines not reproduced: %d e.g. %r" % (len(miss), miss[0])) if miss else ""))
