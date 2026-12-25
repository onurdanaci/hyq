"""r022b: ansatz / feature-map / extended-kernel library from Python (stdlib only). Run: make test-ansatz.

Oracle: a pure-Python statevector (_pysv) written from the header formulas, never from the C builders.
  * import-time struct_size checks; nparams helpers == circuit nparams; content-hashed ids repeat; to_circuit / draw;
  * full Pauli tomography (4^n AVERAGES) of HEA / RY-CZ / feature maps / QAOA X mixer / prep_amplitudes vs the
    oracle (|err| < 1e-13); UCCSD and QNP (N_alpha, N_beta) sectors from the exact Z-string Walsh distribution;
  * QKernelExt: all six modes vs the oracle Gram / decision values (< 1e-12) on NoiselessSim;
  * noisy ibmq-ourense DESTRUCTIVE_SWAP: normalize_diagonal gives K_ii = 1 (raw purities < 1);
  * VQLSAnsatz on an RY + CX HEA solves a 3Q system; argument validation (ValueError / HyqError);
  * CUDA build only: GpuNoiselessSim / GpuNoisySim kernels == CPU (< 1e-13), PQK_SHADOW bitwise identical.
  * Re-Strike #1 (Carbon FAIL 501490a): every audit reproducer refused or exact (gate_restrike1).
"""
from __future__ import annotations

import cmath
import math
import random
import sys
import time
from pathlib import Path

import hyq
from hyq import Compiler, Csr, Hardware, HyqError, NoiselessSim, NoisySim, Observable
from hyq import _abi
from hyq import ansatz as ha

sys.path.insert(0, str(Path(__file__).resolve().parent))
from _pysv import PySV, expect, inner, pauli_apply  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
OURENSE = ROOT / "hardware_configs" / "ibmq-ourense-2019-09-29"
CHECKS = FAILS = 0
TOL = 1e-13
RNG = random.Random(0x022B)


def check(ok: bool, msg: str) -> None:
    global CHECKS, FAILS
    CHECKS += 1
    if not ok:
        FAILS += 1
        print("FAIL: " + msg)


def raises(exc, fn, *a, **kw):
    try:
        fn(*a, **kw)
    except exc as e:
        return e
    return None


# ------------------------------------------------------------------ oracle helpers
def pexp(sv: PySV, x: int, z: int, a: float) -> PySV:
    """sv <- exp(-i a P) sv."""
    p = pauli_apply(sv.a, x, z)
    c, s = math.cos(a), math.sin(a)
    sv.a = [c * u - 1j * s * v for u, v in zip(sv.a, p)]
    return sv


def all_paulis(n: int):
    return [(x, z) for x in range(1 << n) for z in range(1 << n)]


def tomography_err(backend, oc, theta, sv: PySV) -> float:
    n = oc.nqubits
    ps = all_paulis(n)
    obs = [Observable([(x, z, 1.0)]) for x, z in ps]
    m, _, _, _ = backend.eval_averages(oc, obs, theta=theta)
    return max(abs(m[i] - expect(sv.a, x, z)) for i, (x, z) in enumerate(ps))


def z_distribution(backend, oc, theta):
    n = oc.nqubits
    obs = [Observable([(0, s, 1.0)]) if s else Observable([(0, 0, 1.0)]) for s in range(1 << n)]
    m, _, _, _ = backend.eval_averages(oc, obs, theta=theta)
    dim = 1 << n
    return [sum(m[s] * (-1 if bin(s & b).count("1") & 1 else 1) for s in range(dim)) / dim for b in range(dim)]


