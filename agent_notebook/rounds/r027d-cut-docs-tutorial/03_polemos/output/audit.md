# r027d 03_polemos re-audit 1: Helium re-strike `ae33e44`

- **Auditor:** `claude-opus-hitman`. Cold re-check of the 5 changed files only. Scope: `map/objects/abi/hyq-cut.md`, the notebook, two lines of wiki/15, and the strike report and check.
- **Verdict:** **pass, 0 blockers, 0 medium, 0 nits.** All 5 findings from the first audit (`0ab7519`, 0B/2M/3N) are closed, and no new finding was introduced.

| Finding | Re-check | Status |
|---|---|---|
| MEDIUM-01: 42 wrong `cut.h` citations | Same mechanical checker, over all 133 citations. All 16 ranges now bracket exactly from `enum {` or `typedef struct {` to `};` or `} name;`; for example, `hyq_forge_options` is `cut.h:125..139`. 101 single citations: each cited line contains its symbol. The one exception is the PSD shot-mode floor, which points correctly at the `sig >= 1e-12 * mx` statement (`cut.c:1403`). | Closed |
| MEDIUM-02: frozen G7 literal shown as live, and a check that cannot fail | <ul><li>The quick check now uses ⟨Z₀⟩ = cos(0.3), which depends on the amplitude; it is asserted against both the exact value and the CPU.</li><li>On a GPU host, Cell 19 also compares the W1 forged energy on `GpuNoiselessSim` against the CPU (≤ 1e-11).</li><li>The table is renamed `RECORDED_LAPTOP01_G7`, links its `runs/` source, and its figure and summary are labeled "Recorded". No assertion reads it any more; Cell 20 asserts only live quantities, plus `live_gpu_ok` under `USE_GPU`.</li><li>The markdown no longer says the cell re-runs the full parity automatically.</li></ul>Live on laptop-01 with `HYQ_USE_GPU=1` ([run record](../../../../../runs/20261228T210552Z-laptop-01-tutorial-4-17-gpu-exec-reaudit1/summary.md), 27.2 s): ⟨Z₀⟩ CPU = GPU = cos(0.3), \|cpu − gpu\| = 0.0; W1 forged −74.9941207707 on both, \|cpu − gpu\| = 0.0; 208/208 handles; all assertions pass. | Closed |
| NIT-01: `decode_flags` unused | It now prints `EXACT\|NOISELESS \| circuits=9, shots=0` for the exact W1 forged result. For the G6 rows it prints `MITIGATED\|NOISY_JACOBI_BIAS` (forged ReadoutFix(4): Jacobi on a shot-sampled matrix, so the bias disclosure flag is set, as it should be) and `MITIGATED` (both cut rows), each with circuits, shots and seconds. | Closed |
| NIT-02: W2 label and rounding | The notebook and wiki/15 both say "fidelity of the best-cost random draw (0.1919)" and 5.09× (0.977535 / 0.191902 = 5.0939). | Closed |
| NIT-03: "variance" | wiki/15 §2.6 now says "shots". The "in progress" status lines stay until 04_aufhebung, which is the right time to change them. | Closed |

**Re-execution.**
- **Air:** `jupyter nbconvert --execute` of the committed notebook runs with 0 errors and 0 stderr, and 204/204 handles close. Text output is identical to the committed outputs apart from wall-clock seconds and the saved-figure count (`T417_FIG_DIR` unset).
- **laptop-01** (`HYQ_USE_GPU=1`): as in the table above.
- **Repo checks:** `check_boundaries.py` pass; `links.py` 0 broken.

---

# (history) r027d 03_polemos audit 1: wiki/15, glossary, hyq-cut map card and Tutorial 4.17

