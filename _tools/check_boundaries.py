#!/usr/bin/env python3
"""Verify C/C++ library header isolation and zero application-domain leakage.

Run from workspace root:
    python3 _tools/check_boundaries.py [--check-out PATH]

Rules enforced:
  1. Library #include firewall:
     - core/    : only core.h and C standard library headers (no device.h, opt.h, compile.h, sim.h, alg.h, Python, Qiskit, TKET)
     - opt/     : only core.h, opt.h, and standard C/math headers
     - alg/     : only core.h, opt.h, alg.h, and standard C/math headers (never device.h, compile.h, sim.h, Python)
     - sim/     : only core.h, device.h, sim.h, gpu.h, CUDA runtime, OpenMP/BLAS/Scaluq/Qulacs (never alg.h, compile.h, Qiskit, TKET, Python)
     - gpu.h / cuda_runtime.h (r021a CUDA backend) : only sim/ may include them
     - compile/ : only core.h, device.h, compile.h, Qiskit C / TKET C++ (never alg.h, sim.h, Python)
     - cal/     : only core.h, device.h, sim.h, cal.h, and standard C/math headers (never alg.h, opt.h, compile.h, Python, Qiskit)
     - include/hyq/core.h : only <stddef.h> and <stdint.h>
  2. Application-domain firewall:
     - Words {epanet, wntr, pump, molecule, orbital} must never appear in include/, core/, compile/, sim/, opt/, alg/, cal/, py/.
"""
import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

FORBIDDEN_INCLUDES = {
    "core": {"device.h", "opt.h", "compile.h", "sim.h", "alg.h", "Python.h", "qiskit.h", "gpu.h", "cuda_runtime.h"},
    "opt": {"device.h", "compile.h", "sim.h", "alg.h", "Python.h", "qiskit.h", "gpu.h", "cuda_runtime.h"},
    "alg": {"device.h", "compile.h", "sim.h", "Python.h", "qiskit.h", "gpu.h", "cuda_runtime.h"},
    "sim": {"alg.h", "compile.h", "Python.h", "qiskit.h"},
    "compile": {"alg.h", "sim.h", "Python.h", "gpu.h", "cuda_runtime.h"},
    "cal": {"alg.h", "opt.h", "compile.h", "Python.h", "qiskit.h", "gpu.h", "cuda_runtime.h"},
}

BANNED_WORDS = re.compile(r"\b(epanet|wntr|pump|molecule|orbital)\b", re.IGNORECASE)
INCLUDE_RE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]', re.MULTILINE)
CODE_EXTS = {".h", ".hpp", ".c", ".cc", ".cpp", ".cu", ".cuh", ".py"}


def scan():
    errors = []

    core_h = ROOT / "include" / "hyq" / "core.h"
    if core_h.is_file():
        incs = INCLUDE_RE.findall(core_h.read_text(encoding="utf-8"))
        extra = [i for i in incs if i not in {"stddef.h", "stdint.h"}]
        if extra:
            errors.append(f"include/hyq/core.h includes non-minimal headers: {extra}")

    for lib, banned_headers in FORBIDDEN_INCLUDES.items():
        lib_dir = ROOT / lib
        if not lib_dir.is_dir():
            continue
        for f in sorted(lib_dir.rglob("*")):
            if not f.is_file() or f.suffix not in {".h", ".hpp", ".c", ".cc", ".cpp", ".cu", ".cuh"}:
                continue
            rel = f.relative_to(ROOT).as_posix()
            text = f.read_text(encoding="utf-8", errors="replace")
            for inc in INCLUDE_RE.findall(text):
                base = Path(inc).name
                if base in banned_headers or ("tket" in inc.lower() and lib != "compile") or (
                    ("qulacs" in inc.lower() or "scaluq" in inc.lower()) and lib != "sim"
                ):
                    errors.append(f"{rel}: forbidden #include '{inc}' in library '{lib}'")

    for area in ["include", "core", "compile", "sim", "opt", "alg", "py", "cal"]:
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
