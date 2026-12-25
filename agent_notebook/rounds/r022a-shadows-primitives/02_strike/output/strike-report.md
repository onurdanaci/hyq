# r022a strike report: classical shadows + Hadamard/SWAP-test primitives

- **Strike agent:** claude-opus-hitman · **Polemos:** carbon (I never audit this stage myself)
- **Commits:** `1668cc2` (code and tests) · `5dad2e9` (adds the Python k = 4 RDM and fold = 3 checks) · `5bc4b1c` (Python primitives tolerance 1e-12 → 1e-13)
- **Frozen ABI:** zero edits to `include/hyq/{core,device,opt,compile,sim,alg,cal,qaoa,gpu}.h` and `py/hyq/_abi.py`; `HYQ_ABI` stays `3`.
- **Verdict:** every brief §3 kill gate is green on Air, laptop-02 and laptop-01 (CUDA). See [check.md](check.md).

## 1. Deliverables

| File | What it is |
|---|---|
| [include/hyq/shadows.h](../../../../../include/hyq/shadows.h) · [alg/src/shadows.c](../../../../../alg/src/shadows.c) | Pure C99. Keyed basis sampling; CSR data with packed `bx`/`bz`; `hyq_alg` collector; path (a) estimators (MoM, readout inverse, 1-RDM, k-RDM with CPTP projection); path (b) factors, U-statistics, dense reconstruction (m ≤ 10). |
| [include/hyq/primitives.h](../../../../../include/hyq/primitives.h) · [alg/src/primitives.c](../../../../../alg/src/primitives.c) | Pure C99. `hyq_owned_circuit`; exact controlled lowering of all 18 gates; adjoint; six builders; one-request evaluators. |
| [alg/tests/test_shadows.c](../../../../../alg/tests/test_shadows.c) · [alg/tests/test_primitives.c](../../../../../alg/tests/test_primitives.c) | C99 kill gates (oracle: the reference statevector's `EXACT_STATE`). |
| [py/hyq/shadows.py](../../../../../py/hyq/shadows.py) · [py/hyq/primitives.py](../../../../../py/hyq/primitives.py) | stdlib ctypes wrappers, re-exported from `hyq`. Import-time checks: C `struct_size` == `ctypes.sizeof` for both option structs, plus fixed sizes estimate 48 B, renyi2 80 B, info 40 B, prim value 72 B. |
| [py/tests/test_shadows.py](../../../../../py/tests/test_shadows.py) · [py/tests/test_primitives.py](../../../../../py/tests/test_primitives.py) · [py/tests/_pysv.py](../../../../../py/tests/_pysv.py) | Python gates. `_pysv.py` is a 120-line pure-Python statevector oracle shared by both tests. |
| `Makefile`, `alg/Makefile`, `CMakeLists.txt`, `alg/CMakeLists.txt` | Build wiring: `make test-shadows` and `make test-primitives` (C, then Python); alg `-asan` / `-ubsan` targets; header-check stamp; CMake sources and `ctest` kill gates (r015/r016 precedent). |

## 2. Gate results (all run records `pass`)

| Host | Plain | Sanitizers | Python | GPU |
|---|---|---|---|---|
| Air (Apple clang 15, Py 3.12) | `make all test test-py check-icm test-shadows test-primitives` + regressions: green; `links.py` **0 broken** (980 files, 2034 links) | UBSan C 30249/0 + 232/0 (no ASan on Air, Trap #23) | shadows 130/0 · primitives 127/0 | n/a |
| laptop-02 (Apple clang 21, **Py 3.9.6**) | same suite: green | ASan+UBSan and UBSan C: 30249/0 + 232/0 | 130/0 · 127/0; **on an ASan libhyq** (uv Py 3.12, non-SIP): 130/0 · 127/0 · py_bindings 149/0 | n/a |
| laptop-01 (gcc 11.4, Py 3.10, CUDA 12.4, RTX 3050 Ti) | same suite + `test-gpu` 29092/0: green | ASan+UBSan and UBSan C: 30249/0 + 232/0 | 136/0 · 132/0; **on an ASan libhyq**: 130/0 · 127/0 · py_bindings 149/0 | 6/6 shadow count sets identical to the CPU; primitive values ≤ 3.24e-16; shot results bitwise identical |

Regressions in the plain suite on every host: `test_qaoa` 591/0 + 59/0, `test_cal` 517/0 + 67/0, `test_draw.py` 186/0 (Air; 184 on the laptops), `py_bindings` 149/0. `check_boundaries.py`: pass, so the domain-word firewall is clean.

## 3. Kill gates: brief §3 against measurements

| Brief gate | Where | Measured |
|---|---|---|
| Unbiased mod-3 bases; `{0, 4}` rejected | C | 30 000 draws X/Y/Z = 9828 / 10137 / 10035, χ² = 4.958 (< 13.816 ⇔ p > 1e-3); 0 and 4 → `HYQ_E_ARG` |
| Pauli MoM, 1-RDM / k-RDM vs exact | C (GHZ, Bell, 4Q/6Q Haar); Py (3Q complex state, 16Q GHZ) | GHZ weight-3 MoM (K = 9) 2.0617 vs 2.05 (sd 0.059, does not collapse to 0). 4Q/6Q 2- and 3-RDM ‖·‖²_F within 9× expected; projection never worse. Py: 63 Paulis max \|z\| 2.72, rms z 0.91. Tr(krdm·P) == estimate_pauli(P) to 1e-12 for k = 2 (perm. [2,0]) and **k = 4** (perm. [3,0,7,1], 255 Paulis). 4-RDM error 0.776 vs expected ≈ 1.02, projected 0.703, PSD. |
| Readout inverse sets `HYQ_FLAG_MITIGATED` | C (synthetic flips); Py (ourense `ro_u`/`ro_d`) | exact 1.2000, unmitigated 1.0662 (outside 5σ), mitigated 1.2371 (sd 0.028), flag set. Py: ZZ 0.9304 → 1.0012 |
| U-statistics with reps > 1 | C; Py | Bell 1Q purity 0.5006, S₂ = 0.9983 bits (reps 10). Mixed 2Q 0.25176 (sd 0.0024), 4Q 0.06187 (sd 0.0064). \|0⟩: U-stat 1.0677 vs forbidden same-setting 2.1304. Overlap shared 0.9650 / independent 0.9623 vs exact 0.9736 (sd 0.03), with s == t omitted (pairs S(S−1)). Py: overlap 0.9228 / 0.9161 vs 0.9111 (z < 4.5); pair counts checked |
| Dense reconstruction vs explicit Kronecker sum < 1e-13 | C (m = 1..6); Py (m = 3 vs snapshot_factors) | 4.0e-15 (C); < 1e-13 (Py). m = 10 with S = 2000 takes 0.018 s |
| Collector on NoiselessSim, NoisySim SUPEROP_2N / TRAJECTORIES, GPU sims with identical counts | Py | Noiseless as above. SUPEROP_2N vs exact noisy tailed averages: ZZ 0.9304 / 0.9234, XX 0.8381 / 0.9181 (z < 4.5). fold = 3: 0.9495 vs exact folded 0.9161. TRAJ: deterministic per seed, ZZ 0.8550 consistent. **GPU (laptop-01):** GpuNoiselessSim NATIVE_SV / PTM_PAULI / SUPEROP_2N and GpuNoisySim SUPEROP_2N / PTM_PAULI / TRAJECTORIES produce identical shadow counts and bases to the CPU at equal seed |
| All 18 gates through `hadamard_unitary`, Re and Im < 1e-13 | C (+ adjoint), Py (mixed 3Q body) | worst 5.551e-16 (adjoint 5.551e-16); 18-gate circuit with Im > 1e-3 required; Py < 1e-13 |
| Overlap signs, both modes, Im⟨a\|b⟩ ≠ 0, < 1e-13 | C, Py | both modes < 1e-13; Py requires \|Im\| > 1e-2 |
| Matrix element, ancilla SWAP, destructive SWAP (COUNTS and AVERAGES), noisy SUPEROP_2N parity < 1e-13, multi-copy n_c = 2, Helstrom | C, Py | All exact paths < 1e-13. Destructive COUNTS 40 000 shots: 0.17615 vs 0.18121 (1.03σ). **Noisy ourense SUPEROP_2N:** COUNTS parity routine on the exact noisy output distribution vs AVERAGES value, \|d\| = 0.0; SUPEROP_2N vs PTM_PAULI < 1e-13; 20k-shot COUNTS and AVERAGES within 5σ. Helstrom n_c = 1, 2 at w = 0.5 and 0.3 < 1e-13 |
| Helstrom > 16Q | C builder smoke; Py **run** | C: 18Q builder, 643 ops, deterministic id; 66Q refused. Py: 18Q (n = 8, n_c = 1) run on NoiselessSim, \|d\| 7.0e-15 vs product formula, 0.21 s (Air); 64Q → `HYQ_E_ARG` |
| Trap #20/#31/#35/#39/#48/#49 hygiene | C, Py | Mock backend modes 1–8 → `HYQ_E_BACKEND` with prefixed text. Tail and request ids equal across handles (no addresses); −0.0 ≡ +0.0; unused slots `param = -1`. Bound angle 4 × 1e308 → `HYQ_E_NUMERIC` before any request (C and Py). Non-finite theta → `ValueError` in Python |

## 4. Deviations and design decisions (for the auditor)

1. **PRX lowering.** The brief's form is `C(RZ(−a1)); C(RX(a0)); C(RZ(+a1))`. I emit **uncontrolled** `RZ(−a1)`, then `C-RX(a0)`, then `RZ(+a1)`. On the control-0 branch the outer RZs cancel exactly, so the result is exact with fewer 2Q gates. It is verified with the other 17 gates at 5.6e-16.
2. **Global phases.** S/SDG use `RZ(c) RZ(t) RZZ` = CP(±π/2) up to a global phase e^{∓iπ/8}. Toffoli uses RZ(±π/4) in place of T. Only a whole-circuit global phase can differ; the relative phase on `anc` is exact, as the 18-gate Re/Im gate shows.
3. **Path (b) CI level.** `hyq_shadow_purity`, `_renyi2` and `_overlap` take no `est_options` in the brief's signatures, so their CIs use a fixed alpha = 0.05.
4. **API added beyond the brief:**
   - `hyq_shadow_info` / `_data_info` / `_data_bases` / `_data_row` / `_status_text`
   - `hyq_prim_controlled_new` / `_adjoint_new`
   - `hyq_prim_destructive_swap_parity`
   - `hyq_prim_eval_{overlap, matrix_element, swap_test, destructive_swap, multicopy_swap, helstrom}` with `hyq_prim_eval_options` and `hyq_prim_value`
   - `flags` / `reserved` fields in `hyq_shadow_estimate` (48 B)
   - collector report values `[S, reps, nnz]`
5. **What "noisy SUPEROP_2N parity < 1e-13" means here.** A sampled COUNTS estimate cannot reach 1e-13. I take the exact noisy 4-qubit output distribution from the 16 Z-string averages (quantized at 2⁻⁵⁰), feed it through the COUNTS parity routine, and compare with the AVERAGES-mode 4ⁿ-term value. I also cross-check SUPEROP_2N against PTM_PAULI and check shot modes within 5σ.
6. **Request chunking changes the samples.** Simulators key shot noise on (request id, item position), so the same seed with a different `max_items_per_request` gives other samples. The bases and per-setting totals stay the same, and the Python test asserts exactly that.
7. **Python GHZ width.** 16Q, 600 settings × 8 reps. A 20Q run with 3000 distinct tails is about 3000 × 50 ms of 2²⁰ statevector work, too slow for a unit gate.

## 5. NOT tested

- Real QPU hardware (out of scope for r022a). ALICE and DelftBlue were not used; the brief names only Air and the two laptops.
- Dense reconstruction accuracy for m = 7..9: m ≤ 6 is checked exactly; m = 10 only for speed.
- `max_items_per_request = 0` (one request) is used by the C tests. Other chunk sizes are tested only for determinism and totals, not for statistical equivalence.
- The collector with `fold > 1` on the GPU backends. fold = 3 runs on CPU SUPEROP_2N only.
- k = 1 via `krdm` (1-RDM is covered by `hyq_shadow_1rdm`); k = 4 has an orientation and projection check but no explicit-partial-trace check in C.
- ASan on Air (Trap #23). Air is UBSan-only; ASan ran on both laptops for C, and for Python through an ASan libhyq.

## 6. Observations for other owners (not changed by me)

- **CMake full build fails at HEAD on laptop-01 (gcc 11.4).** `alg/tests/test_vqls.c:347` (r005) trips `-Werror=maybe-uninitialized`. The `make` build is unaffected. The r022a CMake targets (`hyq_shared`, `test_shadows`, `test_primitives`) build, and `ctest -R 'alg_(shadows|primitives)'` passes 2/2. Record `20261225T092923Z-laptop-01-cmake-laptop01` (`fail`) is kept as evidence.

## 7. Run records

| Record | Commit | Result |
|---|---|---|
| [local-plain-air](../../../../../runs/20261225T092436Z-local-plain-air/summary.md) · [local-ubsan-air](../../../../../runs/20261225T092514Z-local-ubsan-air/summary.md) | `1668cc2` | pass |
| [laptop-02-plain](../../../../../runs/20261225T092425Z-laptop-02-plain-laptop02/summary.md) · [laptop-02-san](../../../../../runs/20261225T092646Z-laptop-02-san-laptop02/summary.md) | `1668cc2` | pass |
| [laptop-01-plain-cuda](../../../../../runs/20261225T092425Z-laptop-01-plain-cuda-laptop01/summary.md) · [laptop-01-san](../../../../../runs/20261225T092646Z-laptop-01-san-laptop01/summary.md) | `1668cc2` | pass |
| [laptop-01-cmake-targets](../../../../../runs/20261225T092948Z-laptop-01-cmake-targets-laptop01/summary.md) (full CMake: [fail, §6](../../../../../runs/20261225T092923Z-laptop-01-cmake-laptop01/summary.md)) | `5dad2e9` | pass |
| [final-air](../../../../../runs/20261225T093107Z-local-final-air/summary.md) · [final-laptop02](../../../../../runs/20261225T093107Z-laptop-02-final-laptop02/summary.md) · [final-cuda-laptop01](../../../../../runs/20261225T093107Z-laptop-01-final-cuda-laptop01/summary.md) | `5bc4b1c` | pass |
| [pyasan-final-laptop01](../../../../../runs/20261225T093145Z-laptop-01-pyasan-final-laptop01/summary.md) · [pyasan-final-laptop02](../../../../../runs/20261225T093145Z-laptop-02-pyasan-final-laptop02/summary.md) | `5bc4b1c` | pass |

Intermediate records (`pyasan-*`, `shadows-rerun-*`, `pyasan-rerun-laptop01`) are also `pass`. `pyasan-rerun-laptop01` carries the stamp `5bc4b1c`, but it tested the `5dad2e9` tree: dispatch reads HEAD when it writes the record. The `pyasan-final-*` records supersede it.

## 8. Re-Strike #1 (commit `7ecbc87`, answering Carbon's `03_polemos` FAIL `dc78c6a`)

| Finding | Fix | Regression evidence |
|---|---|---|
| BLOCKER-01 (Trap #47 coercions) | `shared_bases`, `imag_part` and `mode` accept a name or an exact `int`. `bool` and `float` raise `TypeError`, so `shared_bases=False` no longer aliases AUTO. `project_cptp`, `clamp_physical` and `use_averages` must be `bool`. | `test_shadows.py` and `test_primitives.py` check `False`/`True`/`1.0`/`None`/`"false"` → `TypeError`; integer constants are still accepted. |
| BLOCKER-02 (U-statistic `var_mean` = 0) | `var_mean = INFINITY` when there is no variance information (purity or shared overlap with S < 3; independent overlap with a 1-setting side). Between-block variance Σ(U_b−Ū)²/(K(K−1)) when a block is too small. Otherwise per-block Sen jackknife: purity 4(n−1)/(n(n−2)²)·Σ(h̄_s−U_b)²; shared overlap, drop one setting (ρ_i and σ_i together), (n−1)/(n(n−2)²)·Σ(d10_i+d01_i)²; independent overlap, the two-sample form. Blocks combine as ΣV_b/K². | `test_shadows.c` checks 26 brute-force identities to 1e-12, all from the public API: drop-one U values (purity S = 3..8; shared S = 3..7); per-block sub-data (S = 11, K = 3; S = 2K; shared S = 2K); single-setting kernels h(s,t) (independent 3 × 4; S = K). Carbon's reproducers: Bell S = 20, `mom_k` = 10 gives `var_mean` > 0; S = 2 gives an infinite CI; independent S = K gives > 0. |
| MEDIUM-01 | Collector and primitive evaluators refuse a non-finite *unused* theta (`E_NUMERIC`), so all backends agree. The collector scrubs a constant angle's slot to `param = -1, scale = 0`. Collect, est and prim-eval options need exactly `struct_size == sizeof`; `hyq_shadow_data_info` accepts `struct_size` 0 or exact. | C checks: unused NaN theta, NaN scale of a constant angle, larger `struct_size` refused, info with 0 / exact / wrong `struct_size`. |
| NON-BLOCKING-01 | `OwnedCircuit` subclasses `Handle` (`.closed`, `with`, Trap #38 borrows). `renyi2` returns +0.0 bits at purity 1. | Python: `with` lifecycle and `repr` after close. C and Python: `s2_bits == +0.0`, `signbit` clear. |

**Deviation, for the auditor:** for an independent overlap with a single-setting side I return an infinite CI instead of "omitting the 1-element side". That side's variance cannot be estimated, so this is the conservative choice.

**Re-strike gate runs (all `pass`, tree = `git archive 7ecbc87`).** Six records are stamped `39b026d`, which Neon pushed mid-run. `git diff 7ecbc87 39b026d` touches only r022a stage docs (`03_polemos`/`04_aufhebung` check and synthesis files, `CONTEXT.md`), so the tested code is `7ecbc87`.

| Host | Plain | Sanitizers | Python on an ASan libhyq |
|---|---|---|---|
| Air | C 30277/0 + 234/0 · Py 151/0 + 141/0 · links 0 broken (1041 files, 2119 links) · boundaries clean · qaoa/cal/draw regressions green | UBSan 30277/0 + 234/0 | n/a (Trap #23) |
| laptop-02 (Py 3.9.6) | green | ASan+UBSan 30277/0 + 234/0 | 151/0 · 141/0 · py_bindings 149/0 |
| laptop-01 (CUDA 12.4, RTX 3050 Ti) | green: test_gpu 29092/0; GPU shadow counts identical to CPU (6 method sets); primitives ≤ 3.24e-16; Py 157/0 + 146/0 | ASan+UBSan 30277/0 + 234/0 | 151/0 · 141/0 · py_bindings 149/0 |

Records: `20261225T101113Z-{local-rs1-plain-air, laptop-02-rs1-plain-laptop02, laptop-01-rs1-plain-cuda-laptop01}`, `20261225T102548Z-{local-rs1-ubsan-air, laptop-02-rs1-san-laptop02, laptop-01-rs1-san-laptop01}`, `20261225T102607Z-{laptop-02,laptop-01}-rs1-pyasan-*`.
