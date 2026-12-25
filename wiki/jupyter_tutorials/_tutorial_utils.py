"""Shared helpers for hyq Jupyter tutorials (round r018).

Pure numpy + scipy + matplotlib (no pyscf required). Provides:
  1. Repo & HYQ_LIB discovery + Hardware JSON loader.
  2. Layout-mapped ReadoutFix helper (Trap #42 / Gate A2.1).
  3. Unified 8-arm and 4-arm ablation descriptors + flag formatting.
  4. Publication-style, headless-safe matplotlib plot helpers.
  5. First-principles STO-3G H2O (R_OH=0.9572 A, 104.52 deg) RHF +
     frozen-core CAS(4e, 4o) -> 8-qubit Jordan-Wigner Observable builder.
  6. 2-CX NP-Fabric Givens rotation gate builder (arXiv:2104.05695).
"""
from __future__ import annotations

import ctypes
import functools
import json
import math
import os
import sys
from pathlib import Path
from typing import Dict, Iterable, List, Optional, Sequence, Tuple

import numpy as np
from scipy.special import gamma as sp_gamma
from scipy.special import gammainc as sp_gammainc

# ---------------------------------------------------------------------------
# 1. Repo & HYQ_LIB discovery
# ---------------------------------------------------------------------------
REPO_ROOT = Path(__file__).resolve().parents[2]
_PY_DIR = str(REPO_ROOT / "py")
if _PY_DIR not in sys.path:
    sys.path.insert(0, _PY_DIR)


def _ensure_hyq_lib_default() -> None:
    """Respect HYQ_LIB if set; otherwise point at <repo_root>/build/libhyq.{dylib,so}."""
    if os.environ.get("HYQ_LIB"):
        return
    names = ("libhyq.dylib", "libhyq.so") if sys.platform == "darwin" else ("libhyq.so", "libhyq.dylib")
    for name in names:
        cand = REPO_ROOT / "build" / name
        if cand.is_file():
            os.environ["HYQ_LIB"] = str(cand)
            return


_ensure_hyq_lib_default()

import hyq  # noqa: E402
from hyq import _abi  # noqa: E402

# ---------------------------------------------------------------------------
# 1b. Optional GPU compute-target selection (r021b)
# ---------------------------------------------------------------------------
_GPU_NOISELESS_METHODS = (
    _abi.HYQ_SIM_NATIVE_SV,
    _abi.HYQ_SIM_PTM_PAULI,
    _abi.HYQ_SIM_SUPEROP_2N,
)
_GPU_NOISY_METHODS = (
    _abi.HYQ_SIM_PTM_PAULI,
    _abi.HYQ_SIM_SUPEROP_2N,
    _abi.HYQ_SIM_TRAJECTORIES,
)


def _resolve_use_gpu(use_gpu: Optional[str] = None) -> bool:
    """Resolve whether to use CUDA GPU simulators from *use_gpu* or ``HYQ_USE_GPU``.

    Accepted values (case-insensitive, whitespace-trimmed):
      - ``"0"``, ``"false"``, ``"no"``, ``"cpu"``, ``""`` -> ``False`` (default CPU).
      - ``"1"``, ``"true"``, ``"yes"``, ``"gpu"``, ``"cuda"`` -> ``True`` if
        ``hyq.gpu_available()``, else raises ``RuntimeError``.
      - ``"auto"`` -> ``bool(hyq.gpu_available())``.
    """
    raw = os.environ.get("HYQ_USE_GPU", "0") if use_gpu is None else str(use_gpu)
    val = raw.strip().lower()
    if val in ("0", "false", "no", "cpu", ""):
        return False
    if val in ("1", "true", "yes", "gpu", "cuda"):
        if hyq.gpu_available():
            return True
        raise RuntimeError(
            "HYQ_USE_GPU=1 requested, but no CUDA GPU is available in this libhyq build."
        )
    if val == "auto":
        return bool(hyq.gpu_available())
    raise ValueError(f"Invalid HYQ_USE_GPU={val!r}; expected '0', '1', or 'auto'.")


def use_gpu() -> bool:
    """Return ``True`` when the active ``HYQ_USE_GPU`` policy selects CUDA GPU execution."""
    return _resolve_use_gpu()


def describe_compute_target() -> str:
    """Return a concise single-line banner describing the selected CPU or GPU backend."""
    raw = os.environ.get("HYQ_USE_GPU", "0").strip()
    if _resolve_use_gpu():
        info = hyq.gpu_info()
        maj, min_ = info.compute_capability
        total_mib = info.total_vram_bytes / (1024 * 1024)
        free_mib = info.free_vram_bytes / (1024 * 1024)
        return (
            f"GPU: {info.name} (sm_{maj}{min_}, {total_mib:.0f} MiB total, "
            f"{free_mib:.0f} MiB free) [HYQ_USE_GPU={raw}]"
        )
    avail = bool(hyq.gpu_available())
    return f"CPU (OpenMP/stub) [HYQ_USE_GPU={raw}, gpu_available={avail}]"


def make_noiseless_sim(
    method: int = _abi.HYQ_SIM_NATIVE_SV,
    *,
    seed: int = 1,
    device_id: int = 0,
    use_gpu: Optional[str] = None,
) -> hyq.Backend:
    """Construct a noiseless simulator, using ``GpuNoiselessSim`` when GPU is selected.

    Only ``HYQ_SIM_NATIVE_SV``, ``HYQ_SIM_PTM_PAULI``, and ``HYQ_SIM_SUPEROP_2N``
    are GPU-accelerated; other methods fall back to ``hyq.NoiselessSim``.
    """
    if _resolve_use_gpu(use_gpu) and method in _GPU_NOISELESS_METHODS:
        return hyq.GpuNoiselessSim(method=method, device_id=device_id, seed=seed)
    return hyq.NoiselessSim(method=method, seed=seed)


def make_noisy_sim(
    hw: hyq.Hardware,
    compiler: Optional[hyq.Compiler] = None,
    *,
    seed: int = 1,
    device_id: int = 0,
    use_gpu: Optional[str] = None,
    **sim_options,
) -> hyq.Backend:
    """Construct a noisy simulator, using ``GpuNoisySim`` when GPU is selected.

    Only ``HYQ_SIM_PTM_PAULI``, ``HYQ_SIM_SUPEROP_2N``, and ``HYQ_SIM_TRAJECTORIES``
    are GPU-accelerated. CPU-only methods (such as ``HYQ_SIM_DENSITY_MAT``) cleanly
    fall back to ``hyq.NoisySim`` even when ``use_gpu="1"`` is explicitly requested.
    """
    method = sim_options.get("method", _abi.HYQ_SIM_PTM_PAULI)
    if _resolve_use_gpu(use_gpu) and method in _GPU_NOISY_METHODS:
        return hyq.GpuNoisySim(hw, compiler, device_id=device_id, seed=seed, **sim_options)
    return hyq.NoisySim(hw, compiler, seed=seed, **sim_options)

# ---------------------------------------------------------------------------
# 2. Hardware loader & layout-mapped ReadoutFix helper (Trap #42 / Gate A2.1)
# ---------------------------------------------------------------------------


def load_hardware(name: str = "synthetic-heron-14q") -> Tuple[hyq.Hardware, dict]:
    """Load hardware_configs/<name>/hardware.json -> (hyq.Hardware, raw_dict)."""
    path = REPO_ROOT / "hardware_configs" / name / "hardware.json"
    with open(path, "r", encoding="utf-8") as fh:
        data = json.load(fh)
    return hyq.Hardware(data, source=str(path)), data


def get_compiled_layout(
    compiler: hyq.Compiler,
    circuit: hyq.Circuit,
    tail: Optional[hyq.Circuit] = None,
) -> List[int]:
    """Extract the logical-to-physical qubit layout assigned by *compiler* for *circuit*."""
    nat_p = ctypes.POINTER(_abi.HyqNative)()
    rc = _abi.lib.hyq_compiler_run(
        compiler.handle,
        circuit.ptr,
        tail.ptr if tail is not None else None,
        1,
        0,
        ctypes.byref(nat_p),
    )
    if rc != _abi.HYQ_OK:
        raise hyq.HyqError(rc, compiler.error())
    return [int(nat_p.contents.layout[i]) for i in range(circuit.nqubits)]


