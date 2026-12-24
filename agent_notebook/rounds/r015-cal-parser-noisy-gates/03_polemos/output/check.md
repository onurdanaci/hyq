fail: r015 03_polemos FAIL on 060e6e5 — 3 BLOCKERs (BLOCKER-01 float-cast-overflow UB in jint() on manifest binary_bytes=9223372036854775808; BLOCKER-02 unsequenced ferror(f)|(fclose(f)!=0) UAF; BLOCKER-03 DIRECT_PTM eps==1.0 breaks save/load & Compiler) + 3 MEDIUMs (O(f) fold_product cap, Heron rzz/rx & CSV parsing gaps, py int(twirled)/nfolds). Fleet baseline 474/0 + 48,552/0 + 149/0 + 54/0, 133Q load 14.15-19.05 ms clean.

Report: [audit.md](audit.md)
