#!/usr/bin/env python3
"""hyq_doctor.py: a friendly, stdlib-only health check for a hyq workspace (p028 v2 §4.1, r028a).

usage: python3 _tools/hyq_doctor.py [--root PATH] [--json] [--strict] [--skip-gpu]
                                    [--skip-qising] [--no-color] [--verbose]

Twelve checks (C01..C12) look at the platform, Python, the C toolchain, environment variables, the two
shared libraries (libhyq, libqising), the hardware configs, optional Python packages, the GPU, the ICM
workspace files and free disk space. The doctor never imports hyq or qising itself: each library is probed
in its own isolated child (`python -I -c PROBE <root>/py`), so a corrupt library or a crash shows up as a
failed check instead of killing the report, and hyq and qising never share an interpreter.

Exit codes (overall_status): 0 healthy, 1 strict_warn (no fail, >= 1 warn, --strict), 2 failure (any fail,
or bad flags). The doctor writes no files (H15): it only reads, and creates a temp file in build/ (or the
root) to test writability, which it removes at once.
"""
import argparse
import ctypes
import datetime
import json
import math
import os
import platform
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

SCHEMA_VERSION = "1.0"
SENTINEL = "HYQ_DOCTOR_JSON:"
TIMEOUT = 15.0
STATUSES = ("pass", "warn", "fail", "skip")
HYQ_ABI_EXPECTED = 3
QISING_ABI_EXPECTED = 1
REF_CONFIGS = ("ibmq-ourense-2019-09-29", "synthetic-eagle-14q", "synthetic-heron-14q")
GPU_TOKENS = {"", "0", "1"}  # H11: the values every HYQ_USE_GPU consumer (examples, tutorials) accepts
OPTIONAL_DISTS = ("numpy", "scipy", "matplotlib", "jupyterlab", "jupyter", "notebook", "nbconvert",
                  "qiskit", "ffsim", "dwave-ocean-sdk")

# ---------------------------------------------------------------------------------------------- child probes
# Each probe runs under `python -I -c PROBE <root>/py [args...]`. -I ignores PYTHONPATH and the current
# directory, so the probe puts <root>/py on sys.path itself (H10). It prints exactly one SENTINEL line.

HYQ_PROBE = r'''
import json, sys
sys.path.insert(0, sys.argv[1])
out = {}
def emit():
    sys.stdout.write("HYQ_DOCTOR_JSON:" + json.dumps(out, allow_nan=False) + "\n")
    sys.stdout.flush()
try:
    import hyq
    from hyq import _abi
    out["c05"] = {"hyq_abi": int(hyq.HYQ_ABI), "lib_abi": int(_abi.LIB_ABI),
                  "qising_isolated": "qising" not in sys.modules,
                  "libhyq_path": str(getattr(_abi.lib, "_name", ""))}
except BaseException as e:
    out["import_error"] = "%s: %s" % (type(e).__name__, e)
    emit()
    sys.exit(0)
try:
    c = hyq.Circuit(2, 0).h(0).cx(0, 1)
    zz = hyq.Observable([("ZZ", 1.0)])
    xx = hyq.Observable([("XX", 1.0)])
    p00 = hyq.Observable([("II", 0.25), ("ZI", 0.25), ("IZ", 0.25), ("ZZ", 0.25)])
    sim = hyq.NoiselessSim(seed=42)
    try:
        means, var, flags, _ = sim.eval_averages(c, [zz, xx, p00], shots=0)
        counts, cflags, _ = sim.eval_counts(c, shots=256)
    finally:
        sim.close()
    for h in (c, zz, xx, p00):
        if hasattr(h, "close"):
            h.close()
    out["c06"] = {"zz_mean": float(means[0]), "xx_mean": float(means[1]), "p00_mean": float(means[2]),
                  "exact_flags": int(flags), "counts_keys": sorted(int(k) for k in counts),
                  "counts_total": int(sum(counts.values())), "counts_flags": int(cflags),
                  "handle_closed": bool(sim.closed)}
except BaseException as e:
    out["c06_error"] = "%s: %s" % (type(e).__name__, e)
try:
    b = hyq.CalBundle.from_file(sys.argv[2])
    b.close()
    out["c07"] = {"calbundle_path": sys.argv[2], "bundle_closed": bool(b.closed)}
except BaseException as e:
    out["c07_error"] = "%s: %s" % (type(e).__name__, e)
out["qising_isolated_end"] = "qising" not in sys.modules
emit()
'''

