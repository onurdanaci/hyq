# Run Summary — `20261224T085602Z-laptop-01-strike-gcc-testpy`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r013-sim-superop-2n` · **Commit:** `75ef584`
- **Exit Code:** `0` · **Walltime:** `15.9s`
- **Command:** `set -o pipefail; make test-py 2>&1 | tail -1 && LD_LIBRARY_PATH=build python3 -I build_py_superop_smoke.py`

## Output Tail (<= 45 lines)

```text
py_bindings checks: 149, failures: 0
py HHL via real Compiler on synthetic-heron-14q: |SUPEROP-DM| 2.74e-14 |SUPEROP-PTM| 2.11e-14; noiseless |SUPEROP-NATIVE_SV| 8.80e-14; survival 0.148443
PY SUPEROP SMOKE: PASS
```