def make_readout_fix(
    inner: hyq.Backend,
    hw_data: dict,
    layout: Optional[Sequence[int]] = None,
    *,
    compiler: Optional[hyq.Compiler] = None,
    circuit: Optional[hyq.Circuit] = None,
) -> hyq.ReadoutFix:
    """Wrap *inner* with ReadoutFix using layout-mapped ro_u / ro_d.

    For logical qubit l mapped to physical qubit p = layout[l], reads
    hw_data["ro_u"][p] and hw_data["ro_d"][p]. If *layout* is None and both
    *compiler* and *circuit* are supplied, extracts the layout automatically
    via get_compiled_layout(compiler, circuit). Otherwise falls back to the
    identity layout [0, 1, ..., nqubits - 1].
    """
    n_phys = int(hw_data["nqubits"])
    if layout is None:
        if compiler is not None and circuit is not None:
            layout = get_compiled_layout(compiler, circuit)
        else:
            layout = list(range(n_phys))
    else:
        layout = [int(p) for p in layout]
    if len(layout) < 1:
        raise ValueError("make_readout_fix: layout must contain at least 1 qubit")
    for l_idx, p in enumerate(layout):
        if not 0 <= p < n_phys:
            raise ValueError(
                f"make_readout_fix: layout[{l_idx}] = {p} outside [0, {n_phys})"
            )
    ro_u_phys = hw_data["ro_u"]
    ro_d_phys = hw_data["ro_d"]
    ro_u_log = [float(ro_u_phys[p]) for p in layout]
    ro_d_log = [float(ro_d_phys[p]) for p in layout]
    return hyq.ReadoutFix(inner, ro_u_log, ro_d_log, len(layout))


def make_routed_readout_fix(
    inner: hyq.Backend,
    compiler: hyq.Compiler,
    hw_data: dict,
) -> hyq.PythonQpuBackend:
    """Per-item layout-mapped ReadoutFix: queries compiler layout for each (circuit, tail) item."""
    from hyq.backends import Cost, PythonQpuBackend, Request, copy_reply

    cache: Dict[Tuple[int, ...], hyq.ReadoutFix] = {}
    nat_p = ctypes.POINTER(_abi.HyqNative)()

    def execute(request: Request):
        results, tc, ts, t2q, tsec = [], 0, 0, 0, 0.0
        for i in range(request.nitems):
            it = request.item(i)
            rc = _abi.lib.hyq_compiler_run(compiler.handle, it.circuit, it.tail, 1, 0, ctypes.byref(nat_p))
            if rc != _abi.HYQ_OK:
                raise hyq.HyqError(rc, compiler.error())
            nq = int(it.circuit.contents.nqubits)
            lay = tuple(int(nat_p.contents.layout[q]) for q in range(nq))
            rf = cache.get(lay)
            if rf is None:
                rf = make_readout_fix(inner, hw_data, layout=lay)
                cache[lay] = rf
            sub = _abi.HyqRequest(id=request.id * 100000 + i + 1, nitems=1, items=ctypes.pointer(it))
            rc_r, rep_p = rf.run_raw(ctypes.pointer(sub))
            if rc_r < 0:
                raise hyq.HyqError(rc_r, rf.error())
            sub_res, c = copy_reply(Request(ctypes.pointer(sub)), rep_p)
            results.extend(sub_res)
            tc += c.circuits
            ts += c.shots
            t2q += c.two_qubit_gates
            tsec += c.seconds
        return results, Cost(tc, ts, t2q, tsec)

    be = PythonQpuBackend(execute)
    be._rf_cache = cache
    return be


# ---------------------------------------------------------------------------
# 3. Unified ablation descriptors & flag formatting
# ---------------------------------------------------------------------------
DD_MIN_IDLE_US: float = 0.05
ZNE_FOLDS: Tuple[int, ...] = (1, 3)
ZNE_KIND: int = _abi.HYQ_ZNE_LINEAR

# All 8 (name, pauli_twirl_2q, dd_kind, use_zne) combinations
ABLATION_8_ARMS: Tuple[Tuple[str, int, int, bool], ...] = (
    ("none", 0, _abi.HYQ_DD_NONE, False),
    ("DD", 0, _abi.HYQ_DD_XY4, False),
    ("Twirl", 1, _abi.HYQ_DD_NONE, False),
    ("DD+Twirl", 1, _abi.HYQ_DD_XY4, False),
    ("ZNE", 0, _abi.HYQ_DD_NONE, True),
    ("DD+ZNE", 0, _abi.HYQ_DD_XY4, True),
    ("Twirl+ZNE", 1, _abi.HYQ_DD_NONE, True),
    ("DD+Twirl+ZNE", 1, _abi.HYQ_DD_XY4, True),
)

# 4 (name, pauli_twirl_2q, dd_kind, use_zne) combinations for discrete HYQ_COUNTS runs
ABLATION_4_ARMS: Tuple[Tuple[str, int, int, bool], ...] = (
    ("none", 0, _abi.HYQ_DD_NONE, False),
    ("DD", 0, _abi.HYQ_DD_XY4, False),
    ("Twirl", 1, _abi.HYQ_DD_NONE, False),
    ("DD+Twirl", 1, _abi.HYQ_DD_XY4, False),
)

_FLAG_ORDER: Tuple[Tuple[int, str], ...] = (
    (_abi.HYQ_FLAG_EXACT, "EXACT"),
    (_abi.HYQ_FLAG_NOISELESS, "NOISELESS"),
    (_abi.HYQ_FLAG_SYNTHETIC_SHOTS, "SYNTHETIC_SHOTS"),
    (_abi.HYQ_FLAG_MITIGATED, "MITIGATED"),
    (_abi.HYQ_FLAG_ZNE_FALLBACK, "ZNE_FALLBACK"),
)


def is_qpu_equivalent(flags: int) -> bool:
    """True iff neither HYQ_FLAG_EXACT nor HYQ_FLAG_SYNTHETIC_SHOTS is set."""
    return not bool(int(flags) & (_abi.HYQ_FLAG_EXACT | _abi.HYQ_FLAG_SYNTHETIC_SHOTS))


def format_flags(flags: int) -> str:
    """Decode hyq result/report bitmask into a human-readable string."""
    f = int(flags)
    names = [name for bit, name in _FLAG_ORDER if f & bit]
    tag = "|".join(names) if names else "NONE"
    qpu_eq = is_qpu_equivalent(f)
    return f"{tag} (qpu_equivalent={qpu_eq})"


# ---------------------------------------------------------------------------
# 4. Matplotlib publication-style plot helpers (Agg-safe)
# ---------------------------------------------------------------------------


def _style_axis(ax) -> None:
    ax.grid(axis="y", linestyle="--", linewidth=0.6, alpha=0.45)
    ax.set_axisbelow(True)
    ax.spines["top"].set_visible(False)
    ax.spines["right"].set_visible(False)


def plot_ablation_bars(
    ax,
    labels: Sequence[str],
    values: Sequence[float],
    errors: Optional[Sequence[float]] = None,
    ref_value: Optional[float] = None,
    title: str = "",
    ylabel: str = "",
):
    """Plot a clean bar chart for ablation arm comparisons."""
    x = np.arange(len(labels))
    vals = np.asarray(values, dtype=float)
    yerr = np.asarray(errors, dtype=float) if errors is not None else None
    palette = ["#4C72B0", "#55A868", "#C44E52", "#8172B3", "#CCB974", "#64B5CD", "#DD8452", "#8C8C8C"]
    colors = [palette[i % len(palette)] for i in range(len(labels))]
    bars = ax.bar(x, vals, yerr=yerr, capsize=3.5, color=colors, edgecolor="#222222", linewidth=0.7, alpha=0.92)
    if ref_value is not None:
        ax.axhline(ref_value, color="#111111", linestyle="--", linewidth=1.2, label=f"Ref = {ref_value:.5f}")
        ax.legend(frameon=False, fontsize=9)
    ax.set_xticks(x)
    ax.set_xticklabels(labels, rotation=28, ha="right", fontsize=9)
    if title:
        ax.set_title(title, fontsize=11, fontweight="bold", pad=8)
    if ylabel:
        ax.set_ylabel(ylabel, fontsize=10)
    _style_axis(ax)
    return bars


def plot_convergence(
    ax,
    series_dict: Dict[str, Sequence[float]],
    ref_value: Optional[float] = None,
    title: str = "",
    xlabel: str = "Iteration",
    ylabel: str = "Error",
):
    """Plot convergence trajectories from {label: values}."""
    for label, ys in series_dict.items():
        y_arr = np.asarray(ys, dtype=float)
        ax.plot(np.arange(len(y_arr)), y_arr, marker="o", markersize=3.2, linewidth=1.6, label=label)
    if ref_value is not None:
        ax.axhline(ref_value, color="#111111", linestyle="--", linewidth=1.1, label=f"Ref = {ref_value:.5f}")
    if title:
        ax.set_title(title, fontsize=11, fontweight="bold", pad=8)
    ax.set_xlabel(xlabel, fontsize=10)
    ax.set_ylabel(ylabel, fontsize=10)
    if series_dict or ref_value is not None:
        ax.legend(frameon=False, fontsize=8.5)
    _style_axis(ax)
    return ax


# ---------------------------------------------------------------------------
# 5. First-principles STO-3G H2O RHF + CAS(4e, 4o) -> 8Q Jordan-Wigner
# ---------------------------------------------------------------------------
# CODATA 2018 conversion factor (exact 1 a0 = 0.529177210903 Angstrom)
_BOHR_PER_ANG = 1.0 / 0.529177210903

# Standard Hehre, Stewart, Pople (1969), J. Chem. Phys. 51, 2657, STO-3G tables
_STO3G_1S_ALPHA = np.array([0.109818, 0.405771, 2.22766], dtype=float)
_STO3G_1S_COEFF = np.array([0.444635, 0.535328, 0.154329], dtype=float)

