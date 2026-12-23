# r001 · 03_polemos audit: cold ICM Walk Test + adversarial hit on `include/hyq/*.h` and `core/`

**Auditor:** Claude Opus ("Hitman"), cold session · **Date:** 2026-12-23 · **Target:** strike by antigravity-carbon
**Verdict:** **FAIL.** Do not freeze the headers yet. The audit found 2 ABI-level gaps (both need a header change), 4 crashes, 7 silent-wrong-answer / honesty violations and 1 UB. All are reproducible with one command.

## RE-AUDIT #2 (2026-12-23, against `cb37d4b`): **PASS. Recommend freezing `include/hyq/*.h` at `HYQ_ABI = 3`.**

The Hitman verified the fix itself on 4 machines and 4 toolchains. The diff is small and was read in full: R1 is a post-run `acc > max_*` check returning `HYQ_E_BUDGET`, with `*total` written first so the accounting stays honest; R2 is `HYQ_ABI 2 → 3`, plus the ctypes test and a stale-abi regression.

| Machine / toolchain | Strike suite (`make test-asan`) | `run_polemos.sh` (ASan+UBSan unless noted) | Record |
|---|---|---|---|
| MacBook Air, Apple clang 15 (UBSan + Guard Malloc; ASan broken on this toolchain) | `make test` pass, ctypes bitwise equal | **33 hold, 0 broken** | local |
| `laptop-01` = Linux GPU laptop, Ubuntu 22.04 gcc 11.4 | pass | **33 hold, 0 broken** | `runs/20261223T154552Z…`, `…154555Z…` |
| `laptop-02` = MacBook Pro, Apple clang 21 (ASan **works** here) | pass | **33 hold, 0 broken** | `runs/20261223T154559Z…`, `…154602Z…` |
| alice3, EasyBuild GCC 14.3.0 | pass | **33 hold, 0 broken** | `runs/20261223T154604Z…`, `…154611Z…` |

`run_lying_quote` now returns `-5` (`HYQ_E_BUDGET`) everywhere. All H1–H3, C1–C13 and R1–R2 are closed. The laptop-01/02 mapping is provisional; Neon or the owner should confirm it in `_shared/fleet/`.

**Advisories (non-blocking; implementation-level, so no header change and fine after freeze):**
- **A1:** The step that crosses a limit is not fed (`return` sits before `alg->feed`). Time can't be quoted (ref quotes 0 s), so every run with `max_seconds` set loses its last paid-for reply. Suggest feed first, then return `HYQ_E_BUDGET` (or document it in `core.h`).
- **A2:** A quote breach that stays *within* budget passes silently. That is harmless for the budget contract, but worth an `error()` note for QPU-adapter debugging.
- **A3:** Append to `_shared/traps.md` at aufhebung: (a) referees silently masking out-of-range Pauli/op bits; (b) wrappers dereferencing failed-item payloads; (c) ZNE silently degrading to a linear fit; (d) a vtable layout change without an `HYQ_ABI` bump; (e) the Air's openrsync silently copying nothing with `***` include patterns (use tar over ssh).

---

## RE-AUDIT #1 (2026-12-23, against re-strike `72de3de` / `e273b79`): **FAIL, narrow (2 small items)**

The Hitman ran the audit cold against the re-struck code and verified the results independently on its own machines, not from the strike report.

