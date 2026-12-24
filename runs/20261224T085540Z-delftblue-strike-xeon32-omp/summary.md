# Run Summary — `20261224T085540Z-delftblue-strike-xeon32-omp`

- **Target:** `delftblue` (`delftblue`)
- **Round:** `r013-sim-superop-2n` · **Commit:** `75ef584`
- **Exit Code:** `1` · **Walltime:** `0.527s`
- **Command:** `set -o pipefail; source /etc/profile >/dev/null 2>&1; srun --partition=compute --ntasks=1 --cpus-per-task=24 --mem-per-cpu=4G --time=00:40:00 ./r013_db.sh`

## Output Tail (<= 45 lines)

```text
--- STDERR ---
srun: error: This job submission requests the 'compute-p1' partition, but the requested memory per CPU (4096 MB) exceeds the available memory per CPU (3996 MB) for this partition. Either request a partition that matches the requested memory per CPU, or request at most 3996 MB memory per CPU (and when needed, increase the requested number of CPUs to increase the total memory).
srun: error: Unable to allocate resources: Memory required by task is not available
```
