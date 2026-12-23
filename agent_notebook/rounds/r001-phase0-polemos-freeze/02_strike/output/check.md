pass

Re-strike complete (H1–H3, C1–C13, and Carbon's 7 ABI/math traps resolved). `make test` (C99/C++17 headers, `test_core`, `test_core_ubsan`, `ctypes` bitwise parity, boundary firewall), `sh core/tests/run_polemos.sh` (`24 hold, 0 broken` under macOS UBSan + Guard Malloc), `alice3` GCC 14.3.0 `make CC=gcc CXX=g++ test-asan` (`pass`) + `POLEMOS_SAN=address,undefined sh core/tests/run_polemos.sh` (`24 hold, 0 broken`), and `_tools/links.py` all exited 0. Ready for Claude Opus Hitman `03_polemos` re-audit.
