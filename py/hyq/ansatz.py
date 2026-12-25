"""Variational ansatz, feature-map and extended-kernel library (r022b, include/hyq/ansatz.h): stdlib ctypes wrappers.

    import hyq
    U = hyq.hea(4, layers=2, rot="ry_rz", entangler="cx", topology="ring")      # OwnedCircuit
    U = hyq.uccsd(8, n_alpha=2, n_beta=2, variant="singlet", trotter_order=2)    # JW, n_modes fermion modes
    fm = hyq.FeatureMap("zz", nqubits=3, reps=2)                                # fm.circuit, fm.expand(X)
    K = hyq.run(hyq.QKernelExt(fm.circuit, fm.expand(X), mode="destructive_swap"), backend).values

Every builder returns an OwnedCircuit (primitives.py) with a content-hashed id. The bilinear feature maps (ZZ, IQP,
PAULI with 2-letter templates) take EXPANDED rows: FeatureMap.expand appends the pair features in topology order.
"""
from __future__ import annotations

import cmath
import ctypes
import math
import numbers
from ctypes import POINTER, Structure, byref, c_char_p, c_double, c_int, c_int32, c_size_t, c_uint64, c_void_p
from typing import Optional, Sequence, Tuple, Union

from . import _abi
from .algorithms import Algorithm, Csr, Observable, _opts
from .backends import _PCIRC
from .primitives import OwnedCircuit, _build, _cp
from .report import HyqError

lib = _abi.lib
U64 = (1 << 64) - 1

HYQ_ROT_RY, HYQ_ROT_RY_RZ, HYQ_ROT_RX_RZ, HYQ_ROT_U3 = 1, 2, 3, 4
HYQ_TOPO_LINEAR, HYQ_TOPO_RING, HYQ_TOPO_BRICK, HYQ_TOPO_FULL, HYQ_TOPO_CUSTOM = 1, 2, 3, 4, 5
HYQ_NP_QUBIT_GIVENS, HYQ_NP_SPIN_ADAPTED_QNP = 1, 2
HYQ_SPIN_INTERLEAVED, HYQ_SPIN_BLOCKED = 1, 2
HYQ_UCCSD_SPIN_CONSERVING, HYQ_UCCSD_SINGLET = 1, 2
HYQ_FMAP_ANGLE, HYQ_FMAP_REUPLOAD, HYQ_FMAP_ZZ, HYQ_FMAP_IQP, HYQ_FMAP_PAULI = 1, 2, 3, 4, 5
(HYQ_QKERNEL_EXT_ADJOINT, HYQ_QKERNEL_EXT_DESTRUCTIVE_SWAP, HYQ_QKERNEL_EXT_SWAP_TEST, HYQ_QKERNEL_EXT_PQK_EXACT,
 HYQ_QKERNEL_EXT_PQK_SHADOW, HYQ_QKERNEL_EXT_HELSTROM) = 1, 2, 3, 4, 5, 6
(HYQ_QAOA_ANSATZ_MIXER_X, HYQ_QAOA_ANSATZ_MIXER_XY_RING, HYQ_QAOA_ANSATZ_MIXER_XY_CUSTOM,
 HYQ_QAOA_ANSATZ_MIXER_WARM_START) = 1, 2, 3, 4

_ROT = {"ry": 1, "ry_rz": 2, "rx_rz": 3, "u3": 4}
_TOPO = {"linear": 1, "ring": 2, "brick": 3, "full": 4, "custom": 5}
_GATE = {"cx": _abi.HYQ_CX, "cz": _abi.HYQ_CZ, "ecr": _abi.HYQ_ECR, "rx": _abi.HYQ_RX, "ry": _abi.HYQ_RY,
         "rz": _abi.HYQ_RZ}
_NP = {"givens": 1, "qubit_givens": 1, "qnp": 2, "spin_adapted_qnp": 2}
_SPIN = {"interleaved": 1, "blocked": 2}
_VARIANT = {"spin_conserving": 1, "singlet": 2}
_FMAP = {"angle": 1, "reupload": 2, "zz": 3, "iqp": 4, "pauli": 5}
_MODE = {"adjoint": 1, "destructive_swap": 2, "swap_test": 3, "pqk_exact": 4, "pqk_shadow": 5, "helstrom": 6}
_TASK = {"gram": 0, "gram_only": 0, "krr": 1, "svm": 2, "helstrom": 3}
_MIXER = {"x": 1, "xy_ring": 2, "xy_custom": 3, "warm_start": 4}


