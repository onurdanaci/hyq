# r026b Polemos Audit — Python DQE Bindings, Demo & CPU/GPU Parity

- **Round:** `r026b-py-dqe` (`03_polemos`, cold cross-vendor red-team audit)
- **Strike Commit Audited:** `6e534f9` (`claude-opus-hitman`, parent `3585081`)
- **Polemos Auditor:** `carbon` (fresh cold Gemini Carbon High)
- **Verdict:** **`pass`** (`0 BLOCKER`, `0 MEDIUM`, `2 NIT`)

---

## 1. Gate & Scope Verification

1. **Prerequisite Gate:** `agent_notebook/rounds/r026b-py-dqe/02_strike/output/check.md` line 1 starts with `pass`.
2. **Frozen ABI & Boundary Firewall (`3585081..6e534f9`):**
   - `git diff 3585081..6e534f9 -- include/hyq/ alg/ core/ compile/ sim/ cal/ opt/ py/hyq/_abi.py ising/ py/qising/ wiki/` produced **`0` lines**. `HYQ_ABI = 3` is untouched.
   - Only writable scope files (`py/hyq/dqe.py`, `py/hyq/__init__.py`, `py/tests/test_dqe.py`, `examples/dqe_cooling_demo.py`, `runs/*`, and `02_strike/output/*`) were added/modified. Wiring `examples/dqe_cooling_demo.py` into `examples/Makefile` and `examples/CONTEXT.md` is deferred to `r026c` Wave 2 as disclosed.
   - `py/hyq/__init__.py` (`+5 / -1`) cleanly imports and re-exports `dqe`, `DQELindblad`, `DQELocal`, `dqe_eval_round`, `dqe_lindblad_circuit`, and `dqe_local_circuit` in `__all__`.
   - `python3 -B _tools/check_boundaries.py` -> `pass`; `python3 -B _tools/links.py` -> `0 broken`.
   - Banned domain-word firewall scan (`grep -inE` for all 5 forbidden domain tokens) across all strike and audit files -> **`0` hits**.
3. **Fleet Run Records Spot-Checked:**
   - `runs/20261228T115805Z-laptop-01-pydqe2-laptop01/` (`Ubuntu 22.04`, `Python 3.10.12`, RTX 3050 Ti): unfiltered `step-logs.md` (`797` lines) confirms `test_dqe.py` `194/0`, CPU + GPU demo pass, `test_gpu` `83/0`, `py_bindings` `149/0`, `test-qising-py` `99/0`, `test-examples` pass, `test-acceptance` `124/0`.
   - `runs/20261228T115453Z-laptop-02-pydqe2-laptop02/` (`macOS`, `Python 3.9.6`): `test_dqe.py` `190/0`, demo pass, zero regressions.
   - `runs/20261228T115528Z-local-pydqe2-air/` (`macOS`, `Python 3.12.0`): `test_dqe.py` `190/0`, demo pass, zero regressions.

---

## 2. Independent Reproduction (Air CPU & `laptop-01` RTX 3050 Ti GPU)

SHA-256 checksums of `py/hyq/dqe.py`, `py/hyq/__init__.py`, `py/tests/test_dqe.py`, `examples/dqe_cooling_demo.py`, `alg/src/dqe.c`, and `include/hyq/dqe.h` were verified bit-identical between local `HEAD` (`6e534f9`) and `laptop-01:~/hyq_work/qiskit_scaluq_c` (`build/libhyq.so`).

| Host / Mode | Command | Result | Key Measured Metrics |
|---|---|---|---|
| **Air CPU** (`Python 3.12.0`, `build/libhyq.dylib`) | `PYTHONPATH=py python3 -B py/tests/test_dqe.py` | **`190 / 0`** (`95.03 s`) | `32` Mode A/B C==Py configs bitwise identical; `G2` `E6 = -1.608957`, `J1-J2` `E6 = -2.507686`; worst CPU engine diff `5.8e-13` (`DENSITY_MAT`); wide Mode B `N=23` `72.3%` precool, `N=18` ferro `-5.000000000000`; Ourense `1.1221 -> 0.1621`, traj `0.88 sigma`, mock cloud `1.18 sigma` |
| **Air CPU** (`HYQ_USE_GPU=0`) | `PYTHONPATH=py HYQ_USE_GPU=0 python3 -B examples/dqe_cooling_demo.py` | **`pass`** (`9.8 s`, exit `0`) | 2Q TFIM `|+- >` `F_gs = 0.9556` vs unfiltered control `0.2722` (jumps `0.2282 -> 0.0535`); 3Q XXZ triangle `F_gs = 0.9692` vs control `0.0043`; ferro Mode B `E = -3.50000, F = 1.0000` |
| **Air GPU-req guard** (`HYQ_USE_GPU=1`) | `PYTHONPATH=py HYQ_USE_GPU=1 python3 -B examples/dqe_cooling_demo.py` | **`exit 1`** (expected) | Clean refusal: `"HYQ_USE_GPU=1 but this build / host has no CUDA device"` |
| **`laptop-01` CUDA** (`RTX 3050 Ti`, `sm_86`, `build/libhyq.so`) | `PYTHONPATH=py python3 -B py/tests/test_dqe.py` | **`194 / 0`** (`149.22 s`) | Genuine CUDA device `0` (`3895 MiB` VRAM); GPU vs CPU parity: `NATIVE_SV` `2.2e-13`, `PTM_PAULI` `1.5e-15`, `SUPEROP_2N` `4.4e-15`, noisy Ourense `SUPEROP_2N` `3.3e-16` (all `<= 1e-11`); mock cloud `1.68 sigma` |
| **`laptop-01` CUDA Demo** (`HYQ_USE_GPU=1`) | `PYTHONPATH=py HYQ_USE_GPU=1 python3 -B examples/dqe_cooling_demo.py` | **`pass`** (`47.1 s`, exit `0`) | Live `GpuNoiselessSim(NATIVE_SV)` + `GpuNoisySim`; Section 6 GPU==CPU max diff: `NATIVE_SV` `1.4e-12`, `PTM_PAULI` `5.8e-15`, `SUPEROP_2N` `2.6e-13` |

