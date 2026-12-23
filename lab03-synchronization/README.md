# Lab 3 - Synchronization

Synchronization lab demos for this workspace.

## Build and run the required exercises

Use Ubuntu-20.04 WSL on this Windows machine. Open its shell from PowerShell:

```powershell
wsl -d Ubuntu-20.04 --cd C:\labSync-student
```

Then run the required commands directly in that Linux shell:

```sh
make all
./seqlock_demo
./aggsum 10003 8
./aggsum 10003 8 42
./logbuf
./wait_notify
./periodic_detector
./async_resource
./lockfree_stack
make clean
```

`make p1`, `make p2`, `make p3`, `make p4`, `make p5`, `make p6`, and
`make p7` build each exercise individually. `make all` builds exactly the
seven required executables in the workspace root. Requirements: Linux,
GCC with C11 atomics, POSIX pthreads, and GNU Make. No binary library is
needed to build the exercises.

| Target | Source directory | Executable |
| --- | --- | --- |
| p1 | ex1seqlock | seqlock_demo |
| p2 | ex2aggsum | aggsum |
| p3 | ex3logbuf | logbuf |
| p4 | p4 | wait_notify |
| p5 | p5 | periodic_detector |
| p6 | p6 | async_resource |
| p7 | p7 | lockfree_stack |

The current source directories are preserved for development. The LMS
submission layout requires copying the first three exercises into p1, p2,
and p3 and updating their Makefile paths when packaging. This workspace
has not been packaged as a submission ZIP.

All seven programs finish without keyboard input, use fixed workloads or
a fixed default seed, and return nonzero with `Usage:` for invalid arguments.
Thread scheduling and log order can vary. Synchronization does not rely on
sleeps. The detector checks every five seconds.

Optional shortcuts: `make demo` runs the seven exercises with a 20-second
limit per program. From PowerShell, the equivalent is:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\demo.ps1
```

VS Code Ctrl+Shift+B runs this shortcut. The Windows C/C++ Runner is not
the entry point for these POSIX examples.

## Additional practice examples

`make practice` builds `mutex_demo`, `pc_demo`, and `philosophers_demo`.
`make api` builds the five API examples. These are separate from `make all`.
The original practice compile/run commands also work inside WSL:

```sh
cd p1mutex
gcc -pthread -o shrdmem shrdmem.c
./shrdmem
gcc -pthread -o shrdmem_mutex shrdmem.c
./shrdmem_mutex
cd ../p2pc
gcc -pthread -o pc pc.c
./pc
gcc -pthread -o pc_sem pc.c
./pc_sem
cd ..
```

These practice sources contain the corrected synchronization versions.
The mutex practice uses 100000 iterations per thread for a short demo.
The producer/consumer practice sends an end marker after six values.
Dining philosophers each eat three times and exit.

`ex2aggsum/Makefile` builds `aggsum.c` without the supplied `libutils.a`.
`main.c` includes that implementation for compatibility with the starter
filename; compile either source, not both in one executable.

## Implementations

### p1 - Sequence lock

`seqlock.h` declares the public `pthread_seqlock_t` type and six functions:

```c
int pthread_seqlock_init(pthread_seqlock_t *lock);
int pthread_seqlock_destroy(pthread_seqlock_t *lock);
int pthread_seqlock_wrlock(pthread_seqlock_t *lock);
int pthread_seqlock_wrunlock(pthread_seqlock_t *lock);
int pthread_seqlock_rdlock(pthread_seqlock_t *lock);
int pthread_seqlock_rdunlock(pthread_seqlock_t *lock);
```

All are externally linked in `seqlock.c`, which contains no `main`.
Initialization, destruction, and writer operations return zero on success
or a positive pthread/errno error code. `rdlock` returns 1 on success or a
negative error code. `rdunlock` returns 1 for a valid snapshot, 0 if it must
be retried, or a negative error code for misuse.

A mutex serializes writers. An atomic sequence is odd while a writer is
active and even otherwise. Readers wait for an even sequence, copy the
payload, then accept the copy only if the sequence is unchanged. Readers
never hold the writer mutex: an active reader does not block a writer.
Per-thread, per-lock snapshots use pthread-specific storage, freed at thread
exit (or by destroy for the calling thread).

```c
int valid, a, b;
do {
    int rc = pthread_seqlock_rdlock(&lock);
    if (rc < 0) {   break; }
    a = atomic_load(&shared_a);
    b = atomic_load(&shared_b);
    valid = pthread_seqlock_rdunlock(&lock);
    if (valid < 0) {   break; }
} while (!valid);
 
