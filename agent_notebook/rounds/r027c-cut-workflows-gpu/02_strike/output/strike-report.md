# r027c strike report: four 8Q multi-cut and forging workflows, noisy Ourense, and RTX 3050 Ti parity

Strike agent: `claude-opus-hitman`. Base: r027a v2 (`619c345`, closed `done`) and r027b (`3acce0f` plus re-strike 1, uncommitted at the time of these runs; section 6).

Writable scope, from `01_brief`:
- `examples/cut_forge_workflows.py` (new, 887 lines, stdlib only)
- `examples/Makefile` (added to `PYS`, so `make test-examples` runs it)
- `examples/CONTEXT.md` (one catalog line)

Nothing under `include/ alg/ core/ compile/ sim/ cal/ opt/ py/ wiki/` was touched by this round. p027 §6.1 also names `py/tests/test_cut_gpu.py`, but the brief freezes `py/`, so the G7 parity lives in the example's section G. `examples/README.md` is not in the writable list and was not updated.

## 1. Gate results (Air, Apple clang; laptop-02 and laptop-01 match, section 5)

| Gate | Target | Measured |
|---|---|---|
| **W1 census** | 185 = 1 + 28 + 28 + 128 | 185 = 1 + 28 + 28 + 128 (`cut_ffsim.blocked_jw_from_fermion_tensors`) |
| W1 reference energies | E_RHF −74.96292721, E_FCI −74.99542977 | −74.96292721 (uncut 8Q), −74.99542977 (36 × 36 sector Jacobi) |
| **W1 Track (a) G3.2** | \|E_forged(θ*) − E_exact(θ*)\| ≤ 1e-8; report the FCI gap | 0.0 against an independent 8Q mirror (h_nm from superposition circuits on the uncut 8Q register). **1.3090 mHa** above FCI (k = 3; dense optimum −74.99412077, as in p027). k = 1 (optimized separately) = E_RHF to 1e-7. |
| W1 Track (a) pictures | Schrödinger = Heisenberg = product ≤ 1e-12 | 3.0e-13 / 0.0 |
| **W1 Track (b) 4Q+4Q** | k_cuts 2, T² 16, 20 deduplicated sub-circuits, cut = uncut ≤ 1e-12 | (2, 16, 20, 5Q). At forging's (λ*, θ*): \|cut − forged\| 3.7e-13. CutVQE (6 COBYLA starts, `MuxBackend` 2 × 5Q): **1.3090 mHa**. HOMOTOPY block VQE from a random start, 20 sweeps: 18.84 mHa. \|cut − 8Q\| ≤ 2.7e-13 at 5 points. |
| W1 Track (b) 4 × 2Q | k_cuts 3, T² 64, 26 deduplicated, width 3Q | (3, 64, 26, 3Q) over `MuxBackend` 4 × 3Q. \|cut − 8Q\| 1.1e-13. Energy: see disclosure 2. |
| **W2 VQLS** | fidelity ≥ 0.97, > 5× random control, cut = uncut ≤ 1e-12 | Fidelity **0.977535**. Equal-budget random control (768 draws, the same number of (num, den) evaluations): best-cost draw 0.1919 (5.1×), median 0.0004. \|cut − uncut 8Q\| 2.0e-15 for num and den. Cost against an independent stdlib statevector: 8.3e-15. Plan (3, 64, 26, 3Q). 4Q+4Q companion (1, 4, 6, 5Q) gives the same cost to 1.1e-14. |
| **W3 RT-QK** | M = 4 removes ≥ 45% of the error, 0 variational parameters, cut = uncut ≤ 1e-12 | E0 −7.448788 (Lanczos), E_ref −7.001416. M = 2/3/4: −7.186132 / −7.197681 / **−7.217007**, removing 41.3 / 43.9 / **48.2 %** of the error, all ≥ E0. Lag-3 plan: 6 cut RZZs, max width 4Q. \|cut − uncut 8Q\| 2.4e-14. See disclosure 1. |
| **W4 QAOA** | ratio ≥ 0.89 (p = 1) and ≥ 0.94 (p = 2), cut = uncut ≤ 1e-12 | Exact Max-Cut 6.2 (brute force). p = 1: ⟨H_C⟩ −5.572792, **ratio 0.8988**, plan (2, 16, 16, 4Q). p = 2: −5.846103, **ratio 0.9429**, plan (4, 256, 156, 4Q). Both equal the p027 figures to 6 digits. \|cut − 8Q\| ≤ 8.9e-15. 4 × 2Q chain over `MuxBackend` 4 × 3Q: (3, 64, 26, 3Q), ratio 0.8225, \|cut − 8Q\| 3.6e-15. |
| **G6 noisy Ourense** | runs through `SUPEROP_2N` + `ReadoutFix(4)` (Track a) / `ReadoutFix(5)` (Track b) | W4 p = 1 cut ⟨H_C⟩ (4Q): noiseless −5.57279, noisy −5.39495, readout-free −5.49027, ReadoutFix(4) at 20000 shots −5.49293 ± 0.0045 (0.59σ from readout-free). W1 4+4 cut ⟨H⟩ (5Q): noisy −73.86403, readout-free −73.92704, ReadoutFix(5) −74.27851 ± 0.4513 (0.78σ). W1 forged (4Q): noisy −74.15270, readout-free −74.20859, readout-free + ZNE(1,3,5) −74.76031 (moves toward noiseless −74.99412). W4 + ZNE −5.46710. Two noisy devices behind `MuxBackend` equal one device bit for bit. |
| **G7 CUDA parity** | ≤ 1e-11 deterministic, TRAJECTORIES within 4σ, memcheck clean | 12 quantities from all four workflows (forged E, both W1 cut values, W2 ⟨A²⟩ and ⟨b\|A\|ψ⟩, 5 W3 Gram elements at M = 4, W4 p = 1 and 2). Noiseless NATIVE_SV / PTM_PAULI / SUPEROP_2N: 1.4e-14 / 1.4e-14 / 4.3e-14. Ourense PTM_PAULI / SUPEROP_2N: 1.4e-14 / 1.4e-14. TRAJECTORIES (4000 shots per group, independent CPU and GPU seeds, 5 shot quantities): max 1.69σ. **`compute-sanitizer --tool memcheck --leak-check full`: 0 errors, 0 bytes leaked.** |
| G8 hygiene | banned words, boundaries, links | 0 banned words in the example; `check_boundaries.py` clean; `links.py` 0 broken. |