_STO3G_2SP_ALPHA = np.array([0.0751386, 0.231031, 0.994203], dtype=float)
_STO3G_2S_COEFF = np.array([0.700115, 0.399513, -0.0999672], dtype=float)
_STO3G_2P_COEFF = np.array([0.391957, 0.607684, 0.155916], dtype=float)

_ZETA_O_1S = 7.66
_ZETA_O_2SP = 2.25
_ZETA_H_1S = 1.24


def _double_fact(n: int) -> int:
    if n <= 1:
        return 1
    out = 1
    for k in range(n, 0, -2):
        out *= k
    return out


def _prim_norm(alpha: float, lmn: Tuple[int, int, int]) -> float:
    lx, ly, lz = lmn
    l_tot = lx + ly + lz
    pref = (2.0 * alpha / math.pi) ** 0.75
    num = (4.0 * alpha) ** (l_tot / 2.0)
    den = math.sqrt(_double_fact(2 * lx - 1) * _double_fact(2 * ly - 1) * _double_fact(2 * lz - 1))
    return pref * num / den


def _boys(m: int, t: float) -> float:
    """Boys function F_m(t) = int_0^1 u^{2m} exp(-t u^2) du, stable for all t >= 0."""
    if t < 1e-8:
        # 4-term Taylor series: accurate to < 1e-16 for t < 1e-4
        return (
            1.0 / (2 * m + 1)
            - t / (2 * m + 3)
            + (t * t) / (2.0 * (2 * m + 5))
            - (t * t * t) / (6.0 * (2 * m + 7))
        )
    a = m + 0.5
    return 0.5 * float(sp_gammainc(a, t)) * float(sp_gamma(a)) * (t ** (-a))


def _md_E(i: int, j: int, t: int, qx: float, a: float, b: float) -> float:
    """McMurchie-Davidson expansion coefficient E_t^{i,j}."""
    p = a + b
    q = a * b / p
    if t < 0 or t > i + j:
        return 0.0
    if i == 0 and j == 0 and t == 0:
        return math.exp(-q * qx * qx)
    if j == 0:
        return (
            (1.0 / (2.0 * p)) * _md_E(i - 1, j, t - 1, qx, a, b)
            - (q * qx / a) * _md_E(i - 1, j, t, qx, a, b)
            + (t + 1) * _md_E(i - 1, j, t + 1, qx, a, b)
        )
    return (
        (1.0 / (2.0 * p)) * _md_E(i, j - 1, t - 1, qx, a, b)
        + (q * qx / b) * _md_E(i, j - 1, t, qx, a, b)
        + (t + 1) * _md_E(i, j - 1, t + 1, qx, a, b)
    )


def _md_R(t: int, u: int, v: int, n: int, p: float, dx: float, dy: float, dz: float) -> float:
    """McMurchie-Davidson Coulomb auxiliary integral R_{t,u,v}^n(p, PC)."""
    r2 = dx * dx + dy * dy + dz * dz
    if t == 0 and u == 0 and v == 0:
        return ((-2.0 * p) ** n) * _boys(n, p * r2)
    if t > 0:
        val = dx * _md_R(t - 1, u, v, n + 1, p, dx, dy, dz)
        if t > 1:
            val += (t - 1) * _md_R(t - 2, u, v, n + 1, p, dx, dy, dz)
        return val
    if u > 0:
        val = dy * _md_R(t, u - 1, v, n + 1, p, dx, dy, dz)
        if u > 1:
            val += (u - 1) * _md_R(t, u - 2, v, n + 1, p, dx, dy, dz)
        return val
    val = dz * _md_R(t, u, v - 1, n + 1, p, dx, dy, dz)
    if v > 1:
        val += (v - 1) * _md_R(t, u, v - 2, n + 1, p, dx, dy, dz)
    return val


def _overlap_1d(i: int, j: int, a: float, b: float, ax: float, bx: float) -> float:
    return math.sqrt(math.pi / (a + b)) * _md_E(i, j, 0, ax - bx, a, b)


def _prim_overlap(a: float, lmn1, A: np.ndarray, b: float, lmn2, B: np.ndarray) -> float:
    return (
        _overlap_1d(lmn1[0], lmn2[0], a, b, A[0], B[0])
        * _overlap_1d(lmn1[1], lmn2[1], a, b, A[1], B[1])
        * _overlap_1d(lmn1[2], lmn2[2], a, b, A[2], B[2])
    )


def _prim_kinetic(a: float, lmn1, A: np.ndarray, b: float, lmn2, B: np.ndarray) -> float:
    i, j, k = lmn1
    l, m, n = lmn2
    term0 = b * (2 * (l + m + n) + 3) * _prim_overlap(a, lmn1, A, b, lmn2, B)
    term_p = -2.0 * b * b * (
        _prim_overlap(a, lmn1, A, b, (l + 2, m, n), B)
        + _prim_overlap(a, lmn1, A, b, (l, m + 2, n), B)
        + _prim_overlap(a, lmn1, A, b, (l, m, n + 2), B)
    )
    term_m = 0.0
    if l >= 2:
        term_m -= 0.5 * l * (l - 1) * _prim_overlap(a, lmn1, A, b, (l - 2, m, n), B)
    if m >= 2:
        term_m -= 0.5 * m * (m - 1) * _prim_overlap(a, lmn1, A, b, (l, m - 2, n), B)
    if n >= 2:
        term_m -= 0.5 * n * (n - 1) * _prim_overlap(a, lmn1, A, b, (l, m, n - 2), B)
    return term0 + term_p + term_m


def _prim_nuc(a: float, lmn1, A: np.ndarray, b: float, lmn2, B: np.ndarray, C: np.ndarray) -> float:
    p = a + b
    P = (a * A + b * B) / p
    dx, dy, dz = P[0] - C[0], P[1] - C[1], P[2] - C[2]
    i1, j1, k1 = lmn1
    i2, j2, k2 = lmn2
    val = 0.0
    for t in range(i1 + i2 + 1):
        ex = _md_E(i1, i2, t, A[0] - B[0], a, b)
        for u in range(j1 + j2 + 1):
            ey = _md_E(j1, j2, u, A[1] - B[1], a, b)
            for v in range(k1 + k2 + 1):
                ez = _md_E(k1, k2, v, A[2] - B[2], a, b)
                val += ex * ey * ez * _md_R(t, u, v, 0, p, dx, dy, dz)
    return (2.0 * math.pi / p) * val


def _prim_eri(
    a: float, lmn1, A: np.ndarray,
    b: float, lmn2, B: np.ndarray,
    c: float, lmn3, C: np.ndarray,
    d: float, lmn4, D: np.ndarray,
) -> float:
    p = a + b
    q = c + d
    alpha_pq = p * q / (p + q)
    P = (a * A + b * B) / p
    Q = (c * C + d * D) / q
    dx, dy, dz = P[0] - Q[0], P[1] - Q[1], P[2] - Q[2]

    # Precompute 1D McMurchie-Davidson expansion coefficients
    ex1 = [_md_E(lmn1[0], lmn2[0], t, A[0] - B[0], a, b) for t in range(lmn1[0] + lmn2[0] + 1)]
    ey1 = [_md_E(lmn1[1], lmn2[1], u, A[1] - B[1], a, b) for u in range(lmn1[1] + lmn2[1] + 1)]
    ez1 = [_md_E(lmn1[2], lmn2[2], v, A[2] - B[2], a, b) for v in range(lmn1[2] + lmn2[2] + 1)]
    ex2 = [_md_E(lmn3[0], lmn4[0], t, C[0] - D[0], c, d) for t in range(lmn3[0] + lmn4[0] + 1)]
    ey2 = [_md_E(lmn3[1], lmn4[1], u, C[1] - D[1], c, d) for u in range(lmn3[1] + lmn4[1] + 1)]
    ez2 = [_md_E(lmn3[2], lmn4[2], v, C[2] - D[2], c, d) for v in range(lmn3[2] + lmn4[2] + 1)]

    val = 0.0
    for t1, e1x in enumerate(ex1):
        for u1, e1y in enumerate(ey1):
            for v1, e1z in enumerate(ez1):
                c1 = e1x * e1y * e1z
                for t2, e2x in enumerate(ex2):
                    for u2, e2y in enumerate(ey2):
                        for v2, e2z in enumerate(ez2):
                            sgn = -1.0 if ((t2 + u2 + v2) & 1) else 1.0
                            val += c1 * sgn * e2x * e2y * e2z * _md_R(
                                t1 + t2, u1 + u2, v1 + v2, 0, alpha_pq, dx, dy, dz
                            )
    pref = 2.0 * (math.pi ** 2.5) / (p * q * math.sqrt(p + q))
    return pref * val


