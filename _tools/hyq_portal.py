#!/usr/bin/env python3
"""hyq_portal.py: offline, stdlib-only static site generator, loopback server and docs validator
(p028 v2 §4.2, r028a).

    python3 -I _tools/hyq_portal.py build [--out build/portal] [--reproducible] [--strict] [--quiet]
    python3 -I _tools/hyq_portal.py serve [--dir build/portal] [--host 127.0.0.1] [--port 8765]
                                          [--allow-remote] [--strict-port] [--open] [--no-build]
    python3 -I _tools/hyq_portal.py check [--strict] [--require-manuals] [--json]

`build` renders README.md, INSTALL.md, manual/, glossary/, wiki/, the Jupyter tutorials and examples/README.md
into build/portal/ (HTML, CSS, JS and copied images only: never a .md file). Every page carries a meta
Content-Security-Policy (H1) because file:// browsing and static hosting send no headers; the renderers are
the primary defense, CSP is the second. Everything the renderer does not recognise is escaped.

Security pins (p028 v2 H1-H7, H16): SVG is rebuilt from an element/attribute allowlist compared on XML local
names and shown only through <img src="data:image/svg+xml;base64,...">; URLs pass an allowlist after
html.unescape and removal of whitespace/control characters; Mermaid flowcharts become sanitized SVG images
(click/style/classDef/linkStyle/init directives are ignored); JSON embedded in pages escapes < > & U+2028
U+2029; the search index and graph ship as lazily inserted .js files so file:// works [UNTESTED IN BROWSER];
math renders all-or-nothing from a ~180-macro table. Neither this tool nor hyq_doctor.py writes inside
agent_notebook/ (H15).
"""
import argparse
import base64
import errno
import hashlib
import html
import importlib.util
import ipaddress
import json
import os
import posixpath
import re
import signal
import socket
import sys
import time
import urllib.parse
import xml.etree.ElementTree as ET
from html.parser import HTMLParser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MAX_SOURCE_BYTES = 50 * 2 ** 20  # 52,428,800 B
META_CSP = ("default-src 'none'; base-uri 'none'; form-action 'none'; object-src 'none'; script-src 'self'; "
            "style-src 'self'; img-src 'self' data:; font-src 'self'; connect-src 'self'")
HTTP_CSP = META_CSP + "; frame-ancestors 'none'"
SECURITY_HEADERS = (("Content-Security-Policy", HTTP_CSP), ("X-Content-Type-Options", "nosniff"),
                    ("Referrer-Policy", "no-referrer"), ("X-Frame-Options", "DENY"), ("Cache-Control", "no-store"))
MIME = {".html": "text/html; charset=utf-8", ".css": "text/css; charset=utf-8",
        ".js": "text/javascript; charset=utf-8", ".json": "application/json", ".svg": "image/svg+xml",
        ".png": "image/png", ".jpg": "image/jpeg", ".jpeg": "image/jpeg", ".webp": "image/webp",
        ".ico": "image/x-icon", ".txt": "text/plain; charset=utf-8"}
IMG_EXT = {".svg", ".png", ".jpg", ".jpeg", ".webp"}
MANUAL_FOLDERS = ("00_install_and_doctor", "01_qubits_gates_and_first_circuit", "02_compiling_and_hardware_configs",
                  "03_noiseless_vs_noisy_simulators", "04_error_mitigation_and_inspection",
                  "05_optimizers_and_config_files", "06_your_first_algorithms", "07_advanced_dqe_cutting_and_cloud",
                  "08_sibling_ising_qubo_dwave")
SEARCH_LIMIT = 2 * 2 ** 20
GRAPH_LIMIT = 512 * 2 ** 10
JS_LIMIT = 30 * 2 ** 10
MANIFEST = ".hyq_portal_manifest.json"


class PortalSecurityError(Exception):
    """A source file or fragment was refused (oversized, malformed SVG, DOCTYPE/ENTITY, bad encoding...)."""


def esc(s):
    return html.escape(str(s), quote=True)


def read_source(path):
    """Read a source file, refusing anything over 50 MiB before a single byte is loaded."""
    path = Path(path)
    size = path.stat().st_size
    if size > MAX_SOURCE_BYTES:
        raise PortalSecurityError("%s is %d bytes, over the %d-byte source limit" % (path, size, MAX_SOURCE_BYTES))
    return path.read_bytes()


def read_text(path):
    return read_source(path).decode("utf-8-sig", errors="replace").replace("\x00", "")


# ============================================================================================ URLs (H3)
_SCHEME = re.compile(r"^([a-z][a-z0-9+.\-]*):")
_STRIP = re.compile(r"[\x00-\x20\x7f]+")


def url_kind(raw, image=False):
    """Classify a link/image target. Returns 'anchor', 'external', 'relative' or None (blocked).
    Normalisation mirrors how browsers read URLs: entities decoded, whitespace and C0 controls removed,
    lowercased; only then is the scheme compared against the allowlist."""
    n = _STRIP.sub("", html.unescape(raw or "")).lower()
    if not n or "\\" in n or n.startswith("//"):
        return None
    # F1 (r028a polemos): a leading "/" (raw or percent-encoded) is an absolute host path, never workspace-relative
    if _STRIP.sub("", urllib.parse.unquote(n)).startswith("/"):
        return None
    if n.startswith("#"):
        return None if image else "anchor"
    m = _SCHEME.match(n)
    if m:
        if image:
            return None
        return "external" if m.group(1) in ("http", "https", "mailto") else None
    return "relative"


def inside_root(root, rel):
    """F1 (r028a polemos): True only when root/rel, with every symlink resolved, stays inside root.
    Rejects absolute paths (pathlib's root / "/x" silently discards root) and '..' or symlink escapes."""
    if not rel or posixpath.isabs(rel) or os.path.isabs(rel):
        return False
    real_root = os.path.realpath(str(root))
    cand = os.path.realpath(os.path.join(real_root, rel))
    try:
        return os.path.commonpath([real_root, cand]) == real_root
    except ValueError:  # different drives on Windows
        return False


# ======================================================================================= SVG allowlist (H2)
SVG_NS = "http://www.w3.org/2000/svg"
ET.register_namespace("", SVG_NS)
SVG_ELEMENTS = {"svg", "g", "defs", "title", "desc", "rect", "circle", "ellipse", "line", "polyline", "polygon",
                "path", "text", "tspan", "marker", "linearGradient", "radialGradient", "stop", "clipPath"}
SVG_ATTRS = {"x", "y", "x1", "y1", "x2", "y2", "cx", "cy", "r", "rx", "ry", "fx", "fy", "dx", "dy", "width",
             "height", "viewBox", "preserveAspectRatio", "d", "points", "transform", "fill", "fill-opacity",
             "fill-rule", "stroke", "stroke-width", "stroke-opacity", "stroke-dasharray", "stroke-linecap",
             "stroke-linejoin", "stroke-miterlimit", "opacity", "font-family", "font-size", "font-weight",
             "font-style", "text-anchor", "dominant-baseline", "alignment-baseline", "letter-spacing", "id",
             "marker-start", "marker-mid", "marker-end", "markerWidth", "markerHeight", "markerUnits", "refX",
             "refY", "orient", "offset", "stop-color", "stop-opacity", "gradientUnits", "gradientTransform",
             "clip-path", "clipPathUnits", "version", "role", "aria-label"}
_URL_REF = re.compile(r"^url\(#[A-Za-z0-9_.:\-]+\)$")
_ID = re.compile(r"^[A-Za-z0-9_.:\-]+$")
_BAD_VALUE = re.compile(r"javascript:|vbscript:|data:|expression\(|@import|url\(", re.I)
SVG_MAX_ELEMENTS = 100000


def _local(name):
    return name.rsplit("}", 1)[-1]


def _svg_value_ok(name, value):
    v = value.strip()
    if "\\" in v:  # F5a: CSS escapes such as u\72 l(...) never appear in honest presentation attributes
        return False
    if name == "id":
        return bool(_ID.match(v))
    if "url(" in _STRIP.sub("", v).lower():
        return bool(_URL_REF.match(_STRIP.sub("", v)))
    return not _BAD_VALUE.search(_STRIP.sub("", html.unescape(v)))


def sanitize_svg(data):
    """Rebuild an SVG from the allowlist. Accepts bytes or str; returns UTF-8 bytes in the SVG namespace.
    Raises PortalSecurityError on non-UTF-8 input, any DOCTYPE/ENTITY declaration (checked before parsing,
    because ElementTree expands internal entities), malformed XML, or a non-<svg> root."""
    if isinstance(data, str):
        try:
            data.encode("utf-8")  # F4: json.loads can yield lone UTF-16 surrogates that no UTF-8 parser accepts
        except UnicodeEncodeError:
            raise PortalSecurityError("SVG is not valid UTF-8")
        text = data
    else:
        try:
            text = bytes(data).decode("utf-8")
        except UnicodeDecodeError:
            raise PortalSecurityError("SVG is not valid UTF-8")
    text = text.lstrip("\ufeff")
    if re.search(r"<!\s*(doctype|entity)", text, re.I):
        raise PortalSecurityError("SVG contains a DOCTYPE or ENTITY declaration")
    if len(text) > MAX_SOURCE_BYTES:
        raise PortalSecurityError("SVG too large")
    try:
        src = ET.fromstring(text)
    except (ET.ParseError, ValueError, UnicodeError) as e:
        raise PortalSecurityError("SVG does not parse: %s" % e)
    if _local(src.tag) != "svg":
        raise PortalSecurityError("SVG root element is <%s>" % _local(src.tag))
    count = [0]

    def copy(el, depth):
        count[0] += 1
        if count[0] > SVG_MAX_ELEMENTS or depth > 64:
            raise PortalSecurityError("SVG too large or too deep")
        out = ET.Element("{%s}%s" % (SVG_NS, _local(el.tag)))
        for k, v in el.attrib.items():
            if "}" in k or ":" in k:  # namespaced attributes (xlink:href, xml:base, ev:event...) never pass
                continue
            if k in SVG_ATTRS and _svg_value_ok(k, v):
                out.set(k, v)
        out.text = el.text
        for child in el:
            if not isinstance(child.tag, str):
                continue
            if _local(child.tag) in SVG_ELEMENTS and (child.tag.startswith("{%s}" % SVG_NS) or "}" not in child.tag):
                c = copy(child, depth + 1)
                c.tail = child.tail
                out.append(c)
        return out

    clean = copy(src, 0)
    return ET.tostring(clean, encoding="utf-8")


def svg_img(data, cls, alt):
    clean = sanitize_svg(data)
    return '<img class="%s" src="data:image/svg+xml;base64,%s" alt="%s" loading="lazy">' % (
        cls, base64.b64encode(clean).decode("ascii"), esc(alt))


# ============================================================================ notebook text/html rebuild
class _HtmlRebuild(HTMLParser):
    ALLOWED = {"table", "thead", "tbody", "tr", "th", "td", "code", "b", "i", "span", "p", "br"}
    VOID = {"br"}
    DROP = {"script", "style"}
    TRANSPARENT = {"div"}

    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.out, self.stack, self.skip, self.bad = [], [], 0, False

    def handle_starttag(self, tag, attrs):
        if self.skip or tag in self.DROP:
            self.skip += tag in self.DROP
            return
        if tag in self.TRANSPARENT:
            return
        if tag not in self.ALLOWED:
            self.bad = True
            return
        extra = ""
        for k, v in attrs:
            if k in ("colspan", "rowspan") and tag in ("th", "td") and (v or "").strip().isdigit():
                extra += ' %s="%d"' % (k, min(32, max(1, int(v))))
        self.out.append("<%s%s>" % (tag, extra))
        if tag not in self.VOID:
            self.stack.append(tag)

    def handle_endtag(self, tag):
        if tag in self.DROP and self.skip:
            self.skip -= 1
            return
        if self.skip or tag in self.TRANSPARENT or tag not in self.ALLOWED or tag in self.VOID:
            return
        if tag in self.stack:
            while self.stack:
                t = self.stack.pop()
                self.out.append("</%s>" % t)
                if t == tag:
                    break

    def handle_data(self, data):
        if not self.skip:
            self.out.append(esc(data))

    def result(self):
        return "".join(self.out) + "".join("</%s>" % t for t in reversed(self.stack))


def rebuild_html(text):
    p = _HtmlRebuild()
    try:
        p.feed(text)
        p.close()
    except Exception:
        p.bad = True
    if p.bad:
        return ('<details class="nb-html-src"><summary>HTML output (escaped source)</summary><pre>%s</pre></details>'
                % esc(text))
    return '<div class="table-scroll nb-html">%s</div>' % p.result()


# ===================================================================================== offline math (H16)
class MathUnsupported(Exception):
    pass


SYMBOLS = {
    "alpha": "α", "beta": "β", "gamma": "γ", "delta": "δ", "epsilon": "ϵ", "varepsilon": "ε", "zeta": "ζ",
    "eta": "η", "theta": "θ", "vartheta": "ϑ", "iota": "ι", "kappa": "κ", "lambda": "λ", "mu": "μ", "nu": "ν",
    "xi": "ξ", "pi": "π", "varpi": "ϖ", "rho": "ρ", "varrho": "ϱ", "sigma": "σ", "varsigma": "ς", "tau": "τ",
    "upsilon": "υ", "phi": "ϕ", "varphi": "φ", "chi": "χ", "psi": "ψ", "omega": "ω", "Gamma": "Γ", "Delta": "Δ",
    "Theta": "Θ", "Lambda": "Λ", "Xi": "Ξ", "Pi": "Π", "Sigma": "Σ", "Upsilon": "Υ", "Phi": "Φ", "Psi": "Ψ",
    "Omega": "Ω",
    "infty": "∞", "partial": "∂", "nabla": "∇", "hbar": "ħ", "ell": "ℓ", "emptyset": "∅", "varnothing": "∅",
    "forall": "∀", "exists": "∃", "neg": "¬", "lnot": "¬", "angle": "∠", "prime": "′", "top": "⊤", "bot": "⊥",
    "Re": "ℜ", "Im": "ℑ", "aleph": "ℵ", "checkmark": "✓", "dagger": "†", "ddagger": "‡", "star": "⋆",
    "ast": "∗", "bullet": "•", "circ": "∘", "diamond": "⋄", "triangle": "△", "square": "□",
    "langle": "⟨", "rangle": "⟩", "lvert": "|", "rvert": "|", "vert": "|", "lVert": "‖", "rVert": "‖",
    "Vert": "‖", "lfloor": "⌊", "rfloor": "⌋", "lceil": "⌈", "rceil": "⌉", "lbrace": "{", "rbrace": "}",
    "dots": "…", "ldots": "…", "cdots": "⋯", "vdots": "⋮", "ddots": "⋱",
    "sum": "∑", "prod": "∏", "coprod": "∐", "int": "∫", "iint": "∬", "oint": "∮", "bigotimes": "⨂",
    "bigoplus": "⨁", "bigcup": "⋃", "bigcap": "⋂", "bigvee": "⋁", "bigwedge": "⋀",
}
RELATIONS = {
    "le": "≤", "leq": "≤", "ge": "≥", "geq": "≥", "neq": "≠", "ne": "≠", "approx": "≈", "sim": "∼",
    "simeq": "≃", "cong": "≅", "equiv": "≡", "propto": "∝", "ll": "≪", "gg": "≫", "in": "∈", "notin": "∉",
    "ni": "∋", "subset": "⊂", "subseteq": "⊆", "supset": "⊃", "supseteq": "⊇", "succeq": "⪰", "preceq": "⪯",
    "succ": "≻", "prec": "≺", "perp": "⊥", "mid": "∣", "parallel": "∥", "to": "→", "rightarrow": "→",
    "leftarrow": "←", "gets": "←", "Rightarrow": "⇒", "Leftarrow": "⇐", "leftrightarrow": "↔",
    "Leftrightarrow": "⇔", "implies": "⟹", "iff": "⟺", "mapsto": "↦", "longrightarrow": "⟶",
    "longmapsto": "⟼", "uparrow": "↑", "downarrow": "↓", "coloneqq": "≔", "doteq": "≐",
}
BINARY = {"pm": "±", "mp": "∓", "times": "×", "cdot": "·", "div": "÷", "otimes": "⊗", "oplus": "⊕",
          "cup": "∪", "cap": "∩", "setminus": "∖", "wedge": "∧", "land": "∧", "vee": "∨", "lor": "∨",
          "sqcup": "⊔", "sqcap": "⊓", "odot": "⊙", "ominus": "⊖", "bmod": "mod"}
FUNCTIONS = {"sin", "cos", "tan", "cot", "sec", "csc", "arcsin", "arccos", "arctan", "sinh", "cosh", "tanh",
             "exp", "log", "ln", "lg", "max", "min", "det", "tr", "Tr", "arg", "sup", "inf", "lim", "liminf",
             "limsup", "Pr", "dim", "ker", "deg", "gcd", "rank", "diag", "sgn", "argmin", "argmax"}
NOOPS = {"left", "right", "big", "Big", "bigg", "Bigg", "bigl", "bigr", "Bigl", "Bigr", "biggl", "biggr",
         "Biggl", "Biggr", "middle", "displaystyle", "textstyle", "scriptstyle", "limits", "nolimits"}
