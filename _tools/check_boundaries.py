#!/usr/bin/env python3
"""Verify C/C++/Python library isolation, sibling track firewalls, and zero domain leakage.

Run from workspace root:
    python3 _tools/check_boundaries.py [--check-out PATH]

Rules enforced:
  1. Library #include firewall (gate-model track):
     - core/    : only core.h and C standard library headers (no device.h, opt.h, compile.h, sim.h, alg.h, Python, Qiskit, TKET)
     - opt/     : only core.h, opt.h, opt_ext.h (r025a), and standard C/math headers (never grad.h or any alg-layer header)
     - alg/     : only core.h, opt.h, opt_ext.h, alg.h and the alg-layer headers (primitives.h, grad.h, ...), and standard
                  C/math headers (never device.h, compile.h, sim.h, Python)
     - sim/     : only core.h, device.h, sim.h, gpu.h, CUDA runtime, OpenMP/BLAS/Scaluq/Qulacs (never alg.h, compile.h, Qiskit, TKET, Python)
     - gpu.h / cuda_runtime.h (r021a CUDA backend) : only sim/ and ising/ may include cuda_runtime.h; only sim/ may include gpu.h
     - compile/ : only core.h, device.h, compile.h, Qiskit C / TKET C++ (never alg.h, sim.h, Python)
     - cal/     : only core.h, device.h, sim.h, cal.h, and standard C/math headers (never alg.h, opt.h, compile.h, Python, Qiskit)
     - include/hyq/core.h : only <stddef.h> and <stdint.h>
     - include/hyq/opt_ext.h (r025a, Layer A) : only core.h and opt.h
     - include/hyq/grad.h (r025b, Layer B)    : only core.h, opt.h, opt_ext.h and primitives.h
     - core/, sim/, compile/, cal/ never include opt_ext.h or grad.h
  2. Bidirectional sibling firewall (Phase 14 qising track):
     - include/qising/core.h : only <stddef.h> and <stdint.h>; no include/qising/*.h may include hyq/*, Python.h, qiskit.h, or CUDA headers
     - ising/   : forbid hyq/*, bare "core.h" (must use "qising/core.h"), gate-model headers, Python.h, qiskit.h, tket, qulacs, scaluq
     - Gate-model areas (include/hyq, core, compile, sim, opt, alg, cal): forbid qising/*, solvers.h, cusparse.h, cublas_v2.h
     - Python sibling firewall: forbid import/from hyq in py/qising/ and import/from qising in py/hyq/
  3. Application-domain firewall:
     - Words {epanet, wntr, pump, molecule, orbital} must never appear in include/, core/, compile/, sim/, opt/, alg/, cal/, py/, ising/.
"""
import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

FORBIDDEN_INCLUDES = {
    "core": {"device.h", "opt.h", "compile.h", "sim.h", "alg.h", "Python.h", "qiskit.h", "gpu.h", "cuda_runtime.h",
             "opt_ext.h", "grad.h", "dqe.h", "cut.h"},
    "opt": {"device.h", "compile.h", "sim.h", "alg.h", "Python.h", "qiskit.h", "gpu.h", "cuda_runtime.h",
            "grad.h", "qaoa.h", "shadows.h", "primitives.h", "ansatz.h", "excited.h", "adaptive.h", "dqe.h", "cut.h",
            "cal.h"},
    "alg": {"device.h", "compile.h", "sim.h", "Python.h", "qiskit.h", "gpu.h", "cuda_runtime.h"},
    "sim": {"alg.h", "compile.h", "Python.h", "qiskit.h", "opt_ext.h", "grad.h", "dqe.h", "cut.h"},
    "compile": {"alg.h", "sim.h", "Python.h", "gpu.h", "cuda_runtime.h", "opt_ext.h", "grad.h", "dqe.h", "cut.h"},
    "cal": {"alg.h", "opt.h", "compile.h", "Python.h", "qiskit.h", "gpu.h", "cuda_runtime.h", "opt_ext.h", "grad.h",
            "dqe.h", "cut.h"},
}

GATE_FORBIDDEN_QISING = {"solvers.h", "cusparse.h", "cublas_v2.h"}
ISING_FORBIDDEN_HEADERS = {
    "device.h", "opt.h", "compile.h", "sim.h", "alg.h", "cal.h",
    "qaoa.h", "gpu.h", "shadows.h", "primitives.h", "ansatz.h",
    "excited.h", "adaptive.h", "Python.h", "qiskit.h", "opt_ext.h", "grad.h", "dqe.h", "cut.h",
}
QISING_HDR_FORBIDDEN_CUDA = {"cuda_runtime.h", "cusparse.h", "cublas_v2.h"}

