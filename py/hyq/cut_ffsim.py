"""Optional ffsim / spin-sector interop for entanglement forging (r027b). Imports nothing outside the standard
library and hyq: ffsim, Qiskit and numpy are never imported here, and `import hyq` does not import this module.

    from hyq import cut, cut_ffsim
    H8 = cut_ffsim.blocked_jw_from_fermion_tensors(h1, g2, core_energy)      # 2N-qubit blocked-spin Observable
    U, phi = cut_ffsim.from_ffsim_hop_operator(hop_op)                       # any object with norb / interaction_pairs / thetas
    bA, bB = cut_ffsim.occupations_to_bitstrings([([0, 1], [0, 1]), ([0, 2], [0, 2])], 4)
    cut.forge_eval_energy(U, phi, bA, H8, backend, bitstrings_B=bB, spin_symmetric=bB is not None and 0 or 1)

Conventions. Mode (p, sigma) maps to qubit p + N * sigma (blocked spin: qubits 0..N-1 are sector A = alpha, N..2N-1
are sector B = beta). Jordan-Wigner with |1> = occupied: a_m = Z_0 ... Z_{m-1} (X_m + i Y_m) / 2. The Hamiltonian is
H = sum_{pq,s} h_pq a+_ps a_qs + 1/2 sum_{pqrs,s,t} g_pqrs a+_ps a+_rt a_st a_qs + core (chemist's-notation g, the
convention of ffsim's two_body_tensor). A hop gate Hop(theta, (p, q)) = NN(pi) G(theta) becomes CZ(p, q) and two
commuting PAULI_ROTs X_p Y_q Z_mid (scale -0.5) and Y_p X_q Z_mid (scale +0.5) on one parameter phi = 2 theta (p < q),
with Z_mid the Jordan-Wigner string on the qubits strictly between p and q. hyq_forge_hop_ansatz(EDDINS_CZ) uses the
opposite scales, i.e. its parameter phi equals -2 theta of the ffsim gate on the same pair.
"""
from __future__ import annotations

import dataclasses
import math
import operator
from dataclasses import dataclass
from typing import Dict, List, Optional, Sequence, Tuple

from . import _abi
from .algorithms import Circuit, Observable, param
from .primitives import OwnedCircuit

_Pauli = Tuple[int, int]  # (x, z) bitmasks of P = i^{popc(x & z)} X^x Z^z


def _popc(v: int) -> int:
    return bin(v).count("1")


def _pmul(a: _Pauli, b: _Pauli) -> Tuple[complex, _Pauli]:
    """P(a) P(b) = phase * P(a ^ b) in the i^{popc(x&z)} X^x Z^z convention."""
    (x1, z1), (x2, z2) = a, b
    x, z = x1 ^ x2, z1 ^ z2
    k = (_popc(x1 & z1) + _popc(x2 & z2) - _popc(x & z) + 2 * _popc(z1 & x2)) % 4
    return (1, 1j, -1, -1j)[k], (x, z)


def _op_mul(A: Dict[_Pauli, complex], B: Dict[_Pauli, complex]) -> Dict[_Pauli, complex]:
    out: Dict[_Pauli, complex] = {}
    for pa, ca in A.items():
        for pb, cb in B.items():
            ph, p = _pmul(pa, pb)
            out[p] = out.get(p, 0) + ph * ca * cb
    return out


def _ladder(m: int, dagger: bool) -> Dict[_Pauli, complex]:
    """a_m = Z_{<m} (X_m + i Y_m) / 2, a+_m = Z_{<m} (X_m - i Y_m) / 2 (Y_m = P(x = z = bit m))."""
    zs = (1 << m) - 1
    s = -0.5j if dagger else 0.5j
    return {(1 << m, zs): 0.5, (1 << m, zs | (1 << m)): s}


def _int(name: str, v, lo: int, hi: int) -> int:
    """An exact integer in [lo, hi] (Trap #47: bool, float and str refused, never truncated; numpy ints accepted)."""
    if isinstance(v, bool):
        raise TypeError("%s must be an int (bool rejected; Trap #47)" % name)
    try:
        i = operator.index(v)
    except TypeError:
        raise TypeError("%s must be an int (float / str refused, never truncated; Trap #47), got %r"
                        % (name, type(v).__name__)) from None
    return _abi.check_int(name, i, lo, hi)