SPACES = {",": "\u2009", ":": "\u205f", ";": "\u2004", "!": "", " ": " ", "quad": "\u2003",
          "qquad": "\u2003\u2003", "enspace": "\u2002", "thinspace": "\u2009"}
ESCAPES = {"{": "{", "}": "}", "|": "‖", "%": "%", "$": "$", "#": "#", "_": "_", "&": "&"}
ACCENTS = {"hat": "\u0302", "widehat": "\u0302", "tilde": "\u0303", "widetilde": "\u0303", "bar": "\u0304",
           "overline": "\u0305", "vec": "\u20d7", "dot": "\u0307", "ddot": "\u0308", "check": "\u030c"}
TEXT_CMDS = {"text": "m-tx", "textrm": "m-tx", "mbox": "m-tx", "textit": "m-it", "textbf": "m-bf",
             "texttt": "m-tt", "textsf": "m-tx", "operatorname": "mfn"}
FONT_CMDS = {"mathrm": "m-rm", "mathit": "m-it", "mathbf": "m-bf", "boldsymbol": "m-bf", "bm": "m-bf",
             "mathsf": "m-rm", "mathtt": "m-tt", "mathnormal": "m-it"}
_CAL_EXC = {"B": "ℬ", "E": "ℰ", "F": "ℱ", "H": "ℋ", "I": "ℐ", "L": "ℒ", "M": "ℳ", "R": "ℛ"}
_BB_EXC = {"C": "ℂ", "H": "ℍ", "N": "ℕ", "P": "ℙ", "Q": "ℚ", "R": "ℝ", "Z": "ℤ"}
_MATH_TOKEN = re.compile(r"\\[A-Za-z]+|\\.|\s+|.", re.S)


def _cal(ch):
    if ch in _CAL_EXC:
        return _CAL_EXC[ch]
    if "A" <= ch <= "Z":
        return chr(0x1D49C + ord(ch) - 65)
    raise MathUnsupported("mathcal " + ch)


def _bb(ch):
    if ch in _BB_EXC:
        return _BB_EXC[ch]
    if "A" <= ch <= "Z":
        return chr(0x1D538 + ord(ch) - 65)
    if "a" <= ch <= "z":
        return chr(0x1D552 + ord(ch) - 97)
    if "0" <= ch <= "9":
        return chr(0x1D7D8 + ord(ch) - 48)
    raise MathUnsupported("mathbb " + ch)


class _Math:
    """Recursive-descent renderer. Atoms are (html, kind): kind 'w' (letters/digits, merge with neighbours),
    'o' (operator / relation), 'x' (anything else). A \\frac side with more than one atom is parenthesised."""

    def __init__(self, tex, display):
        self.t = _MATH_TOKEN.findall(tex)
        self.i = 0
        self.display = display

    def peek(self):
        while self.i < len(self.t) and self.t[self.i].isspace():
            self.i += 1
        return self.t[self.i] if self.i < len(self.t) else None

    def take(self):
        tok = self.peek()
        self.i += 1
        return tok

    def seq(self, closer=None):
        atoms = []
        while True:
            tok = self.peek()
            if tok is None:
                if closer:
                    raise MathUnsupported("unbalanced braces")
                return atoms
            if tok == "}":
                if closer == "}":
                    self.i += 1
                    return atoms
                raise MathUnsupported("stray }")
            if tok in ("^", "_"):
                self.i += 1
                arg = self.arg()
                tag = "sup" if tok == "^" else "sub"
                base = atoms.pop() if atoms else ("", "x")
                if base[1] == "f":
                    base = ("(%s)" % base[0], "x")
                atoms.append((base[0] + "<%s>%s</%s>" % (tag, _join(arg), tag), "x"))
                continue
            a = self.atom(bool(atoms))
            if a is None:
                continue
            if a[1] == "w" and atoms and atoms[-1][1] == "w":
                atoms[-1] = (atoms[-1][0] + a[0], "w")
                continue
            # a fraction touching a non-operator neighbour is parenthesised: (1/√2)(a + b), never 1/√2(a + b)
            if atoms and atoms[-1][1] == "f" and a[1] != "o":
                atoms[-1] = ("(%s)" % atoms[-1][0], "x")
            if a[1] == "f" and atoms and atoms[-1][1] != "o":
                a = ("(%s)" % a[0], "x")
            atoms.append(a)

    def group(self):
        if self.peek() != "{":
            raise MathUnsupported("expected {")
        self.i += 1
        return self.seq("}")

    def arg(self):
        tok = self.peek()
        if tok is None:
            raise MathUnsupported("missing argument")
        if tok == "{":
            return self.group()
        a = self.atom(False)
        return [a] if a is not None else []

    def raw_group(self):
        if self.peek() != "{":
            raise MathUnsupported("expected {")
        self.i += 1
        depth, out = 1, []
        while self.i < len(self.t):
            tok = self.t[self.i]
            self.i += 1
            if tok == "{":
                depth += 1
            elif tok == "}":
                depth -= 1
                if depth == 0:
                    return "".join(out)
            out.append(tok)
        raise MathUnsupported("unbalanced braces")

    def atom(self, has_prev):
        tok = self.take()
        if tok == "{":
            self.i -= 1
            inner = self.group()
            return (_join(inner), "x") if len(inner) != 1 else inner[0]
        if tok == "&":
            raise MathUnsupported("alignment &")
        if tok == "~":
            return ("\u00a0", "x")
        if tok.startswith("\\"):
            return self.command(tok[1:], has_prev)
        if tok == "=":
            return (" = ", "o")
        if tok in "+":
            return (" + " if has_prev else "+", "o")
        if tok == "-":
            return (" − " if has_prev else "−", "o")
        if tok == ",":
            return (", ", "o")
        if tok == "'":
            return ("′", "x")
        if tok.isalnum() or tok == ".":
            return (esc(tok), "w")
        return (esc(tok), "x")

    def command(self, name, has_prev):
        if name in SPACES:
            return (SPACES[name], "x") if SPACES[name] else None
        if len(name) == 1 and not name.isalpha():
            if name == "\\":
                if self.display:
                    return ("<br>", "x")
                raise MathUnsupported("line break in inline math")
            if name in ESCAPES:
                return (esc(ESCAPES[name]), "x")
            raise MathUnsupported("\\" + name)
        if name in SYMBOLS:
            return (SYMBOLS[name], "x")
        if name in RELATIONS:
            return (" %s " % RELATIONS[name], "o")
        if name in BINARY:
            return (" %s " % BINARY[name], "o")
        if name in FUNCTIONS:
            return ('<span class="mfn">%s</span>' % name, "x")
        if name in NOOPS:
            if name in ("left", "right", "middle") and self.peek() == ".":
                self.i += 1
            return None
        if name in ("frac", "dfrac", "tfrac"):
            num, den = self.arg(), self.arg()
            return (_side(num) + "/" + _side(den), "f")
        if name == "sqrt":
            idx = ""
            if self.peek() == "[":
                self.i += 1
                parts = []
                while self.peek() not in (None, "]"):
                    parts.append(self.atom(bool(parts)))
                if self.take() != "]":
                    raise MathUnsupported("sqrt index")
                idx = "<sup>%s</sup>" % _join([p for p in parts if p])
            body = self.arg()
            return (idx + "√" + (_side(body) if len(body) > 1 else _join(body)), "x")
        if name == "binom":
            n, k = self.arg(), self.arg()
            return ("C(%s, %s)" % (_join(n), _join(k)), "x")
        if name == "ket":
            return ("|%s⟩" % _join(self.arg()), "x")
        if name == "bra":
            return ("⟨%s|" % _join(self.arg()), "x")
        if name in ACCENTS:
            body = _join(self.arg())
            plain = html.unescape(re.sub(r"<[^>]+>", "", body))
            if "<" not in body and len(plain) == 1:
                return (esc(plain) + ACCENTS[name], "x")
            if name in ("bar", "overline"):
                return ('<span class="m-ovl">%s</span>' % body, "x")
            raise MathUnsupported("multi-character \\" + name)
        if name in TEXT_CMDS:
            raw = self.raw_group()
            if "\\" in raw or "$" in raw:
                raise MathUnsupported("macro inside \\" + name)
            return ('<span class="%s">%s</span>' % (TEXT_CMDS[name], esc(raw)), "x")
        if name in FONT_CMDS:
            return ('<span class="%s">%s</span>' % (FONT_CMDS[name], _join(self.arg())), "x")
        if name == "mathcal":
            return ("".join(_cal(c) for c in self.raw_group().strip()), "x")
        if name == "mathbb":
            return ("".join(_bb(c) for c in self.raw_group().strip()), "x")
        if name == "not":
            nxt = self.take()
            if nxt == "=":
                return (" ≠ ", "o")
            if nxt == "\\in":
                return (" ∉ ", "o")
            raise MathUnsupported("\\not")
        raise MathUnsupported("\\" + name)


def _join(atoms):
    return "".join(a[0] for a in atoms if a)


def _side(atoms):
    s = _join(atoms).strip()
    return "(%s)" % s if len([a for a in atoms if a]) > 1 else s


def render_math(tex, display=False):
    """Render one TeX expression to HTML, or the whole expression as escaped raw TeX (never partially)."""
    raw = tex.strip()
    try:
        if "\\begin" in raw or "\\end" in raw:
            raise MathUnsupported("environment")
        body = _join(_Math(raw, display).seq()).strip()
        if not body:
            raise MathUnsupported("empty")
    except (MathUnsupported, RecursionError):
        mark = "$$" if display else "$"
        code = '<code class="math-raw">%s</code>' % esc(mark + raw + mark)
        return '<div class="math-display math-fallback">%s</div>' % code if display else code
    if display:
        return '<div class="math-display" title="%s">%s</div>' % (esc(raw), body)
    return '<span class="math-inline" title="%s">%s</span>' % (esc(raw), body)


def math_supported(tex):
    return "math-raw" not in render_math(tex)


# ============================================================================================ highlighter
PY_KW = set("False None True and as assert async await break class continue def del elif else except finally "
            "for from global if import in is lambda nonlocal not or pass raise return try while with yield".split())
C_KW = set("auto break case char const continue default do double else enum extern float for goto if inline int "
           "long register restrict return short signed sizeof static struct switch typedef union unsigned void "
           "volatile while bool true false nullptr class namespace template typename public private protected "
           "virtual override constexpr std size_t uint32_t uint64_t int32_t int64_t".split())
SH_KW = set("if then else elif fi for in do done while case esac function export source set unset local "
            "return echo cd make python3 pip sudo module".split())
_TOK = {
    "py": re.compile(r'(?P<com>#[^\n]*)|(?P<str>[rRbBuUfF]{0,2}(?:"""[\s\S]*?"""|\'\'\'[\s\S]*?\'\'\'|"(?:\\.|[^"\\\n])*"|'
                     r"'(?:\\.|[^'\\\n])*'))|(?P<num>\b\d+(?:\.\d*)?(?:[eE][+-]?\d+)?j?\b)|(?P<id>[A-Za-z_]\w*)"),
    "c": re.compile(r'(?P<com>//[^\n]*|/\*[\s\S]*?\*/)|(?P<str>"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\')|'
                    r"(?P<num>\b\d+(?:\.\d*)?(?:[eE][+-]?\d+)?[uUlLfF]*\b)|(?P<id>[A-Za-z_]\w*)|(?P<pp>^\s*#\w+)", re.M),
    "sh": re.compile(r'(?P<com>(?<![\w$])#[^\n]*)|(?P<str>"(?:\\.|[^"\\])*"|\'[^\']*\')|(?P<num>\b\d+\b)|(?P<id>[A-Za-z_][\w-]*)'),
    "json": re.compile(r'(?P<str>"(?:\\.|[^"\\\n])*")|(?P<num>-?\b\d+(?:\.\d*)?(?:[eE][+-]?\d+)?\b)|(?P<id>true|false|null)'),
}
_LANG = {"python": "py", "py": "py", "python3": "py", "ipython": "py", "ipython3": "py", "c": "c", "cpp": "c",
         "c++": "c", "h": "c", "cuda": "c", "cu": "c", "sh": "sh", "bash": "sh", "shell": "sh", "zsh": "sh",
         "console": "sh", "json": "json", "jsonc": "json"}
_KW = {"py": PY_KW, "c": C_KW, "sh": SH_KW, "json": {"true", "false", "null"}}


def highlight(code, lang):
    key = _LANG.get((lang or "").lower())
    if not key:
        return esc(code)
    out, pos = [], 0
    for m in _TOK[key].finditer(code):
        out.append(esc(code[pos:m.start()]))
        kind, text = m.lastgroup, m.group(0)
        if kind == "id":
            out.append('<span class="tok-kw">%s</span>' % esc(text) if text in _KW[key] else esc(text))
        elif kind == "pp":
            out.append('<span class="tok-kw">%s</span>' % esc(text))
        else:
            out.append('<span class="tok-%s">%s</span>' % (kind, esc(text)))
        pos = m.end()
    out.append(esc(code[pos:]))
    return "".join(out)


def code_block(code, lang):
    label = esc(lang or "text")
    return ('<div class="code-wrap"><div class="code-head"><span class="code-lang">%s</span></div>'
            '<pre class="code" data-lang="%s"><code>%s</code></pre></div>' % (label, label, highlight(code, lang)))


# ================================================================================ Mermaid flowcharts (H4)
_MERMAID_HEAD = re.compile(r"^\s*(flowchart|graph)\s+(LR|RL|TD|TB|BT)\s*;?\s*$", re.I)
_MERMAID_SKIP = re.compile(r"^\s*(click|style|classDef|class|linkStyle|subgraph|end|direction)\b|^\s*%%", re.I)
_NODE_ID = re.compile(r"[A-Za-z0-9_][A-Za-z0-9_\-]*")
_SHAPES = (("((", "))"), ("([", "])"), ("[[", "]]"), ("[(", ")]"), ("{{", "}}"), ("[", "]"), ("(", ")"),
           ("{", "}"), (">", "]"))
_EDGE = re.compile(r"\s*(?:"
                   r"(?P<l1><?(?:-{2,}|={2,}|-\.+-)(?:>|o|x)?)\s*\|(?P<t1>[^|]*)\||"
                   r"(?:--|==|-\.)\s*\"(?P<t2>[^\"]*)\"\s*(?P<l2>-{2,}>|={2,}>|\.-+>|-{2,}-?)|"
                   r"(?:--|==|-\.)\s+(?P<t3>[^\"\-=.>|][^>|]*?)\s+(?P<l3>-{2,}>|={2,}>|\.-+>)|"
                   r"(?P<l4><?(?:-{2,}|={2,}|-\.+-)(?:>|o|x)?))\s*")


class MermaidUnsupported(Exception):
    pass


def _mermaid_label(text):
    t = text.strip()
    if len(t) >= 2 and t[0] == t[-1] == '"':
        t = t[1:-1]
    t = re.sub(r"<br\s*/?>", "\n", t, flags=re.I).replace("#quot;", '"').replace("#amp;", "&")
    return t


def parse_mermaid(src):
    """flowchart/graph LR|TD -> (direction, {id: label}, [(a, b, label)]). Raises MermaidUnsupported."""
    lines = [l for l in src.replace("\r", "").split("\n")]
    while lines and not lines[0].strip():
        lines.pop(0)
    if not lines:
        raise MermaidUnsupported("empty")
    head = _MERMAID_HEAD.match(lines[0])
    if not head:
        raise MermaidUnsupported("only flowchart/graph LR|TD are drawn")
    direction = "LR" if head.group(2).upper() in ("LR", "RL") else "TD"
    nodes, edges = {}, []

    def node(s, pos):
        ids = []
        while True:
            m = _NODE_ID.match(s, pos)
            if not m:
                raise MermaidUnsupported("expected a node at %r" % s[pos:pos + 20])
            nid, pos = m.group(0), m.end()
            for o, c in _SHAPES:
                if s.startswith(o, pos):
                    q = pos + len(o)
                    if s.startswith('"', q):
                        endq = s.find('"', q + 1)
                        if endq < 0:
                            raise MermaidUnsupported("unterminated label")
                        label, q = s[q + 1:endq], endq + 1
                        if not s.startswith(c, q):
                            raise MermaidUnsupported("bad shape close")
                        pos = q + len(c)
                    else:
                        endc = s.find(c, q)
                        if endc < 0:
                            raise MermaidUnsupported("bad shape close")
                        label, pos = s[q:endc], endc + len(c)
                    nodes[nid] = _mermaid_label(label)
                    break
            nodes.setdefault(nid, nid)
            if s.startswith(":::", pos):
                m2 = _NODE_ID.match(s, pos + 3)
                pos = m2.end() if m2 else pos + 3
            ids.append(nid)
            m3 = re.compile(r"\s*&\s*").match(s, pos)
            if m3 and m3.end() > pos and s[pos:m3.end()].strip() == "&":
                pos = m3.end()
                continue
            return ids, pos

    for raw in lines[1:]:
        for stmt in raw.split(";"):
            s = stmt.strip()
            if not s or _MERMAID_SKIP.match(s):
                continue
            left, pos = node(s, 0)
            while True:
                while pos < len(s) and s[pos] == " ":
                    pos += 1
                if pos >= len(s):
                    break
                m = _EDGE.match(s, pos)
                if not m or m.end() == pos:
                    raise MermaidUnsupported("cannot read edge in %r" % s[:40])
                label = _mermaid_label(m.group("t1") or m.group("t2") or m.group("t3") or "")
                right, pos = node(s, m.end())
                for a in left:
                    for b in right:
                        edges.append((a, b, label))
                left = right
    if not nodes:
        raise MermaidUnsupported("no nodes")
    return direction, nodes, edges


