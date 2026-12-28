# Unfiltered step logs

Not captured for this run. The host's `/tmp/q026b_*.log` files were overwritten by the follow-up `pydqe2` run on the same host before they were copied.

- `summary.md` holds the full `test_dqe.py` and `dqe_cooling_demo.py` output (both steps print unfiltered).
- For every other suite, `summary.md` holds its final pass/fail line.

This run used the pre-Polemos r026a `alg/src/dqe.c` (`00aabc3`) and the first `py/tests/test_dqe.py` (187 checks, before the mock-provider gate was added). The `pydqe2` run on the same host supersedes it.
