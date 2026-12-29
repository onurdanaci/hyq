"""Cold re-execution of manual notebooks into a scratch dir (repo files untouched). argv: root outdir [folders...]"""
import sys, time, json, copy, pathlib, nbformat
from nbconvert.preprocessors import ExecutePreprocessor
root, out = pathlib.Path(sys.argv[1]).resolve(), pathlib.Path(sys.argv[2]); out.mkdir(parents=True, exist_ok=True)
folders = sys.argv[3:] or sorted(p.name for p in (root / "manual").glob("0[0-8]_*"))
for f in folders:
    src = root / "manual" / f / "lesson.ipynb"
    nb = nbformat.read(str(src), as_version=4)
    ep = ExecutePreprocessor(timeout=120, kernel_name="python3")
    t = time.time(); err = None
    try:
        ep.preprocess(nb, {"metadata": {"path": str(src.parent)}})
    except Exception as e:
        err = "%s: %s" % (type(e).__name__, str(e).splitlines()[-1][:200] if str(e) else "")
    dt = time.time() - t
    nbformat.write(nb, str(out / ("%s.ipynb" % f)))
    errs = sum(1 for c in nb.cells if c.cell_type == "code" for o in c.get("outputs", []) if o.get("output_type") == "error")
    stderr = sum(1 for c in nb.cells if c.cell_type == "code" for o in c.get("outputs", []) if o.get("name") == "stderr")
    pngs = sum(1 for c in nb.cells if c.cell_type == "code" for o in c.get("outputs", []) if "image/png" in o.get("data", {}))
    print("[reexec] %s %.2fs errors=%d stderr=%d pngs=%d %s" % (f, dt, errs, stderr, pngs, err or "ok"))
