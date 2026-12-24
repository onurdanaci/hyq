---
title: "20261224T094538Z-laptop-02-strike-appleclang-asan"
description: "laptop-02 (r014-sim-trajectories): strike-appleclang-asan [59.269s]"
status: pass
target: "laptop-02"
round: "r014-sim-trajectories"
commit: "16af193"
---

# 20261224T094538Z-laptop-02-strike-appleclang-asan — hardware execution record

- **Summary:** [summary.md](summary.md)
- **Check Verdict:** [check.md](check.md)
- **Metrics JSON:** `metrics.json`

> **Duplicate, timings contended:** a first launch whose local shell I believed had died kept running and overlapped the 20261224T094558Z run on the same host (both passed every gate). The `no matches found: build/san_ubsan/*.o` stderr is the zsh `rm` glob on a clean tree, harmless. Final run: [20261224T100423Z-laptop-02-strike-appleclang-asan-final](../20261224T100423Z-laptop-02-strike-appleclang-asan-final/CONTEXT.md).