QISING_PROBE = r'''
import json, sys
sys.path.insert(0, sys.argv[1])
out = {"hyq_isolated_start": "hyq" not in sys.modules}
def emit():
    sys.stdout.write("HYQ_DOCTOR_JSON:" + json.dumps(out, allow_nan=False) + "\n")
    sys.stdout.flush()
try:
    import qising
    out["qising_abi"] = int(qising.QISING_ABI)
    out["lib_abi"] = int(qising.abi_version())
    ctx = qising.Context()
    try:
        bqm = qising.BQM(ctx, [0.0, 0.0], {(0, 1): -1.0})
        try:
            r = qising.sample(ctx, bqm, backend="cpu_sa", num_reads=16, seed=1)
            out["min_energy"] = float(r.min_energy)
        finally:
            bqm.close()
    finally:
        ctx.close()
    out["handles_closed"] = bool(bqm.closed and ctx.closed)
    if sys.argv[2] == "gpu":
        g = qising.gpu_info()
        out["gpu_info"] = str(g)
except BaseException as e:
    out["error"] = "%s: %s" % (type(e).__name__, e)
out["hyq_isolated"] = "hyq" not in sys.modules
emit()
'''

GPU_PROBE = r'''
import json, shutil, subprocess, sys
sys.path.insert(0, sys.argv[1])
out = {"nvidia_smi": shutil.which("nvidia-smi") or "", "nvcc": shutil.which("nvcc") or ""}
def emit():
    sys.stdout.write("HYQ_DOCTOR_JSON:" + json.dumps(out, allow_nan=False) + "\n")
    sys.stdout.flush()
if out["nvidia_smi"]:
    try:
        p = subprocess.run([out["nvidia_smi"], "-L"], capture_output=True, text=True, timeout=10)
        out["smi_gpus"] = [l.strip() for l in p.stdout.splitlines() if l.strip().startswith("GPU")]
    except Exception as e:
        out["smi_error"] = str(e)
try:
    import hyq
    from hyq import gpu
    out["cuda_build"] = bool(gpu.HAVE_GPU_SYMBOLS)
    out["available"] = bool(hyq.gpu_available())
    out["gpu_info"] = str(hyq.gpu_info())
    if out["available"]:
        c = hyq.Circuit(2, 0).h(0).cx(0, 1)
        sim = hyq.GpuNoiselessSim()
        try:
            means, _, flags, _ = sim.eval_averages(c, [hyq.Observable([("ZZ", 1.0)])], shots=0)
        finally:
            sim.close()
        out["zz_mean"] = float(means[0])
        out["handle_closed"] = bool(sim.closed)
except BaseException as e:
    out["error"] = "%s: %s" % (type(e).__name__, e)
emit()
'''


def _tail(text, n=6):
    lines = [l for l in (text or "").splitlines() if l.strip()]
    return "\n".join(lines[-n:])[-1200:]


def run_probe(probe, root, args, env):
    """Run one isolated child. Returns (payload or None, info dict). Any nonzero return code, a timeout,
    or a missing / malformed sentinel line is a probe failure (H10)."""
    argv = [sys.executable, "-I", "-c", probe, str(Path(root) / "py")] + [str(a) for a in args]
    info = {"returncode": None}
    try:
        p = subprocess.run(argv, capture_output=True, text=True, timeout=TIMEOUT, env=env,
                           cwd=str(root), stdin=subprocess.DEVNULL)
    except subprocess.TimeoutExpired:
        info["error"] = "probe timed out after %.0f s" % TIMEOUT
        return None, info
    except OSError as e:
        info["error"] = "could not start probe: %s" % e
        return None, info
    info["returncode"] = p.returncode
    if p.returncode != 0:  # negative POSIX signal (-11 SIGSEGV) or positive Windows NTSTATUS (3221225477)
        info["error"] = "probe exited with code %d" % p.returncode
        info["stderr_tail"] = _tail(p.stderr)
        return None, info
    lines = [l for l in p.stdout.splitlines() if l.startswith(SENTINEL)]
    if len(lines) != 1:
        info["error"] = "probe printed %d result lines (expected 1)" % len(lines)
        info["stderr_tail"] = _tail(p.stderr)
        return None, info
    try:
        payload = json.loads(lines[0][len(SENTINEL):])
    except ValueError:
        info["error"] = "probe printed malformed JSON"
        return None, info
    if not isinstance(payload, dict):
        info["error"] = "probe JSON is not an object"
        return None, info
    return payload, info


