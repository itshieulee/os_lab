# Lab 4: CPU and Thread Performance

This is a working sequential matrix-multiplication program. It does not implement
multi-threaded execution. Extend it as described in the handout.

## Build and run on Ubuntu
```sh
make
./matmul 65 1
./matmul 1536 1
```

The arguments are matrix size N (N x N) and the number of computing threads.
The main thread performs all computation when THREADS=1; initially any larger
thread count is rejected intentionally.

## Your task
Keep a copy of the original source or record its checksums. Extend run_work()
with pthread_create() and pthread_join(), adding any worker entry function and
argument structure you need. Each thread calls multiply_rows() on a distinct
range of rows, including remainder rows when N is not divisible by THREADS.
Only the computing threads count toward THREADS; the main thread may wait for
them. Do not change the inputs, multiplication kernel, checksum, measurements
or compiler flags. Rebuild with make after editing.

After implementation, compare the checksum against the sequential version.
Test a size not divisible by the thread count (for example 65 and 4 threads).
Then use the same matrix size for all performance comparisons.

## Files
- matmul.c: sequential implementation with the computation and measurement code
- Makefile: build using GCC and POSIX thread support
- results_template.csv: one row for each required configuration; record medians
  from three trials, plus speedup relative to the one-thread run on the same VM.

The program reports wall-clock and whole-process CPU seconds for the computing
phase (including thread creation and joining), two Linux context-switch
counters for the same phase, and a deterministic checksum. The counters are
program-wide, not system-wide. Setup and checksum computation are outside the
timed phase.
