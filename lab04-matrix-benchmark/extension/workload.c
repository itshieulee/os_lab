#define _GNU_SOURCE
#include <errno.h>
#include <inttypes.h>
#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

_Static_assert(sizeof(double) == sizeof(uint64_t), "Requires 64-bit double");

typedef struct {
    double *a, *b, *c;
    size_t first, last, repetitions, iterations;
    int intensity, independent;
} job_t;

static int positive(const char *s, size_t *out)
{
    char *end;
    if (!*s || *s < '0' || *s > '9') return -1;
    errno = 0;
    uintmax_t x = strtoumax(s, &end, 10);
    if (errno || *end || x == 0 || x > SIZE_MAX) return -1;
    *out = (size_t)x;
    return 0;
}

static double arithmetic(double x, size_t iterations, int independent)
{
    double y = x + 0.25, z = x + 0.5, w = x + 0.75;
    for (size_t k = 0; k < iterations; ++k) {
        x = x * 0.999999 + 0.000001;
        if (independent) {
            y = y * 0.999999 + 0.000001;
            z = z * 0.999999 + 0.000001;
            w = w * 0.999999 + 0.000001;
        }
    }
    return independent ? ((x + y) + z) + w : x;
}

static void *worker(void *argument)
{
    job_t *j = argument;
    if (j->intensity == 2) {
        __asm__ __volatile__("" ::: "memory");
        return NULL;
    }
    for (size_t r = 0; r < j->repetitions; ++r) {
        for (size_t i = j->first; i < j->last; ++i)
            j->a[i] = j->intensity ? arithmetic(j->b[i], j->iterations, j->independent)
                                 : j->b[i] + 3.0 * j->c[i];
        __asm__ __volatile__("" ::: "memory");
    }
    return NULL;
}

static int compute(job_t *jobs, size_t workers, const char *backend)
{
    if (!strcmp(backend, "seq")) {
        worker(jobs);
        return 0;
    }
    pthread_t *threads = calloc(workers, sizeof *threads);
    pid_t *children = calloc(workers, sizeof *children);
    if (!threads || !children) {
        free(threads);
        free(children);
        return -1;
    }
    size_t started = 0;
    int failed = 0;
    for (; started < workers; ++started) {
        if (!strcmp(backend, "pthread")) {
            int error = pthread_create(&threads[started], NULL, worker, &jobs[started]);
            if (error) {
                fprintf(stderr, "pthread_create: %s\n", strerror(error));
                failed = 1;
                break;
            }
        } else {
            pid_t child = fork();
            if (child < 0) {
                perror("fork");
                failed = 1;
                break;
            }
            if (child == 0) {
                worker(&jobs[started]);
                _exit(0);
            }
            children[started] = child;
        }
    }
    for (size_t i = 0; i < started; ++i) {
        if (!strcmp(backend, "pthread")) {
            int error = pthread_join(threads[i], NULL);
            if (error) {
                fprintf(stderr, "pthread_join: %s\n", strerror(error));
                _Exit(EXIT_FAILURE);
            }
        } else {
            int status;
            pid_t result;
            do { result = waitpid(children[i], &status, 0); } while (result < 0 && errno == EINTR);
            if (result < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) failed = 1;
        }
    }
    free(threads);
    free(children);
    return failed ? -1 : 0;
}

static double cpu_seconds(const struct rusage *r)
{
    return (double)r->ru_utime.tv_sec + (double)r->ru_utime.tv_usec / 1e6
         + (double)r->ru_stime.tv_sec + (double)r->ru_stime.tv_usec / 1e6;
}