# ------------------------------------------------------------------------------------------- the checks
def check(cid, category, required, status, summary, details=None, fix_tip=None):
    assert status in STATUSES
    return {"id": cid, "category": category, "required": required, "status": status, "duration_ms": 0.0,
            "summary": summary, "details": details or {}, "fix_tip": fix_tip}


def os_kind():
    s = platform.system()
    if s == "Darwin":
        return "macos"
    if s == "Windows":
        return "windows"
    if os.environ.get("SLURM_JOB_ID") or shutil.which("sbatch"):
        return "hpc"
    return "linux"


def build_tip():
    return {"macos": "Run `make all` in the repository root to build build/libhyq.dylib.",
            "linux": "Run `CC=gcc CXX=g++ make -j$(nproc) all` in the repository root.",
            "hpc": "Run `module load gcc && CC=gcc CXX=g++ make -j8 all` on a login node.",
            "windows": "See INSTALL.md Chapter 3 (WSL2 is the recommended path); then set HYQ_LIB to the "
                       "full path of libhyq.dll."}[os_kind()]


def is_wsl2():
    if os.environ.get("WSL_DISTRO_NAME"):
        return True
    try:
        return "microsoft" in Path("/proc/sys/kernel/osrelease").read_text().lower()
    except OSError:
        return False


def c01_platform(ctx):
    bits = ctypes.sizeof(ctypes.c_void_p) * 8
    names = [socket.gethostname(), platform.node(), os.environ.get("SLURM_CLUSTER_NAME", "")]
    forbidden = any("snellius" in (n or "").lower() for n in names)  # H13: exactly dispatch.py's guard
    d = {"system": platform.system(), "machine": platform.machine(), "pointer_bits": bits,
         "is_wsl2": is_wsl2(), "is_hpc_slurm": os_kind() == "hpc", "forbidden_host": forbidden}
    if bits != 64:
        return check("C01_platform", "platform", True, "fail", "This Python is %d-bit; hyq needs 64-bit (LP64) "
                     "pointers." % bits, d, "Install a 64-bit Python 3.11+ and re-run the doctor.")
    if forbidden:
        return check("C01_platform", "platform", True, "fail", "This host is a Snellius machine, which this "
                     "workspace never uses.", d, "Run hyq on your laptop, ALICE or DelftBlue instead.")
    notes = [n for n, on in (("WSL2", d["is_wsl2"]), ("Slurm cluster", d["is_hpc_slurm"])) if on]
    return check("C01_platform", "platform", True, "pass", "%s %s, 64-bit%s" % (
        d["system"], d["machine"], (" (" + ", ".join(notes) + ")") if notes else ""), d)


def c02_python(ctx):
    v = sys.version_info
    mods = ("ctypes", "sqlite3", "json", "http.server", "hashlib", "urllib.parse", "contextlib", "tempfile",
            "importlib.metadata")
    missing = []
    for m in mods:
        try:
            __import__(m)
        except ImportError:
            missing.append(m)
    d = {"python_version": platform.python_version(), "missing_modules": missing}
    if v < (3, 9) or "ctypes" in missing:
        return check("C02_python_stdlib", "python", True, "fail", "Python %s is too old or lacks ctypes." %
                     d["python_version"], d, "Install Python 3.11 or newer (python.org, Homebrew, or "
                     "`module load Python` on a cluster).")
    if missing or v < (3, 11):
        why = ("missing " + ", ".join(missing)) if missing else "3.9-3.10 works, but the fleet uses 3.11+"
        return check("C02_python_stdlib", "python", True, "warn", "Python %s: %s." % (d["python_version"], why),
                     d, "Python 3.11+ is the tested baseline; sqlite3 is optional (the job manifest falls "
                     "back to JSON).")
    return check("C02_python_stdlib", "python", True, "pass", "Python %s with every stdlib module the tools use."
                 % d["python_version"], d)


