# Measurement and interpretation

The controlled factors are input size, worker count, working set, arithmetic intensity,
execution backend and actual CPU allocation on one Ubuntu reference machine. Profiles
use targeted sweeps rather than an exhaustive Cartesian product. `research_design.json`
contains the hypotheses and evidence requirements; no hypothesis is marked supported
without reference-machine data.

`elapsed_s` covers computation and worker lifecycle, excluding initialization and
verification. Extension CPU time sums disjoint parent and waited-child rusage deltas.
The official sequential/pthread CPU clock excludes child processes; the integrated
process implementation adds child CPU time explicitly. Whole-program subprocess time
also includes startup, input setup, verification and output capture. Planning scales
computation separately, retains outside-time allowances and never predicts less than
the observed pilot runtime. Cache transitions, process creation and system noise can
still invalidate extrapolation; estimates remain planning evidence.

The startup microbenchmark launches and joins empty workers repeatedly. Fork workers
exit normally; sequential mode measures dispatch/loop overhead with a compiler barrier.
Its cycle time is elapsed time divided by launch cycles, not a per-worker cost.
Allocation occurs before timing except backend lifecycle bookkeeping. The benchmark
does not isolate scheduler, libc allocation and syscall costs from one another.

Triad nominal traffic is 24 algorithmic bytes and 2 FLOPs per element per repetition.
Intensity nominal traffic is 16 bytes; dependent recurrence uses 2 FLOPs per iteration.
Four independent recurrences use 8 FLOPs per iteration plus 6 initialization/reduction
additions. Nominal arithmetic intensity is FLOPs divided by these algorithmic bytes.
These counts describe specified arithmetic, not retired instruction counts or DRAM
traffic. Working sets use active arrays; all mapped storage is included in memory
preflight. Dependent recurrences may be latency limited; independent accumulators do
not prove that peak throughput has been reached. Integer matrix GMAC/s is separate
from floating-point GFLOP/s.

Statistics use complete measured repetitions, matched inputs and checksums. Within-
backend speedup uses that backend's one-worker median. Common sequential speedup
requires a separate measured sequential case with matching baseline binary identity,
input, CPU allocation, affinity and elapsed measurement scope. Official speedup is
unchanged. Missing or invalid samples remain visible and block a complete recommendation.

Optimal summaries name the fastest tested median and the smallest tested worker count
within a configurable 5% tolerance. Q1-Q3 overlap is reported as a descriptive warning;
three repetitions do not establish statistical significance. Recommendations apply only
to the measured machine, allocation and workload. They do not predict an untested optimum.

Optional perf counters cover the whole program, including initialization/verification.
IPC and cache-miss ratios use compatible counters from the same run and remain labelled
whole-program. Counter availability and multiplexing percentage are retained. They are
not divided by computation-only time to claim computation throughput. Cache markers
require Member 1 `cache_capacities` entries with positive `bytes`, `level`,
`verified=true`, and `scope="guest-visible"`; inconsistent sessions get no shared markers.
Guest-visible topology is not verified physical-host topology. A bandwidth plateau or
context-switch count alone cannot establish a DRAM, cache or scheduling bottleneck.
Roofline remains unavailable without compatible independently measured ceilings/traffic.