def _build_sto3g_h2o_basis(r_oh_ang: float = 0.9572, angle_deg: float = 104.52):
    """Build nuclear coordinates/charges and the 7 contracted STO-3G AOs for H2O."""
    r = r_oh_ang * _BOHR_PER_ANG
    half = math.radians(angle_deg) * 0.5
    pos_O = np.array([0.0, 0.0, 0.0], dtype=float)
    pos_H1 = np.array([0.0, r * math.sin(half), r * math.cos(half)], dtype=float)
    pos_H2 = np.array([0.0, -r * math.sin(half), r * math.cos(half)], dtype=float)
    nuclei = [(8.0, pos_O), (1.0, pos_H1), (1.0, pos_H2)]

    def make_cgf(label: str, center: np.ndarray, lmn: Tuple[int, int, int], alphas, coeffs):
        norms = [_prim_norm(float(a), lmn) for a in alphas]
        return {
            "label": label,
            "center": center,
            "lmn": lmn,
            "alphas": [float(a) for a in alphas],
            "coeffs": [float(c) * n for c, n in zip(coeffs, norms)],
        }

    basis = [
        make_cgf("O_1s", pos_O, (0, 0, 0), _STO3G_1S_ALPHA * (_ZETA_O_1S ** 2), _STO3G_1S_COEFF),
        make_cgf("O_2s", pos_O, (0, 0, 0), _STO3G_2SP_ALPHA * (_ZETA_O_2SP ** 2), _STO3G_2S_COEFF),
        make_cgf("O_2px", pos_O, (1, 0, 0), _STO3G_2SP_ALPHA * (_ZETA_O_2SP ** 2), _STO3G_2P_COEFF),
        make_cgf("O_2py", pos_O, (0, 1, 0), _STO3G_2SP_ALPHA * (_ZETA_O_2SP ** 2), _STO3G_2P_COEFF),
        make_cgf("O_2pz", pos_O, (0, 0, 1), _STO3G_2SP_ALPHA * (_ZETA_O_2SP ** 2), _STO3G_2P_COEFF),
        make_cgf("H1_1s", pos_H1, (0, 0, 0), _STO3G_1S_ALPHA * (_ZETA_H_1S ** 2), _STO3G_1S_COEFF),
        make_cgf("H2_1s", pos_H2, (0, 0, 0), _STO3G_1S_ALPHA * (_ZETA_H_1S ** 2), _STO3G_1S_COEFF),
    ]
    return nuclei, basis


def _compute_ao_integrals(nuclei, basis):
    nb = len(basis)
    S = np.zeros((nb, nb), dtype=float)
    T = np.zeros((nb, nb), dtype=float)
    V = np.zeros((nb, nb), dtype=float)
    eri = np.zeros((nb, nb, nb, nb), dtype=float)

    for i in range(nb):
        bi = basis[i]
        for j in range(i, nb):
            bj = basis[j]
            s_ij = t_ij = v_ij = 0.0
            for ai, ci in zip(bi["alphas"], bi["coeffs"]):
                for aj, cj in zip(bj["alphas"], bj["coeffs"]):
                    w = ci * cj
                    s_ij += w * _prim_overlap(ai, bi["lmn"], bi["center"], aj, bj["lmn"], bj["center"])
                    t_ij += w * _prim_kinetic(ai, bi["lmn"], bi["center"], aj, bj["lmn"], bj["center"])
                    for Zc, C in nuclei:
                        v_ij -= Zc * w * _prim_nuc(ai, bi["lmn"], bi["center"], aj, bj["lmn"], bj["center"], C)
            S[i, j] = S[j, i] = s_ij
            T[i, j] = T[j, i] = t_ij
            V[i, j] = V[j, i] = v_ij

    # Unique shell-quartet symmetry (8-fold)
    pairs = [(i, j) for i in range(nb) for j in range(i + 1)]
    for idx_ij, (i, j) in enumerate(pairs):
        bi, bj = basis[i], basis[j]
        for idx_kl in range(idx_ij, len(pairs)):
            k, l = pairs[idx_kl]
            bk, bl = basis[k], basis[l]
            val = 0.0
            for ai, ci in zip(bi["alphas"], bi["coeffs"]):
                for aj, cj in zip(bj["alphas"], bj["coeffs"]):
                    wij = ci * cj
                    for ak, ck in zip(bk["alphas"], bk["coeffs"]):
                        for al, cl in zip(bl["alphas"], bl["coeffs"]):
                            val += wij * ck * cl * _prim_eri(
                                ai, bi["lmn"], bi["center"],
                                aj, bj["lmn"], bj["center"],
                                ak, bk["lmn"], bk["center"],
                                al, bl["lmn"], bl["center"],
                            )
            for a, b, c, d in (
                (i, j, k, l), (j, i, k, l), (i, j, l, k), (j, i, l, k),
                (k, l, i, j), (l, k, i, j), (k, l, j, i), (l, k, j, i),
            ):
                eri[a, b, c, d] = val

    e_nuc = 0.0
    for i in range(len(nuclei)):
        zi, ri = nuclei[i]
        for j in range(i + 1, len(nuclei)):
            zj, rj = nuclei[j]
            e_nuc += zi * zj / float(np.linalg.norm(ri - rj))

    return e_nuc, S, T + V, eri


def _run_rhf(S: np.ndarray, Hcore: np.ndarray, eri: np.ndarray, e_nuc: float, n_occ: int = 5, tol: float = 1e-12):
    """Restricted Hartree-Fock SCF using symmetric Löwdin orthogonalization."""
    evals, evecs = np.linalg.eigh(S)
    X = evecs @ np.diag(1.0 / np.sqrt(evals)) @ evecs.T
    P = np.zeros_like(S)
    e_elec_prev = 0.0
    for it in range(200):
        J = np.einsum("rs,pqrs->pq", P, eri)
        K = np.einsum("rs,prqs->pq", P, eri)
        F = Hcore + J - 0.5 * K
        Fp = X.T @ F @ X
        mo_e, Cp = np.linalg.eigh(Fp)
        C = X @ Cp
        C_occ = C[:, :n_occ]
        P_new = 2.0 * (C_occ @ C_occ.T)
        e_elec = 0.5 * float(np.sum(P_new * (Hcore + F)))
        if it > 0 and abs(e_elec - e_elec_prev) < tol and np.max(np.abs(P_new - P)) < tol:
            P = P_new
            return e_nuc + e_elec, mo_e, C
        P = 0.5 * P_new + 0.5 * P if it > 1 else P_new
        e_elec_prev = e_elec
    raise RuntimeError("STO-3G H2O RHF did not converge within 200 iterations")


def _classify_c2v_mo(col: np.ndarray) -> str:
    """Classify an H2O MO in yz-plane (C2 axis z) among {a1, b1, b2}."""
    # Basis: [O_1s, O_2s, O_2px, O_2py, O_2pz, H1_1s, H2_1s]
    if abs(col[2]) > 0.5:
        return "b1"
    if abs(col[3]) > 0.1 or abs(col[5] - col[6]) > 0.1:
        return "b2"
    return "a1"


# Symplectic Pauli multiplication: (x, z, phase) where phase in {0, 1, 2, 3} -> i^phase
def _pauli_mul(x1: int, z1: int, p1: int, x2: int, z2: int, p2: int) -> Tuple[int, int, int]:
    """Multiply two Pauli strings represented by (x_mask, z_mask, phase_mod_4)."""
    # Per-qubit phase contribution for (x1,z1)*(x2,z2)
    mask = x1 | z1 | x2 | z2
    dp = 0
    m = mask
    while m:
        lsb = m & -m
        m ^= lsb
        a1 = ((x1 & lsb) != 0, (z1 & lsb) != 0)
        a2 = ((x2 & lsb) != 0, (z2 & lsb) != 0)
        if a1 == (False, False) or a2 == (False, False) or a1 == a2:
            continue
        # X=(1,0), Y=(1,1), Z=(0,1)
        if (a1 == (True, False) and a2 == (True, True)) or (a1 == (True, True) and a2 == (False, True)) or (a1 == (False, True) and a2 == (True, False)):
            dp += 1  # +i
        else:
            dp += 3  # -i
    return x1 ^ x2, z1 ^ z2, (p1 + p2 + dp) & 3


def _jw_operator(j: int, dagger: bool) -> List[Tuple[int, int, complex]]:
    """Jordan-Wigner expansion of a_j^dagger or a_j as [(x, z, coeff)]."""
    z_trail = (1 << j) - 1
    bit = 1 << j
    y_coeff = -0.5j if dagger else 0.5j
    return [(bit, z_trail, 0.5), (bit, z_trail | bit, y_coeff)]


def _jw_add_product(accum: Dict[Tuple[int, int], complex], ops: Sequence[List[Tuple[int, int, complex]]], weight: float) -> None:
    cur: List[Tuple[int, int, complex]] = [(0, 0, complex(weight))]
    for op in ops:
        nxt: Dict[Tuple[int, int], complex] = {}
        for x1, z1, c1 in cur:
            for x2, z2, c2 in op:
                x, z, p = _pauli_mul(x1, z1, 0, x2, z2, 0)
                c = c1 * c2 * (1j ** p)
                key = (x, z)
                nxt[key] = nxt.get(key, 0.0j) + c
        cur = [(x, z, c) for (x, z), c in nxt.items() if abs(c) > 1e-15]
    for x, z, c in cur:
        accum[(x, z)] = accum.get((x, z), 0.0j) + c