def c03_toolchain(ctx):
    cc = os.environ.get("CC") or shutil.which("clang") or shutil.which("gcc") or ""
    cxx = os.environ.get("CXX") or shutil.which("clang++") or shutil.which("g++") or ""
    cxx_path = shutil.which(cxx) if cxx else None
    d = {"cc": shutil.which(cc) if cc else None, "cxx": cxx_path, "openmp": False, "cxx_version": ""}
    tip = {"macos": "Run `xcode-select --install`; for OpenMP also `brew install libomp`.",
           "linux": "On Ubuntu run `sudo apt-get install build-essential`, then use `CC=gcc CXX=g++`.",
           "hpc": "Run `module load gcc` (or your site's GCC module) on the login node.",
           "windows": "Use WSL2 (INSTALL.md Chapter 3)."}[os_kind()]
    if not cxx_path:
        return check("C03_c_toolchain", "toolchain", False, "warn", "No C++ compiler found. A prebuilt libhyq "
                     "still works; you only need one to build.", d, tip)
    # One process: -v prints the compiler version on stderr while it compiles the Makefile's OpenMP probe.
    try:
        p = ctx["spawn"]([cxx_path, "-v", "-fopenmp", "-x", "c++", "-", "-o", os.devnull],
                         input="int main(){return 0;}", capture_output=True, text=True, timeout=TIMEOUT)
        d["openmp"] = p.returncode == 0
        d["cxx_version"] = next((l.strip() for l in p.stderr.splitlines() if " version " in l), "")[:200]
    except (OSError, subprocess.TimeoutExpired) as e:
        d["probe_error"] = str(e)
    if not d["openmp"]:
        return check("C03_c_toolchain", "toolchain", False, "warn", "Compiler found (%s) but -fopenmp does not "
                     "work, so libhyq builds single-threaded. That is fine for learning." % (
                         d["cxx_version"] or cxx_path), d, tip)
    return check("C03_c_toolchain", "toolchain", False, "pass", "%s with OpenMP." % (d["cxx_version"] or cxx_path), d)


def c04_env(ctx):
    env = os.environ
    keys = ("HYQ_LIB", "QISING_LIB", "HYQ_USE_GPU", "OMP_NUM_THREADS", "PYTHONPATH", "LD_LIBRARY_PATH")
    d = {k: env.get(k) for k in keys if env.get(k) is not None}
    if env.get("HYQ_LIB") and not Path(env["HYQ_LIB"]).is_file():
        return check("C04_env_vars", "environment", True, "fail", "HYQ_LIB points to %s, which does not exist, "
                     "so `import hyq` will fail." % env["HYQ_LIB"], d,
                     "Run `unset HYQ_LIB` to use build/libhyq.*, or point it at the real library file.")
    warns = []
    if env.get("QISING_LIB") and not Path(env["QISING_LIB"]).is_file():
        warns.append("QISING_LIB points to a missing file (`unset QISING_LIB`)")
    g = env.get("HYQ_USE_GPU")
    if g is not None and g.strip().lower() not in GPU_TOKENS:
        warns.append("HYQ_USE_GPU=%r is not one of '', '0', '1' (the values the examples read; "
                     "`export HYQ_USE_GPU=1` or `unset HYQ_USE_GPU`)" % g)
    mem = env.get("SLURM_MEM_PER_CPU", "")
    if mem.isdigit() and int(mem) > 3996:
        warns.append("SLURM_MEM_PER_CPU=%s MB is above DelftBlue's 3996 MB/CPU" % mem)
    if warns:
        return check("C04_env_vars", "environment", True, "warn", "; ".join(warns) + ".", d,
                     "Fix the variables named above in your shell profile or job script.")
    gpu_note = (" HYQ_USE_GPU=%s is read by examples and tutorials only (no library reads it)." % g) if g else ""
    return check("C04_env_vars", "environment", True, "pass", "Environment variables look consistent." + gpu_note, d)


def lib_candidates(root, stem, env_name):
    env = os.environ.get(env_name)
    if env:
        return Path(env), True
    exts = {"Darwin": ("dylib", "so"), "Windows": ("dll",)}.get(platform.system(), ("so", "dylib"))
    for ext in exts:
        p = Path(root) / "build" / ("%s.%s" % (stem, ext))
        if p.is_file():
            return p, False
    return None, False


def child_env(extra):
    env = dict(os.environ)
    env.pop("PYTHONPATH", None)
    env.update(extra)
    return env


