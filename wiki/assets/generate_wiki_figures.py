#!/usr/bin/env python3
"""Generate publication-quality PNG figures for the hyq undergraduate wiki.

Pure numpy + matplotlib (headless Agg backend, dpi=150).
Every formula matches _shared/noise-math.md and _shared/traps.md.
"""
from __future__ import annotations

import json
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

# Palette specified by r020b
BLUE = "#4C72B0"
GREEN = "#55A868"
RED = "#C44E52"
PURPLE = "#8172B3"
GOLD = "#CCB974"
CYAN = "#64B5CD"
ORANGE = "#DD8452"

ASSETS_DIR = Path(__file__).resolve().parent
REPO_ROOT = ASSETS_DIR.parent.parent
OURENSE_JSON = REPO_ROOT / "hardware_configs" / "ibmq-ourense-2019-09-29" / "hardware.json"

plt.rcParams.update({
    "font.family": "DejaVu Sans",
    "font.size": 9.5,
    "axes.titlesize": 10.5,
    "axes.titleweight": "bold",
    "axes.labelsize": 9.5,
    "axes.grid": True,
    "grid.alpha": 0.28,
    "grid.linestyle": "--",
    "legend.fontsize": 8.2,
    "figure.facecolor": "white",
    "axes.facecolor": "white",
    "savefig.facecolor": "white",
})


