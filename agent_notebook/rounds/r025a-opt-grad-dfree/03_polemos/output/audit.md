# `r025a-opt-grad-dfree` — `03_polemos` `RE-AUDIT #2` (`00ddf3f` + `ee800a2`)

**Auditor:** Cold `Gemini Carbon (High)` (`aa677aa5-c9ec-4103-b398-320d9971dcb2`), read-only  
**Audit Progression:** `AUDIT #1` (`ee6d6cc`) `FAIL (4/3/4)` → `RE-AUDIT #1` (`94f34a1`) `FAIL (1/0/2)` → **`RE-AUDIT #2` (`00ddf3f` + `ee800a2`) `PASS (0/0/0)`**.

## Resolved Items (`RE-AUDIT #2`)
1. **`RA1-B1` (`opt/src/grad_opt.c:525-534`, `include/hyq/opt_ext.h:110-118`, `opt/tests/test_opt_ext.c:949-985`) — RESOLVED:** `lb_dir_bounded` sets `th = fmin(s->sig, 1.0)` at `s->cnt == 0` with the 8-ULP Cauchy floor. Verified dynamically: `0.5*x^2` at `x0=1e20` on `[-1e30,1e30]` converges in `1` iter (`B1_RC=0`, `xb=0`); `B4a` `|xb-x*|=0` in `2` iters; `B4b` `1e-200` scale `xb=1` in `1` iter; 10D box-Rosenbrock restored from `60` to `29` iters (`Air`/`laptop-02`; `30` `laptop-01`). All `6/6` earlier probes clean.
2. **`RA1-N1` (`opt/src/grad_opt.c:643, 717`, `opt/tests/test_opt_ext.c:987-1000`) — RESOLVED:** `th = yty / sty;` moved below `!(sty > 0.0)` (`FE_INVALID == 0`); `(dot(s->wb, s->z, kk) / th) / th` avoids `th * th` overflow/underflow.
3. **`RA1-N2` (`r025a/02_strike/output/{check.md, strike-report.md}`, `runs/20261227T210733Z*`/`35Z*`/`37Z*`) — RESOLVED:** Strike artifacts and all 3 fleet run records refreshed and committed cleanly (`test_opt_ext 68/0`, `ctest 3/3`).

## Regression Gates
- Frozen `HYQ_ABI = 3` headers (`core.h`, `device.h`, `opt.h`, `compile.h`, `sim.h`, `alg.h`), `include/qising/`, `ising/`, `py/qising/`, and the 6 dirty `.gitkeep`s untouched.
- `python3 -B _tools/check_boundaries.py`: `pass`
- `python3 -B _tools/links.py`: `1697 files, 3256 links and inputs checked, 0 broken`

Verdict: **PASS (0/0/0)**