# ------------------------------------------------------------------ gate: layout, helpers, ids
def gate_layout() -> None:
    check(ha.HAVE_ANSATZ_SYMBOLS, "libhyq exports the r022b symbols")
    for T, size in ((ha.HyqHeaOptions, 48), (ha.HyqUccsdOptions, 48), (ha.HyqFmapSpec, 56),
                    (ha.HyqQkernelExtOptions, 104), (ha.HyqQaoaAnsatzOptions, 48)):
        import ctypes
        check(ctypes.sizeof(T) == size, "%s ctypes sizeof %d == %d (C sizeof checked at import)" % (T.__name__, ctypes.sizeof(T), size))
    for kw in ({"rot": "ry"}, {"rot": "u3", "layers": 3}, {"rot": "rx_rz", "final_rot_layer": False}):
        check(ha.hea_nparams(4, **kw) == ha.hea(4, **kw).nparams, "hea_nparams == circuit nparams %r" % kw)
    check(ha.uccsd_nparams(8, 2, 2, variant="singlet") == 14 == ha.uccsd(8, 2, 2, variant="singlet").nparams, "uccsd singlet (8,2,2): 2OV + C(OV,2) = 14")
    check(ha.uccsd_nparams(8, 2, 2) == 26, "uccsd spin-conserving (8,2,2): 4 + 4 + 1 + 1 + 16 = 26")
    check(ha.np_fabric_nparams(8, "qnp", 2) == 12 == ha.np_fabric(8, "qnp", 2, 0x33).nparams, "qnp nparams layers (n - 2)")
    a, b = ha.hea(3, layers=2, topology="full"), ha.hea(3, layers=2, topology="full")
    check(a.id == b.id and a.id != ha.hea(3, layers=2, topology="ring").id, "content-hashed ids (equal content, equal id)")
    c = a.to_circuit()
    check(c.nparams == a.nparams and len(a.draw("text")) > 0, "OwnedCircuit.to_circuit / draw on an ansatz")
    check(all(op.a[k].param >= -1 for op in a.ops for k in range(3)), "unused angle slots param = -1")