def make_bloch_t1_t2_cp_floor() -> None:
    """Figure 1: (a) Bloch cross-section T1/T2/T2* trajectories with thermal floor pe;
    (b) CP floor eps1 vs Tg/T1 with real ibmq_ourense Q1/Q4 points.
    """
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(11.2, 4.7), dpi=150)

    # --- Panel (a): Bloch x-z cross-section ---
    theta = np.linspace(0, 2 * np.pi, 400)
    ax1.plot(np.cos(theta), np.sin(theta), color="#555555", lw=1.2, alpha=0.7)
    ax1.axhline(0, color="#888888", lw=0.7, ls=":")
    ax1.axvline(0, color="#888888", lw=0.7, ls=":")

    # Illustrative parameters for clear visual separation
    T1 = 100.0   # us
    T2 = 120.0   # us (DD-protected, <= 2*T1)
    T2s = 40.0   # us (free-induction T2*)
    pe = 0.12    # thermal excited-state population (exaggerated for visual clarity)
    z_eq = 1.0 - 2.0 * pe
    t = np.linspace(0, 220.0, 500)

    # Trajectory 1: pure |1> (0, -1) -> thermal equilibrium (0, z_eq)
    z_1 = z_eq + (-1.0 - z_eq) * np.exp(-t / T1)
    x_1 = np.zeros_like(t)
    ax1.plot(x_1, z_1, color=RED, lw=2.3, label=r"$|1\rangle$ under $T_1$ ($z_{\mathrm{eq}}=1-2p_e$)")
    ax1.scatter([0], [-1], color=RED, s=45, zorder=5)
    ax1.scatter([0], [z_eq], color=GOLD, edgecolor="#333333", s=65, marker="*", zorder=6,
                label=rf"Thermal eq. $(0, 1-2p_e={z_eq:.2f})$")

    # Trajectory 2: |+> (1, 0) with DD (T2)
    x_dd = np.exp(-t / T2)
    z_dd = z_eq * (1.0 - np.exp(-t / T1))
    ax1.plot(x_dd, z_dd, color=BLUE, lw=2.2, label=r"$|+\rangle$ with DD ($e^{-t/T_2}$, $T_2=1.2T_1$)")

    # Trajectory 3: |+> (1, 0) unprotected (T2*)
    x_fid = np.exp(-t / T2s)
    z_fid = z_eq * (1.0 - np.exp(-t / T1))
    ax1.plot(x_fid, z_fid, color=ORANGE, lw=2.2, ls="--",
             label=r"$|+\rangle$ unprotected ($e^{-t/T_2^*}$, $T_2^*=0.4T_1$)")
    ax1.scatter([1], [0], color=GREEN, s=45, zorder=5)

    # Arrow annotations
    ax1.annotate(r"$|0\rangle\,(z=+1)$", xy=(0, 1), xytext=(0.08, 1.03), fontsize=8.5)
    ax1.annotate(r"$|1\rangle\,(z=-1)$", xy=(0, -1), xytext=(0.30, -1.06), fontsize=8.5,
                 ha="left", va="center",
                 arrowprops=dict(arrowstyle="->", color=RED, lw=0.9))
    ax1.annotate(r"$|+\rangle$", xy=(1, 0), xytext=(0.86, -0.14), fontsize=8.5, color=GREEN)
    ax1.axhline(z_eq, color=GOLD, lw=1.0, ls="-.", alpha=0.8)

    ax1.set_xlim(-1.18, 1.18)
    ax1.set_ylim(-1.26, 1.18)
    ax1.set_aspect("equal")
    ax1.set_xlabel(r"Bloch $\langle X \rangle$")
    ax1.set_ylabel(r"Bloch $\langle Z \rangle$")
    ax1.set_title("(a) Bloch Cross-Section: $T_1$, $T_2$ vs. $T_2^*$, Thermal Floor")
    ax1.legend(loc="lower left", bbox_to_anchor=(0.0, 0.0), frameon=True, framealpha=0.94, fontsize=6.9)

    # --- Panel (b): Option A — Reported eps_1 vs exact qubit floor eps_floor ---
    with OURENSE_JSON.open("r", encoding="utf-8") as fh:
        hw = json.load(fh)

    def eps_floor_q(tg: float, t1: float, t2: float) -> float:
        a = np.exp(-tg / t1)
        b = np.exp(-tg / t2)
        return float((3.0 - (a + 2.0 * b)) / 6.0)

    diag = np.linspace(0.0, 4.6, 200)
    ax2.plot(diag, diag, color="#222222", lw=2.0, ls="-",
             label=r"Universal CP boundary $\epsilon_1 = \epsilon_{\mathrm{floor}}$ ($p=0$)")
    ax2.fill_between(diag, 0.0, diag, color=RED, alpha=0.15,
                     label=r"Unphysical non-CP region ($\epsilon_1 < \epsilon_{\mathrm{floor}}$, $p<0$)")
    ax2.fill_between(diag, diag, 4.6, color=GREEN, alpha=0.07,
                     label=r"Valid CP region ($\epsilon_1 \geq \epsilon_{\mathrm{floor}}$, $p \geq 0$)")

    # Manual label offsets for zero overlap across all 5 qubits
    offsets = {
        0: (-6, 10),
        1: (10, 2),
        2: (-8, 10),
        3: (-6, 10),
        4: (10, -14),
    }
    cp_ok_labeled = False
    for q in range(hw["nqubits"]):
        fl = eps_floor_q(hw["t1"][q], hw["T1"][q], hw["T2"][q])
        eps = hw["eps1"][q]
        is_bad = eps < fl
        col = RED if is_bad else BLUE
        marker = "D" if is_bad else "o"
        lbl = None
        if not is_bad and not cp_ok_labeled:
            lbl = "ibmq_ourense CP ok (Q0, Q2, Q3)"
            cp_ok_labeled = True
        elif q == 1:
            lbl = f"Q1 non-CP ({eps*1e4:.2f} < {fl*1e4:.2f} ×10⁻⁴)"
        elif q == 4:
            lbl = f"Q4 non-CP ({eps*1e4:.2f} < {fl*1e4:.2f} ×10⁻⁴)"
        ax2.scatter([fl * 1e4], [eps * 1e4], s=68, color=col, edgecolor="#222222",
                    marker=marker, zorder=6, label=lbl)
        dx, dy = offsets[q]
        tag = f"Q{q} (non-CP)" if is_bad else f"Q{q}"
        ax2.annotate(tag, xy=(fl * 1e4, eps * 1e4), xytext=(dx, dy),
                     textcoords="offset points", fontsize=7.6,
                     color=RED if is_bad else "#1F3F6E", fontweight="bold" if is_bad else "normal",
                     arrowprops=dict(arrowstyle="->", color=col, lw=0.8) if is_bad else None)

    policy_box = (
        "When $\\epsilon_1 < \\epsilon_{\\mathrm{floor}}$:\n"
        "• CP_STRICT: return HYQ_E_CALIBRATION\n"
        "• CLIP_AER: set p = 0 (misses $\\epsilon_1$)\n"
        "• RESCALE_TIME: shorten eff. $T_1, T_2$"
    )
    ax2.text(0.97, 0.04, policy_box, transform=ax2.transAxes, ha="right", va="bottom",
             fontsize=7.2, bbox=dict(boxstyle="round,pad=0.35", facecolor="#F8F9FA",
                                     edgecolor="#CCCCCC"))

    ax2.set_xlim(0.8, 4.55)
    ax2.set_ylim(2.2, 4.55)
    ax2.set_xlabel(r"Exact qubit relaxation floor $\epsilon_{\mathrm{floor},q}$ ($\times 10^{-4}$)")
    ax2.set_ylabel(r"Reported 1Q infidelity $\epsilon_1$ ($\times 10^{-4}$)")
    ax2.set_title("(b) CP Boundary & ibmq_ourense Violations (Trap #6)")
    ax2.legend(loc="upper left", frameon=True, framealpha=0.93, fontsize=7.0)

    fig.tight_layout(w_pad=2.2)
    out = ASSETS_DIR / "bloch_t1_t2_cp_floor.png"
    fig.savefig(out, dpi=150)
    plt.close(fig)


