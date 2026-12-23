# Run Summary — `20261223T174637Z-laptop-02-strike-test-asan-clang21`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r002-compile-qiskit-spike` · **Commit:** `a12842d`
- **Exit Code:** `0` · **Walltime:** `33.762s`
- **Command:** `make -C compile clean >/dev/null; make -C compile test && make -C compile test-asan && make -C compile clean >/dev/null && QISKIT_C_ROOT=$HOME/hyq_work/deps/qiskit-2.6.3/dist/c make -C compile test-asan`

## Output Tail (<= 45 lines)

```text
delay[0.87924999999999998us] q[2];
y q[2];
delay[0.43962499999999999us] q[2];
rz(3.1415926535897931) q[2];
sx q[2];
rz(3.1415926535897931) q[2];
delay[0.35800000000000032us] q[0];
rz(1.5707963267948966) q[0];
sx q[0];
rz(1.570796...
state sweep: 11520 compiles, worst |dpsi| = 1.385e-14, worst ancilla leak = 6.062e-14
compile checks: 18905329, failures: 0
R002 KILL GATE: PASS
cc -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fno-sanitize-recover=all -I../include -fsanitize=address,undefined -DHYQ_HAVE_QISKIT_C=1 -I/Users/danac001/hyq_work/deps/qiskit-2.6.3/dist/c/include tests/test_compile.c src/hyq_compile.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c -L/Users/danac001/hyq_work/deps/qiskit-2.6.3/dist/c/lib -lqiskit -Wl,-rpath,/Users/danac001/hyq_work/deps/qiskit-2.6.3/dist/c/lib -lm -o ../build/test_compile_asan
../build/test_compile_asan
pass1: Qiskit C qk_transpile (HYQ_HAVE_QISKIT_C=1)
--- QASM3 sample (XY4, 3491 bytes) ---
OPENQASM 3.0;
include "stdgates.inc";
gate rzx(theta) a, b { h b; cx a, b; rz(theta) b; cx a, b; h b; }
gate ecr a, b { rzx(pi/4) a, b; x a; rzx(-pi/4) a, b; }
qubit[6] q;
bit[3] c;
delay[0.0010000000000001952us] q[3];
rz(-1.570796326794897) q[3];
sx q[3];
rz(1.9936752925657188) q[3];
rz(0.78539816339744828) q[4];
sx q[4];
rz(-1.5707963267948957) q[4];
ecr q[3], q[4];
delay[0.63587499999999997us] q[3];
x q[3];
delay[1.2717499999999999us] q[3];
y q[3];
delay[1.2717499999999999us] q[3];
x q[3];
delay[1.2717499999999999us] q[3];
y q[3];
delay[0.63587499999999997us] q[3];
x q[3];
rz(1.147917361024...
state sweep: 11520 compiles, worst |dpsi| = 1.615e-12, worst ancilla leak = 2.398e-14
compile checks: 12796165, failures: 0
R002 KILL GATE: PASS
```
