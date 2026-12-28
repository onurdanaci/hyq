# map/effects — first-order change-impact index

Open the cards listed below **before** editing any file on the left.

| If you are touching... | Open these cards first | Must NOT impact (enforced by `check_boundaries.py`) |
|---|---|---|
| `include/hyq/core.h` or `py/` `ctypes` structs | [hyq-core-vtables](../objects/abi/hyq-core-vtables.md), [hyq-run-loop](../processes/hyq-run-loop.md) | Requires approved proposal after Phase 0 freeze |
| `include/hyq/device.h`, `compile/`, `sim/`, or `hardware_configs/` | [hyq-hardware](../objects/device/hyq-hardware.md) | `core/`, `opt/`, `alg/` |
| `include/hyq/cal.h` or `cal/src/*` | [hyq-cal-bundle](../objects/device/hyq-cal-bundle.md), [hyq-hardware](../objects/device/hyq-hardware.md) | `core/`, `opt/`, `alg/` (plus serialized `gates.hyqcal` format) |
| `include/hyq/gpu.h`, `sim/src/gpu_{kernels.cu,stub.c}`, or `py/hyq/gpu.py` | [hyq-gpu-backend](../objects/device/hyq-gpu-backend.md), [hyq-run-loop](../processes/hyq-run-loop.md) | `core/`, `opt/`, `alg/`, `cal/` (`HyqGpuInfo` fixed 176-byte LP64 layout) |
| `include/hyq/qaoa.h`, `alg/src/qaoa.c`, `py/hyq/algorithms.py`, or `py/tests/test_qaoa.py` | [hyq-qaoa](../objects/abi/hyq-qaoa.md), [hyq-core-vtables](../objects/abi/hyq-core-vtables.md) | `core/`, `compile/`, `sim/`, `cal/` |
| `include/hyq/shadows.h`, `alg/src/shadows.c`, or `py/hyq/shadows.py` | [hyq-shadows](../objects/abi/hyq-shadows.md), [hyq-run-loop](../processes/hyq-run-loop.md) | `core/`, `compile/`, `sim/`, `cal/` (also feeds `qkernel_ext.c` `PQK_SHADOW`) |
| `include/hyq/primitives.h`, `alg/src/primitives.c`, or `py/hyq/primitives.py` | [hyq-primitives](../objects/abi/hyq-primitives.md), [hyq-core-vtables](../objects/abi/hyq-core-vtables.md) | `core/`, `compile/`, `sim/`, `cal/` (also feeds `ansatz.c`, `qkernel_ext.c`) |
| `include/hyq/ansatz.h`, `alg/src/{ansatz,qkernel_ext,vqls}.c`, or `py/hyq/ansatz.py` | [hyq-ansatz](../objects/abi/hyq-ansatz.md), [hyq-primitives](../objects/abi/hyq-primitives.md), [hyq-shadows](../objects/abi/hyq-shadows.md) | `core/`, `compile/`, `sim/`, `cal/` |
| `include/hyq/excited.h`, `alg/src/{qse,vqd}.c`, or `py/hyq/excited.py` | [hyq-excited](../objects/abi/hyq-excited.md), [hyq-primitives](../objects/abi/hyq-primitives.md), [hyq-core-vtables](../objects/abi/hyq-core-vtables.md) | `core/`, `compile/`, `sim/`, `cal/` |
| `include/hyq/adaptive.h`, `alg/src/{qng_varqite,shadow_adapt}.c`, or `py/hyq/adaptive.py` | [hyq-adaptive](../objects/abi/hyq-adaptive.md), [hyq-shadows](../objects/abi/hyq-shadows.md), [hyq-primitives](../objects/abi/hyq-primitives.md) | `core/`, `compile/`, `sim/`, `cal/` |
| `include/hyq/opt_ext.h`, `opt/src/{grad_opt,dfree_opt}.c`, `include/hyq/grad.h`, `alg/src/{psr_grad,qnspsa_rotosolve}.c`, or `py/hyq/optimizers.py` | [hyq-optimizers-grad](../objects/abi/hyq-optimizers-grad.md), [hyq-core-vtables](../objects/abi/hyq-core-vtables.md), [hyq-primitives](../objects/abi/hyq-primitives.md) | `core/`, `compile/`, `sim/`, `cal/`, `include/qising/`, `ising/`, `py/qising/` |
| `include/hyq/dqe.h`, `alg/src/dqe.c`, or `py/hyq/dqe.py` | [hyq-dqe](../objects/abi/hyq-dqe.md), [hyq-primitives](../objects/abi/hyq-primitives.md), [hyq-core-vtables](../objects/abi/hyq-core-vtables.md) | `core/`, `compile/`, `sim/`, `cal/`, `opt/`, `include/qising/`, `ising/`, `py/qising/` |
| `include/hyq/cut.h`, `alg/src/{cut_internal.h,cut.c,forge.c}`, `py/hyq/{cut.py,cut_ffsim.py}`, or `examples/cut_forge_workflows.py` | [hyq-cut](../objects/abi/hyq-cut.md), [hyq-primitives](../objects/abi/hyq-primitives.md), [hyq-core-vtables](../objects/abi/hyq-core-vtables.md) | `core/`, `compile/`, `sim/`, `cal/`, `opt/`, `include/qising/`, `ising/`, `py/qising/` |
| `py/hyq/providers/*.py` or `_tools/fetch_ibm_cal.py` | [hyq-cloud-providers](../objects/device/hyq-cloud-providers.md), [hyq-cal-bundle](../objects/device/hyq-cal-bundle.md), [hyq-hardware](../objects/device/hyq-hardware.md) | `include/hyq/`, `core/`, `compile/`, `sim/`, `opt/`, `alg/`, `cal/` |
| `core/src/hyq_run.c` or `core/src/wrappers.c` | [hyq-run-loop](../processes/hyq-run-loop.md) | `compile/`, `opt/` |
| Adding/renaming any `alg/src/*.c` file | **4-way build registration:** update `alg/CMakeLists.txt` (`hyq_alg`), root `CMakeLists.txt` (`hyq_shared`), root `Makefile:56` (`UNIFIED_C_SRCS`), and `alg/Makefile:8` (`ALG_SRC`) | Leaving one out causes missing symbols in `libhyq.{dylib,so}` / `py/hyq` or standalone `hyq_alg` tests |