def hyq_checks(ctx):
    """C05 + C06 + C07 from one isolated child (H10)."""
    root = ctx["root"]
    lib, from_env = lib_candidates(root, "libhyq", "HYQ_LIB")
    cfg_dir = Path(root) / "hardware_configs"
    bad_cfg = []
    for name in REF_CONFIGS:
        try:
            json.loads((cfg_dir / name / "hardware.json").read_text(encoding="utf-8"))
        except (OSError, ValueError):
            bad_cfg.append(name)
    heron = cfg_dir / "synthetic-heron-14q" / "hardware.json"
    if lib is None or not lib.is_file():
        where = str(lib) if lib else "%s/build/libhyq.*" % root
        c05 = check("C05_libhyq_abi", "runtime", True, "fail", "libhyq was not found at %s." % where,
                    {"libhyq_path": where, "from_env": from_env}, build_tip())
        c06 = check("C06_hyq_bell_sanity", "runtime", True, "fail", "Not run: libhyq is unavailable (see C05).",
                    {}, build_tip())
        c07 = check("C07_hardware_configs", "data", True, "fail", "CalBundle not loaded: libhyq is unavailable"
                    " (see C05)." + (" Missing or unreadable: " + ", ".join(bad_cfg) if bad_cfg else ""),
                    {"bad_configs": bad_cfg}, build_tip())
        return [c05, c06, c07]
    payload, info = ctx["probe"](HYQ_PROBE, root, [heron], child_env({"HYQ_LIB": str(lib)}))
    base = {"libhyq_path": str(lib), "from_env": from_env}
    if payload is None or "import_error" in payload:
        err = (payload or {}).get("import_error") or info.get("error", "probe failed")
        det = dict(base)
        det.update(info)
        det["error"] = err
        tip = build_tip() + " If the file exists, it may be truncated or built for another platform: run " \
            "`make clean && make all`."
        c05 = check("C05_libhyq_abi", "runtime", True, "fail", "libhyq could not be loaded: %s" % err, det, tip)
        c06 = check("C06_hyq_bell_sanity", "runtime", True, "fail", "Not run: libhyq did not load (see C05).", {}, tip)
        c07 = check("C07_hardware_configs", "data", True, "fail", "CalBundle not loaded: libhyq did not load "
                    "(see C05).", {"bad_configs": bad_cfg}, tip)
        return [c05, c06, c07]
    p5 = payload["c05"]
    d5 = dict(base, hyq_abi=p5["hyq_abi"], lib_abi=p5["lib_abi"],
              qising_isolated=bool(p5["qising_isolated"] and payload.get("qising_isolated_end")))
    if p5["lib_abi"] != HYQ_ABI_EXPECTED or p5["hyq_abi"] != HYQ_ABI_EXPECTED or not d5["qising_isolated"]:
        c05 = check("C05_libhyq_abi", "runtime", True, "fail", "libhyq reports ABI %d (bindings %d); expected %d "
                    "with qising unloaded." % (p5["lib_abi"], p5["hyq_abi"], HYQ_ABI_EXPECTED), d5, build_tip())
    else:
        c05 = check("C05_libhyq_abi", "runtime", True, "pass", "libhyq loaded cleanly (HYQ_ABI = 3, live LIB_ABI "
                    "= 3, 30 LP64 structs verified).", d5)
    p6 = payload.get("c06")
    if p6 is None:
        c06 = check("C06_hyq_bell_sanity", "runtime", True, "fail", "Bell check raised: %s" %
                    payload.get("c06_error"), {}, build_tip())
    else:
        ok = (abs(p6["zz_mean"] - 1.0) < 1e-12 and abs(p6["xx_mean"] - 1.0) < 1e-12
              and abs(p6["p00_mean"] - 0.5) < 1e-12 and p6["exact_flags"] == 3
              and set(p6["counts_keys"]) <= {0, 3} and p6["counts_total"] == 256 and p6["counts_flags"] == 2
              and p6["handle_closed"] is True)
        summ = "<ZZ>=%.12f, <XX>=%.12f, <P00>=%.12f, flags=%d" % (
            p6["zz_mean"], p6["xx_mean"], p6["p00_mean"], p6["exact_flags"])
        c06 = check("C06_hyq_bell_sanity", "runtime", True, "pass" if ok else "fail",
                    ("2Q Bell pair verified on libhyq (%s)." if ok else "Bell pair check FAILED (%s).") % summ, p6,
                    None if ok else "The library loads but computes wrong numbers: rebuild with `make clean && "
                    "make all` and run `make test`.")
    p7 = payload.get("c07")
    if bad_cfg or p7 is None or not p7.get("bundle_closed"):
        why = ("missing or unreadable: " + ", ".join(bad_cfg)) if bad_cfg else str(payload.get("c07_error"))
        c07 = check("C07_hardware_configs", "data", True, "fail", "Hardware configs problem: %s." % why,
                    {"bad_configs": bad_cfg, "c07_error": payload.get("c07_error")},
                    "Restore hardware_configs/ from git: `git checkout -- hardware_configs`.")
    else:
        c07 = check("C07_hardware_configs", "data", True, "pass", "3 reference hardware.json files parse and "
                    "CalBundle loaded synthetic-heron-14q.", dict(p7, configs=list(REF_CONFIGS)))
    return [c05, c06, c07]