def _flag(name: str, v) -> int:
    """Strict bool flag (Trap #47): "false" / 1.0 / 2 / None are refused instead of coerced truthy."""
    if not isinstance(v, bool):
        raise TypeError("%s must be a bool, got %r" % (name, type(v).__name__))
    return 1 if v else 0


def _flag01(name: str, v) -> int:
    """C int32 0/1 switch: a bool or the exact int 0 or 1 (Trap #47); anything else is refused."""
    if isinstance(v, bool):
        return 1 if v else 0
    if not isinstance(v, int) or v not in (0, 1):
        raise ValueError("%s must be a bool or 0 / 1, got %r" % (name, v))
    return v


def _nparams(fn: str, n: int) -> int:
    if n < 0:
        raise HyqError(n, "%s: invalid arguments (status %d)" % (fn, n))
    return n


def _enum(name: str, v, table: dict) -> int:
    if isinstance(v, str):
        if v.lower() not in table:
            raise ValueError("%s must be one of %s, got %r" % (name, sorted(table), v))
        return table[v.lower()]
    return _abi.check_int(name, v, -2 ** 31, 2 ** 31 - 1)


class HyqHeaOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("layers", c_int32), ("rot_kind", c_int32), ("entangler_gate", c_int32),
                ("topology", c_int32), ("final_rot_layer", c_int32), ("reserved", c_int32), ("npairs", c_size_t),
                ("pairs", POINTER(c_int32))]


class HyqUccsdOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("n_modes", c_int32), ("n_alpha", c_int32), ("n_beta", c_int32),
                ("spin_order", c_int32), ("variant", c_int32), ("trotter_steps", c_int32),
                ("trotter_order", c_int32), ("reserved", c_int32), ("hf_override", c_uint64)]


class HyqFmapSpec(Structure):
    _fields_ = [("struct_size", c_size_t), ("kind", c_int32), ("nqubits", c_int32), ("nfeatures", c_int32),
                ("reps", c_int32), ("rot_gate", c_int32), ("entanglement", c_int32), ("trainable", c_int32),
                ("reserved", c_int32), ("weights", POINTER(c_double)), ("paulis", c_char_p)]


class HyqQkernelExtOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("mode", c_int32), ("task_kind", c_int32),
                ("normalize_diagonal", c_int32), ("clip_psd", c_int32), ("fidelity_copies", c_int32),
                ("rdm_order", c_int32), ("mom_k", c_int32), ("reserved", c_int32), ("rbf_gamma", c_double),
                ("reg_lambda", c_double), ("sample_weights", POINTER(c_double)), ("shots_per_entry", c_uint64),
                ("n_snapshots", c_size_t), ("shadow_reps", c_uint64), ("n_train", c_size_t), ("seed", c_uint64)]


class HyqQaoaAnsatzOptions(Structure):
    _fields_ = [("struct_size", c_size_t), ("depth_p", c_int32), ("mixer_kind", c_int32), ("npairs", c_size_t),
                ("pairs", POINTER(c_int32)), ("warm_c_star", POINTER(c_double)), ("init_bitstring", c_uint64)]