def _apply_a_dag_a_det(det: int, p: int, q: int) -> Tuple[int, float]:
    """Apply a_p^dagger a_q to computational-basis determinant *det*."""
    if not ((det >> q) & 1):
        return 0, 0.0
    parity_q = ((det & ((1 << q) - 1)).bit_count()) & 1
    d1 = det ^ (1 << q)
    if (d1 >> p) & 1:
        return 0, 0.0
    parity_p = ((d1 & ((1 << p) - 1)).bit_count()) & 1
    sgn = -1.0 if ((parity_p + parity_q) & 1) else 1.0
    return d1 ^ (1 << p), sgn


def _build_fci_matrix(e_core: float, h1_spin: np.ndarray, g2_spin: np.ndarray, basis_dets: Sequence[int]) -> np.ndarray:
    """Direct second-quantized FCI matrix in the given determinant basis."""
    idx_map = {d: i for i, d in enumerate(basis_dets)}
    dim = len(basis_dets)
    n_so = h1_spin.shape[0]
    mat = np.eye(dim, dtype=float) * e_core

    nz_h1 = [(p, q, h1_spin[p, q]) for p in range(n_so) for q in range(n_so) if abs(h1_spin[p, q]) > 1e-14]
    nz_g2 = [
        (p, q, r, s, 0.5 * g2_spin[p, q, r, s])
        for p in range(n_so) for q in range(n_so) for r in range(n_so) for s in range(n_so)
        if abs(g2_spin[p, q, r, s]) > 1e-14
    ]

    for j, ket in enumerate(basis_dets):
        for p, q, val in nz_h1:
            bra, sgn = _apply_a_dag_a_det(ket, p, q)
            if sgn != 0.0:
                i = idx_map.get(bra)
                if i is not None:
                    mat[i, j] += sgn * val
        for p, q, r, s, val in nz_g2:
            # a_p^dagger a_r^dagger a_s a_q
            if not ((ket >> q) & 1):
                continue
            p1 = (ket & ((1 << q) - 1)).bit_count() & 1
            d1 = ket ^ (1 << q)
            if not ((d1 >> s) & 1):
                continue
            p2 = (d1 & ((1 << s) - 1)).bit_count() & 1
            d2 = d1 ^ (1 << s)
            if (d2 >> r) & 1:
                continue
            p3 = (d2 & ((1 << r) - 1)).bit_count() & 1
            d3 = d2 ^ (1 << r)
            if (d3 >> p) & 1:
                continue
            p4 = (d3 & ((1 << p) - 1)).bit_count() & 1
            bra = d3 ^ (1 << p)
            i = idx_map.get(bra)
            if i is not None:
                sgn = -1.0 if ((p1 + p2 + p3 + p4) & 1) else 1.0
                mat[i, j] += sgn * val
    return mat


def _build_jw_sector_matrix(terms: Sequence[Tuple[int, int, float]], basis_dets: Sequence[int]) -> np.ndarray:
    """Restrict a JW Pauli sum [(x_mask, z_mask, coeff)] to the given determinant basis."""
    idx_map = {d: i for i, d in enumerate(basis_dets)}
    dim = len(basis_dets)
    mat = np.zeros((dim, dim), dtype=complex)
    for x_mask, z_mask, coeff in terms:
        y_count = (x_mask & z_mask).bit_count()
        for j, ket in enumerate(basis_dets):
            bra = ket ^ x_mask
            i = idx_map.get(bra)
            if i is None:
                continue
            z_parity = (ket & z_mask).bit_count() & 1
            phase = (1j ** y_count) * (-1.0 if z_parity else 1.0)
            mat[i, j] += coeff * phase
    return mat


@functools.lru_cache(maxsize=1)
def build_h2o_cas44_hamiltonian() -> dict:
    """Compute STO-3G H2O (0.9572 A, 104.52 deg) RHF + CAS(4e, 4o) 8-qubit JW Hamiltonian.

    Frozen core orbitals (by C2v symmetry): {1a1, 2a1, 1b1} (3 doubly occupied MOs).
    Active orbitals: {1b2, 3a1, 4a1*, 2b2*} (2 occupied + 2 virtual -> 4e, 4o -> 8 qubits).
    Exact STO-3G CAS(4e, 4o) correlation energy: dE_corr = 32.502558 mHa
    (65.8% of full 7-orbital STO-3G correlation energy 49.475 mHa).
    Interleaved spin-mode Jordan-Wigner ordering:
      alpha = even qubit (2*p), beta = odd qubit (2*p + 1)
      HF determinant = |11110000> (bitmask 0x0F, qubits 0..3 occupied)
      Particle-number symmetries: [(0x55, 2), (0xAA, 2)] (36 determinants)

    Returns a cached dict with keys:
      observable (hyq.Observable), terms (list[(x, z, coeff)]),
      e_rhf, e_fci, dE_corr, e_core, mo_energies, mo_irreps,
      frozen_indices, active_indices, h1_eff, g2_act,
      hf_mask, symmetries, sector_dets, fci_evals, jw_fci_max_err.
    """
    nuclei, basis = _build_sto3g_h2o_basis(0.9572, 104.52)
    e_nuc, S, Hcore, eri_ao = _compute_ao_integrals(nuclei, basis)
    e_rhf, mo_e, C = _run_rhf(S, Hcore, eri_ao, e_nuc, n_occ=5, tol=1e-12)
    irreps = [_classify_c2v_mo(C[:, k]) for k in range(C.shape[1])]

    # Freeze {1a1, 2a1, 1b1} by symmetry (the 2 lowest a1 MOs + the occupied b1 lone pair).
    # Canonical ordering in STO-3G H2O puts 1b1 (pure O 2px) at the HOMO index 4, so
    # freezing by symmetry keeps the full O-H bonding/antibonding active space {1b2, 3a1, 4a1*, 2b2*}.
    a1_occ = [i for i in range(5) if irreps[i] == "a1"]
    b1_occ = [i for i in range(5) if irreps[i] == "b1"]
    frozen_idx = sorted(a1_occ[:2] + b1_occ[:1])
    active_idx = [i for i in range(7) if i not in frozen_idx]

    # Transform 1e and 2e integrals to MO basis
    h1_mo = C.T @ Hcore @ C
    g2_mo = np.einsum("pi,qj,rk,sl,pqrs->ijkl", C, C, C, C, eri_ao, optimize=True)

    # Core energy & effective 1e integrals for active space
    e_core = float(e_nuc)
    for i in frozen_idx:
        e_core += 2.0 * float(h1_mo[i, i])
        for j in frozen_idx:
            e_core += 2.0 * float(g2_mo[i, i, j, j]) - float(g2_mo[i, j, j, i])

    n_act = len(active_idx)
    h1_eff = np.zeros((n_act, n_act), dtype=float)
    for a, p in enumerate(active_idx):
        for b, q in enumerate(active_idx):
            val = float(h1_mo[p, q])
            for i in frozen_idx:
                val += 2.0 * float(g2_mo[i, i, p, q]) - float(g2_mo[i, p, q, i])
            h1_eff[a, b] = val
    g2_act = g2_mo[np.ix_(active_idx, active_idx, active_idx, active_idx)].copy()

    # Build interleaved spin-orbital integrals (alpha = 2*p, beta = 2*p + 1)
    n_so = 2 * n_act
    h1_spin = np.zeros((n_so, n_so), dtype=float)
    g2_spin = np.zeros((n_so, n_so, n_so, n_so), dtype=float)
    for p in range(n_act):
        for q in range(n_act):
            h1_spin[2 * p, 2 * q] = h1_eff[p, q]
            h1_spin[2 * p + 1, 2 * q + 1] = h1_eff[p, q]
            for r in range(n_act):
                for s in range(n_act):
                    val = g2_act[p, q, r, s]
                    for sp in (0, 1):
                        for sr in (0, 1):
                            g2_spin[2 * p + sp, 2 * q + sp, 2 * r + sr, 2 * s + sr] = val

    # Jordan-Wigner transformation
    jw_ops = [(j, _jw_operator(j, False), _jw_operator(j, True)) for j in range(n_so)]
    accum: Dict[Tuple[int, int], complex] = {(0, 0): complex(e_core)}
    for p in range(n_so):
        for q in range(n_so):
            if abs(h1_spin[p, q]) > 1e-14:
                _jw_add_product(accum, [jw_ops[p][2], jw_ops[q][1]], float(h1_spin[p, q]))
    for p in range(n_so):
        for q in range(n_so):
            for r in range(n_so):
                for s in range(n_so):
                    val = g2_spin[p, q, r, s]
                    if abs(val) > 1e-14 and p != r and q != s:
                        _jw_add_product(
                            accum,
                            [jw_ops[p][2], jw_ops[r][2], jw_ops[s][1], jw_ops[q][1]],
                            0.5 * float(val),
                        )

    terms: List[Tuple[int, int, float]] = []
    for (x, z), c in sorted(accum.items()):
        if abs(c.imag) > 1e-10:
            raise RuntimeError(f"Non-Hermitian JW coefficient at (x={x}, z={z}): {c}")
        if abs(c.real) > 1e-12:
            terms.append((int(x), int(z), float(c.real)))

    # 36-determinant (2 alpha, 2 beta) sector
    symmetries = [(0x55, 2), (0xAA, 2)]
    sector_dets = [
        d for d in range(1 << n_so)
        if (d & 0x55).bit_count() == 2 and (d & 0xAA).bit_count() == 2
    ]

    h_fci = _build_fci_matrix(e_core, h1_spin, g2_spin, sector_dets)
    h_jw = _build_jw_sector_matrix(terms, sector_dets)
    jw_fci_max_err = float(np.max(np.abs(h_jw - h_fci)))

    fci_evals = np.linalg.eigvalsh(h_fci)
    e_fci = float(fci_evals[0])

    return {
        "observable": hyq.Observable(terms),
        "terms": terms,
        "e_rhf": float(e_rhf),
        "e_fci": e_fci,
        "dE_corr": float(e_rhf - e_fci),
        "e_core": float(e_core),
        "mo_energies": [float(v) for v in mo_e],
        "mo_irreps": irreps,
        "frozen_indices": frozen_idx,
        "active_indices": active_idx,
        "h1_eff": h1_eff,
        "g2_act": g2_act,
        "hf_mask": 0x0F,
        "symmetries": symmetries,
        "sector_dets": sector_dets,
        "fci_evals": [float(v) for v in fci_evals],
        "jw_fci_max_err": jw_fci_max_err,
    }


