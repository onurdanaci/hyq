# Run Summary — `20261225T230819Z-laptop-01-adaptive-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r023c-alg-qng-adapt` · **Commit:** `aafb973`
- **Exit Code:** `1` · **Walltime:** `42.011s`
- **Command:** `export PATH=/usr/local/cuda/bin:$PATH; HYQ_ASAN=1 CMAKE=$HOME/hyq_work/cmkvenv/bin CMAKE_TARGETS='hyq_shared test_adaptive' CTEST_ARGS='-R adaptive' sh ~/hyq_work/r023c_gates.sh python3`

## Output Tail (<= 45 lines)

```text
/tmp/r023c_cmk_171744/alg/RelWithDebInfo/test_adaptive
/tmp/r023c_cmk_171744/alg/RelWithDebInfo/test_adaptive
/tmp/r023c_cmk_171744/alg/Deployment/test_adaptive
/tmp/r023c_cmk_171744/alg/Deployment/test_adaptive
/tmp/r023c_cmk_171744/alg/Development/test_adaptive
/tmp/r023c_cmk_171744/alg/Development/test_adaptive
tmp/r023c_cmk_171744/alg/test_adaptive
tmp/r023c_cmk_171744/alg/test_adaptive
tmp/r023c_cmk_171744/alg/Release/test_adaptive
tmp/r023c_cmk_171744/alg/Release/test_adaptive
tmp/r023c_cmk_171744/alg/Debug/test_adaptive
tmp/r023c_cmk_171744/alg/Debug/test_adaptive
tmp/r023c_cmk_171744/alg/MinSizeRel/test_adaptive
tmp/r023c_cmk_171744/alg/MinSizeRel/test_adaptive
tmp/r023c_cmk_171744/alg/RelWithDebInfo/test_adaptive
tmp/r023c_cmk_171744/alg/RelWithDebInfo/test_adaptive
tmp/r023c_cmk_171744/alg/Deployment/test_adaptive
tmp/r023c_cmk_171744/alg/Deployment/test_adaptive
tmp/r023c_cmk_171744/alg/Development/test_adaptive
tmp/r023c_cmk_171744/alg/Development/test_adaptive
Unable to find executable: /tmp/r023c_cmk_171744/alg/test_adaptive
1/1 Test #20: alg_adaptive_kill_gate ...........***Not Run   0.00 sec
0% tests passed, 1 tests failed out of 1
	 20 - alg_adaptive_kill_gate (Not Run)
STEP FAILED (rc 8): sh -c cd '/tmp/r023c_cmk_171744' && '/home/odanaci/hyq_work/cmkvenv/bin/ctest' -R adaptive
tmp/r023c_cmk_171744/alg/Deployment/test_adaptive
tmp/r023c_cmk_171744/alg/Development/test_adaptive
tmp/r023c_cmk_171744/alg/Development/test_adaptive
Unable to find executable: /tmp/r023c_cmk_171744/alg/test_adaptive
1/1 Test #20: alg_adaptive_kill_gate ...........***Not Run   0.00 sec

0% tests passed, 1 tests failed out of 1

Total Test time (real) =   0.00 sec

The following tests FAILED:
	 20 - alg_adaptive_kill_gate (Not Run)
Errors while running CTest
Output from these tests are in: /tmp/r023c_cmk_171744/Testing/Temporary/LastTest.log
Use "--rerun-failed --output-on-failure" to re-run the failed cases verbosely.
All library #include boundaries and domain-word firewalls verified clean.
2157 files, 2500 links and inputs checked, 1 broken
links: only Air-absolute targets unresolved on this host:
blueprint.md: /Users/odanaci/.gemini/antigravity/brain/6e9004ab-4024-4fd7-9100-a5b01e384916/architecture_loop.png
r023c gates rc=1
```
