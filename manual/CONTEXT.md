---
title: "manual — Cozy Onboarding & Learning Ladder"
description: "ICM contract, cozy pedagogical voice summary, relative link depth rules, token budget, and Wave 2 ownership hand-off for manual/00..08"
type: context-contract
status: active
---

# manual — Cozy Onboarding & Learning Ladder (`00`–`08`)

One job: bridge total newcomers, undergrads, researchers, and LLM agents from a first terminal check (`00`) through gate-model workflows (`07`) and the standalone sibling Ising track (`08`), linking forward into `glossary/`, `wiki/01`–`15`, and `wiki/jupyter_tutorials/` `4.1`–`4.17`.

## Inputs

- Master table of contents: [TOC.md](TOC.md)
- Auto-generated folder index: [_index.md](_index.md) (never hand-edit; rebuild with `python3 -I _tools/index.py manual`)
- Setup & platform guide: [INSTALL.md](../INSTALL.md)
- Technical glossary & concept wiki: [glossary/CONTEXT.md](../glossary/CONTEXT.md) · [wiki/CONTEXT.md](../wiki/CONTEXT.md) · [wiki/jupyter_tutorials/CONTEXT.md](../wiki/jupyter_tutorials/CONTEXT.md)
- Honesty & trap contracts: [_shared/honesty-rules.md](../_shared/honesty-rules.md) · [_shared/traps.md](../_shared/traps.md)

Do NOT load: all 9 manual folders simultaneously, raw C/C++/CUDA library `src/` trees, or full `.ipynb` tutorial payloads. Load only `TOC.md` plus the single `manual/0X_*/` folder you need to stay well under the `< 8,000`-token ICM context budget.

## Cozy Pedagogical Voice Summary (`p028` v2 §1.2)

Every lesson in `manual/00`–`08` follows seven warm, beginner-friendly writing rules:

1. **Smart friend at a kitchen table:** open from everyday life before introducing quantum rules; ban condescending phrasing (*"obviously"*, *"trivially"*, *"elementary"*).
2. **Short, breathable rhythm:** aim for `14–18` words per sentence (hard ceiling `28` words outside code/tables) and `<= 4` sentences per paragraph.
3. **Jargon-busting sidebars:** the first time a technical noun appears, explain it right away with a `> **Wait — why does this word exist?**` callout.
4. **Three-beat teaching arc:** Analogy -> one gentle `$$...$$` equation (every letter named) -> tiny `1Q–4Q` (`4–12` spins in `08`) live Python snippet (`< 10 s` CPU).
5. **`"Try breaking it on purpose!"` checkpoint:** one safe `try / except` example per lesson showing C99 validation catching bad inputs cleanly.
6. **`"You just leveled up!"` recap:** three crisp bullets naming the new skill earned and the next two doors open.
7. **`"For LLM Agents Reading This"` summary block:** top-of-lesson callout stating `level`, `est_tokens`, `track`, verified entry symbols, and hard invariants (`ExitStack`, honesty flags, `hyq`/`qising` firewall).

## Relative Link Depth Table

Follow these exact relative prefixes so every link works on GitHub.com and passes `_tools/links.py`:

| Target | From `manual/TOC.md` (depth `1`) | From `manual/0X_<slug>/*.md` (depth `2`) |
|---|---|---|
| Sibling lesson `lesson.md` | `00_install_and_doctor/lesson.md` | `../01_qubits_gates_and_first_circuit/lesson.md` |
| Master TOC | `TOC.md` | `../TOC.md` |
| Root `INSTALL.md` | `../INSTALL.md` | `../../INSTALL.md` |
| Glossary card | `../glossary/<card>.md` | `../../glossary/<card>.md` |
| Wiki chapter | `../wiki/<chapter>.md` | `../../wiki/<chapter>.md` |
| Research tutorial | `../wiki/jupyter_tutorials/<file>.ipynb` | `../../wiki/jupyter_tutorials/<file>.ipynb` |
| Runnable example | `../examples/<file>.py` | `../../examples/<file>.py` |
| Hardware config | `../hardware_configs/<record>/hardware.json` | `../../hardware_configs/<record>/hardware.json` |

## Sibling Firewall & Honesty Rules

- `manual/00`–`07` cover `hyq` (`HYQ_ABI = 3`) and assert `"qising" not in sys.modules`.
- `manual/08_sibling_ising_qubo_dwave` covers standalone `qising` (`QISING_ABI = 1`) and asserts `"hyq" not in sys.modules`.
- All algorithm and simulator lessons report `flag_names`, `qpu_equivalent`, and `Cost`, and close every C-backed handle with `contextlib.ExitStack`.
- Every file under `manual/` must pass `_tools/check_boundaries.py` and keep zero banned application-domain nouns.

## Wave 1 -> Wave 2 Ownership Hand-Off (`Q6`)

In `r028b`, all nine folders `00_install_and_doctor/` through `08_sibling_ising_qubo_dwave/` start as valid `status: stub` scaffolds (minimal `CONTEXT.md`, `lesson.md`, and 0-cell `nbformat: 4` `lesson.ipynb`) so every link in `TOC.md` resolves cleanly right away. At `r028b` `04_aufhebung`, file ownership transfers explicitly:

- `manual/00_install_and_doctor/` .. `manual/04_error_mitigation_and_inspection/` -> **`r028c`** writers (`W0`..`W4`)
- `manual/05_optimizers_and_config_files/` .. `manual/08_sibling_ising_qubo_dwave/` -> **`r028d`** writers (`W5`..`W8`)

## Check

Run `python3 -I _tools/index.py manual`, `python3 -I _tools/links.py`, and `python3 -B _tools/check_boundaries.py` (`0` errors, `0` broken links, `< 8,000` tokens per single-lesson load).