def c08_qising(ctx):
    if ctx["args"].skip_qising:
        return check("C08_libqising_abi", "runtime", False, "skip", "Skipped (--skip-qising).")
    root = ctx["root"]
    lib, from_env = lib_candidates(root, "libqising", "QISING_LIB")
    if lib is None or not lib.is_file():
        return check("C08_libqising_abi", "runtime", False, "warn", "libqising is not built yet (optional sibling "
                     "Ising/QUBO library).", {"libqising_path": str(lib) if lib else None},
                     "Run 'make qising' to build the sibling Ising/QUBO/D-Wave library.")
    want_gpu = "gpu" if (not ctx["args"].skip_gpu and platform.system() != "Darwin") else "nogpu"
    payload, info = ctx["probe"](QISING_PROBE, root, [want_gpu], child_env({"QISING_LIB": str(lib)}))
    d = {"libqising_path": str(lib), "from_env": from_env}
    if payload is None or "error" in payload:
        err = (payload or {}).get("error") or info.get("error")
        return check("C08_libqising_abi", "runtime", False, "fail", "libqising is built but failed: %s" % err,
                     dict(d, **info), "Rebuild with `make qising` (Linux: `CC=gcc CXX=g++ make qising`).")
    d.update(payload)
    ok = (payload.get("qising_abi") == 1 and payload.get("lib_abi") == 1 and payload.get("min_energy") == -1.0
          and payload.get("handles_closed") and payload.get("hyq_isolated") and payload.get("hyq_isolated_start"))
    ctx["qising_gpu_info"] = payload.get("gpu_info")
    if not ok:
        return check("C08_libqising_abi", "runtime", False, "fail", "libqising ABI/energy/isolation check failed "
                     "(abi %s, min_energy %s)." % (payload.get("lib_abi"), payload.get("min_energy")), d,
                     "Rebuild with `make qising`.")
    return check("C08_libqising_abi", "runtime", False, "pass", "libqising ABI 1; 2-spin ferromagnet ground "
                 "energy -1.0; handles closed; hyq never loaded.", d)


def c09_deps(ctx):
    from importlib import metadata
    found = {}
    for name in OPTIONAL_DISTS:  # H12: metadata only, never import
        try:
            found[name] = metadata.version(name)
        except metadata.PackageNotFoundError:
            pass
        except Exception:
            pass
    jup = any(k in found for k in ("jupyterlab", "jupyter", "notebook"))
    d = {"versions": found}
    if "numpy" in found and "matplotlib" in found and jup:
        return check("C09_optional_py_deps", "python", False, "pass", "Notebook stack present (%s)." %
                     ", ".join("%s %s" % kv for kv in sorted(found.items())), d)
    missing = [n for n, ok in (("numpy", "numpy" in found), ("matplotlib", "matplotlib" in found),
                                ("jupyter", jup)) if not ok]
    return check("C09_optional_py_deps", "python", False, "warn", "Optional notebook packages missing: %s. Core "
                 "hyq and qising work right now with the standard library only." % ", ".join(missing), d,
                 "For notebooks and plots: `python3 -m venv ~/.venvs/hyq && . ~/.venvs/hyq/bin/activate && "
                 "pip install numpy matplotlib jupyterlab nbconvert`.")