## 2. Disclosures and deviations from p027 §5

1. **W3 uses the exact two-sided Gram, not the Toeplitz shortcut.** p027 builds S_d = ⟨ref|U^d|ref⟩ and H_d = ⟨ref|H U^d|ref⟩ with T_a = 1. That is exact for S, because U is unitary, but not for H: the Trotter step does not commute with H.
   - Measured on the same circuits, the Toeplitz H gives −7.719420 at M = 4, below E0 = −7.448788. It is not variational.
   - The example reports the exact H_ij = ⟨ψ_i|H|ψ_j⟩, with both sides cut through CTRL_BOTH. T_a·T_b reaches 4096 at M = 4, so `max_cut_terms = 4096`; width stays 4Q.
   - It prints the Toeplitz value as a contrast. The exact energies (−7.186132 / −7.197681 / −7.217007) are close to, but not equal to, p027's (−7.183306 / −7.196388 / −7.212246), whose construction I could not reproduce.
2. **W1 Track (b) circuits.**
   - *4Q+4Q.* The circuit is the forged Schmidt state itself: label prep in sector A, then two CX gates copy the 2-bit label across the cut (the only cut gates), local decode, then U ⊗ U. Tracks (a) and (b) are therefore compared on one state: the cut energy equals the forged one to 3.7e-13, and an independent CutVQE reaches the same 1.3090 mHa.
   - *Block VQE.* The Murris HOMOTOPY block VQE from a random start reaches only 18.84 mHa in 20 sweeps. Reported as measured.
   - *Generic 4 × 2Q arm.* This is a RY–CZ circuit with 3 bridge CZs. The determinant is a stationary point of that number-breaking ansatz, and the block VQE ends 0.80 mHa above RHF. It is reported as a routing and exact-reconstruction demonstration, not an energy result.
   - *Number-conserving alternatives.* I also tried one (hop layers with cut RZZ correlators). It gained under 0.1 mHa and is not in the example.
