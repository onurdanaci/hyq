# Run Summary — `20261223T222125Z-laptop-02-restrike1-clang`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r007-alg-rtqkls` · **Commit:** `cb1841b`
- **Exit Code:** `1` · **Walltime:** `93.519s`
- **Command:** `export PATH=/opt/homebrew/opt/llvm/bin:$PATH && cd ~/hyq_work/qiskit_scaluq_c && export CC=clang && make -C alg test-rtqkls CC=clang 2>&1 | grep -E 'error|warning|FAIL|checks|GATE|scale|cutoff 0' ; make -C alg test-rtqkls-asan CC=clang 2>&1 | grep -E 'error|ERROR|runtime|FAIL|checks|GATE' ; mkdir -p build && $CC -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iinclude alg/tests/test_polemos_rtqkls.c alg/src/*.c opt/src/hyq_opt.c core/src/hyq_run.c core/src/ref_sim.c core/src/wrappers.c -lm -o build/pol_rtqkls_asan && build/pol_rtqkls_asan 2>&1 | grep -E "BROKEN|polemos rtqkls|ERROR|runtime error"`

## Output Tail (<= 45 lines)

```text
clang -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include tests/test_rtqkls.c src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c ../opt/src/hyq_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_rtqkls
rtqkls scale 1e+00 : true resid 9.414122502940e-03 (reported 9.414122503694e-03)
rtqkls scale 1e-200: true resid 9.414122502940e-03 (reported 9.414122503605e-03)
rtqkls scale 1e+200: true resid 9.414122502940e-03 (reported 9.414122503759e-03)
rtqkls cutoff 0, A = diag(1, 3e-7), K = 2: true resid 5.099e-03 (reported 0.000e+00)
rtqkls checks: 95, failures: 0
R007 KILL GATE: PASS
clang -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -I../include tests/test_rtqkls.c src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c ../opt/src/hyq_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -lm -o ../build/test_rtqkls_asan
rtqkls checks: 95, failures: 0
R007 KILL GATE: PASS

--- STDERR ---
duplicate symbol '_hyq_hhl_options_init' in:
    /private/var/folders/8s/tyzv94fj19dc9xmm61bvf0nr0000gp/T/alg_stubs-420a6f.o
    /private/var/folders/8s/tyzv94fj19dc9xmm61bvf0nr0000gp/T/hhl-6029ec.o
duplicate symbol '_hyq_qkernel_new' in:
    /private/var/folders/8s/tyzv94fj19dc9xmm61bvf0nr0000gp/T/alg_stubs-420a6f.o
    /private/var/folders/8s/tyzv94fj19dc9xmm61bvf0nr0000gp/T/qkernel-66b422.o
duplicate symbol '_hyq_rtqkls_options_init' in:
    /private/var/folders/8s/tyzv94fj19dc9xmm61bvf0nr0000gp/T/alg_stubs-420a6f.o
    /private/var/folders/8s/tyzv94fj19dc9xmm61bvf0nr0000gp/T/rtqkls-59c811.o
duplicate symbol '_hyq_rtqkls_new' in:
    /private/var/folders/8s/tyzv94fj19dc9xmm61bvf0nr0000gp/T/alg_stubs-420a6f.o
    /private/var/folders/8s/tyzv94fj19dc9xmm61bvf0nr0000gp/T/rtqkls-59c811.o
duplicate symbol '_hyq_hhl_new' in:
    /private/var/folders/8s/tyzv94fj19dc9xmm61bvf0nr0000gp/T/alg_stubs-420a6f.o
    /private/var/folders/8s/tyzv94fj19dc9xmm61bvf0nr0000gp/T/hhl-6029ec.o
duplicate symbol '_hyq_qkernel_options_init' in:
    /private/var/folders/8s/tyzv94fj19dc9xmm61bvf0nr0000gp/T/alg_stubs-420a6f.o
    /private/var/folders/8s/tyzv94fj19dc9xmm61bvf0nr0000gp/T/qkernel-66b422.o
ld: 6 duplicate symbols
clang: error: linker command failed with exit code 1 (use -v to see invocation)
```