def _real(name: str, v, *, finite: bool = True) -> float:
    """A real number (Trap #47: bool, str and bytes refused; numpy floats accepted); finite unless finite=False."""
    if isinstance(v, (bool, str, bytes, bytearray)):
        raise TypeError("%s must be a real number, got %r (Trap #47)" % (name, type(v).__name__))
    try:
        x = float(v)
    except (TypeError, ValueError):
        raise TypeError("%s must be a real number, got %r" % (name, type(v).__name__)) from None
    if finite and not math.isfinite(x):
        raise ValueError("%s = %r is not finite (Trap #48)" % (name, x))
    return x


def _pairs(name: str, pairs, n: int) -> List[Tuple[int, int]]:
    prs = []
    for i, pq in enumerate(list(pairs)):
        pq = tuple(pq)
        if len(pq) != 2:
            raise ValueError("%s[%d] must be a (p, q) pair" % (name, i))
        p, q = (_int("%s[%d]" % (name, i), v, 0, n - 1) for v in pq)
        if p == q:
            raise ValueError("%s[%d] = (%d, %d) acts on one mode (p == q)" % (name, i, p, q))
        prs.append((p, q))
    if not prs:
        raise ValueError("%s is empty" % name)
    return prs


def _real_matrix(name: str, t, shape: Tuple[int, ...]) -> list:
    def walk(v, depth, idx):
        if depth == len(shape):
            if isinstance(v, bool):
                raise ValueError("%s%s must be a number (bool rejected)" % (name, list(idx)))
            x = _abi.check_float("%s%s" % (name, list(idx)), float(v) if hasattr(v, "__float__") else v)
            if x != x or x in (float("inf"), float("-inf")):
                raise ValueError("%s%s must be finite" % (name, list(idx)))
            return x
        if len(v) != shape[depth]:
            raise ValueError("%s must have shape %s" % (name, shape))
        return [walk(v[i], depth + 1, idx + (i,)) for i in range(shape[depth])]
    return walk(t, 0, ())


def blocked_jw_from_fermion_tensors(one_body, two_body_chemist, core_energy: float = 0.0, *,
                                    tol: float = 1e-12) -> Observable:
    """2N-qubit blocked-spin Jordan-Wigner Observable of real spatial tensors h[N][N] and chemist's g[N][N][N][N].
    Terms with |coeff| <= tol are dropped; an imaginary residue above tol (non-Hermitian input) raises ValueError.
    Accepts nested sequences or anything indexable with len() (numpy arrays work without being imported here)."""
    N = len(one_body)
    if not 1 <= N <= 31:
        raise ValueError("N = %d spatial modes must be in 1..31 (2N <= 62 qubits)" % N)
    h = _real_matrix("one_body", one_body, (N, N))
    g = _real_matrix("two_body_chemist", two_body_chemist, (N, N, N, N))
    core = _real("core_energy", core_energy)
    tol = _real("tol", tol)
    if tol < 0:
        raise ValueError("tol must be >= 0, got %r" % tol)
    a = {(p, s): _ladder(p + N * s, False) for p in range(N) for s in range(2)}
    ad = {(p, s): _ladder(p + N * s, True) for p in range(N) for s in range(2)}
    acc: Dict[_Pauli, complex] = {(0, 0): complex(core)}

    def add(op: Dict[_Pauli, complex], w: float) -> None:
        for p, c in op.items():
            acc[p] = acc.get(p, 0) + w * c

    for p in range(N):
        for q in range(N):
            if h[p][q] != 0.0:
                for s in range(2):
                    add(_op_mul(ad[p, s], a[q, s]), h[p][q])
    for p in range(N):
        for q in range(N):
            for r in range(N):
                for t in range(N):
                    w = 0.5 * g[p][q][r][t]
                    if w == 0.0:
                        continue
                    for s in range(2):
                        for u in range(2):
                            if (p, s) == (r, u) or (q, s) == (t, u):
                                continue  # a+_x a+_x = a_x a_x = 0
                            add(_op_mul(_op_mul(ad[p, s], ad[r, u]), _op_mul(a[t, u], a[q, s])), w)
    terms = []
    for (x, z), c in sorted(acc.items()):
        if abs(c.imag) > tol:
            raise ValueError("non-Hermitian input: Pauli (x=%#x, z=%#x) has imaginary weight %.3e" % (x, z, c.imag))
        if abs(c.real) > tol:
            terms.append((x, z, c.real))
    return Observable(terms)


_HOP_FIELDS = ("norb", "interaction_pairs", "thetas")


def _extra_fields(op) -> List[str]:
    """Data fields of a duck-typed hop operator beyond norb / interaction_pairs / thetas (dataclass or plain object)."""
    if dataclasses.is_dataclass(op) and not isinstance(op, type):
        names = [f.name for f in dataclasses.fields(op)]
    else:
        names = [k for k in getattr(op, "__dict__", {}) if not k.startswith("_")]
    return [k for k in names if k not in _HOP_FIELDS]


