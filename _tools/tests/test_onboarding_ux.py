"""r028a kill gates G1-G8 for _tools/hyq_doctor.py and _tools/hyq_portal.py (p028 v2 §4.3).

Run (stdlib only, isolated):
    python3 -I -m unittest discover -s _tools/tests -p test_onboarding_ux.py -v
    python3 -I _tools/tests/test_onboarding_ux.py -v
(`python3 -I -m unittest <path>` cannot import a file by path on Python >= 3.11, where -I implies -P and the
repository root is never on sys.path; both commands above run this same file under the same isolation.)

The tools are loaded by file path, so this process never imports hyq or qising (G2). Fixture text that has to
contain a banned application-domain word is generated at run time from _tools/check_boundaries.py, so this
file itself contains none.
"""
import base64
import contextlib
import hashlib
import http.client
import importlib.util
import io
import json
import os
import platform
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import threading
import time
import unittest
import urllib.parse
import xml.etree.ElementTree as ET
import zlib
from html.parser import HTMLParser
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
DOCTOR = ROOT / "_tools" / "hyq_doctor.py"
PORTAL = ROOT / "_tools" / "hyq_portal.py"


def _load(name, path):
    spec = importlib.util.spec_from_file_location(name, str(path))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


doctor = _load("hyq_doctor_under_test", DOCTOR)
portal = _load("hyq_portal_under_test", PORTAL)


def _built(stem):
    for ext in ("dylib", "so", "dll"):
        p = ROOT / "build" / ("%s.%s" % (stem, ext))
        if p.is_file():
            return p
    return None


LIBHYQ, LIBQISING = _built("libhyq"), _built("libqising")
NEED_LIB = unittest.skipUnless(LIBHYQ, "build/libhyq.* is not built (run `make all`)")


def clean_env(**extra):
    env = {k: v for k, v in os.environ.items() if k not in ("HYQ_LIB", "QISING_LIB", "PYTHONPATH", "HYQ_USE_GPU")}
    env.update(extra)
    return env


def run_doctor(args, env):
    t = time.perf_counter()
    p = subprocess.run([sys.executable, str(DOCTOR)] + args, capture_output=True, text=True, env=env, timeout=90)
    return p, time.perf_counter() - t


def strict_json(text):
    def bad(c):
        raise ValueError("non-finite " + c)
    return json.loads(text, parse_constant=bad)


def by_id(rep):
    return {c["id"]: c for c in rep["checks"]}


def doctor_in_process(argv):
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        code = doctor.main(argv)
    return code, strict_json(buf.getvalue())


def passing(cid, category="toolchain"):
    return lambda ctx: doctor.check(cid, category, False, "pass", "mocked pass for the test")


def temp_workspace(td, with_qising=False):
    """A minimal --root: build/ (libhyq copy), py/, hardware_configs/ and the four ICM files."""
    r = Path(td)
    (r / "build").mkdir()
    shutil.copy2(LIBHYQ, r / "build" / LIBHYQ.name)
    if with_qising and LIBQISING:
        shutil.copy2(LIBQISING, r / "build" / LIBQISING.name)
    for name in ("py", "hardware_configs"):
        os.symlink(ROOT / name, r / name)
    (r / "_tools").mkdir()
    for name in ("AGENTS.md", "CONTEXT.md", "_tools/links.py", "_tools/check_boundaries.py"):
        os.symlink(ROOT / name, r / name)
    return r


# ================================================================================================ G1
@NEED_LIB
class G1DoctorLive(unittest.TestCase):
    def test_a_live_schema_lib_abi_bell_calbundle(self):
        p, wall = run_doctor(["--json", "--skip-gpu"], clean_env())
        rep = strict_json(p.stdout)
        self.assertEqual(p.returncode, 0, p.stdout[-2000:])
        self.assertEqual((rep["overall_status"], rep["exit_code"]), ("healthy", 0))
        self.assertEqual(rep["schema_version"], "1.0")
        self.assertEqual(rep["tool"], "hyq_doctor")
        for key in ("timestamp_utc", "workspace_root", "platform", "summary_counts", "checks"):
            self.assertIn(key, rep)
        self.assertEqual([c["id"] for c in rep["checks"]], list(doctor.ORDER))
        self.assertEqual(sum(rep["summary_counts"].values()), 12)
        for c in rep["checks"]:
            self.assertIn(c["status"], ("pass", "warn", "fail", "skip"))
            self.assertEqual(set(c), {"id", "category", "required", "status", "duration_ms", "summary", "details",
                                      "fix_tip"})
        c = by_id(rep)
        self.assertEqual(c["C05_libhyq_abi"]["status"], "pass")
        self.assertEqual(c["C05_libhyq_abi"]["details"]["lib_abi"], 3)   # live vtable ABI (H8)
        self.assertEqual(c["C05_libhyq_abi"]["details"]["hyq_abi"], 3)
        self.assertTrue(c["C05_libhyq_abi"]["details"]["qising_isolated"])
        d = c["C06_hyq_bell_sanity"]["details"]
        self.assertEqual(c["C06_hyq_bell_sanity"]["status"], "pass")
        self.assertLess(abs(d["zz_mean"] - 1.0), 1e-12)
        self.assertLess(abs(d["xx_mean"] - 1.0), 1e-12)
        self.assertLess(abs(d["p00_mean"] - 0.5), 1e-12)
        self.assertEqual(d["exact_flags"], 3)
        self.assertTrue(set(d["counts_keys"]) <= {0, 3})
        self.assertEqual(d["counts_total"], 256)
        self.assertEqual(d["counts_flags"], 2)
        self.assertIs(d["handle_closed"], True)
        self.assertEqual(c["C07_hardware_configs"]["status"], "pass")
        self.assertIs(c["C07_hardware_configs"]["details"]["bundle_closed"], True)
        self.assertEqual(c["C10_cuda_gpu"]["status"], "skip")
        self.assertLess(wall, 2.0, "doctor cold wall time %.2f s over the 2 s budget" % wall)

    def test_b_missing_hyq_lib_fails_with_tip(self):
        p, _ = run_doctor(["--json", "--skip-gpu"], clean_env(HYQ_LIB="/nonexistent/libhyq.so"))
        rep = strict_json(p.stdout)
        self.assertEqual(p.returncode, 2)
        self.assertEqual(rep["overall_status"], "failure")
        c = by_id(rep)
        for cid in ("C04_env_vars", "C05_libhyq_abi"):
            self.assertEqual(c[cid]["status"], "fail")
            self.assertTrue(c[cid]["fix_tip"])
        self.assertIn("make", c["C05_libhyq_abi"]["fix_tip"])

    def test_c_unbuilt_qising_is_warn_and_strict_exits_exactly_1(self):
        with tempfile.TemporaryDirectory() as td, mock.patch.dict(os.environ, clean_env(), clear=True):
            r = temp_workspace(td)
            # pin every host-dependent check to pass (old Python, no OpenMP, few deps, low disk...), so exit 1
            # can only come from C08 (H14); C05-C07 and C08 itself stay live
            pins = {k: passing(cid) for k, cid in (("C01", "C01_platform"), ("C02", "C02_python_stdlib"),
                                                   ("C03", "C03_c_toolchain"), ("C04", "C04_env_vars"),
                                                   ("C09", "C09_optional_py_deps"), ("C11", "C11_icm_workspace"),
                                                   ("C12", "C12_disk_and_build"))}
            with mock.patch.dict(doctor.CHECKS, pins):
                code, rep = doctor_in_process(["--root", td, "--json", "--strict", "--skip-gpu"])
                c = by_id(rep)
                self.assertEqual(c["C08_libqising_abi"]["status"], "warn")
                self.assertIn("make qising", c["C08_libqising_abi"]["fix_tip"])
                self.assertEqual([k for k, v in c.items() if v["status"] == "warn"], ["C08_libqising_abi"])
                self.assertEqual((code, rep["overall_status"], rep["exit_code"]), (1, "strict_warn", 1))
                code2, rep2 = doctor_in_process(["--root", td, "--json", "--strict", "--skip-qising", "--skip-gpu"])
                self.assertEqual(by_id(rep2)["C08_libqising_abi"]["status"], "skip")
                self.assertEqual((code2, rep2["overall_status"]), (0, "healthy"))
                code3, rep3 = doctor_in_process(["--root", td, "--json", "--skip-gpu"])
                self.assertEqual((code3, rep3["overall_status"]), (0, "healthy"))
            self.assertEqual(str(r), td)

    def test_d_truncated_lib_fails_cleanly(self):
        with tempfile.TemporaryDirectory() as td:
            bad = Path(td) / LIBHYQ.name
            bad.write_bytes(LIBHYQ.read_bytes()[:4096])
            p, _ = run_doctor(["--json", "--skip-gpu"], clean_env(HYQ_LIB=str(bad)))
        self.assertEqual(p.returncode, 2)
        rep = strict_json(p.stdout)
        self.assertEqual(by_id(rep)["C05_libhyq_abi"]["status"], "fail")
        self.assertEqual(rep["overall_status"], "failure")

    def test_e_crashing_or_silent_probe_is_a_failed_check(self):
        """H10: a child killed by a signal, or one printing no sentinel line, maps to fail; the parent lives."""
        with mock.patch.dict(os.environ, clean_env(), clear=True):
            for probe, want in (("import os; os.abort()", "exited with code"),
                                ("print('no sentinel here')", "result lines")):
                with mock.patch.object(doctor, "HYQ_PROBE", probe):
                    code, rep = doctor_in_process(["--json", "--skip-gpu", "--skip-qising"])
                c = by_id(rep)["C05_libhyq_abi"]
                self.assertEqual((code, c["status"]), (2, "fail"))
                self.assertIn(want, c["summary"] + json.dumps(c["details"]))


