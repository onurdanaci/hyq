#!/usr/bin/env python3
"""Generate the GPU roofline and VRAM budget figure for wiki chapter 08.

Pure numpy + matplotlib (headless Agg backend, dpi=150).
Matches the palette and styling of generate_wiki_figures.py.
"""
from __future__ import annotations

from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

# Palette shared with generate_wiki_figures.py
BLUE = "#4C72B0"
GREEN = "#55A868"
RED = "#C44E52"
PURPLE = "#8172B3"
GOLD = "#CCB974"
CYAN = "#64B5CD"
ORANGE = "#DD8452"

ASSETS_DIR = Path(__file__).resolve().parent

plt.rcParams.update({
    "font.family": "DejaVu Sans",
    "font.size": 9.5,
    "axes.titlesize": 10.5,
    "axes.titleweight": "bold",
    "axes.labelsize": 9.5,
    "axes.grid": True,
    "grid.alpha": 0.28,
    "grid.linestyle": "--",
    "legend.fontsize": 8.0,
    "figure.facecolor": "white",
    "axes.facecolor": "white",
    "savefig.facecolor": "white",
})


def make_gpu_roofline_and_vram() -> Path:
    """Two-panel figure:
    (a) FP64 Roofline: RTX 3050 Ti (sm_86) vs laptop-01 dual-channel DDR4 CPU.
    (b) 4096 MiB VRAM budget breakdown with 128 MiB reserve (3968 MiB usable).
    """
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(11.8, 4.9), dpi=150)

    # --- Panel (a): FP64 Roofline Model ---
    intensity = np.logspace(np.log10(0.03), np.log10(12.0), 600)

    gpu_bw_sustained = 155.0   # GB/s sustained GDDR6 (nominal 192 GB/s)
    gpu_bw_nominal = 192.0     # GB/s nominal GDDR6
    gpu_peak_fp64 = 100.0      # GFLOPS (1:64 FP64:FP32, 20 SMs)
    gpu_ridge = gpu_peak_fp64 / gpu_bw_sustained  # ~0.645 FLOP/B

    cpu_bw_ddr4 = 40.0         # GB/s dual-channel DDR4 sustained
    cpu_peak_fp64 = 400.0      # GFLOPS 16T AVX2 FP64 ceiling (reference)

    gpu_roof = np.minimum(gpu_bw_sustained * intensity, gpu_peak_fp64)
    gpu_roof_nom = np.minimum(gpu_bw_nominal * intensity, gpu_peak_fp64)
    cpu_roof = np.minimum(cpu_bw_ddr4 * intensity, cpu_peak_fp64)

    ax1.loglog(intensity, gpu_roof_nom, color=CYAN, lw=1.2, ls=":",
               label="GPU nominal GDDR6 (192 GB/s)")
    ax1.loglog(intensity, gpu_roof, color=BLUE, lw=2.5,
               label="RTX 3050 Ti FP64 (155 GB/s, ~100 GFLOPS)")
    ax1.loglog(intensity, cpu_roof, color=RED, lw=2.0, ls="--",
               label="CPU DDR4 16T ref. (40 GB/s, ~400 GFLOPS)")

    # Ridge point marker
    ax1.axvline(gpu_ridge, color=BLUE, lw=1.0, ls="-.", alpha=0.55)
    ax1.scatter([gpu_ridge], [gpu_peak_fp64], color=BLUE, s=42, marker="D", zorder=6)
    ax1.annotate(
        rf"Ridge $I={gpu_ridge:.2f}$",
        xy=(gpu_ridge, gpu_peak_fp64),
        xytext=(gpu_ridge * 0.28, gpu_peak_fp64 * 1.48),
        fontsize=7.7,
        color=BLUE,
        arrowprops=dict(arrowstyle="->", color=BLUE, lw=0.8),
    )

    # Operational intensity markers along GPU roofline
    kernels = [
        ("PTM_PAULI\nmonomial (kind 2)", 0.0625, GREEN, (0.036, 26.0)),
        ("SUPEROP_2N\nCSR", 0.15, PURPLE, (0.095, 58.0)),
        ("NATIVE_SV\nunfused", 0.25, ORANGE, (0.28, 12.0)),
        ("Dense 16x16\nPTM (untwirled)", 0.95, GOLD, (1.45, 42.0)),
    ]
    for label, oi, color, text_xy in kernels:
        perf = min(gpu_bw_sustained * oi, gpu_peak_fp64)
        ax1.scatter([oi], [perf], color=color, edgecolor="#222222", s=78, zorder=7)
        ax1.annotate(
            f"{label}\n({oi:g} FLOP/B)",
            xy=(oi, perf),
            xytext=text_xy,
            fontsize=7.4,
            color="#222222",
            bbox=dict(boxstyle="round,pad=0.22", fc="white", ec=color, alpha=0.92, lw=0.9),
            arrowprops=dict(arrowstyle="->", color=color, lw=0.9),
        )

    ax1.set_xlim(0.03, 12.0)
    ax1.set_ylim(3.0, 800.0)
    ax1.set_xlabel("Operational Intensity (FP64 FLOP / Byte)")
    ax1.set_ylabel("Attainable Performance (GFLOPS, FP64)")
    ax1.set_title("(a) FP64 Roofline: RTX 3050 Ti (sm_86) vs. DDR4 CPU")
    ax1.legend(loc="lower right", framealpha=0.92)

    # --- Panel (b): 4096 MiB VRAM Budget Breakdown ---
    labels = [
        "TRAJECTORIES\n20Q x 64",
        "TRAJECTORIES\n18Q x 128",
        "SUPEROP_2N\n13Q",
        "PTM_PAULI\n13Q",
        "NATIVE_SV\n26Q",
    ]
    base_mib = np.array([1024.0, 512.0, 1024.0, 512.0, 1024.0])
    extra_mib = np.array([16.0, 4.0, 1024.0, 512.0, 0.0])
    extra_colors = [CYAN, CYAN, ORANGE, ORANGE, "#CCCCCC"]

    y = np.arange(len(labels))
    bar_h = 0.54

    ax2.barh(y, base_mib, height=bar_h, color=BLUE, edgecolor="#2B436B",
             lw=0.8, label="Primary device state / batch")

    # Separate legend entries for twirl accumulator vs trajectory walker
    twirl_plotted = False
    walker_plotted = False
    for i in range(len(labels)):
        if extra_mib[i] == 0:
            continue
        if "TRAJECTORIES" in labels[i]:
            lbl = "Walker state buffer" if not walker_plotted else None
            walker_plotted = True
            ax2.barh(y[i], extra_mib[i], left=base_mib[i], height=bar_h,
                     color=CYAN, edgecolor="#2E6B7A", lw=0.8, label=lbl)
        else:
            lbl = "Accumulator (twirl_samples > 1)" if not twirl_plotted else None
            twirl_plotted = True
            ax2.barh(y[i], extra_mib[i], left=base_mib[i], height=bar_h,
                     color=ORANGE, edgecolor="#8A4A27", lw=0.8, label=lbl)

    totals = base_mib + extra_mib
    notes = [
        "1024 + 16 MiB",
        "512 + 4 MiB",
        "1024 MiB (2048 w/ twirl)",
        "512 MiB (1024 w/ twirl)",
        "1024 MiB",
    ]
    for yi, tot, note in zip(y, totals, notes):
        ax2.text(tot + 65.0, yi, note, va="center", ha="left", fontsize=7.8, color="#222222")

    # Usable VRAM line and 128 MiB driver reserve band
    usable_vram = 3968.0
    total_vram = 4096.0
    ax2.axvspan(usable_vram, total_vram, color=RED, alpha=0.22,
                label="128 MiB driver reserve")
    ax2.axvline(usable_vram, color=RED, lw=1.7, ls="--")
    ax2.axvline(total_vram, color="#444444", lw=1.0, ls=":")
    ax2.text(usable_vram - 55.0, 4.35, "3968 MiB\nusable", ha="right", va="top",
             fontsize=7.6, fontweight="bold", color=RED)

    ax2.set_yticks(y)
    ax2.set_yticklabels(labels)
    ax2.set_xlim(0.0, 4350.0)
    ax2.set_ylim(-0.6, 4.65)
    ax2.set_xlabel("Peak Device Buffer Size (MiB)")
    ax2.set_title("(b) 4096 MiB VRAM Budget (RTX 3050 Ti)")
    ax2.legend(loc="lower right", framealpha=0.92)

    fig.tight_layout(pad=1.6)
    out_path = ASSETS_DIR / "gpu_roofline_sm86.png"
    fig.savefig(out_path, dpi=150)
    plt.close(fig)
    return out_path


if __name__ == "__main__":
    out = make_gpu_roofline_and_vram()
    print(f"Wrote {out} ({out.stat().st_size} bytes)")
