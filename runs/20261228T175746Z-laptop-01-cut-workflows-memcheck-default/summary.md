# Run Summary — `20261228T175746Z-laptop-01-cut-workflows-memcheck-default`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r027c-cut-workflows-gpu` · **Commit:** `ad36a22`
- **Exit Code:** `0` · **Walltime:** `2832.779s`
- **Command:** `set -o pipefail; cd $HOME/hyq_work/qiskit_scaluq_c && export PATH=/usr/local/cuda/bin:$PATH && PYTHONPATH=py compute-sanitizer --tool memcheck --leak-check full python3 examples/cut_forge_workflows.py 2>&1 | tee /tmp/q027c_mc.log | grep -E 'ERROR SUMMARY|LEAK SUMMARY|demo check|CHECK FAILED|GPU ==|TRAJECTORIES' | tail -20`

## Output Tail (<= 45 lines)

```text
noiseless NATIVE_SV   12 quantities, GPU == CPU max |diff| 1.4e-14
    noiseless PTM_PAULI   12 quantities, GPU == CPU max |diff| 1.4e-14
    noiseless SUPEROP_2N  12 quantities, GPU == CPU max |diff| 4.3e-14
    Ourense   PTM_PAULI   12 quantities, GPU == CPU max |diff| 1.4e-14
    Ourense   SUPEROP_2N  12 quantities, GPU == CPU max |diff| 1.4e-14
    Ourense   TRAJECTORIES (4000 shots/group, independent seeds) 5 quantities, max |CPU - GPU| = 1.69 sigma
all demo checks passed in 2832.3 s
========= LEAK SUMMARY: 0 bytes leaked in 0 allocations
========= ERROR SUMMARY: 0 errors
```
