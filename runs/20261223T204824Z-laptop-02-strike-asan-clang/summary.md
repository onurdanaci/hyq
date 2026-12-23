# Run Summary — `20261223T204824Z-laptop-02-strike-asan-clang`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r006-alg-vqe-skqd` · **Commit:** `5cc1627`
- **Exit Code:** `0` · **Walltime:** `9.954s`
- **Command:** `export PATH=/opt/homebrew/opt/llvm/bin:$PATH; CCX=clang; cd ~/hyq_work/qiskit_scaluq_c && CC=$CCX make -C alg test-vqe-skqd 2>&1 | grep -E "^skqd|^vqe|checks|KILL|error" && CC=$CCX make -C alg test-vqe-skqd-asan 2>&1 | grep -E "checks|KILL|ERROR|runtime error|error:"`

## Output Tail (<= 45 lines)

```text
clang -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include tests/test_vqe_skqd.c src/vqls.c src/vqe.c src/skqd.c src/alg_stubs.c ../opt/src/hyq_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_vqe_skqd
skqd 8Q chain (sector 36): E0 -1.7521373543 | SKQD -1.7521373543 |S| 36 err -9.548e-15 Ha resid 1.07e-14
skqd 12Q t-V chain (sector 924, V=10): E0 -2.63420079 | SKQD -2.63401549 |S| 438 err 1.853e-04 Ha resid 7.18e-02 | equal-|S| random control mean err 1.890e+00 (10200x)
skqd chiral X0Y1 - Y0X1: E -2.000000000000000 |S| 2 resid 3.14e-16
skqd complex-hopping 6Q (sector 9, dense path): E0 -1.600058614174 | SKQD -1.600058614174 |S| 9 resid 3.93e-15
skqd complex-hopping 10Q (sector 100, Lanczos path): E0 -3.300544701099 | SKQD -3.300544701099 |S| 100 resid 5.94e-14
vqe 4Q dimerized chain: E0 -5.784556 | trained (exact, 1201 circuits) -5.751208 (err 3.335e-02) | random control best of 1201: -3.994402 (err 1.790e+00)
vqe shots=2000: QWC 603 circuits / 1206000 shots, E -5.7355 +- 0.0177 | per-term 2613 circuits / 5226000 shots, E -5.7181 +- 0.0256
vqe+skqd checks: 68, failures: 0
R006 KILL GATE: PASS
vqe+skqd checks: 68, failures: 0
R006 KILL GATE: PASS
```
