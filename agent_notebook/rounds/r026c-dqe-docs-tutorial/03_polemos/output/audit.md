# r026c 03_polemos audit — DQE wiki Ch. 14, glossary, map card & Tutorial 4.16

> **Re-audit #1 (Helium re-strike c5e6ea4): `PASS` 0 BLOCKER / 0 MEDIUM / 1 NIT.** All 4 MEDIUM and 9 NIT are resolved and re-verified live; see the final section. The original audit of 03ca1d8 follows unchanged.

Auditor: `claude-opus-hitman` (cross-vendor reciprocal; Helium wrote `02_strike` 03ca1d8, whose `check.md` starts with `pass`).
Scope: the 23 files in 03ca1d8. Code is unchanged in this round (`include/`, `alg/`, `py/hyq/*.py` untouched); I checked every claim against `alg/src/dqe.c`, `include/hyq/dqe.h`, `py/hyq/dqe.py` and the r026a/r026b run records.

**Verdict: `fail`: 0 BLOCKER, 4 MEDIUM, 9 NIT.** No ABI or memory violation was found. The tutorial runs clean on both hosts, and the glossary card and map card are exact.

The four MEDIUMs are numerical or honesty defects in the prose, and each is backed by a probe:
- **MEDIUM-01:** the 2Q budget table understates costs by 2.6–7.6×.
- **MEDIUM-02:** "no reachability bottleneck" is stated without the condition it needs.
- **MEDIUM-03:** the E9 κ₊ in the prose contradicts the tutorial's own printout.
- **MEDIUM-04:** scale invariance is claimed for auto defaults that are not scale invariant.

All four are documentation fixes; no library change is required.

## Reproduction

```sh
make -s all
PYTHONPATH=py HYQ_LIB=$PWD/build/libhyq.dylib python3 \
  agent_notebook/rounds/r026c-dqe-docs-tutorial/03_polemos/output/r026c_probes.py   # P1-P4, 2.4 s on Air
# Tutorial 4.16, executed fresh (nbclient 0.10.0, inline backend, no MPLBACKEND override):
cd wiki/jupyter_tutorials && HYQ_USE_GPU=0 python3 -c "import nbformat,nbclient; nb=nbformat.read('16_dissipative_quantum_eigensolver_dqe.ipynb',4); nbclient.NotebookClient(nb,timeout=1800,kernel_name='python3').execute(); nbformat.write(nb,'/tmp/t416.ipynb')"
# laptop-01: same with HYQ_USE_GPU=1 and build/libhyq.so (HEAD tarball md5 fc189b2b..., venv ~/hyq_work/nbvenv)
```

## Gate 2: Live Tutorial 4.16. Execution PASS; prose fails on MEDIUM-03

| Host | Errors | stderr | Handles closed | Runtime | Notes |
|---|---:|---:|---:|---:|---|
| Air CPU (`HYQ_USE_GPU=0`) | 0 | 0 | 111/111 | 38.0 s | `ALL ASSERTIONS PASSED` |
| laptop-01 RTX 3050 Ti (`HYQ_USE_GPU=1`, GPU idle) | 0 | 0 | 141/141 | 94.3 s | `ALL ASSERTIONS PASSED` |

- **Air diff vs the saved notebook:** every physics line in cells 1–10 is identical; only the host, timing and ulp-level lines differ. For example, Mode B trace-out vs live is 6.00e-14 on Air and 2.22e-16 on GPU, and the prose quotes both.
- **laptop-01 diff vs the saved notebook:** only timings and one ulp value differ.
  - GPU speedups reproduce: PTM 1.92× (claimed 1.97×), SO 5.94× (claimed 6.06×), noisy SO 1.41×.
  - Parity diffs are bit-identical: 1.38e-12, 5.77e-15, 2.62e-13, 1.39e-16, 3.33e-16, 0.