# ------------------------------------------------------------------ gate: states vs the oracle
def gate_states() -> None:
    with NoiselessSim() as be:
        # HEA ry_rz + cx on a ring
        th = [RNG.uniform(-math.pi, math.pi) for _ in range(ha.hea_nparams(3, layers=2, topology="ring"))]
        oc = ha.hea(3, layers=2, topology="ring")
        sv, k = PySV(3), 0
        for layer in range(3):
            for q in range(3):
                sv.ry(q, th[k]); sv.rz(q, th[k + 1]); k += 2
            if layer < 2:
                for p, q in ((0, 1), (1, 2), (2, 0)):
                    sv.cx(p, q)
        check(tomography_err(be, oc, th, sv) < TOL, "hea ry_rz / cx / ring == oracle (4^3 Paulis)")
        # RY-CZ default (4 bonds on 3Q)
        oc = ha.ry_cz(3, init_bitstring=0b010)
        th = [RNG.uniform(-math.pi, math.pi) for _ in range(oc.nparams)]
        sv = PySV(3); sv.x(1)
        for q in range(3):
            sv.ry(q, th[q])
        placed, par = 0, 0
        while placed < 4:
            for q in range(par, 2, 2):
                if placed < 4:
                    sv.cz(q, q + 1); sv.ry(q, th[3 + 2 * placed]); sv.ry(q + 1, th[4 + 2 * placed]); placed += 1
            par ^= 1
        check(tomography_err(be, oc, th, sv) < TOL, "ry_cz default == oracle")
        # feature maps: ZZ (linear), IQP (full), ANGLE rx, PAULI "X,YZ", REUPLOAD trainable + weights
        x = [0.3, -1.1, 0.7]
        for kind, kw in (("zz", {"entanglement": "linear", "reps": 2}), ("iqp", {}), ("angle", {"rot_gate": "rx"}),
                         ("pauli", {"paulis": "X,YZ"})):
            fm = ha.FeatureMap(kind, 3, **kw)
            row = fm.expand([x])[0]
            sv = PySV(3)
            pairs = [(0, 1), (1, 2)] if kw.get("entanglement") == "linear" else [(0, 1), (0, 2), (1, 2)]
            if kind == "angle":
                for q in range(3):
                    sv.rx(q, x[q])
            for _ in range(kw.get("reps", 1) if kind != "angle" else 0):
                for q in range(3):
                    sv.h(q)
                if kind == "pauli":
                    for q in range(3):
                        pexp(sv, 1 << q, 0, x[q])
                    for p, q in pairs:
                        pexp(sv, 1 << p, (1 << p) | (1 << q), (math.pi - x[p]) * (math.pi - x[q]))  # Y_p Z_q
                else:
                    for q in range(3):
                        pexp(sv, 0, 1 << q, x[q])
                    for p, q in pairs:
                        ph = (math.pi - x[p]) * (math.pi - x[q]) if kind == "zz" else x[p] * x[q]
                        pexp(sv, 0, (1 << p) | (1 << q), ph)
            check(len(row) == fm.nparams and tomography_err(be, fm.circuit, row, sv) < TOL, "feature map %s %r == oracle" % (kind, kw))
        w = [0.5, -1.3, 2.0, 0.8]
        fm = ha.FeatureMap("reupload", 2, nfeatures=3, reps=2, trainable=True, weights=w)
        tr = [RNG.uniform(-1, 1) for _ in range(8)]
        sv = PySV(2)
        for r in range(2):
            for q in range(2):
                sv.ry(q, w[2 * r + q] * x[(2 * r + q) % 3]); sv.ry(q, tr[2 * (2 * r + q)]); sv.rz(q, tr[2 * (2 * r + q) + 1])
            sv.cz(0, 1)
        check(fm.nparams == 11 and tomography_err(be, fm.circuit, x + tr, sv) < TOL, "reupload trainable + weights == oracle")
        # QAOA X mixer p = 2
        C = Observable([("ZZI", 0.5), ("IZZ", -0.8), ("ZIZ", 0.25)])
        oc = ha.qaoa_ansatz(3, C, depth_p=2)
        th = [0.4, -0.3, 0.9, 0.2]
        sv = PySV(3)
        for q in range(3):
            sv.h(q)
        for l in range(2):
            for xz, c in ((0b110, 0.5), (0b011, -0.8), (0b101, 0.25)):
                pexp(sv, 0, xz, th[l] * c)
            for q in range(3):
                sv.rx(q, 2 * th[2 + l])
        check(tomography_err(be, oc, th, sv) < TOL, "qaoa_ansatz X mixer p = 2 == oracle")
        cs = [0.2, 0.75, 0.5]
        dist = z_distribution(be, ha.qaoa_ansatz(3, C, depth_p=1, mixer="warm_start", warm_c_star=cs), [0.0, 0.0])
        check(max(abs(sum(p for b, p in enumerate(dist) if b >> q & 1) - cs[q]) for q in range(3)) < TOL, "warm start: P(q = 1) = c*_q at zero parameters")
        # prep_amplitudes complex 3Q
        v = [complex(RNG.uniform(-1, 1), RNG.uniform(-1, 1)) for _ in range(8)]
        nrm = math.sqrt(sum(abs(a) ** 2 for a in v))
        sv = PySV(3); sv.a = [a / nrm for a in v]
        check(tomography_err(be, ha.prep_amplitudes(v), None, sv) < TOL, "prep_amplitudes complex 3Q == target")
        # sectors: UCCSD singlet (6,1,1) blocked order and QNP
        oc = ha.uccsd(6, 1, 1, spin_order="blocked", variant="singlet", trotter_order=2, trotter_steps=2)
        dist = z_distribution(be, oc, [RNG.uniform(-1, 1) for _ in range(oc.nparams)])
        leak = max(p for b, p in enumerate(dist) if bin(b & 0b000111).count("1") != 1 or bin(b & 0b111000).count("1") != 1)
        check(leak < TOL, "uccsd blocked singlet conserves (Na, Nb) (leak %.1e)" % leak)
        oc = ha.np_fabric(6, "qnp", 2, init_bitstring=0b001100)
        dist = z_distribution(be, oc, [RNG.uniform(-3, 3) for _ in range(oc.nparams)])
        leak = max(p for b, p in enumerate(dist) if bin(b & 0b010101).count("1") != 1 or bin(b & 0b101010).count("1") != 1)
        check(leak < TOL, "qnp conserves (Na, Nb) with an occupied interior spatial mode (leak %.1e)" % leak)


# ------------------------------------------------------------------ gate: kernels
def zz_state(x):
    sv = PySV(3)
    for q in range(3):
        sv.h(q)
    for q in range(3):
        pexp(sv, 0, 1 << q, x[q])
    for p, q in ((0, 1), (1, 2)):
        pexp(sv, 0, (1 << p) | (1 << q), (math.pi - x[p]) * (math.pi - x[q]))
    return sv


