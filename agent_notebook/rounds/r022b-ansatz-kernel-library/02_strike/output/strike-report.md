# r022b strike report: ansatz, feature-map and extended-kernel library

- **Strike agent:** claude-opus-hitman · **Polemos:** carbon (I never audit this stage myself)
- **Commits:** `a1eca57` (code and tests) · `f3c14d4` (gcc 11 `-Werror=int-in-bool-context` fix in one `malloc` size expression; same value). Every passing gate record is on `f3c14d4`.
- **Frozen ABI:** zero edits to `include/hyq/{core,device,opt,compile,sim,alg,cal,qaoa,gpu}.h` and `py/hyq/_abi.py`; `HYQ_ABI` stays `3`. One additive function in the r022a header `primitives.h` (deviation D1).
- **Verdict:** every brief §4 kill gate is green; host results in §2. See [check.md](check.md).

## 1. Deliverables

| File | What it is |
|---|---|
| [include/hyq/ansatz.h](../../../../../include/hyq/ansatz.h) | Additive C99 header; includes only `core.h`, `alg.h`, `shadows.h`, `primitives.h`. Every builder returns a `hyq_owned_circuit` with a content-hashed id. |
| [alg/src/ansatz.c](../../../../../alg/src/ansatz.c) | HEA (4 rotation kinds; CX/CZ/ECR; LINEAR/RING/BRICK/FULL/CUSTOM); Trap #1 RY-CZ; NP fabrics (qubit Givens; spin-adapted QNP); UCCSD; 5 feature maps + bilinear expander; Möttönen prep; Trotter; QAOA ansatz. JW strings are formed by multiplying (X ∓ iY)/2 · Z_{<m} factors in C (Pauli product rule; checks that c_P is real and that the strings commute), with no sign tables. |
| [alg/src/qkernel_ext.c](../../../../../alg/src/qkernel_ext.c) · [alg/src/qk_internal.h](../../../../../alg/src/qk_internal.h) | `hyq_qkernel_ext_new`: 6 kernel modes; GRAM_ONLY / KRR / SVM / HELSTROM tasks. Reuses the hardened r009 PSD / ridge / SMO through three alg-internal wrappers. |
| [alg/src/vqls.c](../../../../../alg/src/vqls.c) | `hyq_vqls_ansatz_new` (declared in `ansatz.h`): `hyq_vqls_new` became `vq_new(A, b, opts, custom)`. The built-in RY-CZ path is unchanged (`test_vqls` 4778/0). |
| [alg/tests/test_ansatz.c](../../../../../alg/tests/test_ansatz.c) | C kill gates, 1171 checks. Oracles are written from the header formulas, never from `ansatz.c`: a statevector, a JW occupation-basis fermion algebra, and Taylor-series exp(tA)ψ. |
| [py/hyq/ansatz.py](../../../../../py/hyq/ansatz.py) · [py/tests/test_ansatz.py](../../../../../py/tests/test_ansatz.py) | stdlib ctypes wrappers, re-exported from `hyq` (`hea`, `ry_cz`, `np_fabric`, `uccsd`, `FeatureMap`, `QKernelExt`, `prep_*`, `trotter_circuit`, `qaoa_ansatz`, `VQLSAnsatz`). Import-time check: C `struct_size` == `ctypes.sizeof` for all 5 option structs. Python gates: 52 checks on CPU, plus GPU parity. |
| `Makefile`, `alg/Makefile`, `CMakeLists.txt`, `alg/CMakeLists.txt` | `make test-ansatz` (C, then Python); alg `test-ansatz{,-asan,-ubsan}`; header-check stamp; CMake sources + `alg_ansatz_kill_gate`. |

## 2. Gate results

