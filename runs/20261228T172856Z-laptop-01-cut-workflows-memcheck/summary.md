# Run Summary — `20261228T172856Z-laptop-01-cut-workflows-memcheck`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r027c-cut-workflows-gpu` · **Commit:** `b0de444`
- **Exit Code:** `1` · **Walltime:** `465.575s`
- **Command:** `set -o pipefail; cd $HOME/hyq_work/qiskit_scaluq_c && export PATH=/usr/local/cuda/bin:$PATH && HYQ_USE_GPU=1 PYTHONPATH=py compute-sanitizer --tool memcheck --leak-check full python3 examples/cut_forge_workflows.py 2>&1 | tee /tmp/q027c_mc.log | grep -E 'ERROR SUMMARY|LEAK SUMMARY|demo check|CHECK FAILED|GPU ==|TRAJECTORIES|sanitizer' | tail -20`

## Output Tail (<= 45 lines)

```text
(no output)
```