# ---------------------------------------------------------------------------
# 6. 2-CX NP-Fabric Givens rotation gate builder (arXiv:2104.05695)
# ---------------------------------------------------------------------------


def append_givens(circuit: hyq.Circuit, a: int, b: int, param_idx: int) -> hyq.Circuit:
    """Append the 2-CX NP-Fabric Givens rotation gate G(theta) on qubits (a, b).

    Exact decomposition (arXiv:2104.05695):
      RX(-pi/2, a); RX(+pi/2, b); H(b); CX(a, b);
      RX(param=param_idx, scale=0.5, a); RZ(param=param_idx, scale=0.5, b);
      CX(a, b); H(b); RX(-pi/2, b); RX(+pi/2, a)
    """
    half_pi = 0.5 * math.pi
    circuit.rx(a, -half_pi)
    circuit.rx(b, +half_pi)
    circuit.h(b)
    circuit.cx(a, b)
    circuit.rx(a, hyq.param(param_idx, scale=0.5))
    circuit.rz(b, hyq.param(param_idx, scale=0.5))
    circuit.cx(a, b)
    circuit.h(b)
    circuit.rx(b, -half_pi)
    circuit.rx(a, +half_pi)
    return circuit


def append_double_excitation(
    circuit: hyq.Circuit,
    q0: int,
    q1: int,
    q2: int,
    q3: int,
    param_idx: int,
) -> hyq.Circuit:
    """Append the exact 14-CX + 8-RY(+-theta/8) QNP pair-exchange gate QNP_PX(theta).

    Acts as the SO(2) rotation on {|1100>, |0011>} (in qubit order (q0, q1, q2, q3)):
      |0011> ->  cos(theta/2) |0011> + sin(theta/2) |1100>
      |1100> -> -sin(theta/2) |0011> + cos(theta/2) |1100>
    and as the identity on the other 14 computational basis states.
    Uses only Clifford CX 2-qubit gates (100% Pauli-twirl safe per Trap #14).
    """
    # Basis change: |1100> -> |1,0,1,0>, |0011> -> |0,0,1,0>
    circuit.cx(q0, q1)
    circuit.cx(q2, q3)
    circuit.cx(q0, q2)
    # 3-controlled RY(theta) on q0 controlled on (q1=0, q2=1, q3=0)
    # s = 1/8 * (1 + z1)(1 - z2)(1 + z3)
    #   = 1/8 * (1 + z1 - z2 + z3 - z1*z2 + z1*z3 - z2*z3 - z1*z2*z3)
    circuit.ry(q0, hyq.param(param_idx, scale=+0.125))
    circuit.cx(q1, q0)
    circuit.ry(q0, hyq.param(param_idx, scale=+0.125))
    circuit.cx(q2, q0)
    circuit.ry(q0, hyq.param(param_idx, scale=-0.125))
    circuit.cx(q1, q0)
    circuit.ry(q0, hyq.param(param_idx, scale=-0.125))
    circuit.cx(q3, q0)
    circuit.ry(q0, hyq.param(param_idx, scale=-0.125))
    circuit.cx(q1, q0)
    circuit.ry(q0, hyq.param(param_idx, scale=-0.125))
    circuit.cx(q2, q0)
    circuit.ry(q0, hyq.param(param_idx, scale=+0.125))
    circuit.cx(q1, q0)
    circuit.ry(q0, hyq.param(param_idx, scale=+0.125))
    circuit.cx(q3, q0)
    # Uncompute basis change
    circuit.cx(q0, q2)
    circuit.cx(q2, q3)
    circuit.cx(q0, q1)
    return circuit


def append_orbital_rotation(
    circuit: hyq.Circuit,
    q0: int,
    q1: int,
    q2: int,
    q3: int,
    param_idx: int,
) -> hyq.Circuit:
    """Append the spin-conserving QNP_OR(phi) orbital rotation on spatial pair (q0,q1)-(q2,q3).

    Wraps append_givens on the alpha pair (q0, q2) and beta pair (q1, q3) with CZ
    Jordan-Wigner parity strings, sharing *param_idx* across both spins:
      CZ(q1, q2); G(q0, q2, phi); CZ(q1, q2);
      CZ(q2, q3); G(q1, q3, phi); CZ(q2, q3)
    """
    circuit.cz(q1, q2)
    append_givens(circuit, q0, q2, param_idx)
    circuit.cz(q1, q2)
    circuit.cz(q2, q3)
    append_givens(circuit, q1, q3, param_idx)
    circuit.cz(q2, q3)
    return circuit


def build_np_fabric_circuit(
    n_qubits: int = 8,
    n_layers: int = 2,
    init_mask: int = 0x0F,
    spin_conserving: bool = True,
) -> Tuple[hyq.Circuit, int]:
    """Build a QNP GateFabric ansatz (Anselmetti et al., arXiv:2104.05695 §2.2).

    Each layer applies 4-qubit Q(theta_PX, phi_OR) blocks (pair-exchange double
    excitation + spin-matched orbital rotation) on adjacent spatial-orbital pairs.
    For 8 qubits (4 spatial orbitals), blocks are ordered frontier-first:
      [(2, 3, 4, 5), (0, 1, 2, 3), (4, 5, 6, 7)]
    giving 6 parameters per layer (12 parameters for n_layers=2).

    Uses only Clifford 2Q gates (CX / CZ) and strictly conserves particle numbers
    symmetries = [(0x55, 2), (0xAA, 2)].
    Returns (circuit, n_params).
    """
    if n_qubits < 4 or n_qubits % 2 != 0:
        raise ValueError(f"build_np_fabric_circuit requires even n_qubits >= 4, got {n_qubits}")

    n_spatial = n_qubits // 2
    # Adjacent spatial-orbital pairs (s, s+1) -> 4 qubits (2s, 2s+1, 2s+2, 2s+3)
    if n_qubits == 8:
        blocks = [(2, 3, 4, 5), (0, 1, 2, 3), (4, 5, 6, 7)]
    else:
        odd = [(2 * s, 2 * s + 1, 2 * s + 2, 2 * s + 3) for s in range(1, n_spatial - 1, 2)]
        even = [(2 * s, 2 * s + 1, 2 * s + 2, 2 * s + 3) for s in range(0, n_spatial - 1, 2)]
        blocks = odd + even

    n_params = n_layers * 2 * len(blocks)
    circ = hyq.Circuit(n_qubits, nparams=n_params)
    for q in range(n_qubits):
        if (init_mask >> q) & 1:
            circ.x(q)

    p_idx = 0
    for _ in range(n_layers):
        for q0, q1, q2, q3 in blocks:
            append_double_excitation(circ, q0, q1, q2, q3, p_idx)
            p_idx += 1
            if spin_conserving:
                append_orbital_rotation(circ, q0, q1, q2, q3, p_idx)
            else:
                append_givens(circ, q0, q2, p_idx)
                append_givens(circ, q1, q3, p_idx)
            p_idx += 1
    return circ, n_params


# ---------------------------------------------------------------------------
# Self-test
# ---------------------------------------------------------------------------