def bloch(sv, q):
    return [expect(sv.a, 1 << q, 0), expect(sv.a, 1 << q, 1 << q), expect(sv.a, 0, 1 << q)]


def gate_kernels() -> None:
    X = [[RNG.uniform(-1.5, 1.5) for _ in range(3)] for _ in range(5)]
    fm = ha.FeatureMap("zz", 3, entanglement="linear")
    Xe = fm.expand(X)
    st = [zz_state(x) for x in X]
    F = [[abs(inner(a.a, b.a)) ** 2 for b in st] for a in st]
    g = 0.6
    PQ = [[math.exp(-g * 0.5 * sum((u - v) ** 2 for q in range(3) for u, v in zip(bloch(a, q), bloch(b, q)))) for b in st] for a in st]
    with NoiselessSim() as be:
        for mode in ("adjoint", "destructive_swap", "swap_test", "pqk_exact"):
            for nd in ((0, 1) if mode == "destructive_swap" else (0,)):
                K = hyq.run(ha.QKernelExt(fm.circuit, Xe, mode=mode, clip_psd=0, normalize_diagonal=nd, rbf_gamma=g), be).values
                ref = PQ if mode == "pqk_exact" else F
                err = max(abs(K[5 * i + j] - ref[i][j]) for i in range(5) for j in range(5))
                check(len(K) == 25 and err < 1e-12, "QKernelExt %s (normalize %d) == oracle Gram (%.1e)" % (mode, nd, err))
        e = []
        for S in (200, 6400):
            K = hyq.run(ha.QKernelExt(fm.circuit, Xe, mode="pqk_shadow", clip_psd=0, rbf_gamma=g, n_snapshots=S, seed=3), be).values
            e.append(max(abs(K[5 * i + j] - PQ[i][j]) for i in range(5) for j in range(5)))
        check(e[1] < 0.6 * e[0] and e[1] < 0.05, "pqk_shadow converges to pqk_exact (S=200 %.3g, S=6400 %.3g)" % tuple(e))
        y, w = [1.0, -1.0, 1.0, -1.0, 1.0], [0.5, 0.3, 0.2]
        dv = hyq.run(ha.QKernelExt(fm.circuit, Xe, y, mode="helstrom", n_train=3, fidelity_copies=2, sample_weights=w), be).values
        ref = [sum(w[m] * y[m] * F[m][t] ** 2 for m in range(3)) for t in (3, 4)]
        check(len(dv) == 2 and max(abs(a - b) for a, b in zip(dv, ref)) < 1e-12, "helstrom n_c = 2 decision values == oracle")
        rep = hyq.run(ha.QKernelExt(fm.circuit, Xe, [1.0, -1.0, 1.0, 1.0, -1.0], mode="swap_test", task="svm", n_train=5), be)
        check(len(rep.values) == 5 and 0.0 <= rep.error <= 1.0, "swap_test SVM: training predictions + error rate")


def gate_noisy() -> None:
    hw = Hardware.from_json(OURENSE)
    fm = ha.FeatureMap("angle", 2, rot_gate="ry")
    X = [[0.3, -0.8], [1.2, 0.4], [-0.5, 2.0]]
    with Compiler(hw) as comp, NoisySim(hw, comp, seed=9, method=_abi.HYQ_SIM_SUPEROP_2N, cp_policy=_abi.HYQ_CP_CLIP_AER) as ns:
        raw = hyq.run(ha.QKernelExt(fm.circuit, X, mode="destructive_swap", clip_psd=0), ns).values
        nrm = hyq.run(ha.QKernelExt(fm.circuit, X, mode="destructive_swap", clip_psd=0, normalize_diagonal=1), ns).values
        # purities measured independently with the r022a primitive on the same noisy backend
        P = [hyq.eval_destructive_swap(fm.circuit, fm.circuit, ns, theta=x + x).value.real for x in X]
    check(all(p < 1.0 - 1e-6 for p in P), "noisy purities Tr(rho_i^2) < 1 (%s)" % [round(p, 6) for p in P])
    check(all(raw[4 * i] == 1.0 for i in range(3)), "unnormalized diagonal: K_ii = 1 by convention (not measured)")
    check(all(nrm[4 * i] == 1.0 for i in range(3)), "noisy destructive SWAP normalize_diagonal: K_ii = 1 exactly")
    d = max(abs(nrm[3 * i + j] - raw[3 * i + j] / math.sqrt(P[i] * P[j])) for i in range(3) for j in range(3) if i != j)
    check(d < 1e-12, "normalized K_ij = K_ij / sqrt(P_i P_j) with independently measured purities (|d| %.1e)" % d)
    check(all(nrm[3 * i + j] > raw[3 * i + j] for i in range(3) for j in range(3) if i != j), "normalization lifts the noise-damped off-diagonal")