def c10_gpu(ctx):
    if ctx["args"].skip_gpu:
        return check("C10_cuda_gpu", "gpu", False, "skip", "Skipped (--skip-gpu).")
    if platform.system() == "Darwin":
        return check("C10_cuda_gpu", "gpu", False, "skip", "macOS uses the clean CPU stub (HYQ_CUDA=0) by design.")
    lib, _ = lib_candidates(ctx["root"], "libhyq", "HYQ_LIB")
    if lib is None or not lib.is_file():
        return check("C10_cuda_gpu", "gpu", False, "skip", "Skipped: libhyq unavailable (see C05).")
    payload, info = ctx["probe"](GPU_PROBE, ctx["root"], [], child_env({"HYQ_LIB": str(lib)}))
    if payload is None:
        return check("C10_cuda_gpu", "gpu", False, "warn", "GPU probe failed: %s" % info.get("error"), info)
    d = dict(payload)
    if ctx.get("qising_gpu_info"):
        d["qising_gpu_info"] = ctx["qising_gpu_info"]
    if payload.get("available"):
        ok = abs(payload.get("zz_mean", 0.0) - 1.0) < 1e-12 and payload.get("handle_closed")
        return check("C10_cuda_gpu", "gpu", False, "pass" if ok else "fail", ("GPU verified: %s, <ZZ>=1.0."
                     if ok else "GPU Bell check FAILED on %s.") % payload.get("gpu_info"), d)
    if payload.get("smi_gpus") and not payload.get("cuda_build"):
        return check("C10_cuda_gpu", "gpu", False, "warn", "nvidia-smi sees %s, but libhyq was built without CUDA."
                     % payload["smi_gpus"][0], d, "Rebuild with `HYQ_CUDA=1 CUDA_ARCH=-arch=sm_XX make all` "
                     "(sm_86 for an RTX 30xx laptop GPU).")
    return check("C10_cuda_gpu", "gpu", False, "skip", "No usable NVIDIA GPU (CPU-only host). That is fine.", d)


def c11_icm(ctx):
    need = ("AGENTS.md", "CONTEXT.md", "_tools/links.py", "_tools/check_boundaries.py")
    missing = [n for n in need if not (Path(ctx["root"]) / n).is_file()]
    if missing:
        return check("C11_icm_workspace", "workspace", True, "fail", "Workspace files missing: %s." %
                     ", ".join(missing), {"missing": missing}, "Run the doctor from a full clone of the repository "
                     "(or pass --root).")
    return check("C11_icm_workspace", "workspace", True, "pass", "ICM workspace files present.", {"checked": list(need)})


def c12_disk(ctx):
    root = Path(ctx["root"])
    target = root / "build" if (root / "build").is_dir() else root
    try:
        free = shutil.disk_usage(str(root)).free
    except OSError:
        free = -1
    writable = False
    in_notebook = "agent_notebook" in target.resolve().parts  # F5d: same H15 rule as the portal's output guard
    if not in_notebook:
        try:
            with tempfile.NamedTemporaryFile(dir=str(target), prefix=".hyq_doctor_", delete=True):
                writable = True
        except OSError:
            pass
    d = {"free_bytes": free, "writable_dir": str(target), "writable": writable}
    if in_notebook:
        d["refused"] = "no write probe inside agent_notebook/ (H15)"
    tip = "Free space with `make clean`, or on a cluster symlink build/ to $SCRATCH."
    if free >= 0 and free < 64 * 2 ** 20 or not writable:
        return check("C12_disk_and_build", "workspace", True, "fail", "%s is not writable or has under 64 MiB free."
                     % target, d, tip)
    if free >= 0 and free < 2 ** 30:
        return check("C12_disk_and_build", "workspace", True, "warn", "Under 1 GiB free (%.0f MiB)." %
                     (free / 2 ** 20), d, tip)
    return check("C12_disk_and_build", "workspace", True, "pass", "%.1f GiB free; %s is writable." %
                 (free / 2 ** 30, target), d)


CHECKS = {"C01": c01_platform, "C02": c02_python, "C03": c03_toolchain, "C04": c04_env,
          "C05-C07": hyq_checks, "C08": c08_qising, "C09": c09_deps, "C10": c10_gpu,
          "C11": c11_icm, "C12": c12_disk}
ORDER = ("C01_platform", "C02_python_stdlib", "C03_c_toolchain", "C04_env_vars", "C05_libhyq_abi",
         "C06_hyq_bell_sanity", "C07_hardware_configs", "C08_libqising_abi", "C09_optional_py_deps",
         "C10_cuda_gpu", "C11_icm_workspace", "C12_disk_and_build")


def _finite(obj):
    if isinstance(obj, float):
        return obj if math.isfinite(obj) else None
    if isinstance(obj, dict):
        return {k: _finite(v) for k, v in obj.items()}
    if isinstance(obj, (list, tuple)):
        return [_finite(v) for v in obj]
    return obj


