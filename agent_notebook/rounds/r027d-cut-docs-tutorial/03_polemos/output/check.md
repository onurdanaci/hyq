fail: 0 BLOCKER, 2 MEDIUM, 3 NIT (claude-opus-hitman reciprocal audit of bb71a8c; details and reproduction in audit.md)

- MEDIUM-01: all 42 `include/hyq/cut.h` citations in `map/objects/abi/hyq-cut.md` point at the wrong line, so 91/133 are correct, not "133 exact, 0 bad". 41 are 3 lines low; the mux citation is on the continuation line. Example: `hyq_forge_options_init` is cited as cut.h:235 (blank) but declared at 232; `hyq_forge_options` is cited as 128..142 but spans 125..139. All .c / .py / cut_internal.h citations are exact.
- MEDIUM-02: the Tutorial 4.17 G7 section presents a frozen JSON literal, from an untracked laptop-01 `/tmp` script, as a live GPU check.
  - Under `HYQ_USE_GPU=1` the only GPU computation is <Z x Z x Z x Z> on a GHZ-type state. That value is +1 for every angle, so the check cannot detect a GPU error.
  - Cell 20 asserts the G7 kill gate on the literal, so that gate cannot fail.
  - The markdown says the cell "re-runs the live parity check automatically", and it does not.
  - The numbers are genuine (they equal the r027c laptop-01 records); the defect is provenance and the impossible-to-fail assertion.
  - Fix: compute G7 live with `cut_forge_workflows.probe` when USE_GPU, or label the table as recorded with a runs/ link and remove it from the assertions; use an amplitude-dependent quick check.
- NIT-01: `decode_flags` is never called, so no flags or cost are shown.
- NIT-02: the W2 "random best-cost = 0.1919" is the fidelity of the best-cost draw; the notebook says 5.09x, wiki/15 says 5.10x.
- NIT-03: wiki/15 §2.6 says "variance" where it means shots; "r027d Wave 2 in progress" will go stale.
- What holds:
  - wiki/15 Track (a) and (b) algebra re-derived.
  - Murris G4.1 / G4.2 / branch-swap values reproduced by an independent dense calculation (-2.0, -1.1180339887, -2.2360679775, -0.6708203932).
  - All §5 live numbers match the r027c run records.
  - Glossary: 27 enums, 7 sizes and 75 offsets, 0 mismatches.
  - Notebook re-executed on Air (18 s, output identical, 204/204 handles) and on laptop-01 with HYQ_USE_GPU=1 (27 s, 207/207 handles; runs/20261228T203210Z-laptop-01-tutorial-4-17-gpu-exec-polemos).
  - Scope clean; HYQ_ABI = 3 untouched; boundaries and links clean.
