# Run Summary — `20261223T191431Z-laptop-02-restrike-final2-asan-clang-qiskit`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r002-compile-qiskit-spike` · **Commit:** `7152dd0`
- **Exit Code:** `0` · **Walltime:** `46.963s`
- **Command:** `export PATH=/opt/homebrew/opt/llvm/bin:$PATH && sh ~/hyq_work/probefix/gate.sh clang $HOME/hyq_work/deps/qiskit-2.6.3/dist/c`

## Output Tail (<= 45 lines)

```text
Homebrew clang version 23.1.7
== Qiskit C path: /Users/danac001/hyq_work/deps/qiskit-2.6.3/dist/c
clang -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include -DHYQ_HAVE_QISKIT_C=1 -I/Users/danac001/hyq_work/deps/qiskit-2.6.3/dist/c/include -c src/hyq_compile.c -o ../build/hyq_compile.o
clang -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include -DHYQ_HAVE_QISKIT_C=1 -I/Users/danac001/hyq_work/deps/qiskit-2.6.3/dist/c/include tests/test_compile.c ../build/libhyq_compile.a ../build/libhyq_core.a -L/Users/danac001/hyq_work/deps/qiskit-2.6.3/dist/c/lib -lqiskit -Wl,-rpath,/Users/danac001/hyq_work/deps/qiskit-2.6.3/dist/c/lib -lm -o ../build/test_compile
pass1: Qiskit C qk_transpile (HYQ_HAVE_QISKIT_C=1)
fold counts synthetic_heron    opt=1: non-virtual 62/186/310, 2Q 18/54/90 (fold 1/3/5)
fold counts synthetic_eagle    opt=1: non-virtual 26/78/130, 2Q 5/15/25 (fold 1/3/5)
fold counts synthetic_ourense  opt=1: non-virtual 50/150/250, 2Q 16/48/80 (fold 1/3/5)
fold counts synthetic_iqm_prx  opt=1: non-virtual 32/96/160, 2Q 10/30/50 (fold 1/3/5)
state sweep: 15360 compiles, worst |dpsi| = 3.539e-14, worst ancilla leak = 2.065e-14
compile checks: 17016488, failures: 0
R002 KILL GATE: PASS
clang -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fno-sanitize-recover=all -I../include -fsanitize=address,undefined -DHYQ_HAVE_QISKIT_C=1 -I/Users/danac001/hyq_work/deps/qiskit-2.6.3/dist/c/include tests/test_compile.c src/hyq_compile.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -L/Users/danac001/hyq_work/deps/qiskit-2.6.3/dist/c/lib -lqiskit -Wl,-rpath,/Users/danac001/hyq_work/deps/qiskit-2.6.3/dist/c/lib -lm -o ../build/test_compile_asan
pass1: Qiskit C qk_transpile (HYQ_HAVE_QISKIT_C=1)
state sweep: 15360 compiles, worst |dpsi| = 3.539e-14, worst ancilla leak = 2.065e-14
compile checks: 17016488, failures: 0
R002 KILL GATE: PASS
== Carbon run_polemos_compile.sh (unmodified, ASan+UBSan)
HOLDS  P01_hw_cal_validation                all bad hw calibrations and npairs overflow rejected
HOLDS  P02_qasm3_inf_nan                    QASM3 rejects Inf, NaN cancellation, and overflow
HOLDS  P03_spectator_trailing_idle          trailing spectator idles 3.74 / 4.04 us, dd2=1
HOLDS  P04_dd_short_and_native              DD fit-check and native QASM3 pulses OK
HOLDS  P05_zyz_near_pi                      zyz near pi accurate across all eps
HOLDS  P06_vrz0_fold_and_s_sdg              vrz=0 fold scaling and S/SDG native_mask OK
CRASH  P07_prx_and_swap_rev                 rc=134 ==77623==ERROR: AddressSanitizer: heap-use-after-free on address 0x6210000115b0 at pc 0x000102929020 bp 0x00016d5086f0 sp 0x00016d5086e8
HOLDS  P08_twirl_merge_and_flags            twirl opt=0 absorption and post-twirl RZ fusion OK
HOLDS  P09_p1_cache_thrash                  6-tail ZNE batch layout and 2Q fold counts invariant
HOLDS  P10_affine_terms_and_large_theta     10 affine terms & theta=1e5 err=1.11e-16
BUG    P11_path300_and_disconnected         CX(0, 265) on 300q line failed with rc=-1 (path[256] truncation)
HOLDS  P12_fold_max_and_uninit_hash         fold=INT32_MAX rejected cleanly (-1)
polemos_compile probes: 10 hold, 2 broken
== P07/P11 with the two probe defects corrected (ASan+UBSan)
HOLDS: PRX basis and reverse SWAP OK
BUG: disconnected CX(0,2) returned 0 instead of HYQ_E_UNSUPPORTED (-2)
```
