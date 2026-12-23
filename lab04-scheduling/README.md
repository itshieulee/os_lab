# Lab 4 — Scheduling

## Build and run

Use GCC and GNU Make on Linux. From this directory, run the following commands.

```sh
make all
./fifo_demo
./fork_worker_demo
./fork_join
make clean
```

`make p1`, `make p2`, and `make p3` build the corresponding demo. All demos
run without arguments or interactive input.

## Problem 1 — FIFO worker selection

The demo starts ten POSIX worker threads. `bkwrk_get_worker()` reserves the
worker at the head of the idle queue. Workers return to the tail after
completing a dispatched task. The first three tasks select workers 0, 1,
and 2. After they finish, the fourth task selects worker 3 because it has
been waiting in the idle queue longer. Task completion order may vary.
The dispatcher wakes workers with a condition variable, and shutdown drains
dispatched work and joins every thread.

## Problem 2 — Fork workers

The parent starts two persistent processes with `fork()`. Each worker
receives integers over its command pipe and sends their squares back over
its result pipe. The demo prints both PIDs and reuses them for two rounds of
work. Closing command pipes signals end of work, and `waitpid()` reaps each
child.

## Problem 3 — Fork-Join

Three threads sum disjoint ranges of a fixed array. The main thread joins
them, combines the partial sums, and verifies that the total is 91.
See [Fork-Join design](p3/fork_join.md) for the lifecycle and error paths.
