import sys, json, pathlib, re
root, re_dir = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
def texts(nb):
    out = []
    for i, c in enumerate(nb["cells"]):
        if c["cell_type"] != "code": continue
        t = ""
        for o in c.get("outputs", []):
            if o.get("output_type") == "stream": t += "".join(o["text"]) if isinstance(o["text"], list) else o["text"]
            elif "text/plain" in o.get("data", {}): d = o["data"]["text/plain"]; t += "".join(d) if isinstance(d, list) else d
        out.append((i, t))
    return out
for f in sorted(re_dir.glob("0*.ipynb")):
    a = texts(json.load(open(root / "manual" / f.stem / "lesson.ipynb"))); b = texts(json.load(open(f)))
    norm = lambda s: re.sub(r"0x[0-9a-f]+|\d+\.\d+ ?(s|ms|µs)\b|elapsed[^\n]*|wall[^\n]*", "<v>", s)
    diffs = [(i, x, y) for (i, x), (_, y) in zip(a, b) if norm(x) != norm(y)]
    print("[diff] %s: %d/%d code cells differ" % (f.stem, len(diffs), len(a)))
    for i, x, y in diffs[:3]:
        xl = [l for l in x.splitlines() if l not in y.splitlines()][:2]; yl = [l for l in y.splitlines() if l not in x.splitlines()][:2]
        print("   cell %d committed: %s\n           fresh:     %s" % (i, [s[:110] for s in xl], [s[:110] for s in yl]))