def layout_mermaid(direction, nodes, edges):
    order = list(nodes)
    idx = {n: i for i, n in enumerate(order)}
    succ = {n: [] for n in order}
    for a, b, _ in edges:
        succ[a].append(b)
    # drop back edges (cycles) found by DFS in first-appearance order, then longest-path layering
    state, dag = {}, {n: [] for n in order}
    for start in order:
        if start in state:
            continue
        stack = [(start, iter(succ[start]))]
        state[start] = 1
        while stack:
            u, it = stack[-1]
            nxt = next(it, None)
            if nxt is None:
                state[u] = 2
                stack.pop()
                continue
            if state.get(nxt) == 1:
                continue
            dag[u].append(nxt)
            if nxt not in state:
                state[nxt] = 1
                stack.append((nxt, iter(succ[nxt])))
    indeg = {n: 0 for n in order}
    for u in order:
        for v in dag[u]:
            indeg[v] += 1
    layer = {n: 0 for n in order}
    queue = [n for n in order if indeg[n] == 0]
    while queue:
        u = queue.pop(0)
        for v in dag[u]:
            layer[v] = max(layer[v], layer[u] + 1)
            indeg[v] -= 1
            if indeg[v] == 0:
                queue.append(v)
    layers = {}
    for n in order:
        layers.setdefault(layer[n], []).append(n)
    preds = {n: [] for n in order}
    for u in order:
        for v in dag[u]:
            preds[v].append(u)
    pos = {}
    for li in sorted(layers):
        row = layers[li]
        if li:
            row.sort(key=lambda n: (sum(pos[p] for p in preds[n]) / len(preds[n]) if preds[n] else idx[n], idx[n]))
        for k, n in enumerate(row):
            pos[n] = k

    def wrap(label):
        out = []
        for part in label.split("\n"):
            words, cur = part.split(), ""
            for w in words:
                if cur and len(cur) + 1 + len(w) > 30:
                    out.append(cur)
                    cur = w
                else:
                    cur = (cur + " " + w).strip()
            out.append(cur)
        return out or [""]

    boxes = {}
    for n in order:
        ls = wrap(nodes[n])
        boxes[n] = (ls, max(60.0, 7.0 * max(len(l) for l in ls) + 20.0), 17.0 * len(ls) + 14.0)
    gap_major, gap_minor, pad = 56.0, 18.0, 12.0
    coords, cursor = {}, pad
    extents = []
    for li in sorted(layers):
        row = layers[li]
        major = max((boxes[n][1] if direction == "LR" else boxes[n][2]) for n in row)
        minor = pad
        for n in row:
            w, h = boxes[n][1], boxes[n][2]
            if direction == "LR":
                coords[n] = (cursor + (major - w) / 2, minor, w, h)
                minor += h + gap_minor
            else:
                coords[n] = (minor, cursor + (major - h) / 2, w, h)
                minor += w + gap_minor
        extents.append(minor)
        cursor += major + gap_major
    total_minor = max(extents) + pad - gap_minor
    total_major = cursor - gap_major + pad
    width, height = (total_major, total_minor) if direction == "LR" else (total_minor, total_major)
    return coords, boxes, width, height


def mermaid_svg(src):
    direction, nodes, edges = parse_mermaid(src)
    coords, boxes, width, height = layout_mermaid(direction, nodes, edges)
    E = lambda tag, **a: ET.Element("{%s}%s" % (SVG_NS, tag), {k.replace("_", "-"): str(v) for k, v in a.items()})
    f = lambda v: "%.1f" % v
    svg = E("svg", width=f(width), height=f(height), viewBox="0 0 %s %s" % (f(width), f(height)),
            font_family="ui-monospace, Menlo, Consolas, monospace", font_size="12")
    svg.set("role", "img")
    defs = ET.SubElement(svg, "{%s}defs" % SVG_NS)
    marker = ET.SubElement(defs, "{%s}marker" % SVG_NS, {"id": "hyqarrow", "viewBox": "0 0 10 10", "refX": "9",
                                                         "refY": "5", "markerWidth": "7", "markerHeight": "7",
                                                         "orient": "auto"})
    ET.SubElement(marker, "{%s}path" % SVG_NS, {"d": "M0,0 L10,5 L0,10 z", "fill": "#0F6B6E"})
    svg.append(E("rect", x="0", y="0", width=f(width), height=f(height), rx="10", fill="#FFFDF8"))
    g_edges = ET.SubElement(svg, "{%s}g" % SVG_NS)
    labels = []
    for a, b, label in edges:
        ax, ay, aw, ah = coords[a]
        bx, by, bw, bh = coords[b]
        if direction == "LR":
            x1, y1, x2, y2 = ax + aw, ay + ah / 2, bx, by + bh / 2
            mid = (x1 + x2) / 2
            d = "M%s,%s C%s,%s %s,%s %s,%s" % (f(x1), f(y1), f(mid), f(y1), f(mid), f(y2), f(x2), f(y2))
        else:
            x1, y1, x2, y2 = ax + aw / 2, ay + ah, bx + bw / 2, by
            mid = (y1 + y2) / 2
            d = "M%s,%s C%s,%s %s,%s %s,%s" % (f(x1), f(y1), f(x1), f(mid), f(x2), f(mid), f(x2), f(y2))
        g_edges.append(E("path", d=d, fill="none", stroke="#0F6B6E", stroke_width="1.4", marker_end="url(#hyqarrow)"))
        if label:
            labels.append(((x1 + x2) / 2, (y1 + y2) / 2, label))
    g_nodes = ET.SubElement(svg, "{%s}g" % SVG_NS)
    for n in nodes:
        x, y, w, h = coords[n]
        g_nodes.append(E("rect", x=f(x), y=f(y), width=f(w), height=f(h), rx="7", fill="#FFFFFF",
                         stroke="#0F6B6E", stroke_width="1.4"))
        lines = boxes[n][0]
        for k, line in enumerate(lines):
            t = E("text", x=f(x + w / 2), y=f(y + 7 + 17 * k + 12.5), text_anchor="middle", fill="#1C2229")
            t.text = line
            g_nodes.append(t)
    for x, y, label in labels:
        short = label.split("\n")[0][:40]
        w = 6.4 * len(short) + 8
        g_nodes.append(E("rect", x=f(x - w / 2), y=f(y - 9), width=f(w), height="16", rx="4", fill="#F3EFEA"))
        t = E("text", x=f(x), y=f(y + 3.5), text_anchor="middle", fill="#525E6B", font_size="10")
        t.text = short
        g_nodes.append(t)
    return ET.tostring(svg, encoding="utf-8")


def mermaid_block(src):
    source = ('<details class="mermaid-src"><summary>View Mermaid source</summary><pre>%s</pre></details>'
              % esc(src))
    try:
        img = svg_img(mermaid_svg(src), "mermaid-img", "Diagram")
        return '<figure class="mermaid">%s%s</figure>' % (img, source)
    except (MermaidUnsupported, PortalSecurityError, KeyError, ValueError) as e:
        return ('<figure class="mermaid mermaid-card"><figcaption>Diagram source (%s; open on GitHub for the '
                'drawn version)</figcaption><pre>%s</pre></figure>' % (esc(str(e)[:80]), esc(src)))


# ================================================================================== Markdown (GFM subset)
_FM = re.compile(r"\A---[ \t]*\n(.*?)\n---[ \t]*(?:\n|\Z)", re.S)
_FENCE = re.compile(r"^(\s*)(`{3,}|~{3,})\s*([^`\s]*)[^`]*$")
_HEADING = re.compile(r"^(#{1,6})[ \t]+(.*?)[ \t]*#*[ \t]*$")
_HR = re.compile(r"^(?:(?:\*[ \t]*){3,}|(?:-[ \t]*){3,}|(?:_[ \t]*){3,})$")
_LIST = re.compile(r"^(\s*)([-*+]|\d{1,9}[.)])[ \t]+(.*)$")
_TABLE_SEP = re.compile(r"^\|?\s*:?-{1,}:?\s*(\|\s*:?-{1,}:?\s*)*\|?\s*$")
_ALERT = re.compile(r"^\[!(NOTE|TIP|IMPORTANT|WARNING|CAUTION)\]\s*$", re.I)
_INLINE_TAG = re.compile(r"</?(br|sub|sup|kbd)\s*/?>", re.I)
_CODESPAN = re.compile(r"(`+)(.+?)(?<!`)\1(?!`)", re.S)
_DISPLAY_INLINE = re.compile(r"(?<!\\)\$\$(.+?)(?<!\\)\$\$", re.S)
_INLINE_MATH = re.compile(r"(?<![\\$\w])\$(?![\s$])((?:\\.|[^$\\\n])+?)(?<![\s\\])\$(?![$\w])")
_BACKSLASH = re.compile(r"\\([\\`*_{}\[\]()#+\-.!|$<>~])")
_URLPART = r'(<[^>]*>|(?:[^()\s]|\([^()\s]*\))+)'
_IMAGE = re.compile(r'!\[([^\]]*)\]\(\s*' + _URLPART + r'(?:\s+"[^"]*")?\s*\)')
_LINK = re.compile(r'\[((?:[^\[\]]|\[[^\[\]]*\])*)\]\(\s*' + _URLPART + r'(?:\s+"[^"]*")?\s*\)')
_AUTOLINK = re.compile(r"<(https?://[^>\s]+)>")


def parse_front_matter(text):
    """Flat YAML subset -> (dict, body, ok). Values: quoted strings, [a, b] lists, scalars."""
    m = _FM.match(text)
    if not m:
        return {}, text, True
    meta, ok = {}, True
    for line in m.group(1).split("\n"):
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        if line[0] in " \t-":
            continue  # nested / list continuation lines are tolerated and ignored
        if ":" not in line:
            ok = False
            continue
        k, v = line.split(":", 1)
        k, v = k.strip(), v.strip()
        if not re.match(r"^[A-Za-z_][\w\-]*$", k):
            ok = False
            continue
        if v.startswith('"'):
            try:
                v = json.loads(v)
            except ValueError:
                ok = False
        elif v.startswith("'") and v.endswith("'") and len(v) > 1:
            v = v[1:-1]
        elif v.startswith("[") and v.endswith("]"):
            v = [x.strip().strip("'\"") for x in v[1:-1].split(",") if x.strip()]
        else:
            v = re.split(r"\s+#", v, maxsplit=1)[0]
        meta[k] = v
    return meta, text[m.end():], ok


def github_slug(text):
    s = text.strip().lower()
    s = re.sub(r"[^\w\- ]", "", s, flags=re.U)
    return s.replace(" ", "-")


class RenderContext:
    """Per-page state: where the source lives, the page map for link rewriting, headings and warnings."""

    def __init__(self, src_rel, out_rel, pages, root):
        self.src_rel, self.out_rel, self.pages, self.root = src_rel, out_rel, pages, Path(root)
        self.headings, self.slugs, self.warnings, self.assets, self.links = [], {}, [], set(), []

    def warn(self, msg):
        self.warnings.append("%s: %s" % (self.src_rel, msg))

    def slug(self, plain):
        base = github_slug(plain) or "section"
        n = self.slugs.get(base, 0)
        self.slugs[base] = n + 1
        return base if n == 0 else "%s-%d" % (base, n)

    def rel(self, target_out):
        return posixpath.relpath(target_out, posixpath.dirname(self.out_rel) or ".")

    def resolve(self, raw, image=False):
        """-> ('href', url) | ('repo', path) | ('blocked', raw)."""
        if raw.startswith("<") and raw.endswith(">"):
            raw = raw[1:-1]
        kind = url_kind(raw, image)
        if kind is None:
            self.warn("blocked unsafe URL %r" % raw[:80])
            return ("blocked", raw)
        url = html.unescape(raw).strip()
        if kind in ("external", "anchor"):
            return ("href", url)
        path, _, frag = url.partition("#")
        path = urllib.parse.unquote(path.split("?")[0])
        tgt = posixpath.normpath(posixpath.join(posixpath.dirname(self.src_rel), path)) if path else self.src_rel
        if tgt.startswith("../") or tgt == ".." or not inside_root(self.root, tgt):
            if image:
                self.warn("image outside the workspace refused: %r" % raw[:80])
                return ("blocked", raw)
            return ("repo", path)
        if tgt in self.pages and not image:
            self.links.append(tgt)
            return ("href", self.rel(self.pages[tgt]) + ("#" + frag if frag else ""))
        ext = posixpath.splitext(tgt)[1].lower()
        if ext in IMG_EXT and (self.root / tgt).is_file():
            self.assets.add(tgt)
            return ("href", self.rel("pages/" + tgt))
        if image:
            self.warn("image not found or not an allowed type: %r" % raw[:80])
            return ("blocked", raw)
        return ("repo", tgt)


def render_inline(text, ctx, _ph=None):
    """Inline markdown -> HTML. Nested calls (link labels) share the caller's placeholder table (_ph), so a
    label holding `code` or $math$ keeps its tokens; placeholders are expanded once, at the top level (F3)."""
    top = _ph is None
    ph = [] if top else _ph

    def keep(s):
        ph.append(s)
        return "\x00%d\x00" % (len(ph) - 1)

    if top:
        text = text.replace("\x00", "")
    text = _CODESPAN.sub(lambda m: keep("<code>%s</code>" % esc(m.group(2).strip() if m.group(2).strip() else m.group(2))), text)
    text = _DISPLAY_INLINE.sub(lambda m: keep(render_math(m.group(1), display=False)), text)
    text = _INLINE_MATH.sub(lambda m: keep(render_math(m.group(1))), text)
    text = _BACKSLASH.sub(lambda m: keep(esc(m.group(1))), text)
    text = _INLINE_TAG.sub(lambda m: keep("<%s%s>" % ("/" if m.group(0)[1] == "/" else "", m.group(1).lower())), text)

    def image(m):
        kind, val = ctx.resolve(m.group(2), image=True)
        if kind != "href":
            return keep('<span class="blocked-img">[image: %s]</span>' % esc(m.group(1)))
        return keep('<img class="md-img" src="%s" alt="%s" loading="lazy">' % (esc(val), esc(m.group(1))))

    text = _IMAGE.sub(image, text)

    def link(m):
        inner = render_inline(m.group(1), ctx, ph)
        kind, val = ctx.resolve(m.group(2))
        if kind == "href":
            ext = ' rel="noopener noreferrer"' if url_kind(val) == "external" else ""
            return keep('<a href="%s"%s>%s</a>' % (esc(val), ext, inner))
        if kind == "repo":
            return keep('<span class="repo-link" title="Repository path: %s">%s <code class="repo-path">%s</code></span>'
                        % (esc(val), inner, esc(val)))
        return keep('<span class="blocked-link">%s</span>' % inner)

    text = _LINK.sub(link, text)
    text = _AUTOLINK.sub(lambda m: keep('<a href="%s" rel="noopener noreferrer">%s</a>' % (esc(m.group(1)), esc(m.group(1))))
                         if url_kind(m.group(1)) == "external" else keep(esc(m.group(0))), text)
    text = esc(text)
    text = re.sub(r"\*\*(?=\S)(.+?)(?<=\S)\*\*", r"<strong>\1</strong>", text)
    text = re.sub(r"(?<![\w])__(?=\S)(.+?)(?<=\S)__(?![\w])", r"<strong>\1</strong>", text)
    text = re.sub(r"(?<![\*\w])\*(?=[^\s*])(.+?)(?<=[^\s*])\*(?![\*\w])", r"<em>\1</em>", text)
    text = re.sub(r"(?<![\w])_(?=[^\s_])(.+?)(?<=[^\s_])_(?![\w])", r"<em>\1</em>", text)
    text = re.sub(r"~~(?=\S)(.+?)(?<=\S)~~", r"<del>\1</del>", text)
    if not top:
        return text
    for _ in range(16):  # placeholders nest (a link label holding code); each pass expands one level
        new = re.sub(r"\x00(\d+)\x00", lambda m: ph[int(m.group(1))], text)
        if new == text:
            break
        text = new
    return text


def plain_text(html_fragment):
    return html.unescape(re.sub(r"<[^>]+>", "", html_fragment))


def _indent(line):
    return len(line) - len(line.lstrip(" "))