BANNED_WORDS = re.compile(r"\b(epanet|wntr|pump|molecule|orbital)\b", re.IGNORECASE)
INCLUDE_RE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]', re.MULTILINE)
PY_IMPORT_HYQ_RE = re.compile(r"^\s*(?:from|import)\s+hyq(?:\b|\.)", re.MULTILINE)
PY_IMPORT_QISING_RE = re.compile(r"^\s*(?:from|import)\s+qising(?:\b|\.)", re.MULTILINE)
C_EXTS = {".h", ".hpp", ".c", ".cc", ".cpp", ".cu", ".cuh"}
CODE_EXTS = C_EXTS | {".py"}


def scan():
    errors = []

    # Minimal-include checks for both core.h roots
    for rel_hdr in ("include/hyq/core.h", "include/qising/core.h"):
        core_h = ROOT / rel_hdr
        if core_h.is_file():
            incs = INCLUDE_RE.findall(core_h.read_text(encoding="utf-8"))
            extra = [i for i in incs if i not in {"stddef.h", "stdint.h"}]
            if extra:
                errors.append(f"{rel_hdr} includes non-minimal headers: {extra}")

    # r025a: include/hyq/opt_ext.h is Layer A (scalar / gradient only): it may include core.h and opt.h only
    opt_ext_h = ROOT / "include" / "hyq" / "opt_ext.h"
    if opt_ext_h.is_file():
        extra = [i for i in INCLUDE_RE.findall(opt_ext_h.read_text(encoding="utf-8")) if i not in {"core.h", "opt.h"}]
        if extra:
            errors.append(f"include/hyq/opt_ext.h includes headers beyond core.h / opt.h: {extra}")
    # r025b: include/hyq/grad.h is Layer B (circuit-aware): core.h, opt.h, opt_ext.h and primitives.h only
    grad_h = ROOT / "include" / "hyq" / "grad.h"
    if grad_h.is_file():
        allowed = {"core.h", "opt.h", "opt_ext.h", "primitives.h"}
        extra = [i for i in INCLUDE_RE.findall(grad_h.read_text(encoding="utf-8")) if i not in allowed]
        if extra:
            errors.append(f"include/hyq/grad.h includes headers beyond core.h / opt.h / opt_ext.h / primitives.h: {extra}")
    # r026a: include/hyq/dqe.h is alg-layer additive: core.h and primitives.h only
    dqe_h = ROOT / "include" / "hyq" / "dqe.h"
    if dqe_h.is_file():
        allowed = {"core.h", "primitives.h"}
        extra = [i for i in INCLUDE_RE.findall(dqe_h.read_text(encoding="utf-8")) if i not in allowed]
        if extra:
            errors.append(f"include/hyq/dqe.h includes headers beyond core.h / primitives.h: {extra}")
    # r027a: include/hyq/cut.h is alg-layer additive: core.h, opt.h, and primitives.h only
    cut_h = ROOT / "include" / "hyq" / "cut.h"
    if cut_h.is_file():
        allowed = {"core.h", "opt.h", "primitives.h"}
        extra = [i for i in INCLUDE_RE.findall(cut_h.read_text(encoding="utf-8")) if i not in allowed]
        if extra:
            errors.append(f"include/hyq/cut.h includes headers beyond core.h / opt.h / primitives.h: {extra}")

    # No include/qising/*.h may include hyq/*, Python.h, qiskit.h, or CUDA headers
    qising_inc = ROOT / "include" / "qising"
    if qising_inc.is_dir():
        for f in sorted(qising_inc.rglob("*")):
            if not f.is_file() or f.suffix not in C_EXTS:
                continue
            rel = f.relative_to(ROOT).as_posix()
            for inc in INCLUDE_RE.findall(f.read_text(encoding="utf-8", errors="replace")):
                parts = Path(inc).parts
                base = Path(inc).name
                if "hyq" in parts or base in {"Python.h", "qiskit.h"} or base in QISING_HDR_FORBIDDEN_CUDA:
                    errors.append(f"{rel}: forbidden #include '{inc}' in include/qising/")

    # Gate-model library firewalls (+ inbound qising firewall)
    for lib, banned_headers in FORBIDDEN_INCLUDES.items():
        lib_dir = ROOT / lib
        if not lib_dir.is_dir():
            continue
        for f in sorted(lib_dir.rglob("*")):
            if not f.is_file() or f.suffix not in C_EXTS:
                continue
            rel = f.relative_to(ROOT).as_posix()
            text = f.read_text(encoding="utf-8", errors="replace")
            for inc in INCLUDE_RE.findall(text):
                parts = Path(inc).parts
                base = Path(inc).name
                if (
                    base in banned_headers
                    or "qising" in parts
                    or base in GATE_FORBIDDEN_QISING
                    or ("tket" in inc.lower() and lib != "compile")
                    or (("qulacs" in inc.lower() or "scaluq" in inc.lower()) and lib != "sim")
                ):
                    errors.append(f"{rel}: forbidden #include '{inc}' in library '{lib}'")

    # include/hyq/ inbound qising firewall
    hyq_inc = ROOT / "include" / "hyq"
    if hyq_inc.is_dir():
        for f in sorted(hyq_inc.rglob("*")):
            if not f.is_file() or f.suffix not in C_EXTS:
                continue
            rel = f.relative_to(ROOT).as_posix()
            for inc in INCLUDE_RE.findall(f.read_text(encoding="utf-8", errors="replace")):
                parts = Path(inc).parts
                base = Path(inc).name
                if "qising" in parts or base in GATE_FORBIDDEN_QISING:
                    errors.append(f"{rel}: forbidden #include '{inc}' in include/hyq/")

    # ising/ outbound firewall
    ising_dir = ROOT / "ising"
    if ising_dir.is_dir():
        for f in sorted(ising_dir.rglob("*")):
            if not f.is_file() or f.suffix not in C_EXTS:
                continue
            rel = f.relative_to(ROOT).as_posix()
            for inc in INCLUDE_RE.findall(f.read_text(encoding="utf-8", errors="replace")):
                parts = Path(inc).parts
                base = Path(inc).name
                if (
                    "hyq" in parts
                    or inc == "core.h"
                    or base in ISING_FORBIDDEN_HEADERS
                    or "tket" in inc.lower()
                    or "qulacs" in inc.lower()
                    or "scaluq" in inc.lower()
                ):
                    errors.append(f"{rel}: forbidden #include '{inc}' in sibling library 'ising'")

    # Python sibling track firewall
    py_qising = ROOT / "py" / "qising"
    if py_qising.is_dir():
        for f in sorted(py_qising.rglob("*.py")):
            rel = f.relative_to(ROOT).as_posix()
            text = f.read_text(encoding="utf-8", errors="replace")
            if PY_IMPORT_HYQ_RE.search(text):
                errors.append(f"{rel}: forbidden 'hyq' import inside py/qising/")

    py_hyq = ROOT / "py" / "hyq"
    if py_hyq.is_dir():
        for f in sorted(py_hyq.rglob("*.py")):
            rel = f.relative_to(ROOT).as_posix()
            text = f.read_text(encoding="utf-8", errors="replace")
            if PY_IMPORT_QISING_RE.search(text):
                errors.append(f"{rel}: forbidden 'qising' import inside py/hyq/")

    # Domain-word firewall across all code areas (incl. ising/)
    for area in ["include", "core", "compile", "sim", "opt", "alg", "py", "cal", "ising"]:
        area_dir = ROOT / area
        if not area_dir.is_dir():
            continue
        for f in sorted(area_dir.rglob("*")):
            if not f.is_file() or f.suffix not in CODE_EXTS:
                continue
            rel = f.relative_to(ROOT).as_posix()
            for lineno, line in enumerate(f.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
                m = BANNED_WORDS.search(line)
                if m:
                    errors.append(f"{rel}:{lineno}: banned domain noun '{m.group(1)}'")

    return errors


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--check-out", type=Path, default=None, help="Optional ICM check.md output path")
    args = ap.parse_args()

    errors = scan()
    if errors:
        verdict = f"fail: {len(errors)} boundary violation(s); first: {errors[0]}"
        body = verdict + "\n\n" + "\n".join(f"- {e}" for e in errors) + "\n"
    else:
        verdict = "pass"
        body = "pass\n\nAll library #include boundaries and domain-word firewalls verified clean.\n"

    if args.check_out:
        args.check_out.parent.mkdir(parents=True, exist_ok=True)
        args.check_out.write_text(body, encoding="utf-8")

    print(body.strip())
    sys.exit(1 if errors else 0)


if __name__ == "__main__":
    main()