class G1DoctorPins(unittest.TestCase):
    def test_h13_only_snellius_is_forbidden(self):
        ctx = {"args": None, "root": str(ROOT)}
        with mock.patch.object(doctor.socket, "gethostname", return_value="int4.snellius.surf.nl"):
            self.assertEqual(doctor.c01_platform(ctx)["status"], "fail")
        with mock.patch.object(doctor.socket, "gethostname", return_value="surf-macbookpro"), \
                mock.patch.object(doctor.platform, "node", return_value="surf-macbookpro"), \
                mock.patch.dict(os.environ, {"SLURM_CLUSTER_NAME": ""}):
            self.assertEqual(doctor.c01_platform(ctx)["status"], "pass")

    def test_h11_hyq_use_gpu_tokens(self):
        for value, want in (("", "pass"), ("0", "pass"), (" 1 ", "pass"), ("yes", "warn"), ("cuda", "warn")):
            with mock.patch.dict(os.environ, clean_env(HYQ_USE_GPU=value), clear=True):
                self.assertEqual(doctor.c04_env({})["status"], want, value)

    def test_h12_optional_deps_never_imported(self):
        before = set(sys.modules)
        doctor.c09_deps({})
        new = {m.split(".")[0] for m in set(sys.modules) - before}
        self.assertFalse(new & {"numpy", "scipy", "matplotlib", "qiskit", "ffsim", "dwave", "jupyter", "nbconvert"})

    def test_h15_no_check_out_flag(self):
        p = subprocess.run([sys.executable, str(DOCTOR), "--check-out", "x.md"], capture_output=True, text=True)
        self.assertEqual(p.returncode, 2)
        with tempfile.TemporaryDirectory() as td:
            # a fake workspace whose agent_notebook/ is a symlink: the guard must compare resolved paths
            fake, real_an = Path(td) / "ws", Path(td) / "real_an"
            fake.mkdir()
            real_an.mkdir()
            os.symlink(real_an, fake / "agent_notebook")
            for root, out in ((fake, fake / "agent_notebook" / "portal_out"), (fake, real_an / "portal_out"),
                              (fake, fake), (fake, Path(td))):
                with self.assertRaises(portal.PortalSecurityError):
                    portal.build(root, out)
            self.assertEqual(list(real_an.iterdir()), [])

    def test_bad_flags_exit_2(self):
        p = subprocess.run([sys.executable, str(DOCTOR), "--bogus"], capture_output=True, text=True)
        self.assertEqual(p.returncode, 2)


# ================================================================================================ G2
@NEED_LIB
class G2Isolation(unittest.TestCase):
    def test_children_are_isolated_and_at_most_four(self):
        calls, lock, real = [], threading.Lock(), subprocess.run

        def counting(argv, *a, **k):
            with lock:
                calls.append(list(argv))
            return real(argv, *a, **k)

        with mock.patch.dict(os.environ, clean_env(), clear=True), mock.patch.object(doctor.subprocess, "run", counting):
            code, rep = doctor_in_process(["--json"])
        self.assertNotIn("hyq", sys.modules)
        self.assertNotIn("qising", sys.modules)
        self.assertLessEqual(len(calls), 4, calls)
        py = [c for c in calls if c[0] == sys.executable]
        self.assertTrue(py)
        for c in py:
            self.assertEqual(c[1:3], ["-I", "-c"])
        c = by_id(rep)
        self.assertTrue(c["C05_libhyq_abi"]["details"]["qising_isolated"])
        if LIBQISING:
            self.assertEqual(c["C08_libqising_abi"]["status"], "pass")
            self.assertTrue(c["C08_libqising_abi"]["details"]["hyq_isolated"])
            self.assertEqual(c["C08_libqising_abi"]["details"]["min_energy"], -1.0)
            self.assertNotEqual(sum("import qising" in x[3] for x in py), 0)
            self.assertFalse(any("import qising" in x[3] and "import hyq" in x[3] for x in py))