def _split_row(row):
    s = row.strip()
    if s.startswith("|"):
        s = s[1:]
    if s.endswith("|") and not s.endswith("\\|"):
        s = s[:-1]
    cells, cur, tick, i = [], [], 0, 0
    while i < len(s):
        ch = s[i]
        if ch == "\\" and i + 1 < len(s) and s[i + 1] == "|":
            cur.append("|")
            i += 2
            continue
        if ch == "`":
            tick ^= 1
        if ch == "|" and not tick:
            cells.append("".join(cur).strip())
            cur = []
        else:
            cur.append(ch)
        i += 1
    cells.append("".join(cur).strip())
    return cells


def _starts_block(line):
    s = line.strip()
    return bool(_FENCE.match(line) or _HEADING.match(s) or s.startswith(">") or s.startswith("$$")
                or (_HR.match(s) and len(s) >= 3))


def render_blocks(lines, ctx, tight=False):
    out, i, n = [], 0, len(lines)
    while i < n:
        line = lines[i]
        s = line.strip()
        if not s:
            i += 1
            continue
        m = _FENCE.match(line)
        if m:
            fence, lang, ind = m.group(2), m.group(3), len(m.group(1))
            body, i = [], i + 1
            while i < n and not (lines[i].strip().startswith(fence[0] * len(fence)) and
                                 not lines[i].strip().strip(fence[0])):
                body.append(lines[i][ind:] if lines[i][:ind].strip() == "" else lines[i])
                i += 1
            i += 1
            code = "\n".join(body)
            out.append(mermaid_block(code) if lang.lower() == "mermaid" else code_block(code, lang))
            continue
        if s.startswith("$$"):
            if len(s) > 4 and s.endswith("$$"):
                out.append(render_math(s[2:-2], display=True))
                i += 1
                continue
            body, i = [s[2:]], i + 1
            while i < n and not lines[i].strip().endswith("$$"):
                body.append(lines[i])
                i += 1
            if i < n:
                body.append(lines[i].strip()[:-2])
            i += 1
            out.append(render_math("\n".join(body), display=True))
            continue
        h = _HEADING.match(s)
        if h and _indent(line) < 4:
            level = len(h.group(1))
            inner = render_inline(h.group(2), ctx)
            plain = plain_text(inner).strip()
            sl = ctx.slug(plain)
            ctx.headings.append((level, plain, sl))
            out.append('<h%d id="%s">%s<a class="anchor" href="#%s" aria-label="Link to this section">#</a></h%d>'
                       % (level, esc(sl), inner, esc(sl), level))
            i += 1
            continue
        if _HR.match(s):
            out.append("<hr>")
            i += 1
            continue
        if s.startswith(">"):
            body = []
            while i < n and lines[i].strip().startswith(">"):
                body.append(re.sub(r"^\s*> ?", "", lines[i]))
                i += 1
            first = body[0].strip() if body else ""
            am = _ALERT.match(first)
            if am:
                kind = am.group(1).lower()
                out.append('<div class="alert alert-%s" role="note"><p class="alert-title">%s</p>%s</div>'
                           % (kind, kind.capitalize(), render_blocks(body[1:], ctx)))
                continue
            cls = ""
            if first.startswith("**Wait") and "why does this word exist" in first:
                cls = ' class="callout callout-jargon"'
            elif "For LLM Agents Reading This" in first:
                cls = ' class="callout callout-agent"'
            out.append("<blockquote%s>%s</blockquote>" % (cls, render_blocks(body, ctx)))
            continue
        if "|" in s and i + 1 < n and _TABLE_SEP.match(lines[i + 1].strip()) and "-" in lines[i + 1]:
            head = _split_row(s)
            aligns = []
            for c in _split_row(lines[i + 1]):
                c = c.strip()
                aligns.append("center" if c.startswith(":") and c.endswith(":") else
                              "right" if c.endswith(":") else "left" if c.startswith(":") else "")
            i += 2
            rows = []
            while i < n and lines[i].strip() and "|" in lines[i]:
                rows.append(_split_row(lines[i]))
                i += 1

            def cell(tag, txt, k):
                a = aligns[k] if k < len(aligns) and aligns[k] else ""
                return "<%s%s>%s</%s>" % (tag, ' class="al-%s"' % a if a else "", render_inline(txt, ctx), tag)

            thead = "".join(cell("th", c, k) for k, c in enumerate(head))
            tbody = "".join("<tr>%s</tr>" % "".join(cell("td", c, k) for k, c in enumerate(r[:len(head)] +
                                                    [""] * (len(head) - len(r)))) for r in rows)
            out.append('<div class="table-scroll"><table><thead><tr>%s</tr></thead><tbody>%s</tbody></table></div>'
                       % (thead, tbody))
            continue
        lm = _LIST.match(line)
        if lm:
            html_list, i = _render_list(lines, i, ctx)
            out.append(html_list)
            continue
        para = [s]
        i += 1
        while i < n and lines[i].strip() and not _starts_block(lines[i]) and not _LIST.match(lines[i]) \
                and not ("|" in lines[i] and i + 1 < n and _TABLE_SEP.match(lines[i + 1].strip())):
            para.append(lines[i].strip())
            i += 1
        inner = render_inline("\n".join(para), ctx).replace("\n", " ")
        out.append(inner if tight else "<p>%s</p>" % inner)
    return "\n".join(out)


def _render_list(lines, i, ctx):
    first = _LIST.match(lines[i])
    base = len(first.group(1))
    ordered = first.group(2)[0].isdigit()
    start = int(re.match(r"\d+", first.group(2)).group(0)) if ordered else 1
    items, n = [], len(lines)
    while i < n:
        m = _LIST.match(lines[i])
        if not m or len(m.group(1)) != base or m.group(2)[0].isdigit() != ordered:
            break
        content_indent = base + len(m.group(2)) + 1
        body, loose = [m.group(3)], False
        i += 1
        while i < n:
            l = lines[i]
            if not l.strip():
                j = i
                while j < n and not lines[j].strip():
                    j += 1
                if j < n and _indent(lines[j]) > base:
                    body.append("")
                    loose = True
                    i += 1
                    continue
                break
            ind = _indent(l)
            if ind > base:
                body.append(l[min(ind, content_indent):])
            elif _LIST.match(l) or _starts_block(l):
                break
            else:
                body.append(l.strip())
            i += 1
        while body and not body[-1].strip():
            body.pop()
        items.append((body, loose))
    parts = []
    for body, loose in items:
        task = ""
        tm = re.match(r"^\[([ xX])\][ \t]+", body[0]) if body else None
        if tm:
            body = [body[0][tm.end():]] + body[1:]
            task = '<span class="task %s" aria-hidden="true">%s</span> ' % (
                "done" if tm.group(1) != " " else "todo", "☑" if tm.group(1) != " " else "☐")
        parts.append("<li>%s%s</li>" % (task, render_blocks(body, ctx, tight=not loose)))
    tag = "ol" if ordered else "ul"
    attr = ' start="%d"' % start if ordered and start != 1 else ""
    return "<%s%s>%s</%s>" % (tag, attr, "".join(parts), tag), i


def render_markdown(text, ctx):
    meta, body, ok = parse_front_matter(text)
    if not ok:
        ctx.warn("front matter has lines that are not `key: value`")
    return meta, render_blocks(body.replace("\r\n", "\n").split("\n"), ctx)


# ============================================================================================== notebooks
_ANSI = re.compile(r"\x1b\[[0-9;?]*[ -/]*[@-~]|\x1b[@-Z\\-_]")
PNG_MAGIC, JPEG_MAGIC = b"\x89PNG\r\n\x1a\n", b"\xff\xd8\xff"


def _src(x):
    return "".join(x) if isinstance(x, list) else (x or "")


def fold_pre(text, cls):
    text = _ANSI.sub("", text)
    lines = text.split("\n")
    if len(lines) > 40:
        return ('<pre class="%s">%s</pre><details class="output-fold"><summary>Show all %d lines (first 15 previewed)'
                '</summary><pre class="%s">%s</pre></details>' % (cls, esc("\n".join(lines[:15])), len(lines), cls,
                                                                   esc(text)))
    return '<pre class="%s">%s</pre>' % (cls, esc(text))


def raster_img(b64, mime):
    try:
        raw = base64.b64decode(re.sub(r"\s+", "", b64), validate=True)
    except (ValueError, TypeError):
        raise PortalSecurityError("image is not valid base64")
    if len(raw) > MAX_SOURCE_BYTES:
        raise PortalSecurityError("image too large")
    magic = PNG_MAGIC if mime == "image/png" else JPEG_MAGIC
    if not raw.startswith(magic):
        raise PortalSecurityError("%s has the wrong magic bytes" % mime)
    return '<img class="nb-plot" src="data:%s;base64,%s" alt="Notebook figure" loading="lazy">' % (
        mime, base64.b64encode(raw).decode("ascii"))


def render_output(o, ctx):
    t = o.get("output_type")
    if t == "stream":
        return fold_pre(_src(o.get("text")), "nb-out nb-%s" % esc(o.get("name", "stdout")))
    if t == "error":
        tb = "\n".join(o.get("traceback") or []) or "%s: %s" % (o.get("ename"), o.get("evalue"))
        return fold_pre(tb, "nb-error")
    if t in ("execute_result", "display_data"):
        data = o.get("data") or {}
        try:
            if "image/png" in data:
                return raster_img(_src(data["image/png"]), "image/png")
            if "image/jpeg" in data:
                return raster_img(_src(data["image/jpeg"]), "image/jpeg")
            if "image/svg+xml" in data:
                return svg_img(_src(data["image/svg+xml"]), "nb-svg", "Quantum circuit SVG")
        except PortalSecurityError as e:
            ctx.warn("notebook image refused: %s" % e)
            return '<p class="nb-refused">[image refused: %s]</p>' % esc(e)
        if "text/html" in data:
            return rebuild_html(_src(data["text/html"]))
        if "text/markdown" in data:
            return '<div class="nb-md-out">%s</div>' % render_blocks(_src(data["text/markdown"]).split("\n"), ctx)
        if "text/plain" in data:
            return fold_pre(_src(data["text/plain"]), "nb-out")
    return ""


def load_notebook(raw_bytes):
    def bad_constant(c):
        raise ValueError("non-finite constant %s" % c)
    nb = json.loads(raw_bytes.decode("utf-8-sig"), parse_constant=bad_constant)
    if not isinstance(nb, dict) or not isinstance(nb.get("cells"), list):
        raise ValueError("not a notebook: missing cells[]")
    return nb


def render_notebook(nb, ctx):
    parts = []
    lang = ((nb.get("metadata") or {}).get("kernelspec") or {}).get("language") or "python"
    for cell in nb["cells"]:
        if not isinstance(cell, dict):
            continue
        ct, src = cell.get("cell_type"), _src(cell.get("source"))
        if ct == "markdown":
            parts.append('<div class="nb-cell nb-md">%s</div>' %
                         render_blocks(src.replace("\r\n", "\n").split("\n"), ctx))
        elif ct == "code":
            n = cell.get("execution_count")
            outs = "".join(render_output(o, ctx) for o in cell.get("outputs") or [] if isinstance(o, dict))
            parts.append('<div class="nb-cell nb-code"><div class="nb-prompt">In [%s]:</div>%s%s</div>' % (
                esc(n if n is not None else " "), code_block(src, lang),
                '<div class="nb-outputs">%s</div>' % outs if outs else ""))
        elif ct == "raw":
            parts.append('<pre class="nb-raw">%s</pre>' % esc(src))
    return "\n".join(parts)


# ============================================================================================== site build
CATEGORIES = ("Home", "Install", "Manual", "Glossary", "Wiki", "Tutorial", "Examples")
PERSONAS = (("newcomer", "Brand New / High School"), ("undergrad", "Undergrad Student"),
            ("researcher", "Quantum / HPC Researcher"), ("agent", "Autonomous LLM Agent"))
MACHINES = (("macos", "macOS (Apple Silicon / Intel)", "Chapter 1", "make all && python3 _tools/hyq_doctor.py"),
            ("linux", "Linux (CPU / NVIDIA CUDA)", "Chapter 2",
             "CC=gcc CXX=g++ make -j$(nproc) all && python3 _tools/hyq_doctor.py"),
            ("wsl2", "Windows (WSL2)", "Chapter 3",
             "cd ~ && CC=gcc CXX=g++ make -j$(nproc) all && python3 _tools/hyq_doctor.py"),
            ("hpc", "HPC Cluster (No sudo / Slurm)", "Chapter 4",
             "module load gcc && CC=gcc CXX=g++ make -j8 all && python3 _tools/hyq_doctor.py --skip-gpu"))


def safe_json(obj):
    """JSON that stays inert inside <script type="application/json"> and .js wrappers (H5)."""
    s = json.dumps(obj, ensure_ascii=False, sort_keys=True, separators=(",", ":"), allow_nan=False)
    return (s.replace("<", "\\u003c").replace(">", "\\u003e").replace("&", "\\u0026")
            .replace("\u2028", "\\u2028").replace("\u2029", "\\u2029"))


def out_path(rel):
    return "pages/" + (rel[:-6] + ".nb.html" if rel.endswith(".ipynb") else rel[:-3] + ".html")


def discover(root):
    root, found = Path(root), []

    def add(rel, cat):
        if (root / rel).is_file():
            found.append((rel, cat))

    add("README.md", "Home")
    add("INSTALL.md", "Install")
    add("manual/CONTEXT.md", "Manual")
    add("manual/TOC.md", "Manual")
    if (root / "manual").is_dir():
        for d in sorted(x.name for x in (root / "manual").iterdir() if x.is_dir() and re.match(r"^\d\d_", x.name)):
            for f in ("CONTEXT.md", "lesson.md", "lesson.ipynb"):
                add("manual/%s/%s" % (d, f), "Manual")
    add("glossary/CONTEXT.md", "Glossary")
    if (root / "glossary").is_dir():
        for f in sorted((root / "glossary").glob("*.md")):
            if f.name not in ("CONTEXT.md", "_index.md"):
                add("glossary/" + f.name, "Glossary")
    add("wiki/CONTEXT.md", "Wiki")
    if (root / "wiki").is_dir():
        for f in sorted((root / "wiki").glob("[0-9][0-9]-*.md")):
            add("wiki/" + f.name, "Wiki")
    add("wiki/jupyter_tutorials/CONTEXT.md", "Tutorial")
    if (root / "wiki/jupyter_tutorials").is_dir():
        for f in sorted((root / "wiki/jupyter_tutorials").glob("*.ipynb")):
            add("wiki/jupyter_tutorials/" + f.name, "Tutorial")
    add("examples/README.md", "Examples")
    add("examples/CONTEXT.md", "Examples")
    return found


def lesson_key(rel):
    m = re.match(r"^manual/(\d\d_[^/]+)/lesson\.(md|ipynb)$", rel)
    return "manual/" + m.group(1) if m else None


class Page:
    def __init__(self, rel, category):
        self.rel, self.category, self.out = rel, category, out_path(rel)
        self.kind = "nb" if rel.endswith(".ipynb") else "md"
        self.meta, self.body, self.search_html, self.title, self.ctx = {}, "", "", rel, None


def _sections(page_url, title, category, level, fragment):
    out = []
    parts = re.split(r'(<h[1-3] id="[^"]*">.*?</h[1-3]>)', fragment, flags=re.S)
    cur_slug, cur_head, buf = "", title, []

    def flush():
        text = re.sub(r"\s+", " ", plain_text("".join(buf))).strip()
        if not text and not cur_slug:
            return
        low = text.lower() + " " + cur_head.lower()
        toks = sorted({t for t in re.findall(r"[a-z_][a-z0-9_.]{1,40}", low) if not re.match(r"^[\d.]+$", t)})[:500]
        syms = sorted(set(re.findall(r"<code>([A-Za-z_][A-Za-z0-9_.]{2,60})</code>", "".join(buf))))[:40]
        out.append({"u": page_url + ("#" + cur_slug if cur_slug else ""), "t": title, "h": cur_head, "c": category,
                    "l": level, "s": syms, "b": text[:600], "kw": " ".join(toks)})

    for part in parts:
        m = re.match(r'<h[1-3] id="([^"]*)">(.*?)</h[1-3]>', part, flags=re.S)
        if m:
            flush()
            cur_slug, cur_head, buf = html.unescape(m.group(1)), plain_text(m.group(2)).rstrip("#").strip(), []
        else:
            buf.append(part)
    flush()
    return out


def _level(meta, category):
    try:
        return int(str(meta.get("level", "")).strip())
    except ValueError:
        return {"Home": 0, "Install": 0, "Manual": 1, "Glossary": 1, "Wiki": 2, "Tutorial": 3, "Examples": 2}[category]


def _minutes(meta, words):
    for k in ("est_read_minutes", "est_minutes"):
        try:
            return max(1, int(str(meta.get(k, "")).strip()))
        except ValueError:
            pass
    return max(1, round(words / 220))


