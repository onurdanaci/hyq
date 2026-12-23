"""Thin Python layer over noisy_core.cpp and qiskit_frontend.c. Compiles both on first use (Linux and macOS).

    hw   = Hardware.from_dict(json.load(open("device.json")))
    circ = transpile(logical_ops, n, hw)                       # Qiskit's C transpiler, angles stay symbolic
    job  = Job(circ, terms, hw, twirl=True, folds=(1, 3, 5), zne="exp", shots=1e5)
    job.energy(theta);  theta, hist = job.spsa(theta0, 200)    # both run entirely in C++

logical_ops: (name, qubits[, parameter index[, scale[, offset]]]) with rx ry rz h x cx cz; a fixed angle is
("rz", [0], None, 1.0, angle). terms: [({qubit: "X"}, coefficient), ...]. Times in microseconds.
"""
import ctypes as C, os, platform, subprocess
from dataclasses import dataclass, field
import numpy as np

_here = os.path.dirname(os.path.abspath(__file__))
_p = lambda n: os.path.join(_here, n)
D, I = C.POINTER(C.c_double), C.POINTER(C.c_int)
_libs = {}


def _build(out, deps, cmd):
    if not os.path.exists(_p(out)) or any(os.path.getmtime(_p(out)) < os.path.getmtime(_p(d)) for d in deps):
        subprocess.check_call(cmd, cwd=_here)
    return _p(out)


def _mac():
    return platform.system() == "Darwin"


def cxx(src, out, *libs):
    """Compiler command for one C++ file. macOS uses Apple clang with Homebrew's libomp; override with CXX and CXXFLAGS."""
    if _mac():
        omp = os.environ.get("LIBOMP_PREFIX", "/opt/homebrew/opt/libomp"); native = "-mcpu=native" if platform.machine() == "arm64" else "-march=native"
        flags = ["-Xpreprocessor", "-fopenmp", f"-I{omp}/include", f"-L{omp}/lib", "-lomp", "-install_name", f"@rpath/{out}", "-Wl,-rpath,@loader_path"]
    else:
        native, flags = "-march=native", ["-fopenmp", "-Wl,-rpath,$ORIGIN"]
    return [os.environ.get("CXX", "c++"), "-std=c++17", "-O3", native, "-ffast-math", "-shared", "-fPIC", src, *libs, *flags, *os.environ.get("CXXFLAGS", "").split(), "-o", out]


class _HW(C.Structure):
    _fields_ = [("n", C.c_int)] + [(k, D) for k in "T1 T2 T2star eps1 t1 ro_u ro_d".split()] + [("npairs", C.c_int), ("pairs", I), ("eps2", D), ("t2", D)]
class _Circ(C.Structure):
    _fields_ = [("nops", C.c_int)] + [(k, I) for k in "kind q0 q1 ang".split()] + [("nang", C.c_int), ("ptr", I), ("idx", I), ("coef", D), ("off", D), ("nparams", C.c_int)]
class _Obs(C.Structure):
    _fields_ = [("nterms", C.c_int), ("nq", C.c_int), ("paulis", C.POINTER(C.c_byte)), ("c", D), ("layout", I)]
class _Opt(C.Structure):
    _fields_ = [(k, C.c_int) for k in "noise twirl correlated idle dd readout ro_mitigate clip fold1q nfold".split()] + [("fold", C.c_int * 8), ("zne", C.c_int), ("shots", C.c_double), ("blk", C.c_int)]