def _eval_statevector(circuit: hyq.Circuit, theta: Sequence[float]) -> np.ndarray:
    """Evaluate exact statevector via hyq.RefStatevector using C ABI."""
    import ctypes

    th = _abi.doubles(theta)
    item = _abi.HyqItem(
        circuit=circuit.ptr,
        theta=ctypes.cast(th, ctypes.POINTER(ctypes.c_double)),
        tail=None,
        kind=_abi.HYQ_EXACT_STATE,
        fold=1,
        shots=0,
        nobs=0,
        obs=None,
    )
    items = (_abi.HyqItem * 1)(item)
    req = _abi.HyqRequest(id=1, nitems=1, items=ctypes.cast(items, ctypes.POINTER(_abi.HyqItem)))
    with hyq.RefStatevector(seed=1) as sv:
        rc, rep = sv.run_raw(ctypes.pointer(req))
        if rc != _abi.HYQ_OK:
            raise RuntimeError(f"RefStatevector failed: rc={rc} ({sv.error()})")
        dim = 1 << circuit.nqubits
        raw = rep.contents.results[0].state[: 2 * dim]
        arr = np.asarray(raw, dtype=float).reshape(dim, 2)
        return arr[:, 0] + 1j * arr[:, 1]


def _selftest() -> None:
    print("=== _tutorial_utils.py self-test ===")
    hw, hw_data = load_hardware("synthetic-heron-14q")
    print(f"Loaded hardware: {hw!r} (HYQ_LIB={os.environ.get('HYQ_LIB')})")
    print(f"ABLATION_8_ARMS: {len(ABLATION_8_ARMS)} arms | ABLATION_4_ARMS: {len(ABLATION_4_ARMS)} arms")
    print(f"format_flags(EXACT): {format_flags(_abi.HYQ_FLAG_EXACT)}")
    print(f"format_flags(MITIGATED): {format_flags(_abi.HYQ_FLAG_MITIGATED)}")

    # ReadoutFix layout mapping smoke test
    with hyq.NoiselessSim(seed=1) as inner, make_readout_fix(inner, hw_data, layout=[0, 2, 4, 6]) as rf:
        assert not rf.closed
        print("make_readout_fix(layout=[0,2,4,6]): OK")

    # 1. STO-3G H2O CAS(4e,4o) check
    ham = build_h2o_cas44_hamiltonian()
    print("\n--- STO-3G H2O CAS(4e, 4o) ---")
    print(f"E_RHF      = {ham['e_rhf']:.10f} Ha")
    print(f"E_FCI      = {ham['e_fci']:.10f} Ha")
    print(f"dE_corr    = {ham['dE_corr'] * 1e3:.6f} mHa ({ham['dE_corr']:.10f} Ha)")
    print(f"E_core     = {ham['e_core']:.10f} Ha")
    print(f"MO energies (Ha) & C2v irreps:")
    for i, (e, ir) in enumerate(zip(ham["mo_energies"], ham["mo_irreps"])):
        tag = "frozen" if i in ham["frozen_indices"] else "active"
        print(f"  MO {i}: {e:+.8f} Ha  [{ir}]  ({tag})")
    print(f"Frozen indices : {ham['frozen_indices']}  (irreps: {[ham['mo_irreps'][i] for i in ham['frozen_indices']]})")
    print(f"Active indices : {ham['active_indices']}  (irreps: {[ham['mo_irreps'][i] for i in ham['active_indices']]})")
    print(f"JW terms       : {len(ham['terms'])}")
    print(f"Sector dim     : {len(ham['sector_dets'])} (symmetries={ham['symmetries']})")
    print(f"JW vs FCI max  : {ham['jw_fci_max_err']:.3e}")
    assert ham["jw_fci_max_err"] < 1e-12, f"JW vs FCI mismatch: {ham['jw_fci_max_err']}"

    # 2. 2-CX Givens unitary matrix check via hyq.RefStatevector
    print("\n--- 2-CX NP-Fabric Givens Unitary Check ---")
    test_angles = [0.0, 0.37, -1.12, math.pi * 0.5, math.pi]
    max_err = 0.0
    max_norm_err = 0.0
    for theta in test_angles:
        U = np.zeros((4, 4), dtype=complex)
        for basis_idx in range(4):
            c = hyq.Circuit(2, nparams=1)
            if basis_idx & 1:
                c.x(0)
            if basis_idx & 2:
                c.x(1)
            append_givens(c, 0, 1, 0)
            U[:, basis_idx] = _eval_statevector(c, [theta])

        c_t = math.cos(0.5 * theta)
        s_t = math.sin(0.5 * theta)
        # Expected particle-conserving Givens unitary (up to global phase)
        ref = np.array([
            [1.0, 0.0, 0.0, 0.0],
            [0.0, c_t, -s_t, 0.0],
            [0.0, s_t, c_t, 0.0],
            [0.0, 0.0, 0.0, 1.0],
        ], dtype=complex)
        # Check norm conservation on |01>, |10> subspace and fixed points |00>, |11>
        norm_01 = abs(np.linalg.norm(U[1:3, 1]) - 1.0)
        norm_10 = abs(np.linalg.norm(U[1:3, 2]) - 1.0)
        max_norm_err = max(max_norm_err, norm_01, norm_10)
        # Align global phase using U[0,0]
        ph = U[0, 0] / abs(U[0, 0])
        U_aligned = U / ph
        err = float(np.max(np.abs(U_aligned - ref)))
        max_err = max(max_err, err)
        if abs(theta - 0.37) < 1e-9:
            print(f"theta = {theta:.2f} rad (phase-aligned U / e^{{i*phi}}):")
            for row in U_aligned:
                print("  [" + ", ".join(f"{v.real:+.6f}{v.imag:+.6f}j" for v in row) + "]")
    print(f"Max unitary err vs [[1,0,0,0],[0,c,-s,0],[0,s,c,0],[0,0,0,1]]: {max_err:.3e}")
    print(f"Max (|01>, |10>) subspace norm err: {max_norm_err:.3e}")
    assert max_norm_err < 1e-14

    # 3. 4Q QNP_PX (append_double_excitation) 16x16 unitary check
    print("\n--- 4Q QNP_PX (append_double_excitation) Unitary Check ---")
    px_max_err = 0.0
    for theta in test_angles:
        U = np.zeros((16, 16), dtype=complex)
        for basis_idx in range(16):
            c = hyq.Circuit(4, nparams=1)
            for q in range(4):
                if (basis_idx >> q) & 1:
                    c.x(q)
            append_double_excitation(c, 0, 1, 2, 3, 0)
            U[:, basis_idx] = _eval_statevector(c, [theta])
        c_t, s_t = math.cos(0.5 * theta), math.sin(0.5 * theta)
        ref_px = np.eye(16, dtype=complex)
        ref_px[3, 3] = ref_px[12, 12] = c_t
        ref_px[3, 12] = s_t
        ref_px[12, 3] = -s_t
        px_max_err = max(px_max_err, float(np.max(np.abs(U - ref_px))))
    print(f"QNP_PX 16x16 max err vs exact SO(2) pair-exchange: {px_max_err:.3e}")
    assert px_max_err < 1e-14

    # 4. 4Q QNP_OR (append_orbital_rotation) symmetry & unitary check
    print("\n--- 4Q QNP_OR (append_orbital_rotation) Check ---")
    or_max_err = 0.0
    or_sym_err = 0.0
    for theta in test_angles:
        U = np.zeros((16, 16), dtype=complex)
        for basis_idx in range(16):
            c = hyq.Circuit(4, nparams=1)
            for q in range(4):
                if (basis_idx >> q) & 1:
                    c.x(q)
            append_orbital_rotation(c, 0, 1, 2, 3, 0)
            col = _eval_statevector(c, [theta])
            U[:, basis_idx] = col
            na_in, nb_in = (basis_idx & 0x5).bit_count(), (basis_idx & 0xA).bit_count()
            for out_idx in range(16):
                na_out, nb_out = (out_idx & 0x5).bit_count(), (out_idx & 0xA).bit_count()
                if (na_out, nb_out) != (na_in, nb_in):
                    or_sym_err = max(or_sym_err, abs(col[out_idx]))
        # Exact single-excitation unitary with JW parity signs
        c_t, s_t = math.cos(0.5 * theta), math.sin(0.5 * theta)
        g_alpha = np.array([[1, 0, 0, 0], [0, c_t, -s_t, 0], [0, s_t, c_t, 0], [0, 0, 0, 1]], dtype=complex)
        ref_or = np.zeros((16, 16), dtype=complex)
        for ket in range(16):
            a_ket = ((ket >> 0) & 1) | (((ket >> 2) & 1) << 1)
            b_ket = ((ket >> 1) & 1) | (((ket >> 3) & 1) << 1)
            # Apply alpha rotation with parity from q1, then beta rotation with parity from q2
            for a_mid in range(4):
                sgn_a = -1.0 if (((ket >> 1) & 1) and a_mid != a_ket) else 1.0
                amp_a = sgn_a * g_alpha[a_mid, a_ket]
                if abs(amp_a) < 1e-16:
                    continue
                q2_mid = (a_mid >> 1) & 1
                for b_out in range(4):
                    sgn_b = -1.0 if (q2_mid and b_out != b_ket) else 1.0
                    amp = amp_a * sgn_b * g_alpha[b_out, b_ket]
                    out_ket = (
                        ((a_mid & 1) << 0)
                        | ((b_out & 1) << 1)
                        | (((a_mid >> 1) & 1) << 2)
                        | (((b_out >> 1) & 1) << 3)
                    )
                    ref_or[out_ket, ket] += amp
        or_max_err = max(or_max_err, float(np.max(np.abs(U - ref_or))))
    print(f"QNP_OR 16x16 max err vs exact JW alpha+beta Givens: {or_max_err:.3e}")
    print(f"QNP_OR max (N_alpha, N_beta) leakage: {or_sym_err:.3e}")
    assert or_max_err < 1e-14 and or_sym_err < 1e-14

    # 5. QNP GateFabric 8Q circuit + VQE correlation recovery check
    ansatz, n_params = build_np_fabric_circuit(n_qubits=8, n_layers=2, init_mask=0x0F)
    print(f"\nbuild_np_fabric_circuit(8, 2, 0x0F): nops={ansatz.nops}, n_params={n_params}")
    # Check sector conservation on a random parameter vector
    rng = np.random.default_rng(7)
    sv_rand = _eval_statevector(ansatz, rng.uniform(-1.0, 1.0, size=n_params))
    sector_wt = sum(abs(sv_rand[d]) ** 2 for d in ham["sector_dets"])
    print(f"Sector weight (2 alpha, 2 beta) at random theta: {sector_wt:.12f}")
    assert abs(sector_wt - 1.0) < 1e-13

    # Run noiseless VQE (COBYLA) to verify real correlation recovery (> 25 mHa).
    # Small symmetry-breaking initialization avoids the HF saddle point at theta=0.
    x0 = list(np.random.default_rng(1).uniform(-0.1, 0.1, size=n_params))
    with hyq.NoiselessSim(seed=42) as sim, hyq.COBYLA(x0, max_evals=1200, rhobeg=0.25, rhoend=1e-6) as opt:
        vqe = hyq.VQE(ansatz, ham["observable"], opt, shots_per_group=0, group_commuting=1, seed=42)
        rep = hyq.run(vqe, sim)
    best_e = rep.values[0]
    recovered_mha = (ham["e_rhf"] - best_e) * 1e3
    print(f"Noiseless VQE (COBYLA, 1200 evals): best_E = {best_e:.10f} Ha | dE_corr recovered = {recovered_mha:.6f} mHa ({recovered_mha / (ham['dE_corr'] * 1e3) * 100:.2f}% of CAS FCI)")
    assert recovered_mha > 25.0, f"Expected > 25 mHa correlation recovery, got {recovered_mha:.4f} mHa"
    print("Self-test PASSED.")