def render_page(root, page, pages_map):
    ctx = RenderContext(page.rel, page.out, pages_map, root)
    raw = read_source(Path(root) / page.rel)
    if page.kind == "md":
        page.meta, page.body = render_markdown(raw.decode("utf-8-sig", errors="replace").replace("\x00", ""), ctx)
        page.search_html = page.body
    else:
        try:
            nb = load_notebook(raw)
        except ValueError as e:
            ctx.warn("notebook does not parse: %s" % e)
            nb = {"cells": [], "metadata": {}}
        page.meta = {}
        page.body = render_notebook(nb, ctx)
        page.search_html = re.sub(r'<div class="nb-outputs">.*?</div></div>', "", page.body, flags=re.S)
    h1 = next((h[1] for h in ctx.headings if h[0] == 1), None)
    page.title = str(page.meta.get("title") or h1 or posixpath.basename(page.rel))
    page.ctx = ctx
    return page


def _nav(page, site):
    groups = []
    for cat in CATEGORIES:
        items = [p for p in site["pages"] if p.category == cat]
        if not items:
            continue
        lis = []
        for p in items:
            label = p.title if len(p.title) <= 64 else p.title[:61] + "…"
            if p.kind == "nb":
                label += " (notebook)"
            cur = ' aria-current="page"' if p is page else ""
            lis.append('<li><a href="%s"%s>%s</a></li>' % (esc(page.ctx.rel(p.out) if page else p.out), cur, esc(label)))
        open_ = " open" if page is not None and page.category == cat else ""
        groups.append('<details class="nav-group"%s><summary>%s <span class="count">%d</span></summary><ul>%s</ul>'
                      '</details>' % (open_, esc(cat), len(items), "".join(lis)))
    return "".join(groups)


def _badges(page):
    m, out = page.meta, []
    lvl = _level(m, page.category)
    out.append('<span class="badge badge-level">Level %d</span>' % lvl)
    words = len(plain_text(page.search_html).split())
    run = str(m.get("est_run_seconds", "")).strip()
    out.append('<span class="badge">~%d min read%s</span>' % (_minutes(m, words), (" · ~%s s CPU run" % esc(run))
                                                              if run.isdigit() else ""))
    if page.category == "Manual":
        out.append('<span class="badge badge-track">%s</span>' % (
            "Track: qising ABI=1" if "/08_" in page.rel else "Track: hyq ABI=3"))
    st = str(m.get("status", "")).strip()
    if st:
        out.append('<span class="badge badge-status status-%s">%s</span>' % (esc(st.lower()), esc(st)))
    return "".join(out)


def page_shell(rel_root, title, body, nav, page_data, footer, toc="", extra_scripts=""):
    return ("<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n<meta charset=\"utf-8\">\n"
            "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n"
            "<meta http-equiv=\"Content-Security-Policy\" content=\"%s\">\n"
            "<meta name=\"referrer\" content=\"no-referrer\">\n<title>%s · hyq portal</title>\n"
            "<link rel=\"stylesheet\" href=\"%sassets/portal.css\">\n"
            "<script src=\"%sassets/portal.js\" defer></script>\n</head>\n"
            "<body data-root=\"%s\">\n<a class=\"skip-link\" href=\"#main-content\">Skip to main content</a>\n"
            "<header class=\"topbar\"><a class=\"brand\" href=\"%sindex.html\">hyq <span>portal</span></a>"
            "<button type=\"button\" class=\"search-open\" id=\"search-open\" aria-haspopup=\"dialog\">"
            "Search <kbd>/</kbd></button><span class=\"spacer\"></span>"
            "<a class=\"top-link\" href=\"%sgraph.html\">Knowledge graph</a>"
            "<button type=\"button\" id=\"font-toggle\" class=\"icon-btn\" aria-label=\"Switch serif or sans text\">Aa</button>"
            "<button type=\"button\" id=\"theme-toggle\" class=\"icon-btn\" aria-label=\"Switch light or dark theme\">"
            "◐</button></header>\n<div class=\"layout\">\n<nav class=\"sidebar\" aria-label=\"Site\">"
            "<div class=\"trail\"><p>My cozy learning trail: <strong id=\"trail-count\">0</strong> / "
            "<span id=\"trail-total\">9</span> manuals completed</p><div class=\"trail-bar\"><span id=\"trail-fill\">"
            "</span></div><button type=\"button\" class=\"link-btn\" id=\"trail-reset\">Reset</button></div>%s</nav>\n"
            "<main id=\"main-content\" tabindex=\"-1\">%s</main>\n%s</div>\n"
            "<footer class=\"site-footer\">%s</footer>\n"
            "<dialog id=\"lightbox\" aria-label=\"Figure\"><img alt=\"\"><button type=\"button\" id=\"lightbox-close\">"
            "Close</button></dialog>\n"
            "<dialog id=\"search-dialog\" aria-label=\"Search\"><div class=\"search-box\"><input id=\"search-input\" "
            "type=\"search\" placeholder=\"Search manuals, wiki, glossary, tutorials…\" autocomplete=\"off\">"
            "<div class=\"chips\" id=\"search-chips\"></div><p class=\"search-status\" id=\"search-status\"></p>"
            "<ol class=\"search-results\" id=\"search-results\"></ol></div></dialog>\n"
            "<script type=\"application/json\" id=\"hyq-page-data\">%s</script>\n%s</body>\n</html>\n") % (
        META_CSP, esc(title), rel_root, rel_root, esc(rel_root), rel_root, rel_root, nav, body, toc, footer,
        safe_json(page_data), extra_scripts)


def _toc(page):
    hs = [h for h in page.ctx.headings if h[0] in (2, 3)]
    if len(hs) < 2:
        return ""
    lis = "".join('<li class="toc-l%d"><a href="#%s">%s</a></li>' % (lvl, esc(sl), esc(t)) for lvl, t, sl in hs[:60])
    return '<aside class="toc" aria-label="On this page"><p class="toc-title">On this page</p><ul>%s</ul></aside>' % lis


def _lesson_nav(page, site):
    key = lesson_key(page.rel)
    if not key:
        return ""
    order = site["lessons"]
    i = order.index(key) if key in order else -1
    cards = []

    def link(rel, label):
        p = site["by_rel"].get(rel)
        return '<a class="nav-card" href="%s">%s</a>' % (esc(page.ctx.rel(p.out)), esc(label)) if p else ""

    if i > 0:
        cards.append(link(order[i - 1] + "/lesson.md", "← Prev lesson"))
    cards.append(link("manual/TOC.md", "Master TOC"))
    cards.append(link("glossary/CONTEXT.md", "Glossary"))
    if 0 <= i < len(order) - 1:
        cards.append(link(order[i + 1] + "/lesson.md", "Next lesson →"))
    return '<nav class="lesson-nav" aria-label="Lessons">%s</nav>' % "".join(c for c in cards if c)


def _tabs(page, site):
    key = lesson_key(page.rel)
    if not key:
        return ""
    md, nb = site["by_rel"].get(key + "/lesson.md"), site["by_rel"].get(key + "/lesson.ipynb")
    if not (md and nb):
        return ""
    a = lambda p, label: ('<a class="tab%s" href="%s"%s>%s</a>' % (
        " active" if p is page else "", esc(page.ctx.rel(p.out)), ' aria-current="page"' if p is page else "", label))
    return '<div class="view-tabs">%s%s</div>' % (a(md, "Guide (Markdown)"), a(nb, "Interactive Notebook (.ipynb)"))


def build_page_html(page, site):
    rel_root = "../" * page.out.count("/")
    crumbs = '<nav class="crumbs" aria-label="Breadcrumb"><a href="%sindex.html">Home</a> › %s › <span>%s</span></nav>' % (
        rel_root, esc(page.category), esc(page.rel))
    head = '<div class="page-head">%s<div class="badges">%s<button type="button" class="mark-done" id="mark-done" ' \
           'aria-pressed="false">Mark completed</button></div></div>' % (crumbs, _badges(page))
    pill = ""
    if page.kind == "nb":
        pill = '<p class="cmd-pill"><code class="copy-pill">jupyter lab %s</code></p>' % esc(page.rel)
    nav = _lesson_nav(page, site)
    body = '%s%s%s%s<article class="prose %s">%s</article>%s' % (
        head, _tabs(page, site), nav, pill, "notebook" if page.kind == "nb" else "", page.body, nav)
    data = {"key": lesson_key(page.rel) or page.rel, "title": page.title, "category": page.category,
            "lessons": site["lessons"]}
    return page_shell(rel_root, page.title, body, _nav(page, site), data, site["footer"], _toc(page))


def _install_links(site):
    inst = site["by_rel"].get("INSTALL.md")
    out = {}
    for key, _, chapter, cmd in MACHINES:
        href = ""
        if inst:
            slug = next((sl for lvl, t, sl in inst.ctx.headings if t.lower().startswith(chapter.lower())), "")
            href = inst.out + ("#" + slug if slug else "")
        out[key] = {"href": href, "cmd": cmd}
    return out


def _playlists(site):
    by = site["by_rel"]
    lessons = [k + "/lesson.md" for k in site["lessons"]]
    wiki = sorted(r for r in by if re.match(r"^wiki/\d\d-", r))
    tuts = sorted(r for r in by if r.startswith("wiki/jupyter_tutorials/") and r.endswith(".ipynb"))
    plan = {
        "newcomer": lessons[:5] + ["glossary/CONTEXT.md"] + ([] if lessons else wiki[:1]),
        "undergrad": lessons + wiki[:5] + ["wiki/jupyter_tutorials/CONTEXT.md"],
        "researcher": ["INSTALL.md"] + lessons[5:] + wiki[5:] + tuts,
        "agent": ["manual/CONTEXT.md", "glossary/CONTEXT.md", "wiki/CONTEXT.md", "wiki/jupyter_tutorials/CONTEXT.md",
                  "examples/CONTEXT.md"],
    }
    out = {}
    for k, rels in plan.items():
        items = []
        for r in rels:
            p = by.get(r)
            if p:
                words = len(plain_text(p.search_html).split())
                items.append({"u": p.out, "t": p.title, "m": _minutes(p.meta, words), "k": lesson_key(r) or r})
        out[k] = items
    return out


def build_index_html(site):
    by = site["by_rel"]
    cards = []
    for rel, label, blurb in (("INSTALL.md", "Install guide", "Set up hyq on macOS, Linux, Windows (WSL2) or a cluster."),
                              ("manual/TOC.md", "Manual ladder 00–08", "A gentle path from your first qubit to real algorithms."),
                              ("glossary/CONTEXT.md", "Glossary", "Every ABI type, gate, flag and error code."),
                              ("wiki/CONTEXT.md", "Undergraduate wiki", "Fifteen chapters on the physics and the engine."),
                              ("wiki/jupyter_tutorials/CONTEXT.md", "Jupyter tutorials", "Executed research notebooks 4.1–4.17."),
                              ("examples/README.md", "Examples", "Runnable scripts you can start from a terminal.")):
        p = by.get(rel)
        if p:
            cards.append('<a class="card" href="%s"><h3>%s</h3><p>%s</p></a>' % (esc(p.out), esc(label), esc(blurb)))
        else:
            cards.append('<div class="card card-soon"><h3>%s</h3><p>%s</p><p class="soon">Coming in r028b–r028d.</p>'
                         '</div>' % (esc(label), esc(blurb)))
    pills_p = "".join('<button type="button" class="pill" data-persona="%s">%s</button>' % (k, esc(v)) for k, v in PERSONAS)
    pills_o = "".join('<button type="button" class="pill" data-os="%s">%s</button>' % (k, esc(v))
                      for k, v, _, _ in MACHINES)
    body = ('<section class="hero"><h1>Welcome to hyq</h1><p class="lede">Right after the Big Bang the universe was a '
            'hot, soupy mess of particles following quantum rules, and simulating even 30 quantum bits still makes a '
            'laptop sweat. This portal walks you from your very first qubit to research-grade hybrid algorithms, '
            'at your own pace and completely offline.</p></section>'
            '<section class="navigator" aria-labelledby="nav-h"><h2 id="nav-h">Choose your starting point</h2>'
            '<p class="q">Who are you today?</p><div class="pills" role="group">%s</div>'
            '<p class="q">What machine are you on?</p><div class="pills" role="group">%s</div>'
            '<div class="playlist" id="playlist" aria-live="polite"><p>Pick one of each above and a tailored reading '
            'list appears here.</p></div></section>'
            '<section class="cards">%s</section>'
            '<section class="graph-teaser"><h2>See how everything connects</h2><p><a href="graph.html">Open the '
            'knowledge graph</a> to explore prerequisites and next steps between pages.</p></section>') % (
        pills_p, pills_o, "".join(cards))
    data = {"key": "index", "title": "Home", "category": "Home", "lessons": site["lessons"],
            "playlists": _playlists(site), "machines": _install_links(site),
            "persona_names": dict(PERSONAS), "machine_names": {k: v for k, v, _, _ in MACHINES}}
    return page_shell("", "Home", body, _nav(None, site), data, site["footer"])


def build_graph_html(site):
    body = ('<h1>Knowledge graph</h1><p>Drag to pan, scroll to zoom, drag a node to move it, click a node for its '
            'prerequisites and next steps.</p><div class="graph-tools"><input id="graph-filter" type="search" '
            'placeholder="Filter nodes…" aria-label="Filter nodes"><span id="graph-legend" class="legend"></span></div>'
            '<div class="graph-wrap"><canvas id="graph-canvas" width="1100" height="640" aria-label="Interactive '
            'knowledge graph"></canvas><aside id="graph-card" class="graph-card" aria-live="polite"><p>Click a node.'
            '</p></aside></div>')
    data = {"key": "graph", "title": "Knowledge graph", "category": "Home", "lessons": site["lessons"]}
    return page_shell("", "Knowledge graph", body, _nav(None, site), data, site["footer"])


def build_graph(site):
    pages = site["pages"]
    ids = {p.rel: i for i, p in enumerate(pages)}
    col = {c: k for k, c in enumerate(CATEGORIES)}
    rows = {}
    nodes = []
    for p in pages:
        c = col[p.category]
        r = rows.get(c, 0)
        rows[c] = r + 1
        nodes.append({"t": p.title, "c": p.category, "u": p.out, "l": _level(p.meta, p.category),
                      "x": 140 + 250 * c + (r % 2) * 40, "y": 60 + 44 * r})
    edges = set()
    for p in pages:
        for tgt in p.ctx.links:
            if tgt in ids and tgt != p.rel:
                edges.add((ids[p.rel], ids[tgt]))
    seq = [k + "/lesson.md" for k in site["lessons"] if k + "/lesson.md" in ids]
    for a, b in zip(seq, seq[1:]):
        edges.add((ids[a], ids[b]))
    return {"nodes": nodes, "edges": sorted([list(e) for e in edges]), "categories": list(CATEGORIES)}


def _check_out_dir(out, root):
    out, root = Path(out).resolve(), Path(root).resolve()
    an = (root / "agent_notebook").resolve()  # resolved too: a symlinked agent_notebook must not slip through
    if out == root or out in root.parents or out == an or an in out.parents:
        raise PortalSecurityError("refusing to write to %s (never the repository root or agent_notebook/)" % out)
    if out.exists() and not out.is_dir():
        raise PortalSecurityError("%s exists and is not a directory" % out)
    if out.is_dir() and any(out.iterdir()) and not (out / MANIFEST).is_file():
        raise PortalSecurityError("%s is not empty and was not made by hyq_portal.py (no %s)" % (out, MANIFEST))
    return out


def _asset_bytes(root, rel):
    if not inside_root(root, rel):
        raise PortalSecurityError("asset %r resolves outside the workspace" % rel)
    data = read_source(Path(root) / rel)
    ext = posixpath.splitext(rel)[1].lower()
    if ext == ".svg":
        return sanitize_svg(data)
    if ext == ".png" and not data.startswith(PNG_MAGIC):
        raise PortalSecurityError("%s is not a PNG" % rel)
    if ext in (".jpg", ".jpeg") and not data.startswith(JPEG_MAGIC):
        raise PortalSecurityError("%s is not a JPEG" % rel)
    if ext == ".webp" and not (data[:4] == b"RIFF" and data[8:12] == b"WEBP"):
        raise PortalSecurityError("%s is not a WebP" % rel)
    return data


