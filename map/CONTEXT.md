# map/CONTEXT — universes and walk rules

## Universes

| Universe | Meaning |
|---|---|
| `live` | Implemented, compiled, and verified against `path:line` in `build/` tests. |
| `leftover` | Read-only prototypes in `seed/`; cite for ideas, never link into production targets. |
| `ghost` | Declared in Phase 1–4 headers (`compile.h`, `sim.h`, `opt.h`, `alg.h`) awaiting their Polemos strike round. |

## Maintenance Rule
During `04_aufhebung` of every round, promote newly implemented `ghost` cards to `live` with commit/date and `path:line` citations, then regenerate cluster indexes via `python3 -I _tools/index.py map/objects/abi map/objects/device map/objects/ising map/processes`.