int main(int argc, char **argv)
{
    size_t n, workers, repetitions, iterations;
    if (argc != 8 || (strcmp(argv[1], "triad") && strcmp(argv[1], "intensity") && strcmp(argv[1], "startup")) ||
        (strcmp(argv[2], "seq") && strcmp(argv[2], "pthread") && strcmp(argv[2], "fork")) ||
        positive(argv[3], &n) || positive(argv[4], &workers) ||
        positive(argv[5], &repetitions) || positive(argv[6], &iterations) ||
        workers > n || workers > 1024 || n > SIZE_MAX / (3 * sizeof(double)) ||
        iterations > 1000000 || repetitions > 1000000 ||
        (!strcmp(argv[2], "seq") && workers != 1) ||
        (strcmp(argv[7], "dependent") && strcmp(argv[7], "independent"))) {
        fprintf(stderr, "Usage: %s triad|intensity|startup seq|pthread|fork ELEMENTS WORKERS REPS ITERATIONS dependent|independent\n", argv[0]);
        return EXIT_FAILURE;
    }
    size_t bytes = n * 3 * sizeof(double);
    double *memory = mmap(NULL, bytes, PROT_READ | PROT_WRITE,
                          MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    job_t *jobs = calloc(workers, sizeof *jobs);
    if (memory == MAP_FAILED || !jobs) {
        perror("allocation");
        if (memory != MAP_FAILED) munmap(memory, bytes);
        free(jobs);
        return EXIT_FAILURE;
    }
    int intensity = !strcmp(argv[1], "intensity");
    if (!strcmp(argv[1], "startup")) intensity = 2;
    int independent = !strcmp(argv[7], "independent");
    for (size_t i = 0; i < n; ++i) {
        memory[i] = 0.0;
        memory[n + i] = 1.0 + (double)(i % 1024) / 1024.0;
        memory[2 * n + i] = 0.5 + (double)(i % 512) / 512.0;
    }
    size_t first = 0;
    for (size_t i = 0; i < workers; ++i) {
        size_t count = n / workers + (i < n % workers);
        jobs[i] = (job_t){memory, memory+n, memory+2*n, first, first+count,
                         repetitions, iterations, intensity, independent};
        first += count;
    }
    struct rusage self0, self1, child0, child1;
    struct timespec t0, t1;
    int failed = getrusage(RUSAGE_SELF, &self0) || getrusage(RUSAGE_CHILDREN, &child0) ||
                 clock_gettime(CLOCK_MONOTONIC, &t0);
    if (!failed) {
        size_t launches = intensity == 2 ? repetitions : 1;
        for (size_t r = 0; r < launches && !failed; ++r)
            failed = compute(jobs, workers, argv[2]);
    }
    if (!failed) failed = clock_gettime(CLOCK_MONOTONIC, &t1) ||
                          getrusage(RUSAGE_SELF, &self1) || getrusage(RUSAGE_CHILDREN, &child1);
    if (failed) {
        fprintf(stderr, "Computation or measurement failed\n");
        free(jobs);
        munmap(memory, bytes);
        return EXIT_FAILURE;
    }
    uint64_t checksum = UINT64_C(14695981039346656037);
    for (size_t i = 0; i < n; ++i) {
        double expected = intensity == 2 ? 0.0 : intensity ? arithmetic(memory[n+i], iterations, independent)
                                    : memory[n+i] + 3.0 * memory[2*n+i];
        if (!isfinite(memory[i]) || memory[i] != expected) failed = 1;
        uint64_t bits;
        memcpy(&bits, &memory[i], sizeof bits);
        checksum ^= bits;
        checksum *= UINT64_C(1099511628211);
    }
    double elapsed = (double)(t1.tv_sec-t0.tv_sec) + (double)(t1.tv_nsec-t0.tv_nsec)/1e9;
    double parent_cpu = cpu_seconds(&self1) - cpu_seconds(&self0);
    double child_cpu = cpu_seconds(&child1) - cpu_seconds(&child0);
    double elements = (double)n * (double)repetitions;
    double flops = elements * (intensity ? (independent ? 8.0 * (double)iterations + 6.0 : 2.0 * (double)iterations) : 2.0);
    double nominal_bytes = elements * (intensity ? 16.0 : 24.0);
    if (intensity == 2) { flops = 0.0; nominal_bytes = 0.0; }
    printf("workload=%s\nbackend=%s\nelements=%zu\nworkers=%zu\nrepetitions=%zu\niterations=%zu\nchain=%s\n", argv[1], argv[2], n, workers, repetitions, iterations, argv[7]);
    printf("checksum=%016" PRIx64 "\nverified=%d\n", checksum, !failed);
    printf("elapsed_s=%.9f\ncpu_s=%.9f\nparent_cpu_s=%.9f\nchild_cpu_s=%.9f\n", elapsed, parent_cpu+child_cpu, parent_cpu, child_cpu);
    printf("voluntary_switches=%ld\ninvoluntary_switches=%ld\n", self1.ru_nvcsw-self0.ru_nvcsw+child1.ru_nvcsw-child0.ru_nvcsw, self1.ru_nivcsw-self0.ru_nivcsw+child1.ru_nivcsw-child0.ru_nivcsw);
    printf("working_set_bytes=%zu\nactive_working_set_bytes=%zu\nnominal_bytes=%.0f\nflops=%.0f\n", bytes, intensity == 2 ? 0 : n * sizeof(double) * (intensity ? 2U : 3U), nominal_bytes, flops);
    printf("parent_peak_rss_kib=%ld\nlargest_child_peak_rss_kib=%ld\n", self1.ru_maxrss, child1.ru_maxrss);
    free(jobs);
    if (munmap(memory, bytes)) failed = 1;
    return failed ? EXIT_FAILURE : EXIT_SUCCESS;
}