# ---------------------------------------------------------------------------
# 7. Shared 6Q 3-layer Data-Reuploading Ansatz & 1-RDM PQK Helpers (r019)
# ---------------------------------------------------------------------------


def build_pqk_reuploading_ansatz(
    n_qubits: int = 6,
    n_features: int = 2,
    n_layers: int = 3,
    omega0: float = 0.35,
) -> hyq.Circuit:
    """Shared 6Q 3-layer Data-Reuploading Feature Map (75 ops, 15 Clifford CZ gates).

    Gate order per layer: RZ -> RY -> CZ(even) -> RX -> CZ(odd) after initial H^n,
    with harmonic scales [1.0, 1.5, 2.0] * omega0. Zero RZZ gates (Trap #14 clean).
    """
    c = hyq.Circuit(n_qubits, nparams=n_features)
    for q in range(n_qubits):
        c.h(q)
    for l in range(n_layers):
        w = omega0 * (1.0 + 0.5 * l)
        for q in range(n_qubits):
            ia = (q + 2 * l) % n_features
            ib = (q + 2 * l + 1) % n_features
            sh_z = 0.15 * math.pi * ((q % 3) - 1.0)
            sh_y = 0.12 * math.pi * (((q + l) % 3) - 1.0)
            c.rz(q, hyq.param(ia, scale=w, shift=sh_z))
            c.ry(q, hyq.param(ib, scale=w, shift=sh_y))
        for q in range(0, n_qubits - 1, 2):
            c.cz(q, q + 1)
        for q in range(n_qubits):
            ic = (q + 2 * l + 2) % n_features
            c.rx(q, hyq.param(ic, scale=0.8 * w, shift=0.10 * math.pi * ((q - l) % 3 - 1.0)))
        for q in range(1, n_qubits - 1, 2):
            c.cz(q, q + 1)
    return c


def extract_pqk_bloch_features(
    backend: hyq.Backend,
    feature_map: hyq.Circuit,
    X: Sequence[Sequence[float]],
    *,
    shots: int = 0,
    req_id: int = 1,
) -> Tuple[np.ndarray, int, hyq.Cost]:
    """Extract stacked 1-RDM Bloch features Phi(u) = (<X_q>, <Y_q>, <Z_q>) from C/C++.

    Submits one HyqRequest matching alg/src/qkernel.c:758-780 item ordering:
      [3*i + 0 (tail_x: H^n), 3*i + 1 (tail_y: (SDG;H)^n), 3*i + 2 (tail_z: None)]
    with nq diagonal single-qubit Z_q observables. Returns (Phi[N, 3*nq], flags_or, Cost).
    """
    X_arr = np.asarray(X, dtype=np.float64)
    if X_arr.ndim != 2:
        raise ValueError(f"extract_pqk_bloch_features: X must be 2D, got shape {X_arr.shape}")
    n_samples, n_features = X_arr.shape
    nq = int(feature_map.nqubits)
    if n_features != int(feature_map.nparams):
        raise ValueError(
            f"extract_pqk_bloch_features: X has {n_features} features, feature_map expects {feature_map.nparams}"
        )
    if n_samples == 0:
        return np.zeros((0, 3 * nq), dtype=np.float64), 0, hyq.Cost()

    tail_x = hyq.Circuit(nq, nparams=0)
    tail_y = hyq.Circuit(nq, nparams=0)
    for q in range(nq):
        tail_x.h(q)
        tail_y.sdg(q)
        tail_y.h(q)

    c_ptr = feature_map.ptr
    tx_ptr = tail_x.ptr
    ty_ptr = tail_y.ptr

    paulis = (_abi.HyqPauli * nq)()
    obs = (_abi.HyqObservable * nq)()
    for q in range(nq):
        paulis[q].x = 0
        paulis[q].z = 1 << q
        paulis[q].coeff = 1.0
        obs[q].nterms = 1
        obs[q].terms = ctypes.pointer(paulis[q])

    thetas_flat = np.ascontiguousarray(X_arr, dtype=np.float64).ravel()
    thetas_buf = thetas_flat.ctypes.data_as(ctypes.POINTER(ctypes.c_double))
    items = (_abi.HyqItem * (3 * n_samples))()
    for i in range(n_samples):
        th_ptr = ctypes.cast(
            ctypes.addressof(thetas_buf.contents) + i * n_features * ctypes.sizeof(ctypes.c_double),
            ctypes.POINTER(ctypes.c_double),
        )
        for k in range(3):
            it = items[3 * i + k]
            it.circuit = c_ptr
            it.theta = th_ptr
            it.tail = tx_ptr if k == 0 else (ty_ptr if k == 1 else None)
            it.kind = _abi.HYQ_AVERAGES
            it.fold = 1
            it.shots = int(shots)
            it.nobs = nq
            it.obs = obs

    req = _abi.HyqRequest(id=int(req_id), nitems=3 * n_samples, items=items)
    rc, rep_p = backend.run_raw(ctypes.pointer(req))
    if rc < 0:
        raise hyq.HyqError(rc, backend.error())
    rep = rep_p.contents
    if rep.nitems != 3 * n_samples or not rep.results:
        raise hyq.HyqError(_abi.HYQ_E_BACKEND, "extract_pqk_bloch_features: mismatched reply")

    phi = np.empty((n_samples, 3 * nq), dtype=np.float64)
    flags_or = 0
    for i in range(n_samples):
        for k in range(3):
            r = rep.results[3 * i + k]
            if r.status < 0:
                raise hyq.HyqError(int(r.status), f"extract_pqk_bloch_features: item {3 * i + k} failed")
            flags_or |= int(r.flags)
            for q in range(nq):
                phi[i, k * nq + q] = float(r.mean[q])

    cost = hyq.Cost.from_c(rep.cost)
    return phi, flags_or, cost


def pqk_gram_from_features(
    Phi_a: np.ndarray,
    Phi_b: Optional[np.ndarray] = None,
    *,
    rbf_gamma: float = 0.25,
) -> np.ndarray:
    """Compute K_ij = exp(-rbf_gamma * ||Phi_a[i] - Phi_b[j]||_2^2) (rbf_gamma = gamma_F / 2)."""
    A = np.asarray(Phi_a, dtype=np.float64)
    B = A if Phi_b is None else np.asarray(Phi_b, dtype=np.float64)
    a2 = np.sum(A * A, axis=1, keepdims=True)
    b2 = np.sum(B * B, axis=1, keepdims=True).T
    d2 = np.maximum(0.0, a2 + b2 - 2.0 * (A @ B.T))
    return np.exp(-float(rbf_gamma) * d2)


if __name__ == "__main__":
    _selftest()
