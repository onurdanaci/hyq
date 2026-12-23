# Run Summary — `20261223T174721Z-laptop-01-strike-final-asan-gcc`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r002-compile-qiskit-spike` · **Commit:** `a12842d`
- **Exit Code:** `0` · **Walltime:** `22.169s`
- **Command:** `make -C compile clean >/dev/null; CC=gcc make -C compile test && CC=gcc make -C compile test-asan`

## Output Tail (<= 45 lines)

```text
rz(3.1415926535897931) q[2];
sx q[2];
rz(3.1415926535897931) q[2];
delay[0.35800000000000032us] q[0];
rz(1.5707963267948966) q[0];
sx q[0];
rz(1.570796...
state sweep: 11520 compiles, worst |dpsi| = 1.654e-14, worst ancilla leak = 6.239e-14
compile checks: 18905329, failures: 0
R002 KILL GATE: PASS
make: Leaving directory '/home/odanaci/hyq_work/qiskit_scaluq_c/compile'
make: Entering directory '/home/odanaci/hyq_work/qiskit_scaluq_c/compile'
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fno-sanitize-recover=all -I../include -fsanitize=address,undefined  tests/test_compile.c src/hyq_compile.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c  -lm -o ../build/test_compile_asan
../build/test_compile_asan
pass1: built-in C99 router (HYQ_HAVE_QISKIT_C undefined)
--- QASM3 sample (XY4, 2775 bytes) ---
OPENQASM 3.0;
include "stdgates.inc";
gate rzx(theta) a, b { h b; cx a, b; rz(theta) b; cx a, b; h b; }
gate ecr a, b { rzx(pi/4) a, b; x a; rzx(-pi/4) a, b; }
qubit[6] q;
bit[3] c;
sx q[2];
delay[0.03700000000000031us] q[1];
ecr q[1], q[2];
delay[0.43962499999999999us] q[2];
x q[2];
delay[0.87924999999999998us] q[2];
y q[2];
delay[0.87924999999999998us] q[2];
x q[2];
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
state sweep: 11520 compiles, worst |dpsi| = 1.654e-14, worst ancilla leak = 6.239e-14
compile checks: 18905329, failures: 0
R002 KILL GATE: PASS
make: Leaving directory '/home/odanaci/hyq_work/qiskit_scaluq_c/compile'
```