_P = POINTER
_POC = c_void_p
_PD = _P(c_double)
_SIGS = {
    "hyq_hea_options_init": (None, [_P(HyqHeaOptions)]),
    "hyq_ansatz_hea_nparams": (c_int32, [c_int32, _P(HyqHeaOptions)]),
    "hyq_ansatz_hea_new": (c_int, [c_int32, _P(HyqHeaOptions), _P(_POC)]),
    "hyq_ansatz_ry_cz_default_bonds": (c_int32, [c_int32]),
    "hyq_ansatz_ry_cz_new": (c_int, [c_int32, c_int32, c_uint64, _P(_POC)]),
    "hyq_ansatz_np_fabric_nparams": (c_int32, [c_int32, c_int32, c_int32]),
    "hyq_ansatz_np_fabric_new": (c_int, [c_int32, c_int32, c_int32, c_uint64, _P(_POC)]),
    "hyq_uccsd_options_init": (None, [_P(HyqUccsdOptions)]),
    "hyq_ansatz_uccsd_nparams": (c_int32, [_P(HyqUccsdOptions)]),
    "hyq_ansatz_uccsd_new": (c_int, [_P(HyqUccsdOptions), _P(_POC)]),
    "hyq_fmap_spec_init": (None, [_P(HyqFmapSpec)]),
    "hyq_fmap_npairs": (c_int32, [_P(HyqFmapSpec)]),
    "hyq_fmap_nfeatures_expanded": (c_int32, [_P(HyqFmapSpec)]),
    "hyq_fmap_nparams": (c_int32, [_P(HyqFmapSpec)]),
    "hyq_fmap_expand_features": (c_int, [_P(HyqFmapSpec), _PD, c_size_t, c_size_t, _PD]),
    "hyq_fmap_new": (c_int, [_P(HyqFmapSpec), _P(_POC)]),
    "hyq_qkernel_ext_options_init": (None, [_P(HyqQkernelExtOptions)]),
    "hyq_qkernel_ext_new": (_P(_abi.HyqAlg), [_PCIRC, _PD, c_size_t, c_size_t, _PD, _P(HyqQkernelExtOptions)]),
    "hyq_prep_bitstring_new": (c_int, [c_int32, c_uint64, _P(_POC)]),
    "hyq_prep_amplitudes_new": (c_int, [c_int32, _PD, c_int32, _P(_POC)]),
    "hyq_trotter_circuit_new": (c_int, [c_int32, _P(_abi.HyqObservable), c_double, c_int32, c_int32, _P(_POC)]),
    "hyq_qaoa_ansatz_options_init": (None, [_P(HyqQaoaAnsatzOptions)]),
    "hyq_ansatz_qaoa_new": (c_int, [c_int32, _P(_abi.HyqObservable), _P(HyqQaoaAnsatzOptions), _P(_POC)]),
    "hyq_vqls_ansatz_new": (_P(_abi.HyqAlg), [_P(_abi.HyqCsr), _PD, _PCIRC, _P(_abi.HyqVqlsOptions)]),
}
#: False if the loaded libhyq predates r022b
HAVE_ANSATZ_SYMBOLS = all(hasattr(lib, s) for s in _SIGS)
if HAVE_ANSATZ_SYMBOLS:
    for _name, (_res, _args) in _SIGS.items():
        _f = getattr(lib, _name)
        _f.restype, _f.argtypes = _res, _args


def _layout_check() -> None:
    if not HAVE_ANSATZ_SYMBOLS:
        return
    for T, fn in ((HyqHeaOptions, "hyq_hea_options_init"), (HyqUccsdOptions, "hyq_uccsd_options_init"),
                  (HyqFmapSpec, "hyq_fmap_spec_init"), (HyqQkernelExtOptions, "hyq_qkernel_ext_options_init"),
                  (HyqQaoaAnsatzOptions, "hyq_qaoa_ansatz_options_init")):
        buf = (ctypes.c_ubyte * 512)()
        getattr(lib, fn)(ctypes.cast(buf, POINTER(T)))
        size = c_size_t.from_buffer(buf).value
        if size != ctypes.sizeof(T):
            raise ImportError("hyq.ansatz: %s C sizeof %d != ctypes %d" % (T.__name__, size, ctypes.sizeof(T)))


_layout_check()


def _require() -> None:
    if not HAVE_ANSATZ_SYMBOLS:
        raise HyqError(_abi.HYQ_E_UNSUPPORTED, "this libhyq predates r022b (no hyq_ansatz_* symbols)")


def _pairs_array(pairs) -> Tuple[Optional[ctypes.Array], int]:
    if pairs is None:
        return None, 0
    ps = [tuple(p) for p in pairs]  # materialize once: single-pass iterators are consumed here only
    if any(len(p) != 2 for p in ps):
        raise ValueError("pairs must be (a, b) tuples")
    flat = [_abi.check_int("pair qubit", q, 0, 61) for p in ps for q in p]
    return (c_int32 * max(1, len(flat)))(*flat), len(flat) // 2