def _core():
    if "core" not in _libs:
        L = C.CDLL(_build("libnoisycore.so", ["noisy_core.cpp", "pauli_engine.cpp"], cxx("noisy_core.cpp", "libnoisycore.so")))
        L.nc_error.restype = C.c_char_p; L.nc_new.restype = C.c_void_p; L.nc_new.argtypes = [C.POINTER(_HW), C.POINTER(_Circ), C.POINTER(_Obs), C.POINTER(_Opt)]
        L.nc_free.argtypes = [C.c_void_p]; L.nc_info.argtypes = [C.c_void_p, I]
        L.nc_eval.restype = C.c_double; L.nc_eval.argtypes = [C.c_void_p, D, D, C.c_longlong]
        L.nc_state.restype = D; L.nc_state.argtypes = [C.c_void_p, D, C.c_int]
        L.nc_spsa.restype = C.c_double; L.nc_spsa.argtypes = [C.c_void_p, D, C.c_int, C.c_double, C.c_double, C.c_double, C.c_longlong, D]
        _libs["core"] = L
    return _libs["core"]


_d = lambda a: a.ctypes.data_as(D)
_i = lambda a: a.ctypes.data_as(I)


@dataclass
class Hardware:
    T1: list; T2: list; T2star: list; eps1: list; t1: list; ro_u: list; ro_d: list
    pairs: list; eps2: list; t2: list

    @classmethod
    def from_dict(cls, d):
        return cls(**d)

    def __post_init__(self):
        for k in "T1 T2 T2star eps1 t1 ro_u ro_d eps2 t2".split():
            setattr(self, k, np.ascontiguousarray(getattr(self, k), float))
        self.pairs = np.ascontiguousarray(self.pairs, np.int32).reshape(-1, 2)
        self.n = len(self.T1)
        if any(len(getattr(self, k)) != self.n for k in "T2 T2star eps1 t1 ro_u ro_d".split()) or not len(self.pairs) == len(self.eps2) == len(self.t2):
            raise ValueError("inconsistent hardware table lengths")


@dataclass
class Native:
    """Native circuit with affine angles. kind: 0 RZ, 1 SX, 2 X, 3 CZ, 4 CX, 5 PRX(theta, phi)."""
    kind: np.ndarray; q0: np.ndarray; q1: np.ndarray; ang: np.ndarray
    ptr: np.ndarray; idx: np.ndarray; coef: np.ndarray; off: np.ndarray
    nparams: int; layout: np.ndarray

    def two_qubit_gates(self):
        return int(np.isin(self.kind, (3, 4)).sum())


def transpile(ops, n, hw, level=3, seed=1):
    if "qf" not in _libs:
        import qiskit.capi as qc, qiskit._accelerate  # noqa: F401
        C.PyDLL(str(qc.get_lib()), mode=C.RTLD_GLOBAL)         # publish the C API so that libqf.so resolves it at load time
        _libs["qf"] = C.PyDLL(_build("libqf.so", ["qiskit_frontend.c"], [os.environ.get("CC", "cc"), "-O2", "-shared", "-fPIC", "qiskit_frontend.c", "-I", str(qc.get_include()), "-lm",
                                                                       *(["-undefined", "dynamic_lookup"] if _mac() else []), "-o", "libqf.so"]))
    names = "rx ry rz h x cx cz".split()
    full = [(o[0], list(o[1]), *(tuple(o[2:]) + (None, 1.0, 0.0)[len(o) - 2:])) for o in ops]
    ints = lambda x: np.array(x, np.int32)
    k, a, b = ints([names.index(o[0]) for o in full]), ints([o[1][0] for o in full]), ints([(o[1] + [0])[1] for o in full])
    pi, sc, of = ints([-1 if o[2] is None else o[2] for o in full]), np.array([o[3] for o in full], float), np.array([o[4] for o in full], float)
    npar = int(pi.max(initial=-1)) + 1
    cap = 200 * len(ops) + 1000
    out = [np.zeros(cap, np.int32) for _ in range(4)]; ptr, idx = np.zeros(cap + 1, np.int32), np.zeros(4 * cap, np.int32)
    coef, off, lay, na, err = np.zeros(4 * cap), np.zeros(cap), np.zeros(n, np.int32), C.c_int(), C.create_string_buffer(300)
    m = _libs["qf"].qf_compile(n, len(ops), _i(k), _i(a), _i(b), _i(pi), _d(sc), _d(of), npar, hw.n, _d(hw.eps1), _d(hw.t1), len(hw.pairs), _i(hw.pairs), _d(hw.eps2), _d(hw.t2),
                               level, C.c_longlong(seed), cap, 4 * cap, *map(_i, out), C.byref(na), _i(ptr), _i(idx), _d(coef), _d(off), _i(lay), err, 300)
    if m < 0:
        raise RuntimeError(err.value.decode())
    na = na.value; nc = ptr[na]
    return Native(*[x[:m].copy() for x in out], ptr[:na + 1].copy(), idx[:max(nc, 1)].copy(), coef[:max(nc, 1)].copy(), off[:max(na, 1)].copy(), npar, lay)