| Command | Result |
|---|---|
| `sh core/tests/run_polemos.sh` (macOS, UBSan + Guard Malloc), wave 1 (24 original probes) | **24/24 hold.** C1–C13 are closed; repros flip as expected (budget → `-5`, hostile log → `-4`, out-of-range → `-1`, …). |
| same, **wave 2** (9 new probes against the re-strike's new code) | **8/9 hold** (32/33 total) |
| alice3, GCC 14.3 `make CC=gcc CXX=g++ test-asan` | pass: `runs/20261223T153846Z-alice-polemos-reaudit-test-asan` |
| alice3, GCC 14.3 `POLEMOS_SAN=address,undefined sh core/tests/run_polemos.sh` | **32 hold, 1 broken** (same as macOS): `runs/20261223T153853Z-alice-polemos-reaudit-probes-asan` |

**Wave 2: what held (new code, attacked black-box)**
- `quote_equals_cost`: quote equals billed circuits and shots exactly across 7 chains (ref, zne, readout_fix, readout_fix∘zne, zne∘readout_fix(EXPONENTIAL), record(…), replay), with tails, shots>0 non-diagonal terms and shots=0. **H1 is real.**
- `replay_quote_boundary`: replay with a 2-step log + fallback, 4 steps at 300 shots each. `max_shots=1199` stops before step 4 after exactly 1 fallback call; `1200` completes. Exact edge.
- `zne_unsorted_richardson` ({5,1,3} gives 1.000000000000000), `zne_fallback_flag` (`HYQ_FLAG_ZNE_FALLBACK` set, linear value exact), `prony_variance_numeric` (closed-form variance equals the central-difference Jacobian, rel 4.4e-11), `prony_near_one` (r≈1 gives 0.8999999998, flagged), `replay_failed_item` (failure round-trips as item status −3), `ref_counts_keyed` (strictly ascending keys, sum==shots, same req id reproducible, new id differs, `2^30+1` shots refused).
- **H2 resolved:** `hyq_compile_options.seed` + `twirl_instance` in `hyq_compile_fn`/`hyq_compiler_run`. **H3 resolved:** ECR pinned, range rule, NULL-payload rule, `two_qubit_gates`/`seconds` defined, PAULI_ROT banned from `native_mask`/`hyq_native`. The hop-count finding is resolved too.

**Remaining defects (both blocking: one breaks an explicit ABI rule, one is a header item that must land before freeze)**
- **R1 `run_lying_quote` (`core/src/hyq_run.c`, after `backend->run`):** `hyq_run` never checks the billed cost against the quote. A backend that quotes 0 circuits and bills 6 against `max_circuits=1` gets **`HYQ_OK` with `total.circuits=6`**. That violates abi-rules §6 ("Never return `HYQ_OK` on … exceeded budget"). Every core wrapper quotes exactly, so this only bites third-party / QPU adapters (`py/`, Phase 4). Those are precisely the backends whose quotes are guesses.
  → Fix (~6 lines): after `run`, if `rep->cost.circuits > qcost.circuits || rep->cost.shots > qcost.shots`, return `HYQ_E_BACKEND` ("quote breach"). Also return `HYQ_E_BUDGET` whenever the post-run `acc` exceeds a limit. Add one line to the `core.h` `quote` comment: "billed cost must not exceed the quote".
- **R2 `HYQ_ABI` still `2` (`include/hyq/core.h:12`):** `hyq_backend` grew `quote` (+8 bytes, offset 40). A backend compiled against the earlier ABI-2 layout passes `abi == 2`, and `hyq_run` then reads `quote` 8 bytes past its struct and calls garbage. Same for `hyq_compile_fn` (new `twirl_instance` argument) and `hyq_compile_options` (+`seed`). The `abi` field is the only mismatch guard.
  → Fix: `#define HYQ_ABI 3` before freeze, and update `test_ctypes_parity.py` to match.

**Re-run gate:** `sh core/tests/run_polemos.sh` → **33 hold, 0 broken** on macOS and on alice3 (`POLEMOS_SAN=address,undefined`, GCC 14.3), plus `HYQ_ABI == 3`. After that the Hitman will write `pass` and recommend the freeze.

---

# Original audit (against first strike), kept for the record

## 0. Gate and commands run (workspace root, macOS arm64, Apple clang 15.0.0, Darwin 27.3)

| Command | Result |
|---|---|
| `head -1 02_strike/output/check.md` | `pass` (gate OK, so the audit proceeded) |
| `python3 -I _tools/links.py` | `72 files, 148 links and inputs checked, 0 broken` |
| `python3 _tools/check_boundaries.py` | `pass` |
| `make test` (strike's own suite: C, UBSan, ctypes parity) | passes; ctypes `BITWISE EQUAL` reproduced |
| `make test-asan` | **could not run:** `AddressSanitizer: CHECK failed: sanitizer_malloc_mac.inc:189`. It also fails for an **empty `int main(){}`**, sandboxed or not, so the cause is an Apple clang 15 ASan runtime vs Darwin 27 incompatibility, not hyq. Substitute used: UBSan `-fno-sanitize-recover=all` + macOS Guard Malloc (`/usr/lib/libgmalloc.dylib`). ASan proper should be re-run on `laptop-01` / Linux. |
| `sh core/tests/run_polemos.sh` (**new**) | **8 hold, 16 broken** (transcript: `build/polemos_probes.txt`) |
| **alice3, GCC 14.3.0** (`module load ALICE/default GCC/14.3.0`): `make CC=gcc test-asan` | **pass.** The strike's suite is ASan+UBSan clean on Linux, so the strike's "not tested" item is now closed. Record: `runs/20261223T153005Z-alice-strike-test-asan-gcc14` |
| **alice3, GCC 14.3.0**: `CC=gcc POLEMOS_SAN=address,undefined sh core/tests/run_polemos.sh` | **8 hold, 16 broken**, identical to macOS. Under real ASan the stress/empty/16q probes stay clean (no use-after-free). C4 is reported as a store with insufficient space for `uint64_t`. Record: `runs/20261223T153012Z-alice-polemos-probes-asan-gcc14` |
| alice3 system gcc 11.5 `-std=c99 -pedantic -Werror` | `core/` compiles warning-free (second-compiler check). There is no system libasan, so load the module. `runs/20261223T152819Z-…` was corrected to `fail`: its rc 0 came from a trailing pipe. |
| `clang -O2 … test_polemos.c` (plain release build) | the 4 crashers below die with SIGSEGV (139) / SIGBUS (138) **without** any sanitizer |

New test files (pure C99, existing suite untouched): `core/tests/test_polemos.c` (24 probes, one process each, `./build/test_polemos <probe>`) and `core/tests/run_polemos.sh` (driver). I did not change `core/src/` or `include/`: the auditor does not fix the strike.

## 1. Header-freeze blockers (need an ABI or header edit, so they must be settled **before** freeze)

**H1. The `hyq_run` budget promise is unenforceable through wrappers.** `core.h` promises "Stops BEFORE issuing a request that would exceed budget". `hyq_run.c:55` estimates cost as `nitems` circuits and the sum of `shots`, but wrappers multiply the real cost. Probe `run_zne_budget_overshoot`: with `max_circuits=4`, `zne{1,3,5}` over 2 items returned `HYQ_OK` with `total.circuits=6`. The caller cannot predict the cost, and the vtable has no slot for asking.
→ Before freeze, add `int (*quote)(void *self, const hyq_request *req, hyq_cost *out);` to `hyq_backend` (NULL means 1 circuit per item plus the summed shots). Wrappers then compose quotes: zne multiplies by `nfolds`, readout_fix by its sub-term expansion. After freeze this costs an `HYQ_ABI` bump. The fallback is to weaken the wording to "best effort; wrappers may exceed".

**H2. Twirling cannot follow keyed-RNG rule §5.** `hyq_compile_options` has no `seed`, and `hyq_compile_fn(self, body, tail, fold, out)` has no twirl-instance index. The 6-step pass order includes a random Pauli twirl (pass 3), so twirl draws are either unseeded or frozen in the plan cache keyed by `(id, tail, fold)`. That blocks Phase 1A twirl determinism and QPU per-batch twirl refresh.
→ Add `uint64_t seed` to `hyq_compile_options`, plus a `uint64_t twirl_instance` argument to `hyq_compile_fn`, or reserve it in `hyq_item`.

**H3. Contract text to pin (wording only, no layout change):**
- `HYQ_ECR`: the header says only "IBM echoed cross-resonance". Pin it as `ECR = (X_{q0} − Y_{q0}X_{q1})/√2` (= Qiskit `ECRGate` on `(q0,q1)`). Measured: the implementation matches Qiskit's matrix exactly (`ecr_vs_qiskit`, diff 0.0).
- `hyq_native` has no `x`/`z` masks, so it **cannot represent `HYQ_PAULI_ROT`**. State "compile must lower PAULI_ROT; it never appears in `hyq_native`" and forbid bit 17 in `native_mask`.
- Range rule (abi-rules §4): any `hyq_op`, `hyq_pauli` or readout term with a bit `≥ nqubits` **must** return `HYQ_E_ARG`. Today it is silently masked (C6, C7).
- Failed items: "`status < 0` ⇒ `mean`/`var`/`keys`/`state` may be NULL; wrappers must not dereference them" (C1, C2).
- Lifetime of the `hyq_native *out` returned by `hyq_compile_fn` is unspecified (abi-rules §2 covers only alg and backend).
- `hyq_cost.two_qubit_gates` under tail body-sharing: ref_sim bills the shared body once, but a QPU runs it per item. Define which. Also define whether `seconds` is CPU or wall time (ref uses `clock()`, which is CPU).

## 2. `core/` defects (no header change; must be fixed before Phase 1 builds on these wrappers)

| # | Probe | Location | Defect (measured) | Sev |
|---|---|---|---|---|
| C1 | `record_failed_item` | `wrappers.c:60` | record logs `r->mean[k]` for an item with `status<0`, `mean==NULL`: **SIGSEGV**. Any QPU adapter reporting a per-item failure kills the run. | crash |
| C2 | `readout_failed_subitem` | `wrappers.c:772,779` | readout_fix never checks sub-result status and reads `mean[cursor]` of a failed item: **SIGSEGV** | crash |
| C3 | `replay_hostile_nobs` | `wrappers.c:216` (also nkeys/nstate) | `nobs` comes from the log unchecked; `2*nobs` wraps to 0 for `nobs=2^63`, so `fscanf` writes through NULL / past the buffer: **SIGSEGV**. Grow loops `cap*=2` and `cap*sizeof` also overflow. | crash |
| C4 | `ref_counts_shots_overflow` | `ref_sim.c:484,499` | `malloc(shots*8)` wraps for `shots=2^61+1` (8-byte alloc), then the heap-overflow write in the draw loop: **SIGBUS**. Also O(shots) RAM instead of O(2^n). | crash |
| C5 | `zne_fold_overflow` | `wrappers.c:473` | `item.fold * folds[f]` is int32 **signed overflow (UB)**; `item.fold` is never validated (0 and even values pass through) | UB |
| C6 | `ref_obs_out_of_range`, `ref_paulirot_out_of_range` | `ref_sim.c:99,153` | `apply_pauli` masks `x,z` to n bits and PAULI_ROT skips the range check: `<Z_5>` on 2 qubits returns **1.000 with HYQ_OK**, and `PAULI_ROT(X_5)` becomes a global phase. This is the referee itself, so it would mask compiler bugs in Phase 1. | wrong |
| C7 | `readout_out_of_range` | `wrappers.c:663,751` | support on `q ≥ nqubits` is truncated: `<Z_2>` on \|100⟩ under `readout_fix(nqubits=2)` returns **+1.000 (true −1), HYQ_OK** | wrong |
| C8 | `replay_shape_mismatch` | `wrappers.c:176` | only `id` and `nitems` are checked. Logged `nobs=1` replayed for live `nobs=3` gives **HYQ_OK** with 2 means read from foreign buffer memory. kind, nkeys and nstate are also unchecked. | wrong |
| C9 | `zne_exp_fold_order`, `zne_asym_nfolds4` | `wrappers.c:373,394` | `EXPONENTIAL` with folds `{5,3,1}` silently uses the linear fit: **0.974 vs 1.000**. `EXP_ASYMPTOTIC` (documented as 3-point) accepts 4 folds and returns **0.747 vs 0.900**. Both `HYQ_OK`, no flag (honesty rule). The constructor must sort the folds and reject `nfolds≠3` / unequal spacing for ASYMPTOTIC, and a runtime fallback needs a visible signal. | wrong |
| C10 | `run_shots_overflow` | `hyq_run.c:50` | the uint64 shot sum wraps: `UINT64_MAX+2 → 1 ≤ max_shots=1000`, so the request is dispatched | budget |
| C11 | `run_nan_seconds` | `hyq_run.c:67` | `cost.seconds = NaN` (or negative) from a backend disables `max_seconds` permanently: 5/5 requests ran, HYQ_OK | budget |
| C12 | `readout_nan_cal` | `wrappers.c:832` | `ro_u=NaN` passes every `<`/`>=` test, so means come back NaN with **HYQ_OK** (violates abi-rules §6) | wrong |
| C13 | `ref_synthetic_flag` | `ref_sim.c:605` | the non-diagonal shot path is a binomial draw on analytic `<P>`, yet flags are `0x2`, **missing `HYQ_FLAG_SYNTHETIC_SHOTS`**. Also: each term draws `shots` samples but `cost.shots` bills them once (under-reported); this contradicts `sim.h` `analytic_shots=0` (real draws by default). | honesty |

Minor, no probe: record/zne/readout_fix index `sub_rep->results` without checking `sub_rep->nitems`/`request_id`. readout_fix variance ignores covariance between sub-Paulis measured in the same shots. `error()` returns `""` or a stale message on `HYQ_E_MEMORY` paths. `keyed_uniform` seed mixing `seed ^ req_id*C` collides for `(C,0)` vs `(0,1)`; prefer a nested `splitmix64(splitmix64(seed) ^ req_id)`.

## 3. What held (measured)
- **Gate conventions:** `HYQ_ECR(0,1)` equals the Qiskit ECR matrix exactly. `U3` equals `RZ(φ)RY(θ)RZ(λ)` exactly and Qiskit `U3·e^{−i(φ+λ)/2}` to 1.1e-16. `PRX` equals `RZ(φ)RX(θ)RZ(−φ)`. `PAULI_ROT(Y0)≡RY` and `PAULI_ROT(Z0Z1)≡RZZ` bit-exactly. Endianness (q=0 is the LSB) is consistent.
- **`%a` record/replay:** smallest/largest subnormal, −0.0, DBL_MAX, −inf and 1+ulp all round-trip **bit-exactly**.
- **Richardson variance:** `Σw²σ²` exact (`5.21875e-4`). The 0-item batch works through `record(readout_fix(zne(ref)))` + replay. 300 alternating-size runs under Guard Malloc found no stale pointers after realloc. The 16q COUNTS sum equals shots, and 17q gives `HYQ_E_UNSUPPORTED`.
- **Strike claims reproduced:** ctypes bitwise parity, UBSan-clean on the strike's own suite, boundary firewall.
- `opt.h` / `alg.h` signature scan: all 6 algorithm constructors present; every options struct leads with `struct_size` and carries a `seed`. No Phase 2–3 blocker seen at signature level (not a deep audit).

## 4. ICM Walk Test findings
- **Hop count fails the ≤2 target:** AGENTS.md → `agent_notebook/CONTEXT.md` → `rounds/_index.md` → `r001/CONTEXT.md` → `03_polemos/CONTEXT.md` is 4 hops. This session was handed the path directly. Fix: add an "active round" line to the AGENTS.md route table or the root CONTEXT.md.
- **This stage contract breaks Law 1:** Part B requires reading `hyq_run.c + wrappers.c + ref_sim.c` (1,616 lines, ~20k tokens) on top of the ~6.4k-token Inputs. The <8k budget is not attainable as written; this run exceeded it. Fix: split Part B per source file, or ship a per-file `core/src/CONTEXT.md` digest.
- *Update (Neon edit to AGENTS.md, picked up by watcher):* the "Active round" line in AGENTS.md makes this stage 1 hop away. **Hop-count finding resolved.**
- *Git dual-sync (`_shared/git-sync.md`):* the repo has no commits and no `origin` yet, so the Hitman will **not** create the root commit with only its own files. After Neon's bootstrap commit, it commits only what it owns: `03_polemos/output/{audit,check}.md`, `core/tests/{test_polemos.c,run_polemos.sh}` and `runs/20261223T15*-alice-*`, as `r001(polemos): …[claude-opus]`. **Neon, before bootstrapping:** add `.claude/scheduled_tasks.lock` and `.claude/settings.local.json` to `.gitignore`. Both are Claude Code runtime/local files, and the lock file is currently untracked and not ignored.
- The ASan gate in `core/CONTEXT.md` (`make test-asan`) cannot pass on the current macOS toolchain. Add the UBSan + Guard Malloc fallback, or route the ASan gate to `laptop-01` / Linux in `_shared/fleet/`.

## 5. Recommendation to `04_aufhebung` / re-strike
1. **Neon + Carbon decide H1 and H2 now** (vtable `quote` slot; compile seed / twirl instance) and pin the H3 wording. These are the last cheap moment before `HYQ_ABI` is frozen.
2. **Re-strike `core/` (owner: not this auditor)** to fix C1–C13. The acceptance criterion is that `sh core/tests/run_polemos.sh` reports `24 hold, 0 broken` on macOS **and** with `CC=gcc POLEMOS_SAN=address,undefined` on alice3 (`module load ALICE/default GCC/14.3.0`).
3. **Append to `_shared/traps.md`:** (a) silent bit-masking of out-of-range Pauli/op support in referees; (b) wrappers dereferencing failed-item payloads; (c) the ZNE model silently degrading to a linear fit.
4. Re-run a short 03_polemos (re-probe only) after the fix. Then freeze.