# ================================================================== VQE ansaetze
def _hea_opts(layers, rot, entangler, topology, pairs, final_rot_layer):
    o = HyqHeaOptions()
    lib.hyq_hea_options_init(byref(o))
    o.layers = _abi.check_int("layers", layers, 1, 100000)
    o.rot_kind = _enum("rot", rot, _ROT)
    o.entangler_gate = _enum("entangler", entangler, _GATE)
    o.topology = _enum("topology", topology, _TOPO)
    o.final_rot_layer = _flag("final_rot_layer", final_rot_layer)
    arr, n = _pairs_array(pairs)
    if arr is not None:
        o.npairs, o.pairs = n, ctypes.cast(arr, POINTER(c_int32))
    return o, arr


def hea_nparams(nqubits: int, layers: int = 1, rot="ry_rz", entangler="cx", topology="linear", pairs=None,
                final_rot_layer: bool = True) -> int:
    _require()
    o, _arr = _hea_opts(layers, rot, entangler, topology, pairs, final_rot_layer)
    return _nparams("hyq_ansatz_hea_nparams", int(lib.hyq_ansatz_hea_nparams(_abi.check_int("nqubits", nqubits, 1, 62), byref(o))))


def hea(nqubits: int, layers: int = 1, rot="ry_rz", entangler="cx", topology="linear", pairs=None,
        final_rot_layer: bool = True) -> OwnedCircuit:
    """Hardware-efficient ansatz: per layer rotations on every qubit then the entangler on every topology pair.
    rot: ry | ry_rz | rx_rz | u3; entangler: cx | cz | ecr; topology: linear | ring | brick | full | custom (pairs)."""
    _require()
    o, _arr = _hea_opts(layers, rot, entangler, topology, pairs, final_rot_layer)
    return _build("hyq_ansatz_hea_new", _abi.check_int("nqubits", nqubits, 1, 62), byref(o))


def ry_cz(nqubits: int, nbonds: int = 0, init_bitstring: int = 0) -> OwnedCircuit:
    """Trap #1 single-bond RY-CZ ansatz (the VQLS default layout); nbonds = 0 => default bond count."""
    _require()
    n = _abi.check_int("nqubits", nqubits, 1, 62)
    return _build("hyq_ansatz_ry_cz_new", n, _abi.check_int("nbonds", nbonds, 0, 1000000),
                  _abi.check_int("init_bitstring", init_bitstring, 0, (1 << n) - 1))


def np_fabric_nparams(nqubits: int, kind="givens", layers: int = 1) -> int:
    _require()
    return _nparams("hyq_ansatz_np_fabric_nparams", int(lib.hyq_ansatz_np_fabric_nparams(
        _abi.check_int("nqubits", nqubits, 1, 62), _enum("kind", kind, _NP), _abi.check_int("layers", layers, 1, 1000000))))


def np_fabric(nqubits: int, kind="givens", layers: int = 1, init_bitstring: int = 0) -> OwnedCircuit:
    """Number-preserving fabric: givens (N conserved) or qnp (N_alpha, N_beta, S^2 conserved; interleaved spins)."""
    _require()
    n = _abi.check_int("nqubits", nqubits, 1, 62)
    return _build("hyq_ansatz_np_fabric_new", n, _enum("kind", kind, _NP), _abi.check_int("layers", layers, 1, 1000000),
                  _abi.check_int("init_bitstring", init_bitstring, 0, (1 << n) - 1))


def _ucc_opts(n_modes, n_alpha, n_beta, spin_order, variant, trotter_steps, trotter_order, hf_override):
    o = HyqUccsdOptions()
    lib.hyq_uccsd_options_init(byref(o))
    o.n_modes = _abi.check_int("n_modes", n_modes, 0, 62)
    o.n_alpha = _abi.check_int("n_alpha", n_alpha, 0, 31)
    o.n_beta = _abi.check_int("n_beta", n_beta, 0, 31)
    o.spin_order = _enum("spin_order", spin_order, _SPIN)
    o.variant = _enum("variant", variant, _VARIANT)
    o.trotter_steps = _abi.check_int("trotter_steps", trotter_steps, 1, 1000000)
    o.trotter_order = _abi.check_int("trotter_order", trotter_order, 1, 2)
    o.hf_override = _abi.check_int("hf_override", hf_override, 0, U64)
    return o


