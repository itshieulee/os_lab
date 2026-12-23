#define _DEFAULT_SOURCE
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <time.h>

/* A and BT are read-only during computation. C stores the result. */
typedef struct {
    size_t n;
    const uint32_t *a;
    const uint32_t *bt;   /* B stored transposed for contiguous reads */
    uint32_t *c;
} problem_t;

/* Compute rows [first, last) of C = A * B. Do not change the kernel. */
static void multiply_rows(const problem_t *p, size_t first, size_t last)
{
    const size_t n = p->n;
    for (size_t i = first; i < last; ++i) {
        for (size_t j = 0; j < n; ++j) {
            uint32_t sum = 0;
            for (size_t k = 0; k < n; ++k)
                sum += p->a[i*n + k] * p->bt[j*n + k];
            p->c[i*n + j] = sum;
        }
    }
}

/* 1. Allocate C before fork so every child inherits the shared mapping. */
static uint32_t *allocate_result(size_t count, size_t workers)
{
    if (workers == 1)
        return calloc(count, sizeof(uint32_t));

    void *addr = mmap(NULL, count * sizeof(uint32_t),
                      PROT_READ | PROT_WRITE,
                      MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    return addr == MAP_FAILED ? NULL : addr;
}

/* 2. Match the deallocator to the allocator. */
static int release_result(uint32_t *c, size_t count, size_t workers)
{
    if (!c) return 0;
    if (workers == 1) {
        free(c);
        return 0;
    }
    return munmap(c, count * sizeof *c);
}

typedef struct {
    size_t first, last; /* half-open interval [first, last) */
} row_range_t;

/* 3. Give one extra row to each of the first r workers. */
static row_range_t get_row_range(size_t n, size_t workers, size_t id)
{
    size_t q = n / workers;
    size_t r = n % workers;
    size_t first = id * q + (id < r ? id : r);
    size_t rows = q + (id < r ? 1 : 0);
    return (row_range_t){first, first + rows};
}

/* 4. The child computes its rows and exits; the parent receives its PID. */
static pid_t spawn_worker(const problem_t *p, row_range_t range)
{
    pid_t pid = fork();
    if (pid == 0) {
        multiply_rows(p, range.first, range.last);
        _exit(EXIT_SUCCESS);
    }
    return pid; /* positive in parent, -1 on failure */
}

/* 5. Reap every launched child, even if another child failed. */
static int wait_for_workers(const pid_t *pids, size_t started)
{
    int failed = 0;
    for (size_t i = 0; i < started; ++i) {
        int status;
        pid_t result;
        do {
            result = waitpid(pids[i], &status, 0);
        } while (result == -1 && errno == EINTR);

        if (result == -1) {
            perror("waitpid");
            failed = 1;
        } else if (!WIFEXITED(status) || WEXITSTATUS(status) != EXIT_SUCCESS) {
            fprintf(stderr, "Worker %jd did not exit successfully.\n",
                    (intmax_t)pids[i]);
            failed = 1;
        }
    }
    return failed ? -1 : 0;
}

/* 6. Launch all workers before waiting, enabling parallel execution. */
static int run_work(const problem_t *p, size_t workers)
{
    if (workers == 1) {
        multiply_rows(p, 0, p->n);
        return 0;
    }

    pid_t pids[32]; /* main validates workers <= 32 */
    size_t started = 0;
    int failed = 0;
    for (size_t id = 0; id < workers; ++id) {
        row_range_t range = get_row_range(p->n, workers, id);
        pid_t pid = spawn_worker(p, range);
        if (pid == -1) {
            perror("fork");
            failed = 1;
            break;
        }
        pids[started++] = pid;
    }

    /* Always reap started children, including after partial fork failure. */
    if (wait_for_workers(pids, started) != 0)
        failed = 1;
    return failed ? -1 : 0;
}

/* 7. Convert user + system CPU time from a rusage snapshot to seconds. */
static double usage_cpu_seconds(const struct rusage *r)
{
    return (double)r->ru_utime.tv_sec + (double)r->ru_utime.tv_usec / 1e6
         + (double)r->ru_stime.tv_sec + (double)r->ru_stime.tv_usec / 1e6;
}

/* Provided input, timing and result checks. */
static double seconds_between(struct timespec a, struct timespec b)
{
    return (double)(b.tv_sec-a.tv_sec) + (double)(b.tv_nsec-a.tv_nsec)/1e9;
}

static int parse_size(const char *s, size_t low, size_t high, size_t *value)
{
    char *end;
    errno = 0;
    if (!s[0] || s[0] < '0' || s[0] > '9') return -1;
    unsigned long n = strtoul(s, &end, 10);
    if (errno || *end || n < low || n > high) return -1;
    *value = (size_t)n;
    return 0;
}

static uint64_t checksum(const uint32_t *c, size_t count)
{
    uint64_t h = UINT64_C(14695981039346656037);
    for (size_t i = 0; i < count; ++i) {
        h ^= (uint64_t)c[i];
        h *= UINT64_C(1099511628211);
    }
    return h;
}

int main(int argc, char **argv)
{
    size_t n, workers;
    if (argc != 3 || parse_size(argv[1], 1, 4096, &n) ||
        parse_size(argv[2], 1, 32, &workers) || workers > n) {
        fprintf(stderr, "Usage: %s MATRIX_SIZE WORKERS (1..4096, 1..32, WORKERS <= MATRIX_SIZE)\n", argv[0]);
        return EXIT_FAILURE;
    }

    const size_t count = n*n;
    uint32_t *a = malloc(count*sizeof *a);
    uint32_t *bt = malloc(count*sizeof *bt);
    uint32_t *c = allocate_result(count, workers);
    if (!a || !bt || !c) {
        fprintf(stderr, "Allocation failed.\n");
        free(a); free(bt);
        if (release_result(c, count, workers)) perror("release_result");
        return EXIT_FAILURE;
    }

    /* Deterministic inputs; every run with the same n uses the same matrices. */
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < n; ++j) {
            a[i*n+j] = (uint32_t)((3*i+5*j+1)%16);
            bt[j*n+i] = (uint32_t)((7*i+11*j+3)%16);
        }
    const problem_t p = { n, a, bt, c };
    struct timespec wall0, wall1, cpu0, cpu1;
    struct rusage r0, r1, children0, children1;
    int status = EXIT_FAILURE;

    /* Measure computation including fork/wait. Allocation and checksum are outside. */
    if (getrusage(RUSAGE_SELF, &r0) ||
        getrusage(RUSAGE_CHILDREN, &children0) ||
        clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &cpu0) ||
        clock_gettime(CLOCK_MONOTONIC, &wall0)) {
        perror("Measurement start");
        goto cleanup;
    }
    if (run_work(&p, workers)) goto cleanup;
    if (clock_gettime(CLOCK_MONOTONIC, &wall1) ||
        clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &cpu1) ||
        getrusage(RUSAGE_SELF, &r1) ||
        getrusage(RUSAGE_CHILDREN, &children1)) {
        perror("Measurement end");
        goto cleanup;
    }

    printf("matrix_size=%zu\nworkers=%zu\n", n, workers);
    printf("checksum=%016" PRIx64 "\n", checksum(c, count));
    printf("elapsed_s=%.6f\n", seconds_between(wall0, wall1));
    double parent_cpu = seconds_between(cpu0, cpu1);
    double child_cpu = workers == 1 ? 0.0 :
        usage_cpu_seconds(&children1) - usage_cpu_seconds(&children0);
    printf("parent_cpu_s=%.6f\n", parent_cpu);
    printf("child_cpu_s=%.6f\n", child_cpu);
    printf("cpu_s=%.6f\n", parent_cpu + child_cpu);
    /* 8. Sum parent and reaped-child context-switch deltas. */
    long voluntary = (r1.ru_nvcsw - r0.ru_nvcsw)
                   + (children1.ru_nvcsw - children0.ru_nvcsw);
    long involuntary = (r1.ru_nivcsw - r0.ru_nivcsw)
                     + (children1.ru_nivcsw - children0.ru_nivcsw);
    printf("voluntary_switches=%ld\n", voluntary);
    printf("involuntary_switches=%ld\n", involuntary);
    /* Linux ru_maxrss is KiB; these are separate peaks, NOT additive
     * aggregate memory. RUSAGE_CHILDREN is the largest waited-for child.
     * Parent high-water mark includes setup and computation, not just work.
     */
    printf("parent_peak_rss_kib=%ld\n", r1.ru_maxrss);
    printf("largest_child_peak_rss_kib=%ld\n", children1.ru_maxrss);
    status = EXIT_SUCCESS;

cleanup:
    free(a); free(bt);
    if (release_result(c, count, workers)) {
        perror("release_result");
        status = EXIT_FAILURE;
    }
    return status;
}
