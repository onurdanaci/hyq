pass

r028b-install-and-toc re-strike 1 complete (answers `claude-opus-hitman` audit `1d05b58`: `B1`–`B4` + `§3.1`–`§3.8`; ready for re-audit):
- B1: Table 2.2 GPU row updated to ~60 s warm (57.8 s measured, 71.6 s first run on laptop-01) + fleet timing footnote.
- B2: Documented GNU make predefined CC=cc/CXX=g++ (CC ?= clang is a no-op); FAQ #4 replaced with real fleet error `sim/tests/run_polemos_sim.sh: 11: clang: not found`.
- B3: Path 3B documents MSYS2 producing `build/libhyq.so`/`libqising.so` (PE DLLs auto-found by `_abi.py`); `.dll` rename framed as optional `[BUILD-SPEC ONLY]`.
- B4: DelftBlue Template A unified to `/scratch/$USER/venvs/hyq-hpc/bin/python` + `mkdir -p` for Slurm log dirs in Templates A & B.
- §3.1–§3.8 polish applied across `INSTALL.md` (488L) and `manual/TOC.md` (exact `#` chapter anchors + future tense).
- Verification: `links.py` 2126 files / 4373 links / 0 broken, banned-word scan 0 hits, condescending scan 0 hits, 0 sentences >28 words, 0 paragraphs >4 sentences, all 5 badges intact.
- Note: `hyq_portal.py check --strict` emits 2 false positives on `manual/TOC.md`'s valid GitHub anchors due to `_md_slugs()` stripping inline backticks in `_tools/hyq_portal.py:1953-1960` — flagged to active `r028a` Carbon Polemos auditor.