def _hop_pairs(op) -> Tuple[int, List[Tuple[int, int]], List[float]]:
    try:
        norb, pairs, thetas = op.norb, list(op.interaction_pairs), list(op.thetas)
    except AttributeError as e:
        raise TypeError("expected an ffsim.HopGateAnsatzOperator-like object (norb, interaction_pairs, thetas): %s" % e)
    for name in _extra_fields(op):  # any other set field (e.g. ffsim's final basis rotation) is not translated
        if getattr(op, name, None) is not None:
            raise NotImplementedError("operator field %r is not translated (only norb, interaction_pairs, thetas; "
                                      "compose any extra basis rotation yourself)" % name)
    n = _int("norb", norb, 2, 31)
    prs = _pairs("interaction_pairs", pairs, n)
    ths = [_real("thetas[%d]" % i, t) for i, t in enumerate(thetas)]
    for i, t in enumerate(ths):  # Trap #48: the circuit angle is 2 * theta, so it must stay finite too
        if not math.isfinite(2.0 * t):
            raise ValueError("thetas[%d] = %r: 2 * theta overflows binary64 (Trap #48)" % (i, t))
    return n, prs, ths


def hop_circuit(norb: int, interaction_pairs: Sequence[Tuple[int, int]], nhops: int, *, cz: bool = True) -> Circuit:
    """Parametrized hop-gate sequence on norb qubits: hop r acts on interaction_pairs[r % len] with parameter r."""
    n = _int("norb", norb, 2, 31)
    prs = _pairs("interaction_pairs", interaction_pairs, n)
    nhops = _int("nhops", nhops, 0, 1 << 20)
    if not isinstance(cz, bool):
        raise TypeError("cz must be a bool, got %r" % type(cz).__name__)
    c = Circuit(n, nhops)
    for r in range(nhops):
        p, q = prs[r % len(prs)]
        if cz:
            c.cz(p, q)
        lo, hi = min(p, q), max(p, q)
        mid = ((1 << hi) - 1) ^ ((1 << (lo + 1)) - 1)
        sgn = 1.0 if p < q else -1.0  # G(theta, (q, p)) = G(-theta, (p, q))
        # a+_lo a_hi - h.c. = (i/2)(X_lo Y_hi - Y_lo X_hi) Z_mid, so G(theta) = exp(+i theta/2 XY) exp(-i theta/2 YX);
        # PAULI_ROT is exp(-i a/2 P), hence scale -1/2 on XY and +1/2 on YX for phi = 2 theta (a = -theta, +theta)
        c.pauli_rot(param(r, -0.5 * sgn), x=(1 << lo) | (1 << hi), z=(1 << hi) | mid)  # X_lo Y_hi Z_mid
        c.pauli_rot(param(r, 0.5 * sgn), x=(1 << lo) | (1 << hi), z=(1 << lo) | mid)   # Y_lo X_hi Z_mid
    return c


def from_ffsim_hop_operator(hop_op, *, hop_variant: str = "hop") -> Tuple[Circuit, List[float]]:
    """(circuit, phi) for a duck-typed ffsim.HopGateAnsatzOperator: hop r on interaction_pairs[r % len] with
    phi_r = 2 theta_r. hop_variant "hop" keeps the NN(pi) = CZ factor; "givens" drops it (plain Givens rotations)."""
    if hop_variant not in ("hop", "givens"):
        raise ValueError("hop_variant must be 'hop' or 'givens'")
    n, prs, th = _hop_pairs(hop_op)
    return hop_circuit(n, prs, len(th), cz=hop_variant == "hop"), [2.0 * t for t in th]


def _occ_mask(name: str, occ, n_modes: int) -> int:
    m = 0
    for i, p in enumerate(occ):
        p = _int("%s[%d]" % (name, i), p, 0, n_modes - 1)
        if m >> p & 1:
            raise ValueError("%s lists mode %d twice" % (name, p))
        m |= 1 << p
    return m


