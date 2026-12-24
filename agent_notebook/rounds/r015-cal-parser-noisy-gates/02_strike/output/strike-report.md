# r015 · 02_strike — strike report (Claude Opus Hitman)

Round: Phase 7A `r015-cal-parser-noisy-gates`, brief `4f22c0f`. Every §6 kill gate holds on Air, laptop-01 and laptop-02.
Two items are for Neon and Carbon:
- **F-1:** a pre-existing `sim/` defect, out of scope here (§4).
- **D-1:** an additive hardening of the §4 cache layout (§3).

## 1. What was built

| Path | Lines | Content |
|---|---|---|
| `include/hyq/cal.h` | 80 | New additive ABI: `hyq_cal_options` + 19 `hyq_cal_*` functions. Includes only `device.h` and `sim.h`. Clean under C99 `-pedantic` and C++17 (root `header_check`). |
| `cal/src/cal_math.c` | 740 | Calibration synthesis (a line-by-line mirror of sim `calibrate()`), PTM→`vec(rho)` superop, folded noisy native gates, exact twirl, Trap #33 scale-safe Jacobi CPTP check, accessors |
| `cal/src/cal_parse.c` | 1014 | Bounded file reader (128 MiB cap), strict JSON tree parser, the four format readers, a small internal JSON API for the manifest |
| `cal/src/cal_cache.c` | 253 | `manifest.json` + `gates.hyqcal` writer and loader |
| `cal/src/cal_internal.h` | 76 | Private layout. `#pragma GCC visibility push(hidden)`: only `hyq_cal_*` is exported from `libhyq` (0 leaked internal symbols). |
| `cal/tests/test_cal.c` + `fixtures/` | 1015 | C kill gates (§2). Fixtures: the same 3Q ECR device in all four formats, with mixed units (us/ms/s/ns, GHz/MHz). |
| `cal/Makefile`, `cal/CMakeLists.txt` | 65 | `make -C cal test \| test-ubsan \| test-asan`. The test links cal + sim + core from source, so builds never mix instrumentation. |
| `py/hyq/cal.py`, `py/tests/test_cal.py` | 415 | `CalBundle` / `CalHardware`, a stdlib-only ctypes wrapper with its own prototypes (`_abi.py` untouched). Exported from `hyq`. |
| Root `Makefile` / `CMakeLists.txt` | +16/−5 | `cal/src/*.c` added to `libhyq.{dylib,so}` (with header prerequisites); `test-cal` target; `cal.h` in `header_check`; `cal` added to the CMake subdirectory loop and to `hyq_shared`. |

Frozen `include/hyq/{core,device,opt,compile,sim,alg}.h` and every existing `core/` `compile/` `sim/` `opt/` `alg/` source: **zero diff**.

### Semantics worth knowing