---

## 3. Fresh Polemos Adversarial Probes (`/tmp/r026b_polemos/`)

Three standalone scratch scripts (`/tmp/r026b_polemos/test_stdlib_only.py`, `/tmp/r026b_polemos/probe_r026b.py`, `/tmp/r026b_polemos/probe_extra.py`) executed **`685` adversarial assertions (`0` failures)** plus the stdlib-only `sys.meta_path` firewall check:

1. **Stdlib-Only Core Firewall (`test_stdlib_only.py` — `PASS`):**
   - Installed a `sys.meta_path` blocker raising `ImportError` on any import of `numpy`, `scipy`, `matplotlib`, or `qiskit` *before* `import hyq`.
   - Verified `DQELindblad`, `DQELocal`, `dqe_lindblad_circuit`, `dqe_local_circuit`, `dqe_eval_round`, `CircuitTap`, `hyq.draw(snap, output="text" | "svg")`, and `OwnedCircuit.draw("text" | "svg")` all execute cleanly with `0` third-party modules loaded in `sys.modules`. (Note: `hyq.draw` uses `output="text"` for ASCII rendering rather than `fmt="ascii"`, matching `py/hyq/draw.py` and Strike Deviation 1.)
2. **ABI Layout, Offsets & `HAVE_DQE_SYMBOLS` Guard (`probe_r026b.py` §1 — `PASS`):**
   - Verified `sizeof(HyqDqeLindbladOptions) == 128`, `sizeof(HyqDqeLocalOptions) == 88`, `sizeof(HyqDqeRoundValue) == 64`, and checked all `23 + 16 + 6 = 45` individual field byte offsets against `include/hyq/dqe.h`.
   - Monkeypatched `HAVE_DQE_SYMBOLS = False`: `_layout_check()` returns cleanly and all 5 public entry points raise `HyqError(HYQ_E_UNSUPPORTED)`.
   - Injected a synthetic `136 B` `struct_size` mismatch into `_layout_check()`: confirmed `ImportError` is raised immediately.
3. **Enum / String / Case / Hidden-Field Validation (`probe_r026b.py` §2 — `PASS`):**
   - Confirmed case-insensitive valid strings (`"erf"`, `"ERF"`, `"GAUSSIAN"`, `"FIRST"`, `"STRANG"`, `"PROGRESSIVE"`, `"BATCH_ALL"`, `"FINAL_ONLY"`, `"CYCLE_SUPPORT"`, `"FIRST_QUBIT"`) and exact `HYQ_DQE_*` ints work, while invalid strings (`"bogus"`, `""`, `" erf"`), bad types (`None`, `True`, `False`, `1.0`, `b"erf"`, `[]`, `1+0j`), out-of-domain ints (`0`, `-1`, `3`, `4`, `123` -> `HYQ_E_ARG`; `2**31` -> `ValueError`), and hidden struct fields (`struct_size`, `reserved`, `filter_kind`, `split_order`, `eval_schedule`, `kick_kind`) are all rejected across all 4 constructors/builders.
4. **Traps `#19`, `#35`, `#38`, `#47`, `#48`, `#49` Matrix (`probe_r026b.py` §3 + `probe_extra.py` — `PASS`):**
   - Tested `True` and `False` on **every** non-boolean parameter (`nqubits`, `rounds`, `quad_order`, `trotter_order`, `trotter_steps_ds`, `dilation_substeps`, `fold`, `stall_rounds`, `sweeps`, `max_steps`, `shots_per_group`, `seed`, `round_upto`, `steps_upto`, `n_sys`, `request_id`, `checkpoint`, and all `9` `double` parameters): `100%` rejected with `ValueError` (no `int(x)` pre-coercion).
   - Tested all `6` explicit boolean switches (`coherent_drift`, `group_commuting`, `measure_ancilla_jumps`, `weight_proportional`, `sort_by_weight`, `measure_last_ancilla`): accept `bool` and `0`/`1`, reject `0.0`, `1.0`, `2`, `-1`, `"1"`, `"true"`, `None`.
   - Tested `int32` / `uint64` boundaries (`-2**31 - 1`, `-1`, `2**31`, `2**64`, `2**100`), boundary acceptance of `0` and `UINT64_MAX` (`(1 << 64) - 1`) on `seed` and `request_id`, `NaN`/`+Inf`/`-Inf`/complex/string floats, `-0.0` vs `+0.0` canonical content-hashed `hyq_circuit.id` equality, out-of-range Pauli bits (`Trap #19`), identity-only `H` / `couplings`, `n_sys > circuit.nqubits`, parameterized `cooled_circuit` (`nparams > 0`) in `dqe_eval_round`, `NaN` / failed-item backend replies (`Trap #20`/`#31`), and `Trap #48` overflowing `2 * coeff` and overflowing bound `init_circuit` angles (`HYQ_E_NUMERIC` on builders, `HyqError` on algorithm constructors).
