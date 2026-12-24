# Run Summary — `20261224T001941Z-laptop-02-restrike1-py-clang`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r010-py-bindings-qpu` · **Commit:** `e05e629`
- **Exit Code:** `0` · **Walltime:** `1.505s`
- **Command:** `export PATH=/opt/homebrew/opt/llvm/bin:/opt/homebrew/opt/coreutils/libexec/gnubin:/opt/homebrew/bin:$PATH; cd ~/hyq_work/qiskit_scaluq_c && python3 --version && make all 2>&1 | tail -1 | cut -c1-60 && make test-py 2>&1 | grep -E 'checks|FAIL|Traceback|Error|accuracy|cost |equal|ZNE 3x|contrast' ; PYTHONPATH=py HYQ_LIB=$PWD/build/libhyq.$( [ $(uname) = Darwin ] && echo dylib || echo so) python3 py/tests/test_polemos_py.py 2>&1 | grep -E 'BROKEN|hold|Traceback'`

## Output Tail (<= 45 lines)

```text
Python 3.9.6
c++ -dynamiclib  build/shlib_core_src_hyq_run.o build/shlib_
gate 3: 21 requests; crash at request 10; resume served 9 from the log and 12 live; bitwise equal
  contrast a: noiseless 1.000000000000000 | noisy 0.7428 | ZNE(1,3,5) 0.8922
  accuracy vs cluster truth (4 test rows): exact 1.00 | noisy 1.00 | ZNE 1.00 | classical 1-NN control 1.00
  cost noisy analytic : circuits 4, shots 0, 2q 88, flags EXACT, qpu_equivalent False
  cost ZNE analytic   : circuits 12, shots 0, 2q 792, flags EXACT|MITIGATED, qpu_equivalent False
  equal shots 3600/entry: unmitigated a = 0.7458 +- 0.0163 (circuits 4, shots 14400, 2q 88, flags -, qpu_equivalent True)
                          ZNE 3x1200   a = 0.7621 +- 0.0647 (circuits 12, shots 14400, 2q 792, flags MITIGATED, qpu_equivalent True)
py_bindings checks: 149, failures: 0
BROKEN: PythonQpuBackend._publish rejects len(mean) < nobs before C OOB read
polemos py: 90 hold, 1 broken
```