# ================================================================================================ G3
class G3StdlibFirewall(unittest.TestCase):
    def test_build_and_check_with_third_party_imports_blocked(self):
        script = r'''
import importlib.abc, importlib.util, sys
BLOCK = {"numpy", "scipy", "matplotlib", "markdown", "jinja2", "nbconvert", "nbformat", "yaml", "pygments",
         "bs4", "qiskit", "ffsim", "dwave", "hyq", "qising"}
class Firewall(importlib.abc.MetaPathFinder):
    def find_spec(self, name, path=None, target=None):
        if name.split(".")[0] in BLOCK:
            raise ImportError("blocked by G3 firewall: " + name)
        return None
sys.meta_path.insert(0, Firewall())
spec = importlib.util.spec_from_file_location("portal_g3", sys.argv[1])
m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
st = m.build(sys.argv[2], sys.argv[3], reproducible=True)
rep = m.check(sys.argv[2])
print("G3OK", st["pages"], rep["status"], sorted(k for k in sys.modules if k.split(".")[0] in BLOCK))
'''
        with tempfile.TemporaryDirectory() as td:
            p = subprocess.run([sys.executable, "-I", "-c", script, str(PORTAL), str(ROOT), str(Path(td) / "out")],
                               capture_output=True, text=True, timeout=120)
        self.assertEqual(p.returncode, 0, p.stderr[-2000:])
        self.assertIn("G3OK", p.stdout)
        self.assertTrue(p.stdout.strip().endswith("[]"), p.stdout)


# ================================================================================================ G4
class _TagAudit(HTMLParser):
    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.style_attrs = self.style_elems = self.svg = self.inline_scripts = self.external = 0
        self.csp = []
        self.handlers = []
        self._script = None
        self.script_bodies = []

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        if "style" in a:
            self.style_attrs += 1
        if tag == "style":
            self.style_elems += 1
        if tag == "svg":
            self.svg += 1
        for k, v in attrs:
            if k.startswith("on"):
                self.handlers.append((tag, k))
        if tag == "meta" and (a.get("http-equiv") or "").lower() == "content-security-policy":
            self.csp.append(a.get("content"))
        if tag == "script":
            if "src" not in a and a.get("type") != "application/json":
                self.inline_scripts += 1
            self._script = a
        for k in ("src", "href"):
            v = (a.get(k) or "").strip().lower()
            if tag in ("script", "link", "img", "iframe", "source") and (v.startswith("http:") or
                                                                         v.startswith("https:") or v.startswith("//")):
                self.external += 1

    def handle_data(self, data):
        if self._script is not None:
            self.script_bodies.append((self._script, data))

    def handle_endtag(self, tag):
        if tag == "script":
            self._script = None


def audit_html(path):
    a = _TagAudit()
    a.feed(path.read_text(encoding="utf-8"))
    return a


class G4FullBuild(unittest.TestCase):
    def test_full_repo_build_budgets_and_invariants(self):
        with tempfile.TemporaryDirectory() as td:
            out = Path(td) / "portal"
            t = time.perf_counter()
            p = subprocess.run([sys.executable, "-I", str(PORTAL), "build", "--out", str(out), "--reproducible"],
                               capture_output=True, text=True, timeout=120)
            wall = time.perf_counter() - t
            self.assertEqual(p.returncode, 0, p.stderr)
            self.assertLess(wall, 10.0)
            self.assertLess((out / "assets/search_index.js").stat().st_size, 2 * 2 ** 20)
            self.assertLess((out / "assets/graph.js").stat().st_size, 512 * 2 ** 10)
            self.assertLess((out / "assets/portal.js").stat().st_size, 30 * 2 ** 10)
            self.assertEqual(list(out.rglob("*.md")), [])
            pages = list(out.rglob("*.html"))
            self.assertGreater(len(pages), 40)
            for page in pages:
                a = audit_html(page)
                rel = page.relative_to(out)
                self.assertEqual(a.csp, [portal.META_CSP], rel)
                self.assertNotIn("unsafe-inline", a.csp[0])
                self.assertEqual((a.style_attrs, a.style_elems, a.svg, a.inline_scripts, a.external), (0, 0, 0, 0, 0), rel)
                self.assertEqual(a.handlers, [], rel)
            for css in out.rglob("*.css"):
                text = css.read_text()
                self.assertNotIn("@import", text)
                self.assertIsNone(re.search(r"url\(\s*['\"]?(https?:)?//", text))
            js = (out / "assets/portal.js").read_text()
            self.assertNotIn("innerHTML", js)
            self.assertNotIn("eval(", js)
            self.assertTrue((out / "assets/search_index.js").read_text().startswith("window.HYQ_SEARCH_INDEX = {"))
            self.assertTrue((out / "assets/graph.js").read_text().startswith("window.HYQ_GRAPH = {"))


# ================================================================================================ G5
SVG_NS = "http://www.w3.org/2000/svg"
DANGEROUS_ELEMENTS = {"script", "foreignObject", "iframe", "object", "embed", "animate", "set", "animateTransform",
                      "animateMotion", "a", "use", "image", "style", "handler", "listener", "feImage"}


def svg_is_dangerous(data):
    """Independent auditor for sanitizer output: anything that could run, navigate or fetch."""
    if data is None:
        return False  # refused input is safe
    text = data.decode("utf-8") if isinstance(data, bytes) else data
    if re.search(r"<!\s*(doctype|entity)", text, re.I):
        return True
    try:
        root = ET.fromstring(text)
    except ET.ParseError:
        return True
    for el in root.iter():
        if not isinstance(el.tag, str):
            continue
        if el.tag.rsplit("}", 1)[-1] in DANGEROUS_ELEMENTS:
            return True
        for k, v in el.attrib.items():
            local = k.rsplit("}", 1)[-1]
            norm = re.sub(r"[\x00-\x20]+", "", v).lower()
            if local.startswith("on") or local in ("href", "style") or "javascript:" in norm or "vbscript:" in norm:
                return True
            if "url(" in norm and not re.fullmatch(r"url\(#[a-z0-9_.:\-]+\)", norm):
                return True
    return False