5. **Handle Lifetimes, UAF / GC Survival & Checkpoint Bounds (`probe_r026b.py` §4 — `PASS`):**
   - Verified pre-`run()` `history() == []` and `circuit(-1) == circuit(K)`, post-`run()` uphill trajectory selection where `circuit(-1)` selects lowest-energy checkpoint `0` (`nqubits = 2`) rather than final checkpoint `K` (`nqubits = 4`), `circuit(-2)` -> `ValueError`, `circuit(K + 1)` -> `HYQ_E_ARG`.
   - Verified double-`.close()` idempotence, `with`-exit cleanup, use-after-close `ValueError` on `DQELindblad`, `DQELocal`, `OwnedCircuit`, and `Backend`, safe `alg.error()` after close, and full UAF-free survival of `DQELindblad` after `init_circuit.close(); del init_circuit; gc.collect()` as well as survival of returned `OwnedCircuit` and `CircuitTap` snapshots after `alg.close(); tap.close(); del alg, tap; gc.collect()`.
6. **Memory / RSS Stability (`probe_r026b.py` §5 — `PASS`):**
   - After 25 warm-up cycles, 300 iterations creating and running `DQELindblad` + `DQELocal`, calling `.history()`, `.circuit(-1)`, `.circuit(0)`, `dqe_lindblad_circuit`, `dqe_local_circuit`, and `dqe_eval_round` (alternating explicit `.close()` and GC finalization) grew RSS by only **`+64 KiB`** (`37,264 KiB -> 37,328 KiB`).
7. **Scientific Honesty & Ecosystem Composition (`probe_r026b.py` §6 — `PASS`):**
   - Verified `HYQ_FLAG_EXACT | HYQ_FLAG_NOISELESS` on `shots=0` `NoiselessSim`, absence of `HYQ_FLAG_EXACT` / `HYQ_FLAG_SYNTHETIC_SHOTS` on `TRAJECTORIES`, `ReadoutFix`, and `MockCloudProvider`, `problem_size = 2^n` vs `quantum_size = 2^(n + max_anc)`, `ZNE(1,3,5)` `3x` circuit cost accounting + `HYQ_FLAG_MITIGATED`, variational multi-operator `QSE` (`{I, Z0, X1}`) on cooled `(n + anc)` circuits, `ReadoutFix(n_sys)` clean `HYQ_E_ARG` refusal when `measure_ancilla_jumps=True` / `measure_last_ancilla=True` across all 3 entry points (with accurate docstring rationale and no mis-citation of Trap `#42`), and AST inspection of `examples/dqe_cooling_demo.py` confirming zero hardcoded output numbers and genuine equal-ancilla/round unfiltered bath controls.

---

## 4. Findings (`0 BLOCKER`, `0 MEDIUM`, `2 NIT`)

### `NIT-01` — `_layout_check()` does not include a static `sizeof` / offset assertion for `HyqDqeRoundValue`
- **Location:** `py/hyq/dqe.py:88-98`
- **Detail:** `_layout_check()` verifies `HyqDqeLindbladOptions` (`128 B`) and `HyqDqeLocalOptions` (`88 B`) against C `*_options_init` `struct_size` writes, satisfying the brief requirement. Unlike `py/hyq/primitives.py:92` (`HyqPrimValue`), it omits a static `ctypes.sizeof(HyqDqeRoundValue) == 64` and `HyqDqeRoundValue.cost.offset == 32` check (`hyq_dqe_round_value` has no `struct_size` field). Polemos verified all 6 field offsets (`0, 8, 16, 24, 28, 32`, total `64 B`) match `include/hyq/dqe.h:93-100` on LP64.

### `NIT-02` — Generic hidden-enum error hint lists all four enum kwargs regardless of entry point
- **Location:** `py/hyq/dqe.py:124-126`
- **Detail:** Passing a hidden enum struct field (`filter_kind`, `split_order`, `eval_schedule`, `kick_kind`) via `**options` raises `ValueError` with the static hint `"(use filter= / split= / eval_schedule= / kick=)"`, even on `dqe_lindblad_circuit` / `dqe_local_circuit` (which have no `eval_schedule=` parameter) or `DQELocal` (which has `kick=` and `eval_schedule=`, not `filter=` / `split=`). Validation still rejects every invalid/hidden option cleanly with `ValueError`.