def run_checks(args, root):
    ctx = {"args": args, "root": str(root), "probe": run_probe, "spawn": subprocess.run}
    results = {}

    def timed(key, fn):
        t = time.perf_counter()
        out = fn(ctx)
        ms = (time.perf_counter() - t) * 1e3
        for c in (out if isinstance(out, list) else [out]):
            c["duration_ms"] = round(ms, 1)
            results[c["id"]] = c

    # The three child-spawning groups run concurrently (wall time ~ the slowest probe); C08 before C10 so
    # C10 can report qising's GPU view without a fifth child.
    threads = [threading.Thread(target=timed, args=(k, CHECKS[k])) for k in ("C03", "C05-C07", "C08")]
    for t in threads:
        t.start()
    for k in ("C01", "C02", "C04", "C09", "C11", "C12"):
        timed(k, CHECKS[k])
    for t in threads:
        t.join()
    timed("C10", CHECKS["C10"])
    return [results[i] for i in ORDER]


def report(args, root, checks):
    counts = {s: sum(c["status"] == s for c in checks) for s in STATUSES}
    if counts["fail"]:
        overall, code = "failure", 2
    elif args.strict and counts["warn"]:
        overall, code = "strict_warn", 1
    else:
        overall, code = "healthy", 0
    return {
        "schema_version": SCHEMA_VERSION, "tool": "hyq_doctor",
        "timestamp_utc": datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "workspace_root": str(root), "overall_status": overall, "exit_code": code,
        "platform": {"system": platform.system(), "release": platform.release(), "machine": platform.machine(),
                     "is_wsl2": is_wsl2(), "is_hpc_slurm": os_kind() == "hpc",
                     "python_version": platform.python_version(), "python_executable": sys.executable,
                     "pointer_bits": ctypes.sizeof(ctypes.c_void_p) * 8},
        "summary_counts": counts, "checks": _finite(checks)}


def human(rep, color, verbose):
    paint = {"pass": "32", "warn": "33", "fail": "31", "skip": "36"}
    glyph = {"pass": "ok  ", "warn": "warn", "fail": "FAIL", "skip": "skip"}
    lines = ["hyq doctor: checking your workspace at %s" % rep["workspace_root"], ""]
    for c in rep["checks"]:
        tag = glyph[c["status"]]
        if color:
            tag = "\033[%sm%s\033[0m" % (paint[c["status"]], tag)
        lines.append("  [%s] %-22s %s" % (tag, c["id"], c["summary"]))
        if c["fix_tip"] and c["status"] in ("warn", "fail"):
            lines.append("         tip: %s" % c["fix_tip"])
        if verbose and c["details"]:
            for k, v in sorted(c["details"].items()):
                lines.append("         %s = %s" % (k, v))
    n = rep["summary_counts"]
    lines += ["", "%d pass, %d warn, %d fail, %d skip -> %s (exit %d)" % (
        n["pass"], n["warn"], n["fail"], n["skip"], rep["overall_status"], rep["exit_code"])]
    if rep["overall_status"] == "healthy":
        lines.append("Everything you need is in place. Happy building!")
    elif rep["overall_status"] == "strict_warn":
        lines.append("Nothing is broken; --strict turned the warnings above into a nonzero exit.")
    else:
        lines.append("Something needs fixing first. Each FAIL line above has a tip; INSTALL.md Chapter 5 has more.")
    return "\n".join(lines)


def parse_args(argv):
    ap = argparse.ArgumentParser(prog="hyq_doctor.py", description="Friendly hyq workspace health check.")
    ap.add_argument("--root", default=str(Path(__file__).resolve().parent.parent))
    ap.add_argument("--json", action="store_true", help="print only the Schema 1.0 JSON report")
    ap.add_argument("--strict", action="store_true", help="exit 1 when there are warnings but no failures")
    ap.add_argument("--skip-gpu", action="store_true")
    ap.add_argument("--skip-qising", action="store_true")
    ap.add_argument("--no-color", action="store_true")
    ap.add_argument("--verbose", action="store_true")
    return ap.parse_args(argv)


def main(argv=None):
    args = parse_args(argv)  # argparse exits 2 on bad flags
    root = Path(args.root).resolve()
    rep = report(args, root, run_checks(args, root))
    if args.json:
        sys.stdout.write(json.dumps(rep, indent=2, allow_nan=False, ensure_ascii=False) + "\n")
    else:
        color = not (args.no_color or os.environ.get("NO_COLOR") or not sys.stdout.isatty())
        sys.stdout.write(human(rep, color, args.verbose) + "\n")
    sys.stdout.flush()
    return rep["exit_code"]


if __name__ == "__main__":
    sys.exit(main())