| Host | Plain | Sanitizers | Python | GPU |
|---|---|---|---|---|
| Air (Apple clang 15, Py 3.12) | `make clean all test test-py check-icm test-ansatz` + regressions (`test-shadows`, `test-primitives`, alg `test-qkernel` 213/0, `test-vqls` 4778/0, `test-qaoa`): green. `links.py` **0 broken** (1067 files, 2144 links); `check_boundaries.py` pass. | UBSan C 1171/0 (no ASan on Air, Trap #23) | ansatz 52/0 | n/a |
| laptop-02 (Apple clang 21, **Py 3.9.6**) | same suite: green | ASan+UBSan and UBSan C 1171/0 + ASan `test_qkernel` 213/0 + `test_vqls` 4778/0 | 52/0; **on an ASan libhyq** (uv Py 3.12, non-SIP): ansatz 52/0 · shadows 151/0 · primitives 141/0 · py_bindings 149/0 | n/a |
| laptop-01 (gcc 11.4, Py 3.10, CUDA 12.4, RTX 3050 Ti) | same suite + `test-gpu` 29092/0: green | ASan+UBSan and UBSan C 1171/0 + ASan qkernel 213/0 + vqls 4778/0 | 56/0 (incl. GPU); **on an ASan libhyq**: 52/0 · 151/0 · 141/0 · 149/0 | GpuNoiselessSim (NATIVE_SV, SUPEROP_2N) kernels == CPU, worst 4.72e-16; PQK_SHADOW Gram bitwise identical; GpuNoisySim normalized destructive SWAP 2.2e-16 |
| laptop-01 CMake | `ctest -R 'alg_(ansatz|shadows|primitives)'`: 3/3 passed (cmake 4.5.1 venv) | | | |

The first fleet pass on `a1eca57` failed on laptop-01 only. gcc 11 flags `s->N * fdim ? … : 1` with `-Werror=int-in-bool-context`; clang does not warn. `f3c14d4` fixes it and all 9 runs were repeated there. The 4 failing `a1eca57` laptop-01 records are kept as history.

## 3. Kill gates: brief §4 against measurements (Air, `a1eca57`; identical on every host)

| # | Gate | Measured |
|---|---|---|
| 1 | HEA / RY-CZ counts + Trap #1 note | HEA `nparams = (L + final)·n·arity` for 4 kinds × L 1..3 × final 0/1 × n 1/3/5. HEA states vs oracle (3 rotation kinds × 5 topologies × CX/CZ): worst 2.2e-16. RY-CZ default bonds 0/1/4/9/18 for n = 1..5 (VQLS layout); states 2.8e-16. Trap #1 documented in the header preamble and in `hyq_ansatz_ry_cz_new`. |
| 1 | Givens conserves N | 45 random (n 2..6, L 1..3, random init) runs: leak ≤ 7.8e-17. Each single-parameter gate equals the documented exp(−i(θ/4)(XY − YX)) exactly. |
| 1 | QNP conserves (Nα, Nβ, S²) | 36 runs (n 4/6/8; inits incl. singlet, high-spin, open-shell and occupied interior spatial modes 0x0C / 0x3C / 0x24; L 1/3): sector leak < 1e-13; \|Δ⟨S²⟩\| ≤ 1.0e-15; S² eigenstates stay eigenstates (residual ≤ 4.4e-15). Each pair-exchange / hopping gate equals the fermionic exp(½θ(T − T†)) from the JW algebra (18 checks, ≤ 6.7e-16). |
| 2 | UCCSD nparams | (4,1,1), (6,1,1), (6,2,1), (8,2,2) × INTERLEAVED/BLOCKED × SPIN_CONSERVING/SINGLET (SINGLET with Oa ≠ Ob refused): every count equals the formula. |
| 2 | UCCSD vs expm | Every single parameter alone is checked, in all 14 valid (size, order, variant) combinations, against exp(θ(T_e − T_e†)) on the reference built in the test's own fermion algebra: < 1e-13. This covers signs, orderings and JW strings per excitation. Full Trotter limit at n_modes 4 and 6, both variants: order-1 error halves per doubling of r (e.g. 4.85e-2 → 6.02e-3 over r = 2..16); order-2 error quarters (8.25e-4 → 2.06e-4 → 5.15e-5 → 1.29e-5), i.e. O(1/r²). |
| 2 | (Nα, Nβ) conserved | Random θ, all 14 combinations: leak < 1e-13. Singlet ⟨S²⟩ → 0 with r (order 2: 3.7e-4 → 5.4e-12 at (6,1,1)). |
| 3 | 5 feature maps + expander | 51 builds (ANGLE RX/RY/RZ; REUPLOAD fixed/trainable × weights; ZZ, IQP, PAULI incl. `"X,YZ"` and `"Y, XX ,ZY"`; FULL/LINEAR/RING): worst 8.9e-16 vs oracle. Expander pair features exact (`==`). |
| 3 | 6 kernel modes vs exact Gram | ZZ map, N = 5: ADJOINT, DESTRUCTIVE_SWAP (± normalize), SWAP_TEST, PQK_EXACT ≤ 1.8e-15; ADJOINT `fidelity_copies` = 3 → F³; ADJOINT on the 11-qubit EXACT_STATE path 7.8e-18; ADJOINT COUNTS within 5σ. HELSTROM decision values (n_c 1, 2) ≤ 4.6e-15. KRR predictions = K_tm(K + λI)⁻¹y to 1.7e-16. |
| 3 | DESTRUCTIVE_SWAP normalize under noise | ibmq-ourense SUPEROP_2N with CLIP_AER: K_ii = 1.0 exactly. Normalized K_ij equals raw K_ij / √(P_i P_j) to < 1e-12, with purities P_i < 1 measured independently through r022a `eval_destructive_swap`. |
| 3 | PQK_SHADOW → PQK_EXACT | Max \|K − K_exact\| with S = 200 → 6400: rdm 1, 0.158 → 0.0118; rdm 2, 0.209 → 0.0217 (√32 ≈ 5.7× expected; 13× and 9.6× measured). |
| 4 | prep_amplitudes | n = 1..5, real and complex, random / sparse / single-phased-basis targets: \|1 − F\| ≤ 3.3e-15 and amplitude error < 1e-12. |
| 4 | Trotter O(dt²) | 3Q non-commuting H with a skipped identity term: order 2 errors 5.20e-3 → 1.29e-3 → 3.21e-4 → 8.02e-5 (ratio 4.0); order 1 ratio 2.0; a commuting H in one step is exact (3.1e-16). |
| 4 | Warm-start QAOA | γ = β = 0: P(q = 1) = c*_q to 1.0e-15. X-mixer p = 2 state vs oracle 1.9e-16; XY ring conserves Hamming weight. |
| 4 | VQLS on a custom HEA | 3Q (8 × 8) system, HEA RY + CX, 3 layers + final: relative residual 7.5e-10 (Python: < 1e-6). Refused: RZ, a 4Q ansatz, a parameter used twice, scale 2, an unused parameter. |
| 5 | Fleet / sanitizers / firewall / links | §2: 9/9 runs pass on `f3c14d4` across 3 hosts + CUDA; ASan/UBSan clean; `check_boundaries.py` pass (zero banned words); `links.py` 0 broken. |

## 4. Deviations and design decisions (for the auditor)

- **D1 `hyq_owned_circuit_new` added to `primitives.h`** (additive): deep-copies, scrubs and content-hashes a caller circuit. Every r022b builder emits into a growable op list and finishes through it, so ids and scrubbing follow one rule.
- **D2 r009 reuse:** three one-line alg-internal wrappers (`hyq__qk_psd/ridge/smo`, declared in `alg/src/qk_internal.h`, not in any public header) were appended to `qkernel.c`. The static originals are untouched (`test_qkernel` 213/0).
- **D3 SINGLET t2_2 is Trotter-split within a parameter.** A t2_2 parameter owns up to 4 spin combinations whose strings do not commute (e.g. α0β0 → α1β2 vs → β1α2), so exp(θG_k) is not one product of PAULI_ROTs. The header now says so; the test checks that exact product per parameter and the Trotter limit globally. Spin-conserving parameters and SINGLET t1 / t2_1 are exact per parameter.
- **D4 UCCSD additions:** `trotter_order` field (1 | 2). `hf_override` must lie in the declared (Nα, Nβ) sector. A reference with no excitation gives a valid 0-parameter circuit.
- **D5 REUPLOAD trainable semantics:** affine `hyq_angle` cannot multiply a trainable weight by a data value. Data weights are therefore fixed multipliers (`weights`), and `trainable = 1` adds an RY offset + RZ per qubit and layer (params d + 2(l·n + q) + {0, 1}).
- **D6 IQP singles** are RZ(2x_q) (the brief fixes only the pair angle 2x_j x_k); PAULI maps use exp(−i x P) singles and exp(−i(π − x_j)(π − x_k) PQ) pairs.
- **D7 Kernel diagonal convention:** K_ii = 1 is set, not measured, in modes 1–5, except DESTRUCTIVE_SWAP with `normalize_diagonal` (purities measured, then K_ii = 1). Stated in the header.
- **D8 QAOA ansatz signature:** an options struct with `struct_size` (`depth_p`, `mixer_kind`, `pairs`, `warm_c_star`, plus `init_bitstring` for the XY mixers) instead of the brief's positional list. Theta = (γ…, β…) as in `qaoa.h`.
- **D9 RY-CZ:** `nbonds = 0` selects the default (as the brief says); negative is refused.
- **D10 HEA CUSTOM** needs ≥ 1 pair.
- **D11 ADJOINT EXACT_STATE limits:** n > 10 with shots = 0 requires n ≤ 26 and N·2ⁿ ≤ 1.07e9 doubles.
- **D12 PQK_SHADOW:** content-hashed basis tails (Trap #35/#49); rdm_order 2 uses all n(n−1)/2 pairs (32 doubles per pair, Frobenius distance).
- **D13** `hyq_qkernel_ext_new` and `hyq_vqls_ansatz_new` deep-copy their inputs; nothing is borrowed after the call.

## 5. NOT tested

- Real QPU execution (no QPU in this round).
- HEA with U3 rotations and the ECR entangler: parameter counts and content ids only, no state oracle.
- `mom_k` > 1 in PQK_SHADOW; SVM through `qkernel_ext` beyond a smoke check (labels ±1, error rate in [0, 1]).
- prep_amplitudes above 5 qubits (the API allows 16); Trotter above 3 qubits; UCCSD above 8 modes.
- Noisy runs of modes other than DESTRUCTIVE_SWAP.

## 6. Observations for other owners (not changed by me)

- Pre-existing r005: the full CMake build on laptop-01 still stops at `alg/tests/test_vqls.c:347` (`-Werror=maybe-uninitialized`, gcc 11.4), so the CMake gate builds only the r022b/r022a targets.

## 7. Run records

Passing, `f3c14d4`:
- `20261225T103321Z-local-r2-plain-air`
- `20261225T103528Z-local-r2-ubsan-air`
- `20261225T103321Z-laptop-02-r2-plain-laptop02`
- `20261225T103528Z-laptop-02-r2-san-laptop02`
- `20261225T103634Z-laptop-02-r2-pyasan-laptop02`
- `20261225T103321Z-laptop-01-r2-plain-cuda-laptop01`
- `20261225T103528Z-laptop-01-r2-san-laptop01`
- `20261225T103634Z-laptop-01-r2-pyasan-laptop01`
- `20261225T103928Z-laptop-01-r2-cmake-targets-laptop01`

History, `a1eca57`:
- Passing: `20261225T102954Z-{local-plain-air, laptop-02-plain-laptop02}`, `20261225T103035Z-{local-ubsan-air, laptop-02-san-laptop02}`, `20261225T103103Z-laptop-02-pyasan-laptop02`.
- Failing, the gcc warning above: `20261225T102954Z-laptop-01-plain-cuda-laptop01`, `20261225T103035Z-laptop-01-san-laptop01`, `20261225T103103Z-laptop-01-pyasan-laptop01`, `20261225T103135Z-laptop-01-cmake-targets-laptop01`.

Gate scripts: `r022b_gates.sh` (modes plain | san | ubsan | cmake) and `r022b_pyasan.sh`, which builds an ASan libhyq in a separate `git archive` tree. Each host ran from `git archive HEAD`.
