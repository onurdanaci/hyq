# Run Summary — `20261227T200836Z-laptop-01-grad-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r025b-alg-psr-qnspsa-rotosolve` · **Commit:** `29693a2`
- **Exit Code:** `2` · **Walltime:** `347.925s`
- **Command:** `sh ~/hyq_work/r025b_l1.sh`

## Output Tail (<= 45 lines)

```text
[grad] test_grad: 257 passed, 0 failed
[grad-asan] FAILED rc=2

Indirect leak of 24 byte(s) in 1 object(s) allocated from:
    #0 0x7e50b04b4a57 in __interceptor_calloc ../../../../src/libsanitizer/asan/asan_malloc_linux.cpp:154
    #1 0x58b9e9a17cf5 in hyq_psr_opt_new src/psr_grad.c:993
    #2 0x58b9e9916315 in gate3 tests/test_grad.c:573
    #3 0x58b9e9920f2d in main tests/test_grad.c:906
    #4 0x7e50af829d8f in __libc_start_call_main ../sysdeps/nptl/libc_start_call_main.h:58

Indirect leak of 12 byte(s) in 1 object(s) allocated from:
    #0 0x7e50b04b4a57 in __interceptor_calloc ../../../../src/libsanitizer/asan/asan_malloc_linux.cpp:154
    #1 0x58b9e9a17624 in hyq_psr_opt_new src/psr_grad.c:981
    #2 0x58b9e9916315 in gate3 tests/test_grad.c:573
    #3 0x58b9e9920f2d in main tests/test_grad.c:906
    #4 0x7e50af829d8f in __libc_start_call_main ../sysdeps/nptl/libc_start_call_main.h:58

Indirect leak of 12 byte(s) in 1 object(s) allocated from:
    #0 0x7e50b04b4a57 in __interceptor_calloc ../../../../src/libsanitizer/asan/asan_malloc_linux.cpp:154
    #1 0x58b9e9a175b8 in hyq_psr_opt_new src/psr_grad.c:981
    #2 0x58b9e9916315 in gate3 tests/test_grad.c:573
    #3 0x58b9e9920f2d in main tests/test_grad.c:906
    #4 0x7e50af829d8f in __libc_start_call_main ../sysdeps/nptl/libc_start_call_main.h:58

SUMMARY: AddressSanitizer: 79024 byte(s) leaked in 170 allocation(s).
make: *** [Makefile:203: test-grad-asan] Error 1
make: Leaving directory '/home/odanaci/hyq_work/qiskit_scaluq_c/alg'
```