def gate_vqls_and_errors() -> None:
    A = [[3.0 + 0.25 * i if i == j else (0.4 if abs(i - j) == 1 else (-0.3 if abs(i - j) == 4 else 0.0)) for j in range(8)] for i in range(8)]
    b = [1.0 + 0.2 * i - 0.05 * i * i for i in range(8)]
    U = ha.hea(3, layers=3, rot="ry", entangler="cx")
    with NoiselessSim() as be:
        rep = hyq.run(ha.VQLSAnsatz(Csr.from_dense(A), b, U, refine_passes=3, max_iters=60), be)
    check(len(rep.values) == 8 and rep.error < 1e-6, "VQLSAnsatz on an RY + CX HEA solves 3Q (residual %.1e)" % rep.error)
    check(raises(HyqError, ha.VQLSAnsatz, Csr.from_dense(A), b, ha.hea(3)) is not None, "VQLSAnsatz refuses RZ (HyqError)")
    check(raises(ValueError, ha.hea, 3, rot="rz") is not None, "unknown rot name -> ValueError")
    check(raises(HyqError, ha.uccsd, 5, 1, 1) is not None, "odd n_modes -> HyqError(E_ARG)")
    check(raises(ValueError, ha.prep_amplitudes, [1.0, 2.0, 3.0]) is not None, "prep_amplitudes length not 2^n")
    check(raises(ValueError, ha.prep_amplitudes, [1.0, float("nan")]) is not None, "prep_amplitudes NaN")
    fm = ha.FeatureMap("zz", 3)
    check(raises(ValueError, ha.QKernelExt, fm.circuit, [[0.1, 0.2, 0.3]]) is not None, "raw rows on a bilinear map -> ValueError (expand first)")
    check(raises(ValueError, ha.QKernelExt, fm.circuit, fm.expand([[0.1, 0.2, 0.3]]), bogus=1) is not None, "unknown option -> ValueError")
    check(raises(HyqError, ha.QKernelExt, fm.circuit, fm.expand([[0.1, 0.2, 0.3]]), mode="adjoint", normalize_diagonal=1) is not None, "normalize on adjoint -> HyqError")
    check(raises(ValueError, ha.FeatureMap, "reupload", 2, weights=[1.0]) is not None, "weights length")
    check(raises(ValueError, fm.expand, [[0.1, float("inf"), 0.3]]) is not None, "expand rejects inf")
    check(raises(ValueError, ha.trotter_circuit, 2, Observable([("XX", 1.0)]), float("nan"), 1) is not None, "trotter NaN dt")


