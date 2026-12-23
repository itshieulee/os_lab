#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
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

typedef struct {
    const problem_t *problem;
    size_t first;
    size_t last;
} worker_args_t;

static void *worker_main(void *arg)
{
    const worker_args_t *work = arg;
    multiply_rows(work->problem, work->first, work->last);
    return NULL;
}

static int run_work(const problem_t *p, size_t workers)
{
    if (workers == 1) {
        multiply_rows(p, 0, p->n);
        return 0;
    }

    /* main validates that workers is in [1, 32]. */
    pthread_t threads[32];
    worker_args_t args[32];
    const size_t base = p->n / workers;
    const size_t extra = p->n % workers;
    size_t first = 0;
    size_t created = 0;
    for (; created < workers; ++created) {
        const size_t last = first + base + (created < extra);
        args[created] = (worker_args_t){ p, first, last };
        int err = pthread_create(&threads[created], NULL, worker_main, &args[created]);
        if (err) {
            fprintf(stderr, "pthread_create: %s\n", strerror(err));
            break;
        }
        first = last;
    }

    /* Even a partial launch must finish before the matrices are released. */
    for (size_t i = 0; i < created; ++i) {
        int err = pthread_join(threads[i], NULL);
        if (err) {
            fprintf(stderr, "pthread_join: %s\n", strerror(err));
            exit(EXIT_FAILURE);
        }
    }
    return created == workers ? 0 : -1;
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
        fprintf(stderr, "Usage: %s MATRIX_SIZE THREADS (1..4096, 1..32, THREADS <= MATRIX_SIZE)\n", argv[0]);
        return EXIT_FAILURE;
    }

    const size_t count = n*n;
    uint32_t *a = malloc(count*sizeof *a);
    uint32_t *bt = malloc(count*sizeof *bt);
    uint32_t *c = calloc(count, sizeof *c);
    if (!a || !bt || !c) {
        fprintf(stderr, "Allocation failed.\n");
        free(a); free(bt); free(c);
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
    struct rusage r0, r1;
    int status = EXIT_FAILURE;

    /* Measure the computation, including any thread creation and joins. */
    if (getrusage(RUSAGE_SELF, &r0) ||
        clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &cpu0) ||
        clock_gettime(CLOCK_MONOTONIC, &wall0)) {
        perror("Measurement start");
        goto cleanup;
    }
    if (run_work(&p, workers)) goto cleanup;
    if (clock_gettime(CLOCK_MONOTONIC, &wall1) ||
        clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &cpu1) ||
        getrusage(RUSAGE_SELF, &r1)) {
        perror("Measurement end");
        goto cleanup;
    }

    printf("matrix_size=%zu\nthreads=%zu\n", n, workers);
    printf("checksum=%016" PRIx64 "\n", checksum(c, count));
    printf("elapsed_s=%.6f\n", seconds_between(wall0, wall1));
    printf("cpu_s=%.6f\n", seconds_between(cpu0, cpu1));
    printf("voluntary_switches=%ld\n", r1.ru_nvcsw-r0.ru_nvcsw);
    printf("involuntary_switches=%ld\n", r1.ru_nivcsw-r0.ru_nivcsw);
    status = EXIT_SUCCESS;

cleanup:
    free(a); free(bt); free(c);
    return status;
}
