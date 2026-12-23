# Run Summary — `20261223T191305Z-laptop-02-restrike-final-asan-clang-builtin`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r002-compile-qiskit-spike` · **Commit:** `7152dd0`
- **Exit Code:** `0` · **Walltime:** `17.1s`
- **Command:** `export PATH=/opt/homebrew/opt/llvm/bin:$PATH && sh ~/hyq_work/probefix/gate.sh clang`

## Output Tail (<= 45 lines)

```text
Homebrew clang version 23.1.7
== built-in Pass 1
clang -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include  -c src/hyq_compile.c -o ../build/hyq_compile.o
clang -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include  tests/test_compile.c ../build/libhyq_compile.a ../build/libhyq_core.a  -lm -o ../build/test_compile
pass1: built-in C99 router (HYQ_HAVE_QISKIT_C undefined)
fold counts synthetic_heron    opt=1: non-virtual 98/294/490, 2Q 30/90/150 (fold 1/3/5)
fold counts synthetic_eagle    opt=1: non-virtual 43/129/215, 2Q 11/33/55 (fold 1/3/5)
fold counts synthetic_ourense  opt=1: non-virtual 77/231/385, 2Q 27/81/135 (fold 1/3/5)
fold counts synthetic_iqm_prx  opt=1: non-virtual 35/105/175, 2Q 10/30/50 (fold 1/3/5)
state sweep: 15360 compiles, worst |dpsi| = 1.304e-14, worst ancilla leak = 4.885e-14
compile checks: 23966066, failures: 0
R002 KILL GATE: PASS
clang -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fno-sanitize-recover=all -I../include -fsanitize=address,undefined  tests/test_compile.c src/hyq_compile.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c  -lm -o ../build/test_compile_asan
pass1: built-in C99 router (HYQ_HAVE_QISKIT_C undefined)
state sweep: 15360 compiles, worst |dpsi| = 1.304e-14, worst ancilla leak = 4.885e-14
compile checks: 23966066, failures: 0
R002 KILL GATE: PASS
== Carbon run_polemos_compile.sh (unmodified, ASan+UBSan)
HOLDS  P01_hw_cal_validation                all bad hw calibrations and npairs overflow rejected
HOLDS  P02_qasm3_inf_nan                    QASM3 rejects Inf, NaN cancellation, and overflow
HOLDS  P03_spectator_trailing_idle          trailing spectator idles 3.70 / 4.07 us, dd2=1
HOLDS  P04_dd_short_and_native              DD fit-check and native QASM3 pulses OK
HOLDS  P05_zyz_near_pi                      zyz near pi accurate across all eps
HOLDS  P06_vrz0_fold_and_s_sdg              vrz=0 fold scaling and S/SDG native_mask OK
CRASH  P07_prx_and_swap_rev                 rc=134 ==77249==ERROR: AddressSanitizer: heap-use-after-free on address 0x6210000025b0 at pc 0x000104418160 bp 0x00016ba14730 sp 0x00016ba14728
HOLDS  P08_twirl_merge_and_flags            twirl opt=0 absorption and post-twirl RZ fusion OK
HOLDS  P09_p1_cache_thrash                  6-tail ZNE batch layout and 2Q fold counts invariant
HOLDS  P10_affine_terms_and_large_theta     10 affine terms & theta=1e5 err=1.11e-16
BUG    P11_path300_and_disconnected         CX(0, 265) on 300q line failed with rc=-1 (path[256] truncation)
HOLDS  P12_fold_max_and_uninit_hash         fold=INT32_MAX rejected cleanly (-1)
polemos_compile probes: 10 hold, 2 broken
== P07/P11 with the two probe defects corrected (ASan+UBSan)
HOLDS: PRX basis and reverse SWAP OK
HOLDS: 300q routing and disconnected error code OK
```
