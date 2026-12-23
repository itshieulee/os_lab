# TV4 Deliverables: CPU Allocation, OS Scheduling & RQ4 Analysis

- **Student ID:** 2252093 (Hoàng Đức Chính)
- **Host Environment:** Intel Core i5-1135G7 (4 physical cores / 8 logical processors), 8.0 GB LPDDR4 @ 4267 MT/s
- **VM Environment:** Oracle VirtualBox Ubuntu VM (4096 MB RAM; 1, 2, and 4 vCPUs)
- **Workload:** `N = 1536`, `checksum = b93dafc2091a2325`

## Contents
1. `results_completed.csv`: Median metrics across all 12 mandatory configurations (E07: 1/2/4 vCPUs x 1/2/4/8 threads).
2. `results_tv4_extended_rq4.csv`: Median metrics for extended RQ4 experiments (E08 CPU affinity, E08 heavy oversubscription, E09 background CPU load).
3. `raw_log_vcpu1.txt`, `raw_log_vcpu2.txt`, `raw_log_vcpu4.txt`: Complete 3-run raw measurement logs for E07.
4. `raw_log_tv4_ext.txt`: Complete 3-run raw measurement logs for E08 and E09.
5. `lab4_elapsed_vs_threads.png`: Scaling curve comparing median elapsed time across vCPU allocations.
6. `tv4_rq4_scheduling_comparison.png`: Comparison of execution time, total CPU time, and involuntary context switches under affinity, oversubscription, and background load.