3. **W2.**
   - *Fidelity.* 0.9775, against p027's 0.981854. The ansatz is the p027 staggered RY–CZ (32 parameters). The optimizer is an exact coordinate descent (the numerator and denominator are each sinusoidal in one angle, so 3 cut evaluations per coordinate fix the 1-D ratio), run for 8 sweeps.
   - *Random control.* The Trap #2 control is stricter than a median: the best-cost draw of 768 random draws at equal budget (5.1×). The median is also reported.
   - *Not done.* The forged LCU VQLS companion row of p027 §5.2 is not implemented. Only the 4Q+4Q cut companion is.
4. **W3 forging comparison: not done.** A Trotter-evolved Krylov state has no low-rank 4|4 Schmidt form for the hop ansatz to forge. There is no honest forging arm with equal targets.
5. **W4 4 × 2Q graph.** The p027 3-cluster graph cannot be split into 4 × 2Q blocks with 3 cut edges; its triangles straddle blocks. The 4-way arm uses a 4-dimer chain with 3 bridges (Max-Cut 5.5). The p = 1 and p = 2 three-cluster rows use the p027 graph exactly.
6. **The GPU default differs from `dqe_cooling_demo.py`.**
   - *Default.* With `HYQ_USE_GPU` unset, W1–W4 run on the CPU and section G checks the GPU. `HYQ_USE_GPU=1` runs W1–W4 on `GpuNoiselessSim`.
   - *Why.* Cut and forged workloads are thousands of 2–5 qubit circuits, launch-bound on a GPU. W1–W4 take 200 s on the RTX 3050 Ti against about 10 s on the laptop CPUs. The full-GPU run passes: [laptop-01 full](../../../../../runs/20261228T174924Z-laptop-01-cut-workflows-gpu-full/summary.md), 501 s.
   - *Cost to `make test-examples`.* Section G alone adds about 300 s on a CUDA host.
7. **Aborted run.** [memcheck](../../../../../runs/20261228T172856Z-laptop-01-cut-workflows-memcheck/summary.md) is a run I killed: memcheck over the earlier all-GPU default would have taken hours. It is superseded by [memcheck-default](../../../../../runs/20261228T175746Z-laptop-01-cut-workflows-memcheck-default/summary.md), which exercises the GPU on all 6 engines in section G.
8. **Cross-host noise.** The noisy forged energy differs at about 3e-5 between Air and laptop-02 (−74.15270 vs −74.15273). Both are Apple clang; the cause, likely the compile path, is not bisected. Every noiseless value and every parity gate agrees across hosts.

## 3. What a reader runs

```
PYTHONPATH=py python3 examples/cut_forge_workflows.py          # CPU W1-W4 + noisy Ourense (+ GPU parity if CUDA)
HYQ_USE_GPU=1 PYTHONPATH=py python3 examples/cut_forge_workflows.py   # W1-W4 on the GPU too
make test-examples                                              # includes it
```

## 4. What was NOT tested

- Real QPUs. Ourense is a 2019 calibration snapshot simulated with `SUPEROP_2N`.
- The `USE_QISKIT_C=1` compile path.
- The forged LCU VQLS and W3 forging arms (disclosures 3, 4).
- p = 3 QAOA, or M > 4 Krylov (T_a·T_b would exceed 4096).
- `GpuNoisySim` TRAJECTORIES driving W1–W4 end to end. Only the section G shot parity uses it.

## 5. Runs

| Run | Host | Result |
|---|---|---|
| [Air final](../../../../../runs/20261228T173709Z-local-cut-workflows-air-final/summary.md) | Apple clang | the example passes (13.3 s) + `make test-examples` passes |
| [laptop-02 final](../../../../../runs/20261228T173709Z-laptop-02-cut-workflows-cpu-final/summary.md) | Apple clang | passes (11.4 s) + `make test-examples` passes |
| [laptop-01 default](../../../../../runs/20261228T173709Z-laptop-01-cut-workflows-gpu-default/summary.md) | gcc 11.4 + RTX 3050 Ti | passes (W1–W4 on CPU, section G on GPU, 319 s) + `make test-examples` passes |
| [laptop-01 full GPU](../../../../../runs/20261228T174924Z-laptop-01-cut-workflows-gpu-full/summary.md) | `HYQ_USE_GPU=1` | passes (501 s) |
| [laptop-01 memcheck](../../../../../runs/20261228T175746Z-laptop-01-cut-workflows-memcheck-default/summary.md) | compute-sanitizer memcheck + leak check | passes; 0 errors, 0 bytes leaked |
| earlier: [laptop-01 gpu](../../../../../runs/20261228T172124Z-laptop-01-cut-workflows-gpu/summary.md), [laptop-02](../../../../../runs/20261228T172132Z-laptop-02-cut-workflows-cpu-examples/summary.md) | | an intermediate version of the example (before the W1 Track (b) and W3 rewrites); pass |