- **Auditor:** `claude-opus-hitman` (reciprocal cross-vendor audit of Helium's strike). Cold context: no builder transcript, no `_shared/blueprint.md`.
- **Audited commits:** `73dbd4b` (Wave 1) and `bb71a8c` (Wave 2).
- **Verdict:** **fail, 0 blockers, 2 medium, 3 nits.**
  - The physics, the live numbers, the glossary and the notebook's CPU execution are sound.
  - **MEDIUM-01:** 42 of the 133 map-card citations point at the wrong line, so the card does not meet its "133 exact, 0 bad" claim.
  - **MEDIUM-02:** the G7 GPU section of Tutorial 4.17 is presented as live, but it is a frozen literal, and its kill-gate assertion cannot fail.

## 1. Scope and boundaries

| Check | Result |
|---|---|
| `git show --stat 73dbd4b bb71a8c` | Docs, glossary, map, CONTEXT files and the notebook only. No edits to `include/`, `alg/src/`, `core/`, `sim/`, `py/hyq/`, `examples/` or `runs/`. `HYQ_ABI = 3` and `cut.h` are untouched. |
| `python3 _tools/check_boundaries.py` | pass |
| `python3 -I _tools/links.py` | 0 broken |
| Banned-word firewall | clean (`check_boundaries.py`) |

## 2. What holds (independently re-derived or re-measured)

1. **wiki/15 §2, Track (a) algebra.** I re-derived each identity by hand:
   - **Polarization identity:** Σ_p (−1)^p ρ_A^p ⊗ ρ_B^p = X_A⊗X_B + h.c., with ρ^p = \|φ^p⟩⟨φ^p\| and X = \|x⟩⟨y\|.
   - **Forged-energy formula:** it has the right n < m' coefficient.
   - **Real-circuit odd-p skip:** for real symmetric U†PU, E(φ^1) = E(φ^3) = D, so the sum is E⁰E⁰ + E²E² − 2D_A D_B.
   - **Circuit count:** k + 2·C(k,2) = k² unique circuits, 9 at k = 3, which matches `unique_4q=9` in the notebook.
   - **Raw L1 overhead:** ‖μ_raw‖₁ = 2‖λ‖₁² − 1.
   - **Jensen:** λ_min is concave, so the winner's-curse inequality has the right direction.
   - **Stratified allocation:** the shot counts sum to S, with every n_i ≥ 1.
2. **wiki/15 §3, Track (b) algebra.**
   - **Pinned CZ and CX identities:** both reproduce the gates element by element, the corrected CX to 2.2e-16 in numpy. SX;X = SX† holds, and Σ\|γ\| = √2 for both.
   - **Dedup and partition counts:** the worked example gives 4·8² = 256 naive sub-circuits against 3 + 10 + 10 + 3 = 26 distinct ones, and S(8, 4) = 1701.
   - **Constants:** `max_exec_qubits = max_k(n_k + [T_k > 1])`, `DEFAULT_MAX_TERMS = 1024`, `NOISY_JACOBI_BIAS = 1u << 16`, N ≤ 31, k ≤ 64, K ≤ 32, S(n, K) ≤ 2^20, z = 2.0, warmup 3 and 1e-30 all match `cut.h`.
3. **Murris counterexamples (§3.4), recomputed from the pinned CX decomposition by an independent dense numpy calculation:**

   | Case | Measured |
   |---|---|
   | G4.1 | Tr M = 0, Tr(M O') = −2.0, spectrum {−0.5, 0, 0, 0.5} |
   | G4.2 | Tr M = 0.5, ⟨ZZ⟩ = −1.1180339887498945, normalized −2.2360679774997894, spectrum {−0.309017, 0, 0, 0.809017} |
   | Branch swap | ⟨ZZ⟩ = −0.6708203932499367 |

   All match the chapter, including the H5 branch-0 argument.
4. **Live numbers (§5).** Every W1–W4, G6 and G7 value matches the `r027c` run records I produced, for example [laptop-01 default v2](../../../../../runs/20261228T194828Z-laptop-01-cut-workflows-gpu-default-v2/summary.md), and the r027b/r027c audits. The W3 claim of `hyq_gevp_solve_hermitian` is correct: the example calls `hyq.gevp_solve`, which wraps it.
5. **Glossary.** 27 enum values, 7 struct sizes and 75 field offsets in `glossary/circuit-cutting-and-forging.md` checked mechanically against the `py/hyq/cut.py` ctypes mirrors, which `_layout_check()` already validates against C: 0 mismatches.
6. **Tutorial 4.17 CPU execution.**
   - **Air:** re-executed with `jupyter nbconvert --execute` in 18.2 s. 0 errors, 0 stderr, 9 PNGs.
   - **Reproducibility:** text output identical to the committed notebook except the figure count (`T417_FIG_DIR` unset).
   - **Handles:** 204/204 closed.
   - **Stdlib firewall:** `'qising' in sys.modules` is False.
7. **Tutorial 4.17 on laptop-01 with `HYQ_USE_GPU=1`.**
   - Run in a throwaway `/tmp` venv (nbconvert 7.17.2), [run record](../../../../../runs/20261228T203210Z-laptop-01-tutorial-4-17-gpu-exec-polemos/summary.md): 27.1 s, 0 errors, 207/207 handles closed, all assertions pass.
   - CPU values match Air to rounding. The exceptions are host FP effects: G5 SIGN reaches −1 at sweep 21 rather than 20, the RZZ SIGN plateau is reached at sweep 93 rather than 95, and the noisy θ* drift already disclosed in r027c §2.8.
   - The Cell 19 `p_pm_gpu` patch that Neon flagged as untested on Air executes correctly.

## 3. Findings

### MEDIUM-01: all 42 `include/hyq/cut.h` citations in `map/objects/abi/hyq-cut.md` point at the wrong line (91/133 correct, not "133 exact, 0 bad")

- **Measurement:** a mechanical checker matched each cited line against the symbol named beside it.
  - **Correct:** every `alg/src/cut.c`, `alg/src/forge.c`, `alg/src/cut_internal.h` and `py/hyq/cut.py` citation (91 of 133).
  - **Wrong:** every `include/hyq/cut.h` citation (42 of 133).
    - 41 are exactly **+3** lines low.
    - The 22 export citations land on blank lines, comments or other declarations' parameter lines. Examples:
      - `hyq_forge_options_init` is cited as `cut.h:235` (a blank line); it is declared at `cut.h:232`.
      - `hyq_cut_plan_subcircuit_new` is cited as `cut.h:294`; it is declared at `cut.h:291`.
    - The 10 struct ranges start mid-struct and end on the next struct's `typedef struct {`. For example, `hyq_forge_options` is cited as `cut.h:128..142`; it spans `cut.h:125..139`.
    - The 3 constant and enum ranges are shifted the same way (constants `58..69` should be `56..67`).
    - `hyq_cut_mux_backend_new` is cited as `cut.h:339`, its declaration's continuation line; the declaration starts at `cut.h:338`.
- **Why medium:** this card is the blast-radius index (`map/effects/CONTEXT.md`) consulted before code edits. A third of its frozen-header citations misdirect, and the strike report states "133 exact `path:line` citations, 0 bad".
- **Fix:**
  - Subtract 3 from every `include/hyq/cut.h:N` in the card, and point the mux citation at 338.
  - Re-run a checker that asserts the cited line contains the cited symbol for single citations, and `typedef struct {` / `} name;` endpoints for struct ranges. The script in §5 does both.

### MEDIUM-02: the Tutorial 4.17 G7 section presents a frozen literal as a live GPU check and asserts a kill gate on it

1. **No repo provenance.** Cell 19's `LAPTOP01_GPU_PARITY` is a JSON literal produced by `/tmp/r027d_tut17_gpu/run_gpu_parity.py` on laptop-01. That script is in neither the repo nor `runs/`, so no reader can reproduce or audit how the table was made.
   - The numbers themselves are genuine. They equal my `r027c` laptop-01 records digit for digit, for example W1 forged CPU −74.120451 ± 0.015234 vs GPU −74.152972 ± 0.015216.
   - The defect is provenance, not fabrication.
2. **The "live" check cannot discriminate.** Under `HYQ_USE_GPU=1` the only GPU computation is ⟨Z⊗Z⊗Z⊗Z⟩ on `c_pm` (RY(a) on q0, then CX, CZ, CX). That prepares cos(a/2)\|0000⟩ + sin(a/2)\|1111⟩, whose ⟨ZZZZ⟩ is exactly +1 for every angle.

   | RY angle | ⟨ZZZZ⟩ | ⟨Z₀⟩ |
   |---|---|---|
   | 0.0 | +1 | +1.000000 |
   | 0.3 | +1 | +0.955336 |
   | 1.1 | +1 | +0.453596 |
   | 2.9 | +1 | −0.970958 |
   | −2.2 | +1 | −0.588501 |

   The check therefore cannot detect a GPU bug in any amplitude-dependent quantity. It then prints the same frozen table under "Verified GPU host" in both modes.
3. **The markdown overclaims.** It says "When you execute this cell with `HYQ_USE_GPU=1` on a CUDA host, it re-runs the live parity check automatically!" It does not re-run the 12-quantity or 6-TRAJECTORIES parity. `USE_GPU` touches none of W1–W4 either.
4. **The kill-gate assertion cannot fail.** Cell 20 asserts `max_diff <= 1e-11` and `max_z <= 3.5` on the literal, and then prints "ALL ASSERTIONS PASSED". On every host, that gate cannot fail. This conflicts with the honesty rules: a check reported as passing must be able to fail.

- **Fix (any one of these is enough):**
  - **(a) Compute it live** when `USE_GPU`. The repo already has the code: import `examples/cut_forge_workflows.py` and run `probe()` CPU vs GPU for at least one deterministic engine and the TRAJECTORIES pair (about 1 min on the RTX 3050 Ti for NATIVE_SV + TRAJECTORIES). Assert on those values.
  - **(b) Label the table as recorded.** Present it as a recorded result with a link to a committed run record (for example [runs/20261228T194828Z-laptop-01-cut-workflows-gpu-default-v2](../../../../../runs/20261228T194828Z-laptop-01-cut-workflows-gpu-default-v2/summary.md), which holds the same 12 + 6 values). Move it out of the Cell 20 assertions, and reword the "re-runs automatically" sentence.
  - **In either case,** replace the ⟨Z⊗4⟩ quick check with an amplitude-dependent observable, for example ⟨Z₀⟩ or the forged W1 energy on `GpuNoiselessSim`.

### NIT-01: `decode_flags` is defined but never called

- Cell 1 defines `decode_flags`, but no result's `flags` are ever shown, and none of the many `shots == 0` results says it is an exact `EXACT|NOISELESS` evaluation.
- `wiki/jupyter_tutorials/CONTEXT.md` asks tutorials to "annotate `hyq_report.flags` and `hyq_cost` prominently", and honesty rule 1 is about labeling exact shortcuts.
- **Fix:** print `decode_flags(r.flags)` and `r.cost` for one exact result (say W1 forged) and one shot result (the G6 ReadoutFix row, `MITIGATED`).

### NIT-02: the W2 random-control label reads as a cost

- Cell 11 prints "random best-cost (768 draws) = 0.1919", and wiki/15 §5 says "Best-cost draw `0.1919`". The value is the **fidelity** of the best-cost random draw (`scored[0][1]`), not a cost. Read as a cost, it would look close to the VQLS final cost 0.179468.
- The margin is printed as `5.09×` in the notebook and `5.10x` in wiki/15. The ratio is 0.977535 / 0.1919… = 5.09–5.10, depending on rounding.
- **Fix:** say "fidelity of the best-cost random draw", and use one rounding in both documents.

### NIT-03: wiki/15 wording

- **§2.6** says Heisenberg forging achieves "O(‖w‖₁²/ε²) variance". It should say **shots**, as in §2.2 and the §6 table.
- **The header and README Phase 17 line** say "r027d Wave 2 in progress". That will be stale once this round closes; update it at 04_aufhebung.

## 4. Strike disclosures (strike-report.md §3)

| Disclosure | Ruling |
|---|---|
| r027c full-GPU timing wording (501 s / 508.1 s; wiki uses 318.9 s default) | Accept. These are single-run observational timings on a shared GPU and are labeled as such. |
| GPU timings are not a benchmark | Accept. |
| Cell 19 `if USE_GPU:` patch not executed on Air | Executed on laptop-01 with `HYQ_USE_GPU=1`: it passes. Its weakness is MEDIUM-02 item 2. |

## 5. Reproduction

```sh
# Air: re-execute the notebook (18 s) and diff its text output against the committed one
cd wiki/jupyter_tutorials && jupyter nbconvert --to notebook --execute --ExecutePreprocessor.timeout=1200 \
  --output-dir /tmp/t417 --output air_exec.ipynb 17_circuit_cutting_and_entanglement_forging.ipynb

# laptop-01: HYQ_USE_GPU=1 execution (venv with nbconvert in /tmp; see the runs/ record above)
python3 _tools/dispatch.py --target laptop-01 --round r027d-cut-docs-tutorial --slug tutorial-4-17-gpu-exec-polemos \
  --cmd 'set -o pipefail; cd ~/hyq_work/qiskit_scaluq_c/wiki/jupyter_tutorials && PATH=/tmp/r027d_audit_venv/bin:$PATH HYQ_USE_GPU=1 jupyter nbconvert --to notebook --execute ...'

# MEDIUM-01 checker: every include/hyq/cut.h export citation vs its actual declaration line
python3 - <<'EOF'
import re
t = open('map/objects/abi/hyq-cut.md').read(); f = open('include/hyq/cut.h').read().split('\n')
for m in re.finditer(r'`(hyq_\w+)` \(`include/hyq/cut\.h:(\d+)`', t):
    s, n = m.group(1), int(m.group(2))
    act = [i + 1 for i, l in enumerate(f) if re.search(r'\b' + s + r'\s*\(', l)][-1]
    print(s, 'cited', n, 'declared', act, 'OK' if act == n else 'BAD')
EOF

# MEDIUM-02 item 2: <ZZZZ> on c_pm is +1 for every RY angle
python3 -c "import hyq; from hyq import Circuit, Observable, NoiselessSim, _abi, cut
for a in (0.0, 1.1, 2.9):
    c = Circuit(4); c.ry(0, a); c.cx(0, 1); c.cz(1, 2); c.cx(2, 3)
    with cut.CutPlan(c, 2, [0, 0, 1, 1]) as p, NoiselessSim(_abi.HYQ_SIM_NATIVE_SV, 0, 7) as s:
        print(a, cut.cut_eval_observable(p, Observable([(0, 0xF, 1.0)]), [], s).value)"
```
