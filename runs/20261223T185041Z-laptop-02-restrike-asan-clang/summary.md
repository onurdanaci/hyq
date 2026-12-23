# Run Summary — `20261223T185041Z-laptop-02-restrike-asan-clang`

- **Target:** `laptop-02` (`danac001@surf-macbookpro`)
- **Round:** `r004-opt-spsa-gn` · **Commit:** `54e7c34`
- **Exit Code:** `255` · **Walltime:** `7.795s`
- **Command:** `cd ~/hyq_work/qiskit_scaluq_c && export PATH=/opt/homebrew/opt/llvm/bin:$PATH && make -C opt clean && CC=clang make -C opt test && CC=clang make -C opt test-asan && CC=clang POLEMOS_SAN=address,undefined sh opt/tests/run_polemos_opt.sh`

## Output Tail (<= 45 lines)

```text
--- STDERR ---
ssh: connect to host surf-macbookpro port 22: Operation timed out
```
