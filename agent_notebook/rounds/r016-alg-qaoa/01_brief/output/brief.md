# `r016-alg-qaoa` — `01_brief` (Carbon Pre-Vetted)

- **Owner:** Orchestrator (Neon) + Carbon (High) · **Assigned `02_strike`:** Claude Opus Hitman · **Auditor `03_polemos`:** Carbon
- **Hard Constraint:** **ZERO edits** to frozen `HYQ_ABI = 3` headers (`include/hyq/{core,device,opt,compile,sim,alg}.h`), `py/hyq/_abi.py`'s 30/30 struct check, or existing `core/`, `compile/`, `sim/`, `opt/`, `cal/` sources.
- **Allowed Deliverables:** additive `include/hyq/qaoa.h` (`#include`ing **only** `"core.h"` and `"opt.h"` — pure C99 & C++17 clean!), `alg/src/qaoa.c`, `alg/tests/test_qaoa.c` (+ `alg/Makefile`, `alg/CMakeLists.txt`), root `Makefile` & `CMakeLists.txt` wiring (`alg/src/qaoa.c` into `libhyq.{dylib,so}`), `py/hyq/algorithms.py` (+ export in `py/hyq/__init__.py` and `py/tests/test_qaoa.py`), run records in `runs/`, and `02_strike/output/{strike-report.md,check.md}`.
- **Boundary Firewall:** `alg/` may `#include` only `core.h`, `opt.h`, `alg.h`, `qaoa.h`, and standard C/math headers (zero `device.h`, `compile.h`, `sim.h`, `cal.h`, `Python.h`, banned domain words).
- **Fleet:** Verify on Air (UBSan, NO ASan — Trap #23), `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`, GCC 11.4 + ASan+UBSan+LSan), `laptop-02` (`danac001@surf-macbookpro`, AppleClang 21 + ASan+UBSan). **NEVER use `snellius`.**

---

## 1. Additive C99 Public API (`include/hyq/qaoa.h`)

```c
enum {
    HYQ_QAOA_MIXER_X       = 1, /* |+>^n init + sum_q RX(2 * beta_l) */
    HYQ_QAOA_MIXER_XY_RING = 2  /* Hamming-weight-preserving XY ring from init_bitstring */
};

typedef struct {
    size_t   struct_size;
    int32_t  depth_p;             /* >= 1 (default: 2) */
    int32_t  mixer_kind;          /* HYQ_QAOA_MIXER_X | HYQ_QAOA_MIXER_XY_RING (default: X) */
    uint64_t init_bitstring;      /* initial computational state for XY_RING (ignored for X) */
    uint64_t shots_per_eval;      /* 0 => analytic exact expectation; >0 => shot-sampled */
    uint64_t final_sample_shots;  /* 0 => skip final HYQ_COUNTS decode; >0 => decode best bitstring */
    uint64_t seed;                /* keyed deterministic seed */
} hyq_qaoa_options;

void     hyq_qaoa_options_init(hyq_qaoa_options *opts);
hyq_alg *hyq_qaoa_new(int32_t nqubits, const hyq_observable *cost_H,
                      const hyq_qaoa_options *opts, hyq_opt *opt);
double   hyq_qaoa_eval_cost(int32_t nqubits, const hyq_observable *cost_H, uint64_t bitstring);
```

- **Strict Validation:** Reject `nqubits < 1 || nqubits > 62`, `!cost_H || cost_H->nterms == 0 || !cost_H->terms`, `!opts || opts->struct_size != sizeof(hyq_qaoa_options)`, `depth_p < 1`, invalid `mixer_kind`, `!opt`, any non-diagonal term (`term.x != 0`), any out-of-range bit (`(term.z >> nqubits) != 0`, Trap #19), non-finite `term.coeff`, or `(mixer_kind == XY_RING && (init_bitstring >> nqubits) != 0)` by returning `NULL` (and for `XY_RING` on `nqubits == 1`, handle cleanly or reject with `NULL`).
- **`hyq_qaoa_eval_cost`:** Classical diagonal evaluation $C(z) = \sum_t c_t (-1)^{\mathrm{popcount}(z \mathbin{\&} z_t)}$ (return `NAN` if inputs invalid / non-diagonal / out-of-range).
- **`hyq_report.values` (`nvalues = 3 + 2 * depth_p`, `allow_nan = False` safe!):**
  - `values[0]` = `best_expected_cost` (finite!)
  - `values[1]` = `(double)best_sampled_bitstring` (`-1.0` if `final_sample_shots == 0`, else the observed bitstring minimizing `hyq_qaoa_eval_cost` over the final `HYQ_COUNTS` histogram!)
  - `values[2]` = `best_sampled_cost` (`0.0` if `final_sample_shots == 0` so `allow_nan = False` stays safe, or `hyq_qaoa_eval_cost(..., best_sampled_bitstring)`)
  - `values[3 .. 3 + p - 1]` = `gamma_best[0..p-1]`
  - `values[3 + p .. 3 + 2*p - 1]` = `beta_best[0..p-1]`
- **`hyq_report.error`:** When `shots_per_eval == 0`, `0.0`; when `shots_per_eval > 0`, `sqrt(max(0.0, var_best))` (reject missing `r->var` or non-finite `mean`/`var` per Trap #31!). Validate `HYQ_COUNTS` completely per Trap #31 (`nkeys == 0`, `!keys`, `!counts`, out-of-range keys, overflow-safe sum `== final_sample_shots`). Check `status < 0` before dereferencing result pointers (Trap #20).

---

## 2. Circuit Lowering (`nparams = 2 * p`: `gamma[0..p-1]`, `beta[0..p-1]`)

- Strip identity offset `(x == 0 && z == 0)` classically into `e_const` and add once at the end (avoids IEEE-754 summation drift on flat valleys!).
- Initialize:
  - `HYQ_QAOA_MIXER_X`: `H` on every qubit `0..nqubits-1`.
  - `HYQ_QAOA_MIXER_XY_RING`: `X` on every qubit `q` with `(init_bitstring >> q) & 1`.
- For each layer `l = 0..p-1`:
  - **Cost unitary $e^{-i \gamma_l H_C}$:**
    - Weight-1 `c Z_q` -> `HYQ_RZ(q, param = l, scale = 2.0 * c)`
    - Weight-2 `c Z_a Z_b` -> `HYQ_RZZ(a, b, param = l, scale = 2.0 * c)`
    - Weight-$\ge 3$ `c Z_S` -> CNOT parity ladder into highest bit `t`, `HYQ_RZ(t, param = l, scale = 2.0 * c)`, reverse CNOT ladder.
  - **Mixer unitary $e^{-i \beta_l H_M}$:**
    - `HYQ_QAOA_MIXER_X`: `HYQ_RX(q, param = p + l, scale = 2.0)` for `q = 0..nqubits-1`.
    - `HYQ_QAOA_MIXER_XY_RING`: Even-then-odd ring bonds `(q, (q + 1) % nqubits)` implementing $e^{-i \beta_l \frac{1}{2}(X_a X_b + Y_a Y_b)}$ (standard `XX+YY` decomposition conserving Hamming weight `popcount(z)` identically — e.g., `CX(b, a)`/`RY`/`RZ` or `S`/`H`/`RZZ` pair! Verify numerically to `< 1e-14` that Hamming weight is strictly preserved on all `nqubits >= 2`!).
- **Content-hash `hyq_circuit.id`** (Trap #35) and scrub unused `hyq_op.a[]` slots (`param = -1`, Trap #35/#39).
- Use `cost_H` directly (non-identity diagonal terms all commute in $Z$ basis -> single `HYQ_AVERAGES` circuit per eval!).
- Copy `hyq_report` cleanly, propagate `HYQ_FLAG_*` bitwise OR across evaluations, and check `opt->best() < 0` + finite `th_best`.

---

## 3. Python Wrapper (`py/hyq/algorithms.py` + `py/hyq/__init__.py`)

- Pure stdlib + `ctypes`, matching existing `VQE`/`SKQD`/`HHL` conventions: `QAOA(nqubits, cost_H, opt, *, depth_p=2, mixer_kind=HYQ_QAOA_MIXER_X, init_bitstring=0, shots_per_eval=0, final_sample_shots=0, seed=1)` + `HYQ_QAOA_MIXER_X`, `HYQ_QAOA_MIXER_XY_RING`, `qaoa_eval_cost(nqubits, cost_H, bitstring)` exported from `py/hyq/__init__.py`.
- Enforce **Trap #38** borrow-counting (`_retain`/`_release` on `opt`), reject `bool`/`float`/`str` ints and negative/overflow `uint64_t` values.
- Do NOT break `py/hyq/_abi.py`'s frozen `30/30` struct check or `test_py_bindings.py` (`149/0`).

---

## 4. Quantitative Kill Gates

1. **8Q Weighted Frustrated Max-Cut (Möbius Ladder $M_8$, `w_ring=1.0, w_diag=1.4`, `p = 2, 3`, `HYQ_QAOA_MIXER_X`):**
   - Exact energy / approx ratio vs true minimum $C_{\min}$: **`ratio >= 0.88`** (`(C_max - E) / (C_max - C_min)` or exact expected cut / max cut!), **optimal cut decoded** (`final_sample_shots = 1024`), decisively beating uniform random and `p = 0` (`<H_C> = 0` / identity offset).
2. **8Q Exact-Cover / 1-in-3 SAT (`p = 3`, unique zero-energy solution `C(z^*) == 0.0`):**
   - Decodes exact **`C(z^*) == 0.0`** under both `HYQ_QAOA_MIXER_X` and Hamming-weight-preserving `HYQ_QAOA_MIXER_XY_RING` (starting from a feasible-weight `init_bitstring`).
3. **Constrained `XY_RING` Hamming-weight conservation & unit tests:**
   - Verify exact Hamming-weight conservation across all `nqubits in {2, 3, 4, 8}`, `1Q..4Q` exact statevector parity (`RZ`/`RZZ`/CNOT-ladder), non-diagonal / out-of-range / malformed `HYQ_COUNTS` / `var == NULL` / Trap #20/#31/#35 rejections, deterministic bitwise replay at same `seed`.
4. **3-Host Sanitizers & Regressions:**
   - `alg` tests (`test_qaoa` + existing `alg` suites), `py/tests/test_qaoa.py`, `make test`, `make -C sim test`, `make -C cal test`, and `make test-py` (`149/0`) all pass cleanly under UBSan (Air) and ASan+UBSan+LSan (`laptop-01`, `laptop-02`). `links.py` `0 broken`, `check_boundaries.py` `pass`, zero edits to frozen `HYQ_ABI = 3` headers.