def occupations_to_bitstrings(reference_occupations, n_modes: int) -> Tuple[List[int], Optional[List[int]]]:
    """Occupation lists -> (bitstrings_A, bitstrings_B or None), b = sum(1 << p for p in occ). Entries are either a
    closed-shell occupation list (both sectors) or an (occ_alpha, occ_beta) pair. bitstrings_B is None when every
    beta string equals its alpha string; otherwise pass it with spin_symmetric = 0 (H3). Absorbing the beta strings
    into circuit_B as V X^c is exact only for a constant XOR offset c (see xor_offset)."""
    n = _int("n_modes", n_modes, 1, 31)
    A, B = [], []
    for k, ref in enumerate(reference_occupations):
        ref = list(ref)
        pair = len(ref) == 2 and all(hasattr(r, "__len__") for r in ref)
        oa, ob = (ref[0], ref[1]) if pair else (ref, ref)
        A.append(_occ_mask("occupations[%d] alpha" % k, oa, n))
        B.append(_occ_mask("occupations[%d] beta" % k, ob, n))
    if not A:
        raise ValueError("reference_occupations is empty")
    return A, (None if A == B else B)


def xor_offset(bitstrings_A: Sequence[int], bitstrings_B: Sequence[int]) -> Optional[int]:
    """The constant c with b_B = b_A ^ c for every n, or None when the offset depends on n (then V X^c is not exact)."""
    A, B = list(bitstrings_A), list(bitstrings_B)
    if not A or len(A) != len(B):
        raise ValueError("xor_offset needs two non-empty bitstring lists of equal length, got %d and %d" % (len(A), len(B)))
    offs = {_int("bitstrings_A[%d]" % i, a, 0, (1 << 62) - 1) ^ _int("bitstrings_B[%d]" % i, b, 0, (1 << 62) - 1)
            for i, (a, b) in enumerate(zip(A, B))}
    return offs.pop() if len(offs) == 1 else None


@dataclass
class ForgedSubcircuit:
    b_n: int
    b_m: int
    phase_p: int
    circuit: OwnedCircuit
    snapshot: object = None  # NativeSnapshot when compiled


def compile_forged_subcircuits(circuit_A, bitstrings_A: Sequence[int], compiler_or_hw=None, *,
                               phases: Sequence[int] = (0, 1, 2, 3), theta=None, include_qasm3: bool = False,
                               **compile_opts) -> List[ForgedSubcircuit]:
    """Every N-qubit Schrodinger forging circuit: |b_n> U for each n and |phi^p_{b_n b_m}> U for n < m and p in phases.
    compiler_or_hw: None (circuits only), a hyq.Compiler, or a hyq.Hardware (then Compiler(hw, **compile_opts); its
    default backend_kind is HYQ_COMPILER_QISKIT_C, which routes through Qiskit's C API when libhyq was built with
    USE_QISKIT_C=1 and through the deterministic built-in pass otherwise). theta / include_qasm3 go to
    compile_snapshot (theta is required for QASM 3 export of a parametrized U)."""
    from . import cut  # deferred: keeps this module importable against a pre-r027a libhyq
    from .backends import Compiler
    from .hardware import Hardware
    comp, owned = None, False
    if isinstance(compiler_or_hw, Compiler):
        if compile_opts:
            raise ValueError("compile options apply only when a Hardware is given")
        comp = compiler_or_hw
    elif isinstance(compiler_or_hw, Hardware):
        comp, owned = Compiler(compiler_or_hw, **compile_opts), True
    elif compiler_or_hw is not None:
        raise TypeError("compiler_or_hw must be None, a hyq.Compiler or a hyq.Hardware")
    out = []
    try:  # NIT-02: a compiler made here is closed here; on failure, the circuits made so far are closed too
        N = int(getattr(circuit_A, "nqubits", 0) or circuit_A.ptr.contents.nqubits)
        bits = [_int("bitstrings_A[%d]" % i, b, 0, (1 << N) - 1) for i, b in enumerate(bitstrings_A)]
        ph = [_int("phases[%d]" % i, p, 0, 3) for i, p in enumerate(phases)]
        jobs = [(b, b, 0) for b in bits] + [(bits[n], bits[m], p) for n in range(len(bits))
                                             for m in range(n + 1, len(bits)) for p in ph]
        for bn, bm, p in jobs:
            oc = cut.forge_prep_phi_circuit(N, bn, bm, p, circuit_A)
            try:
                snap = comp.compile_snapshot(oc, theta=theta, include_qasm3=include_qasm3) if comp is not None else None
            except BaseException:
                oc.close()
                raise
            out.append(ForgedSubcircuit(bn, bm, p, oc, snap))
    except BaseException:
        for f in out:
            f.circuit.close()
        raise
    finally:
        if owned:
            comp.close()
    return out


__all__ = ["ForgedSubcircuit", "blocked_jw_from_fermion_tensors", "compile_forged_subcircuits",
           "from_ffsim_hop_operator", "hop_circuit", "occupations_to_bitstrings", "xor_offset"]
