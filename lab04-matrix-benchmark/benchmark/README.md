# Member 5 benchmark reproduction

Run commands from the repository root on the designated Ubuntu reference machine.
Python 3.9+, GCC, make, pthread and Linux fork/mmap are required. Install analysis
dependencies with `python3 -m pip install -r benchmark/requirements.txt`. `perf` and
`taskset` are optional; unavailable counters are recorded rather than estimated.

## Build and correctness validation

```sh
python3 benchmark/build.py --baseline
make matmul_process
python3 benchmark/build.py
python3 benchmark/validate.py --output benchmark/validation_report.json
```

The baseline is built from `benchmark/baseline/matmul.c`, a frozen official sequential
source whose normalized SHA-256 is checked before compilation. It does not depend
on Member 2's future changes to `matmul.c`. The root Makefile/process source come
from main; no official pthread implementation is supplied by Member 5.

`validate.py` records actual commands, exit codes, logs and test/skip counts. On Linux
it builds the binaries, runs the full suite and then reruns workload tests with
ASan/UBSan. On Windows it runs portable Python tests and reports Linux blockers.
The Linux tests include N=65 process-adapter checks, uneven partitions, partial
creation failure, failed children and descendant cleanup after timeout. These tests
are not a substitute for successful execution on the reference Ubuntu environment.
Sanitizer builds are used only for correctness; the performance runner rejects
sanitizer manifests and detectable ASan/UBSan binary markers.

## Configure, smoke, pilot and plan

Copy JSON profiles into an experiment-specific location. Set `reference_machine_id`
to a verified identity and `expected_vcpus` to the actual VM allocation. Confirm
binary paths and compiler/build declarations. A null `affinity` uses the inherited
mask; it does not mean all guest CPUs are accessible. Pinning cannot substitute for
changing the VM allocation. Keep memory allocation fixed across official sessions.

```sh
python3 benchmark/runner.py --config benchmark/configs/smoke.json --output results/smoke
python3 benchmark/runner.py --config benchmark/configs/pilot.json --output results/pilot
python3 benchmark/plan.py --config benchmark/configs/extended.json --pilot results/pilot --output results/estimate.json --selected-config results/selected.json
```

Set `smoke_results` to `results/smoke` in the selected config before execution;
planning writes `pilot_results`. Prerequisites must match actual visible vCPUs,
effective affinity, machine identity, kernel, binary hashes and workload/backend/chain
coverage. Their raw evidence is revalidated. Run new smoke/pilot sessions after a
CPU allocation, affinity or binary change. Offline planning requires an explicit
`expected_effective_affinity` when the local affinity API is unavailable; run planning
on the reference machine when possible. Configurations exceeding estimated runtime
or timeout budgets are excluded by planning; the official matrix is never reduced.

Use `smoke-process.json` and `pilot-process.json` for Member 3 integration. Use
`smoke-matrix.json` and `pilot-matrix.json` after receiving Member 2's pthread binary.
The process adapter normalizes `workers` without editing its source.

## Execution and analysis

```sh
python3 benchmark/runner.py --config results/selected.json --output results/extended
python3 benchmark/analyze.py results/extended --output analysis/extended --tolerance 0.05
```

For official sessions run `official-vcpu1.json`, `official-vcpu2.json` and
`official-vcpu4.json` after manually changing VM allocation. Set suitable matching
matrix smoke/pilot paths in each config; keep identical matrix size and binaries.
Then run:

```sh
python3 benchmark/analyze.py results/cpu1 results/cpu2 results/cpu4 --output analysis/official
python3 benchmark/analyze.py --import-template results_template.csv --matrix-size 1536 --reference-machine-id REPLACE_ME --output analysis/imported
```

Official speedup remains the one-thread median divided by the candidate median
within the same allocation. Separately measured sequential cases enable common
sequential speedup in extended profiles; a correctness-only baseline is never used
as a measured performance baseline. Imported CSV aggregates are explicitly unverified.

Results retain metadata, all attempts, raw byte streams and failures. Raw paths are
relative to the result directory, so move the entire directory together. Analysis
reparses successful raw outputs and checks task IDs, repetitions, inputs and baseline
checksums. Failed and missing evidence appears in `failures.csv`; it is not included
as valid samples. Set `resume=true` to retry failed/incomplete tasks with unchanged
config/binaries/environment. Interrupted journal tails are retained separately.

Memory preflight checks MemAvailable and discoverable cgroup limits, with conservative
allowances for data, runtime and worker stacks. `RLIMIT_AS` limits each process's
virtual address space; it is not a group-wide memory limit. Preflight does not reserve
memory and cannot prevent concurrent external memory pressure.

Member 1 supplies verified hardware/cache metadata; Member 2 supplies official pthread
code/build evidence; Member 4 supplies verified VM allocations and scheduling evidence.
JSON attachment contracts and current blockers are in `integration.json`. See
`RESEARCH.md` for interpretation rules and `RESULTS.md` for actual validation status.
