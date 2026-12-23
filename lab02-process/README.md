# Lab 2 – Process

Student ID: 2452330
Name: Lê Lương Trung Hiếu

## Build

Requires Linux, GCC, GNU Make and the POSIX Pthreads library.
Run make all from this directory. Targets make p1, make p2, make p3,
make p4 build individual problems. make clean removes the five executables.

## P1 – Movie averages with shared memory

Run ./movie_average_shm movie-100k-1.txt movie-100k-2.txt

Supply the actual paths to the two ratings files. Each nonempty record must
contain four whitespace-separated decimal integers:
userID movieID rating timestamp. User ID must be positive, movie ID 1..1682,
rating 1..5 and timestamp nonnegative. Invalid records cause a nonzero exit.

The parent creates one private System V shared memory segment and forks two
children. Each child reads one file into its own sum/count arrays in that segment.
The parent waits for both children, then prints CSV rows:
file,movie_id,count,average
File is 1 or 2, matching argument order. A movie with no ratings in that file is
omitted. Each average is that file's rating sum divided by its rating count.
No average is taken across already averaged values. Each child detaches and the
parent detaches after printing. IPC_RMID is set before fork so Linux automatically
destroys the segment after the final attachment disappears.

Verify by independently grouping each input file by movie ID and computing
sum(rating)/count. For example, two ratings 5 and 3 for movie 1 yield
count=2, average=4.000000. The supplied LMS files have 50177 and 49823 rows.
For movie 1, file 1 has count=208 and average=3.860577; file 2 has count=244 and average=3.893443.

## P2 – Serial and Pthreads summation

Run ./sum_serial 10
Run ./sum_multi_thread 3 10

Both print sum=55 and time_seconds followed by elapsed seconds.
Supported range: 1 <= n <= 4294967295 and 1 <= num-threads <= n, subject
to operating-system resource limits. The maximum sum fits unsigned long long.
The implementations are reused from the earlier summation submission.

Serial computes the sum in a loop in main. Pthreads uses one contiguous range
per worker and gives one extra term to each of the first n % num-threads workers.
Workers write separate job structures, and main joins them and adds their results.
There is no process IPC in P2. For n=10 and p=3, ranges are 1..4, 5..7, 8..10.
Verify against n*(n+1)/2 using an integer calculator. The formula is used only
for verification. CLOCK_MONOTONIC measures wall time. Parallel timing includes
allocation, creation, computation, joining, aggregation and cleanup.

## P3 – Automatic two-way message queue demonstration

Run ./message_queue

No arguments or keyboard input are needed. The program creates a private
System V message queue and forks one child. Each process starts a Pthread
receiver while its main thread sends three fixed messages. Type 1 travels from
parent to child, type 2 travels from child to parent. The receiver waits directly in msgrcv until a message arrives.
EINTR retries an operation interrupted by a signal. If queue communication
or thread creation fails, removing the queue wakes any waiting receiver.

Expect three lines starting with Parent received: Child message and three
starting with Child received: Parent message. Interleaving between the two
directions varies. The final line is:
Two-way communication complete; queue removed.

The parent joins its receiver, waits for the child, and removes the queue.
The child joins its receiver before exiting. Verify all message numbers 1,2,3
arrive once per direction. Use ipcs -q before and after to check cleanup.

## P4 – File-backed mmap sharing

Run ./mmap_share demo-mapped.dat

Use a disposable regular file. A missing file is created, a short file is
extended to 4096 bytes, and the first 4096 bytes are overwritten for this demo.
An existing tail beyond this region is preserved. The file remains as the
demonstration output for inspection.

The parent maps the file with MAP_SHARED and writes hello from parent.
The child inherits the mapping, prints that string, and writes reply from child.
After waitpid, the parent prints reply from child, calls msync and munmap.
Both processes release mappings, and the descriptor is closed after mmap.
Expected lines include:
Child reads: hello from parent
Parent reads: reply from child
Verify with head -c 16 demo-mapped.dat, which prints reply from child.
Both processes terminate automatically from one invocation.

## Invalid inputs and packaging

Wrong argument counts print Usage and exit nonzero. P2 also rejects invalid
numeric arguments. P1 reports invalid files/records and exits nonzero.
Only the five C sources, this README and the root Makefile belong in the ZIP.
Rating files, binaries, scripts and reports are excluded from the submission.

## Verification performed

All five programs were compiled with GCC on Linux using -std=c11 -O2
-Wall -Wextra -Wpedantic -Werror. All individual Makefile targets and clean
were checked. The 3159 per-file movie rows matched an independent calculation
on all 100000 supplied ratings. Summation was checked at several n values,
including uneven partitions. Twelve automatic queue runs, including concurrent
instances, succeeded. mmap content, repeat invocation and invalid argument cases
were checked. No new System V shared memory or queue remained after the tests.

## Notes for beginners

strtoll converts one decimal field to long long, reports overflow through
errno and gives the end position. It validates the four ratings columns.
IPC_PRIVATE asks the kernel to create a fresh IPC object for each invocation.
The child inherits the resulting ID after fork, so no fixed key is needed.
EINTR means an OS signal interrupted an operation. Retrying waitpid or msgrcv
allows it to complete normally.
P3 uses the usual blocking msgrcv interface without polling or a timeout.
Both processes automatically send exactly three messages. As with the basic
lab example, forcibly killing a peer externally can leave a receiver waiting.