def v1_denylist_svg(data):
    """~25-line reference of the p028 v1 denylist (§4.2.3 v1), kept only as a negative control for G5."""
    root = ET.fromstring(data)
    bad_tags = {"script", "foreignObject", "iframe", "object", "embed"}

    def walk(el):
        for child in list(el):
            if child.tag in bad_tags:                       # v1: plain tag comparison
                el.remove(child)
                continue
            if child.tag == "use" and not (child.get("href") or "#").startswith("#"):
                el.remove(child)
                continue
            for k in list(child.attrib):
                if k.lower().startswith("on"):
                    del child.attrib[k]
                elif k in ("href", "{http://www.w3.org/1999/xlink}href"):
                    v = child.attrib[k].strip().lower()
                    if v.startswith(("javascript:", "data:", "http:", "https:")):
                        del child.attrib[k]
            walk(child)
    walk(root)
    return ET.tostring(root)


def v1_denylist_url_ok(url):
    return not url.strip().lower().startswith(("javascript:", "vbscript:", "file:", "data:text/html"))


HOSTILE_SVGS = [
    b'<svg xmlns="http://www.w3.org/2000/svg"><script>alert(1)</script></svg>',
    b'<svg:svg xmlns:svg="http://www.w3.org/2000/svg"><svg:script>alert(1)</svg:script></svg:svg>',
    b'<svg xmlns="http://www.w3.org/2000/svg" onload="alert(1)"><rect width="1" height="1"/></svg>',
    b'<svg xmlns="http://www.w3.org/2000/svg"><foreignObject><div>x</div></foreignObject></svg>',
    b'<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink"><a xlink:href="java\tscript:alert(1)"><text>t</text></a></svg>',
    b'<svg xmlns="http://www.w3.org/2000/svg"><a href="java&#10;script:alert(1)"><text>t</text></a></svg>',
    b'<svg xmlns="http://www.w3.org/2000/svg"><a href="&#106;avascript:alert(1)"><text>t</text></a></svg>',
    b'<svg xmlns="http://www.w3.org/2000/svg"><a><animate attributeName="href" to="javascript:alert(1)"/><text>t</text></a></svg>',
    b'<svg xmlns="http://www.w3.org/2000/svg"><rect width="5" height="5" style="fill:url(http://x)"/></svg>',
    b'<svg xmlns="http://www.w3.org/2000/svg"><rect width="5" height="5" fill="url(http://x/#a)"/></svg>',
    b'<!DOCTYPE svg [<!ENTITY a "x">]><svg xmlns="http://www.w3.org/2000/svg"><text>&a;</text></svg>',
]
HOSTILE_URLS = ["java\tscript:alert(1)", "java\nscript:alert(1)", "&#106;avascript:alert(1)", " JaVaScRiPt:alert(1)",
                "vbscript:x", "data:text/html,<script>alert(1)</script>", "data:image/svg+xml,<svg onload=alert(1)>",
                "//evil.example/x", "/\\evil.example"]

HOSTILE_MD = """---
title: "<!--<script>alert(1)</script>"
---

# Hostile </script><script>alert(1)</script> heading

Prose <script>alert(1)</script> and <img src=x onerror=alert(1)> and <iframe src="//evil"></iframe>.

| a | b |
|---|---|
| <script>alert(1)</script> | ok |

[tab](java\tscript:alert(1)) [ent](&#106;avascript:alert(1)) [plain](javascript:alert(1)) [vb](vbscript:x)
![img](x" onerror="alert(1)) ![js](javascript:alert(1)) <javascript:alert(1)>

Math: $<Z_0 Z_1> + <Z_1 Z_2>$ and $\\frac{a+b}{c}$ and $\\begin{pmatrix}1&0\\\\0&1\\end{pmatrix}$ and $\\zorblax x$.

```mermaid
flowchart LR
    A["<script>alert(1)</script>"] --> B[next]
    click A "javascript:alert(1)"
    style A fill:#f00
    classDef bad fill:url(http://x)
```
"""


def hostile_notebook():
    svgs = [s.decode("utf-8") for s in HOSTILE_SVGS]
    outputs = [{"output_type": "display_data", "metadata": {}, "data": {"image/svg+xml": s, "text/plain": ["x"]}}
               for s in svgs]
    outputs.append({"output_type": "display_data", "metadata": {}, "data": {
        "text/html": "<script>alert(1)</script><table><tr><td onclick=\"alert(1)\" colspan=\"999\">1</td></tr></table>",
        "text/plain": ["t"]}})
    outputs.append({"output_type": "display_data", "metadata": {}, "data": {
        "text/html": "<form action=\"//evil\"><button formaction=\"javascript:alert(1)\">x</button></form>",
        "text/plain": ["f"]}})
    outputs.append({"output_type": "stream", "name": "stdout", "text": ["\x1b[31m<script>alert(1)</script>\x1b[0m\n"]})
    return {"nbformat": 4, "nbformat_minor": 5, "metadata": {}, "cells": [
        {"cell_type": "markdown", "metadata": {}, "source": ["# Hostile notebook\n", "<script>alert(1)</script>\n"]},
        {"cell_type": "code", "metadata": {}, "execution_count": 1, "source": ["print(1)"], "outputs": outputs}]}