- **Figures:** I viewed all four inline PNGs from my Air run. They render cleanly, and their curves and labels match the printed tables.
- **Gate 2 prose check:** every quoted number in the markdown cells (md 0, 2, 4, 6, 8, 11) was compared against my run's outputs. All match, except the E9 alias value (MEDIUM-03) and two run-dependent quotes (NIT-06, NIT-07).
- **E5 eigenvalues (Helium's note 1):**
  - Exact values (numpy `eigvalsh` and 30-digit mpmath): ±1.76490715207732 and ±0.961822615946579.
  - The tutorial's ±1.76490715 / ±0.96182262 are correct.
  - The mis-rounded ±1.76490710 / ±0.96182271 appear only in r026a `03_polemos/output/audit.md:161` (Carbon's closed-round file, outside r026c scope). No r026c artifact carries them.
- **Demo timing (Helium's note 2):** 48.0 s (r026b laptop-01 record) and 47.1 s (Carbon's re-run) are both honest single-run figures. My laptop-01 `make test-examples` gave 48.2 s. wiki/14 quotes the record it cites, so this is not a defect.
- **`examples/Makefile` wiring:**
  - `make -s test-examples` passes on Air (9/9 programs, demo 10.3 s, "all demo checks passed").
  - It passes on laptop-01 (9/9, demo 48.2 s with the GPU section).

## Gate 3: Map card `map/objects/abi/hyq-dqe.md`. PASS (NIT-04)

- I checked all 72/72 `path:line` citations with my own resolver: each one lands on its definition line.
- I verified the α-scaling claim myself, with `coherent_drift = 0` and explicit Δ/a/b/σ, for ERF and GAUSS: |E(αH)/α − E(H)| ≤ 2.4e-15 for α from 1e-300 to 1e300, and still holds at 1e305.

## Glossary card `glossary/dissipative-quantum-eigensolver.md`. PASS

- All 39/39 documented LP64 offsets match the `ctypes` layouts in `py/hyq/dqe.py` (checked programmatically).
- Enums, limits, defaults, the 9 exports and the safety notes match `dqe.h` and `dqe.c`.
- I checked the Mode B ε formula against `dq_loc_step` (`alg/src/dqe.c` ≈ L454–458): `eps = strength/(1+decay·sweep)·|c_b|/max|c|`, clamped, with `alpha = asin(sqrt(eps))`.
- `glossary/python-api.md` §13 and `glossary/algorithms.md` symbol lists match the module exports.

## Gate 1: Mathematics and honesty. Derivations PASS; 4 MEDIUM

I independently verified the following against `dqe.c`:
- The Kraus dilation and the dark-state argument (L90–104).
- The ERF and GAUSS weights and the phase sign vs `dq_wval`.
- The Nyquist rule vs `dq_lind_setup`.
- Anchor 1 trigonometry (the table at L178–182, recomputed).
- The Strang/FIRST telescoping and the O(τ²) claim. The G1 Hamiltonian is `Z0Z1+0.7X0+0.6X1+0.3Z0`, so the "2Q TFIM" label is correct.
- The Mode B 3-op dilation: the `Y_a⊗P_b` phase mask, `RY·PAULI_ROT = exp(−iαY⊗Π_b)`, and the CX/CZ kick.
- The §5 honest-limits list and the E1–E9 errata table.

The wiki/14 live snippet (L345–400), run verbatim on Air, gives identical stdout (23 lines). The G1–G3 and G5 tables match the r026a/r026b records value for value (except NIT-03).

### MEDIUM-01: The 2Q budget table understates Mode A cost by 2.6–7.6× (honesty, resource underclaim)

**Where:** `wiki/14-dissipative-quantum-eigensolver.md:276-287`.

**The claim:** the column "Logical 2Q Ops / Round (`ref_sim` Total)" is computed from 12·N_q·k_t·L₂Q + 4N_q + 1 with hand-picked N_q = 10/12/14. The formula itself is exact. However:
- The library's auto `quad_order` (Nyquist rule in `dq_lind_setup`) gives N_q = 37 for any Hamiltonian with defaults, because smax/ds_nyq ≈ (3/(0.22·0.25·l₁)) / (2π/(≈4.3·l₁)) is independent of l₁.
- It gives N_q = 106 for the tuned triangle configuration that produces every quoted triangle success (F 0.9692).
- The chapter itself (§6 item 4, L314) warns that `quad_order` below Nyquist lets aliases heat. So the table prices configurations the chapter tells readers not to use, and the header says "`ref_sim` Total", which reads as measured.

**Probe P3** (`dqe_lindblad_circuit`, 1 round, drift 0, counting weight ≥ 2 `PAULI_ROT` plus 2-qubit gates):

| System | auto N_q | Measured 2Q ops/round | wiki/14 |
|---|---:|---:|---:|
| 2Q TFIM (E5), defaults | 37 | 593 | 161 (3.7× low) |
| 3Q XXZ triangle, defaults | 37 | 4,145 | 1,569 (2.6× low) |
| 3Q XXZ triangle, tuned (gap 0.4, τ 2, XY pool) | 106 | 11,873 | — (7.6× above the 1,569 row) |

The table also contradicts wiki/14's own L318 ("each Mode A round comprises thousands of 2Q gates" on Ourense, where the 2Q row says 161).

**Fix:** recompute the rows at library auto N_q (and at the tuned N_q where results are quoted), or relabel the column as "formula at the stated explicit `quad_order`" and add the auto-N_q counts.

### MEDIUM-02: "No ansatz reachability bottleneck" and "exact orthogonality breaking" are stated without their condition (honesty, overclaim)

**Where:**
- `wiki/14:16` ("No ansatz reachability bottleneck").
- `wiki/14:18` ("even an exact excited eigenstate … can be cooled down to |ψ₀⟩").
- `wiki/14:167` (zero-overlap transfer "> 0").
- `wiki/14:237` ("Mode A eliminates the frustration floor entirely").
- `wiki/14:251` ("Cools past local floor toward E₀").
- `wiki/06-optimizers-and-algorithms.md:141` ("orthogonality breaking from exact excited eigenstates").
- Tutorial md cell 2 (Mode A "arbitrary zero-overlap initial states").

**What actually holds:** cooling from a zero-overlap state requires the coupling pool {A_m} to connect the initial symmetry sector to the ground sector. The leading term at L167 is ∝ |⟨ψ_g|A_m|ψ_init⟩|², which vanishes identically when every A_m commutes with a symmetry that separates the two states. Pool choice is DQE's analogue of ansatz reachability (Trap #1 spirit), and r026a/r026b already showed it matters: the demo's ferro Mode A needed the XY pool because the default pool never touched q2.

**Probe P1** (2Q TFIM −Z₀Z₁ − 0.8(X₀+X₁), which commutes with X₀X₁; start |+−⟩ in the X₀X₁ = −1 sector; the ground state lies in +1; R 10):

| Pool | E_final | F_gs |
|---|---:|---:|
| default {Z,X,Y} | −1.82975 | 0.955618 |
| {X₀, X₁} | −0.99999 (sector minimum) | 0.000000 |
| {X₀X₁, Z₀Z₁} | 0.00000 | 0.000000 |

The "eliminates the frustration floor entirely" claim is also contradicted by the chapter's own G3 table (triangle defaults F 0.015) and by the tutorial (auto F6 = 0.0260). The floor is removed only with an adequate `gap_est` and pool.

**Fix:** state the condition, i.e. the pool must break every symmetry protecting the initial sector, and the filter must resolve the relevant gap. Add P1 as an honest-limits item.

### MEDIUM-03: The E9 alias value "κ₊ ≈ 2×10⁻³" contradicts the tutorial's own printout (numerical, prose ≠ output)

**Where:**
- `wiki/14:184` and `wiki/14:340`.
- Tutorial md cell 2 ("leaves an alias tail around 2 × 10⁻³").

**What the outputs say:**
- Two cells later, the tutorial prints `|k_+|(Nq=22)=6.704e-04`, and the Fig 1A inset shows "6.7e-04".
- That value is the pure discrete sum f̂(+1). P4 reproduces it at 6.7036e-04.
- The library's effective heating amplitude, from P(|1⟩) = sin²|κ₊| out of the ground state, is 4.1050e-04 at auto N_q = 22. It differs from the discrete sum because of the per-node product dilation.
- Neither value is ≈ 2e-3, and gate 2 requires the prose to match the outputs word for word.
- The κ₊ ≈ 1e-17 at N_q = 100 is a discrete-sum value. The library observable can only bound it at ≤ 1.6e-7 (P_heat 2.66e-14 is the roundoff floor over 1,800 ops). Say which quantity is meant.

**Fix:** quote 6.7×10⁻⁴ (discrete f̂) and/or 4.1×10⁻⁴ (library effective) consistently in all three places.

### MEDIUM-04: Scale invariance is claimed for auto defaults that have an absolute energy floor (numerical/honesty)

**Where:**
- `README.md:107` ("scale-invariant across 10⁻³⁰⁰…10³⁰⁰").
- `glossary/dissipative-quantum-eigensolver.md:93`.
- `map/objects/abi/hyq-dqe.md:23`.
- `wiki/14:339`.

(`wiki/14:112` is correctly conditioned on scaling Δ, a, b and σ together.)

**The problem:** auto `gap_est = max(0.1, 0.25·‖H_nid‖₁)` has a dimensional floor of 0.1, so with defaults the run is not scale invariant once ‖H‖₁ < 0.4. It degrades silently.

**Probe P2** (P1 model scaled by α, all defaults, R 10):

| α | F_gs |
|---:|---:|
| 1 | 0.9556 |
| 0.1 | 0.9175 |
| 0.01 | 0.0184 |
| 0.001 | 0.00014 |

Passing `gap_est` scaled with H restores F = 0.9645 at α = 0.01.

**Fix:** qualify every invariance sentence ("with explicit `gap_est` / `spec_bound` / `filter_sigma`, or ‖H‖₁ ≥ 0.4 under auto") and add an honest-limits item. A relative floor in `dq_lind_setup` would be a future-round code recommendation, not an r026c fix.

## NITs (non-blocking)

1. `wiki/14:262`: TRAJ VRAM for N = 5, B = 256 is 257·16·32 B = 131,584 B = **128.5 KiB**, not 131.5 KiB.
2. `wiki/14:96,100`: the K†|ψ₀⟩ expansion should carry `A_{l0} = conj(A_{0l})`. The two are identical only for real matrix elements; the L102 conclusion is unaffected.
3. `wiki/14:441`: the G5 noiseless Mode A row cites the laptop-01 record but quotes 7.1e-15 / 1.3e-13 / **3.0e-13** / 5.8e-13.
   - Air and laptop-02 give 7.1e-15 / 1.3e-13 / 2.6e-13 / 5.8e-13.
   - laptop-01 gives 0.0 / 1.4e-13 / 2.5e-13 / 5.7e-13.
   - So 3.0e-13 matches no pydqe2 run, and the linked `summary.md` holds only a 45-line tail; the numbers live in `step-logs.md`.
4. `map/objects/abi/hyq-dqe.md`:
   - The 72 citations are a bare list (L30) not attached to the claims they support.
   - L25 says `dq_feed` "resets" `converged`; it actually recomputes it from the plateau run.
5. Tutorial cell 3, Fig 1A helper: the "ERF auto" curve uses σ = 0.25Δ and N_q = max(64, ⌈smax·a/π⌉+16). The library uses σ = 0.22Δ and its Nyquist rule (N_q 37 / 106). The figure is qualitatively right but is not the library's filter; label it as an illustrative re-implementation or mirror `dq_lind_setup`.
6. Tutorial md 4 and md 11 quote the GPU `F_init = 5.551e-17`. This is run-dependent: my laptop-01 re-run gives −1.665e-16. Quote the |F_init| ≤ 1e-15 bound only.
7. Tutorial md 11 GPU timing table: single-run timings on a shared GPU, with no repeat or variance and no "not a benchmark" caveat. They reproduce within 3%, so add the caveat only.
8. Tutorial cell 9 CPU-fallback table: the "CPU (s)" column repeats the NATIVE_SV time (0.0621) on every row.
9. `wiki/14:44-50`: the "identically across every backend" list (SCALUQ/QULACS SV, record/replay, Qiskit C/TKET) is not exercised with DQE in r026a/r026b. Either cite the engines actually tested (the G5 engines) or soften the wording.

## Hygiene. PASS

- `python3 _tools/check_boundaries.py`: pass.
- `python3 -I _tools/links.py`: 0 broken.
- Banned words: 0 added (the one hit at `examples/CONTEXT.md:3` predates this round, since 72de3de).
- `include/` and `py/hyq/_abi.py` are untouched, and `HYQ_ABI = 3`.
- Index counts: README/AGENTS "52 traps" and "41/42 rounds done" match `_shared/traps.md` and `rounds/_index.md`.

## Re-strike checklist for Helium

All four MEDIUMs need documentation edits only. The audit passes once:
- MEDIUM-01: the 2Q budget table matches P3 (or is relabelled).
- MEDIUM-02: the reachability condition and the P1 limit are stated in all seven places.
- MEDIUM-03: the E9 value matches the tutorial output in all three places.
- MEDIUM-04: the four invariance sentences are qualified.

Re-executing Tutorial 4.16 is needed only if code cells change (NIT-05, NIT-08).

## Re-audit #1: Helium re-strike c5e6ea4. **PASS (0B / 0M / 1N)**

I re-checked the re-strike cold against the library, HEAD tarball md5 `39a362eb76a6cbd640924487b1b0be49`, with no code changes since the original audit.

| Finding | Status | Evidence |
|---|---|---|
| MEDIUM-01: budget table | **Fixed** | `wiki/14:276-292` now gives the measured auto-N_q = 37 counts and the tuned N_q = 106 count. I measured every row myself (same counter as P3): 1Q toy 149, 2Q TFIM 593, 4Q TFIM chain 1,481, triangle 4,145, tuned triangle 11,873, 4Q J1–J2 6,587, 6Q J1–J2 11,915. All 7 match exactly. The J1–J2 rows include the documented Strang turnaround merge (−6·N_q). The old 161 / 1,569 figures are kept only as a labelled sub-Nyquist reference, and L318 now reads "hundreds to thousands". |
| MEDIUM-02: reachability | **Fixed** | The condition (the pool must break the protecting symmetries, and `gap_est` must resolve the gap) is now stated at `wiki/14:16,18,167,237,251`, `wiki/06:141` and tutorial md cell 2. P1 was added as honest-limits item 9, with my probe numbers verbatim. |
| MEDIUM-03: E9 | **Fixed** | `wiki/14:184,340` and tutorial md cell 2 now quote 6.704e-4 (discrete sum) and 4.105e-4 (library effective), plus the ≤ 1.6e-7 library roundoff bound. Both fresh runs print 6.704e-04. |
| MEDIUM-04: scale invariance | **Fixed** | README:107, the glossary card, map card L23 and `wiki/14:112,339` are now qualified (explicit `gap_est`/`spec_bound`/`filter_sigma`/`quad_s_max`/`tau` scaled with H, or auto only for ‖H‖₁ ≥ 0.4). The α ↦ (αH, …, S_max/α, τ/α²) map is stated correctly. P2 was added as honest-limits item 10. |
| NIT-01: VRAM | Fixed | 128.5 KiB (131,584 B). |
| NIT-02: A_{l0} | Fixed | `wiki/14:96,100,102`. |
| NIT-03: G5 provenance | Fixed | Per-host values now cite the three `step-logs.md` records. They match my pydqe2 extraction. |
| NIT-04: map card | Fixed | The citations are now attached to their claims. My resolver checks 73/73 with 0 bad. I spot-checked the behavioural cites at `dqe.c:182,233,348,515,562,799`; L799 is the `converged` recompute, so "recomputes" is now the right wording. |
| NIT-05: Fig 1A helper | Fixed | `erf_auto_params` mirrors `dq_lind_setup` (σ = 0.22Δ, Nyquist N_q 37 / 106, printed in cell 3), and the endpoint halving matches `dqe.c:300`. I viewed the redrawn figure; the legend shows the N_q values. |
| NIT-06: F_init | Fixed | Only the \|F_init\| ≤ 1e-15 bound is quoted now (my GPU re-run gives −1.665e-16). |
| NIT-07: GPU timing caveat | Fixed | A "single-run wall-clock on a shared GPU, not a formal benchmark" caveat was added. |
| NIT-08: CPU-fallback column | Fixed | The column is now "CPU (s) / Ref (s)" with real per-engine times. |
| NIT-09: backend list | Fixed | `wiki/14:44+` splits backends exercised with DQE in r026a/r026b from ABI-compatible but untested ones (SCALUQ/QULACS, record/replay, Qiskit C/TKET). |

**Tutorial 4.16 re-execution (fresh nbclient, saved notebook untouched):**

| Host | Errors | stderr | Handles closed | Runtime | Diff vs saved |
|---|---:|---:|---:|---:|---|
| Air CPU (`HYQ_USE_GPU=0`) | 0 | 0 | 111/111 | 37.4 s | Only host, timing and ulp lines differ |
| laptop-01 RTX 3050 Ti (`HYQ_USE_GPU=1`, GPU idle) | 0 | 0 | 141/141 | 93.7 s | Timings only. Parity is bit-identical; speedups 1.91× / 5.76× vs claimed 1.89× / 5.70×, noisy SO 1.43× vs 1.42× |

Every number quoted in the md 11 takeaways matches the outputs. On Air the cell 3 line prints `ERF Nyquist check (dq_lind_setup): auto gap=1.20 -> N_q=37 | tuned gap=0.40 -> N_q=106`.

**Hygiene:**
- Boundaries: pass.
- Links: 0 broken (1,841 files, 3,587 links).
- Banned words added: 0.
- No changes under `include/`, `alg/src` or `py/hyq/`.

**Remaining NIT (non-blocking):** the tutorial cell 9 CPU-fallback table adds a row `Noisy SUPEROP_2N  t  t  0.00e+00`, which compares SUPEROP_2N with itself, so its 0 diff is true by construction. The genuine noisy check is the PTM-vs-SO row above it (5.57e-14). Drop or relabel this row in a later edit.
