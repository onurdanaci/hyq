fail: 4 blocking factual defects in INSTALL.md (see audit.md §2). Each is a small fix.

- B1: Table 2.2 says `make test-gpu && make test-qising-cuda` takes `< 25 s`. Measured on laptop-01 with the GPU idle: 57.8 s warm and 71.6 s first run.
- B2: "Makefile defaults to `CC ?= clang`" is a no-op. GNU make's built-in `CC=cc` wins: plain make uses `cc` on laptop-01. FAQ #4's `make: clang: No such file` is therefore an invented symptom.
- B3: Path 3B sets `HYQ_LIB`/`QISING_LIB` to `.dll` files that the Makefile never produces. MSYS2 builds `build/libhyq.so` / `libqising.so`, which `_abi.py` already auto-finds.
- B4: DelftBlue Template A runs `/scratch/$USER/venvs/hyq-db`, but Step 3 creates `/scratch/$USER/venvs/hyq-hpc`. The job dies under `set -e`.

Everything else holds and was re-verified independently: links, anchors, stubs, banned words, badges, counts, voice, Windows DLL rules, snellius and Pages, and the zero-pip claim on Python 3.9 without numpy.
