# Run Summary — `20261223T174632Z-laptop-02-strike-qiskit-c-spike`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r002-compile-qiskit-spike` · **Commit:** `a12842d`
- **Exit Code:** `0` · **Walltime:** `4.717s`
- **Command:** `make -C compile clean >/dev/null; QISKIT_C_ROOT=$HOME/hyq_work/deps/qiskit-2.6.3/dist/c make -C compile qiskit-probe spike`

## Output Tail (<= 45 lines)

```text
qiskit C: FOUND at /Users/danac001/hyq_work/deps/qiskit-2.6.3/dist/c
cc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include -DHYQ_HAVE_QISKIT_C=1 -I/Users/danac001/hyq_work/deps/qiskit-2.6.3/dist/c/include tests/test_compile.c src/hyq_compile.c ../build/libhyq_core.a -L/Users/danac001/hyq_work/deps/qiskit-2.6.3/dist/c/lib -lqiskit -Wl,-rpath,/Users/danac001/hyq_work/deps/qiskit-2.6.3/dist/c/lib -lm -o ../build/test_qiskit_c_spike
../build/test_qiskit_c_spike:
	/Users/danac001/hyq_work/deps/qiskit-2.6.3/target/release/deps/libqiskit_cext.dylib (compatibility version 0.0.0, current version 0.0.0)
	/usr/lib/libSystem.B.dylib (compatibility version 1.0.0, current version 1359.40.3)
spike: zero libpython linkage
../build/test_qiskit_c_spike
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
