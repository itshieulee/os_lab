# TV2 – Multithreading and correctness

From this directory, build with `make` and run `./matmul 65 1` and `./matmul 65 4`. Both produce checksum `09284bcb8d0d3932`. Four workers own 17, 16, 16 and 16 disjoint rows. All workers finish before main reads C. The correctness/*.txt records were transcribed from the two Ubuntu terminal screenshots.

## RQ2 – Thread scaling

The results directory contains the original benchmark logs, summary CSV and chart. All 36 runs at N=1536 produced checksum `b93dafc2091a2325`. Each point is the median elapsed time over three runs. Speedup uses the one-thread median for the same VM allocation.

With one vCPU, eight workers shared one execution slot and gave a measured 1.12× speedup. With two vCPUs, two threads gave the lowest median (1.306 s, 2.09×). With four vCPUs, eight threads gave the lowest median tested (1.202 s, 2.86×). The timed region includes creation and joining of threads. These costs were not measured separately.

![Median elapsed time by thread count](results/TV2_RQ2_colors.png)