def uccsd_nparams(n_modes: int, n_alpha: int, n_beta: int, spin_order="interleaved", variant="spin_conserving") -> int:
    _require()
    return _nparams("hyq_ansatz_uccsd_nparams",
                    int(lib.hyq_ansatz_uccsd_nparams(byref(_ucc_opts(n_modes, n_alpha, n_beta, spin_order, variant, 1, 1, 0)))))


def uccsd(n_modes: int, n_alpha: int, n_beta: int, spin_order="interleaved", variant="spin_conserving",
          trotter_steps: int = 1, trotter_order: int = 1, hf_override: int = 0) -> OwnedCircuit:
    """Trotterized JW UCCSD on n_modes fermion modes (variant spin_conserving | singlet)."""
    _require()
    o = _ucc_opts(n_modes, n_alpha, n_beta, spin_order, variant, trotter_steps, trotter_order, hf_override)
    return _build("hyq_ansatz_uccsd_new", byref(o))


# ================================================================== feature maps
class FeatureMap:
    """A feature-map spec plus its circuit. kind: angle | reupload | zz | iqp | pauli. `.circuit` is the
    OwnedCircuit; `.expand(X)` returns the rows the circuit binds (raw row + pair features); `.nparams`."""

    def __init__(self, kind, nqubits: int, nfeatures: Optional[int] = None, reps: int = 1, rot_gate="ry",
                 entanglement=None, trainable: bool = False, weights: Optional[Sequence[float]] = None,
                 paulis: Optional[str] = None):
        _require()
        s = HyqFmapSpec()
        lib.hyq_fmap_spec_init(byref(s))
        s.kind = _enum("kind", kind, _FMAP)
        s.nqubits = _abi.check_int("nqubits", nqubits, 1, 62)
        s.nfeatures = _abi.check_int("nfeatures", nqubits if nfeatures is None else nfeatures, 1, 2 ** 31 - 1)
        s.reps = _abi.check_int("reps", reps, 1, 2 ** 31 - 1)
        s.rot_gate = _enum("rot_gate", rot_gate, _GATE)
        s.entanglement = 0 if entanglement is None else _enum("entanglement", entanglement, _TOPO)
        s.trainable = _flag("trainable", trainable)
        self._w = None
        if weights is not None:
            if len(weights) != s.reps * s.nqubits:
                raise ValueError("weights needs reps * nqubits = %d values, got %d" % (s.reps * s.nqubits, len(weights)))
            self._w = _abi.doubles([_abi.check_float("weights", v) for v in weights])
            s.weights = ctypes.cast(self._w, POINTER(c_double))
        if paulis is not None and not isinstance(paulis, str):
            raise TypeError("paulis must be a str such as \"Z,ZZ\", got %r" % type(paulis).__name__)
        self._p = paulis.encode("ascii") if paulis is not None else None
        s.paulis = self._p
        self.spec = s
        self.nparams = int(lib.hyq_fmap_nparams(byref(s)))
        if self.nparams < 0:
            raise ValueError("invalid feature-map spec (see hyq_fmap_spec in ansatz.h)")
        self.npairs = int(lib.hyq_fmap_npairs(byref(s)))
        self.nfeatures, self.nqubits = int(s.nfeatures), int(s.nqubits)
        self.circuit = _build("hyq_fmap_new", byref(s))

    def expand(self, X: Sequence[Sequence[float]]):
        """Rows [x, pair features] (len nfeatures + npairs); trainable parameters are NOT appended."""
        rows = [list(r) for r in X]
        if not rows or any(len(r) != self.nfeatures for r in rows):
            raise ValueError("X must be non-empty rows of %d features" % self.nfeatures)
        for r in rows:
            for v in r:
                if not math.isfinite(_abi.check_float("X", v)):
                    raise ValueError("X contains a non-finite feature")
        w = self.nfeatures + self.npairs
        xin = _abi.doubles([v for r in rows for v in r])
        out = (c_double * (w * len(rows)))()
        rc = lib.hyq_fmap_expand_features(byref(self.spec), xin, len(rows), self.nfeatures, out)
        if rc < 0:
            raise HyqError(rc, "hyq_fmap_expand_features failed (status %d)" % rc)
        return [list(out[i * w:(i + 1) * w]) for i in range(len(rows))]