def make_sim_memory_scaling() -> None:
    """Figure 2: Log-scale RAM (GiB) vs qubits n = 1..24 for hyq simulator families."""
    fig, ax = plt.subplots(figsize=(8.6, 4.9), dpi=150)
    n = np.arange(1, 25)
    gib = float(1024 ** 3)

    ram_sv = (16.0 * (2.0 ** n)) / gib           # NATIVE_SV / TRAJECTORIES (per shot)
    ram_dm_so = (16.0 * (4.0 ** n)) / gib        # DENSITY_MAT / SUPEROP_2N (complex128)
    ram_ptm = (8.0 * (4.0 ** n)) / gib           # PTM_PAULI (real float64)

    ax.semilogy(n, ram_dm_so, color=RED, lw=2.3, marker="o", markersize=3.5,
                label=r"DENSITY_MAT / SUPEROP_2N ($16 \cdot 4^n$ B, complex128)")
    ax.semilogy(n, ram_ptm, color=BLUE, lw=2.3, marker="s", markersize=3.5,
                label=r"PTM_PAULI ($8 \cdot 4^n$ B, real float64)")
    ax.semilogy(n, ram_sv, color=GREEN, lw=2.3, marker="^", markersize=3.8,
                label=r"NATIVE_SV / TRAJECTORIES ($16 \cdot 2^n$ B per shot)")

    # Reference horizontal lines
    ax.axhline(1.0, color="#444444", lw=1.2, ls="--")
    ax.text(1.3, 1.32, "1 GiB", fontsize=8.4, color="#333333", fontweight="bold")
    ax.axhline(16.0, color="#222222", lw=1.2, ls=":")
    ax.text(1.3, 21.0, "16 GiB (workstation)", fontsize=8.4, color="#222222", fontweight="bold")

    # Vertical cap annotations (exact from sim.h / wiki ch. 04)
    caps = [
        (11, (16.0 * 4**11) / gib, "DM cap\n$n=11$", RED, (-42, 22)),
        (13, (16.0 * 4**13) / gib, "SUPEROP_2N cap\n$n=13$ (1.0 GiB)", PURPLE, (-4, 28)),
        (13, (8.0 * 4**13) / gib, "PTM cap\n$n=13$ (0.5 GiB)", BLUE, (16, -26)),
        (24, (16.0 * 2**24) / gib, "TRAJ cap\n$n=24$ (256 MiB/shot)", GREEN, (-126, 26)),
    ]
    for nq, yv, txt, col, ofs in caps:
        ax.scatter([nq], [yv], s=70, color=col, edgecolor="#222222", zorder=7)
        ax.annotate(txt, xy=(nq, yv), xytext=ofs, textcoords="offset points",
                    fontsize=7.6, color=col, fontweight="bold",
                    arrowprops=dict(arrowstyle="->", color=col, lw=1.0),
                    bbox=dict(boxstyle="round,pad=0.22", facecolor="white", edgecolor=col, alpha=0.9))

    # Highlight 14Q+ trajectory regime
    ax.axvspan(14, 24.5, color=GREEN, alpha=0.07, label=r"$n \geq 14$Q noisy regime (trajectories)")

    ax.set_xlim(1, 24.5)
    ax.set_ylim(1e-8, 1e6)
    ax.set_xticks(np.arange(2, 25, 2))
    ax.set_xlabel("Number of qubits $n$")
    ax.set_ylabel("State memory (GiB, log scale)")
    ax.set_title("hyq Simulator Memory Scaling & Hard Qubit Caps (libhyq_sim)")
    ax.legend(loc="upper left", frameon=True, framealpha=0.94, fontsize=8.0)

    fig.tight_layout()
    out = ASSETS_DIR / "sim_memory_scaling.png"
    fig.savefig(out, dpi=150)
    plt.close(fig)