- **Physics is sim's.** Every per-qubit and per-pair formula in `synthesize()` is a transcription of `sim/src/hyq_sim.cpp calibrate()`. This covers:
  - `composed_udc` / `ptm_udc`;
  - the overrot denominators;
  - the RESCALE_TIME grid (4096 points) + 200-step bisection;
  - correlated `D·R` vs `R·D` ordering;
  - the Citardauq LOCAL root (Trap #25).

  The STRICT texts follow the brief: `Q<j> ...` and `pair (q0,q1) ...`.
- **Effective hardware.** `hyq_cal_hardware(b)` stores T2 and T2star after the CLIP_AER cap, plus `gst_ptm1 = N_j` and `gst_ptm2 = ` untwirled `N_e`. It is accepted unchanged by `hyq_sim_noisy_new(DIRECT_PTM)` and by `hyq_compiler_new` (which rejects T2 > 2·T1).
- **cp_clipped_count** counts each qubit or pair once if CLIP_AER capped T2 or set λ = 1, or RESCALE_TIME rescaled it. Ourense gives 2 (Q1, Q4) under both policies.
- **Folds:** `S_f = G (G_dag G)^((f−1)/2)`, multiplied in circuit order (sim's left-multiply fusion order). The PTM of U_dag is computed from the unitary itself, not by transposing.
- **Format readers.** All four feed `hyq_cal_from_hardware`, which owns all validation.
  - **Canonical:** the 21-key whitelist and all `hardware.py` rules, with `nqubits ≤ 1024`.
  - **backend_properties:** the `prob_meas*` pair is preferred over `readout_error`. The 1Q error source follows sx > x > u2 > u3. For a pair listed under several 2Q gates, cx/ecr/cz win over rzz.
  - **Qiskit Target:** in SI units, from `qubit_properties` + `instructions` (or top-level) gate maps. Keys may be `"(q0, q1)"`, `"q0,q1"`, `"[q0, q1]"` or `"q0"`. `measure.error` gives symmetric readout (Qiskit `InstructionProperties` carries a single number).
  - **Dashboard CSV:** flexible headers, RFC 4180 quoting, pair cells `a_b:v;…` or `a-b:v`. NaN/Inf, a wrong field count, and repeated or missing qubits are rejected.

## 2. Kill gates (final code, records `runs/20261224T131521Z-*`, `runs/20261224T131818Z-*`)

| Gate | Air (Apple clang 15, UBSan + gmalloc) | laptop-01 (GCC 11.4, OpenMP, ASan+UBSan+LSan) | laptop-02 (Apple clang 21, ASan+UBSan) |
|---|---|---|---|
| `test_cal` rel / ubsan / asan-or-gmalloc | 474/0 · 474/0 · 474/0 (gmalloc) | 474/0 · 474/0 · 474/0 | 474/0 · 474/0 · 474/0 |
| 1. ourense STRICT → −7 naming exactly Q1/Q4; CLIP/RESCALE → 2 clipped; 3 configs + 4 fixtures parse to identical tables | ✓ | ✓ | ✓ |
| 1. hostile inputs (§2.1) | ✓ | ✓ (LSan clean) | ✓ |
| 2. worst table vs sim (PTM_PAULI / DENSITY_MAT / SUPEROP_2N), 36 configs | 5.33e-15 | 4.22e-15 | 5.33e-15 |
| 2. worst DIRECT_PTM plug-in vs raw hardware | 8.55e-15 | 7.11e-15 | 8.55e-15 |
| 2. superop vs PTM consistency | 4.44e-16 | 4.44e-16 | 4.44e-16 |
| 3. bit-exact cache round trip + corruption suite | ✓ | ✓ | ✓ |
| 3. 133Q heavy-hex load, best of 5 (budget 50 ms), rel / ubsan / asan | 17.6 / 18.3 / 19.9 ms (gmalloc) | 15.8 / 16.6 / 21.9 ms | 14.1 / 15.0 / 16.1 ms |
| 4. `py/tests/test_cal.py` | 54/0 | 54/0 | 54/0 |
| 4. `make test`, `make -C sim test` (48552/0), `make test-py` (149/0) | ✓ | ✓ | ✓ |
| 4. `check_boundaries.py` | pass | pass | pass |

`links.py`: **0 broken** at commit time (754 files, 1368 links). Earlier today it reported 2, both forward references in `r017-glossary-wiki/03_polemos/CONTEXT.md` to `glossary/` and `wiki/`; those resolved once the parallel Helium r017 strike created the folders.

### 2.1 What each gate actually exercises

- **Parity.** The grid is {DEPOL_FIRST, THERMAL_FIRST at T = 0.06 K with frequencies} × {CORRELATED, LOCAL} × {CLIP_AER, RESCALE_TIME} × {no overrot, XY 0.021, Z −0.012} × 2 device variants under CLIP (one with T2 > 2·T1 on Q0). That is 36 configurations, plus a STRICT device.
  - **Device:** 3 qubits with directed pairs (0,1), (2,1), (0,2), so one reversed-orientation table is exercised. Every configuration triggers its CP policy (Q1 sits below its eps1 floor; pair (2,1) below its eps2 floor).
  - **Per table:** a mock compiler feeds sim a prep sequence (noisy SX and virtual RZ) followed by the folded sequence of that gate:
    - 1Q: g, g_dag, g, … with SX_dag emitted as RX(−π/2);
    - 2Q: g^f, with `TWIRL_2Q` set when twirled.
  - **Prediction:** built only from cal's own tables plus exact RZ PTMs, compared on all 63 3Q Pauli expectations.
  - **Coverage:** every 1Q table gets 4 preps; every 2Q table gets all 16 product preps, a full-rank input set. Each (gate, pair, twirl, fold) table is therefore pinned on its whole input space, in all three engines.
- **DIRECT_PTM plug-in.** 24 random 40-op circuits per configuration, with random idles, DD flags, twirl flags, both orientations of every pair, U3/H/RX/RZZ, and all 63 observables. Run on the raw hardware versus `hyq_cal_hardware(b)` with DIRECT_PTM, in all three engines. In Python, an ourense CLIP_AER swap-classifier QKernel gives the same result to the bit (|diff| = 0).
- **Hostile inputs:**
  - every strict prefix of each fixture (CSV cuts inside the ignored last cell are the only acceptances);
  - 1600 random byte flips;
  - 33 targeted cases: NaN, 1e999, leading zeros, duplicate keys, lone surrogates, NUL, raw control characters, trailing garbage, bool as int, length, mask bit 17, PAULI_ROT, nqubits 1025, readout range, unknown units, bad qubit keys, CSV NaN/inf/field count/repeated qubit/pair syntax/quote;
  - a 200 KB nesting bomb (depth cap 64), NUL bytes, a sparse 129 MiB file, missing and NULL paths.
- **Cache:**
  - The round trip compares, bit for bit, every hardware array, every noise and gate table (both representations, all folds incl. 9, both twirl variants) and `find_pair`. A re-save reproduces both files byte for byte, and the reloaded bundle passes the plug-in gate.
  - Each of the following is rejected with its own error:
    - 1-bit payload flips (shallow and deep);
    - bad magic, endian tag, ABI, header sizes, `payload_bytes`, header checksum, reserved bytes;
    - truncated header, truncated payload, trailing byte, truncated manifest;
    - manifest edits: format, ABI, nqubits, npairs, native_mask, folds (relabel and duplicate), device_name, cp_clipped_entities, malformed fnv hex, cp_policy.
  - Every corruption is restored and the cache reloads.

## 3. Deviations from the brief

- **D-1: metadata block (additive to §4).** The payload starts with 16 doubles of metadata before the tables:
  - native_mask, virtual_rz, temperature_k, the five options, nfolds, folds[4], cp_clipped, has_* bits;
  - FNV-1a-32 of device_name + timestamp.

  These are covered by the payload checksum and checked bit for bit against `manifest.json` on load. Without it, editing `native_mask`, the fold labels or the device name in the manifest went undetected, because the brief's checksum covers only the payload and the table layout is unchanged by those edits. Fold 9 tables could have been relabelled as fold 7. Header, endianness, ABI and checksum rules are exactly as briefed.
- **D-2: CSV durations.** The dashboard CSV readers default missing 1Q and 2Q duration columns to 0 µs. With t = 0, `calibrate()` attributes all infidelity to depolarization (no relaxation during the gate) and the compiler schedules zero idle time. I chose this over inventing typical values; it is documented in the parser.
- **D-3: compile check location.** The compile hand-off check (`hyq_compiler_new(hyq_cal_hardware(b))` for all 3 configs) lives in `py/tests/test_cal.py`, not in the C test. `check_boundaries.py` forbids `compile.h` anywhere in `cal/`, tests included.
- **D-4: Qiskit Target is SI.** Seconds and Hz, as `QubitProperties` / `InstructionProperties` use. The other formats carry explicit units.

## 4. Finding F-1 (pre-existing, `sim/`, not fixed here: the brief forbids `sim/` edits)

`sim/src/hyq_sim.cpp:522 pair_index()` scans the edges in order and accepts a reversed match. When a device lists both (a,b) and (b,a) with different calibrations, a gate on (b,a) silently uses (a,b)'s noise with its digits swapped, and the (b,a) entry is never read.

- **Measured:** CX(1,0) on a device listing (0,1) with eps2 = 0.02 and (1,0) with eps2 = 0.03 differs from the directed calibration by 1.34e-2 in ⟨P⟩ (printed by the informational F-1 probe in `test_cal`).
- **Masked so far:** on ourense every bidirectional pair carries identical numbers, so nothing has shown it.
- **cal's behaviour:** cal follows `device.h` ("directed edges") and the brief (`find_pair` returns the directed index). The parity device therefore lists each undirected edge once.
- **Suggested fix for a future sim round:** two passes, exact (a,b) first, then reversed.

## 5. Process notes

- **Superseded runs:**
  - First laptop-01 run (`131112Z`): GCC 11 `-Werror` rejected two test-only warnings (an always-false `id < 0`; `*` in a boolean macro context). Fixed.
  - First laptop-02 and Air runs: passed on that pre-fix test, with a 1/3-subsampled 2Q prep set, and the 45-line record tail cut off the cal lines.

  All three carry a SUPERSEDED banner. Final records run `~/hyq_work/r015_gates.sh`, which prints only the key gate lines and the exit code.
- **CMake:** executed on Air after the commit (addendum, 2026-12-24). cmake 4.5.1 from a pip venv in the scratchpad; `cmake -S . -B <scratch> -DCMAKE_BUILD_TYPE=Release` and `cmake --build -j8` gave no errors or warnings; `ctest` passed **15/15**, including `cal_kill_gate` (9.17 s). Not run on Linux CMake (ALICE and DelftBlue were unreachable).

Commit: see `git log` for `r015(strike)` [claude-opus].
