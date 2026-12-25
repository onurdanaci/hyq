# Run Summary — `20261225T092948Z-laptop-01-cmake-targets-laptop01`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r022a-shadows-primitives` · **Commit:** `5dad2e9`
- **Exit Code:** `0` · **Walltime:** `2.688s`
- **Command:** `set -o pipefail; export PATH=$HOME/hyq_work/.venv-cmake/bin:$PATH CC=gcc CXX=g++; B=/tmp/r022a_cmake; cmake -S . -B $B -DCMAKE_BUILD_TYPE=Release >/dev/null && cmake --build $B -j 8 --target hyq_shared test_shadows test_primitives 2>&1 | tail -3 && cd $B && ctest -R 'alg_(shadows|primitives)' --output-on-failure 2>&1 | grep -E 'Test +#|tests passed|Failed'`

## Output Tail (<= 45 lines)

```text
[ 94%] Building C object alg/CMakeFiles/test_primitives.dir/tests/test_primitives.c.o
[100%] Linking C executable test_primitives
[100%] Built target test_primitives
1/2 Test #16: alg_shadows_kill_gate ............   Passed    1.06 sec
2/2 Test #17: alg_primitives_kill_gate .........   Passed    0.02 sec
100% tests passed out of 2
```
