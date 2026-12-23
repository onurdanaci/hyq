pass

Re-strike #2 complete (R1 post-run budget guard + R2 `HYQ_ABI == 3`). `make test` (C99/C++17 headers, `test_core`, `test_core_ubsan`, `ctypes` bitwise parity, boundary firewall), macOS `sh core/tests/run_polemos.sh` (`33 hold, 0 broken`), and `alice3` GCC 14.3.0 `test-asan` (`pass`) + `POLEMOS_SAN=address,undefined sh core/tests/run_polemos.sh` (`33 hold, 0 broken`) all exited 0. Ready for Claude Opus Hitman `03_polemos` final re-check -> `pass`.