```

The shared payload must also use C11 atomics with sequentially consistent
accesses. Reading ordinary non-atomic C data concurrently with a writer is
undefined behavior even if a later sequence check rejects it. Do not nest
read sections on the same lock, perform irreversible work before validation,
or destroy the lock until all other users have terminated. Assume fewer
than half the sequence counter's modulus of writer sections during a single
read attempt, so the counter cannot wrap back to the starting value.
This is writer preference relative to readers, not FIFO fairness among
writers; sustained writes may delay readers.

The demo runs 2 writers and 4 readers. Expected final values are x=20000,
y=40000 and zero inconsistent accepted snapshots. The PDF's destroy
prototype says `pthread_rwlock_destroy`; this is treated as a typo because
that name already belongs to POSIX and takes a different type.

External test example:

```sh
gcc -std=c11 -pthread -Iex1seqlock test_seqlock.c ex1seqlock/seqlock.c -o test_seqlock
```

### p2 - Aggregated sum

The pthread entry point takes a pointer to a stable range structure. Each
worker computes a local 64-bit sum and adds it to the shared sum under a
mutex. Balanced contiguous ranges include every element exactly once,
including when the array size is not divisible by the thread count.
A child process prints the sequential reference sum; the parent waits for
it and verifies the threaded result.

The original minimum of 5 elements per thread is retained:
`arrsz > 0`, `tnum > 0`, and `arrsz / tnum >= 5`. Arguments must fit signed
`int`; the parser retains the starter's base-0 integer syntax (decimal,
`0x` hexadecimal, leading-zero octal). The seed may be any signed int and
defaults to 1024. Data generation matches the supplied `libutils.a`:
`srand((unsigned)seednum)` followed by `rand() % 101` for every element.
The source implements this directly because the submission forbids binary
libraries. Exact random sequences depend on the C library, as in the starter.

### p3 - Interruptible logger

Thirty writer threads append to a 5-slot buffer, with 10 bytes per slot
including the terminator. A mutex protects both appending and flushing.
Writers wait in a condition-variable loop while full. A dedicated logger
flushes every 20 ms using a monotonic timed condition wait, prints and clears
occupied slots, and wakes waiting writers. After all writers join, main
signals shutdown; the logger drains any remaining entries and is joined.
Every ID from 0 to 29 must be flushed exactly once. The implementation uses
5 slots from the exercise text, rather than the starter's 6-slot constant.
The optional SIGUSR extension is not implemented; shutdown interrupts the
timer through a condition variable.

### p4 - Wait and notify

Three producers and three consumers use a bounded FIFO of 5 integers.
Separate `not_empty` and `not_full` condition variables prevent waking the
wrong class of waiter. Every predicate is checked in a `while` loop under
the same mutex. `pthread_cond_wait` atomically unlocks while waiting and
reacquires the mutex before returning. A producer-completion count lets
consumers exit only after the queue is drained. All 120 IDs are verified
for loss and duplication.

### p5 - Periodic detection and recovery

Three simulated processes share one unit of A and one of B. Initially P0
holds A and requests B, P1 holds B and requests A, and P2 requests both.
The detector checks every 5 seconds. `is_safe()` copies available resources and
simulates a completion sequence, returning 1 for safe and 0 for unsafe.
Allocation, need, availability, and completion state share one mutex.
Recovery cooperatively aborts the highest-ID unfinished resource holder
(P1 in this fixture), reclaims its resources, and broadcasts to waiters.
P0 and P2 can then finish. No thread is cancelled while holding a mutex.
The detector stops when all processes finish or are aborted. Expected:
one recovery, two normal completions, and both resource units returned.
The five-second period follows the PDF example; shutdown wakes the detector early.

### p6 - Asynchronous resource requests

`request_resources` validates and copies a request into a bounded FIFO,
then returns without waiting for resource availability. It returns -1 for
an invalid request, a full queue, or a closed manager. Registration takes
a short mutex critical section; it is asynchronous, not a lock-free API.
A dispatcher waits for enough capacity for the queue head, grants resources,
and calls the callback outside the mutex. Callbacks may release resources
without deadlocking. Strict FIFO avoids overtaking/starvation of large
requests, assuming granted resources are eventually released.

The demo reserves all 3 resources, registers 6 requests while none are
available, releases the reservation, and drains the queue. Callbacks run
serially on the dispatcher, perform finite simulated work and return their
grant. Final checks require FIFO callback order 0..5, exactly 6 callbacks,
an empty queue, and all 3 resources available. Shutdown rejects new requests
and drains accepted ones before the dispatcher exits.

### p7 - Lock-free stack

The public definitions in `lockfree_stack.c` are `Node`, `LockFreeStack`,
`stack_init`, `push`, `pop`, and `stack_destroy`. The required APIs are:

```c
bool push(LockFreeStack *stack, int value);
bool pop(LockFreeStack *stack, int *value);
```

`push` returns false on invalid stack or allocation failure. `pop` returns
false on an empty stack or invalid argument and leaves the output unchanged.
A successful compare-and-exchange of the atomic head is the linearization
point of each operation. No mutex protects stack operations. The demo
checks that the platform's atomic pointer operations are lock-free.

Popped nodes are added to a separate atomic retired list and freed by
`stack_destroy` only after all concurrent operations have ended. Their
original `next` links remain immutable. This prevents use-after-free and
address-reuse ABA; freeing immediately inside pop would be unsafe while
another thread still holds the old head pointer. All retired and remaining
live nodes are eventually freed. The tradeoff is memory proportional to
total successful pushes until quiescent destruction; this bounded lab demo
does not implement hazard-pointer reclamation for a long-running service.
The CAS algorithm is lock-free, while the system allocator itself is not
guaranteed to be lock-free.

The demo checks sequential LIFO/empty behavior and runs 4 producers plus
4 consumers concurrently, verifying all 20000 unique values exactly once.

For a separate test, suppress the built-in demo and include the implementation
to obtain its public types without adding another submitted header:

```c
#define LOCKFREE_STACK_NO_MAIN
#include "p7/lockfree_stack.c"
 
```

Compile that test once (do not also compile the included file separately):

```sh
gcc -std=c11 -pthread -I. test_stack.c -o test_stack
```

Alternatively, compile `p7/lockfree_stack.c` with
`-DLOCKFREE_STACK_NO_MAIN` and link it to a test translation unit declaring
the same public types and prototypes. The API functions are not static.

## Validation performed

Checked in this workspace using GCC on Ubuntu 20.04 through WSL:

- `make clean`, all seven individual targets, and `make all`.
- Strict compilation with `-Wall -Wextra -Wpedantic -Werror`.
- All seven required program interfaces and built-in result checks.
- Invalid arguments: missing/extra arguments, malformed integers, overflow,
  nonpositive sizes, and insufficient elements per thread.
- Separate test programs linked against the seqlock and stack APIs.
- Seqlock retry after an overlapping writer, independent lock snapshots,
  and writer progress while a reader remains active.
- Stack LIFO, empty/invalid arguments, and destruction of live/retired nodes.
- Random data compared with the original library for five seeds.

Sanitizers were not run as part of this update. These checks do not prove
correctness under every possible thread schedule.