def make_zne_trap41_bias_variance() -> None:
    """Figure 3: (a) ZNE extrapolation curves over fold = 0, 1, 3, 5;
    (b) Equal-shot std-error inflation bars (exact Traps #39 & #41).
    """
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(11.2, 4.6), dpi=150)

    # --- Panel (a): Extrapolation curves ---
    def true_decay(c: np.ndarray) -> np.ndarray:
        return 0.2 + 0.8 * np.exp(-0.22 * c)

    c_dense = np.linspace(0.0, 5.4, 300)
    folds_3 = np.array([1.0, 3.0, 5.0])
    y_3 = true_decay(folds_3)
    y_1, y_3v, y_5 = y_3

    # Linear fit on (1, 3): (3*y1 - y3)/2 at c=0
    slope_13 = (y_3v - y_1) / 2.0
    lin_c = y_1 + slope_13 * (c_dense - 1.0)

    # Richardson quadratic through (1, 3, 5)
    rich_poly = np.poly1d(np.polyfit(folds_3, y_3, deg=2))
    rich_c = rich_poly(c_dense)

    # Exponential log-linear fit on (1, 3, 5)
    log_slope, log_int = np.polyfit(folds_3, np.log(y_3), deg=1)
    exp_c = np.exp(log_int + log_slope * c_dense)

    # Illustrative untwirled coherent-error oscillation (Trap #14)
    coh_c = 0.2 + 0.8 * np.exp(-0.18 * c_dense) * np.cos(0.45 * c_dense)
    coh_pts = 0.2 + 0.8 * np.exp(-0.18 * folds_3) * np.cos(0.45 * folds_3)

    ax1.plot(c_dense, true_decay(c_dense), color="#222222", lw=2.3,
             label=r"True decay $0.2 + 0.8 e^{-0.22 c}$ ($c=0$: 1.00)")
    ax1.plot(c_dense, lin_c, color=BLUE, lw=1.9, ls="--",
             label=f"Linear (1,3) → {lin_c[0]:.3f}")
    ax1.plot(c_dense, exp_c, color=GREEN, lw=1.9, ls="-.",
             label=f"Exp (1,3,5) → {exp_c[0]:.3f}")
    ax1.plot(c_dense, rich_c, color=RED, lw=1.9, ls=":",
             label=f"Richardson (1,3,5) → {rich_c[0]:.3f}")
    ax1.plot(c_dense, coh_c, color=ORANGE, lw=1.7, alpha=0.88,
             label="Untwirled coherent osc. (Trap #14)")

    ax1.scatter(folds_3, y_3, s=60, color="#222222", zorder=6, label="Measured folds (1, 3, 5)")
    ax1.scatter(folds_3, coh_pts, s=42, color=ORANGE, edgecolor="#222222", marker="^", zorder=6)
    ax1.scatter([0.0], [1.0], s=80, color=GOLD, edgecolor="#222222", marker="*", zorder=7)
    ax1.axvline(0.0, color="#666666", lw=0.9, ls="--")

    ax1.set_xlim(-0.2, 5.4)
    ax1.set_ylim(-0.12, 1.18)
    ax1.set_xlabel("Noise fold factor $c$")
    ax1.set_ylabel(r"Expectation value $\langle O \rangle$")
    ax1.set_title("(a) ZNE Extrapolation vs. Untwirled Oscillation")
    ax1.legend(loc="lower left", frameon=True, framealpha=0.92, fontsize=7.5)

    # --- Panel (b): Equal-shot std-error inflation bars (Traps #39 & #41) ---
    labels = [
        "Raw\n(fold 1)",
        "Linear\n(1, 3)",
        "Exp\n(1, 3)\n[Trap #41]",
        "Richardson\n(1, 3, 5)\n[Trap #39]",
    ]
    var_factors = np.array([1.0, 5.0, 14.73, 15.66])
    se_factors = np.sqrt(var_factors)
    colors = [CYAN, BLUE, ORANGE, RED]

    x = np.arange(len(labels))
    bars = ax2.bar(x, se_factors, width=0.58, color=colors, edgecolor="#222222", linewidth=0.9)

    for bar, vf, sf in zip(bars, var_factors, se_factors):
        label_txt = f"{sf:.2f}×\n(var {vf:.2f}×)" if vf > 1.0 else "1.00×\n(baseline)"
        ax2.text(bar.get_x() + bar.get_width() / 2.0, bar.get_height() + 0.10,
                 label_txt, ha="center", va="bottom", fontsize=8.0, fontweight="bold")

    ax2.axhline(1.0, color="#444444", lw=1.0, ls="--")
    ax2.set_xticks(x)
    ax2.set_xticklabels(labels, fontsize=8.6)
    ax2.set_ylim(0.0, 4.95)
    ax2.set_ylabel(r"Equal-shot std-error inflation ($\sqrt{\mathrm{Var}}$)")
    ax2.set_title("(b) Equal-Shot Variance Penalty (Traps #39 & #41)")

    note = (
        "At equal total shots (e.g. 14,400 on\n"
        "5Q ibmq_ourense SWAP_CLASSIFIER):\n"
        "Richardson std-err: 0.0163 → 0.0647"
    )
    ax2.text(0.03, 0.96, note, transform=ax2.transAxes, ha="left", va="top",
             fontsize=7.4, bbox=dict(boxstyle="round,pad=0.35", facecolor="#FFF8F0",
                                     edgecolor=ORANGE, alpha=0.95))

    fig.tight_layout(w_pad=2.2)
    out = ASSETS_DIR / "zne_trap41_bias_variance.png"
    fig.savefig(out, dpi=150)
    plt.close(fig)


def main() -> None:
    ASSETS_DIR.mkdir(parents=True, exist_ok=True)
    make_bloch_t1_t2_cp_floor()
    make_sim_memory_scaling()
    make_zne_trap41_bias_variance()
    for name in ("bloch_t1_t2_cp_floor.png", "sim_memory_scaling.png", "zne_trap41_bias_variance.png"):
        p = ASSETS_DIR / name
        print(f"wrote {p.relative_to(REPO_ROOT)} ({p.stat().st_size:,} bytes)")


if __name__ == "__main__":
    main()