def build(root=ROOT, out=None, reproducible=False):
    """Render the portal. Returns a stats dict; raises PortalSecurityError on refused input or output."""
    t0 = time.perf_counter()
    root = Path(root).resolve()
    out = _check_out_dir(out or root / "build" / "portal", root)
    found = discover(root)
    pages = [Page(rel, cat) for rel, cat in found]
    pages_map = {p.rel: p.out for p in pages}
    for p in pages:
        render_page(root, p, pages_map)
    lessons = sorted({lesson_key(p.rel) for p in pages if lesson_key(p.rel)})
    if reproducible:
        stamp = "reproducible build"
    else:
        epoch = os.environ.get("SOURCE_DATE_EPOCH")
        t = time.gmtime(int(epoch)) if epoch and epoch.isdigit() else time.gmtime()
        stamp = "built " + time.strftime("%Y-%m-%d %H:%M UTC", t)
    footer = ("Generated offline by <code>_tools/hyq_portal.py</code> (%s). Zero network requests, zero cookies; "
              "progress lives only in this browser. Opening files directly (file://) is "
              "<strong>[UNTESTED IN BROWSER]</strong>; <code>make docs-serve</code> is the tested path." % esc(stamp))
    site = {"pages": pages, "by_rel": {p.rel: p for p in pages}, "lessons": lessons, "footer": footer}
    files = {}
    for p in pages:
        files[p.out] = build_page_html(p, site).encode("utf-8")
    files["index.html"] = build_index_html(site).encode("utf-8")
    files["graph.html"] = build_graph_html(site).encode("utf-8")
    files["assets/portal.css"] = PORTAL_CSS.encode("utf-8")
    files["assets/portal.js"] = PORTAL_JS.encode("utf-8")
    index = []
    for p in pages:
        index += _sections(p.out, p.title, p.category, _level(p.meta, p.category), p.search_html)
    files["assets/search_index.js"] = ("window.HYQ_SEARCH_INDEX = %s;\n" % safe_json({"docs": index})).encode("utf-8")
    files["assets/graph.js"] = ("window.HYQ_GRAPH = %s;\n" % safe_json(build_graph(site))).encode("utf-8")
    warnings = []
    for p in pages:
        warnings += p.ctx.warnings
    for rel in sorted({a for p in pages for a in p.ctx.assets}):
        try:
            files["pages/" + rel] = _asset_bytes(root, rel)
        except PortalSecurityError as e:
            warnings.append("asset refused: %s" % e)
    for name, limit in (("assets/search_index.js", SEARCH_LIMIT), ("assets/graph.js", GRAPH_LIMIT),
                        ("assets/portal.js", JS_LIMIT)):
        if len(files[name]) >= limit:
            raise PortalSecurityError("%s is %d bytes, over its %d-byte budget" % (name, len(files[name]), limit))
    old = set()
    if (out / MANIFEST).is_file():
        try:
            old = set(json.loads((out / MANIFEST).read_text(encoding="utf-8")))
        except ValueError:
            old = set()
    for rel in sorted(files):
        dest = out / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(files[rel])
    for rel in sorted(old - set(files)):
        stale = (out / rel).resolve()
        if out in stale.parents and stale.is_file() and stale.suffix in MIME:
            stale.unlink()
    (out / MANIFEST).write_text(json.dumps(sorted(files), indent=0) + "\n", encoding="utf-8")
    return {"out": str(out), "pages": len(pages), "files": len(files), "warnings": warnings,
            "seconds": time.perf_counter() - t0, "sizes": {k: len(files[k]) for k in
                                                           ("assets/search_index.js", "assets/graph.js",
                                                            "assets/portal.js")}}


# ============================================================================================= serve (H7)
def loopback_only(host):
    try:
        infos = socket.getaddrinfo(host, None, type=socket.SOCK_STREAM)
    except socket.gaierror:
        return False
    if not infos:
        return False
    for info in infos:
        addr = info[4][0].split("%")[0]
        try:
            if not ipaddress.ip_address(addr).is_loopback:
                return False
        except ValueError:
            return False
    return True


def make_handler(portal_dir, allow_remote):
    root_real = os.path.realpath(str(portal_dir))

    class Handler(BaseHTTPRequestHandler):
        server_version = "hyq-portal"
        sys_version = ""

        def log_message(self, fmt, *args):
            if os.environ.get("HYQ_PORTAL_LOG"):
                sys.stderr.write("%s - %s\n" % (self.address_string(), fmt % args))

        def _send(self, code, body=b"", ctype="text/plain; charset=utf-8", head=False):
            self.send_response(code)
            for k, v in SECURITY_HEADERS:
                self.send_header(k, v)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(body)))
            if code == 405:
                self.send_header("Allow", "GET, HEAD")
            self.end_headers()
            if not head:
                self.wfile.write(body)

        def _host_ok(self):
            if allow_remote:
                return True
            port = self.server.server_address[1]
            hosts = self.headers.get_all("Host") or []
            if len(hosts) != 1:  # F5b: RFC 9112 §3.2 -- exactly one Host header, else a proxy may read the other
                return False
            host = hosts[0].strip().lower()
            ok = {"127.0.0.1:%d" % port, "localhost:%d" % port, "[::1]:%d" % port}
            if port == 80:
                ok |= {"127.0.0.1", "localhost", "[::1]"}
            return host in ok

        def _serve(self, head):
            if not self._host_ok():
                return self._send(421, b"Misdirected request: this server answers only to 127.0.0.1, localhost "
                                  b"and [::1].\n", head=head)
            raw = self.path.split("#", 1)[0].split("?", 1)[0]
            low = raw.lower()
            if "\x00" in raw or "%00" in low or "\\" in raw or "%5c" in low:
                return self._send(400, b"Bad request\n", head=head)
            rel = urllib.parse.unquote(raw)
            if "\x00" in rel or "\\" in rel:
                return self._send(400, b"Bad request\n", head=head)
            rel = rel.lstrip("/")
            if rel == "" or rel.endswith("/"):
                rel += "index.html"
            cand = os.path.realpath(os.path.join(root_real, rel))
            try:
                inside = os.path.commonpath([root_real, cand]) == root_real
            except ValueError:
                inside = False
            if not inside:
                return self._send(403, b"Forbidden\n", head=head)
            ext = os.path.splitext(cand)[1].lower()
            if not os.path.isfile(cand):
                return self._send(404, b"Not found\n", head=head)
            if ext not in MIME or os.path.basename(cand) == MANIFEST:
                return self._send(403, b"Forbidden\n", head=head)
            with open(cand, "rb") as fh:
                body = fh.read()
            return self._send(200, body, MIME[ext], head=head)

        def do_GET(self):
            self._serve(False)

        def do_HEAD(self):
            self._serve(True)

        def _no(self):
            self._send(405, b"Method not allowed\n")

        do_POST = do_PUT = do_DELETE = do_OPTIONS = do_PATCH = do_TRACE = do_CONNECT = _no

    return Handler


class PortalServer(ThreadingHTTPServer):
    daemon_threads = True
    allow_reuse_address = True


def make_server(portal_dir, host="127.0.0.1", port=8765, allow_remote=False, strict_port=False):
    """Bind and return a PortalServer (not yet serving). Raises PortalSecurityError for non-loopback hosts
    without allow_remote, before any socket is bound."""
    if not allow_remote and not loopback_only(host):
        raise PortalSecurityError("--host %s is not a loopback address; use --allow-remote, or better an SSH "
                                  "tunnel: ssh -L 8765:127.0.0.1:8765 <login-node>" % host)
    info = socket.getaddrinfo(host, None, type=socket.SOCK_STREAM)[0]
    family, addr = info[0], info[4][0]
    handler = make_handler(portal_dir, allow_remote)
    cls = type("PortalServer6" if family == socket.AF_INET6 else "PortalServer4", (PortalServer,),
               {"address_family": family})
    ports = [port] if (strict_port or port == 0) else [port] + list(range(8766, 8796)) + [0]
    last = None
    for p in ports:
        try:
            return cls((addr, p), handler)
        except OSError as e:
            if e.errno != errno.EADDRINUSE:
                raise
            last = e
    raise last


def serve(args):
    root = Path(args.root).resolve()
    portal = Path(args.dir).resolve() if os.path.isabs(args.dir) else (root / args.dir).resolve()
    try:
        if not args.allow_remote and not loopback_only(args.host):
            raise PortalSecurityError("--host %s is not a loopback address; refusing without --allow-remote. "
                                      "Prefer an SSH tunnel: ssh -L 8765:127.0.0.1:8765 <host>" % args.host)
        if not args.no_build:
            build(root, portal, reproducible=True)
        if not (portal / "index.html").is_file():
            raise PortalSecurityError("%s has no index.html; run `make docs-build` first" % portal)
        srv = make_server(portal, args.host, args.port, args.allow_remote, args.strict_port)
    except PortalSecurityError as e:
        sys.stderr.write("hyq_portal serve: %s\n" % e)
        return 2
    if args.allow_remote:
        sys.stderr.write("WARNING: --allow-remote is on; anyone who can reach this machine can read the portal.\n")
    host, port = srv.server_address[0], srv.server_address[1]
    url = "http://%s:%d/" % ("[%s]" % host if ":" in host else host, port)
    print("hyq portal at %s (Ctrl-C to stop)" % url)
    sys.stdout.flush()
    if args.open:
        import webbrowser
        webbrowser.open(url)

    def stop(*_):
        raise KeyboardInterrupt

    try:
        signal.signal(signal.SIGTERM, stop)
    except (ValueError, AttributeError):
        pass
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        srv.server_close()
    print("\nportal stopped. See you soon!")
    return 0


# ============================================================================================ check (H17)
def banned_regex(root=ROOT):
    """BANNED_WORDS from _tools/check_boundaries.py (one home), widened in memory to plural, -ing, -ed and
    -ular forms."""
    spec = importlib.util.spec_from_file_location("_hyq_check_boundaries", str(Path(root) / "_tools" / "check_boundaries.py"))
    if spec is None or spec.loader is None:
        spec = importlib.util.spec_from_file_location("_hyq_check_boundaries", str(ROOT / "_tools" / "check_boundaries.py"))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    words = re.findall(r"[a-z]+", re.sub(r"\\[bB]", " ", mod.BANNED_WORDS.pattern.lower()))
    forms = set()
    for w in words:
        forms |= {w, w + "s", w + "es", w + "ing", w + "ed"}
        if w.endswith("e"):
            forms |= {w[:-1] + "ing", w[:-1] + "ed"}
        if w.endswith("ule"):
            forms |= {w[:-3] + "ular", w[:-3] + "ulars"}
    return re.compile(r"\b(%s)\b" % "|".join(sorted(map(re.escape, forms), key=len, reverse=True)), re.I)


_LINK_TARGET = re.compile(r"!?\[(?:[^\[\]]|\[[^\[\]]*\])*\]\(\s*" + _URLPART + r"(?:\s+\"[^\"]*\")?\s*\)")


def _strip_code(text):
    """Blank fenced blocks and inline code so link scanning sees prose only. Fences follow the same rule as
    render_blocks (F2): a block closes only on a bare run of the SAME character at least as long as the opener,
    so a ```python line inside a ````markdown block does not close it."""
    lines, out, fence = text.split("\n"), [], None
    for l in lines:
        s = l.strip()
        if fence:
            if s.startswith(fence) and not s.strip(fence[0]):
                fence = None
            out.append("")
            continue
        m = _FENCE.match(l)
        if m:
            fence = m.group(2)
            out.append("")
            continue
        out.append(_CODESPAN.sub("", l))
    return "\n".join(out)


def _md_slugs(path):
    """Heading ids exactly as build() emits them: derived from the same render_markdown pass (F2), so inline
    code inside a heading (`arm64`) stays in its slug, as on GitHub."""
    _, body, _ = parse_front_matter(read_text(path))
    ctx = RenderContext("x.md", "pages/x.html", {}, Path(path).parent)
    render_markdown(body, ctx)
    return {sl for _, _, sl in ctx.headings}


def check(root=ROOT, strict=False, require_manuals=False):
    root = Path(root).resolve()
    errors, warnings, notes = [], [], []
    banned = banned_regex(root)
    targets = []
    if (root / "INSTALL.md").is_file():
        targets.append("INSTALL.md")
    else:
        notes.append("INSTALL.md not present yet (arrives in r028b)")
    man = root / "manual"
    folders = sorted(d.name for d in man.iterdir() if d.is_dir() and re.match(r"^\d\d_", d.name)) if man.is_dir() else []
    if man.is_dir():
        targets += sorted(p.relative_to(root).as_posix() for p in man.rglob("*") if p.is_file()
                          and p.suffix in (".md", ".ipynb"))
    else:
        notes.append("manual/ not present yet (arrives in r028b)")
    if require_manuals:
        for f in MANUAL_FOLDERS:
            for need in ("CONTEXT.md", "lesson.md", "lesson.ipynb"):
                if not (man / f / need).is_file():
                    errors.append("manual/%s/%s is missing (--require-manuals)" % (f, need))
    if (man / "TOC.md").is_file():
        toc = read_text(man / "TOC.md")
        for f in folders:
            if f not in toc:
                errors.append("manual/TOC.md does not mention manual/%s" % f)
    slug_cache = {}
    for rel in targets:
        path = root / rel
        try:
            raw = read_source(path)
        except PortalSecurityError as e:
            errors.append(str(e))
            continue
        texts, nb = [], None
        if rel.endswith(".ipynb"):
            try:
                nb = load_notebook(raw)
            except ValueError as e:
                errors.append("%s: not valid notebook JSON (%s)" % (rel, e))
                continue
            if nb.get("nbformat") != 4:
                errors.append("%s: nbformat is %r, expected 4" % (rel, nb.get("nbformat")))
            for c in nb["cells"]:
                if c.get("cell_type") == "markdown":
                    texts.append(("md", _src(c.get("source"))))
                else:
                    texts.append(("code", _src(c.get("source"))))
                for o in c.get("outputs") or []:
                    texts.append(("out", _src(o.get("text")) + _src((o.get("data") or {}).get("text/plain"))))
        else:
            texts.append(("md", raw.decode("utf-8-sig", errors="replace")))
        for kind, t in texts:
            for m in banned.finditer(t):
                errors.append("%s: banned application-domain word %r (H17)" % (rel, m.group(0)))
            if kind != "md":
                continue
            for m in _LINK_TARGET.finditer(_strip_code(t)):
                target = m.group(1)
                if target.startswith("<") and target.endswith(">"):
                    target = target[1:-1]
                k = url_kind(target, image=m.group(0).startswith("!"))
                if k is None:
                    errors.append("%s: disallowed URL %r (H3 allowlist)" % (rel, target[:80]))
                    continue
                if k not in ("relative", "anchor"):
                    continue
                pth, _, frag = urllib.parse.unquote(html.unescape(target)).partition("#")
                dest = (path.parent / pth).resolve() if pth else path
                if pth and not inside_root(root, os.path.relpath(str(path.parent / pth), str(root))):
                    errors.append("%s: link %r leaves the workspace (H3)" % (rel, target[:80]))
                    continue
                if not dest.exists():
                    errors.append("%s: broken link %r" % (rel, target))
                    continue
                if frag and dest.suffix == ".md":
                    if dest not in slug_cache:
                        slug_cache[dest] = _md_slugs(dest)
                    if frag not in slug_cache[dest]:
                        errors.append("%s: anchor #%s not found in %s" % (rel, frag, dest.relative_to(root)
                                                                           if root in dest.parents else dest))
        folder = re.match(r"^manual/(\d\d_[^/]+)/(CONTEXT\.md|lesson\.md|lesson\.ipynb)$", rel)
        if not folder:
            continue
        if rel.endswith(".md"):
            meta, body, ok = parse_front_matter(raw.decode("utf-8-sig", errors="replace"))
            if not ok or not meta:
                errors.append("%s: missing or invalid YAML front matter" % rel)
                continue
            status = str(meta.get("status", "")).strip()
            if folder.group(2) == "lesson.md" and status not in ("stub", "verified"):
                errors.append("%s: status must be stub or verified, got %r" % (rel, status))
            if status == "stub" and require_manuals:
                errors.append("%s: still status: stub (--require-manuals)" % rel)
            if folder.group(2) == "lesson.md" and status == "verified":
                for key in ("title", "description", "type", "level", "est_read_minutes", "est_run_seconds", "tags"):
                    if key not in meta:
                        errors.append("%s: front matter lacks %s" % (rel, key))
                if str(meta.get("type", "")).strip() != "manual-lesson":
                    errors.append("%s: type must be manual-lesson" % rel)
                low = body.lower()
                for phrase in ("for llm agents reading this", "try breaking it on purpose", "you just leveled up",
                               "go deeper"):
                    if phrase not in low:
                        errors.append("%s: missing the %r section" % (rel, phrase))
                lines = [l for l in body.split("\n") if l.strip()]
                if not lines or "TOC.md" not in lines[0] or "TOC.md" not in lines[-1]:
                    errors.append("%s: top and bottom navigation bars (linking ../TOC.md) are required" % rel)
        else:
            cells = nb["cells"]
            status_md = parse_front_matter(read_text(root / ("manual/%s/lesson.md" % folder.group(1))))[0] \
                if (root / ("manual/%s/lesson.md" % folder.group(1))).is_file() else {}
            if not cells:
                if require_manuals:
                    errors.append("%s: notebook has 0 cells (--require-manuals)" % rel)
                continue
            if str(status_md.get("status", "")).strip() != "verified":
                continue
            code = [c for c in cells if c.get("cell_type") == "code"]
            if not code:
                errors.append("%s: no code cells" % rel)
            for c in code:
                if _src(c.get("source")).strip() and c.get("execution_count") is None:
                    errors.append("%s: a non-empty code cell was never executed" % rel)
                    break
            outs = [o for c in code for o in (c.get("outputs") or [])]
            if any(o.get("output_type") == "error" for o in outs):
                errors.append("%s: has an error output" % rel)
            pngs = 0
            for o in outs:
                b64 = _src((o.get("data") or {}).get("image/png"))
                if b64:
                    try:
                        data = base64.b64decode(re.sub(r"\s+", "", b64), validate=True)
                        pngs += data.startswith(PNG_MAGIC) and len(data) > 1024
                    except ValueError:
                        pass
            if not pngs:
                errors.append("%s: needs at least one embedded image/png plot over 1 KiB" % rel)
            if folder.group(1).startswith("08_"):
                for c in code:
                    if re.search(r"\b(import\s+hyq|from\s+hyq)\b", _src(c.get("source"))):
                        errors.append("%s: the qising lesson must never import hyq" % rel)
                        break
    status = "fail" if errors or (strict and warnings) else "pass"
    return {"schema_version": "1.0", "tool": "hyq_portal_check", "status": status, "errors": errors,
            "warnings": warnings, "notes": notes, "files_checked": len(targets)}