def gate_restrike1() -> None:
    """Re-Strike #1 (Carbon r022b FAIL 501490a): each reproducer from the audit, now refused or exact."""
    fm = ha.FeatureMap("zz", 3)
    Xe = fm.expand([[0.1, 0.2, 0.3], [0.4, -0.5, 0.6], [0.7, 0.8, -0.9], [-0.2, 0.3, 0.1], [0.5, 0.5, 0.5]])
    y = [1.0, -1.0, 1.0, -1.0, 1.0]
    # BLOCKER-01 (Trap #38): sample_weights length must equal n_train before C reads it
    check(isinstance(raises(ValueError, ha.QKernelExt, fm.circuit, Xe, y, mode="helstrom", n_train=4, sample_weights=[1.0]), ValueError),
          "BLOCKER-01: sample_weights shorter than n_train -> ValueError (no C over-read)")
    check(isinstance(raises(ValueError, ha.QKernelExt, fm.circuit, Xe, y, mode="helstrom", n_train=2, sample_weights=[0.2, 0.3, 0.5]), ValueError),
          "BLOCKER-01: sample_weights longer than n_train -> ValueError")
    check(isinstance(raises(ValueError, ha.QKernelExt, fm.circuit, Xe, sample_weights=[1.0]), ValueError),
          "BLOCKER-01: sample_weights with n_train = 0 -> ValueError")
    check(ha.QKernelExt(fm.circuit, Xe, y, mode="helstrom", n_train=2, sample_weights=iter([0.25, 0.75])) is not None,
          "BLOCKER-01: an iterator of exactly n_train weights is accepted")
    # BLOCKER-02 (Trap #48): finite expanded rows whose bound angle overflows -> HyqError(E_NUMERIC), never HYQ_OK
    f2 = ha.FeatureMap("zz", 2)
    Xb = f2.expand([[1e154, 1e154], [0.2, 0.7]])
    with NoiselessSim() as be:
        for kw in ({"mode": "destructive_swap", "shots_per_entry": 100}, {"mode": "pqk_shadow", "n_snapshots": 50},
                   {"mode": "adjoint"}, {"mode": "swap_test"}, {"mode": "pqk_exact"}):
            e = raises(HyqError, hyq.run, ha.QKernelExt(f2.circuit, Xb, **kw), be)
            check(e is not None and e.rc == _abi.HYQ_E_NUMERIC, "BLOCKER-02: %s overflowing angle -> E_NUMERIC" % kw["mode"])
        e = raises(HyqError, hyq.run, ha.QKernelExt(f2.circuit, Xb[:1]), be)
        check(e is not None and e.rc == _abi.HYQ_E_NUMERIC, "BLOCKER-02: N = 1 (no items) still E_NUMERIC")
        # BLOCKER-04 (Trap #34): identical rows -> K_01 == 1 exactly on the exact noiseless backend, entries in [0, 1]
        fa = ha.FeatureMap("angle", 3)
        XA = [[-2.6812384378543301, 2.4255749822713319, 2.638727034273896]] * 2 + [[2.6012224180629584, 2.7451803841372859, -1.7532838046333212]]
        Xd = [Xe[0], Xe[0], Xe[2]]
        for circ, X, mode, nd in ((fa.circuit, XA, "adjoint", 0), (fm.circuit, Xd, "swap_test", 0),
                                  (fm.circuit, Xd, "destructive_swap", 0), (fm.circuit, Xd, "destructive_swap", 1)):
            K = hyq.run(ha.QKernelExt(circ, X, mode=mode, clip_psd=False, normalize_diagonal=nd), be).values
            check(K[1] == 1.0 and K[3] == 1.0 and all(0.0 <= v <= 1.0 for v in K),
                  "BLOCKER-04: %s (normalize %d) identical rows K_01 == 1 exactly (%r)" % (mode, nd, K[1]))
        for mode in ("adjoint", "swap_test", "destructive_swap"):
            rep = hyq.run(ha.QKernelExt(fa.circuit if mode == "adjoint" else fm.circuit, XA if mode == "adjoint" else Xd,
                                        [1.0, -1.0, 1.0], mode=mode, task="svm", n_train=3), be)
            check(abs(rep.error - 1.0 / 3.0) < 1e-12, "BLOCKER-04: %s SVM duplicate rows, opposite labels: error 1/3 (%.4f)" % (mode, rep.error))
        p = hyq.run(ha.QKernelExt(fm.circuit, Xd, [0.4, -0.4, 0.9], mode="swap_test", task="krr", n_train=3), be).values
        check(max(abs(v) for v in p) <= 1.0, "BLOCKER-04: swap_test KRR duplicate rows bounded (%s)" % [round(v, 4) for v in p])
    # noisy backend: identical rows keep the measured (sub-unit) overlap, no snap (Honesty Rule #1)
    hw = Hardware.from_json(OURENSE)
    fn = ha.FeatureMap("angle", 2, rot_gate="ry")
    with Compiler(hw) as comp, NoisySim(hw, comp, seed=9, method=_abi.HYQ_SIM_SUPEROP_2N, cp_policy=_abi.HYQ_CP_CLIP_AER) as ns:
        K = hyq.run(ha.QKernelExt(fn.circuit, [[0.3, -0.8], [0.3, -0.8]], mode="destructive_swap", clip_psd=False), ns).values
    check(K[1] < 1.0 - 1e-6, "BLOCKER-04: noisy identical rows are NOT snapped (K_01 = %.6f)" % K[1])
    # BLOCKER-03 (Trap #47 / #38): strict flags, int32 range (no mod 2^32 wrap), numbers-only amplitudes
    for k, v in (("fidelity_copies", 2 ** 32 + 2), ("rdm_order", 2 ** 32 + 1), ("mom_k", 2 ** 32 + 1), ("clip_psd", 2 ** 32),
                 ("clip_psd", 2), ("normalize_diagonal", -1), ("clip_psd", "false"), ("fidelity_copies", True), ("mom_k", 1.0),
                 ("n_snapshots", -1), ("seed", 2 ** 64)):
        check(isinstance(raises(ValueError, ha.QKernelExt, fm.circuit, Xe, **{k: v}), ValueError), "BLOCKER-03: %s = %r -> ValueError" % (k, v))
    check(ha.QKernelExt(fm.circuit, Xe, clip_psd=True, normalize_diagonal=False) is not None and
          ha.QKernelExt(fm.circuit, Xe, clip_psd=0) is not None, "BLOCKER-03: clip_psd / normalize_diagonal accept bool or 0 / 1")
    for v in ("false", 1, 0.0, None):
        check(isinstance(raises(TypeError, ha.hea, 3, final_rot_layer=v), TypeError), "BLOCKER-03: final_rot_layer = %r -> TypeError" % (v,))
        check(isinstance(raises(TypeError, ha.FeatureMap, "reupload", 2, trainable=v), TypeError), "BLOCKER-03: trainable = %r -> TypeError" % (v,))
    for bad in (["1j", "1"], [True, 1.0], [None, 1.0]):
        check(isinstance(raises(TypeError, ha.prep_amplitudes, bad), TypeError), "BLOCKER-03: prep_amplitudes(%r) -> TypeError" % (bad,))
    with NoiselessSim() as be:
        sv = PySV(1); sv.a = [1j / math.sqrt(2), 1 / math.sqrt(2)]
        check(tomography_err(be, ha.prep_amplitudes([1j, 1]), [], sv) < TOL, "BLOCKER-03: prep_amplitudes([1j, 1]) keeps the imaginary part")
        sv.a = [1 / math.sqrt(2), 1 / math.sqrt(2)]
        check(tomography_err(be, ha.prep_amplitudes([1, 1.0]), [], sv) < TOL, "prep_amplitudes int / float mix still real")
    # MEDIUM-02: single-pass iterators, paulis type, *_nparams raise instead of -1
    lst = ha.hea(3, topology="custom", pairs=[(0, 1), (1, 2)])
    gen = ha.hea(3, topology="custom", pairs=((q, q + 1) for q in range(2)))
    check(gen.id == lst.id and gen.nparams == lst.nparams, "MEDIUM-02: generator pairs == list pairs (not exhausted)")
    check(ha.hea_nparams(3, topology="custom", pairs=iter([(0, 1), (1, 2)])) == lst.nparams, "MEDIUM-02: hea_nparams with an iterator")
    check(isinstance(raises(ValueError, ha.hea, 3, topology="custom", pairs=[(0, 1, 2)]), ValueError), "MEDIUM-02: 3-tuple pair -> ValueError")
    check(isinstance(raises(ValueError, ha.hea, 3, topology="custom", pairs=((0, 1, 2) for _ in range(1))), ValueError),
          "MEDIUM-02: generator yielding a 3-tuple -> ValueError (shape checked before the generator is consumed)")
    check(isinstance(raises(TypeError, ha.FeatureMap, "pauli", 2, paulis=b"Z,ZZ"), TypeError), "MEDIUM-02: bytes paulis -> TypeError")
    for fn_, a, kw in ((ha.hea_nparams, (3,), {"topology": "custom"}), (ha.uccsd_nparams, (5, 1, 1), {}),
                       (ha.np_fabric_nparams, (3, "qnp"), {})):
        e = raises(HyqError, fn_, *a, **kw)
        check(e is not None and e.rc < 0, "MEDIUM-02: %s invalid -> HyqError (not -1)" % fn_.__name__)
    # NB-03: HEA u3 + ECR on a linear chain == oracle (ECR = (X_a - Y_a X_b) / sqrt(2))
    with NoiselessSim() as be:
        oc = ha.hea(3, layers=2, rot="u3", entangler="ecr")
        th = [RNG.uniform(-math.pi, math.pi) for _ in range(oc.nparams)]
        sv, k = PySV(3), 0
        for layer in range(3):
            for q in range(3):
                sv.u3(q, th[k], th[k + 1], th[k + 2]); k += 3
            if layer < 2:
                for a, b in ((0, 1), (1, 2)):
                    p1, p2 = pauli_apply(sv.a, 1 << a, 0), pauli_apply(sv.a, (1 << a) | (1 << b), 1 << a)
                    sv.a = [(u - v) / math.sqrt(2) for u, v in zip(p1, p2)]
        check(tomography_err(be, oc, th, sv) < TOL, "NB-03: hea u3 / ecr / linear == oracle (4^3 Paulis)")