# ================================================================== extended kernel runner
class QKernelExt(Algorithm):
    """Six kernel estimators on one feature map. mode: adjoint | destructive_swap | swap_test | pqk_exact |
    pqk_shadow | helstrom; task: gram | krr | svm (helstrom for mode helstrom). X rows bind all feature-map
    parameters (pass FeatureMap.expand(X)). Report: Gram (row-major N x N) / predictions / decision values."""

    def __init__(self, feature_map, X: Sequence[Sequence[float]], y: Optional[Sequence[float]] = None,
                 mode="adjoint", task=None, sample_weights: Optional[Sequence[float]] = None, **options):
        _require()
        o = HyqQkernelExtOptions()
        lib.hyq_qkernel_ext_options_init(byref(o))
        o.mode = _enum("mode", mode, _MODE)
        o.task_kind = _enum("task", task if task is not None else ("helstrom" if o.mode == 6 else "gram"), _TASK)
        types = {f[0]: f[1] for f in HyqQkernelExtOptions._fields_}
        for k, v in options.items():
            if k in ("struct_size", "reserved", "sample_weights", "mode", "task_kind") or k not in types:
                raise ValueError("unknown QKernelExt option %r" % k)
            t = types[k]
            if k in ("clip_psd", "normalize_diagonal"):
                v = _flag01(k, v)
            elif t is c_double:
                v = _abi.check_float(k, v)
            elif t is c_int32:  # Trap #38: range-check, never wrap mod 2^32 (bool rejected by check_int)
                v = _abi.check_int(k, v, -2 ** 31, 2 ** 31 - 1)
            else:  # c_uint64 / c_size_t
                v = _abi.check_int(k, v, 0, (1 << (8 * ctypes.sizeof(t))) - 1)
            setattr(o, k, v)
        pins: list = []
        fp = _cp(feature_map, pins)
        ns, nf = len(X), (len(X[0]) if X else 0)
        if ns == 0 or any(len(r) != nf for r in X):
            raise ValueError("X must be a non-empty rectangular list of rows")
        if nf != int(fp.contents.nparams):
            raise ValueError("X has %d columns but the feature map has %d parameters (expand the rows?)" % (nf, int(fp.contents.nparams)))
        if y is not None and len(y) != ns:
            raise ValueError("y needs one value per row (%d), got %d" % (ns, len(y)))
        xs = _abi.doubles([_abi.check_float("X", v) for r in X for v in r])
        ys = _abi.doubles([_abi.check_float("y", v) for v in y]) if y is not None else None
        sw = None
        if sample_weights is not None:
            sw_list = list(sample_weights)  # Trap #38: C reads exactly n_train weights, so the length is enforced here
            if int(o.n_train) == 0 or len(sw_list) != int(o.n_train):
                raise ValueError("sample_weights needs exactly n_train = %d values, got %d" % (int(o.n_train), len(sw_list)))
            sw = _abi.doubles([_abi.check_float("sample_weights", v) for v in sw_list])
            o.sample_weights = ctypes.cast(sw, POINTER(c_double))
        self.nsamples, self.mode = ns, int(o.mode)
        super().__init__(lib.hyq_qkernel_ext_new(fp, xs, ns, nf, ys, byref(o)), "hyq_qkernel_ext_new",
                         (feature_map, pins, xs, ys, sw, o))


# ================================================================== helpers
def prep_bitstring(nqubits: int, mask: int) -> OwnedCircuit:
    _require()
    n = _abi.check_int("nqubits", nqubits, 1, 62)
    return _build("hyq_prep_bitstring_new", n, _abi.check_int("mask", mask, 0, (1 << n) - 1))