## 6. Dependency note

These runs used the r027b Python at `3acce0f`. Carbon's r027b audit (fail) then required a re-strike of `py/hyq/cut.py` and `cut_ffsim.py`. The example calls none of the changed paths with arguments the re-strike now refuses (every optimizer matches its parameter count; no `custom_pairs`; enum names only). The r027b v3 fleet runs execute `make test-examples`, and so this example, on the re-struck Python on all three hosts. The r027b strike report lists those runs.

## 7. Re-strike 1: answers to Carbon's 03_polemos fail (0 blockers, 2 medium, 1 nit)

All three findings are fixed in `examples/cut_forge_workflows.py` (887 → 906 lines). Nothing else changed. Carbon accepted all 7 disclosures in section 2.

| Finding | Fix | Measured |
|---|---|---|
| MEDIUM-01: `probe()` read a missing `f.variance`, so `getattr` fell back to 0.0 and the Track (a) forged energy silently dropped out of the G7 TRAJECTORIES parity; the `>= 4` count check was fail-open | `probe()` reads `f.energy_var`. `gpu_parity()` now requires: every shot quantity has positive variance on both CPU and GPU; `len(zs) == len(pc) == 6`; and `max z <= 3.5` (p027 G7; the brief's 4.0 also holds). Each quantity's CPU and GPU value ± σ is printed. | laptop-01 RTX 3050 Ti, default mode: 6 / 6 quantities, forged energy CPU −74.120451 ± 0.015234 vs GPU −74.152972 ± 0.015216 (1.51σ). Max over all six: 1.69σ. Example passes in 313.6 s. |
| MEDIUM-02: G6 had no Track (a) `ReadoutFix(4)` row | `noisy()` now runs one table over three rows: W1 forged E (4Q, Track a), and the two Track (b) cut rows. Each row runs `ReadoutFix(m)` at 20000 shots and must have `HYQ_FLAG_MITIGATED` set, σ > 0, and land within 4σ of the readout-free reference. | Air: forged ReadoutFix(4) −74.20981 ± 0.0072 against readout-free −74.20859 (0.17σ), the same value Carbon measured. Track (b) rows are unchanged (0.59σ, 0.78σ). The forged row's shot error (7.2 mHa) is 63× smaller than the 4+4 cut row's (451 mHa) on the same state. |
| NIT-01: one static readout slice for routed sub-circuits | A comment in `noisy()` says `ReadoutFix(m)` takes one slice `ro_u[:m]` / `ro_d[:m]` for the whole request, while the compiler routes sub-circuits onto different physical layouts. Ourense's near-uniform rates keep the residual inside the shot error. On asymmetric hardware, slice per item with `hyq.providers.slice_physical_readout`. | Comment only. |

**Re-strike 1 runs.**

| Run | Result |
|---|---|
| Air (Apple clang) | example passes in 13.8 s (G section skipped: no CUDA); `make test-examples` passes |
| [laptop-02 v4](../../../../../runs/20261228T193409Z-laptop-02-py-cut-appleclang-v4/step-results.md) (r027b fleet run; its examples step runs this example) | examples pass (11.7 s) |
| [laptop-01 v4](../../../../../runs/20261228T193409Z-laptop-01-py-cut-gcc-gpu-ffsim-v4/step-results.md) (r027b fleet run, RTX 3050 Ti; examples step) | examples pass (313.6 s), G7 6 / 6 quantities, max 1.69σ |
| [laptop-01 default v2](../../../../../runs/20261228T194828Z-laptop-01-cut-workflows-gpu-default-v2/summary.md) (dedicated run, full sections N and G) | passes in 314.5 s. G6: forged ReadoutFix(4) 0.13σ, W4 ReadoutFix(4) 1.17σ, W1 4+4 ReadoutFix(5) 0.78σ; the W4 row differs from Air's 0.59σ because of the cross-host noisy θ* drift disclosed in §2.8. G7: deterministic parity ≤ 4.3e-14, TRAJECTORIES 6 / 6 quantities, max 1.69σ. |