class G5Hostile(unittest.TestCase):
    def test_svg_allowlist_and_negative_control(self):
        v1_bypass = sum(svg_is_dangerous(self._v1(s)) for s in HOSTILE_SVGS)
        ours = 0
        for s in HOSTILE_SVGS:
            try:
                ours += svg_is_dangerous(portal.sanitize_svg(s))
            except portal.PortalSecurityError:
                pass
        self.assertGreaterEqual(v1_bypass, 1, "negative control broken: the v1 denylist stopped every fixture")
        self.assertEqual(ours, 0)
        for bad in (b"\xff\xfe<svg/>", b"<svg xmlns='http://www.w3.org/2000/svg'>\xc3\x28</svg>"):
            with self.assertRaises(portal.PortalSecurityError):
                portal.sanitize_svg(bad)
        with self.assertRaises(portal.PortalSecurityError):
            portal.sanitize_svg(HOSTILE_SVGS[-1])
        self.v1_bypass = v1_bypass

    @staticmethod
    def _v1(s):
        try:
            return v1_denylist_svg(s)
        except ET.ParseError:
            return None

    def test_url_allowlist_and_negative_control(self):
        self.assertGreaterEqual(sum(v1_denylist_url_ok(u) for u in HOSTILE_URLS), 1)
        self.assertEqual([u for u in HOSTILE_URLS if portal.url_kind(u) or portal.url_kind(u, image=True)], [])
        self.assertEqual(portal.url_kind("https://example.org"), "external")
        self.assertEqual(portal.url_kind("../wiki/a.md#x"), "relative")
        self.assertIsNone(portal.url_kind("https://example.org/x.png", image=True))

    def test_hostile_site_is_inert(self):
        with tempfile.TemporaryDirectory() as td:
            r = Path(td)
            (r / "README.md").write_text(HOSTILE_MD, encoding="utf-8")
            (r / "wiki" / "jupyter_tutorials").mkdir(parents=True)
            (r / "wiki" / "01-hostile.md").write_text(HOSTILE_MD, encoding="utf-8")
            (r / "wiki" / "jupyter_tutorials" / "01_hostile.ipynb").write_text(json.dumps(hostile_notebook()))
            st = portal.build(r, r / "out", reproducible=True)
            self.assertEqual(st["pages"], 3)
            for page in (r / "out").rglob("*.html"):
                text = page.read_text(encoding="utf-8")
                a = audit_html(page)
                self.assertEqual((a.inline_scripts, a.style_attrs, a.svg, a.external), (0, 0, 0, 0), page.name)
                self.assertEqual(a.handlers, [], page.name)
                self.assertNotIn("<script>alert", text)
                self.assertNotIn("<iframe", text)
                self.assertNotIn("<form", text)
                self.assertNotIn("<button formaction", text)
                for m in re.finditer(r'(?:href|src)="([^"]*)"', text):
                    v = re.sub(r"[\x00-\x20]+", "", m.group(1)).lower()
                    self.assertFalse(v.startswith(("javascript:", "vbscript:", "data:text")), v)
                    if v.startswith("data:"):
                        self.assertRegex(v, r"^data:image/(png|jpeg|svg\+xml);base64,")
                for m in re.finditer(r'src="data:image/svg\+xml;base64,([^"]+)"', text):
                    self.assertFalse(svg_is_dangerous(base64.b64decode(m.group(1))))
                for attrs, body in a.script_bodies:
                    if attrs.get("type") == "application/json":
                        self.assertNotIn("<", body)       # H5: \u003c escaping, so <!--<script> is inert
                        json.loads(body)
            readme = (r / "out" / "pages" / "README.html").read_text(encoding="utf-8")
            self.assertIn("Z<sub>0</sub>Z<sub>1</sub>", readme)
            self.assertNotIn("<em>0", readme)
            self.assertIn("(a + b)/c", readme)
            self.assertIn('<code class="math-raw">$\\begin{pmatrix}', readme)
            self.assertIn('<code class="math-raw">$\\zorblax x$</code>', readme)
            self.assertIn("mermaid-img", readme)
            self.assertIn("\\u003c!--\\u003cscript", readme)
            nb = (r / "out" / "pages" / "wiki" / "jupyter_tutorials" / "01_hostile.nb.html").read_text(encoding="utf-8")
            self.assertIn('colspan="32"', nb)
            self.assertIn("HTML output (escaped source)", nb)

    def test_mermaid_directives_ignored(self):
        svg = portal.mermaid_svg('flowchart LR\n  A["<script>x</script>"] --> B\n  click A "javascript:alert(1)"\n'
                                 '  style A fill:url(http://x)\n')
        self.assertFalse(svg_is_dangerous(svg))
        self.assertIn(b"&lt;script&gt;", svg)
        self.assertNotIn(b"javascript", svg)
        with self.assertRaises(portal.MermaidUnsupported):
            portal.parse_mermaid("sequenceDiagram\n  A->>B: hi\n")

    def test_math_fallback_is_whole_expression(self):
        out = portal.render_math(r"\alpha + \zorblax")
        self.assertEqual(out, '<code class="math-raw">$\\alpha + \\zorblax$</code>')
        self.assertIn("(1/√2)(", portal.render_math(r"\frac{1}{\sqrt{2}}(a+b)"))

    def test_oversized_source_refused(self):
        with tempfile.TemporaryDirectory() as td:
            r = Path(td)
            with open(r / "README.md", "wb") as f:
                f.truncate(portal.MAX_SOURCE_BYTES + 1)   # sparse: no 50 MiB actually written
            with self.assertRaises(portal.PortalSecurityError):
                portal.build(r, r / "out")
            p = subprocess.run([sys.executable, "-I", str(PORTAL), "build", "--root", td, "--out", str(r / "o2")],
                               capture_output=True, text=True, timeout=60)
            self.assertEqual(p.returncode, 2)
            self.assertIn("refused", p.stderr)