# =============================================================================================== CLI
def main(argv=None):
    ap = argparse.ArgumentParser(prog="hyq_portal.py", description="Offline hyq docs portal.")
    sub = ap.add_subparsers(dest="cmd", required=True)
    b = sub.add_parser("build")
    b.add_argument("--out", default="build/portal")
    b.add_argument("--reproducible", action="store_true")
    b.add_argument("--strict", action="store_true")
    b.add_argument("--quiet", action="store_true")
    s = sub.add_parser("serve")
    s.add_argument("--dir", default="build/portal")
    s.add_argument("--host", default="127.0.0.1")
    s.add_argument("--port", type=int, default=8765)
    s.add_argument("--allow-remote", action="store_true")
    s.add_argument("--strict-port", action="store_true")
    s.add_argument("--open", action="store_true")
    s.add_argument("--no-build", action="store_true")
    c = sub.add_parser("check")
    c.add_argument("--strict", action="store_true")
    c.add_argument("--require-manuals", action="store_true")
    c.add_argument("--json", action="store_true")
    for p in (b, s, c):
        p.add_argument("--root", default=str(ROOT), help=argparse.SUPPRESS)
    args = ap.parse_args(argv)
    if args.cmd == "serve":
        return serve(args)
    root = Path(args.root).resolve()
    if args.cmd == "build":
        out = Path(args.out) if os.path.isabs(args.out) else root / args.out
        try:
            st = build(root, out, args.reproducible)
        except PortalSecurityError as e:
            sys.stderr.write("hyq_portal build: refused: %s\n" % e)
            return 2
        if not args.quiet:
            for w in st["warnings"]:
                print("warning: " + w)
            print("hyq portal: %d pages, %d files -> %s in %.2f s (search %d B, graph %d B, portal.js %d B)" % (
                st["pages"], st["files"], st["out"], st["seconds"], st["sizes"]["assets/search_index.js"],
                st["sizes"]["assets/graph.js"], st["sizes"]["assets/portal.js"]))
        return 1 if (args.strict and st["warnings"]) else 0
    rep = check(root, args.strict, args.require_manuals)
    if args.json:
        print(json.dumps(rep, indent=2))
    else:
        for n in rep["notes"]:
            print("note: " + n)
        for w in rep["warnings"]:
            print("warning: " + w)
        for e in rep["errors"]:
            print("error: " + e)
        print("hyq portal check: %s (%d files, %d errors)" % (rep["status"], rep["files_checked"], len(rep["errors"])))
    return 0 if rep["status"] == "pass" else 1


# ============================================================================================== assets
PORTAL_CSS = r"""/* hyq portal: warm parchment (light) and study lamp (dark). No inline styles anywhere (CSP style-src 'self'). */
:root{--bg:#FAF8F5;--card:#FFFFFF;--side:#F3EFEA;--ink:#1C2229;--muted:#525E6B;--accent:#0F6B6E;--amber:#B45309;
--code:#F1ECE4;--line:#E2DBD1;--mark:#FDE68A;--err:#B4232C;--serif:Charter,"Iowan Old Style",Georgia,serif;
--sans:system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;--mono:ui-monospace,Menlo,Consolas,monospace;--prose:var(--serif)}
@media (prefers-color-scheme:dark){:root:not([data-theme=light]){--bg:#13171D;--card:#1B212A;--side:#0F1318;--ink:#EAE6DF;
--muted:#9AA5B4;--accent:#4FD1C5;--amber:#F6AD55;--code:#161B22;--line:#2A323D;--mark:#7C5E10;--err:#F87171}}
:root[data-theme=dark]{--bg:#13171D;--card:#1B212A;--side:#0F1318;--ink:#EAE6DF;--muted:#9AA5B4;--accent:#4FD1C5;
--amber:#F6AD55;--code:#161B22;--line:#2A323D;--mark:#7C5E10;--err:#F87171}
:root[data-font=sans]{--prose:var(--sans)}
*{box-sizing:border-box}html{scroll-padding-top:4rem}
body{margin:0;background:var(--bg);color:var(--ink);font:16px/1.6 var(--sans)}
a{color:var(--accent)}a:hover{color:var(--amber)}
:focus-visible{outline:3px solid var(--amber);outline-offset:2px}
.skip-link{position:absolute;left:-999px;top:0;background:var(--card);padding:.5rem 1rem;z-index:20}
.skip-link:focus{left:1rem}
.topbar{position:sticky;top:0;z-index:10;display:flex;align-items:center;gap:.75rem;padding:.55rem 1rem;
background:var(--card);border-bottom:1px solid var(--line)}
.brand{font-weight:700;font-size:1.15rem;text-decoration:none;color:var(--ink)}.brand span{color:var(--accent)}
.spacer{flex:1}.top-link{font-size:.92rem}
button{font:inherit;color:inherit;cursor:pointer}
.search-open,.icon-btn,.mark-done,.pill,.link-btn,.copy-btn,.nav-card,.tab{border:1px solid var(--line);
background:var(--side);border-radius:999px;padding:.3rem .8rem}
.search-open{min-width:12rem;text-align:left;color:var(--muted)}
kbd{font:.8rem var(--mono);border:1px solid var(--line);border-radius:4px;padding:0 .3rem}
.layout{display:grid;grid-template-columns:17rem minmax(0,1fr) 15rem;gap:2rem;max-width:90rem;margin:0 auto;padding:1.5rem 1rem}
.sidebar{position:sticky;top:4rem;align-self:start;max-height:calc(100vh - 5rem);overflow:auto;background:var(--side);
border-radius:12px;padding:.8rem;font-size:.9rem}
.sidebar ul{list-style:none;margin:.3rem 0 .6rem;padding:0 0 0 .4rem}.sidebar li{margin:.15rem 0}
.sidebar a{text-decoration:none;color:var(--ink)}.sidebar a[aria-current]{color:var(--accent);font-weight:700}
.nav-group summary{cursor:pointer;font-weight:600;padding:.2rem 0}.count{color:var(--muted);font-weight:400}
.trail{border-bottom:1px solid var(--line);margin-bottom:.6rem;padding-bottom:.6rem}.trail p{margin:0 0 .3rem}
.trail-bar{height:6px;background:var(--line);border-radius:3px;overflow:hidden}
#trail-fill{display:block;height:100%;width:0;background:var(--accent);transition:width .3s}
#trail-fill.p1{width:11%}#trail-fill.p2{width:22%}#trail-fill.p3{width:33%}#trail-fill.p4{width:44%}#trail-fill.p5{width:56%}
#trail-fill.p6{width:67%}#trail-fill.p7{width:78%}#trail-fill.p8{width:89%}#trail-fill.p9{width:100%}
.link-btn{border:0;background:none;color:var(--accent);padding:0;font-size:.85rem}
main{min-width:0}main:focus{outline:none}
.prose{font-family:var(--prose);max-width:68ch;font-size:1.06rem}
.prose.notebook{max-width:none}
.prose h1,.prose h2,.prose h3,.prose h4{font-family:var(--sans);line-height:1.25;margin:1.6em 0 .5em}
.prose h1{font-size:2rem;margin-top:.4em}.anchor{margin-left:.4rem;opacity:0;text-decoration:none;font-size:.8em}
h1:hover .anchor,h2:hover .anchor,h3:hover .anchor,h4:hover .anchor,.anchor:focus{opacity:.6}
.crumbs{font-size:.85rem;color:var(--muted)}.page-head{margin-bottom:1rem}
.badges{display:flex;flex-wrap:wrap;gap:.4rem;margin-top:.5rem;align-items:center}
.badge{font:.78rem var(--sans);border-radius:999px;padding:.12rem .6rem;background:var(--code);border:1px solid var(--line)}
.badge-level{background:var(--accent);color:var(--card);border-color:var(--accent)}
.status-stub{border-color:var(--amber);color:var(--amber)}.status-verified{border-color:var(--accent);color:var(--accent)}
.mark-done[aria-pressed=true]{background:var(--accent);color:var(--card)}
.view-tabs{display:flex;gap:.4rem;margin:.6rem 0}.tab{text-decoration:none}.tab.active{background:var(--accent);color:var(--card)}
.lesson-nav{display:flex;flex-wrap:wrap;gap:.5rem;margin:1rem 0}.nav-card{text-decoration:none}
code{font:.9em var(--mono);background:var(--code);border-radius:4px;padding:.05em .3em}
.code-wrap{margin:1rem 0;border:1px solid var(--line);border-radius:10px;overflow:hidden;background:var(--code)}
.code-head{display:flex;justify-content:space-between;align-items:center;padding:.2rem .6rem;font:.78rem var(--sans);
color:var(--muted);border-bottom:1px solid var(--line)}
.copy-btn{font-size:.75rem;padding:.1rem .6rem}
pre{margin:0;overflow:auto}pre.code{padding:.8rem 1rem;font:.86rem/1.5 var(--mono)}pre code{background:none;padding:0}
.tok-kw{color:#8E3B9E;font-weight:600}.tok-str{color:#0B7A3E}.tok-com{color:var(--muted);font-style:italic}.tok-num{color:#B45309}
:root[data-theme=dark] .tok-kw{color:#D6A3F0}:root[data-theme=dark] .tok-str{color:#7EE2A8}
.table-scroll{overflow-x:auto;margin:1rem 0}
table{border-collapse:collapse;font:.92rem/1.45 var(--sans)}th,td{border:1px solid var(--line);padding:.35rem .6rem;vertical-align:top}
th{background:var(--side)}.al-center{text-align:center}.al-right{text-align:right}
blockquote{margin:1rem 0;padding:.6rem 1rem;border-left:4px solid var(--line);background:var(--card);border-radius:0 10px 10px 0}
.callout-jargon{border-left-color:var(--amber)}.callout-agent{border-left-color:var(--accent);font-family:var(--sans);font-size:.95rem}
.alert{margin:1rem 0;padding:.6rem 1rem;border-radius:10px;border:1px solid var(--line);background:var(--card)}
.alert-title{font:700 .85rem var(--sans);text-transform:uppercase;margin:0 0 .3rem}
.alert-note .alert-title,.alert-tip .alert-title{color:var(--accent)}.alert-warning .alert-title,.alert-caution .alert-title{color:var(--err)}
.alert-important .alert-title{color:var(--amber)}
.math-inline{font-family:"Cambria Math","STIX Two Math",var(--serif);white-space:nowrap}
.math-display{font-family:"Cambria Math","STIX Two Math",var(--serif);text-align:center;margin:1rem 0;font-size:1.1em;overflow-x:auto}
.math-raw{font-size:.85em}.mfn,.m-rm,.m-tx{font-style:normal}.m-it{font-style:italic}.m-bf{font-weight:700}.m-tt{font-family:var(--mono)}
.m-ovl{text-decoration:overline}
img{max-width:100%}.md-img,.nb-plot,.nb-svg,.mermaid-img{cursor:zoom-in;border-radius:8px;background:#fff}
figure.mermaid{margin:1rem 0;overflow-x:auto}.mermaid-src summary{font-size:.85rem;color:var(--muted);cursor:pointer}
.mermaid-card pre,.mermaid-src pre{background:var(--code);padding:.6rem;border-radius:8px;font:.8rem var(--mono)}
.repo-path{font-size:.8em}.blocked-link,.blocked-img{text-decoration:line-through;color:var(--muted)}
.nb-cell{margin:1rem 0}.nb-prompt{font:.75rem var(--mono);color:var(--muted)}
.nb-outputs{border-left:3px solid var(--line);padding-left:.7rem}
.nb-out,.nb-raw{font:.82rem/1.45 var(--mono);background:var(--card);padding:.5rem;border-radius:6px;white-space:pre-wrap}
.nb-error{font:.82rem var(--mono);background:var(--card);border:2px solid var(--err);padding:.5rem;border-radius:6px;white-space:pre-wrap}
.output-fold summary{cursor:pointer;font-size:.85rem;color:var(--muted)}
.cmd-pill code{cursor:copy}
.toc{position:sticky;top:4rem;align-self:start;font-size:.85rem;max-height:calc(100vh - 5rem);overflow:auto}
.toc ul{list-style:none;padding:0;margin:0}.toc-l3{padding-left:.8rem}.toc a{text-decoration:none;color:var(--muted)}
.toc-title{font-weight:700;margin:0 0 .4rem}
.site-footer{max-width:90rem;margin:2rem auto;padding:1rem;color:var(--muted);font-size:.85rem;border-top:1px solid var(--line)}
dialog{border:1px solid var(--line);border-radius:14px;background:var(--card);color:var(--ink);max-width:min(52rem,94vw);width:100%}
dialog::backdrop{background:rgba(10,12,16,.55)}#lightbox img{display:block;margin:0 auto 1rem;background:#fff}
.search-box input{width:100%;font-size:1.1rem;padding:.6rem .8rem;border:1px solid var(--line);border-radius:10px;
background:var(--bg);color:var(--ink)}
.chips{display:flex;flex-wrap:wrap;gap:.35rem;margin:.6rem 0}.chips button{border:1px solid var(--line);border-radius:999px;
background:var(--side);padding:.15rem .6rem;font-size:.82rem}.chips button[aria-pressed=true]{background:var(--accent);color:var(--card)}
.search-results{list-style:none;padding:0;max-height:60vh;overflow:auto}.search-results li{padding:.5rem 0;border-bottom:1px solid var(--line)}
.search-results .cat{font-size:.75rem;color:var(--muted);margin-left:.4rem}.search-results p{margin:.2rem 0 0;font-size:.88rem;color:var(--muted)}
mark{background:var(--mark);color:inherit}.search-status{font-size:.85rem;color:var(--muted)}
.hero h1{font-size:2.4rem;margin:.2rem 0}.lede{font-family:var(--serif);font-size:1.15rem;max-width:62ch}
.navigator{background:var(--card);border:1px solid var(--line);border-radius:16px;padding:1rem 1.2rem;margin:1.5rem 0}
.pills{display:flex;flex-wrap:wrap;gap:.4rem}.pill[aria-pressed=true]{background:var(--accent);color:var(--card)}
.q{font-weight:600;margin:.8rem 0 .3rem}.playlist{margin-top:1rem}.playlist ol{padding-left:1.3rem}
.done-mark{color:var(--accent);margin-left:.3rem}
.cards{display:grid;grid-template-columns:repeat(auto-fill,minmax(15rem,1fr));gap:1rem}
.card{display:block;background:var(--card);border:1px solid var(--line);border-radius:14px;padding:1rem;text-decoration:none;color:var(--ink)}
.card h3{margin:.1rem 0 .4rem;color:var(--accent)}.card-soon{opacity:.75}.soon{font-size:.85rem;color:var(--amber)}
.graph-tools{display:flex;gap:1rem;align-items:center;margin:.6rem 0}.legend span{margin-right:.8rem;font-size:.82rem}
.legend i{display:inline-block;width:.8rem;height:.8rem;border-radius:50%;margin-right:.3rem;vertical-align:middle}
.lg0{background:#7C3AED}.lg1{background:#B45309}.lg2{background:#0F6B6E}.lg3{background:#2563EB}.lg4{background:#15803D}
.lg5{background:#BE185D}.lg6{background:#525E6B}
.graph-wrap{display:grid;grid-template-columns:minmax(0,1fr) 16rem;gap:1rem}
#graph-canvas{width:100%;height:640px;background:var(--card);border:1px solid var(--line);border-radius:14px;cursor:grab}
.graph-card{background:var(--side);border-radius:12px;padding:.8rem;font-size:.88rem;overflow:auto;max-height:640px}
@media (max-width:1100px){.layout{grid-template-columns:15rem minmax(0,1fr)}.toc{display:none}}
@media (max-width:760px){.layout{grid-template-columns:1fr}.sidebar{position:static;max-height:none}.graph-wrap{grid-template-columns:1fr}}
@media print{.topbar,.sidebar,.toc,.lesson-nav,.mark-done,dialog,.copy-btn{display:none}.layout{display:block}body{background:#fff;color:#000}}
"""

