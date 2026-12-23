"""Thin ctypes wrapper around superop_engine.cpp. Needs composed_noise.py next to it.
Compiles the engine with g++ on first use (Linux, OpenMP). CPU only, double precision.
Two-qubit gates must be unitary; their noise goes in as one Channel per qubit.

    rho, info = run(ops, n)          # ops = [(U, qubits, channels), ...] as in compile_vectorized
"""
import ctypes, os, subprocess
import numpy as np
from composed_noise import superop

_here = os.path.dirname(os.path.abspath(__file__))
_so, _src = os.path.join(_here, "libsuperop.so"), os.path.join(_here, "superop_engine.cpp")


def _lib():
    if not os.path.exists(_so) or os.path.getmtime(_so) < os.path.getmtime(_src):
        subprocess.check_call(["g++", "-O3", "-march=native", "-ffast-math", "-fopenmp", "-shared", "-fPIC", _src, "-o", _so])
    f = ctypes.CDLL(_so).superop_run
    f.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int] + [ctypes.c_void_p] * 3 + [ctypes.c_int]
    f.restype = ctypes.c_int
    return f


def compile_rails(ops):
    """Fuse every run of one-qubit gates and noise on a qubit into one 4x4 superoperator."""
    acc, out = {}, []
    for U, qubits, channels in ops:
        U = np.asarray(U, complex)
        if len(qubits) == 1:
            acc[qubits[0]] = superop([U]) @ acc.get(qubits[0], np.eye(4))
        else:
            out += [((q,), acc.pop(q)) for q in qubits if q in acc]
            out.append((tuple(qubits), U))
        for q, ch in zip(qubits, channels or ()):
            if ch is not None:
                acc[q] = ch.superop() @ acc.get(q, np.eye(4))
    return out + [((q,), m) for q, m in acc.items()]


def run_rails(rails, n, vec=None, k=6):
    """Apply compiled operations to column-major vec(rho); rho must be Hermitian."""
    if vec is None:
        vec = np.zeros(4 ** n, complex)
        vec[0] = 1
    if vec.dtype != np.complex128 or vec.shape != (4 ** n,) or not vec.flags.c_contiguous:
        raise ValueError("vec must be a contiguous complex128 array of length 4**n")
    if any(not 0 <= q < n for qs, _ in rails for q in qs):
        raise ValueError("qubit index out of range")
    nr = np.array([len(q) for q, _ in rails], np.int32)
    qs = np.array([(q + (0,))[:2] for q, _ in rails], np.int32)
    ms = np.array([m for _, m in rails], complex)
    passes = _lib()(vec.ctypes.data, n, len(rails), nr.ctypes.data, qs.ctypes.data, ms.ctypes.data, k)
    return vec, passes


def run(ops, n, vec=None, k=6):
    rails = compile_rails(ops)
    vec, passes = run_rails(rails, n, vec, k)
    return vec.reshape(2 ** n, 2 ** n).T, {"gates": len(ops), "fused_ops": len(rails), "memory_passes": passes}