# ================================================================================================ G6
class G6Serve(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.td = tempfile.TemporaryDirectory()
        base = Path(cls.td.name)
        cls.portal_dir = base / "portal"
        (cls.portal_dir / "pages").mkdir(parents=True)
        (cls.portal_dir / "index.html").write_text("<!DOCTYPE html><title>ok</title>INDEXPAGE")
        (cls.portal_dir / "pages" / "a.html").write_text("PAGEA")
        (base / "secret.txt").write_text("TOPSECRET")
        os.symlink(base / "secret.txt", cls.portal_dir / "escape_symlink.html")
        cls.srv = portal.make_server(cls.portal_dir, "127.0.0.1", 0, strict_port=True)
        cls.port = cls.srv.server_address[1]
        cls.thread = threading.Thread(target=cls.srv.serve_forever, daemon=True)
        cls.thread.start()

    @classmethod
    def tearDownClass(cls):
        cls.srv.shutdown()
        cls.srv.server_close()
        cls.td.cleanup()

    def req(self, method, path, host=None):
        c = http.client.HTTPConnection("127.0.0.1", self.port, timeout=10)
        c.putrequest(method, path, skip_host=True, skip_accept_encoding=True)
        c.putheader("Host", host or "127.0.0.1:%d" % self.port)
        c.endheaders()
        r = c.getresponse()
        body = r.read()
        c.close()
        return r, body

    def test_ok_with_headers(self):
        r, body = self.req("GET", "/")
        self.assertEqual(r.status, 200)
        self.assertIn(b"INDEXPAGE", body)
        self.assertEqual(r.getheader("Content-Security-Policy"), portal.HTTP_CSP)
        self.assertIn("style-src 'self'", portal.HTTP_CSP)
        self.assertIn("frame-ancestors 'none'", portal.HTTP_CSP)
        self.assertNotIn("unsafe-inline", portal.HTTP_CSP)
        self.assertEqual(r.getheader("X-Content-Type-Options"), "nosniff")
        self.assertEqual(r.getheader("Referrer-Policy"), "no-referrer")
        self.assertEqual(r.getheader("X-Frame-Options"), "DENY")
        r, _ = self.req("GET", "/", host="localhost:%d" % self.port)
        self.assertEqual(r.status, 200)
        r, body = self.req("HEAD", "/pages/a.html")
        self.assertEqual((r.status, body), (200, b""))

    def test_duplicate_host_headers_refused(self):
        # r028a polemos F5b: with two Host headers a proxy might trust the second; demand exactly one
        c = http.client.HTTPConnection("127.0.0.1", self.port, timeout=10)
        c.putrequest("GET", "/", skip_host=True, skip_accept_encoding=True)
        c.putheader("Host", "127.0.0.1:%d" % self.port)
        c.putheader("Host", "evil.example")
        c.endheaders()
        r = c.getresponse()
        body = r.read()
        c.close()
        self.assertIn(r.status, (421, 403))
        self.assertNotIn(b"INDEXPAGE", body)

    def test_dns_rebinding_host_refused(self):
        r, body = self.req("GET", "/", host="evil.example")
        self.assertIn(r.status, (421, 403))
        self.assertNotIn(b"INDEXPAGE", body)
        self.assertEqual(r.getheader("Content-Security-Policy"), portal.HTTP_CSP)

    def test_jail(self):
        for path in ("/../Makefile", "/%2e%2e/Makefile", "/pages/../../Makefile", "/pages/../../secret.txt",
                     "/escape_symlink.html", "/index.html%00.png", "/pages/", "/pages", "/%5c..%5csecret.txt",
                     "/.hyq_portal_manifest.json"):
            r, body = self.req("GET", path)
            self.assertIn(r.status, (400, 403, 404), path)
            self.assertNotIn(b"TOPSECRET", body)
            self.assertNotIn(b"SHLIB_EXT", body)
            self.assertNotIn(b"INDEXPAGE", body)

    def test_methods(self):
        for m in ("POST", "PUT", "DELETE", "OPTIONS", "PATCH"):
            r, _ = self.req(m, "/")
            self.assertEqual(r.status, 405, m)

    def test_host_binding_rules(self):
        self.assertTrue(portal.loopback_only("localhost"))
        srv = portal.make_server(self.portal_dir, "localhost", 0, strict_port=True)
        srv.server_close()
        self.assertFalse(portal.loopback_only("0.0.0.0"))
        with mock.patch.object(portal.socket, "socket", side_effect=AssertionError("bound a socket")):
            with self.assertRaises(portal.PortalSecurityError):
                portal.make_server(self.portal_dir, "0.0.0.0", 0)
        p = subprocess.run([sys.executable, "-I", str(PORTAL), "serve", "--no-build", "--dir", str(self.portal_dir),
                            "--host", "0.0.0.0", "--port", "0"], capture_output=True, text=True, timeout=20)
        self.assertEqual(p.returncode, 2)
        self.assertIn("ssh -L", p.stderr)


# ================================================================================================ G7
def tree_digest(out):
    return {p.relative_to(out).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest()
            for p in sorted(out.rglob("*")) if p.is_file() and p.suffix in (".html", ".css", ".js")}


class G7Reproducible(unittest.TestCase):
    def test_bitwise_identical_builds(self):
        with tempfile.TemporaryDirectory() as td:
            a, b = Path(td) / "a", Path(td) / "b"
            portal.build(ROOT, a, reproducible=True)
            time.sleep(1.1)
            portal.build(ROOT, b, reproducible=True)
            da, db = tree_digest(a), tree_digest(b)
            self.assertEqual(sorted(da), sorted(db))
            self.assertEqual(da, db)
            # the comparison can fail: two non-reproducible builds at different epochs differ
            with mock.patch.dict(os.environ, {"SOURCE_DATE_EPOCH": "1000000000"}):
                portal.build(ROOT, Path(td) / "c")
            with mock.patch.dict(os.environ, {"SOURCE_DATE_EPOCH": "1100000000"}):
                portal.build(ROOT, Path(td) / "d")
            self.assertNotEqual(tree_digest(Path(td) / "c"), tree_digest(Path(td) / "d"))


# ================================================================================================ G8
def tiny_png(n=24):
    raw = b"".join(b"\x00" + os.urandom(3 * n) for _ in range(n))
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", n, n, 8, 2, 0, 0, 0)) + \
        chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b"")


LESSON = """---
title: "Manual 00: Test"
description: "fixture"
type: manual-lesson
level: 0
est_read_minutes: 5
est_run_seconds: 2
status: verified
tags: [level-0]
---

[Master TOC](../TOC.md) · [Open Notebook](lesson.ipynb)

# Manual 00

> **For LLM Agents Reading This**
> - fixture

## Try breaking it on purpose!

## You Just Leveled Up!

{extra}

## Go Deeper — Portal Jump Box

[Back](../TOC.md#manual-ladder)
"""


def notebook(code_src="print(1)", executed=True, error=False, png=True):
    outs = [{"output_type": "stream", "name": "stdout", "text": ["1\n"]}]
    if png:
        outs.append({"output_type": "display_data", "metadata": {},
                     "data": {"image/png": base64.b64encode(tiny_png()).decode(), "text/plain": ["<Figure>"]}})
    if error:
        outs.append({"output_type": "error", "ename": "ValueError", "evalue": "x", "traceback": ["ValueError: x"]})
    return {"nbformat": 4, "nbformat_minor": 5, "metadata": {}, "cells": [
        {"cell_type": "markdown", "metadata": {}, "source": ["[Master TOC](../TOC.md)\n"]},
        {"cell_type": "code", "metadata": {}, "execution_count": 1 if executed else None, "source": [code_src],
         "outputs": outs if executed else []}]}


def banned_forms():
    cb = _load("cb_for_tests", ROOT / "_tools" / "check_boundaries.py")
    words = re.findall(r"[a-z]+", re.sub(r"\\[bB]", " ", cb.BANNED_WORDS.pattern.lower()))
    forms = []
    for w in words:
        forms += [w, w + "s", w + "ing"]
        if w.endswith("ule"):
            forms.append(w[:-3] + "ular")
    return words, forms


class G8Check(unittest.TestCase):
    def fixture(self, td, folder="00_install_and_doctor"):
        r = Path(td)
        (r / "_tools").mkdir()
        os.symlink(ROOT / "_tools" / "check_boundaries.py", r / "_tools" / "check_boundaries.py")
        (r / "INSTALL.md").write_text("# Install\n\nSee [the TOC](manual/TOC.md).\n")
        d = r / "manual" / folder
        d.mkdir(parents=True)
        (r / "manual" / "TOC.md").write_text("# TOC\n\n## Manual ladder\n\n- [%s](%s/lesson.md)\n" % (folder, folder))
        (d / "CONTEXT.md").write_text("---\ntitle: ctx\nstatus: verified\n---\n# ctx\n")
        (d / "lesson.md").write_text(LESSON.replace("{extra}", ""))
        (d / "lesson.ipynb").write_text(json.dumps(notebook()))
        return r, d

    def assertFails(self, r, needle, **kw):
        rep = portal.check(r, **kw)
        self.assertEqual(rep["status"], "fail", rep)
        self.assertTrue(any(needle in e for e in rep["errors"]), (needle, rep["errors"]))

    def test_baseline_fixture_passes(self):
        with tempfile.TemporaryDirectory() as td:
            r, _ = self.fixture(td)
            rep = portal.check(r, strict=True)
            self.assertEqual(rep["status"], "pass", rep["errors"])

    def test_a_links_and_schemes(self):
        with tempfile.TemporaryDirectory() as td:
            r, d = self.fixture(td)
            (d / "lesson.md").write_text(LESSON.replace("{extra}", "[gone](../nowhere.md)"))
            self.assertFails(r, "broken link")
        with tempfile.TemporaryDirectory() as td:
            r, d = self.fixture(td)
            for bad in ("<java\tscript:alert(1)>", "&#106;avascript:alert(1)", "JAVASCRIPT:alert(1)", "data:text/html,x"):
                (r / "INSTALL.md").write_text("# Install\n\n[x](%s)\n[t](manual/TOC.md)\n" % bad)
                self.assertFails(r, "disallowed URL")
        with tempfile.TemporaryDirectory() as td:
            r, d = self.fixture(td)
            (d / "lesson.md").write_text(LESSON.replace("{extra}", "").replace("../TOC.md#manual-ladder",
                                                                                "../TOC.md#no-such-heading"))
            self.assertFails(r, "anchor #no-such-heading")

    def test_b_notebook_execution_gates(self):
        for kw, needle in (({"executed": False}, "never executed"), ({"error": True}, "error output"),
                           ({"png": False}, "image/png")):
            with tempfile.TemporaryDirectory() as td:
                r, d = self.fixture(td)
                (d / "lesson.ipynb").write_text(json.dumps(notebook(**kw)))
                self.assertFails(r, needle)

    def test_c_qising_lesson_never_imports_hyq(self):
        with tempfile.TemporaryDirectory() as td:
            r, d = self.fixture(td, "08_sibling_ising_qubo_dwave")
            self.assertEqual(portal.check(r)["status"], "pass")
            (d / "lesson.ipynb").write_text(json.dumps(notebook("from hyq import Circuit\nprint(1)")))
            self.assertFails(r, "never import hyq")

    def test_d_banned_word_forms(self):
        words, forms = banned_forms()
        self.assertTrue(words)
        for form in forms:
            for where in ("INSTALL.md", "lesson.md", "lesson.ipynb"):
                with tempfile.TemporaryDirectory() as td:
                    r, d = self.fixture(td)
                    if where == "INSTALL.md":
                        (r / "INSTALL.md").write_text("# Install\n\nA %s here. [t](manual/TOC.md)\n" % form)
                    elif where == "lesson.md":
                        (d / "lesson.md").write_text(LESSON.replace("{extra}", "The %s." % form.upper()))
                    else:
                        (d / "lesson.ipynb").write_text(json.dumps(notebook("print('%s')" % form)))
                    self.assertFails(r, "banned application-domain word")
        with tempfile.TemporaryDirectory() as td:      # whole words only: a longer word containing one passes
            r, d = self.fixture(td)
            (d / "lesson.md").write_text(LESSON.replace("{extra}", "A %skin pie." % words[0]))
            self.assertEqual(portal.check(r)["status"], "pass", portal.check(r)["errors"])

    def test_e_stub_lifecycle(self):
        with tempfile.TemporaryDirectory() as td:
            r, d = self.fixture(td)
            (d / "lesson.md").write_text("---\ntitle: stub\nstatus: stub\n---\n# stub\n")
            (d / "CONTEXT.md").write_text("---\ntitle: ctx\nstatus: stub\n---\n# ctx\n")
            (d / "lesson.ipynb").write_text(json.dumps({"nbformat": 4, "nbformat_minor": 5, "metadata": {}, "cells": []}))
            self.assertEqual(portal.check(r)["status"], "pass", portal.check(r)["errors"])
            self.assertFails(r, "status: stub", require_manuals=True)
            self.assertFails(r, "0 cells", require_manuals=True)
            self.assertFails(r, "is missing (--require-manuals)", require_manuals=True)
        with tempfile.TemporaryDirectory() as td:
            r, d = self.fixture(td)
            (d / "lesson.ipynb").write_text("{not json")
            self.assertFails(r, "not valid notebook JSON")

    def test_real_repository_check_passes_without_require(self):
        rep = portal.check(ROOT, strict=True)
        self.assertEqual(rep["status"], "pass", rep["errors"])


class R028aPolemosRegressions(unittest.TestCase):
    """Carbon's r028a 03_polemos findings F1-F5, each reproduced and pinned (they failed on 110e4b6)."""

    def _ws(self, td, readme):
        ws = Path(td) / "ws"
        ws.mkdir()
        (ws / "README.md").write_text(readme)
        return ws

    def test_f1_absolute_and_escaping_images_never_copied(self):
        with tempfile.TemporaryDirectory() as td:
            sec = Path(td) / "outside_secret.svg"
            sec.write_text('<svg xmlns="http://www.w3.org/2000/svg"><text>EXFIL</text></svg>')
            enc = urllib.parse.quote(str(sec), safe="")
            ws = self._ws(td, "# T\n\n![a](%s)\n![b](%s)\n![c](../outside_secret.svg)\n![d](lnk/outside_secret.svg)\n"
                          % (sec, enc))
            os.symlink(td, ws / "lnk")  # an in-repo symlink pointing outside the workspace
            portal.build(ws, Path(td) / "out", reproducible=True)
            leaked = [f for f in (Path(td) / "out").rglob("*") if f.is_file() and b"EXFIL" in f.read_bytes()]
            self.assertEqual(leaked, [])
        for u in ("/etc/hosts", "%2fetc%2fhosts", "%2Fetc/hosts", " /etc/hosts"):
            self.assertIsNone(portal.url_kind(u), u)
            self.assertIsNone(portal.url_kind(u, image=True), u)
        with tempfile.TemporaryDirectory() as td:
            self.assertFalse(portal.inside_root(td, "/etc/hosts"))
            self.assertFalse(portal.inside_root(td, "../x"))
            with self.assertRaises(portal.PortalSecurityError):
                portal._asset_bytes(td, "/etc/hosts")

    def test_f1_check_rejects_links_leaving_the_workspace(self):
        g8 = G8Check()
        with tempfile.TemporaryDirectory() as td:
            r, _ = g8.fixture(td)
            (r / "INSTALL.md").write_text("# Install\n\n[h](/etc/hosts)\n[t](manual/TOC.md)\n")
            g8.assertFails(r, "disallowed URL")
        with tempfile.TemporaryDirectory() as td:
            r, _ = g8.fixture(td)
            (r / "INSTALL.md").write_text("# Install\n\n[h](../../../../../../../../etc/hosts)\n[t](manual/TOC.md)\n")
            g8.assertFails(r, "leaves the workspace")
        with tempfile.TemporaryDirectory() as td:
            r, _ = g8.fixture(td)
            (Path(td).parent / ("outside_%s.md" % Path(td).name)).write_text("x")
            try:
                os.symlink(Path(td).parent, r / "up")
                (r / "INSTALL.md").write_text("# Install\n\n[h](up/outside_%s.md)\n[t](manual/TOC.md)\n" % Path(td).name)
                g8.assertFails(r, "leaves the workspace")
            finally:
                (Path(td).parent / ("outside_%s.md" % Path(td).name)).unlink()

    def test_f2_heading_slugs_keep_inline_code_and_match_build(self):
        g8 = G8Check()
        with tempfile.TemporaryDirectory() as td:
            r, _ = g8.fixture(td)
            (r / "INSTALL.md").write_text("# Install\n\n## Chapter 1 — macOS (`arm64` + `x86_64`)\n\n"
                                          "[t](manual/TOC.md) [me](#chapter-1--macos-arm64--x86_64)\n")
            (r / "manual" / "TOC.md").write_text("# TOC\n\n## Manual ladder\n\n- [00](00_install_and_doctor/lesson.md)"
                                                 " [mac](../INSTALL.md#chapter-1--macos-arm64--x86_64)\n")
            rep = portal.check(r, strict=True)
            self.assertEqual(rep["status"], "pass", rep["errors"])
            ctx = portal.RenderContext("INSTALL.md", "pages/INSTALL.html", {}, r)
            portal.render_markdown((r / "INSTALL.md").read_text(), ctx)
            self.assertIn("chapter-1--macos-arm64--x86_64", {sl for _, _, sl in ctx.headings})

    def test_f2_same_page_anchor_is_checked(self):
        g8 = G8Check()
        with tempfile.TemporaryDirectory() as td:
            r, _ = g8.fixture(td)
            (r / "INSTALL.md").write_text("# Install\n\n[t](manual/TOC.md) [x](#chapter-99-does-not-exist)\n")
            g8.assertFails(r, "anchor #chapter-99-does-not-exist")

    def test_f2_four_backtick_fence_does_not_blind_check(self):
        g8 = G8Check()
        with tempfile.TemporaryDirectory() as td:
            r, _ = g8.fixture(td)
            (r / "INSTALL.md").write_text("# Install\n\n````markdown\n```python\nprint(1)\n````\n\n"
                                          "[t](manual/TOC.md) [gone](does_not_exist.md)\n")
            g8.assertFails(r, "broken link")
        self.assertEqual(portal._strip_code("````md\n```py\n[a](b.md)\n````\n[c](d.md)").split("\n")[-1], "[c](d.md)")

    def test_f3_code_and_math_survive_inside_link_labels(self):
        ctx = portal.RenderContext("wiki/x.md", "pages/wiki/x.html", {"_shared/traps.md": "pages/_shared/traps.html"}, ROOT)
        out = portal.render_inline("[Trap `#42`](../_shared/traps.md) [`hyq.Circuit` and $H$](https://e.org) `z`", ctx)
        self.assertIn('Trap <code>#42</code></a>', out)
        self.assertIn('<code>hyq.Circuit</code> and <span class="math-inline"', out)
        self.assertIn("<code>z</code>", out)
        self.assertNotIn("\x00", out)
        self.assertNotRegex(out, r">\d</a>")

    def test_f4_lone_surrogate_svg_is_refused_not_a_crash(self):
        with self.assertRaises(portal.PortalSecurityError):
            portal.sanitize_svg('<svg xmlns="http://www.w3.org/2000/svg"><text>\ud800</text></svg>')
        nb = notebook()
        nb["cells"][1]["outputs"].append({"output_type": "display_data", "metadata": {}, "data": {
            "image/svg+xml": '<svg xmlns="http://www.w3.org/2000/svg"><text>\ud800</text></svg>', "text/plain": ["x"]}})
        with tempfile.TemporaryDirectory() as td:
            ws = self._ws(td, "# T\n")
            (ws / "wiki" / "jupyter_tutorials").mkdir(parents=True)
            nbf = ws / "wiki" / "jupyter_tutorials" / "01_t.ipynb"
            nbf.write_text(json.dumps(nb))  # ensure_ascii keeps the lone surrogate as the escape \ud800
            self.assertIn("\\ud800", nbf.read_text())
            stats = portal.build(ws, Path(td) / "out", reproducible=True)
            self.assertEqual(stats["pages"], 2)
            self.assertTrue(any("SVG is not valid UTF-8" in w for w in stats["warnings"]), stats["warnings"])

    def test_f5a_css_escape_in_svg_attribute_dropped(self):
        out = portal.sanitize_svg('<svg xmlns="http://www.w3.org/2000/svg"><rect fill="u\\72 l(https://evil.example/x)"/></svg>')
        self.assertNotIn(b"evil", out)

    def test_f5d_doctor_disk_probe_never_writes_inside_agent_notebook(self):
        with tempfile.TemporaryDirectory() as td:
            ws = Path(td) / "agent_notebook" / "ws"
            (ws / "build").mkdir(parents=True)
            res = doctor.c12_disk({"root": str(ws)})
            self.assertIn("refused", res["details"])
            self.assertEqual(list((ws / "build").iterdir()), [])


class MakefileTargets(unittest.TestCase):
    def test_append_only_phony_block(self):
        text = (ROOT / "Makefile").read_text()
        first_rule = re.search(r"^([A-Za-z][\w./-]*)\s*:(?!=)", text, re.M).group(1)
        self.assertEqual(first_rule, "all")
        tail = text[text.index(".PHONY: doctor docs-build docs-serve docs-check"):]
        self.assertIn("docs-check: check-icm\n\t$(PYTHON) -I _tools/hyq_portal.py check --strict", tail)
        self.assertNotIn("\nall:", tail)
        self.assertEqual(text.count("check-icm:\n"), 1)


if __name__ == "__main__":
    unittest.main()