PORTAL_JS = r"""/* hyq portal: theme, copy, lightbox, progress trail, lazy search, navigator, canvas graph.
   Builds DOM with createElement + textContent only, so indexed text can never become markup. */
(function () {
  'use strict';
  var doc = document, root = doc.body.getAttribute('data-root') || '';
  function $(s, e) { return (e || doc).querySelector(s); }
  function $$(s, e) { return Array.prototype.slice.call((e || doc).querySelectorAll(s)); }
  function el(tag, cls, txt) { var e = doc.createElement(tag); if (cls) e.className = cls; if (txt != null) e.textContent = txt; return e; }
  var store = {
    get: function (k, d) { try { var v = localStorage.getItem(k); return v === null ? d : JSON.parse(v); } catch (e) { return d; } },
    set: function (k, v) { try { localStorage.setItem(k, JSON.stringify(v)); } catch (e) {} }
  };
  var data = {};
  try { data = JSON.parse($('#hyq-page-data').textContent); } catch (e) {}

  /* theme + font */
  var html = doc.documentElement;
  function applyPrefs() {
    var t = store.get('hyq_theme', null), f = store.get('hyq_font', null);
    if (t) html.setAttribute('data-theme', t);
    if (f) html.setAttribute('data-font', f);
  }
  applyPrefs();
  var tt = $('#theme-toggle');
  if (tt) tt.addEventListener('click', function () {
    var cur = html.getAttribute('data-theme') ||
      (window.matchMedia && matchMedia('(prefers-color-scheme: dark)').matches ? 'dark' : 'light');
    store.set('hyq_theme', cur === 'dark' ? 'light' : 'dark'); applyPrefs();
  });
  var ft = $('#font-toggle');
  if (ft) ft.addEventListener('click', function () {
    store.set('hyq_font', html.getAttribute('data-font') === 'sans' ? 'serif' : 'sans'); applyPrefs();
  });

  /* copy buttons */
  function copy(text, btn) {
    function ok() { var o = btn.textContent; btn.textContent = 'Copied!'; setTimeout(function () { btn.textContent = o; }, 1200); }
    function fallback() {
      var ta = el('textarea'); ta.value = text; ta.setAttribute('readonly', ''); doc.body.appendChild(ta); ta.select();
      try { doc.execCommand('copy'); ok(); } catch (e) {} doc.body.removeChild(ta);
    }
    if (navigator.clipboard && navigator.clipboard.writeText) navigator.clipboard.writeText(text).then(ok, fallback);
    else fallback();
  }
  $$('.code-wrap').forEach(function (w) {
    var b = el('button', 'copy-btn', 'Copy'); b.type = 'button';
    b.addEventListener('click', function () { copy($('pre', w).textContent, b); });
    $('.code-head', w).appendChild(b);
  });
  $$('.copy-pill').forEach(function (c) { c.addEventListener('click', function () { copy(c.textContent, c); }); });

  /* lightbox */
  var lb = $('#lightbox');
  $$('img.md-img,img.nb-plot,img.nb-svg,img.mermaid-img').forEach(function (img) {
    img.addEventListener('click', function () {
      if (!lb || !lb.showModal) return;
      var big = $('img', lb); big.src = img.src; big.alt = img.alt; lb.showModal();
    });
  });
  if (lb) {
    $('#lightbox-close').addEventListener('click', function () { lb.close(); });
    lb.addEventListener('click', function (e) { if (e.target === lb) lb.close(); });
  }

  /* progress trail */
  var lessons = data.lessons || [];
  function progress() { var p = store.get('hyq_progress_v1', []); return Array.isArray(p) ? p : []; }
  function paintTrail() {
    var p = progress(), n = 0;
    lessons.forEach(function (k) { if (p.indexOf(k) >= 0) n++; });
    var c = $('#trail-count'), t = $('#trail-total'), f = $('#trail-fill');
    if (c) c.textContent = String(n);
    if (t) t.textContent = String(lessons.length || 9);
    if (f) f.className = n ? 'p' + Math.min(9, Math.round(9 * n / (lessons.length || 9))) : '';
    var b = $('#mark-done');
    if (b) {
      var done = p.indexOf(data.key) >= 0;
      b.setAttribute('aria-pressed', done ? 'true' : 'false');
      b.textContent = done ? 'Completed ✓' : 'Mark completed';
    }
    paintPlaylist();
  }
  var md = $('#mark-done');
  if (md) md.addEventListener('click', function () {
    var p = progress(), i = p.indexOf(data.key);
    if (i >= 0) p.splice(i, 1); else p.push(data.key);
    store.set('hyq_progress_v1', p); paintTrail();
  });
  var tr = $('#trail-reset');
  if (tr) tr.addEventListener('click', function () { store.set('hyq_progress_v1', []); paintTrail(); });

  /* guided navigator (index only) */
  function paintPlaylist() {
    var box = $('#playlist');
    if (!box || !data.playlists) return;
    var who = store.get('hyq_persona', null), os = store.get('hyq_os', null);
    $$('[data-persona]').forEach(function (b) { b.setAttribute('aria-pressed', b.getAttribute('data-persona') === who ? 'true' : 'false'); });
    $$('[data-os]').forEach(function (b) { b.setAttribute('aria-pressed', b.getAttribute('data-os') === os ? 'true' : 'false'); });
    // F5c: localStorage is user-writable; accept only own keys of the shipped tables ("toString" etc. are not)
    var own = function (o, k) { return typeof k === 'string' && !!o && Object.prototype.hasOwnProperty.call(o, k); };
    if (!own(data.playlists, who) || !own(data.machines, os)) return;
    while (box.firstChild) box.removeChild(box.firstChild);
    var m = data.machines[os] || {}, items = data.playlists[who] || [], p = progress(), mins = 0;
    box.appendChild(el('h3', null, 'Your path: ' + data.persona_names[who] + ' on ' + data.machine_names[os]));
    var step = el('p');
    if (m.href) { var a = el('a', null, 'Step 1: open your install chapter'); a.href = root + m.href; step.appendChild(a); }
    else step.textContent = 'Step 1: the install guide arrives in r028b. Meanwhile, from the repository root run:';
    box.appendChild(step);
    var cmd = el('code', 'copy-pill', m.cmd || ''); cmd.addEventListener('click', function () { copy(cmd.textContent, cmd); });
    box.appendChild(cmd);
    if (!items.length) { box.appendChild(el('p', null, 'The lessons for this path are being written (r028c–r028d).')); return; }
    var ol = el('ol');
    items.forEach(function (it) {
      var li = el('li'), a = el('a', null, it.t); a.href = root + it.u; li.appendChild(a);
      li.appendChild(el('span', 'cat', ' · ~' + it.m + ' min'));
      if (p.indexOf(it.k) >= 0) li.appendChild(el('span', 'done-mark', '✓'));
      mins += it.m; ol.appendChild(li);
    });
    box.appendChild(ol);
    box.appendChild(el('p', 'cat', 'About ' + mins + ' minutes of reading in total. Take breaks!'));
  }
  $$('[data-persona]').forEach(function (b) { b.addEventListener('click', function () { store.set('hyq_persona', b.getAttribute('data-persona')); paintPlaylist(); }); });
  $$('[data-os]').forEach(function (b) { b.addEventListener('click', function () { store.set('hyq_os', b.getAttribute('data-os')); paintPlaylist(); }); });
  paintTrail();

  /* lazy assets: inserted only when needed; .js (not fetch) so file:// can work [UNTESTED IN BROWSER] */
  function lazy(name, global, cb) {
    if (window[global]) return cb(window[global]);
    var s = el('script'); s.src = root + 'assets/' + name;
    s.onload = function () { cb(window[global] || null); };
    s.onerror = function () { cb(null); };
    doc.head.appendChild(s);
  }

  /* search */
  var sd = $('#search-dialog'), si = $('#search-input'), sr = $('#search-results'), ss = $('#search-status');
  var cats = ['All', 'Manual', 'Install', 'Glossary', 'Wiki', 'Tutorial', 'Examples'], cat = 'All', index = null;
  if ($('#search-chips')) cats.forEach(function (c) {
    var b = el('button', null, c); b.type = 'button'; b.setAttribute('aria-pressed', c === cat ? 'true' : 'false');
    b.addEventListener('click', function () { cat = c; $$('#search-chips button').forEach(function (x) { x.setAttribute('aria-pressed', x === b ? 'true' : 'false'); }); run(); });
    $('#search-chips').appendChild(b);
  });
  function openSearch() {
    if (!sd || !sd.showModal) return;
    sd.showModal(); si.focus();
    if (!index) { ss.textContent = 'Loading the search index…'; lazy('search_index.js', 'HYQ_SEARCH_INDEX', function (ix) { index = ix ? ix.docs : []; ss.textContent = ix ? '' : 'The search index could not be loaded.'; run(); }); }
  }
  function highlightInto(node, text, toks) {
    var low = text.toLowerCase(), pos = 0;
    while (pos < text.length) {
      var best = -1, len = 0;
      toks.forEach(function (t) { var i = low.indexOf(t, pos); if (i >= 0 && (best < 0 || i < best)) { best = i; len = t.length; } });
      if (best < 0) { node.appendChild(doc.createTextNode(text.slice(pos))); break; }
      node.appendChild(doc.createTextNode(text.slice(pos, best)));
      node.appendChild(el('mark', null, text.slice(best, best + len)));
      pos = best + len;
    }
  }
  function score(d, toks) {
    var s = 0, t = d.t.toLowerCase(), h = (d.h || '').toLowerCase(), kw = ' ' + d.kw + ' ', syms = (d.s || []).map(function (x) { return x.toLowerCase(); });
    for (var i = 0; i < toks.length; i++) {
      var q = toks[i], hit = 0;
      if (syms.indexOf(q) >= 0 || syms.some(function (x) { return x.split('.').pop() === q; })) hit += 50;
      if (t.indexOf(q) === 0 || t.indexOf(' ' + q) >= 0) hit += 25;
      if (h.indexOf(q) === 0 || h.indexOf(' ' + q) >= 0) hit += 15;
      if (kw.indexOf(' ' + q) >= 0) hit += 5;
      if (!hit) return 0;
      s += hit;
    }
    return s;
  }
  function run() {
    if (!index || !sr) return;
    while (sr.firstChild) sr.removeChild(sr.firstChild);
    var toks = si.value.toLowerCase().split(/[^a-z0-9_.]+/).filter(function (x) { return x.length > 1; });
    if (!toks.length) { ss.textContent = index.length + ' sections indexed. Type to search.'; return; }
    var hits = [];
    index.forEach(function (d) { if (cat !== 'All' && d.c !== cat) return; var s = score(d, toks); if (s) hits.push([s, d]); });
    hits.sort(function (a, b) { return b[0] - a[0]; });
    ss.textContent = hits.length + ' result' + (hits.length === 1 ? '' : 's');
    hits.slice(0, 25).forEach(function (h) {
      var d = h[1], li = el('li'), a = el('a'); a.href = root + d.u;
      a.textContent = d.h && d.h !== d.t ? d.t + ' — ' + d.h : d.t; li.appendChild(a);
      li.appendChild(el('span', 'cat', d.c + ' · Level ' + d.l));
      var p = el('p'), b = d.b || '', at = Math.max(0, b.toLowerCase().indexOf(toks[0]) - 60);
      highlightInto(p, (at ? '…' : '') + b.slice(at, at + 220), toks); li.appendChild(p); sr.appendChild(li);
    });
  }
  if (si) si.addEventListener('input', run);
  var so = $('#search-open'); if (so) so.addEventListener('click', openSearch);
  doc.addEventListener('keydown', function (e) {
    var tag = (e.target && e.target.tagName) || '';
    if ((e.key === '/' && tag !== 'INPUT' && tag !== 'TEXTAREA') || ((e.metaKey || e.ctrlKey) && e.key.toLowerCase() === 'k')) { e.preventDefault(); openSearch(); }
  });

  /* knowledge graph */
  var cv = $('#graph-canvas');
  if (cv) lazy('graph.js', 'HYQ_GRAPH', function (g) { if (g) graph(cv, g); });
  function graph(cv, g) {
    var ctx = cv.getContext('2d'), colors = ['#7C3AED', '#B45309', '#0F6B6E', '#2563EB', '#15803D', '#BE185D', '#525E6B'];
    var N = g.nodes, E = g.edges, view = { x: 0, y: 0, k: 0.8 }, hover = -1, sel = -1, drag = null, filter = '';
    var inb = N.map(function () { return []; }), out = N.map(function () { return []; });
    E.forEach(function (e) { out[e[0]].push(e[1]); inb[e[1]].push(e[0]); });
    var lg = $('#graph-legend');
    if (lg) g.categories.forEach(function (c, i) { var s = el('span'); s.appendChild(el('i', 'lg' + i)); s.appendChild(doc.createTextNode(c)); lg.appendChild(s); });
    function size() { var r = cv.getBoundingClientRect(), d = window.devicePixelRatio || 1; cv.width = r.width * d; cv.height = r.height * d; ctx.setTransform(d, 0, 0, d, 0, 0); draw(); }
    function tx(n) { return [n.x * view.k + view.x, n.y * view.k + view.y]; }
    function visible(i) { return !filter || N[i].t.toLowerCase().indexOf(filter) >= 0; }
    function draw() {
      var r = cv.getBoundingClientRect(); ctx.clearRect(0, 0, r.width, r.height);
      var focus = sel >= 0 ? sel : hover, near = {};
      if (focus >= 0) { near[focus] = 1; out[focus].concat(inb[focus]).forEach(function (j) { near[j] = 1; }); }
      ctx.lineWidth = 1;
      E.forEach(function (e) {
        if (!visible(e[0]) || !visible(e[1])) return;
        var a = tx(N[e[0]]), b = tx(N[e[1]]), on = focus >= 0 && (e[0] === focus || e[1] === focus);
        ctx.strokeStyle = on ? '#B45309' : 'rgba(120,130,140,0.25)'; ctx.beginPath(); ctx.moveTo(a[0], a[1]); ctx.lineTo(b[0], b[1]); ctx.stroke();
      });
      ctx.font = '12px system-ui, sans-serif';
      N.forEach(function (n, i) {
        if (!visible(i)) return;
        var p = tx(n), dim = focus >= 0 && !near[i];
        ctx.globalAlpha = dim ? 0.25 : 1; ctx.fillStyle = colors[g.categories.indexOf(n.c)] || '#525E6B';
        ctx.beginPath(); ctx.arc(p[0], p[1], i === focus ? 8 : 6, 0, 6.2832); ctx.fill();
        if (view.k > 0.55 || near[i]) { ctx.fillStyle = getComputedStyle(doc.body).color; ctx.fillText(n.t.slice(0, 34), p[0] + 9, p[1] + 4); }
      });
      ctx.globalAlpha = 1;
    }
    function pick(ev) {
      var r = cv.getBoundingClientRect(), x = ev.clientX - r.left, y = ev.clientY - r.top, best = -1, bd = 144;
      N.forEach(function (n, i) { if (!visible(i)) return; var p = tx(n), d = (p[0] - x) * (p[0] - x) + (p[1] - y) * (p[1] - y); if (d < bd) { bd = d; best = i; } });
      return best;
    }
    function card(i) {
      var c = $('#graph-card'); while (c.firstChild) c.removeChild(c.firstChild);
      if (i < 0) { c.appendChild(el('p', null, 'Click a node.')); return; }
      var n = N[i]; c.appendChild(el('h3', null, n.t)); c.appendChild(el('p', 'cat', n.c + ' · Level ' + n.l));
      var open = el('a', 'nav-card', 'Open page'); open.href = root + n.u; c.appendChild(open);
      [['Prerequisites (inbound)', inb[i]], ['Where to go next (outbound)', out[i]]].forEach(function (s) {
        c.appendChild(el('h4', null, s[0] + ' · ' + s[1].length)); var ul = el('ul');
        s[1].slice(0, 30).forEach(function (j) { var li = el('li'), a = el('a', null, N[j].t); a.href = root + N[j].u; li.appendChild(a); ul.appendChild(li); });
        c.appendChild(ul);
      });
    }
    cv.addEventListener('mousedown', function (ev) { var i = pick(ev); drag = { i: i, x: ev.clientX, y: ev.clientY, moved: false }; });
    window.addEventListener('mousemove', function (ev) {
      if (!drag) { var h = pick(ev); if (h !== hover) { hover = h; draw(); } return; }
      var dx = ev.clientX - drag.x, dy = ev.clientY - drag.y; drag.x = ev.clientX; drag.y = ev.clientY;
      if (Math.abs(dx) + Math.abs(dy) > 1) drag.moved = true;
      if (drag.i >= 0) { N[drag.i].x += dx / view.k; N[drag.i].y += dy / view.k; } else { view.x += dx; view.y += dy; }
      draw();
    });
    window.addEventListener('mouseup', function (ev) { if (drag && !drag.moved) { sel = pick(ev); card(sel); draw(); } drag = null; });
    cv.addEventListener('wheel', function (ev) {
      ev.preventDefault(); var r = cv.getBoundingClientRect(), x = ev.clientX - r.left, y = ev.clientY - r.top;
      var k = Math.min(3, Math.max(0.2, view.k * (ev.deltaY < 0 ? 1.1 : 0.9)));
      view.x = x - (x - view.x) * k / view.k; view.y = y - (y - view.y) * k / view.k; view.k = k; draw();
    }, { passive: false });
    var gf = $('#graph-filter'); if (gf) gf.addEventListener('input', function () { filter = gf.value.toLowerCase(); draw(); });
    window.addEventListener('resize', size); size();
  }
})();
"""


if __name__ == "__main__":
    sys.exit(main())