## Cross-Cutting Trap Invariants to Preserve

- **Trap #38 (`py/hyq/backends.py:27` `Handle._retain` / `_release`):** Borrow-count every wrapped C handle so `.close()` defers C `destroy()` until `_borrowers == 0`; validate Python sequence lengths before lengthless C pointer args and range-check `0 <= v <= UINT64_MAX` (rejecting `bool`).
- **Trap #49 (ASLR-invariant `hyq_circuit.id`):** Never mix raw heap pointers `(uintptr_t)self` into `hyq_circuit.id`; scrub unused angle slots (`param = -1, scale = shift = 0`) and canonicalize `-0.0 -> +0.0` (`alg/src/primitives.c:34`).
- **Trap #50 (twirl-shape & GPU accumulator checks):** Enforce `act == act0 && layout == layout0` (`TwirlShape::same`, `sim/src/hyq_sim.cpp:1109`) across every twirl sample before state accumulation; keep multi-call `hyq_gpu_accumulate` (`sim/src/sim_gpu_iface.h:96`) sequence- and shape-checked.
- **Trap #51 (degree-2 U-statistic variance collapse):** In `hyq_shadow_purity` (`alg/src/shadows.c:1143`, `alg/src/shadows.c:1150`) and shared-basis overlap, return `INFINITY` at `S < 3, K == 1`, fall back to between-block variance when `K >= 2 && S < 3 * K`, and apply Sen/Hoeffding leave-one-setting-out jackknife scaling `(n - 1) / (n (n - 2)^2)` for `nb >= 3`.
- **Trap #52 (circuit-blind shift/Rotosolve rules):** Never put scalar `±π/2` PSR or 3-point period-`2π` Rotosolve inside `opt/` without inspecting `hyq_circuit`'s Fourier spectrum; `hyq_psr_opt_new` (`HYQ_PSR_STRICT`) and `hyq_rotosolve_opt_new` reject incommensurate parameters with `NULL`, re-evaluate fresh points once variance `> 0` is seen, and guard flat/dead parameters via `hypot(alpha, beta) <= dead_tol * (1 + |E0|)`.

## External Consumers Pointing Into This Repo
- **Antigravity VS Code** reads `AGENTS.md`, `.agents/skills/icm-architect/`, and `agent_notebook/rounds/`.
- **Claude Code VS Code** reads `CLAUDE.md` (`@AGENTS.md`), `.claude/skills/icm-architect/`, and `agent_notebook/rounds/`.
- **Tailscale Laptops & ALICE/DelftBlue Slurm scripts** invoke `Makefile` / `CMakeLists.txt` and write records back via `_tools/dispatch.py`.