def gate_gpu() -> None:
    if not hyq.gpu_available():
        print("  GPU: CPU-only build or no device -> GPU parity skipped")
        return
    from hyq import GpuNoiselessSim, GpuNoisySim
    X = [[RNG.uniform(-1.5, 1.5) for _ in range(3)] for _ in range(4)]
    fm = ha.FeatureMap("zz", 3, entanglement="linear")
    Xe = fm.expand(X)
    worst = 0.0
    for method in (_abi.HYQ_SIM_NATIVE_SV, _abi.HYQ_SIM_SUPEROP_2N):
        with NoiselessSim(method, 0, 13) as bc, GpuNoiselessSim(method, 0, 13) as bg:
            for mode in ("adjoint", "destructive_swap", "swap_test", "pqk_exact"):
                a = hyq.run(ha.QKernelExt(fm.circuit, Xe, mode=mode, clip_psd=0), bc).values
                g = hyq.run(ha.QKernelExt(fm.circuit, Xe, mode=mode, clip_psd=0), bg).values
                worst = max(worst, max(abs(u - v) for u, v in zip(a, g)))
            a = hyq.run(ha.QKernelExt(fm.circuit, Xe, mode="pqk_shadow", clip_psd=0, n_snapshots=300, seed=5), bc).values
            g = hyq.run(ha.QKernelExt(fm.circuit, Xe, mode="pqk_shadow", clip_psd=0, n_snapshots=300, seed=5), bg).values
            check(a == g, "GPU method %d pqk_shadow Gram bitwise identical to CPU" % method)
    check(worst < TOL, "GpuNoiselessSim exact kernels == CPU (worst %.2e)" % worst)
    hw = Hardware.from_json(OURENSE)
    fm2 = ha.FeatureMap("angle", 2)
    X2 = [[0.3, -0.8], [1.2, 0.4]]
    with Compiler(hw) as comp, NoisySim(hw, comp, seed=9, method=_abi.HYQ_SIM_SUPEROP_2N, cp_policy=_abi.HYQ_CP_CLIP_AER) as nc, \
            GpuNoisySim(hw, comp, seed=9, method=_abi.HYQ_SIM_SUPEROP_2N, cp_policy=_abi.HYQ_CP_CLIP_AER) as ng:
        a = hyq.run(ha.QKernelExt(fm2.circuit, X2, mode="destructive_swap", clip_psd=0, normalize_diagonal=1), nc).values
        g = hyq.run(ha.QKernelExt(fm2.circuit, X2, mode="destructive_swap", clip_psd=0, normalize_diagonal=1), ng).values
    d = max(abs(u - v) for u, v in zip(a, g))
    check(d < TOL, "GpuNoisySim normalized destructive SWAP == CPU |d| %.1e" % d)
    print("  GPU: exact worst |d| %.2e; shadow Gram bitwise identical; noisy |d| %.1e" % (worst, d))


def main() -> int:
    t0 = time.perf_counter()
    print("hyq ansatz (r022b) — lib %s" % _abi.lib._name)
    for g in (gate_layout, gate_states, gate_kernels, gate_noisy, gate_vqls_and_errors, gate_restrike1, gate_gpu):
        g()
    print("test_ansatz.py: %d checks, %d failures (%.2f s)" % (CHECKS, FAILS, time.perf_counter() - t0))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