def prep_amplitudes(vec: Sequence[Union[float, complex]]) -> OwnedCircuit:
    """|0> -> vec / ||vec|| (global phase free); len(vec) = 2^n, n = 1..16; complex entries select the RZ tree."""
    _require()
    v = list(vec)
    n = len(v).bit_length() - 1
    if len(v) < 2 or (1 << n) != len(v) or n > 16:
        raise ValueError("prep_amplitudes needs 2^n amplitudes, n = 1..16 (got %d)" % len(v))
    for a in v:  # Trap #47: numbers only (bool / str refused) BEFORE the complex conversion
        if isinstance(a, bool) or not isinstance(a, numbers.Complex):
            raise TypeError("amplitudes must be numbers (bool / str rejected), got %r" % type(a).__name__)
    c = [complex(a) for a in v]
    if not all(cmath.isfinite(a) for a in c):
        raise ValueError("non-finite amplitude")
    cx = any(a.imag != 0.0 for a in c)
    flat = []
    for a in c:
        flat.extend((a.real, a.imag) if cx else (a.real,))
    return _build("hyq_prep_amplitudes_new", n, _abi.doubles(flat), 1 if cx else 0)


def trotter_circuit(nqubits: int, H: Observable, dt: float, steps: int, order: int = 2) -> OwnedCircuit:
    """exp(-i H dt)^steps by order-1 or symmetric order-2 product formulas (identity terms skipped)."""
    _require()
    if not isinstance(H, Observable):
        raise TypeError("H must be an Observable")
    d = _abi.check_float("dt", dt)
    if not math.isfinite(d):
        raise ValueError("dt must be finite")
    return _build("hyq_trotter_circuit_new", _abi.check_int("nqubits", nqubits, 1, 62), H.ptr, d,
                  _abi.check_int("steps", steps, 1, 2 ** 31 - 1), _abi.check_int("order", order, 1, 2))


def qaoa_ansatz(nqubits: int, cost_H: Observable, depth_p: int = 1, mixer="x", pairs=None,
                warm_c_star: Optional[Sequence[float]] = None, init_bitstring: int = 0) -> OwnedCircuit:
    """QAOA ansatz circuit for VQE: theta = (gamma..., beta...). mixer: x | xy_ring | xy_custom (pairs) | warm_start."""
    _require()
    if not isinstance(cost_H, Observable):
        raise TypeError("cost_H must be an Observable")
    n = _abi.check_int("nqubits", nqubits, 1, 62)
    o = HyqQaoaAnsatzOptions()
    lib.hyq_qaoa_ansatz_options_init(byref(o))
    o.depth_p = _abi.check_int("depth_p", depth_p, 1, 100000)
    o.mixer_kind = _enum("mixer", mixer, _MIXER)
    o.init_bitstring = _abi.check_int("init_bitstring", init_bitstring, 0, U64)
    arr, npr = _pairs_array(pairs)
    if arr is not None:
        o.npairs, o.pairs = npr, ctypes.cast(arr, POINTER(c_int32))
    cs = None
    if warm_c_star is not None:
        if len(warm_c_star) != n:
            raise ValueError("warm_c_star needs one value per qubit (%d)" % n)
        cs = _abi.doubles([_abi.check_float("warm_c_star", v) for v in warm_c_star])
        o.warm_c_star = ctypes.cast(cs, POINTER(c_double))
    return _build("hyq_ansatz_qaoa_new", n, cost_H.ptr, byref(o))


class VQLSAnsatz(Algorithm):
    """hyq_vqls on a caller ansatz: real gates only (H, X, Z, CX, CZ, SWAP, RY), each parameter used once, scale +-1."""

    def __init__(self, A: Csr, b: Sequence[float], ansatz, **options):
        _require()
        if len(b) != A.nrows:
            raise ValueError("VQLSAnsatz: len(b) = %d must equal A.nrows = %d" % (len(b), A.nrows))
        pins: list = []
        ap = _cp(ansatz, pins)
        o, bb = _opts(_abi.HyqVqlsOptions, "vqls", options), _abi.doubles([_abi.check_float("b", v) for v in b])
        super().__init__(lib.hyq_vqls_ansatz_new(A.ptr, bb, ap, byref(o)), "hyq_vqls_ansatz_new", (A, bb, ansatz, pins, o))