class Job:
    def __init__(self, circ, terms, hw, noise=True, twirl=False, correlated=True, idle=False, dd=False, readout=False,
                 ro_mitigate=False, folds=(1,), fold_1q=False, zne=None, shots=0, clip=False, block=0):
        nq = len(circ.layout)
        P = np.zeros((len(terms), nq), np.int8)
        for row, (t, _) in zip(P, terms):
            for q, p in t.items():
                row[q] = "IXYZ".index(p)
        c = np.array([x for _, x in terms], float); lay = np.ascontiguousarray(circ.layout, np.int32)
        o = _Opt(noise, twirl, correlated, idle, dd, readout, ro_mitigate, clip, fold_1q, len(folds), (C.c_int * 8)(*folds), {None: 0, "exp": 1, "richardson": 2}[zne], float(shots), block)
        h = _HW(hw.n, *[_d(getattr(hw, k)) for k in "T1 T2 T2star eps1 t1 ro_u ro_d".split()], len(hw.pairs), _i(hw.pairs), _d(hw.eps2), _d(hw.t2))
        q = _Circ(len(circ.kind), _i(circ.kind), _i(circ.q0), _i(circ.q1), _i(circ.ang), len(circ.ptr) - 1, _i(circ.ptr), _i(circ.idx), _d(circ.coef), _d(circ.off), circ.nparams)
        self._L, self.n, self.nparams, self.nfold = _core(), hw.n, circ.nparams, len(folds)
        self._j = self._L.nc_new(h, q, _Obs(len(c), nq, P.ctypes.data_as(C.POINTER(C.c_byte)), _d(c), _i(lay)), o)
        if not self._j:
            raise ValueError(self._L.nc_error().decode())

    def __del__(self):
        if getattr(self, "_j", None):
            self._L.nc_free(self._j); self._j = None

    def _th(self, theta):
        t = np.array(theta, float).reshape(-1)
        if len(t) != self.nparams:
            raise ValueError(f"expected {self.nparams} parameters, got {len(t)}")
        return t

    def info(self):
        x = np.zeros(4, np.int32); self._L.nc_info(self._j, _i(x)); return dict(zip(("native_gates", "fused_ops", "measurement_groups", "terms"), map(int, x)))

    def energy(self, theta, seed=None, details=False):
        """seed=None: no sampling noise. details adds, per fold: exact energy, sigma, sampled energy."""
        t, out = self._th(theta), np.zeros(1 + 3 * 8)
        e = self._L.nc_eval(self._j, _d(t), _d(out), -1 if seed is None else seed)
        return (e, out[1:1 + 3 * self.nfold].reshape(-1, 3)) if details else e

    def state(self, theta, fold_index=0):
        t = self._th(theta); return np.ctypeslib.as_array(self._L.nc_state(self._j, _d(t), fold_index), (4 ** self.n,)).copy()

    def spsa(self, theta0, iters, a=0.2, c=0.1, A=None, seed=0):
        t, h = self._th(theta0), np.zeros(iters)
        self._L.nc_spsa(self._j, _d(t), iters, a, c, 0.1 * iters if A is None else A, seed, _d(h))
        return t, h
