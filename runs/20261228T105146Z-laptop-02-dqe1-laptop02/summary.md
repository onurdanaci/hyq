# Run Summary — `20261228T105146Z-laptop-02-dqe1-laptop02`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r026a-alg-dqe` · **Commit:** `2ad6341`
- **Exit Code:** `2` · **Walltime:** `15.962s`
- **Command:** `sh ~/hyq_work/r026a_l2.sh`

## Output Tail (<= 45 lines)

```text
[dqe] test_dqe: 146 passed, 0 failed
[dqe-asan] FAILED rc=2
cc -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -I../include tests/test_dqe.c src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c src/qaoa.c src/shadows.c src/primitives.c src/ansatz.c src/qkernel_ext.c src/qse.c src/vqd.c src/qng_varqite.c src/shadow_adapt.c src/psr_grad.c src/qnspsa_rotosolve.c src/dqe.c ../opt/src/hyq_opt.c ../opt/src/cmaes_cobyla.c ../opt/src/grad_opt.c ../opt/src/dfree_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_dqe_asan
../build/test_dqe_asan
==22247==AddressSanitizer: detect_leaks is not supported on this platform.
make: *** [test-dqe-asan] Abort trap: 6
```
