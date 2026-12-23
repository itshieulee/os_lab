# Actual validation and remaining gates

No final reference-machine performance experiments have been conducted.
All synthetic values in automated tests are protocol/statistics fixtures, not research
measurements. No hypothesis or hardware bottleneck has been established.

Latest local validation: `python benchmark/validate.py` on Windows 11.
The Python unittest subprocess exited 0: 38 tests discovered, 29 passed, 9 skipped,
0 failures and 0 errors. Skips are Linux-only workload, failure-injection, process
adapter and process-group tests. Exact commands, logs and exit codes are retained in
`validation_report.json`. ASan/UBSan and strict Linux C builds were not executed.

Linux blockers: `wsl --list --quiet` returned access denied (4294967295);
`docker info --format '{{.OSType}}'` returned 1 because the daemon is unavailable.
Windows execution does not validate Linux pthread/fork/mmap behavior. N=65 compatibility
with the actual matrix process executable remains a required Linux test, not a claimed
pass. The checked-in regression test compiles that executable on Linux.

Main source integration uses snapshot `4b810be0902e8340759de465aa44f57ba5f75b01`:
`matmul_process.c` and the root Makefile are reused, and the unchanged official
sequential source is frozen separately for the trusted baseline. Local feature HEAD
and remote feature HEAD were both `9b71da4a7d089ab6e2819e1df25d5da9f895436d` at inspection.
`git fetch origin main feat/member-5` failed because `.git/FETCH_HEAD` is read-only.
The source snapshot is integrated in the working tree; the Git history merge remains
pending. No commit, push or PR was made. `main_snapshot.json` records source identities.

Before final execution:

1. Allow local Git metadata writes, fetch main and merge it into feat/member-5 while
   preserving these working changes. Inspect any overlapping files; do not overwrite
   Member 3's implementation with a separate implementation.
2. Run `python3 benchmark/validate.py` on accessible Ubuntu and resolve every failed
   build/test. Inspect sanitizer skips and logs, not only the command exit code.
3. Member 1 must confirm the physical reference machine and relevant hardware metadata.
4. Member 2 must supply the official pthread executable and reproducible build evidence.
5. Member 4 must confirm actual VM allocations and scheduling/environment controls.
6. Run compatible smoke/pilot sessions for each actual CPU allocation and binary set,
   then inspect conservative estimates before extended/official execution.

The framework is prepared for Linux validation and integration. It is not yet cleared
for final experimental claims or hundreds of reference benchmark runs.
